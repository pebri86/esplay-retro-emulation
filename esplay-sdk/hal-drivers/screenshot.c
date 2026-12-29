#include "screenshot.h"

#include "driver/uart.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "gamepad.h"
#include "lcd.h"
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SHOT_W LCD_WIDTH
#define SHOT_H LCD_HEIGHT
#define SHOT_UART UART_NUM_0
#define SHOT_B64_RAW 48
#define SHOT_LINE_CAP 160

static volatile bool shot_pending = false;
static bool shot_active = false;
static uint8_t cover_bits[(SHOT_W * SHOT_H) / 8];
static int covered_pixels = 0;
static void (*trigger_cb)(void) = NULL;
static SemaphoreHandle_t tx_mutex = NULL;
static bool screenshot_started = false;

static void send_line(const char *s) {
  if (tx_mutex)
    xSemaphoreTake(tx_mutex, portMAX_DELAY);
  uart_write_bytes(SHOT_UART, s, strlen(s));
  uart_write_bytes(SHOT_UART, "\r\n", 2);
  if (tx_mutex)
    xSemaphoreGive(tx_mutex);
}

static const char b64tab[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static int base64_encode(const uint8_t *in, int len, char *out) {
  int o = 0;
  for (int i = 0; i < len; i += 3) {
    uint32_t v = ((uint32_t)in[i]) << 16;
    if (i + 1 < len)
      v |= ((uint32_t)in[i + 1]) << 8;
    if (i + 2 < len)
      v |= in[i + 2];
    out[o++] = b64tab[(v >> 18) & 63];
    out[o++] = b64tab[(v >> 12) & 63];
    out[o++] = (i + 1 < len) ? b64tab[(v >> 6) & 63] : '=';
    out[o++] = (i + 2 < len) ? b64tab[v & 63] : '=';
  }
  out[o] = '\0';
  return o;
}

static void flush_rle(uint8_t *raw, int *raw_len) {
  if (*raw_len <= 0)
    return;
  char line[SHOT_LINE_CAP];
  int n = snprintf(line, sizeof(line), "SHOT_DATA ");
  base64_encode(raw, *raw_len, line + n);
  send_line(line);
  *raw_len = 0;
}

static void rle_emit(uint8_t *raw, int *raw_len, uint8_t count, uint16_t pixel) {
  uint8_t bytes[3] = {count, (uint8_t)(pixel & 0xff), (uint8_t)(pixel >> 8)};
  for (int i = 0; i < 3; ++i) {
    raw[(*raw_len)++] = bytes[i];
    if (*raw_len == SHOT_B64_RAW)
      flush_rle(raw, raw_len);
  }
}

static void mark_coverage(int x1, int y1, int x2, int y2) {
  for (int y = y1; y < y2; ++y) {
    for (int x = x1; x < x2; ++x) {
      int idx = y * SHOT_W + x;
      uint8_t mask = (uint8_t)(1u << (idx & 7));
      if (!(cover_bits[idx >> 3] & mask)) {
        cover_bits[idx >> 3] |= mask;
        ++covered_pixels;
      }
    }
  }
}

void screenshot_on_lcd_chunk(int x1, int y1, int x2, int y2,
                             const uint8_t *px_map) {
  if (!px_map || (!shot_pending && !shot_active))
    return;
  if (x1 < 0)
    x1 = 0;
  if (y1 < 0)
    y1 = 0;
  if (x2 > SHOT_W)
    x2 = SHOT_W;
  if (y2 > SHOT_H)
    y2 = SHOT_H;
  if (x1 >= x2 || y1 >= y2)
    return;

  if (!shot_active) {
    if (y1 != 0)
      return;
    shot_active = true;
    shot_pending = false;
    memset(cover_bits, 0, sizeof(cover_bits));
    covered_pixels = 0;
    char hdr[48];
    snprintf(hdr, sizeof(hdr), "SHOT_BEGIN %d %d RLE16", SHOT_W, SHOT_H);
    send_line(hdr);
  }

  char rect[64];
  snprintf(rect, sizeof(rect), "SHOT_RECT %d %d %d %d", x1, y1, x2 - x1,
           y2 - y1);
  send_line(rect);

  uint8_t raw[SHOT_B64_RAW];
  int raw_len = 0;
  int w = x2 - x1;
  int h = y2 - y1;
  int total = w * h;
  int i = 0;
  while (i < total) {
    int py = i / w;
    int px = i % w;
    int off = ((py * SHOT_W) + px) * 2;
    uint16_t pix = (uint16_t)(((uint16_t)px_map[off] << 8) | px_map[off + 1]);
    int count = 1;
    int j = i + 1;
    while (j < total && count < 255) {
      int jy = j / w;
      int jx = j % w;
      int joff = ((jy * SHOT_W) + jx) * 2;
      uint16_t jpix =
          (uint16_t)(((uint16_t)px_map[joff] << 8) | px_map[joff + 1]);
      if (jpix != pix)
        break;
      ++count;
      ++j;
    }
    rle_emit(raw, &raw_len, (uint8_t)count, pix);
    i = j;
  }
  flush_rle(raw, &raw_len);

  mark_coverage(x1, y1, x2, y2);
  if (covered_pixels >= SHOT_W * SHOT_H) {
    send_line("SHOT_END");
    shot_active = false;
    shot_pending = false;
  }
}

bool screenshot_is_busy(void) { return shot_pending || shot_active; }

void screenshot_set_trigger_cb(void (*cb)(void)) { trigger_cb = cb; }

static void request_shot(void) {
  if (shot_active || shot_pending)
    return;
  send_line("SHOT_REQUESTED");
  shot_pending = true;
  if (trigger_cb)
    trigger_cb();
}

static void screenshot_task(void *arg) {
  (void)arg;
  char line[64];
  int len = 0;
  uint8_t ch;
  int hotkey_ticks = 0;
  bool hotkey_fired = false;

  while (1) {
    int r = uart_read_bytes(SHOT_UART, &ch, 1, pdMS_TO_TICKS(20));
    if (r > 0) {
      if (ch == '\r' || ch == '\n') {
        line[len] = '\0';
        len = 0;
        if (line[0] != '\0') {
          char norm[64];
          int n = 0;
          for (int i = 0; line[i] && n < (int)sizeof(norm) - 1; ++i) {
            if (!isspace((unsigned char)line[i]))
              norm[n++] = (char)tolower((unsigned char)line[i]);
          }
          norm[n] = '\0';
          if (strcmp(norm, "screenshot") == 0 || strcmp(norm, "shot") == 0 ||
              strcmp(norm, "scr") == 0) {
            request_shot();
          }
        }
      } else if (ch >= 32 && ch < 127) {
        if (len < (int)sizeof(line) - 1)
          line[len++] = (char)ch;
      } else {
        len = 0;
      }
    }

    /* Special key: hold L + R for ~1 second. */
    input_gamepad_state gp;
    gamepad_read(&gp);
    if (gp.values[GAMEPAD_INPUT_L] && gp.values[GAMEPAD_INPUT_R]) {
      if (hotkey_ticks < 1000)
        ++hotkey_ticks;
      if (hotkey_ticks >= 50 && !hotkey_fired) {
        hotkey_fired = true;
        request_shot();
      }
    } else {
      hotkey_ticks = 0;
      hotkey_fired = false;
    }
  }
}

void screenshot_init(void) {
  if (screenshot_started)
    return;
  screenshot_started = true;
  tx_mutex = xSemaphoreCreateMutex();
  /* Install UART0 RX driver for command input. Ignore ESP_ERR_INVALID_STATE
   * in case the console/driver already installed it. */
  esp_err_t err = uart_driver_install(SHOT_UART, 512, 0, 0, NULL, 0);
  if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
    printf("screenshot: uart_driver_install failed: %s\n",
           esp_err_to_name(err));
  }
  xTaskCreatePinnedToCore(screenshot_task, "screenshotTask", 3072, NULL, 2,
                          NULL, 0);
}
