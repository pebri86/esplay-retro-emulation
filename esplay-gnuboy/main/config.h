#pragma once

#include <stdbool.h>

void gb_config_load(void);
int gb_config_save(void);

const char *gb_config_rom(void);
void gb_config_set_rom(const char *path);

int gb_config_volume(void);
void gb_config_set_volume(int volume);

int gb_config_brightness(void);
void gb_config_set_brightness(int brightness);

int gb_config_scale(void);
void gb_config_set_scale(int scale);
