#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "nvs_flash.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "shared.h"
#include "system.h"
#include "render.h"
#include "state.h"
#include "loadrom.h"

#include "audio.h"
#include "display_sms.h"
#include "gamepad.h"
#include "menu.h"
#include "power.h"
#include "sdcard.h"
#include "screenshot.h"
#include "settings.h"
#include "sms_config.h"
#include "soc/rtc_cntl_reg.h"

#define AUDIO_SAMPLE_RATE (32000)

const char *SD_BASE_PATH = "/sd";
static const char *TAG = "smsplusgx";

uint16_t palette[PALETTE_SIZE];
uint8_t *framebuffer[2];
int currentFramebuffer = 0;
static int16_t *audioBuffer = NULL;
static int audioBufferCount = 0;
volatile int showOverlay = 0;
static volatile bool videoTaskIsRunning = false;
static QueueHandle_t vidQueue = NULL;
static esplay_scale_option opt = SCALE_STRETCH;
static bool isGameGear = false;

static void SaveState(void);
static void LoadState(void);
static void PowerDown(void);
static void exit_to_launcher(void);
static void reboot_to_rom_menu(void);

void system_manage_sram(uint8 *sram, int slot, int mode) {
  (void)slot;
  if (!sram)
    return;
  char path[512];
  if (sms_build_save_path(sms_config_rom(), ".sav", path, sizeof(path)) != 0)
    return;
  if (mode == SRAM_SAVE) {
    FILE *f = fopen(path, "wb");
    if (f) {
      fwrite(sram, 0x8000, 1, f);
      fclose(f);
    }
  } else {
    FILE *f = fopen(path, "rb");
    if (f) {
      fread(sram, 0x8000, 1, f);
      fclose(f);
    }
  }
}

static void SaveState(void) {
  char path[512];
  if (sms_build_save_path(sms_config_rom(), ".state", path, sizeof(path)) != 0)
    return;
  FILE *f = fopen(path, "wb");
  if (!f) {
    ESP_LOGW(TAG, "SaveState: failed to open %s", path);
    return;
  }
  system_save_state(f);
  fclose(f);
}

static void LoadState(void) {
  char path[512];
  if (sms_build_save_path(sms_config_rom(), ".state", path, sizeof(path)) != 0)
    return;
  FILE *f = fopen(path, "rb");
  if (!f)
    return;
  system_load_state(f);
  fclose(f);
}

static void exit_to_launcher(void) {
  audio_terminate();
  system_manage_sram(cart.sram, SLOT_CART, SRAM_SAVE);
  display_clear(0);
  display_flush();
  esp_restart();
}

static void reboot_to_rom_menu(void) {
  audio_terminate();
  system_manage_sram(cart.sram, SLOT_CART, SRAM_SAVE);
  display_clear(0);
  display_flush();
  uint32_t rtc = REG_READ(RTC_CNTL_STORE0_REG);
  if ((rtc & 0xFF000000) == 0xA6000000)
    REG_WRITE(RTC_CNTL_STORE0_REG, 0xA5000000 | (rtc & 0xFF));
  esp_restart();
}

static void PowerDown(void) {
  void *param = (void *)1;
  audio_terminate();
  xQueueSend(vidQueue, &param, portMAX_DELAY);
  while (videoTaskIsRunning)
    vTaskDelay(pdMS_TO_TICKS(2));
  SaveState();
  system_manage_sram(cart.sram, SLOT_CART, SRAM_SAVE);
  display_clear(0);
  display_flush();
  system_sleep();
  esp_restart();
}

