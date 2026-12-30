#ifndef _DISPLAY_SMS_H_
#define _DISPLAY_SMS_H_

#include <stdbool.h>
#include <stdint.h>
#include "settings.h"

#define SMS_FRAME_WIDTH 256
#define SMS_FRAME_HEIGHT 192
#define GAMEGEAR_FRAME_WIDTH 160
#define GAMEGEAR_FRAME_HEIGHT 144
#define PIXEL_MASK 0x1F

void display_init(void);
void display_clear(uint16_t color);
void display_flush(void);
uint16_t *display_fb(void);
void display_set_brightness(int percent);
void display_show_sms_frame(const uint8_t *data, const uint16_t *palette,
                            bool isGameGear, esplay_scale_option scale);
void write_sms_frame(const uint8_t *data, const uint16_t *palette,
                     bool isGameGear, esplay_scale_option scale);

#endif /* _DISPLAY_SMS_H_ */
