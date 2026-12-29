#include <freertos/FreeRTOS.h>
#include <freertos/timers.h>
#include <freertos/task.h>
#include <freertos/queue.h>

#include <math.h>
#include <string.h>
#include <noftypes.h>
#include <bitmap.h>
#include <nofconfig.h>
#include <event.h>
#include <gui.h>
#include <log.h>
#include <nes.h>
#include <nes_pal.h>
#include <nesinput.h>
#include "nesstate.h"
#include <osd.h>
#include <stdint.h>
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "esp_system.h"
#include "esp_log.h"
#include "soc/rtc_cntl_reg.h"

#include "audio.h"
#include "config.h"
#include "gamepad.h"
#include "power.h"
#include "settings.h"
#include "display_nes.h"
#include "menu.h"

#define DEFAULT_SAMPLERATE 32000
#define DEFAULT_FRAGSIZE 512
#define DEFAULT_FRAME_WIDTH 256
#define DEFAULT_FRAME_HEIGHT NES_VISIBLE_HEIGHT

volatile int showOverlay = 0;
volatile bool forceConsoleReset = false;
static void SaveState(void);

int osd_installtimer(int frequency, void *func, int funcsize, void *counter,
                     int countersize) {
  (void)frequency;
  (void)func;
  (void)funcsize;
  (void)counter;
  (void)countersize;
  return 0;
}

/* Audio */
static void (*audio_callback)(void *buffer, int length) = NULL;
static short *audio_frame = NULL;

void do_audio_frame(void) {
  if (!audio_callback || !audio_frame)
    return;
  int left = DEFAULT_SAMPLERATE / NES_REFRESH_RATE;
  while (left > 0) {
    int n = DEFAULT_FRAGSIZE;
    if (n > left)
      n = left;
    audio_callback(audio_frame, n);
    for (int i = n - 1; i >= 0; i--) {
      int sample = (int)audio_frame[i];
      audio_frame[i * 2] = (short)sample;
      audio_frame[i * 2 + 1] = (short)sample;
    }
    audio_submit((int16_t *)audio_frame, n);
    left -= n;
  }
}

void osd_setsound(void (*playfunc)(void *buffer, int length)) {
  audio_callback = playfunc;
}

static void osd_stopsound(void) { audio_callback = NULL; }

static int osd_init_sound(void) {
  if (!audio_frame) {
    audio_frame = heap_caps_malloc(4 * DEFAULT_FRAGSIZE,
                                   MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!audio_frame)
      audio_frame = malloc(4 * DEFAULT_FRAGSIZE);
  }
  audio_callback = NULL;
  return 0;
}

void osd_getsoundinfo(sndinfo_t *info) {
  info->sample_rate = DEFAULT_SAMPLERATE;
  info->bps = 16;
}

/* Video */
static int init(int width, int height);
static void shutdown(void);
static int set_mode(int width, int height);
static void set_palette(rgb_t *pal);
static void clear(uint8 color);
static bitmap_t *lock_write(void);
static void free_write(int num_dirties, rect_t *dirty_rects);
static void custom_blit(bitmap_t *bmp, int num_dirties, rect_t *dirty_rects);
static char fb[1];

static QueueHandle_t vidQueue = NULL;
static uint8_t *nes_buffers[2] = {NULL, NULL};
static int cur_buffer = 0;
static volatile bool exitVideoTaskFlag = false;
static esplay_scale_option opt = SCALE_STRETCH;

viddriver_t sdlDriver = {
    "ESPlay NES",
    init,
    shutdown,
    set_mode,
    set_palette,
    clear,
    lock_write,
    free_write,
    custom_blit,
    false,
};

bitmap_t *myBitmap;

void osd_getvideoinfo(vidinfo_t *info) {
  info->default_width = DEFAULT_FRAME_WIDTH;
  info->default_height = DEFAULT_FRAME_HEIGHT;
  info->driver = &sdlDriver;
}

void osd_togglefullscreen(int code) { (void)code; }

static int init(int width, int height) {
  (void)width;
  (void)height;
  return 0;
}

static void shutdown(void) {}

static int set_mode(int width, int height) {
  (void)width;
  (void)height;
  return 0;
}

uint16_t myPalette[256];

