#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "nvs_flash.h"

#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "gnuboy.h"
#include "loader.h"
#include "fb.h"
#include "cpu.h"
#include "mem.h"
#include "sound.h"
#include "pcm.h"
#include "regs.h"
#include "rtc.h"
#include "hw.h"
#include "lcd.h"

#include "audio.h"
#include "config.h"
#include "display_gb.h"
#include "screenshot.h"
#include "soc/rtc_cntl_reg.h"
#include "gamepad.h"
#include "menu.h"
#include "power.h"
#include "sdcard.h"
#include "settings.h"

int frame = 0;

int showOverlay = 0;
struct fb fb;
struct pcm pcm;

uint16_t *displayBuffer[2];
uint8_t currentBuffer;
uint16_t *framebuffer;
uint32_t elapsedTime = 0;

int16_t *audioBuffer[2];
volatile uint8_t currentAudioBuffer = 0;
volatile uint16_t currentAudioSampleCount;
volatile int16_t *currentAudioBufferPtr;

#define GAMEBOY_WIDTH (160)
#define GAMEBOY_HEIGHT (144)
#define AUDIO_SAMPLE_RATE (32000)
#define SD_BASE_PATH "/sd"

static const char *TAG = "gnuboy";

static void PowerDown(void);
static void exit_to_launcher(void);
static void reboot_to_rom_menu(void);

QueueHandle_t vidQueue;
QueueHandle_t audioQueue;
volatile bool videoTaskIsRunning = false;
volatile bool AudioTaskIsRunning = false;
esplay_scale_option scale_opt = SCALE_STRETCH;

int pcm_submit(void) {
  if (currentAudioBufferPtr && currentAudioSampleCount > 0) {
    audio_submit((int16_t *)currentAudioBufferPtr,
                 currentAudioSampleCount >> 1);
  }
  return 1;
}

void run_to_vblank(void) {
  cpu_emulate(2280);

  while (R_LY > 0 && R_LY < 144) {
    emu_step();
  }

  if ((frame % 2) == 0) {
    /* Never block emulation on the (slow) LCD refresh: drop a frame if the
     * video task is still busy so audio timing stays real-time. */
    uint16_t *sendbuf = framebuffer;
    if (xQueueSend(vidQueue, &sendbuf, 0) == pdTRUE) {
      currentBuffer = currentBuffer ? 0 : 1;
      framebuffer = displayBuffer[currentBuffer];
      fb.ptr = (byte *)framebuffer;
    }
  }

  rtc_tick();
  sound_mix();

  if (pcm.pos > 100) {
    currentAudioBufferPtr = audioBuffer[currentAudioBuffer];
    currentAudioSampleCount = (uint16_t)pcm.pos;

    int16_t *tempPtr = (int16_t *)0x1234;
    xQueueSend(audioQueue, &tempPtr, portMAX_DELAY);

    currentAudioBuffer = currentAudioBuffer ? 0 : 1;
    pcm.buf = audioBuffer[currentAudioBuffer];
    pcm.pos = 0;
  }

  if (!(R_LCDC & 0x80)) {
    cpu_emulate(32832);
  }

  while (R_LY > 0) {
    emu_step();
  }
}

void videoTask(void *arg) {
  (void)arg;
  scale_opt = (esplay_scale_option)gb_config_scale();
  videoTaskIsRunning = true;

  uint16_t *param;
  while (1) {
    xQueuePeek(vidQueue, &param, portMAX_DELAY);

    if (param == (uint16_t *)1)
      break;

    if (param == (uint16_t *)2) {
      int ret = showMenu();
      bool resume_audio = true;
      bool leave = false;

      switch (ret) {
      case MENU_SAVE_STATE:
        loader_state_save();
        sram_save();
        break;

      case MENU_LOAD:
        loader_state_load();
        break;

      case MENU_SAVE_EXIT:
        loader_state_save();
        sram_save();
        rtc_save();
        resume_audio = false;
        reboot_to_rom_menu();
        break;

      case MENU_RESET:
        emu_reset();
        break;

      case MENU_EXIT:
        leave = true;
        resume_audio = false;
        break;

      case MENU_CONTINUE:
      default:
        break;
      }

      if (leave) {
        exit_to_launcher();
      }

      if (resume_audio) {
        audio_resume();
        display_show_game_frame(framebuffer, scale_opt);
      }
      showOverlay = 0;
      xQueueReceive(vidQueue, &param, portMAX_DELAY);
      continue;
    }

    display_show_game_frame(param, scale_opt);
    xQueueReceive(vidQueue, &param, portMAX_DELAY);
  }

  videoTaskIsRunning = false;
  vTaskDelete(NULL);

  while (1) {
    vTaskDelay(pdMS_TO_TICKS(100));
  }
}

