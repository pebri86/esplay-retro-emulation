#include "power.h"
#include "driver/gpio.h"
#include "driver/rtc_io.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "gamepad.h"

static const char *TAG = "power";

static bool input_battery_initialized = false;
static float adc_value = 0.0f;
static float forced_adc_value = 0.0f;
static bool battery_monitor_enabled = true;
static SemaphoreHandle_t battery_mutex = NULL;

static adc_oneshot_unit_handle_t adc1_handle = NULL;
static adc_cali_handle_t adc1_cali_handle = NULL;
static bool do_calibration = false;

typedef struct {
  int mv;
  int percent;
} battery_point_t;

static const battery_point_t battery_curve[] = {
    {4200, 100}, {4100, 90}, {4000, 80}, {3950, 70}, {3900, 60},
    {3850, 50},  {3800, 40}, {3750, 30}, {3700, 20}, {3650, 15},
    {3600, 10},  {3500, 5},  {3400, 2},  {3300, 0},
};

static int battery_percent_from_mv(int mv) {
  const int points = sizeof(battery_curve) / sizeof(battery_curve[0]);
  if (mv >= battery_curve[0].mv)
    return 100;
  if (mv <= battery_curve[points - 1].mv)
    return 0;

  for (int i = 0; i < points - 1; ++i) {
    if (mv <= battery_curve[i].mv && mv >= battery_curve[i + 1].mv) {
      int hi_mv = battery_curve[i].mv;
      int lo_mv = battery_curve[i + 1].mv;
      int hi_pct = battery_curve[i].percent;
      int lo_pct = battery_curve[i + 1].percent;
      if (hi_mv == lo_mv)
        return hi_pct;
      return lo_pct + ((mv - lo_mv) * (hi_pct - lo_pct)) / (hi_mv - lo_mv);
    }
  }
  return 0;
}

void system_sleep(void) {
  ESP_LOGI(TAG, "Preparing for deep sleep");

  input_gamepad_state joystick;
  gamepad_read(&joystick);
  while (joystick.values[GAMEPAD_INPUT_MENU]) {
    vTaskDelay(pdMS_TO_TICKS(10));
    gamepad_read(&joystick);
  }

  rtc_gpio_init(MENU);
  rtc_gpio_set_direction(MENU, RTC_GPIO_MODE_INPUT_ONLY);
  rtc_gpio_pullup_en(MENU);
  rtc_gpio_pulldown_dis(MENU);

  esp_err_t err = esp_sleep_enable_ext0_wakeup(MENU, 0);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "Sleep config failed: %s", esp_err_to_name(err));
    return;
  }

  esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_ON);
  vTaskDelay(pdMS_TO_TICKS(100));
  esp_deep_sleep_start();
}

void esplay_system_init(void) {
  gpio_config_t led_cfg = {
      .pin_bit_mask = (1ULL << LED1),
      .mode = GPIO_MODE_OUTPUT,
      .pull_up_en = GPIO_PULLUP_DISABLE,
      .pull_down_en = GPIO_PULLDOWN_DISABLE,
      .intr_type = GPIO_INTR_DISABLE,
  };
  gpio_config(&led_cfg);
  gpio_set_level(LED1, 0);

  if (rtc_gpio_is_valid_gpio(MENU)) {
    rtc_gpio_deinit(MENU);
  }
}

void system_led_set(int state) { gpio_set_level(LED1, state); }

charging_state getChargeStatus(void) {
  if (!gpio_get_level(USB_PLUG_PIN))
    return NO_CHRG;
  if (!gpio_get_level(CHRG_STATE_PIN))
    return CHARGING;
  return FULL_CHARGED;
}

static void battery_monitor_task(void *pvParameters) {
  bool led_state = false;
  int fullCtr = 0;
  bool fixFull = false;

  while (true) {
    if (battery_monitor_enabled) {
      battery_state battery;
      if (battery_level_read(&battery)) {
        if (battery.percentage < 2) {
          led_state = !led_state;
          system_led_set(led_state);
        } else {
          charging_state chrg = battery.state;
          if (chrg == FULL_CHARGED || fixFull) {
            if (fullCtr < 32)
              fullCtr++;
            if (fullCtr >= 32)
              fixFull = true;
            system_led_set(0);
          } else if (chrg == CHARGING) {
            fullCtr = 0;
            fixFull = false;
            system_led_set(1);
          } else {
            system_led_set(0);
          }
        }
      }
    }
    vTaskDelay(pdMS_TO_TICKS(500));
  }
}