static void set_palette(rgb_t *pal) {
  int i;
  for (i = 0; i < 256; i++) {
    uint16_t c =
        (uint16_t)((pal[i].b >> 3) | ((pal[i].g >> 2) << 5) |
                   ((pal[i].r >> 3) << 11));
    myPalette[i] = c;
  }
}

static void clear(uint8 color) { (void)color; }

static bitmap_t *lock_write(void) {
  myBitmap = bmp_createhw((uint8 *)fb, DEFAULT_FRAME_WIDTH,
                          DEFAULT_FRAME_HEIGHT, DEFAULT_FRAME_WIDTH * 2);
  return myBitmap;
}

static void free_write(int num_dirties, rect_t *dirty_rects) {
  (void)num_dirties;
  (void)dirty_rects;
  bmp_destroy(&myBitmap);
}

static void custom_blit(bitmap_t *bmp, int num_dirties,
                        rect_t *dirty_rects) {
  (void)num_dirties;
  (void)dirty_rects;
  if (!bmp || bmp->line[0] == NULL || !vidQueue || !nes_buffers[0])
    return;

  uint8_t *dst = nes_buffers[cur_buffer];
  memcpy(dst, bmp->line[0], NES_FRAME_WIDTH * NES_FRAME_HEIGHT);

  /* Drop frame if video task is still busy, so emulation stays real-time. */
  if (xQueueSend(vidQueue, &dst, 0) == pdTRUE) {
    cur_buffer ^= 1;
  }
}

static void reboot_to_rom_menu(void) {
  display_clear(0);
  display_flush();
  uint32_t rtc = REG_READ(RTC_CNTL_STORE0_REG);
  if ((rtc & 0xFF000000) == 0xA6000000) {
    REG_WRITE(RTC_CNTL_STORE0_REG, 0xA5000000 | (rtc & 0xFF));
  }
  esp_restart();
}

static void exit_to_launcher(void) {
  audio_terminate();
  display_clear(0);
  display_flush();
  esp_restart();
}

static void videoTask(void *arg) {
  (void)arg;
  opt = (esplay_scale_option)nf_config_scale();
  exitVideoTaskFlag = false;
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
        load_sram();
        break;

      case MENU_SAVE_EXIT:
        SaveState();
        reboot_to_rom_menu();
        break;

      case MENU_RESET:
        nes_reset(SOFT_RESET);
        break;

      case MENU_EXIT:
        exit_to_launcher();
        break;

      default:
        break;
      }

      audio_resume();
      showOverlay = 0;
      xQueueReceive(vidQueue, &param, portMAX_DELAY);
      continue;
    }

    display_show_nes_frame((const uint8_t *)param, opt, myPalette);
    xQueueReceive(vidQueue, &param, portMAX_DELAY);
  }

  display_clear(0);
  display_flush();
  exitVideoTaskFlag = true;
  vTaskDelete(NULL);
  while (1) {
    vTaskDelay(pdMS_TO_TICKS(100));
  }
}

static void SaveState(void) {
  printf("Saving state.\n");
  save_sram();
  printf("Saving state OK.\n");
}

static void PowerDown(void) {
  void *param = (void *)1;
  printf("PowerDown: stopping tasks.\n");
  xQueueSend(vidQueue, &param, portMAX_DELAY);
  while (!exitVideoTaskFlag) {
    vTaskDelay(1);
  }

  printf("PowerDown: Saving state.\n");
  SaveState();

  display_clear(0);
  display_flush();
  audio_terminate();
  printf("PowerDown: Entering deep sleep.\n");
  system_sleep();
  esp_restart();
}

/* Input */
static void osd_initinput(void) {}

input_gamepad_state previous_state;
static bool ignoreMenuButton;
static ushort powerFrameCount;

