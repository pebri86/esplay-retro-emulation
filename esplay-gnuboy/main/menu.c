#include "menu.h"

#include "audio.h"
#include "display_gb.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "gamepad.h"
#include "../../esplay-sdk/hal-drivers/include/lcd.h"
#include "sdcard.h"
#include "settings.h"
#include "ugui.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define COL_BG 0x0861
#define COL_PANEL 0x18E3
#define COL_PANEL_ALT 0x2124
#define COL_BORDER 0x3186
#define COL_TEXT 0xFFFF
#define COL_MUTED 0x8410
#define COL_ACCENT 0x04FF
#define COL_SELECT 0x0240
#define COL_WARN 0xF800

static UG_GUI gui;

static void menu_pset(UG_S16 x, UG_S16 y, UG_COLOR c) {
  if (x < 0 || y < 0 || x >= LCD_WIDTH || y >= LCD_HEIGHT)
    return;
  uint16_t *fb = display_fb();
  if (fb)
    fb[y * LCD_WIDTH + x] = (uint16_t)c;
}

static void menu_gui_init(void) {
  UG_Init(&gui, menu_pset, LCD_WIDTH, LCD_HEIGHT);
  UG_FontSelect(&FONT_8X12);
  UG_SetForecolor(COL_TEXT);
  UG_SetBackcolor(COL_BG);
}

static int text_width(const char *s) {
  return (int)strlen(s) * FONT_8X12.char_width;
}

static void draw_text_centered(int y, const char *s) {
  int x = (LCD_WIDTH - text_width(s)) / 2;
  if (x < 0)
    x = 0;
  UG_PutString(x, y, (char *)s);
}

static void draw_header(const char *title) {
  UG_FillFrame(0, 0, LCD_WIDTH - 1, 26, COL_PANEL);
  UG_SetForecolor(COL_ACCENT);
  UG_SetBackcolor(COL_PANEL);
  draw_text_centered(7, title);
  UG_SetForecolor(COL_TEXT);
  UG_SetBackcolor(COL_BG);
}

static void draw_footer(const char *hint) {
  UG_FillFrame(0, LCD_HEIGHT - 20, LCD_WIDTH - 1, LCD_HEIGHT - 1, COL_PANEL);
  UG_SetForecolor(COL_TEXT);
  UG_SetBackcolor(COL_PANEL);
  draw_text_centered(LCD_HEIGHT - 16, hint);
  UG_SetForecolor(COL_TEXT);
  UG_SetBackcolor(COL_BG);
}

static void truncate_name(const char *src, char *dst, size_t dst_len,
                          int max_chars) {
  if (!src || !dst || dst_len == 0)
    return;
  snprintf(dst, dst_len, "%s", src);
  if ((int)strlen(dst) <= max_chars)
    return;
  if (max_chars > 3) {
    dst[max_chars - 3] = '.';
    dst[max_chars - 2] = '.';
    dst[max_chars - 1] = '.';
  }
  dst[max_chars] = '\0';
}

static int clamp_int(int v, int lo, int hi) {
  if (v < lo)
    return lo;
  if (v > hi)
    return hi;
  return v;
}

