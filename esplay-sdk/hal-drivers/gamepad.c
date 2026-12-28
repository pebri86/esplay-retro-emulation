#include "gamepad.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *TAG = "hal-gamepad";

static gpio_num_t i2c_gpio_sda = I2C_SDA;
static gpio_num_t i2c_gpio_scl = I2C_SCL;
static uint32_t i2c_frequency = I2C_MASTER_FREQUENCY;
static i2c_port_t i2c_port_num = I2C_PORT;

static i2c_master_bus_handle_t bus_handle = NULL;
static i2c_master_dev_handle_t dev_handle = NULL;
#ifdef CONFIG_ESPLAY20_HW
static adc_oneshot_unit_handle_t adc1_handle = NULL;
#endif

static volatile bool input_task_is_running = false;
static volatile input_gamepad_state gamepad_state;
static uint8_t debounce_history[GAMEPAD_INPUT_MAX];
static volatile bool input_gamepad_initialized = false;
static SemaphoreHandle_t xSemaphore = NULL;

#ifndef CONFIG_ESPLAY20_HW
static esp_err_t i2c_master_driver_initialize(void) {
  i2c_master_bus_config_t bus_config = {
      .clk_source = I2C_CLK_SRC_DEFAULT,
      .i2c_port = i2c_port_num,
      .scl_io_num = i2c_gpio_scl,
      .sda_io_num = i2c_gpio_sda,
      .glitch_ignore_cnt = 7,
      .flags.enable_internal_pullup = true,
  };
  esp_err_t err = i2c_new_master_bus(&bus_config, &bus_handle);
  if (err != ESP_OK)
    return err;

  i2c_device_config_t dev_config = {
      .dev_addr_length = I2C_ADDR_BIT_LEN_7,
      .device_address = I2C_ADDR_KEYPAD,
      .scl_speed_hz = i2c_frequency,
  };
  err = i2c_master_bus_add_device(bus_handle, &dev_config, &dev_handle);
  if (err != ESP_OK)
    return err;

  uint8_t port_config = 0xFF;
  err = i2c_master_transmit(dev_handle, &port_config, 1, 50);
  if (err != ESP_OK) {
    ESP_LOGW(TAG, "PCF8574 init write failed: %s", esp_err_to_name(err));
  }
  return ESP_OK;
}

static uint8_t i2c_keypad_read(void) {
  uint8_t data = 0xFF;
  if (!dev_handle)
    return data;

  esp_err_t err = i2c_master_receive(dev_handle, &data, 1, 20);
  if (err != ESP_OK) {
    static int read_err_logs = 0;
    if (read_err_logs < 3) {
      ESP_LOGW(TAG, "I2C read failed: %s", esp_err_to_name(err));
      read_err_logs++;
    }
    return 0xFF;
  }
  return data;
}
#endif

input_gamepad_state gamepad_input_read_raw(void) {
  input_gamepad_state state = {0};

#ifdef CONFIG_ESPLAY20_HW
  int joyX = 0, joyY = 0;
  if (adc1_handle) {
    adc_oneshot_read(adc1_handle, IO_X, &joyX);
    adc_oneshot_read(adc1_handle, IO_Y, &joyY);
  }

  if (joyX > 3072)
    state.values[GAMEPAD_INPUT_LEFT] = 1;
  else if (joyX < 1024)
    state.values[GAMEPAD_INPUT_RIGHT] = 1;

  if (joyY > 3072)
    state.values[GAMEPAD_INPUT_UP] = 1;
  else if (joyY < 1024)
    state.values[GAMEPAD_INPUT_DOWN] = 1;

  state.values[GAMEPAD_INPUT_SELECT] = !gpio_get_level(SELECT);
  state.values[GAMEPAD_INPUT_START] = !gpio_get_level(START);
  state.values[GAMEPAD_INPUT_A] = !gpio_get_level(A);
  state.values[GAMEPAD_INPUT_B] = !gpio_get_level(B);
#else
  uint8_t i2c_data = i2c_keypad_read();
  for (int i = 0; i < 8; ++i) {
    state.values[i] = ((i2c_data & (1 << i)) == 0) ? 1 : 0;
  }
#endif

  state.values[GAMEPAD_INPUT_MENU] = !gpio_get_level(MENU);
  state.values[GAMEPAD_INPUT_L] = !gpio_get_level(L_BTN);
  state.values[GAMEPAD_INPUT_R] = !gpio_get_level(R_BTN);

  return state;
}

