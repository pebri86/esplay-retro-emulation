#include "config.h"

#include "esp_log.h"
#include "settings.h"
#include "sdcard.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define CONFIG_DIR "/sd/esplay"
#define CONFIG_PATH "/sd/esplay/gnuboy.cfg"
#define ROM_PATH_MAX 256

static const char *TAG = "gb-config";

static char rom_path[ROM_PATH_MAX] = "";
static int volume = 30;
static int brightness = 70;
static int scale = 2;

static int clamp_int(int v, int lo, int hi) {
  if (v < lo)
    return lo;
  if (v > hi)
    return hi;
  return v;
}

void gb_config_load(void) {
  memset(rom_path, 0, sizeof(rom_path));

  int32_t tmp = 30;
  if (settings_load(SettingAudioVolume, &tmp) == 0)
    volume = clamp_int((int)tmp, 0, 100);
  tmp = 70;
  if (settings_load(SettingBacklight, &tmp) == 0)
    brightness = clamp_int((int)tmp, 1, 100);
  tmp = 2;
  if (settings_load(SettingScaleMode, &tmp) == 0)
    scale = clamp_int((int)tmp, 0, 2);

  FILE *f = fopen(CONFIG_PATH, "r");
  if (f) {
    char line[320];
    while (fgets(line, sizeof(line), f)) {
      char *nl = strpbrk(line, "\r\n");
      if (nl)
        *nl = '\0';
      if (strncmp(line, "rom=", 4) == 0) {
        size_t n = strlen(line + 4);
        if (n >= sizeof(rom_path))
          n = sizeof(rom_path) - 1;
        memcpy(rom_path, line + 4, n);
        rom_path[n] = '\0';
      } else if (strncmp(line, "volume=", 7) == 0) {
        volume = clamp_int(atoi(line + 7), 0, 100);
      } else if (strncmp(line, "brightness=", 11) == 0) {
        brightness = clamp_int(atoi(line + 11), 1, 100);
      } else if (strncmp(line, "scale=", 6) == 0) {
        scale = clamp_int(atoi(line + 6), 0, 2);
      }
    }
    fclose(f);
  }

  ESP_LOGI(TAG, "config: volume=%d brightness=%d scale=%d rom=%s", volume,
           brightness, scale, rom_path);
}

int gb_config_save(void) {
  if (mkdir(CONFIG_DIR, 0777) != 0) {
    /* Directory may already exist. */
  }

  FILE *f = fopen(CONFIG_PATH, "w");
  if (!f) {
    ESP_LOGW(TAG, "Failed to save %s", CONFIG_PATH);
    return -1;
  }
  fprintf(f, "rom=%s\nvolume=%d\nbrightness=%d\nscale=%d\n", rom_path, volume,
          brightness, scale);
  fclose(f);
  return 0;
}

const char *gb_config_rom(void) { return rom_path; }

void gb_config_set_rom(const char *path) {
  snprintf(rom_path, sizeof(rom_path), "%s", path ? path : "");
}

int gb_config_volume(void) { return volume; }

void gb_config_set_volume(int v) { volume = clamp_int(v, 0, 100); }

int gb_config_brightness(void) { return brightness; }

void gb_config_set_brightness(int v) { brightness = clamp_int(v, 1, 100); }

int gb_config_scale(void) { return scale; }

void gb_config_set_scale(int v) { scale = clamp_int(v, 0, 2); }