static void draw_rom_list(char **files, int count, int selected, int tab,
                          bool sd_ok) {
  const char *dir = (tab == 0) ? "/sd/roms/gb" : "/sd/roms/gbc";
  const char *title = (tab == 0) ? "Game Boy ROMs" : "Game Boy Color ROMs";

  menu_gui_init();
  UG_FillScreen(COL_BG);
  draw_header(title);

  UG_FillFrame(6, 32, LCD_WIDTH - 7, LCD_HEIGHT - 26, COL_PANEL_ALT);
  UG_DrawFrame(6, 32, LCD_WIDTH - 7, LCD_HEIGHT - 26, COL_BORDER);

  char line[64];
  if (!sd_ok) {
    UG_SetForecolor(COL_WARN);
    UG_SetBackcolor(COL_PANEL_ALT);
    draw_text_centered(96, "SD card not detected");
    UG_SetForecolor(COL_MUTED);
    draw_text_centered(118, "Insert a FAT32 SD card and reboot");
  } else if (count == 0) {
    UG_SetForecolor(COL_TEXT);
    UG_SetBackcolor(COL_PANEL_ALT);
    draw_text_centered(88, "No ROMs found in");
    draw_text_centered(104, dir);
    UG_SetForecolor(COL_MUTED);
    draw_text_centered(132, "Upload ROMs at http://192.168.4.1");
    draw_text_centered(148, "or copy .gb/.gbc files to that folder");
  } else {
    const int max_visible = 11;
    int top = selected - max_visible / 2;
    top = clamp_int(top, 0, count > max_visible ? count - max_visible : 0);

    UG_SetForecolor(COL_TEXT);
    UG_SetBackcolor(COL_PANEL_ALT);
    for (int i = 0; i < max_visible; ++i) {
      int idx = top + i;
      if (idx >= count)
        break;
      int y = 40 + i * 16;
      if (idx == selected) {
        UG_FillFrame(8, y - 2, LCD_WIDTH - 9, y + 13, COL_SELECT);
        UG_SetForecolor(COL_TEXT);
        UG_SetBackcolor(COL_SELECT);
      } else {
        UG_SetForecolor(COL_TEXT);
        UG_SetBackcolor(COL_PANEL_ALT);
      }
      truncate_name(files[idx], line, sizeof(line), 35);
      UG_PutString(14, y, line);
    }

    snprintf(line, sizeof(line), "%d / %d", selected + 1, count);
    UG_SetForecolor(COL_MUTED);
    UG_SetBackcolor(COL_PANEL_ALT);
    UG_PutString(LCD_WIDTH - 8 - text_width(line), 36, line);
  }

  draw_footer(count > 0 ? "A Play  B Exit  L/R Folder" : "B Exit  L/R Folder");

  UG_SetForecolor(COL_ACCENT);
  UG_SetBackcolor(COL_PANEL_ALT);
  snprintf(line, sizeof(line), "%s", tab == 0 ? "GB" : "GBC");
  UG_PutString(12, LCD_HEIGHT - 40, line);

  display_flush();
}

static int load_rom_files(int tab, char ***files_out) {
  const char *dir = (tab == 0) ? "/sd/roms/gb" : "/sd/roms/gbc";
  const char *ext = (tab == 0) ? ".gb" : ".gbc";
  *files_out = NULL;
  return sdcard_files_get(dir, ext, files_out);
}

char *rom_select_menu(void) {
  int tab = 0;
  char *last = settings_load_str(SettingRomPath);
  if (last) {
    if (strstr(last, ".gbc") || strstr(last, ".GBC"))
      tab = 1;
    free(last);
  }

  char **files = NULL;
  int count = load_rom_files(tab, &files);
  int selected = 0;

  input_gamepad_state prev;
  gamepad_read(&prev);

  DIR *sd_dir = opendir("/sd");
  bool sd_ok = (sd_dir != NULL);
  if (sd_dir)
    closedir(sd_dir);

  while (1) {
    draw_rom_list(files, count, selected, tab, sd_ok);

    input_gamepad_state key;
    gamepad_read(&key);
    vTaskDelay(pdMS_TO_TICKS(25));
    gamepad_read(&key);

    bool up = !prev.values[GAMEPAD_INPUT_UP] && key.values[GAMEPAD_INPUT_UP];
    bool down =
        !prev.values[GAMEPAD_INPUT_DOWN] && key.values[GAMEPAD_INPUT_DOWN];
    bool left =
        !prev.values[GAMEPAD_INPUT_LEFT] && key.values[GAMEPAD_INPUT_LEFT];
    bool right =
        !prev.values[GAMEPAD_INPUT_RIGHT] && key.values[GAMEPAD_INPUT_RIGHT];
    bool a = !prev.values[GAMEPAD_INPUT_A] && key.values[GAMEPAD_INPUT_A];
    bool b = !prev.values[GAMEPAD_INPUT_B] && key.values[GAMEPAD_INPUT_B];

    if (left || right) {
      tab = tab ? 0 : 1;
      if (files) {
        sdcard_files_free(files, count);
        files = NULL;
      }
      count = load_rom_files(tab, &files);
      selected = 0;
    } else if (up && count > 0) {
      selected = (selected == 0) ? count - 1 : selected - 1;
    } else if (down && count > 0) {
      selected = (selected + 1) % count;
    } else if (a && count > 0) {
      const char *dir = (tab == 0) ? "/sd/roms/gb" : "/sd/roms/gbc";
      size_t len = strlen(dir) + strlen(files[selected]) + 2;
      char *path = malloc(len);
      if (path) {
        snprintf(path, len, "%s/%s", dir, files[selected]);
      }
      sdcard_files_free(files, count);
      return path;
    } else if (a && count == 0) {
      if (files) {
        sdcard_files_free(files, count);
        files = NULL;
      }
      count = load_rom_files(tab, &files);
    } else if (b) {
      if (files)
        sdcard_files_free(files, count);
      return NULL;
    }

    prev = key;
  }
}

