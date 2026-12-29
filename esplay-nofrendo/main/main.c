#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "nvs_flash.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "nofrendo.h"
#include "nes.h"

#include "audio.h"
#include "config.h"
#include "display_nes.h"
#include "screenshot.h"
#include "gamepad.h"
#include "menu.h"
#include "power.h"
#include "sdcard.h"
#include "settings.h"

const char *SD_BASE_PATH = "/sd";
static const char *TAG = "nes-main";

static uint8_t *nes_rom_data = NULL;

char *osd_getromdata(void) {
  printf("Initialized. ROM@%p\n", nes_rom_data);
  return (char *)nes_rom_data;
}

static void exit_to_launcher(void) {
  audio_terminate();
  display_clear(0);
  display_flush();
  esp_restart();
}

void app_main(void) {
  printf("ESPlay NoFrendo (%s %s).\n", __DATE__, __TIME__);

  settings_init();
  esplay_system_init();
  battery_level_init();
  gamepad_init();
  display_init();
  screenshot_init();

  esp_err_t sd_err = sdcard_open(SD_BASE_PATH);
  if (sd_err != ESP_OK) {
    ESP_LOGW(TAG, "SD card mount failed: %s", esp_err_to_name(sd_err));
  }

  nf_config_load();
  display_set_brightness(nf_config_brightness());

  char *romPath = rom_select_menu();
  if (!romPath) {
    exit_to_launcher();
    return;
  }

  nf_config_set_rom(romPath);
  nf_config_save();

  audio_init(32000);
  audio_volume_set(nf_config_volume());

  size_t romSize = sdcard_get_filesize(romPath);
  if (romSize == 0) {
    ESP_LOGE(TAG, "Failed to stat ROM: %s", romPath);
    free(romPath);
    exit_to_launcher();
    return;
  }

  nes_rom_data = heap_caps_malloc(romSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!nes_rom_data) {
    nes_rom_data = heap_caps_malloc(romSize, MALLOC_CAP_8BIT);
  }
  if (!nes_rom_data) {
    ESP_LOGE(TAG, "Failed to allocate ROM buffer (%u bytes)",
             (unsigned)romSize);
    free(romPath);
    exit_to_launcher();
    return;
  }

  size_t copied = sdcard_copy_file_to_memory(romPath, nes_rom_data);
  if (copied != romSize) {
    ESP_LOGW(TAG, "ROM copy short: %u/%u", (unsigned)copied,
             (unsigned)romSize);
  }

  ESP_LOGI(TAG, "Selected ROM: %s (%u bytes)", romPath, (unsigned)romSize);

  char *args[1] = {romPath};
  nofrendo_main(1, args);

  printf("NoFrendo exited.\n");
  free(romPath);
  exit_to_launcher();
}
