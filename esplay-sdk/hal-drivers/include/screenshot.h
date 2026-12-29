#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Starts the serial screenshot command listener (UART0, 115200 8N1).
 * Send the text line "screenshot" or "shot" to request a capture of the next
 * full LCD refresh. Captured frames are streamed as framed ASCII/base64 lines
 * and decoded by tools/esplay_screenshot.py. */
void screenshot_init(void);

/* Optional callback invoked when a screenshot is requested (e.g. to invalidate
 * a static LVGL screen so a full redraw occurs). */
void screenshot_set_trigger_cb(void (*cb)(void));

bool screenshot_is_busy(void);

/* Internal hook called by lcd_draw(). */
void screenshot_on_lcd_chunk(int x1, int y1, int x2, int y2,
                             const uint8_t *px_map);
