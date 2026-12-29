#include "launcher.h"
#include "appfs.h"
#include "esp_app_desc.h"
#include "esp_err.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "file_server.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "gamepad.h"
#include "lcd.h"
#include "lvgl.h"
#include "power.h"
#include "sdcard.h"
#include "screenshot.h"
#include "sdkconfig.h"
#include "settings.h"
#include "ui.h"
#include <stdio.h>
#include <string.h>

static const char *TAG = "launcher";

#define ESPLAY_MAX_STA_CONN 2
#define LVGL_TICK_PERIOD_MS 2
#define TICK_INTERVAL_MS 500

#if CONFIG_ESP_GTK_REKEYING_ENABLE
#define ESPLAY_GTK_REKEY_INTERVAL CONFIG_ESP_GTK_REKEYING_INTERVAL
#else
#define ESPLAY_GTK_REKEY_INTERVAL 0
#endif

static esp_lcd_panel_handle_t panel_handle = NULL;
static lv_display_t *display = NULL;
static lv_group_t *input_group = NULL;
static lv_obj_t *main_screen = NULL;
static int32_t brightness = 70;
static int32_t volume = 25;
static bool wifi_enabled = false;
static bool wifi_initialized = false;
static bool sdcard_ready = false;
static uint32_t last_key = 0;
static volatile bool screenshot_invalidated = false;

static void launcher_screenshot_trigger(void) {
  screenshot_invalidated = true;
}

int32_t launcher_brightness_get(void) { return brightness; }

void launcher_brightness_set(int32_t value) {
  if (value < 10)
    value = 10;
  if (value > 100)
    value = 100;
  brightness = value;
  lcd_set_brightness((uint8_t)brightness);
  settings_save(SettingBacklight, brightness);
}

int32_t launcher_volume_get(void) { return volume; }

void launcher_volume_set(int32_t value) {
  if (value < 0)
    value = 0;
  if (value > 100)
    value = 100;
  volume = value;
  settings_save(SettingAudioVolume, volume);
}

bool launcher_wifi_get(void) { return wifi_enabled; }
bool launcher_sdcard_mounted(void) { return sdcard_ready; }

const char *launcher_version(void) {
  const esp_app_desc_t *desc = esp_app_get_description();
  if (desc && desc->version[0] != '\0')
    return desc->version;
  return "3.0";
}

static void wifi_event_handler(void *arg, esp_event_base_t event_base,
                               int32_t event_id, void *event_data) {
  if (event_id == WIFI_EVENT_AP_STACONNECTED) {
    wifi_event_ap_staconnected_t *event =
        (wifi_event_ap_staconnected_t *)event_data;
    ESP_LOGI(TAG, "station " MACSTR " join, AID=%d", MAC2STR(event->mac),
             event->aid);
  } else if (event_id == WIFI_EVENT_AP_STADISCONNECTED) {
    wifi_event_ap_stadisconnected_t *event =
        (wifi_event_ap_stadisconnected_t *)event_data;
    ESP_LOGI(TAG, "station " MACSTR " leave, AID=%d, reason=%d",
             MAC2STR(event->mac), event->aid, event->reason);
  }
}

static esp_err_t netif_ensure_init(void) {
  static bool netif_initialized = false;
  if (netif_initialized)
    return ESP_OK;

  esp_err_t err = esp_netif_init();
  if (err != ESP_OK && err != ESP_ERR_INVALID_STATE)
    return err;

  err = esp_event_loop_create_default();
  if (err != ESP_OK && err != ESP_ERR_INVALID_STATE)
    return err;

  netif_initialized = true;
  return ESP_OK;
}

static esp_err_t wifi_init_once(void) {
  if (wifi_initialized)
    return ESP_OK;

  esp_err_t err = netif_ensure_init();
  if (err != ESP_OK)
    return err;

  if (!esp_netif_create_default_wifi_ap())
    return ESP_FAIL;

  wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
  err = esp_wifi_init(&cfg);
  if (err != ESP_OK)
    return err;

  err = esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                            &wifi_event_handler, NULL, NULL);
  if (err != ESP_OK)
    return err;

  wifi_config_t wifi_config = {
      .ap =
          {
              .ssid = ESPLAY_WIFI_SSID,
              .ssid_len = strlen(ESPLAY_WIFI_SSID),
              .channel = ESPLAY_WIFI_CHANNEL,
              .password = ESPLAY_WIFI_PASS,
              .max_connection = ESPLAY_MAX_STA_CONN,
#ifdef CONFIG_ESP_WIFI_SOFTAP_SAE_SUPPORT
              .authmode = WIFI_AUTH_WPA3_PSK,
              .sae_pwe_h2e = WPA3_SAE_PWE_BOTH,
#else
              .authmode = WIFI_AUTH_WPA2_PSK,
#endif
              .pmf_cfg =
                  {
                      .required = true,
                  },
#ifdef CONFIG_ESP_WIFI_BSS_MAX_IDLE_SUPPORT
              .bss_max_idle_cfg =
                  {
                      .period = WIFI_AP_DEFAULT_MAX_IDLE_PERIOD,
                      .protected_keep_alive = 1,
                  },
#endif
              .gtk_rekey_interval = ESPLAY_GTK_REKEY_INTERVAL,
          },
  };
  if (strlen(ESPLAY_WIFI_PASS) == 0)
    wifi_config.ap.authmode = WIFI_AUTH_OPEN;

  err = esp_wifi_set_mode(WIFI_MODE_AP);
  if (err != ESP_OK)
    return err;

  err = esp_wifi_set_config(WIFI_IF_AP, &wifi_config);
  if (err != ESP_OK)
    return err;

  wifi_initialized = true;
  return ESP_OK;
}

