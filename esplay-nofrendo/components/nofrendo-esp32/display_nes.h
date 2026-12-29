#ifndef _DISPLAY_NES_H_
#define _DISPLAY_NES_H_

#include <stdint.h>
#include "settings.h"

#define NES_FRAME_WIDTH 256
#define NES_FRAME_HEIGHT 224

void display_init(void);
void display_clear(uint16_t color);
void display_flush(void);
uint16_t *display_fb(void);
void display_set_brightness(int percent);
void display_show_nes_frame(const uint8_t *data, esplay_scale_option scale,
                            const uint16_t *palette);

void write_nes_frame(const uint8_t *data, esplay_scale_option scale);

#endif /* _DISPLAY_NES_H_ */
