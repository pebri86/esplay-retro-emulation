#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "esp_heap_caps.h"
#include "esp_log.h"

#include "gnuboy.h"
#include "defs.h"
#include "regs.h"
#include "mem.h"
#include "hw.h"
#include "lcd.h"
#include "rtc.h"
#include "rc.h"
#include "sound.h"
#include "loader.h"

#include "sdcard.h"
#include "settings.h"

static const char *TAG = "gnuboy-loader";

byte *rom_data = NULL;
size_t rom_data_size = 0;

static char *romfile = NULL;
static char *sramfile = NULL;
static char *rtcfile = NULL;
static char *statefile = NULL;

static const char *SD_BASE_PATH = "/sd";

static int saveslot = 0;
static int forcebatt = 0, nobatt = 0;
static int forcedmg = 0, gbamode = 0;
static int memfill = 0, memrand = -1;

static int mbc_table[256] = {
    0, 1, 1, 1, 0, 2, 2, 0, 0, 0, 0, 0, 0, 0, 0, 3,
    3, 3, 3, 3, 0, 0, 0, 0, 0, 5, 5, 5, MBC_RUMBLE, MBC_RUMBLE, MBC_RUMBLE, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, MBC_HUC3, MBC_HUC1};

static int rtc_table[256] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1,
                             1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                             0};

static int batt_table[256] = {0, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 0, 1, 0, 0,
                              1, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 1, 0,
                              0};

static int romsize_table[256] = {
    2,   4,   8,   16,  32,  64,  128, 256, 512, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0,   0,   0,   0,   0,   0,   0,   0,   0,   0, 0, 0, 0, 0, 0, 0, 0, 0,
    0,   0,   0,   0,   0,   0,   0,   0,   0,   0, 0, 0, 0, 0, 0, 0, 0, 0,
    0,   0,   0,   0,   0,   0,   0,   0,   0,   0, 0, 0, 0, 0, 0, 0, 0, 0,
    0,   0,   0,   0,   0,   0,   0,   0,   0,   0, 0, 0, 0, 0, 0, 0, 0, 0,
    0,   0,   0,   0,   0,   128, 128, 128};

static int ramsize_table[256] = {1, 1, 1, 4, 16, 4};

static void initmem(void *mem, int size) { memset(mem, 0xff, (size_t)size); }

static void ensure_dir(const char *path) {
  if (!path || !path[0])
    return;
  if (mkdir(path, 0777) != 0) {
    /* Directory may already exist. */
  }
}

static char *join_path(const char *dir, const char *file, const char *suffix) {
  if (!dir || !file || !suffix)
    return NULL;
  size_t len = strlen(dir) + 1 + strlen(file) + strlen(suffix) + 1;
  char *out = malloc(len);
  if (!out)
    return NULL;
  snprintf(out, len, "%s/%s%s", dir, file, suffix);
  return out;
}

static void build_save_paths(const char *path) {
  if (sramfile) {
    free(sramfile);
    sramfile = NULL;
  }
  if (rtcfile) {
    free(rtcfile);
    rtcfile = NULL;
  }
  if (statefile) {
    free(statefile);
    statefile = NULL;
  }
  if (!path)
    return;

  ensure_dir("/sd/esplay");
  ensure_dir("/sd/esplay/data");

  const char *slash = strrchr(path, '/');
  const char *fileName = slash ? slash + 1 : path;
  const char *dot = strrchr(fileName, '.');
  char ext[16] = "gb";
  if (dot && dot[1] != '\0') {
    size_t n = strlen(dot + 1);
    if (n >= sizeof(ext))
      n = sizeof(ext) - 1;
    for (size_t i = 0; i < n; ++i) {
      char ch = dot[1 + i];
      if (ch >= 'A' && ch <= 'Z')
        ch = (char)(ch - 'A' + 'a');
      ext[i] = ch;
    }
    ext[n] = '\0';
  }

  char dir[160];
  snprintf(dir, sizeof(dir), "/sd/esplay/data/%s", ext);
  ensure_dir(dir);

  sramfile = join_path(dir, fileName, ".sav");
  statefile = join_path(dir, fileName, ".state");
  rtcfile = join_path(dir, fileName, ".rtc");
}

