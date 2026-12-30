#include "sms_config.h"

#include "esp_log.h"
#include "sdcard.h"
#include "settings.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define CONFIG_DIR "/sd/esplay"
#define DATA_DIR "/sd/esplay/data"
#define SMS_DIR "/sd/esplay/data/sms"
#define GG_DIR "/sd/esplay/data/gg"
#define CONFIG_PATH "/sd/esplay/smsplusgx.cfg"
#define ROM_PATH_MAX 256

static const char *TAG = "sms-config";

const char *g_sms_rom_path = "";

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

static void make_dirs(void) {
  mkdir(CONFIG_DIR, 0777);
  mkdir(DATA_DIR, 0777);
  mkdir(SMS_DIR, 0777);
  mkdir(GG_DIR, 0777);
}

void sms_config_load(void) {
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

  make_dirs();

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
  g_sms_rom_path = rom_path;
  ESP_LOGI(TAG, "config: volume=%d brightness=%d scale=%d rom=%s", volume,
           brightness, scale, rom_path);
}

int sms_config_save(void) {
  make_dirs();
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

const char *sms_config_rom(void) { return rom_path; }

void sms_config_set_rom(const char *path) {
  snprintf(rom_path, sizeof(rom_path), "%s", path ? path : "");
  g_sms_rom_path = rom_path;
}

int sms_config_volume(void) { return volume; }
void sms_config_set_volume(int v) { volume = clamp_int(v, 0, 100); }
int sms_config_brightness(void) { return brightness; }
void sms_config_set_brightness(int v) { brightness = clamp_int(v, 1, 100); }
int sms_config_scale(void) { return scale; }
void sms_config_set_scale(int v) { scale = clamp_int(v, 0, 2); }

int sms_build_save_path(const char *rp, const char *suffix, char *out,
                        size_t out_len) {
  if (!rp || !rp[0] || !suffix || !out || out_len == 0)
    return -1;
  make_dirs();
  const char *slash = strrchr(rp, '/');
  const char *base = slash ? slash + 1 : rp;
  const char *dot = strrchr(base, '.');
  char ext[8] = "sms";
  if (dot && dot[1]) {
    size_t n = strlen(dot + 1);
    if (n >= sizeof(ext))
      n = sizeof(ext) - 1;
    for (size_t i = 0; i < n; ++i) {
      char c = dot[1 + i];
      if (c >= 'A' && c <= 'Z')
        c = (char)(c - 'A' + 'a');
      ext[i] = c;
    }
    ext[n] = '\0';
  }
  const char *dir = (strcmp(ext, "gg") == 0) ? GG_DIR : SMS_DIR;
  int r = snprintf(out, out_len, "%s/%s%s", dir, base, suffix);
  return (r > 0 && (size_t)r < out_len) ? 0 : -1;
}
