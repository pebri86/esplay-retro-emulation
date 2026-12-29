#ifndef _DISPLAY_GB_H_
#define _DISPLAY_GB_H_

#include <stdint.h>
#include "settings.h"

#define GB_FRAME_WIDTH 160
#define GB_FRAME_HEIGHT 144

void display_init(void);
void display_clear(uint16_t color);
void display_flush(void);
uint16_t *display_fb(void);
void display_set_brightness(int percent);
void display_show_game_frame(const uint16_t *data,
                             esplay_scale_option scale);
void write_gb_frame(const uint16_t *data, esplay_scale_option scale);

#endif /* _DISPLAY_GB_H_ */
