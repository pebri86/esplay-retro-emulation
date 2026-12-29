#pragma once

void nf_config_load(void);
int nf_config_save(void);

const char *nf_config_rom(void);
void nf_config_set_rom(const char *path);

int nf_config_volume(void);
void nf_config_set_volume(int volume);

int nf_config_brightness(void);
void nf_config_set_brightness(int brightness);

int nf_config_scale(void);
void nf_config_set_scale(int scale);