void audioTask(void *arg) {
  (void)arg;
  int16_t *param;
  AudioTaskIsRunning = true;
  while (1) {
    xQueuePeek(audioQueue, &param, portMAX_DELAY);

    if (param == (int16_t *)1)
      break;

    pcm_submit();
    xQueueReceive(audioQueue, &param, portMAX_DELAY);
  }

  printf("audioTask: exiting.\n");
  AudioTaskIsRunning = false;
  vTaskDelete(NULL);

  while (1) {
    vTaskDelay(pdMS_TO_TICKS(100));
  }
}

static void PowerDown(void) {
  int16_t *aparam = (int16_t *)1;

  printf("PowerDown: stopping audio.\n");
  xQueueSend(audioQueue, &aparam, portMAX_DELAY);
  while (AudioTaskIsRunning) {
    vTaskDelay(pdMS_TO_TICKS(10));
  }

  printf("PowerDown: stopping tasks.\n");
  uint16_t *vparam = (uint16_t *)1;
  xQueueSend(vidQueue, &vparam, portMAX_DELAY);
  while (videoTaskIsRunning) {
    vTaskDelay(pdMS_TO_TICKS(10));
  }

  printf("PowerDown: Saving state.\n");
  loader_state_save();
  sram_save();
  rtc_save();

  display_clear(0);
  display_flush();
  audio_terminate();
  system_sleep();

  /* system_sleep does not return. */
  esp_restart();
}

static void exit_to_launcher(void) {
  audio_terminate();
  loader_unload();
  display_clear(0);
  display_flush();

  /* With AppFS (RTC register boot flag), a restart falls back to the
   * factory launcher partition. */
  esp_restart();
}

static void reboot_to_rom_menu(void) {
  audio_terminate();
  loader_unload();
  display_clear(0);
  display_flush();

  /* Bootloader stores 0xA6000000 | fd in RTC_STORE0 when launching from
   * AppFS. Re-arm it as 0xA5000000 | fd so the next reset boots this same
   * emulator again and shows the ROM chooser. In factory mode RTC_STORE0 is
   * not A6xxxxxx, so a plain restart returns to this app via factory. */
  uint32_t rtc = REG_READ(RTC_CNTL_STORE0_REG);
  if ((rtc & 0xFF000000) == 0xA6000000) {
    REG_WRITE(RTC_CNTL_STORE0_REG, 0xA5000000 | (rtc & 0xFF));
  }
  esp_restart();
}