int rom_load(void) {
  char *romPath = settings_load_str(SettingRomPath);
  if (!romPath) {
    ESP_LOGE(TAG, "No ROM path selected");
    die("No ROM selected\n");
  }

  if (romfile)
    free(romfile);
  romfile = strdup(romPath);

  if (sdcard_open(SD_BASE_PATH) != ESP_OK) {
    free(romPath);
    die("SD card not mounted\n");
  }

  FILE *f = fopen(romPath, "rb");
  if (!f) {
    ESP_LOGE(TAG, "Failed to open ROM: %s", romPath);
    free(romPath);
    die("Failed to open ROM\n");
  }

  uint8_t header[0x150];
  memset(header, 0xff, sizeof(header));
  size_t header_read = fread(header, 1, sizeof(header), f);
  if (header_read < 0x150) {
    fclose(f);
    free(romPath);
    die("Invalid ROM (too small)\n");
  }

  uint8_t cart_type = header[0x147];
  uint8_t cart_byte = header[0x148];
  uint8_t ram_byte = header[0x149];
  uint8_t cgb_flag = header[0x143];

  mbc.type = mbc_table[cart_type];
  mbc.batt = (batt_table[cart_type] && !nobatt) || forcebatt;
  rtc.batt = rtc_table[cart_type];
  mbc.romsize = romsize_table[cart_byte];
  mbc.ramsize = (ram_byte < 6) ? ramsize_table[ram_byte] : 0;

  if (!mbc.romsize) {
    fclose(f);
    free(romPath);
    die("Unknown ROM size %02X\n", cart_byte);
  }
  if (!mbc.ramsize) {
    fclose(f);
    free(romPath);
    die("Unknown SRAM size %02X\n", ram_byte);
  }

  int rlen = 16384 * mbc.romsize;
  int sram_length = 8192 * mbc.ramsize;

  if (rom_data) {
    heap_caps_free(rom_data);
    rom_data = NULL;
  }
  rom_data = heap_caps_malloc((size_t)rlen, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!rom_data) {
    ESP_LOGW(TAG, "PSRAM allocation failed, trying internal RAM");
    rom_data = heap_caps_malloc((size_t)rlen, MALLOC_CAP_8BIT);
  }
  if (!rom_data) {
    fclose(f);
    free(romPath);
    die("Unable to allocate ROM buffer (%d bytes)\n", rlen);
  }
  memset(rom_data, 0xff, (size_t)rlen);

  fseek(f, 0, SEEK_SET);
  size_t read = fread(rom_data, 1, (size_t)rlen, f);
  fclose(f);

  ESP_LOGI(TAG, "Loaded ROM '%s': %d bytes (read %d), type=%d, cgb=%scartridge",
           romPath, rlen, (int)read, mbc.type,
           (cgb_flag == 0x80 || cgb_flag == 0xC0) ? "" : "non-");
  free(romPath);

  rom_data_size = (size_t)rlen;

  memcpy(rom.name, header + 0x0134, 16);
  rom.name[16] = '\0';
  printf("loader: rom.name='%s'\n", rom.name);

  rom.bank[0] = rom_data;
  int bank_count = mbc.romsize;
  if (bank_count > 512)
    bank_count = 512;
  for (int i = 0; i < bank_count; ++i) {
    rom.bank[i] = rom_data + (size_t)i * 0x4000;
  }
  rom.length = rlen;

  ram.sram_dirty = 1;
  ram.sbank = heap_caps_malloc((size_t)sram_length,
                               MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!ram.sbank) {
    ram.sbank = malloc((size_t)sram_length);
  }
  if (!ram.sbank) {
    die("No free space for SRAM.\n");
  }
  initmem(ram.sbank, sram_length);
  initmem(ram.ibank, 4096 * 8);

  mbc.rombank = 1;
  mbc.rambank = 0;

  hw.cgb = ((cgb_flag == 0x80) || (cgb_flag == 0xC0)) && !forcedmg;
  hw.gba = (hw.cgb && gbamode);

  return 0;
}