void videoTask(void *arg) {
  (void)arg;
  opt = (esplay_scale_option)sms_config_scale();
  videoTaskIsRunning = true;
  uint8_t *last_frame = NULL;
  void *param = NULL;

  while (1) {
    xQueuePeek(vidQueue, &param, portMAX_DELAY);
    if (param == (void *)1)
      break;

    if (param == (void *)2) {
      int ret = showMenu();
      switch (ret) {
      case MENU_SAVE_STATE:
        SaveState();
        break;
      case MENU_LOAD:
        LoadState();
        break;
      case MENU_SAVE_EXIT:
        SaveState();
        system_manage_sram(cart.sram, SLOT_CART, SRAM_SAVE);
        reboot_to_rom_menu();
        break;
      case MENU_RESET:
        system_reset();
        break;
      case MENU_EXIT:
        exit_to_launcher();
        break;
      default:
        break;
      }
      audio_resume();
      showOverlay = 0;
      if (last_frame) {
        render_copy_palette(palette);
        display_show_sms_frame(last_frame, palette, isGameGear, opt);
      }
      xQueueReceive(vidQueue, &param, portMAX_DELAY);
      continue;
    }

    render_copy_palette(palette);
    last_frame = (uint8_t *)param;
    display_show_sms_frame(last_frame, palette, isGameGear, opt);
    xQueueReceive(vidQueue, &param, portMAX_DELAY);
  }

  videoTaskIsRunning = false;
  vTaskDelete(NULL);
  while (1)
    vTaskDelay(pdMS_TO_TICKS(100));
}

