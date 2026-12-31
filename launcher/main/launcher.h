#pragma once

#include "appfs.h"
#include <stdbool.h>
#include <stdint.h>

#define ESPLAY_WIFI_SSID "ESPLAY"
#define ESPLAY_WIFI_PASS_DEFAULT "esplay123!"
#define ESPLAY_WIFI_CHANNEL 6

#define LAUNCHER_WIFI_MAX_SCAN 20

typedef enum {
  LAUNCHER_WIFI_OFF = 0,
  LAUNCHER_WIFI_AP = 1,
  LAUNCHER_WIFI_STA = 2,
} launcher_wifi_mode_t;

typedef struct {
  char ssid[33];
  int8_t rssi;
  uint8_t authmode;
} launcher_wifi_scan_entry_t;

int32_t launcher_brightness_get(void);
void launcher_brightness_set(int32_t value);
int32_t launcher_volume_get(void);
void launcher_volume_set(int32_t value);
bool launcher_wifi_get(void);
bool launcher_wifi_toggle(void);
int launcher_wifi_mode_get(void);
bool launcher_wifi_mode_set(int mode);
const char *launcher_wifi_ap_password(void);
bool launcher_wifi_ap_password_set(const char *password);
const char *launcher_wifi_sta_ssid(void);
const char *launcher_wifi_sta_password(void);
bool launcher_wifi_sta_connect(const char *ssid, const char *password);
bool launcher_wifi_sta_connected(void);
bool launcher_wifi_sta_connecting(void);
const char *launcher_wifi_sta_ip(void);
bool launcher_wifi_scan_start(void);
bool launcher_wifi_scan_poll(void);
bool launcher_wifi_scan_in_progress(void);
int launcher_wifi_scan_results(launcher_wifi_scan_entry_t *out, int max);
bool launcher_fileserver_get(void);
bool launcher_fileserver_toggle(void);
bool launcher_sdcard_mounted(void);
void launcher_launch_app(const char *name, appfs_handle_t fd);
void launcher_power_off(void);
const char *launcher_version(void);