int sram_load(void) {
  if (!mbc.batt)
    return -1;
  ram.loaded = 1;
  if (!sramfile)
    return 0;

  FILE *f = fopen(sramfile, "rb");
  if (!f) {
    printf("sram_load: no save file %s\n", sramfile);
    return 0;
  }

  size_t len = (size_t)mbc.ramsize * 8192;
  size_t got = fread(ram.sbank, 1, len, f);
  fclose(f);
  if (got > 0) {
    printf("sram_load: loaded %d bytes from %s\n", (int)got, sramfile);
    ram.sram_dirty = 0;
  }
  return 0;
}

int sram_save(void) {
  if (!mbc.batt || !ram.loaded || !mbc.ramsize || !sramfile)
    return -1;

  FILE *f = fopen(sramfile, "wb");
  if (!f) {
    ESP_LOGW(TAG, "Failed to write SRAM save: %s", sramfile);
    return -1;
  }
  size_t len = (size_t)mbc.ramsize * 8192;
  fwrite(ram.sbank, 1, len, f);
  fclose(f);
  ram.sram_dirty = 0;
  printf("sram_save: saved %d bytes to %s\n", (int)len, sramfile);
  return 0;
}

int loader_state_save(void) {
  if (!statefile)
    return -1;
  FILE *f = fopen(statefile, "wb");
  if (!f) {
    ESP_LOGW(TAG, "Failed to write state: %s", statefile);
    return -1;
  }
  savestate(f);
  fclose(f);
  printf("state_save: %s\n", statefile);
  return 0;
}

int loader_state_load(void) {
  if (!statefile)
    return -1;
  FILE *f = fopen(statefile, "rb");
  if (!f) {
    ESP_LOGW(TAG, "No state file: %s", statefile);
    return -1;
  }
  loadstate(f);
  fclose(f);
  vram_dirty();
  pal_dirty();
  sound_dirty();
  mem_updatemap();
  printf("state_load: %s\n", statefile);
  return 0;
}

void state_save(int n) {
  (void)n;
  loader_state_save();
}

void state_load(int n) {
  (void)n;
  loader_state_load();
}

void rtc_save(void) {
  if (!rtc.batt || !rtcfile)
    return;
  FILE *f = fopen(rtcfile, "wb");
  if (!f)
    return;
  rtc_save_internal(f);
  fclose(f);
}

void rtc_load(void) {
  if (!rtc.batt || !rtcfile)
    return;
  FILE *f = fopen(rtcfile, "rb");
  if (!f)
    return;
  rtc_load_internal(f);
  fclose(f);
}

void loader_unload(void) {
  sram_save();
  rtc_save();
  if (rom_data) {
    heap_caps_free(rom_data);
    rom_data = NULL;
  }
  if (ram.sbank) {
    free(ram.sbank);
    ram.sbank = NULL;
  }
  if (romfile) {
    free(romfile);
    romfile = NULL;
  }
  if (sramfile) {
    free(sramfile);
    sramfile = NULL;
  }
  if (rtcfile) {
    free(rtcfile);
    rtcfile = NULL;
  }
  if (statefile) {
    free(statefile);
    statefile = NULL;
  }
  rom.bank[0] = 0;
  mbc.type = mbc.romsize = mbc.ramsize = mbc.batt = 0;
}

void loader_init(char *s) {
  (void)s;
  rom_load();
  build_save_paths(romfile);
  rtc_load();
  sram_load();
}

rcvar_t loader_exports[] = {RCV_STRING("savedir", &romfile),
                            RCV_STRING("savename", &statefile),
                            RCV_INT("saveslot", &saveslot),
                            RCV_BOOL("forcebatt", &forcebatt),
                            RCV_BOOL("nobatt", &nobatt),
                            RCV_BOOL("forcedmg", &forcedmg),
                            RCV_BOOL("gbamode", &gbamode),
                            RCV_INT("memfill", &memfill),
                            RCV_INT("memrand", &memrand),
                            RCV_END};