static esp_err_t wifi_apply(bool enable) {
  esp_err_t err = wifi_init_once();
  if (err != ESP_OK)
    return err;

  if (enable) {
    err = esp_wifi_start();
  } else {
    err = esp_wifi_stop();
    if (err == ESP_ERR_WIFI_NOT_STARTED || err == ESP_ERR_WIFI_NOT_INIT)
      err = ESP_OK;
  }
  if (err == ESP_OK)
    wifi_enabled = enable;
  return err;
}

bool launcher_wifi_toggle(void) {
  bool target = !wifi_enabled;
  esp_err_t err = wifi_apply(target);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "Wi-Fi %s failed: %s", target ? "start" : "stop",
             esp_err_to_name(err));
    ui_show_error("Wi-Fi Error", esp_err_to_name(err));
    return wifi_enabled;
  }
  settings_save(SettingWifi, wifi_enabled ? 1 : 0);
  ESP_LOGI(TAG, "Wi-Fi AP %s (SSID: %s)", wifi_enabled ? "started" : "stopped",
           ESPLAY_WIFI_SSID);
  return wifi_enabled;
}

void launcher_launch_app(const char *name, appfs_handle_t fd) {
  if (!appfsFdValid(fd) && name)
    fd = appfsOpen(name);
  if (fd == APPFS_INVALID_FD) {
    ui_show_error("Launch Failed", "Application not found on AppFS.");
    return;
  }

  ESP_LOGI(TAG, "Launching app '%s' fd=%d", name ? name : "?", fd);
  ui_show_launching(name ? name : "Application");
  vTaskDelay(pdMS_TO_TICKS(120));

  if (!appfsBootSelect(fd, NULL)) {
    ESP_LOGE(TAG, "appfsBootSelect failed for fd=%d", fd);
    ui_show_error("Launch Failed", "Unable to boot the selected application.");
    return;
  }

  ESP_LOGI(TAG, "Boot select set, entering deep sleep");
  esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_SLOW_MEM, ESP_PD_OPTION_ON);
  esp_sleep_enable_timer_wakeup(100);
  esp_deep_sleep_start();
}

void launcher_power_off(void) {
  lcd_set_brightness(0);
  system_led_set(0);
  system_sleep();
  lcd_set_brightness((uint8_t)brightness);
}

static void lvgl_flush_done_cb(void *ctx) {
  lv_display_flush_ready((lv_display_t *)ctx);
}

static void lvgl_flush_cb(lv_display_t *disp, const lv_area_t *area,
                          uint8_t *px_map) {
  lv_draw_sw_rgb565_swap(px_map, lv_area_get_size(area));
  if (lcd_draw(panel_handle, area->x1, area->y1, area->x2 + 1, area->y2 + 1,
               px_map) != ESP_OK) {
    lv_display_flush_ready(disp);
  }
}

static void lv_keypad_read(lv_indev_t *indev, lv_indev_data_t *data) {
  input_gamepad_state gp;
  gamepad_read(&gp);

  uint32_t key = 0;
  if (gp.values[GAMEPAD_INPUT_UP])
    key = LV_KEY_UP;
  else if (gp.values[GAMEPAD_INPUT_DOWN])
    key = LV_KEY_DOWN;
  else if (gp.values[GAMEPAD_INPUT_LEFT])
    key = LV_KEY_LEFT;
  else if (gp.values[GAMEPAD_INPUT_RIGHT])
    key = LV_KEY_RIGHT;
  else if (gp.values[GAMEPAD_INPUT_A] || gp.values[GAMEPAD_INPUT_START])
    key = LV_KEY_ENTER;
  else if (gp.values[GAMEPAD_INPUT_B])
    key = LV_KEY_ESC;
  else if (gp.values[GAMEPAD_INPUT_MENU])
    key = LV_KEY_HOME;
  else if (gp.values[GAMEPAD_INPUT_L])
    key = LV_KEY_PREV;
  else if (gp.values[GAMEPAD_INPUT_R])
    key = LV_KEY_NEXT;

  if (key != 0) {
    last_key = key;
    data->key = key;
    data->state = LV_INDEV_STATE_PRESSED;
  } else {
    data->key = last_key;
    data->state = LV_INDEV_STATE_RELEASED;
  }
}

