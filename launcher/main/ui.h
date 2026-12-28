#pragma once

#include "lvgl.h"

void ui_init(lv_obj_t *screen, lv_group_t *group);
void ui_tick(void);
void ui_show_launching(const char *name);
void ui_show_error(const char *title, const char *message);
