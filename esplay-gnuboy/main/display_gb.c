#include "display_gb.h"

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "../../esplay-sdk/hal-drivers/include/lcd.h"
#include <stdio.h>
#include <string.h>

#define LCD_STRIP_ROWS 16

static const char *TAG = "gb-display";
static esp_lcd_panel_handle_t panel = NULL;
static uint16_t *frame_buffer = NULL;
static uint16_t *strip_buffer = NULL;
static SemaphoreHandle_t flush_sem = NULL;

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
  if (!frame_buffer) {
    frame_buffer = heap_caps_malloc(fb_size, MALLOC_CAP_8BIT);
  }
  if (!frame_buffer) {
    ESP_LOGE(TAG, "Failed to allocate frame buffer");
    abort();
  }

  size_t strip_size = LCD_WIDTH * LCD_STRIP_ROWS * sizeof(uint16_t);
  strip_buffer =
      heap_caps_malloc(strip_size, MALLOC_CAP_DMA | MALLOC_CAP_8BIT);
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
  for (int i = 0; i < LCD_WIDTH * LCD_HEIGHT; ++i) {
    frame_buffer[i] = color;
  }
}

void display_set_brightness(int percent) {
  if (percent < 1)
    percent = 1;
  if (percent > 100)
    percent = 100;
  lcd_set_brightness((uint8_t)percent);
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

    xSemaphoreTake(flush_sem, 0);
    esp_err_t err =
        lcd_draw(panel, 0, y, LCD_WIDTH, y + rows, (uint8_t *)strip_buffer);
    if (err != ESP_OK) {
      ESP_LOGW(TAG, "lcd_draw failed: %s", esp_err_to_name(err));
      continue;
    }
    if (xSemaphoreTake(flush_sem, pdMS_TO_TICKS(1000)) != pdTRUE) {
      ESP_LOGW(TAG, "LCD flush timeout at row %d", y);
    }
  }
}

static uint16_t get_pixel(const uint16_t *buf, int x, int y, int w1, int h1,
                          int w2, int h2, int x_ratio, int y_ratio) {
  (void)h1;
  (void)w2;
  (void)h2;
  int x2 = ((x * x_ratio) >> 16);
  int y2 = ((y * y_ratio) >> 16);
  return buf[(y2 * w1) + x2];
}

void write_gb_frame(const uint16_t *data, esplay_scale_option scale) {
  if (!frame_buffer)
    return;

  if (data == NULL) {
    memset(frame_buffer, 0, LCD_WIDTH * LCD_HEIGHT * sizeof(uint16_t));
    display_flush();
    return;
  }

  if (scale == SCALE_NONE) {
    int xpos = (LCD_WIDTH - GB_FRAME_WIDTH) / 2;
    int ypos = (LCD_HEIGHT - GB_FRAME_HEIGHT) / 2;
    memset(frame_buffer, 0, LCD_WIDTH * LCD_HEIGHT * sizeof(uint16_t));
    for (int y = 0; y < GB_FRAME_HEIGHT; ++y) {
      memcpy(&frame_buffer[(y + ypos) * LCD_WIDTH + xpos],
             &data[y * GB_FRAME_WIDTH], GB_FRAME_WIDTH * sizeof(uint16_t));
    }
  } else {
    int outputWidth = LCD_WIDTH;
    int outputHeight = LCD_HEIGHT;
    int xpos = 0;

    if (scale == SCALE_FIT) {
      outputHeight = LCD_HEIGHT;
      outputWidth = GB_FRAME_WIDTH + (LCD_HEIGHT - GB_FRAME_HEIGHT);
      xpos = (LCD_WIDTH - outputWidth) / 2;
    }

    int x_ratio = (int)((GB_FRAME_WIDTH << 16) / outputWidth) + 1;
    int y_ratio = (int)((GB_FRAME_HEIGHT << 16) / outputHeight) + 1;

    if (xpos > 0) {
      for (int y = 0; y < LCD_HEIGHT; ++y) {
        uint16_t *dst = &frame_buffer[y * LCD_WIDTH];
        for (int x = 0; x < xpos; ++x)
          dst[x] = 0;
        for (int x = xpos + outputWidth; x < LCD_WIDTH; ++x)
          dst[x] = 0;
      }
    }

    for (int y = 0; y < outputHeight; ++y) {
      uint16_t *dst = &frame_buffer[y * LCD_WIDTH + xpos];
      for (int x = 0; x < outputWidth; ++x) {
        dst[x] = get_pixel(data, x, y, GB_FRAME_WIDTH, GB_FRAME_HEIGHT,
                           outputWidth, outputHeight, x_ratio, y_ratio);
      }
    }
  }

  display_flush();
}