static int ConvertGamepadInput(void) {
  if (ignoreMenuButton) {
    ignoreMenuButton = previous_state.values[GAMEPAD_INPUT_MENU];
  }

  input_gamepad_state state;
  gamepad_read(&state);

  int result = 0;

  if (!state.values[GAMEPAD_INPUT_A])
    result |= (1 << 13);
  if (!state.values[GAMEPAD_INPUT_B])
    result |= (1 << 14);
  if (!state.values[GAMEPAD_INPUT_SELECT])
    result |= (1 << 0);
  if (!state.values[GAMEPAD_INPUT_START])
    result |= (1 << 3);
  if (!state.values[GAMEPAD_INPUT_RIGHT])
    result |= (1 << 5);
  if (!state.values[GAMEPAD_INPUT_LEFT])
    result |= (1 << 7);
  if (!state.values[GAMEPAD_INPUT_UP])
    result |= (1 << 4);
  if (!state.values[GAMEPAD_INPUT_DOWN])
    result |= (1 << 6);

  if (!ignoreMenuButton && previous_state.values[GAMEPAD_INPUT_MENU] &&
      state.values[GAMEPAD_INPUT_MENU]) {
    ++powerFrameCount;
  } else {
    powerFrameCount = 0;
  }

  if (powerFrameCount > 120) {
    PowerDown();
  }

  if (!ignoreMenuButton && previous_state.values[GAMEPAD_INPUT_MENU] &&
      !state.values[GAMEPAD_INPUT_MENU]) {
    showOverlay = 1;
    void *arg = (void *)2;
    xQueueSend(vidQueue, &arg, portMAX_DELAY);
  }

  previous_state = state;
  return result;
}

void osd_getinput(void) {
  const int ev[16] = {
      event_joypad1_select, 0,
      0,                    event_joypad1_start,
      event_joypad1_up,     event_joypad1_right,
      event_joypad1_down,   event_joypad1_left,
      0,                    0,
      0,                    0,
      event_soft_reset,     event_joypad1_a,
      event_joypad1_b,      event_hard_reset};
  static int oldb = 0xffff;
  int b = ConvertGamepadInput();
  int chg = b ^ oldb;
  int x;
  oldb = b;
  event_t evh;
  for (x = 0; x < 16; x++) {
    if (chg & 1) {
      evh = event_get(ev[x]);
      if (evh)
        evh((b & 1) ? INP_STATE_BREAK : INP_STATE_MAKE);
    }
    chg >>= 1;
    b >>= 1;
  }
}

static void osd_freeinput(void) {}

void osd_getmouse(int *x, int *y, int *button) {
  (void)x;
  (void)y;
  (void)button;
}

void osd_shutdown(void) {
  osd_stopsound();
  osd_freeinput();
}

static int logprint(const char *string) { return printf("%s", string); }

int osd_init(void) {
  log_chain_logfunc(logprint);

  if (osd_init_sound())
    return -1;

  display_clear(0);
  display_flush();

  size_t fb_size = NES_FRAME_WIDTH * NES_FRAME_HEIGHT;
  for (int i = 0; i < 2; ++i) {
    nes_buffers[i] =
        heap_caps_malloc(fb_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!nes_buffers[i])
      nes_buffers[i] = heap_caps_malloc(fb_size, MALLOC_CAP_INTERNAL);
    if (!nes_buffers[i]) {
      ESP_LOGE("nes-video", "Failed to allocate frame buffer %d", i);
      abort();
    }
  }
  cur_buffer = 0;
  showOverlay = 0;
  previous_state.values[GAMEPAD_INPUT_MENU] = 0;
  ignoreMenuButton = false;
  powerFrameCount = 0;

  vidQueue = xQueueCreate(1, sizeof(void *));
  xTaskCreatePinnedToCore(&videoTask, "videoTask", 1024 * 4, NULL, 4, NULL, 1);
  osd_initinput();
  return 0;
}

/* OSD file helpers (merged into this object so static linking pulls them) */
#include <nofrendo.h>

static char configfilename[] = "na";

int osd_main(int argc, char *argv[]) {
  (void)argc;
  (void)argv;
  config.filename = configfilename;
  return main_loop(nf_config_rom(), system_nes);
}

void osd_fullname(char *fullname, const char *shortname) {
  strncpy(fullname, shortname, PATH_MAX);
  fullname[PATH_MAX - 1] = '\0';
}

char *osd_newextension(char *string, char *ext) {
  char base[PATH_MAX];
  strncpy(base, string, sizeof(base) - 1);
  base[sizeof(base) - 1] = '\0';

  const char *slash = strrchr(base, '/');
  const char *name = slash ? slash + 1 : base;
  char *dot = strrchr(name, '.');
  if (dot)
    *dot = '\0';

  char out[PATH_MAX];
  snprintf(out, sizeof(out), "/sd/esplay/data/nes/%s%s", name, ext);
  strncpy(string, out, PATH_MAX - 1);
  string[PATH_MAX - 1] = '\0';
  return string;
}

int osd_makesnapname(char *filename, int len) {
  (void)filename;
  (void)len;
  return -1;
}