static void increase_lvgl_tick(void *arg) {
  lv_tick_inc(LVGL_TICK_PERIOD_MS);
}

static void load_settings(void) {
  if (settings_init() != 0) {
    ESP_LOGW(TAG, "Settings init failed, using defaults");
  }

  int32_t value = 0;
  if (settings_load(SettingBacklight, &value) == 0 && value >= 10 &&
      value <= 100) {
    brightness = value;
  } else {
    brightness = 70;
    settings_save(SettingBacklight, brightness);
  }

  if (settings_load(SettingAudioVolume, &value) == 0 && value >= 0 &&
      value <= 100) {
    volume = value;
  } else {
    volume = 25;
    settings_save(SettingAudioVolume, volume);
  }

  if (settings_load(SettingWifi, &value) == 0) {
    wifi_enabled = (value != 0);
  } else {
    wifi_enabled = true;
    settings_save(SettingWifi, 1);
  }
}

static void init_system_components(void) {
  load_settings();

  esplay_system_init();
  battery_level_init();
  lcd_init(&panel_handle);
  lcd_set_brightness((uint8_t)brightness);
  gamepad_init();

  ESP_ERROR_CHECK(appfsInit(APPFS_PART_TYPE, APPFS_PART_SUBTYPE));

  esp_err_t err = sdcard_open("/sd");
  sdcard_ready = (err == ESP_OK);
  if (!sdcard_ready)
    ESP_LOGW(TAG, "SD card not mounted (%s)", esp_err_to_name(err));
}

static void init_lvgl_display(void) {
  lv_init();

  display = lv_display_create(LCD_WIDTH, LCD_HEIGHT);
  static lv_color_t buf1[LCD_HEIGHT * LCD_WIDTH / 10];
  static lv_color_t buf2[LCD_HEIGHT * LCD_WIDTH / 10];
  lv_display_set_buffers(display, buf1, buf2, sizeof(buf1),
                         LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_display_set_flush_cb(display, lvgl_flush_cb);
  lv_display_set_default(display);
  lcd_set_flush_done_cb(lvgl_flush_done_cb, display);

  lv_indev_t *indev = lv_indev_create();
  if (!indev) {
    ESP_LOGE(TAG, "Failed to create LVGL input device");
    return;
  }
  lv_indev_set_type(indev, LV_INDEV_TYPE_KEYPAD);
  lv_indev_set_read_cb(indev, lv_keypad_read);

  const esp_timer_create_args_t lvgl_tick_timer_args = {
      .callback = &increase_lvgl_tick, .name = "lvgl_tick"};
  esp_timer_handle_t lvgl_tick_timer = NULL;
  ESP_ERROR_CHECK(esp_timer_create(&lvgl_tick_timer_args, &lvgl_tick_timer));
  ESP_ERROR_CHECK(
      esp_timer_start_periodic(lvgl_tick_timer, LVGL_TICK_PERIOD_MS * 1000));

  main_screen = lv_obj_create(NULL);
  lv_screen_load(main_screen);

  input_group = lv_group_create();
  lv_indev_set_group(indev, input_group);

  ui_init(main_screen, input_group);
}

static void init_network(void) {
  esp_err_t err = netif_ensure_init();
  if (err != ESP_OK)
    ESP_LOGW(TAG, "Network stack init failed: %s", esp_err_to_name(err));

  err = start_file_server("/sd");
  if (err != ESP_OK && err != ESP_ERR_INVALID_STATE)
    ESP_LOGW(TAG, "File server start failed: %s", esp_err_to_name(err));

  if (wifi_enabled) {
    err = wifi_apply(true);
    if (err != ESP_OK) {
      ESP_LOGE(TAG, "Wi-Fi AP start failed: %s", esp_err_to_name(err));
      wifi_enabled = false;
      ui_show_error("Wi-Fi Error", esp_err_to_name(err));
    } else {
      ESP_LOGI(TAG, "Wi-Fi AP started: SSID %s, http://192.168.4.1",
               ESPLAY_WIFI_SSID);
    }
  }
}

static void run_main_loop(void) {
  TickType_t last_ui_tick = xTaskGetTickCount();
  while (1) {
    if (screenshot_invalidated) {
      screenshot_invalidated = false;
      lv_obj_invalidate(lv_screen_active());
    }
    uint32_t time_till_next = lv_timer_handler();
    uint32_t delay = time_till_next > 10 ? 10 : time_till_next;
    if (delay < 2)
      delay = 2;
    vTaskDelay(pdMS_TO_TICKS(delay));

    TickType_t now = xTaskGetTickCount();
    if ((now - last_ui_tick) >= pdMS_TO_TICKS(TICK_INTERVAL_MS)) {
      ui_tick();
      last_ui_tick = now;
    }
  }
}

void app_main(void) {
  init_system_components();
  init_lvgl_display();
  screenshot_init();
  screenshot_set_trigger_cb(launcher_screenshot_trigger);
  init_network();
  run_main_loop();
}
