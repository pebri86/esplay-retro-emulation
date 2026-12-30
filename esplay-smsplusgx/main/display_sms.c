#include "display_sms.h"

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "../../esplay-sdk/hal-drivers/include/lcd.h"
#include <stdio.h>
#include <string.h>

#define LCD_STRIP_ROWS 40
#define BLACK_PIXEL 0x0000
#define NO_SRC 0xFFFF
#define SRC_PITCH 256

static const char *TAG = "sms-display";
static esp_lcd_panel_handle_t panel = NULL;
static uint16_t *frame_buffer = NULL;
static uint16_t *strip_buffer = NULL;
static SemaphoreHandle_t flush_sem = NULL;

static uint16_t xmap[LCD_WIDTH];
static uint16_t ymap[LCD_HEIGHT];
static int map_scale = -1;
static int map_gg = -1;

static void flush_done_cb(void *ctx) {
  BaseType_t hp = pdFALSE;
  xSemaphoreGiveFromISR((SemaphoreHandle_t)ctx, &hp);
  portYIELD_FROM_ISR(hp);
}

void display_init(void) {
  lcd_init(&panel);
  lcd_set_brightness(70);
  flush_sem = xSemaphoreCreateBinary();
  if (!flush_sem) {
    ESP_LOGE(TAG, "Failed to create flush semaphore");
    abort();
  }
  lcd_set_flush_done_cb(flush_done_cb, flush_sem);

  size_t fb_size = LCD_WIDTH * LCD_HEIGHT * sizeof(uint16_t);
  frame_buffer = heap_caps_malloc(fb_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!frame_buffer)
    frame_buffer = heap_caps_malloc(fb_size, MALLOC_CAP_8BIT);
  if (!frame_buffer) {
    ESP_LOGE(TAG, "Failed to allocate frame buffer");
    abort();
  }
  size_t strip_size = LCD_WIDTH * LCD_STRIP_ROWS * sizeof(uint16_t);
  strip_buffer = heap_caps_malloc(strip_size, MALLOC_CAP_DMA | MALLOC_CAP_8BIT);
  if (!strip_buffer) {
    ESP_LOGE(TAG, "Failed to allocate DMA strip buffer");
    abort();
  }
  memset(frame_buffer, 0, fb_size);
  display_flush();
}

uint16_t *display_fb(void) { return frame_buffer; }

void display_clear(uint16_t color) {
  if (!frame_buffer)
    return;
  for (int i = 0; i < LCD_WIDTH * LCD_HEIGHT; ++i)
    frame_buffer[i] = color;
}

void display_set_brightness(int percent) {
  if (percent < 1)
    percent = 1;
  if (percent > 100)
    percent = 100;
  lcd_set_brightness((uint8_t)percent);
}

static void send_strip(int y, int rows) {
  xSemaphoreTake(flush_sem, 0);
  esp_err_t err =
      lcd_draw(panel, 0, y, LCD_WIDTH, y + rows, (uint8_t *)strip_buffer);
  if (err != ESP_OK) {
    ESP_LOGW(TAG, "lcd_draw failed: %s", esp_err_to_name(err));
    return;
  }
  if (xSemaphoreTake(flush_sem, pdMS_TO_TICKS(1000)) != pdTRUE)
    ESP_LOGW(TAG, "LCD flush timeout at row %d", y);
}

void display_flush(void) {
  if (!frame_buffer || !strip_buffer || !panel)
    return;
  for (int y = 0; y < LCD_HEIGHT; y += LCD_STRIP_ROWS) {
    int rows = LCD_STRIP_ROWS;
    if (y + rows > LCD_HEIGHT)
      rows = LCD_HEIGHT - y;
    int pixels = rows * LCD_WIDTH;
    const uint16_t *src = &frame_buffer[y * LCD_WIDTH];
    for (int i = 0; i < pixels; ++i) {
      uint16_t p = src[i];
      strip_buffer[i] = (uint16_t)((p >> 8) | (p << 8));
    }
    send_strip(y, rows);
  }
}