void app_main(void) {
  printf("ESPlay SMS Plus GX (%s %s).\n", __DATE__, __TIME__);

  settings_init();
  esplay_system_init();
  battery_level_init();
  gamepad_init();
  display_init();
  screenshot_init();

  esp_err_t sd_err = sdcard_open(SD_BASE_PATH);
  if (sd_err != ESP_OK)
    ESP_LOGW(TAG, "SD card mount failed: %s", esp_err_to_name(sd_err));

  sms_config_load();
  display_set_brightness(sms_config_brightness());

  char *romPath = rom_select_menu();
  if (!romPath) {
    exit_to_launcher();
    return;
  }
  sms_config_set_rom(romPath);
  sms_config_save();

  audio_init(AUDIO_SAMPLE_RATE);
  audio_volume_set(sms_config_volume());

  size_t fb_size = 256 * 192;
  for (int i = 0; i < 2; ++i) {
    framebuffer[i] = heap_caps_malloc(fb_size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!framebuffer[i])
      framebuffer[i] = heap_caps_malloc(fb_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!framebuffer[i])
      framebuffer[i] = heap_caps_malloc(fb_size, MALLOC_CAP_8BIT);
    if (!framebuffer[i]) {
      ESP_LOGE(TAG, "Failed to allocate framebuffer %d", i);
      abort();
    }
    memset(framebuffer[i], 0, fb_size);
  }

  ESP_LOGI(TAG, "Loading ROM: %s", romPath);
  if (!load_rom(romPath)) {
    ESP_LOGE(TAG, "Failed to load ROM");
    free(romPath);
    exit_to_launcher();
    return;
  }
  free(romPath);

  isGameGear = (sms.console == CONSOLE_GG) || (sms.console == CONSOLE_GGMS);

  vidQueue = xQueueCreate(1, sizeof(void *));
  xTaskCreatePinnedToCore(videoTask, "videoTask", 4096, NULL, 4, NULL, 1);

  sms.use_fm = 0;
  bitmap.width = 256;
  bitmap.height = 192;
  bitmap.pitch = 256;
  bitmap.data = framebuffer[0];

  set_option_defaults();
  option.sndrate = AUDIO_SAMPLE_RATE;
  option.overscan = 0;
  option.extra_gg = 0;

  system_init2();
  system_reset();
  LoadState();

  input_gamepad_state previousState;
  gamepad_read(&previousState);
  int64_t totalElapsedTime = 0;
  int frame = 0;
  uint16_t powerFrameCount = 0;
  uint16_t muteFrameCount = 0;
  bool ignoreMenuButton = previousState.values[GAMEPAD_INPUT_MENU];
  bool renderFrame = true;

  while (true) {
    input_gamepad_state joystick;
    gamepad_read(&joystick);

    if (ignoreMenuButton)
      ignoreMenuButton = previousState.values[GAMEPAD_INPUT_MENU];

    if (!ignoreMenuButton && previousState.values[GAMEPAD_INPUT_MENU] &&
        joystick.values[GAMEPAD_INPUT_MENU]) {
      ++powerFrameCount;
    } else {
      powerFrameCount = 0;
    }
    if (powerFrameCount > 120)
      PowerDown();

    if (!ignoreMenuButton && previousState.values[GAMEPAD_INPUT_MENU] &&
        !joystick.values[GAMEPAD_INPUT_MENU]) {
      showOverlay = 1;
      void *param = (void *)2;
      xQueueSend(vidQueue, &param, portMAX_DELAY);
    }
    while (showOverlay)
      vTaskDelay(pdMS_TO_TICKS(10));

    int smsButtons = 0;
    if (joystick.values[GAMEPAD_INPUT_UP])
      smsButtons |= INPUT_UP;
    if (joystick.values[GAMEPAD_INPUT_DOWN])
      smsButtons |= INPUT_DOWN;
    if (joystick.values[GAMEPAD_INPUT_LEFT])
      smsButtons |= INPUT_LEFT;
    if (joystick.values[GAMEPAD_INPUT_RIGHT])
      smsButtons |= INPUT_RIGHT;
    if (joystick.values[GAMEPAD_INPUT_A])
      smsButtons |= INPUT_BUTTON2;
    if (joystick.values[GAMEPAD_INPUT_B])
      smsButtons |= INPUT_BUTTON1;

    int smsSystem = 0;
    if (joystick.values[GAMEPAD_INPUT_START])
      smsSystem |= INPUT_START;
    if (joystick.values[GAMEPAD_INPUT_SELECT])
      smsSystem |= INPUT_PAUSE;
    input.pad[0] = (uint8)smsButtons;
    input.system = (uint8)smsSystem;

    bool do_render = renderFrame;
    int64_t startTime = esp_timer_get_time();
    if (do_render)
      system_frame(0);
    else
      system_frame(1);
    int64_t workTime = esp_timer_get_time() - startTime;

    if (do_render) {
      uint8_t *sendbuf = bitmap.data;
      if (xQueueSend(vidQueue, &sendbuf, 0) == pdTRUE) {
        currentFramebuffer = currentFramebuffer ? 0 : 1;
        bitmap.data = framebuffer[currentFramebuffer];
      }
    }
    renderFrame = (workTime < 15000);

    if (!audioBuffer || audioBufferCount < snd.sample_count) {
      if (audioBuffer)
        free(audioBuffer);
      size_t bufferSize = (size_t)snd.sample_count * 2 * sizeof(int16_t);
      audioBuffer = heap_caps_malloc(bufferSize, MALLOC_CAP_DMA | MALLOC_CAP_8BIT);
      if (!audioBuffer)
        audioBuffer = malloc(bufferSize);
      if (!audioBuffer) {
        ESP_LOGE(TAG, "Failed to allocate audio buffer");
        abort();
      }
      audioBufferCount = snd.sample_count;
    }

    bool mute = muteFrameCount < 15;
    for (int x = 0; x < snd.sample_count; ++x) {
      int16_t l = 0, r = 0;
      if (!mute) {
        l = snd.output[0][x];
        r = snd.output[1][x];
      }
      audioBuffer[x * 2] = l;
      audioBuffer[x * 2 + 1] = r;
    }
    if (muteFrameCount < 15)
      ++muteFrameCount;
    audio_submit(audioBuffer, snd.sample_count);

    int64_t stopTime = esp_timer_get_time();
    totalElapsedTime += (stopTime - startTime);
    previousState = joystick;
    ++frame;
    if (frame == 60) {
      float seconds = totalElapsedTime / 1000000.0f;
      float fps = frame / seconds;
      printf("HEAP:0x%x, FPS:%f\n", (unsigned)esp_get_free_heap_size(), fps);
      frame = 0;
      totalElapsedTime = 0;
    }
  }
}
