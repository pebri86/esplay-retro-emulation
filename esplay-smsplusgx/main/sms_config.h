#pragma once

#include <stdbool.h>
#include <stddef.h>

void sms_config_load(void);
int sms_config_save(void);

const char *sms_config_rom(void);
void sms_config_set_rom(const char *path);

int sms_config_volume(void);
void sms_config_set_volume(int volume);

int sms_config_brightness(void);
void sms_config_set_brightness(int brightness);

int sms_config_scale(void);
void sms_config_set_scale(int scale);

/* Build a path under /sd/esplay/data/<sms|gg>/ for the given ROM and suffix
 * (e.g. ".sav" or ".state"). Returns 0 on success. */
int sms_build_save_path(const char *rom_path, const char *suffix, char *out,
                        size_t out_len);