static void input_task(void *arg) {
  input_task_is_running = true;
  memset(debounce_history, 0, sizeof(debounce_history));

  while (input_task_is_running) {
    input_gamepad_state raw_state = gamepad_input_read_raw();

    if (xSemaphoreTake(xSemaphore, pdMS_TO_TICKS(20)) == pdTRUE) {
      for (int i = 0; i < GAMEPAD_INPUT_MAX; ++i) {
        debounce_history[i] =
            (uint8_t)((debounce_history[i] << 1) | (raw_state.values[i] ? 1 : 0));
        uint8_t val = debounce_history[i] & 0x03;

        if (val == 0x00)
          gamepad_state.values[i] = 0;
        else if (val == 0x03)
          gamepad_state.values[i] = 1;
      }
      xSemaphoreGive(xSemaphore);
    }

    vTaskDelay(pdMS_TO_TICKS(10));
  }

  input_gamepad_initialized = false;
  vTaskDelete(NULL);
}

void gamepad_read(input_gamepad_state *out_state) {
  if (!out_state)
    return;

  memset(out_state, 0, sizeof(*out_state));
  if (!input_gamepad_initialized || !xSemaphore)
    return;

  if (xSemaphoreTake(xSemaphore, pdMS_TO_TICKS(20)) == pdTRUE) {
    *out_state = gamepad_state;
    xSemaphoreGive(xSemaphore);
  }
}

void gamepad_init(void) {
  if (xSemaphore == NULL) {
    xSemaphore = xSemaphoreCreateMutex();
  }
  if (xSemaphore == NULL)
    abort();

#ifdef CONFIG_ESPLAY20_HW
  adc_oneshot_unit_init_cfg_t init_config1 = {
      .unit_id = ADC_UNIT_1,
      .ulp_mode = ADC_ULP_MODE_DISABLE,
  };
  ESP_ERROR_CHECK(adc_oneshot_new_unit(&init_config1, &adc1_handle));

  adc_oneshot_chan_cfg_t adc_config = {
      .bitwidth = ADC_BITWIDTH_DEFAULT,
      .atten = ADC_ATTEN_DB_12,
  };
  ESP_ERROR_CHECK(adc_oneshot_config_channel(adc1_handle, IO_X, &adc_config));
  ESP_ERROR_CHECK(adc_oneshot_config_channel(adc1_handle, IO_Y, &adc_config));
#else
  esp_err_t err = i2c_master_driver_initialize();
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "I2C keypad init failed: %s", esp_err_to_name(err));
  }
#endif

  gpio_config_t btn_config = {
      .intr_type = GPIO_INTR_DISABLE,
      .mode = GPIO_MODE_INPUT,
      .pull_up_en = GPIO_PULLUP_DISABLE,
      .pull_down_en = GPIO_PULLDOWN_DISABLE,
      .pin_bit_mask = ((1ULL << L_BTN) | (1ULL << R_BTN) | (1ULL << MENU))};

#ifdef CONFIG_ESPLAY20_HW
  btn_config.pin_bit_mask |=
      ((1ULL << A) | (1ULL << B) | (1ULL << SELECT) | (1ULL << START));
  btn_config.pull_up_en = GPIO_PULLUP_ENABLE;
#endif

  gpio_config(&btn_config);

  memset((void *)&gamepad_state, 0, sizeof(gamepad_state));
  input_gamepad_initialized = true;

  xTaskCreatePinnedToCore(&input_task, "input_task", 1024 * 3, NULL, 5, NULL, 1);

  ESP_LOGI(TAG, "Gamepad initialized");
}

void input_gamepad_terminate(void) {
  input_task_is_running = false;
  vTaskDelay(pdMS_TO_TICKS(100));
  input_gamepad_initialized = false;

#ifndef CONFIG_ESPLAY20_HW
  if (dev_handle) {
    i2c_master_bus_rm_device(dev_handle);
    dev_handle = NULL;
  }
  if (bus_handle) {
    i2c_del_master_bus(bus_handle);
    bus_handle = NULL;
  }
#else
  if (adc1_handle) {
    adc_oneshot_del_unit(adc1_handle);
    adc1_handle = NULL;
  }
#endif

  if (xSemaphore) {
    vSemaphoreDelete(xSemaphore);
    xSemaphore = NULL;
  }
}