void app_main(void) {
  printf("ESPlay GNUBoy (%s %s).\n", __DATE__, __TIME__);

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

  gb_config_load();
  display_set_brightness(gb_config_brightness());

  char *romPath = rom_select_menu();
  if (!romPath) {
    exit_to_launcher();
    return;
  }

  gb_config_set_rom(romPath);
  gb_config_save();
  ESP_LOGI(TAG, "Selected ROM: %s", romPath);

  audio_init(AUDIO_SAMPLE_RATE);
  audio_volume_set(gb_config_volume());

  loader_init(romPath);
  free(romPath);

  size_t gb_buf_size = GAMEBOY_WIDTH * GAMEBOY_HEIGHT * sizeof(uint16_t);
  for (int i = 0; i < 2; ++i) {
    displayBuffer[i] = heap_caps_malloc(
        gb_buf_size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!displayBuffer[i]) {
      displayBuffer[i] = heap_caps_malloc(
          gb_buf_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
    if (!displayBuffer[i]) {
      displayBuffer[i] = heap_caps_malloc(gb_buf_size, MALLOC_CAP_8BIT);
    }
    if (!displayBuffer[i]) {
      ESP_LOGE(TAG, "Failed to allocate display buffer %d", i);
      abort();
    }
  }

  framebuffer = displayBuffer[0];
  for (int i = 0; i < 2; ++i) {
    memset(displayBuffer[i], 0, GAMEBOY_WIDTH * GAMEBOY_HEIGHT * sizeof(uint16_t));
  }

  vidQueue = xQueueCreate(1, sizeof(uint16_t *));
  audioQueue = xQueueCreate(1, sizeof(int16_t *));

  xTaskCreatePinnedToCore(&videoTask, "videoTask", 1024 * 4, NULL, 4, NULL, 1);
  xTaskCreatePinnedToCore(&audioTask, "audioTask", 2048, NULL, 6, NULL, 1);

  emu_reset();

  rtc.d = 1;
  rtc.h = 1;
  rtc.m = 1;
  rtc.s = 1;
  rtc.t = 1;

  memset(&fb, 0, sizeof(fb));
  fb.w = GAMEBOY_WIDTH;
  fb.h = GAMEBOY_HEIGHT;
  fb.pelsize = 2;
  fb.pitch = fb.w * fb.pelsize;
  fb.indexed = 0;
  fb.ptr = (byte *)framebuffer;
  fb.enabled = 1;
  fb.dirty = 0;

  const int audioBufferLength = AUDIO_SAMPLE_RATE / 10 + 1;
  const int AUDIO_BUFFER_SIZE = audioBufferLength * sizeof(int16_t) * 2;

  memset(&pcm, 0, sizeof(pcm));
  pcm.hz = AUDIO_SAMPLE_RATE;
  pcm.stereo = 1;
  pcm.len = audioBufferLength;
  pcm.buf = heap_caps_malloc(AUDIO_BUFFER_SIZE, MALLOC_CAP_DMA | MALLOC_CAP_8BIT);
  pcm.pos = 0;

  audioBuffer[0] = pcm.buf;
  audioBuffer[1] = heap_caps_malloc(AUDIO_BUFFER_SIZE,
                                    MALLOC_CAP_DMA | MALLOC_CAP_8BIT);
  if (!audioBuffer[0] || !audioBuffer[1]) {
    ESP_LOGE(TAG, "Failed to allocate audio buffers");
    abort();
  }

  sound_reset();
  lcd_begin();

  loader_state_load();

  int64_t startTime;
  int64_t stopTime;
  int64_t totalElapsedTime = 0;
  uint32_t actualFrameCount = 0;
  input_gamepad_state lastJoysticState;
  memset(&lastJoysticState, 0, sizeof(lastJoysticState));

  uint16_t menuButtonFrameCount = 0;
  gamepad_read(&lastJoysticState);

  while (true) {
    input_gamepad_state joystick;
    gamepad_read(&joystick);

    if (lastJoysticState.values[GAMEPAD_INPUT_MENU] &&
        joystick.values[GAMEPAD_INPUT_MENU]) {
      if (menuButtonFrameCount < 0xFFFF)
        ++menuButtonFrameCount;
    } else if (!joystick.values[GAMEPAD_INPUT_MENU]) {
      if (lastJoysticState.values[GAMEPAD_INPUT_MENU]) {
        if (menuButtonFrameCount > 120) {
          PowerDown();
        } else if (menuButtonFrameCount > 0) {
          showOverlay = 1;
          uint16_t *param = (uint16_t *)2;
          xQueueSend(vidQueue, &param, portMAX_DELAY);
          lastJoysticState = joystick;
          while (showOverlay) {
            vTaskDelay(pdMS_TO_TICKS(10));
          }
        }
      }
      menuButtonFrameCount = 0;
    }

    pad_set(PAD_UP, joystick.values[GAMEPAD_INPUT_UP]);
    pad_set(PAD_RIGHT, joystick.values[GAMEPAD_INPUT_RIGHT]);
    pad_set(PAD_DOWN, joystick.values[GAMEPAD_INPUT_DOWN]);
    pad_set(PAD_LEFT, joystick.values[GAMEPAD_INPUT_LEFT]);

    pad_set(PAD_SELECT, joystick.values[GAMEPAD_INPUT_SELECT]);
    pad_set(PAD_START, joystick.values[GAMEPAD_INPUT_START]);

    pad_set(PAD_A, joystick.values[GAMEPAD_INPUT_A]);
    pad_set(PAD_B, joystick.values[GAMEPAD_INPUT_B]);

    startTime = esp_timer_get_time();
    run_to_vblank();
    stopTime = esp_timer_get_time();

    lastJoysticState = joystick;

    totalElapsedTime += (stopTime - startTime);
    ++frame;
    ++actualFrameCount;

    if (actualFrameCount == 60) {
      float seconds = totalElapsedTime / 1000000.0f;
      float fps = actualFrameCount / seconds;
      printf("HEAP:0x%x, FPS:%f\n", (unsigned)esp_get_free_heap_size(), fps);
      actualFrameCount = 0;
      totalElapsedTime = 0;
    }
  }
}
