#include "audio.h"
#include "driver/gpio.h"
#include "driver/i2s_std.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "settings.h"
#include <stdbool.h>
#include <stdlib.h>

#define I2S_BCK 26
#define I2S_WS 25
#define I2S_DOUT 19
#define AMP_SHDN 4

static const char *TAG = "hal-audio";

static i2s_chan_handle_t tx_handle = NULL;
static float Volume = 0.30f;
static int volumeLevel = 30;
static bool audio_initialized = false;
static bool audio_running = false;

int audio_volume_get(void) { return volumeLevel; }

void audio_volume_set(int value) {
  if (value > VOLUME_LEVEL_COUNT)
    value = VOLUME_LEVEL_COUNT;
  if (value < 0)
    value = 0;

  volumeLevel = value;
  Volume = (float)(volumeLevel * 10) * 0.001f;

  if (volumeLevel == 0) {
    audio_amp_disable();
  }
}

void audio_init(int sample_rate) {
  if (audio_initialized) {
    return;
  }

  gpio_config_t amp_cfg = {
      .pin_bit_mask = (1ULL << AMP_SHDN),
      .mode = GPIO_MODE_OUTPUT,
      .pull_up_en = GPIO_PULLUP_DISABLE,
      .pull_down_en = GPIO_PULLDOWN_DISABLE,
      .intr_type = GPIO_INTR_DISABLE,
  };
  gpio_config(&amp_cfg);
  gpio_set_level(AMP_SHDN, 0);

  i2s_chan_config_t chan_cfg =
      I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM, I2S_ROLE_MASTER);
  chan_cfg.dma_desc_num = 12;
  chan_cfg.dma_frame_num = 512;
  chan_cfg.auto_clear = true;

  esp_err_t err = i2s_new_channel(&chan_cfg, &tx_handle, NULL);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "i2s_new_channel failed: %s", esp_err_to_name(err));
    return;
  }

  i2s_std_config_t std_cfg = {
      .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(sample_rate),
      .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(
          I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
      .gpio_cfg =
          {
              .mclk = I2S_GPIO_UNUSED,
              .bclk = I2S_BCK,
              .ws = I2S_WS,
              .dout = I2S_DOUT,
              .din = I2S_GPIO_UNUSED,
              .invert_flags = {.mclk_inv = false,
                               .bclk_inv = false,
                               .ws_inv = false},
          },
  };

  err = i2s_channel_init_std_mode(tx_handle, &std_cfg);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "i2s_channel_init_std_mode failed: %s",
             esp_err_to_name(err));
    return;
  }

  err = i2s_channel_enable(tx_handle);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "i2s_channel_enable failed: %s", esp_err_to_name(err));
    return;
  }

  audio_initialized = true;
  audio_running = true;

  int32_t vol = volumeLevel;
  settings_load(SettingAudioVolume, &vol);
  audio_volume_set((int)vol);
  if (volumeLevel != 0) {
    audio_amp_enable();
  }
}

void audio_submit(int16_t *stereoAudioBuffer, int frameCount) {
  if (!audio_initialized || !audio_running || volumeLevel == 0 ||
      !stereoAudioBuffer || frameCount <= 0) {
    return;
  }

  int sampleCount = frameCount * 2;
  for (int i = 0; i < sampleCount; ++i) {
    stereoAudioBuffer[i] = (int16_t)(stereoAudioBuffer[i] * Volume);
  }

  size_t len = (size_t)sampleCount * sizeof(int16_t);
  size_t written = 0;
  i2s_channel_write(tx_handle, stereoAudioBuffer, len, &written,
                    portMAX_DELAY);
}

void audio_terminate(void) {
  if (!audio_initialized)
    return;
  audio_amp_disable();
  if (audio_initialized && audio_running) {
    i2s_channel_disable(tx_handle);
    audio_running = false;
  }
}

void audio_resume(void) {
  if (!audio_initialized)
    return;
  if (!audio_running) {
    if (i2s_channel_enable(tx_handle) == ESP_OK) {
      audio_running = true;
    }
  }
  if (volumeLevel != 0) {
    audio_amp_enable();
  }
}

void audio_amp_enable(void) {
  if (!audio_initialized)
    return;
  gpio_set_level(AMP_SHDN, 1);
}

void audio_amp_disable(void) {
  if (!audio_initialized)
    return;
  gpio_set_level(AMP_SHDN, 0);
}
