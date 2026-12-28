#pragma once

#include "appfs.h"
#include <stdbool.h>
#include <stdint.h>

#define ESPLAY_WIFI_SSID "ESPLAY"
#define ESPLAY_WIFI_PASS "esplay123!"
#define ESPLAY_WIFI_CHANNEL 6

int32_t launcher_brightness_get(void);
void launcher_brightness_set(int32_t value);
int32_t launcher_volume_get(void);
void launcher_volume_set(int32_t value);
bool launcher_wifi_get(void);
bool launcher_wifi_toggle(void);
bool launcher_sdcard_mounted(void);
void launcher_launch_app(const char *name, appfs_handle_t fd);
void launcher_power_off(void);
const char *launcher_version(void);