void battery_level_init(void) {
  if (input_battery_initialized)
    return;

  gpio_config_t input_io_cfg = {
      .pin_bit_mask = (1ULL << USB_PLUG_PIN) | (1ULL << CHRG_STATE_PIN),
      .mode = GPIO_MODE_INPUT,
      .pull_up_en = GPIO_PULLUP_ENABLE,
      .pull_down_en = GPIO_PULLDOWN_DISABLE,
      .intr_type = GPIO_INTR_DISABLE,
  };
  gpio_config(&input_io_cfg);

  adc_oneshot_unit_init_cfg_t init_config1 = {
      .unit_id = ADC_UNIT_1,
      .ulp_mode = ADC_ULP_MODE_DISABLE,
  };
  esp_err_t err = adc_oneshot_new_unit(&init_config1, &adc1_handle);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "ADC init failed: %s", esp_err_to_name(err));
    return;
  }

  adc_oneshot_chan_cfg_t config = {
      .bitwidth = ADC_BITWIDTH_DEFAULT,
      .atten = ADC_ATTEN_DB_12,
  };
  err = adc_oneshot_config_channel(adc1_handle, ADC_PIN, &config);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "ADC channel config failed: %s", esp_err_to_name(err));
    adc_oneshot_del_unit(adc1_handle);
    adc1_handle = NULL;
    return;
  }

  adc_cali_line_fitting_config_t cali_config = {
      .unit_id = ADC_UNIT_1,
      .atten = ADC_ATTEN_DB_12,
      .bitwidth = ADC_BITWIDTH_DEFAULT,
  };
  if (adc_cali_create_scheme_line_fitting(&cali_config, &adc1_cali_handle) ==
      ESP_OK) {
    do_calibration = true;
  }

  if (battery_mutex == NULL) {
    battery_mutex = xSemaphoreCreateMutex();
  }

  input_battery_initialized = true;
  xTaskCreatePinnedToCore(&battery_monitor_task, "bat_task", 2560, NULL, 5,
                          NULL, 1);
}

bool battery_level_read(battery_state *out_state) {
  if (!out_state)
    return false;

  out_state->millivolts = 0;
  out_state->percentage = 0;
  out_state->state = NO_CHRG;

  if (!input_battery_initialized || !adc1_handle)
    return false;

  const int sampleCount = 8;
  int total_voltage_mv = 0;
  int valid_samples = 0;

  for (int i = 0; i < sampleCount; ++i) {
    int raw = 0;
    if (adc_oneshot_read(adc1_handle, ADC_PIN, &raw) != ESP_OK)
      continue;

    int voltage_mv = 0;
    if (do_calibration && adc1_cali_handle) {
      if (adc_cali_raw_to_voltage(adc1_cali_handle, raw, &voltage_mv) != ESP_OK)
        voltage_mv = (raw * 3300) / 4095;
    } else {
      voltage_mv = (raw * 3300) / 4095;
    }
    total_voltage_mv += voltage_mv;
    valid_samples++;
  }

  if (valid_samples == 0)
    return false;

  float adcSample = (total_voltage_mv / (float)valid_samples) / 1000.0f;

  if (battery_mutex)
    xSemaphoreTake(battery_mutex, portMAX_DELAY);

  if (adc_value == 0.0f)
    adc_value = adcSample;
  else
    adc_value = (adc_value * 0.9f) + (adcSample * 0.1f);

  float Vs = (forced_adc_value > 0.0f) ? forced_adc_value : (adc_value * 2.0f);

  if (battery_mutex)
    xSemaphoreGive(battery_mutex);

  int mv = (int)(Vs * 1000.0f);
  out_state->millivolts = mv;
  out_state->percentage = battery_percent_from_mv(mv);
  out_state->state = getChargeStatus();
  return true;
}

void battery_level_force_voltage(float volts) {
  if (battery_mutex)
    xSemaphoreTake(battery_mutex, portMAX_DELAY);
  forced_adc_value = volts;
  if (battery_mutex)
    xSemaphoreGive(battery_mutex);
}

void battery_monitor_enabled_set(int value) {
  battery_monitor_enabled = (bool)value;
}