static void build_maps(bool gg, esplay_scale_option scale) {
  int src_w = gg ? GAMEGEAR_FRAME_WIDTH : SMS_FRAME_WIDTH;
  int src_h = gg ? GAMEGEAR_FRAME_HEIGHT : SMS_FRAME_HEIGHT;
  int xoff = gg ? 48 : 0;
  int x_ratio, y_ratio;
  int xpos = 0, ypos = 0;
  int out_w = LCD_WIDTH, out_h = LCD_HEIGHT;

  if (scale == SCALE_NONE) {
    xpos = (LCD_WIDTH - src_w) / 2;
    ypos = (LCD_HEIGHT - src_h) / 2;
    for (int x = 0; x < LCD_WIDTH; ++x) {
      xmap[x] = (x >= xpos && x < xpos + src_w)
                    ? (uint16_t)(x - xpos + xoff)
                    : NO_SRC;
    }
    for (int y = 0; y < LCD_HEIGHT; ++y) {
      ymap[y] = (y >= ypos && y < ypos + src_h) ? (uint16_t)(y - ypos)
                                                 : NO_SRC;
    }
    map_scale = scale;
    map_gg = gg;
    return;
  }

  if (scale == SCALE_FIT) {
    out_h = LCD_HEIGHT;
    out_w = src_w + (LCD_HEIGHT - src_h);
    xpos = (LCD_WIDTH - out_w) / 2;
  }

  x_ratio = (int)((src_w << 16) / out_w) + 1;
  y_ratio = (int)((src_h << 16) / out_h) + 1;

  for (int x = 0; x < LCD_WIDTH; ++x) {
    if (x < xpos || x >= xpos + out_w) {
      xmap[x] = NO_SRC;
    } else {
      int sx = ((x - xpos) * x_ratio) >> 16;
      if (sx >= src_w)
        sx = src_w - 1;
      xmap[x] = (uint16_t)(sx + xoff);
    }
  }
  for (int y = 0; y < LCD_HEIGHT; ++y) {
    int sy = (y * y_ratio) >> 16;
    if (sy >= src_h)
      sy = src_h - 1;
    ymap[y] = (uint16_t)sy;
  }
  map_scale = scale;
  map_gg = gg;
}

void display_show_sms_frame(const uint8_t *data, const uint16_t *palette,
                            bool isGameGear, esplay_scale_option scale) {
  if (!data || !palette) {
    display_clear(0);
    display_flush();
    return;
  }
  if (!strip_buffer || !panel)
    return;
  if ((int)scale != map_scale || (int)isGameGear != map_gg)
    build_maps(isGameGear, scale);

  for (int y0 = 0; y0 < LCD_HEIGHT; y0 += LCD_STRIP_ROWS) {
    int rows = LCD_STRIP_ROWS;
    if (y0 + rows > LCD_HEIGHT)
      rows = LCD_HEIGHT - y0;
    uint16_t *dst_row = strip_buffer;
    for (int r = 0; r < rows; ++r) {
      uint16_t sy = ymap[y0 + r];
      if (sy == NO_SRC) {
        memset(dst_row, 0, LCD_WIDTH * sizeof(uint16_t));
      } else {
        const uint8_t *src = data + (size_t)sy * SRC_PITCH;
        for (int x = 0; x < LCD_WIDTH; ++x) {
          uint16_t sx = xmap[x];
          uint16_t p = BLACK_PIXEL;
          if (sx != NO_SRC)
            p = palette[src[sx] & PIXEL_MASK];
          dst_row[x] = (uint16_t)((p >> 8) | (p << 8));
        }
      }
      dst_row += LCD_WIDTH;
    }
    send_strip(y0, rows);
  }
}

void write_sms_frame(const uint8_t *data, const uint16_t *palette,
                     bool isGameGear, esplay_scale_option scale) {
  display_show_sms_frame(data, palette, isGameGear, scale);
}