enum {
  IDX_CONTINUE = 0,
  IDX_SAVE,
  IDX_LOAD,
  IDX_RESET,
  IDX_VOLUME,
  IDX_BRIGHTNESS,
  IDX_SAVE_EXIT,
  IDX_EXIT,
  IDX_COUNT,
};

static void draw_game_menu(int selected) {
  static const char *const labels[IDX_COUNT] = {
      "Continue",
      "Save State",
      "Load State",
      "Reset Console",
      "Volume",
      "Brightness",
      "Save & Exit",
      "Exit to Launcher",
  };

  menu_gui_init();
  UG_FillScreen(COL_BG);
  draw_header("ESPlay GNUBoy Menu");

  UG_FillFrame(16, 36, LCD_WIDTH - 17, 190, COL_PANEL_ALT);
  UG_DrawFrame(16, 36, LCD_WIDTH - 17, 190, COL_BORDER);

  char line[64];
  for (int i = 0; i < IDX_COUNT; ++i) {
    int y = 44 + i * 17;
    if (i == selected) {
      UG_FillFrame(20, y - 3, LCD_WIDTH - 21, y + 13, COL_SELECT);
      UG_SetForecolor(COL_TEXT);
      UG_SetBackcolor(COL_SELECT);
    } else {
      UG_SetForecolor(COL_TEXT);
      UG_SetBackcolor(COL_PANEL_ALT);
    }

    UG_PutString(28, y, (char *)labels[i]);

    if (i == IDX_VOLUME) {
      snprintf(line, sizeof(line), "%d%%", audio_volume_get());
      UG_PutString(LCD_WIDTH - 28 - text_width(line), y, line);
    } else if (i == IDX_BRIGHTNESS) {
      int32_t brightness = 70;
      settings_load(SettingBacklight, &brightness);
      snprintf(line, sizeof(line), "%d%%", (int)brightness);
      UG_PutString(LCD_WIDTH - 28 - text_width(line), y, line);
    }
  }

  draw_footer("Up/Down Move  A Select  L/R Adjust");
  display_flush();
}

int showMenu(void) {
  int selected = IDX_CONTINUE;
  audio_terminate();
  input_gamepad_state prev;
  gamepad_read(&prev);

  while (1) {
    draw_game_menu(selected);

    input_gamepad_state key;
    gamepad_read(&key);
    vTaskDelay(pdMS_TO_TICKS(25));
    gamepad_read(&key);

    bool up = !prev.values[GAMEPAD_INPUT_UP] && key.values[GAMEPAD_INPUT_UP];
    bool down =
        !prev.values[GAMEPAD_INPUT_DOWN] && key.values[GAMEPAD_INPUT_DOWN];
    bool left =
        !prev.values[GAMEPAD_INPUT_LEFT] && key.values[GAMEPAD_INPUT_LEFT];
    bool right =
        !prev.values[GAMEPAD_INPUT_RIGHT] && key.values[GAMEPAD_INPUT_RIGHT];
    bool a = !prev.values[GAMEPAD_INPUT_A] && key.values[GAMEPAD_INPUT_A];
    bool b = !prev.values[GAMEPAD_INPUT_B] && key.values[GAMEPAD_INPUT_B];
    bool menu = !prev.values[GAMEPAD_INPUT_MENU] &&
                key.values[GAMEPAD_INPUT_MENU];

    if (up) {
      selected = (selected == 0) ? IDX_COUNT - 1 : selected - 1;
    } else if (down) {
      selected = (selected + 1) % IDX_COUNT;
    } else if (left || right) {
      int dir = right ? 1 : -1;
      if (selected == IDX_VOLUME) {
        audio_volume_set(audio_volume_get() + dir * 5);
        settings_save(SettingAudioVolume, audio_volume_get());
      } else if (selected == IDX_BRIGHTNESS) {
        int32_t brightness = 70;
        settings_load(SettingBacklight, &brightness);
        brightness += dir * 5;
        if (brightness < 5)
          brightness = 5;
        if (brightness > 100)
          brightness = 100;
        settings_save(SettingBacklight, brightness);
        display_set_brightness((int)brightness);
      }
    } else if (a) {
      switch (selected) {
      case IDX_CONTINUE:
        return MENU_CONTINUE;
      case IDX_SAVE:
        return MENU_SAVE_STATE;
      case IDX_LOAD:
        return MENU_LOAD;
      case IDX_RESET:
        return MENU_RESET;
      case IDX_SAVE_EXIT:
        return MENU_SAVE_EXIT;
      case IDX_EXIT:
        return MENU_EXIT;
      default:
        break;
      }
    } else if (b || menu) {
      return MENU_CONTINUE;
    }

    prev = key;
  }
}
