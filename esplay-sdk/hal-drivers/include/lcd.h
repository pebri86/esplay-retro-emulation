/**
 * @file lcd.h
 * @brief LCD display initialization header file.
 *
 * Defines LCD dimensions, drawing helpers and the initialization function.
 */

#pragma once

#include "esp_err.h"
#include "esp_lcd_panel_io.h"
#include <stdint.h>

/** LCD display width in pixels. */
#define LCD_WIDTH 320
/** LCD display height in pixels. */
#define LCD_HEIGHT 240

typedef void (*lcd_flush_done_cb_t)(void *user_ctx);

/**
 * @brief Initialize the LCD display.
 *
 * Sets up the LCD panel and returns the panel handle.
 *
 * @param panel Pointer to store the LCD panel handle.
 */
void lcd_init(esp_lcd_panel_handle_t *panel);

/**
 * @brief Set LCD brightness level.
 * @param brightness Value from 0 to 100
 */
void lcd_set_brightness(uint8_t brightness);

/**
 * @brief Draw a bitmap region to the panel.
 *
 * The transfer is asynchronous when DMA is used. Register a flush-done
 * callback to be notified when the panel is ready for the next bitmap.
 */
esp_err_t lcd_draw(esp_lcd_panel_handle_t panel, int x1, int y1, int x2,
                   int y2, uint8_t *px_map);

/**
 * @brief Register a callback invoked when a bitmap transfer finishes.
 */
void lcd_set_flush_done_cb(lcd_flush_done_cb_t cb, void *user_ctx);
