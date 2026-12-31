/**
 * @file settings.c
 * @brief Settings and System Utilities for ESP-IDF 5.5.1
 */

#include "settings.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "nvs.h"
#include "nvs_flash.h"
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

static const char *TAG = "settings";
#define NVS_NAMESPACE "esplay"

typedef enum {
  TypeInt,
  TypeStr,
} KeyType;

static nvs_handle_t handle;
static bool settings_ready = false;

static const KeyType settings_types[SettingMax] = {
    TypeInt, TypeInt, TypeInt, TypeStr, TypeInt, TypeInt, TypeInt,
    TypeInt, TypeStr, TypeStr, TypeStr, TypeInt};

static const char *const settings_keys[SettingMax] = {
    "volume", "backlight", "playmode", "rom_name", "scale",
    "wifi", "scale_alg", "wifi_mode", "wifi_pass", "wifi_ssid",
    "wifi_sta_pass", "file_server"};

static bool valid_int_setting(Setting setting) {
  return setting >= 0 && setting < SettingMax &&
         settings_types[setting] == TypeInt;
}

static bool valid_str_setting(Setting setting) {
  return setting >= 0 && setting < SettingMax &&
         settings_types[setting] == TypeStr;
}

int settings_init(void) {
  if (settings_ready)
    return 0;

  esp_err_t err = nvs_flash_init();
  if (err == ESP_ERR_NVS_NO_FREE_PAGES ||
      err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    ESP_ERROR_CHECK(nvs_flash_erase());
    err = nvs_flash_init();
  }

  if (err != ESP_OK) {
    ESP_LOGE(TAG, "NVS init failed: %s", esp_err_to_name(err));
    return -1;
  }

  err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "NVS open failed: %s", esp_err_to_name(err));
    return -1;
  }

  settings_ready = true;
  return 0;
}

void settings_deinit(void) {
  if (!settings_ready)
    return;
  nvs_close(handle);
  settings_ready = false;
}

int settings_load(Setting setting, int32_t *value_out) {
  if (!settings_ready || !value_out || !valid_int_setting(setting))
    return -1;

  esp_err_t err = nvs_get_i32(handle, settings_keys[setting], value_out);
  return (err == ESP_OK) ? 0 : -1;
}

int settings_save(Setting setting, int32_t value) {
  if (!settings_ready || !valid_int_setting(setting))
    return -1;

  esp_err_t err = nvs_set_i32(handle, settings_keys[setting], value);
  if (err != ESP_OK)
    return -1;

  return (nvs_commit(handle) == ESP_OK) ? 0 : -1;
}

char *settings_load_str(Setting setting) {
  if (!settings_ready || !valid_str_setting(setting))
    return NULL;

  size_t len = 0;
  if (nvs_get_str(handle, settings_keys[setting], NULL, &len) != ESP_OK ||
      len == 0)
    return NULL;

  char *value_out = malloc(len);
  if (!value_out)
    return NULL;

  if (nvs_get_str(handle, settings_keys[setting], value_out, &len) != ESP_OK) {
    free(value_out);
    return NULL;
  }

  return value_out;
}

int settings_save_str(Setting setting, const char *value) {
  if (!settings_ready || !value || !valid_str_setting(setting))
    return -1;

  esp_err_t err = nvs_set_str(handle, settings_keys[setting], value);
  if (err != ESP_OK)
    return -1;

  return (nvs_commit(handle) == ESP_OK) ? 0 : -1;
}

void system_application_set(int slot) {
  if (slot < 0)
    return;
  const esp_partition_t *partition = esp_partition_find_first(
      ESP_PARTITION_TYPE_APP, (esp_partition_subtype_t)(ESP_PARTITION_SUBTYPE_APP_OTA_MIN + slot),
      NULL);

  if (partition != NULL) {
    esp_err_t err = esp_ota_set_boot_partition(partition);
    if (err != ESP_OK) {
      ESP_LOGE(TAG, "OTA boot partition set failed: %s", esp_err_to_name(err));
    }
  }
}

char *system_util_GetFileName(const char *path) {
  if (!path)
    return NULL;
  const char *last_slash = strrchr(path, '/');
  const char *start = (last_slash) ? last_slash + 1 : path;
  return strdup(start);
}

char *system_util_GetFileExtenstion(const char *path) {
  if (!path)
    return NULL;
  const char *last_dot = strrchr(path, '.');
  if (!last_dot)
    return strdup("");
  return strdup(last_dot);
}

char *system_util_GetFileNameWithoutExtension(const char *path) {
  char *full_name = system_util_GetFileName(path);
  if (!full_name)
    return NULL;
  char *last_dot = strrchr(full_name, '.');
  if (last_dot)
    *last_dot = '\0';
  return full_name;
}
