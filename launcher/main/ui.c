#include "ui.h"
#include "appfs.h"
#include "esp_app_desc.h"
#include "esp_chip_info.h"
#include "esp_wifi.h"
#include "esp_mac.h"
#include "fnmatch.h"
#include "launcher.h"
#include "power.h"
#include "sdcard.h"
#include "settings.h"
#include "sdkconfig.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

LV_IMG_DECLARE(apps);
LV_IMG_DECLARE(games);
LV_IMG_DECLARE(settings);

#define COL_BG_TOP 0x0B1020
#define COL_BG_BOTTOM 0x141C33
#define COL_SURFACE 0x18213A
#define COL_SURFACE_ALT 0x1E2A49
#define COL_SURFACE_FOCUS 0x243A6B
#define COL_BORDER 0x2A3658
#define COL_ACCENT 0x38BDF8
#define COL_WARN 0xFBBF24
#define COL_SUCCESS 0x34D399
#define COL_TEXT 0xF1F5F9
#define COL_TEXT_MUTED 0x94A3B8

#define FONT_SMALL (&lv_font_montserrat_12)
#define FONT_BASE (&lv_font_montserrat_14)
#define FONT_MEDIUM (&lv_font_montserrat_16)
#define FONT_LARGE (&lv_font_montserrat_20)
#define FONT_HERO (&lv_font_montserrat_28)

typedef enum {
  UI_PAGE_HOME = 0,
  UI_PAGE_APPS,
  UI_PAGE_GAMES,
  UI_PAGE_SETTINGS,
  UI_PAGE_WIFI,
  UI_PAGE_WIFI_SCAN,
  UI_PAGE_STORAGE,
  UI_PAGE_BATTERY,
  UI_PAGE_ABOUT,
} ui_page_t;

typedef enum {
  SETTING_BRIGHTNESS = 0,
  SETTING_VOLUME,
  SETTING_WIFI,
  SETTING_WIFI_MODE,
  SETTING_AP_PASS,
  SETTING_STA_NETWORKS,
  SETTING_FILESERVER,
  SETTING_STORAGE,
  SETTING_BATTERY,
  SETTING_ABOUT,
  SETTING_POWER,
  SETTING_COUNT,
} setting_id_t;

typedef void (*dialog_action_cb_t)(void);

typedef struct {
  ui_page_t page;
  lv_obj_t *subtitle;
  const char *desc;
} home_card_ctx_t;

typedef struct {
  appfs_handle_t fd;
  char name[64];
} app_row_ctx_t;

typedef struct {
  setting_id_t id;
  lv_obj_t *row;
  lv_obj_t *icon;
  lv_obj_t *value;
  lv_obj_t *bar;
} setting_row_ctx_t;

typedef struct {
  ui_page_t target;
  bool refresh;
  lv_obj_t *scroll_list;
} nav_row_ctx_t;

typedef struct {
  lv_obj_t *overlay;
  lv_obj_t *confirm_btn;
  lv_obj_t *cancel_btn;
  dialog_action_cb_t confirm_cb;
  bool has_cancel;
} dialog_ctx_t;

typedef void (*keyboard_done_cb_t)(const char *text);

typedef enum {
  KB_KEY_CHAR = 0,
  KB_KEY_DEL,
  KB_KEY_SHIFT,
  KB_KEY_MODE,
  KB_KEY_SPACE,
  KB_KEY_CLEAR,
  KB_KEY_OK,
  KB_KEY_CANCEL,
} kb_action_t;

typedef struct {
  char label[8];
  kb_action_t action;
  char ch;
  lv_obj_t *btn;
} kb_key_t;

typedef struct {
  lv_obj_t *overlay;
  lv_obj_t *input_label;
  lv_obj_t *grid;
  kb_key_t keys[5][10];
  int row_count;
  int row_lens[5];
  int sel_row;
  int sel_col;
  char title[40];
  char value[65];
  size_t max_len;
  bool masked;
  bool upper;
  bool symbols;
  keyboard_done_cb_t done_cb;
} keyboard_ctx_t;

typedef struct {
  char ssid[33];
  bool secure;
} wifi_scan_row_ctx_t;

static lv_obj_t *screen = NULL;
static lv_group_t *group = NULL;
static lv_obj_t *content = NULL;
static lv_obj_t *title_label = NULL;
static lv_obj_t *wifi_label = NULL;
static lv_obj_t *fileserver_label = NULL;
static lv_obj_t *battery_icon = NULL;
static lv_obj_t *battery_text = NULL;
static lv_obj_t *hint_label = NULL;
static lv_obj_t *launch_overlay = NULL;
static dialog_ctx_t dialog = {0};
static setting_row_ctx_t *setting_rows[SETTING_COUNT] = {0};
static lv_obj_t *battery_page_pct = NULL;
static lv_obj_t *battery_page_icon = NULL;
static lv_obj_t *battery_page_status = NULL;
static lv_obj_t *battery_page_bar = NULL;
static lv_obj_t *battery_page_voltage = NULL;
static lv_obj_t *battery_page_info = NULL;
static lv_obj_t *wifi_page_status = NULL;
static lv_obj_t *wifi_page_ssid = NULL;
static lv_obj_t *wifi_page_ip = NULL;
static lv_obj_t *wifi_page_url = NULL;
static keyboard_ctx_t kb = {0};
static char pending_ssid[33] = {0};
static bool scan_page_waiting = false;
static ui_page_t current_page = UI_PAGE_HOME;
static bool initialized = false;
static int last_battery_pct = -1;
static int last_battery_state = -1;
static int last_wifi_state = -1;
static int last_fileserver_state = -1;

static lv_style_t st_card;
static lv_style_t st_card_focus;
static lv_style_t st_row;
static lv_style_t st_row_focus;
static lv_style_t st_btn;
static lv_style_t st_btn_focus;
static lv_style_t st_panel;
static lv_style_t st_bar_bg;
static lv_style_t st_bar_ind;
static lv_style_transition_dsc_t tr_fast;
static lv_style_transition_dsc_t tr_card;

static const lv_style_prop_t tr_fast_props[] = {
    LV_STYLE_BG_COLOR, LV_STYLE_BORDER_COLOR, LV_STYLE_BG_OPA,
    LV_STYLE_TEXT_COLOR, 0};
static const lv_style_prop_t tr_card_props[] = {
    LV_STYLE_BG_COLOR, LV_STYLE_BG_GRAD_COLOR, LV_STYLE_BORDER_COLOR,
    LV_STYLE_SHADOW_OPA, 0};

static const char *const page_titles[] = {
    "ESPlay",    "Applications", "Games", "Settings", "Wi-Fi",
    "Wi-Fi Networks", "Storage", "Battery", "About"};

static const char *const hints_nav =
    LV_SYMBOL_UP " " LV_SYMBOL_DOWN " Scroll  " LV_SYMBOL_BULLET "  B Back";
static const char *const hints_home =
    LV_SYMBOL_LEFT " " LV_SYMBOL_RIGHT " Move  " LV_SYMBOL_BULLET
    "  A Open  " LV_SYMBOL_BULLET "  MENU Settings";
static const char *const hints_settings =
    LV_SYMBOL_UP " " LV_SYMBOL_DOWN " Move  " LV_SYMBOL_BULLET "  "
    LV_SYMBOL_LEFT " " LV_SYMBOL_RIGHT " Adjust  " LV_SYMBOL_BULLET "  A Open";
static const char *const hints_list =
    "A Launch  " LV_SYMBOL_BULLET "  B Back  " LV_SYMBOL_BULLET "  MENU Settings";

static void ui_navigate(ui_page_t page);
static void update_status_icons(bool force);
static void show_dialog(const char *title, const char *message,
                        const char *confirm_text, dialog_action_cb_t confirm_cb,
                        bool has_cancel);
static void close_dialog_internal(bool rebuild);
static void format_setting_value(setting_row_ctx_t *ctx);
static void update_battery_page(void);
static void update_wifi_page(void);
static void refresh_wifi_rows(void);
static void ap_password_done_cb(const char *text);
static void sta_password_done_cb(const char *text);
static void show_keyboard(const char *title, const char *initial,
                          size_t max_len, bool masked,
                          keyboard_done_cb_t done_cb);
static void keyboard_discard(void);

static void init_styles(void) {
  lv_style_transition_dsc_init(&tr_fast, tr_fast_props, lv_anim_path_ease_in_out,
                               120, 0, NULL);
  lv_style_transition_dsc_init(&tr_card, tr_card_props, lv_anim_path_ease_out,
                               150, 0, NULL);

  lv_style_init(&st_row);
  lv_style_set_bg_color(&st_row, lv_color_hex(COL_SURFACE));
  lv_style_set_bg_opa(&st_row, LV_OPA_COVER);
  lv_style_set_radius(&st_row, 12);
  lv_style_set_border_width(&st_row, 2);
  lv_style_set_border_color(&st_row, lv_color_hex(COL_BORDER));
  lv_style_set_border_opa(&st_row, LV_OPA_COVER);
  lv_style_set_pad_all(&st_row, 0);
  lv_style_set_pad_left(&st_row, 12);
  lv_style_set_pad_right(&st_row, 12);
  lv_style_set_pad_column(&st_row, 8);
  lv_style_set_transition(&st_row, &tr_fast);

  lv_style_init(&st_row_focus);
  lv_style_set_bg_color(&st_row_focus, lv_color_hex(COL_SURFACE_FOCUS));
  lv_style_set_border_color(&st_row_focus, lv_color_hex(COL_ACCENT));
  lv_style_set_shadow_width(&st_row_focus, 10);
  lv_style_set_shadow_color(&st_row_focus, lv_color_hex(COL_ACCENT));
  lv_style_set_shadow_opa(&st_row_focus, LV_OPA_20);
  lv_style_set_shadow_ofs_y(&st_row_focus, 2);

  lv_style_init(&st_card);
  lv_style_set_bg_color(&st_card, lv_color_hex(COL_SURFACE));
  lv_style_set_bg_grad_color(&st_card, lv_color_hex(COL_SURFACE_ALT));
  lv_style_set_bg_grad_dir(&st_card, LV_GRAD_DIR_VER);
  lv_style_set_bg_opa(&st_card, LV_OPA_COVER);
  lv_style_set_radius(&st_card, 16);
  lv_style_set_border_width(&st_card, 2);
  lv_style_set_border_color(&st_card, lv_color_hex(COL_BORDER));
  lv_style_set_pad_all(&st_card, 8);
  lv_style_set_pad_row(&st_card, 6);
  lv_style_set_transition(&st_card, &tr_card);

  lv_style_init(&st_card_focus);
  lv_style_set_bg_color(&st_card_focus, lv_color_hex(COL_SURFACE_FOCUS));
  lv_style_set_bg_grad_color(&st_card_focus, lv_color_hex(0x1D4ED8));
  lv_style_set_border_color(&st_card_focus, lv_color_hex(COL_ACCENT));
  lv_style_set_shadow_width(&st_card_focus, 16);
  lv_style_set_shadow_color(&st_card_focus, lv_color_hex(COL_ACCENT));
  lv_style_set_shadow_opa(&st_card_focus, LV_OPA_30);
  lv_style_set_shadow_ofs_y(&st_card_focus, 4);

  lv_style_init(&st_btn);
  lv_style_set_bg_color(&st_btn, lv_color_hex(COL_SURFACE_ALT));
  lv_style_set_bg_opa(&st_btn, LV_OPA_COVER);
  lv_style_set_radius(&st_btn, 10);
  lv_style_set_border_width(&st_btn, 2);
  lv_style_set_border_color(&st_btn, lv_color_hex(COL_BORDER));
  lv_style_set_pad_all(&st_btn, 0);
  lv_style_set_pad_hor(&st_btn, 14);
  lv_style_set_text_color(&st_btn, lv_color_hex(COL_TEXT));
  lv_style_set_transition(&st_btn, &tr_fast);

  lv_style_init(&st_btn_focus);
  lv_style_set_bg_color(&st_btn_focus, lv_color_hex(COL_SURFACE_FOCUS));
  lv_style_set_border_color(&st_btn_focus, lv_color_hex(COL_ACCENT));
  lv_style_set_shadow_width(&st_btn_focus, 10);
  lv_style_set_shadow_color(&st_btn_focus, lv_color_hex(COL_ACCENT));
  lv_style_set_shadow_opa(&st_btn_focus, LV_OPA_20);

  lv_style_init(&st_panel);
  lv_style_set_bg_color(&st_panel, lv_color_hex(COL_SURFACE));
  lv_style_set_bg_opa(&st_panel, LV_OPA_COVER);
  lv_style_set_radius(&st_panel, 16);
  lv_style_set_border_width(&st_panel, 1);
  lv_style_set_border_color(&st_panel, lv_color_hex(COL_BORDER));
  lv_style_set_pad_all(&st_panel, 14);
  lv_style_set_shadow_width(&st_panel, 20);
  lv_style_set_shadow_color(&st_panel, lv_color_black());
  lv_style_set_shadow_opa(&st_panel, LV_OPA_40);
  lv_style_set_shadow_ofs_y(&st_panel, 6);

  lv_style_init(&st_bar_bg);
  lv_style_set_bg_color(&st_bar_bg, lv_color_hex(COL_BORDER));
  lv_style_set_bg_opa(&st_bar_bg, LV_OPA_COVER);

  lv_style_init(&st_bar_ind);
  lv_style_set_bg_color(&st_bar_ind, lv_color_hex(COL_ACCENT));
  lv_style_set_bg_opa(&st_bar_ind, LV_OPA_COVER);
}

static lv_obj_t *make_label(lv_obj_t *parent, const char *text,
                            const lv_font_t *font, uint32_t color) {
  lv_obj_t *label = lv_label_create(parent);
  lv_label_set_text(label, text);
  lv_obj_set_style_text_font(label, font, 0);
  lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
  return label;
}

static void make_bar(lv_obj_t *bar, int height) {
  lv_obj_set_height(bar, height);
  lv_obj_add_style(bar, &st_bar_bg, LV_PART_MAIN);
  lv_obj_add_style(bar, &st_bar_ind, LV_PART_INDICATOR);
  lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_MAIN);
  lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
}

static void format_bytes(uint64_t bytes, char *buf, size_t len) {
  if (bytes >= (1024ULL * 1024ULL * 1024ULL)) {
    snprintf(buf, len, "%.1f GB",
             (double)bytes / (1024.0 * 1024.0 * 1024.0));
  } else if (bytes >= (1024ULL * 1024ULL)) {
    snprintf(buf, len, "%.1f MB", (double)bytes / (1024.0 * 1024.0));
  } else if (bytes >= 1024ULL) {
    snprintf(buf, len, "%.0f KB", (double)bytes / 1024.0);
  } else {
    snprintf(buf, len, "%u B", (unsigned)bytes);
  }
}

static const char *battery_symbol(int pct, bool charging) {
  if (charging)
    return LV_SYMBOL_CHARGE;
  if (pct > 75)
    return LV_SYMBOL_BATTERY_FULL;
  if (pct > 50)
    return LV_SYMBOL_BATTERY_3;
  if (pct > 25)
    return LV_SYMBOL_BATTERY_2;
  if (pct > 10)
    return LV_SYMBOL_BATTERY_1;
  return LV_SYMBOL_BATTERY_EMPTY;
}

static void update_status_icons(bool force) {
  if (!initialized || !wifi_label || !fileserver_label || !battery_icon ||
      !battery_text)
    return;

  int mode = launcher_wifi_mode_get();
  int wifi_state = 0;
  uint32_t wifi_color = COL_TEXT_MUTED;
  if (mode == LAUNCHER_WIFI_AP) {
    wifi_state = 1;
    wifi_color = COL_ACCENT;
  } else if (mode == LAUNCHER_WIFI_STA) {
    if (launcher_wifi_sta_connected()) {
      wifi_state = 2;
      wifi_color = COL_SUCCESS;
    } else if (launcher_wifi_sta_connecting()) {
      wifi_state = 3;
      wifi_color = COL_WARN;
    } else {
      wifi_state = 1;
      wifi_color = COL_ACCENT;
    }
  }
  bool fs = launcher_fileserver_get();

  battery_state bat = {0};
  bool ok = battery_level_read(&bat);
  int pct = ok ? bat.percentage : 0;
  int st = ok ? (int)bat.state : -1;

  if (!force && last_wifi_state == wifi_state &&
      last_fileserver_state == (fs ? 1 : 0) && last_battery_pct == pct &&
      last_battery_state == st)
    return;

  last_wifi_state = wifi_state;
  last_fileserver_state = fs ? 1 : 0;
  last_battery_pct = pct;
  last_battery_state = st;

  lv_obj_set_style_text_color(wifi_label, lv_color_hex(wifi_color), 0);
  lv_obj_set_style_text_color(
      fileserver_label, lv_color_hex(fs ? COL_SUCCESS : COL_TEXT_MUTED), 0);

  bool charging = ok && (bat.state == CHARGING);
  lv_label_set_text(battery_icon, battery_symbol(pct, charging));
  lv_obj_set_style_text_color(battery_icon,
                              lv_color_hex(charging ? COL_SUCCESS : COL_TEXT),
                              0);

  if (ok)
    lv_label_set_text_fmt(battery_text, "%d%%", pct);
  else
    lv_label_set_text(battery_text, "--%");
}

static void build_chrome(const char *title, const char *hint) {
  lv_obj_t *topbar = lv_obj_create(screen);
  lv_obj_remove_flag(topbar, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(topbar, 320, 32);
  lv_obj_set_pos(topbar, 0, 0);
  lv_obj_set_style_bg_opa(topbar, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(topbar, 0, 0);
  lv_obj_set_style_pad_left(topbar, 14, 0);
  lv_obj_set_style_pad_right(topbar, 14, 0);
  lv_obj_set_style_pad_top(topbar, 2, 0);
  lv_obj_set_flex_flow(topbar, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(topbar, LV_FLEX_ALIGN_SPACE_BETWEEN,
                        LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

  title_label = make_label(topbar, title, FONT_MEDIUM, COL_TEXT);
  lv_obj_set_style_text_letter_space(title_label, 1, 0);

  lv_obj_t *status_row = lv_obj_create(topbar);
  lv_obj_remove_flag(status_row, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(status_row, 100, 20);
  lv_obj_set_style_bg_opa(status_row, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(status_row, 0, 0);
  lv_obj_set_style_pad_all(status_row, 0, 0);
  lv_obj_set_style_pad_column(status_row, 5, 0);
  lv_obj_set_flex_flow(status_row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(status_row, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER,
                        LV_FLEX_ALIGN_CENTER);

  wifi_label = make_label(status_row, LV_SYMBOL_WIFI, FONT_BASE, COL_TEXT_MUTED);
  fileserver_label =
      make_label(status_row, LV_SYMBOL_UPLOAD, FONT_BASE, COL_TEXT_MUTED);
  battery_icon =
      make_label(status_row, LV_SYMBOL_BATTERY_FULL, FONT_BASE, COL_TEXT);
  battery_text = make_label(status_row, "--%", FONT_SMALL, COL_TEXT_MUTED);

  lv_obj_t *divider = lv_obj_create(screen);
  lv_obj_remove_flag(divider, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(divider, 288, 1);
  lv_obj_set_pos(divider, 16, 32);
  lv_obj_set_style_bg_color(divider, lv_color_hex(COL_ACCENT), 0);
  lv_obj_set_style_bg_opa(divider, LV_OPA_30, 0);
  lv_obj_set_style_border_width(divider, 0, 0);
  lv_obj_set_style_radius(divider, 0, 0);
  lv_obj_set_style_pad_all(divider, 0, 0);

  content = lv_obj_create(screen);
  lv_obj_remove_flag(content, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(content, 320, 180);
  lv_obj_set_pos(content, 0, 34);
  lv_obj_set_style_bg_opa(content, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(content, 0, 0);
  lv_obj_set_style_pad_all(content, 0, 0);
  lv_obj_set_style_radius(content, 0, 0);

  hint_label =
      make_label(screen, hint ? hint : hints_nav, FONT_SMALL, COL_TEXT_MUTED);
  lv_obj_set_width(hint_label, 320);
  lv_obj_set_style_text_align(hint_label, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_pos(hint_label, 0, 220);

  update_status_icons(true);
}

static lv_obj_t *create_scroll_list(lv_obj_t *parent) {
  lv_obj_t *list = lv_obj_create(parent);
  lv_obj_set_size(list, 320, 180);
  lv_obj_set_pos(list, 0, 0);
  lv_obj_set_style_bg_opa(list, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(list, 0, 0);
  lv_obj_set_style_radius(list, 0, 0);
  lv_obj_set_style_pad_top(list, 2, 0);
  lv_obj_set_style_pad_bottom(list, 6, 0);
  lv_obj_set_style_pad_left(list, 14, 0);
  lv_obj_set_style_pad_right(list, 14, 0);
  lv_obj_set_style_pad_row(list, 5, 0);
  lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_scroll_dir(list, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_AUTO);
  lv_obj_set_style_bg_color(list, lv_color_hex(COL_ACCENT), LV_PART_SCROLLBAR);
  lv_obj_set_style_bg_opa(list, LV_OPA_COVER, LV_PART_SCROLLBAR);
  lv_obj_set_style_width(list, 3, LV_PART_SCROLLBAR);
  lv_obj_set_style_radius(list, 2, LV_PART_SCROLLBAR);
  return list;
}

static lv_obj_t *create_row(lv_obj_t *parent) {
  lv_obj_t *row = lv_button_create(parent);
  lv_obj_set_size(row, lv_pct(100), 40);
  lv_obj_add_style(row, &st_row, 0);
  lv_obj_add_style(row, &st_row_focus, LV_STATE_FOCUSED);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                        LV_FLEX_ALIGN_CENTER);
  return row;
}

static const char *wifi_mode_label(int mode) {
  switch (mode) {
  case LAUNCHER_WIFI_AP:
    return "Hotspot";
  case LAUNCHER_WIFI_STA:
    return "Connect";
  default:
    return "Off";
  }
}

static void format_setting_value(setting_row_ctx_t *ctx) {
  char buf[32];
  switch (ctx->id) {
  case SETTING_BRIGHTNESS: {
    int32_t v = launcher_brightness_get();
    snprintf(buf, sizeof(buf), "%ld%%", (long)v);
    if (ctx->value)
      lv_label_set_text(ctx->value, buf);
    if (ctx->bar)
      lv_bar_set_value(ctx->bar, v, LV_ANIM_OFF);
    break;
  }
  case SETTING_VOLUME: {
    int32_t v = launcher_volume_get();
    snprintf(buf, sizeof(buf), "%ld%%", (long)v);
    if (ctx->value)
      lv_label_set_text(ctx->value, buf);
    if (ctx->bar)
      lv_bar_set_value(ctx->bar, v, LV_ANIM_OFF);
    break;
  }
  case SETTING_WIFI:
  case SETTING_WIFI_MODE: {
    int mode = launcher_wifi_mode_get();
    if (ctx->value) {
      lv_label_set_text(ctx->value, wifi_mode_label(mode));
      lv_obj_set_style_text_color(
          ctx->value,
          lv_color_hex(mode != LAUNCHER_WIFI_OFF ? COL_ACCENT : COL_TEXT_MUTED),
          0);
    }
    if (ctx->icon)
      lv_obj_set_style_text_color(
          ctx->icon,
          lv_color_hex(mode != LAUNCHER_WIFI_OFF ? COL_ACCENT : COL_TEXT_MUTED),
          0);
    break;
  }
  case SETTING_AP_PASS: {
    if (!ctx->value)
      break;
    const char *pass = launcher_wifi_ap_password();
    lv_label_set_text(ctx->value, pass[0] ? pass : "Open");
    lv_obj_set_style_text_color(ctx->value, lv_color_hex(COL_TEXT_MUTED), 0);
    break;
  }
  case SETTING_STA_NETWORKS: {
    if (!ctx->value)
      break;
    if (launcher_wifi_sta_connected())
      lv_label_set_text(ctx->value, launcher_wifi_sta_ssid());
    else if (launcher_wifi_sta_connecting())
      lv_label_set_text(ctx->value, "Connecting");
    else
      lv_label_set_text(ctx->value, "Scan");
    lv_obj_set_style_text_color(ctx->value, lv_color_hex(COL_TEXT_MUTED), 0);
    break;
  }
  case SETTING_FILESERVER: {
    bool on = launcher_fileserver_get();
    if (ctx->value) {
      lv_label_set_text(ctx->value, on ? "ON" : "OFF");
      lv_obj_set_style_text_color(
          ctx->value, lv_color_hex(on ? COL_SUCCESS : COL_TEXT_MUTED), 0);
    }
    break;
  }
  case SETTING_STORAGE: {
    if (!ctx->value)
      break;
    if (!launcher_sdcard_mounted()) {
      lv_label_set_text(ctx->value, "No SD");
      lv_obj_set_style_text_color(ctx->value, lv_color_hex(COL_WARN), 0);
    } else {
      uint32_t tot = 0, fr = 0;
      sdcard_get_free_space(&tot, &fr);
      format_bytes((uint64_t)fr * 1024ULL, buf, sizeof(buf));
      lv_label_set_text(ctx->value, buf);
      lv_obj_set_style_text_color(ctx->value, lv_color_hex(COL_TEXT_MUTED), 0);
    }
    break;
  }
  case SETTING_BATTERY: {
    battery_state bat = {0};
    if (!ctx->value)
      break;
    if (battery_level_read(&bat)) {
      snprintf(buf, sizeof(buf), "%d%%", bat.percentage);
      lv_label_set_text(ctx->value, buf);
    } else {
      lv_label_set_text(ctx->value, "--%");
    }
    break;
  }
  default:
    break;
  }
}

static void scroll_row_visible(lv_obj_t *row) {
  lv_obj_t *list = lv_obj_get_parent(row);
  if (!list)
    return;

  lv_obj_update_layout(list);
  lv_area_t rc, lc;
  lv_obj_get_coords(row, &rc);
  lv_obj_get_coords(list, &lc);

  int32_t pad_top = lv_obj_get_style_pad_top(list, LV_PART_MAIN);
  int32_t pad_bottom = lv_obj_get_style_pad_bottom(list, LV_PART_MAIN);
  int32_t visible_top = lc.y1 + pad_top;
  int32_t visible_bottom = lc.y2 - pad_bottom;
  int32_t target = lv_obj_get_scroll_y(list);

  if (rc.y1 < visible_top)
    target += rc.y1 - visible_top;
  else if (rc.y2 > visible_bottom)
    target += rc.y2 - visible_bottom;
  else
    return;

  lv_obj_scroll_to_y(list, target, LV_ANIM_ON);
}

static void wifi_mode_step(int dir) {
  int mode = launcher_wifi_mode_get();
  int next = (mode + dir + 3) % 3;
  if (!launcher_wifi_mode_set(next)) {
    ui_show_error("Wi-Fi Error", "Unable to change Wi-Fi mode.");
    return;
  }
  update_status_icons(true);
  refresh_wifi_rows();
}

static bool begin_wifi_scan(void) {
  if (launcher_wifi_mode_get() != LAUNCHER_WIFI_STA) {
    if (!launcher_wifi_mode_set(LAUNCHER_WIFI_STA)) {
      ui_show_error("Wi-Fi Error", "Unable to enable Wi-Fi station mode.");
      return false;
    }
    update_status_icons(true);
  }
  if (launcher_wifi_scan_start() || launcher_wifi_scan_in_progress()) {
    scan_page_waiting = true;
  } else {
    ui_show_error("Wi-Fi Error", "Unable to start network scan.");
    return false;
  }
  return true;
}

static void open_wifi_scan(void) {
  if (!begin_wifi_scan())
    return;
  ui_navigate(UI_PAGE_WIFI_SCAN);
}

static void setting_row_event_cb(lv_event_t *e) {
  lv_event_code_t code = lv_event_get_code(e);
  setting_row_ctx_t *ctx = lv_event_get_user_data(e);
  lv_obj_t *row = lv_event_get_target(e);

  if (code == LV_EVENT_DELETE) {
    free(ctx);
    return;
  }
  if (!ctx)
    return;

  if (code == LV_EVENT_FOCUSED) {
    scroll_row_visible(row);
    format_setting_value(ctx);
  } else if (code == LV_EVENT_KEY) {
    uint32_t key = lv_event_get_key(e);
    if (key == LV_KEY_UP) {
      lv_group_focus_prev(group);
    } else if (key == LV_KEY_DOWN) {
      lv_group_focus_next(group);
    } else if (key == LV_KEY_HOME) {
      ui_navigate(current_page == UI_PAGE_SETTINGS ? UI_PAGE_HOME
                                                   : UI_PAGE_SETTINGS);
    } else if (key == LV_KEY_LEFT || key == LV_KEY_RIGHT) {
      int dir = (key == LV_KEY_RIGHT) ? 1 : -1;
      if (ctx->id == SETTING_BRIGHTNESS) {
        launcher_brightness_set(launcher_brightness_get() + dir * 10);
        format_setting_value(ctx);
      } else if (ctx->id == SETTING_VOLUME) {
        launcher_volume_set(launcher_volume_get() + dir * 5);
        format_setting_value(ctx);
      } else if (ctx->id == SETTING_WIFI || ctx->id == SETTING_WIFI_MODE) {
        wifi_mode_step(dir);
      } else if (ctx->id == SETTING_FILESERVER) {
        launcher_fileserver_toggle();
        refresh_wifi_rows();
        update_status_icons(true);
      }
    }
  } else if (code == LV_EVENT_CLICKED) {
    switch (ctx->id) {
    case SETTING_WIFI:
      ui_navigate(UI_PAGE_WIFI);
      break;
    case SETTING_WIFI_MODE:
      wifi_mode_step(1);
      break;
    case SETTING_AP_PASS:
      show_keyboard("Hotspot Password", launcher_wifi_ap_password(), 63, false,
                    ap_password_done_cb);
      break;
    case SETTING_STA_NETWORKS:
      open_wifi_scan();
      break;
    case SETTING_FILESERVER:
      launcher_fileserver_toggle();
      refresh_wifi_rows();
      update_status_icons(true);
      break;
    case SETTING_STORAGE:
      ui_navigate(UI_PAGE_STORAGE);
      break;
    case SETTING_BATTERY:
      ui_navigate(UI_PAGE_BATTERY);
      break;
    case SETTING_ABOUT:
      ui_navigate(UI_PAGE_ABOUT);
      break;
    case SETTING_POWER:
      show_dialog("Power Off",
                  "Put ESPlay into deep sleep?\nPress MENU to wake it up.",
                  "Power Off", launcher_power_off, true);
      break;
    default:
      break;
    }
  } else if (code == LV_EVENT_CANCEL) {
    if (current_page == UI_PAGE_WIFI || current_page == UI_PAGE_WIFI_SCAN)
      ui_navigate(UI_PAGE_SETTINGS);
    else
      ui_navigate(UI_PAGE_HOME);
  }
}

static void app_row_event_cb(lv_event_t *e) {
  lv_event_code_t code = lv_event_get_code(e);
  app_row_ctx_t *ctx = lv_event_get_user_data(e);
  lv_obj_t *row = lv_event_get_target(e);

  if (code == LV_EVENT_DELETE) {
    free(ctx);
    return;
  }
  if (!ctx)
    return;

  if (code == LV_EVENT_FOCUSED) {
    scroll_row_visible(row);
  } else if (code == LV_EVENT_KEY) {
    uint32_t key = lv_event_get_key(e);
    if (key == LV_KEY_UP)
      lv_group_focus_prev(group);
    else if (key == LV_KEY_DOWN)
      lv_group_focus_next(group);
    else if (key == LV_KEY_HOME)
      ui_navigate(UI_PAGE_SETTINGS);
  } else if (code == LV_EVENT_CLICKED) {
    launcher_launch_app(ctx->name, ctx->fd);
  } else if (code == LV_EVENT_CANCEL) {
    ui_navigate(UI_PAGE_HOME);
  }
}

static void home_card_event_cb(lv_event_t *e) {
  lv_event_code_t code = lv_event_get_code(e);
  home_card_ctx_t *ctx = lv_event_get_user_data(e);

  if (code == LV_EVENT_DELETE) {
    free(ctx);
    return;
  }
  if (!ctx)
    return;

  if (code == LV_EVENT_FOCUSED) {
    if (ctx->subtitle)
      lv_label_set_text(ctx->subtitle, ctx->desc);
  } else if (code == LV_EVENT_KEY) {
    uint32_t key = lv_event_get_key(e);
    if (key == LV_KEY_LEFT)
      lv_group_focus_prev(group);
    else if (key == LV_KEY_RIGHT)
      lv_group_focus_next(group);
    else if (key == LV_KEY_HOME)
      ui_navigate(UI_PAGE_SETTINGS);
  } else if (code == LV_EVENT_CLICKED) {
    ui_navigate(ctx->page);
  }
}

static void nav_row_event_cb(lv_event_t *e) {
  lv_event_code_t code = lv_event_get_code(e);
  nav_row_ctx_t *ctx = lv_event_get_user_data(e);
  lv_obj_t *row = lv_event_get_target(e);

  if (code == LV_EVENT_DELETE) {
    free(ctx);
    return;
  }
  if (!ctx)
    return;

  if (code == LV_EVENT_FOCUSED) {
    if (!ctx->scroll_list)
      scroll_row_visible(row);
  } else if (code == LV_EVENT_KEY) {
    uint32_t key = lv_event_get_key(e);
    if (ctx->scroll_list && (key == LV_KEY_UP || key == LV_KEY_DOWN)) {
      int32_t y = lv_obj_get_scroll_y(ctx->scroll_list);
      y += (key == LV_KEY_DOWN) ? 36 : -36;
      lv_obj_scroll_to_y(ctx->scroll_list, y, LV_ANIM_ON);
    } else if (key == LV_KEY_UP) {
      lv_group_focus_prev(group);
    } else if (key == LV_KEY_DOWN) {
      lv_group_focus_next(group);
    } else if (key == LV_KEY_HOME) {
      ui_navigate(current_page == UI_PAGE_SETTINGS ? UI_PAGE_HOME
                                                   : UI_PAGE_SETTINGS);
    }
  } else if (code == LV_EVENT_CLICKED) {
    if (ctx->refresh) {
      if (current_page == UI_PAGE_WIFI_SCAN) {
        if (!begin_wifi_scan())
          return;
      }
      ui_navigate(current_page);
    } else {
      ui_navigate(ctx->target);
    }
  } else if (code == LV_EVENT_CANCEL) {
    if (current_page == UI_PAGE_WIFI_SCAN)
      ui_navigate(UI_PAGE_WIFI);
    else
      ui_navigate(ctx->refresh ? UI_PAGE_HOME : ctx->target);
  }
}

static void add_nav_row(lv_obj_t *list, const char *icon, const char *text,
                        ui_page_t target, bool refresh, lv_obj_t *scroll_list,
                        lv_obj_t **first) {
  lv_obj_t *row = create_row(list);
  make_label(row, icon, FONT_MEDIUM, COL_ACCENT);
  lv_obj_t *label = make_label(row, text, FONT_MEDIUM, COL_TEXT);
  lv_obj_set_flex_grow(label, 1);
  lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);

  nav_row_ctx_t *ctx = calloc(1, sizeof(nav_row_ctx_t));
  if (ctx) {
    ctx->target = target;
    ctx->refresh = refresh;
    ctx->scroll_list = scroll_list;
    lv_obj_add_event_cb(row, nav_row_event_cb, LV_EVENT_ALL, ctx);
  }
  if (first && !*first)
    *first = row;
}

static void page_home(void) {
  build_chrome(page_titles[UI_PAGE_HOME], hints_home);

  lv_obj_t *subtitle = make_label(content, "", FONT_BASE, COL_TEXT_MUTED);
  lv_obj_set_width(subtitle, 300);
  lv_obj_set_style_text_align(subtitle, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_pos(subtitle, 10, 150);

  static const struct {
    const char *label;
    const char *desc;
    const lv_image_dsc_t *img;
    ui_page_t page;
  } cards[3] = {
      {"Apps", "Installed applications and tools", &apps, UI_PAGE_APPS},
      {"Games", "Game packages and emulator cores", &games, UI_PAGE_GAMES},
      {"Settings", "Brightness, audio, Wi-Fi and system info", &settings,
       UI_PAGE_SETTINGS},
  };

  lv_obj_t *first = NULL;
  for (int i = 0; i < 3; ++i) {
    lv_obj_t *card = lv_button_create(content);
    lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(card, 96, 108);
    lv_obj_set_pos(card, 8 + i * 104, 22);
    lv_obj_add_style(card, &st_card, 0);
    lv_obj_add_style(card, &st_card_focus, LV_STATE_FOCUSED);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    lv_obj_t *img = lv_image_create(card);
    lv_image_set_src(img, cards[i].img);
    make_label(card, cards[i].label, FONT_MEDIUM, COL_TEXT);

    home_card_ctx_t *ctx = calloc(1, sizeof(home_card_ctx_t));
    if (ctx) {
      ctx->page = cards[i].page;
      ctx->subtitle = subtitle;
      ctx->desc = cards[i].desc;
      lv_obj_add_event_cb(card, home_card_event_cb, LV_EVENT_ALL, ctx);
    }
    if (!first)
      first = card;
  }

  if (first)
    lv_group_focus_obj(first);
}

static int glob_filter(const char *name, void *filterarg) {
  const char *glob = (const char *)filterarg;
  for (const char *p = glob; p != NULL; p = strchr(p, ',')) {
    char ppart[128];
    if (*p == ',')
      p++;
    strncpy(ppart, p, sizeof(ppart) - 1);
    ppart[sizeof(ppart) - 1] = '\0';
    char *pend = strchr(ppart, ',');
    if (pend)
      *pend = '\0';
    if (fnmatch(ppart, name, FNM_CASEFOLD) == 0)
      return 1;
  }
  return 0;
}

static appfs_handle_t next_filtered_entry(appfs_handle_t fd, const char *glob,
                                          const char **name, int *size) {
  while (1) {
    fd = appfsNextEntry(fd);
    if (fd == APPFS_INVALID_FD)
      break;
    const char *entry_name = NULL;
    appfsEntryInfo(fd, &entry_name, size);
    if (entry_name && glob_filter(entry_name, (void *)glob)) {
      if (name)
        *name = entry_name;
      return fd;
    }
  }
  return APPFS_INVALID_FD;
}

static void add_app_row(lv_obj_t *list, const char *name, appfs_handle_t fd,
                        int size, bool is_app, lv_obj_t **first) {
  lv_obj_t *row = create_row(list);
  make_label(row, is_app ? LV_SYMBOL_FILE : LV_SYMBOL_PLAY, FONT_MEDIUM,
             COL_ACCENT);

  lv_obj_t *label = make_label(row, name, FONT_MEDIUM, COL_TEXT);
  lv_obj_set_flex_grow(label, 1);
  lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);

  char meta[24];
  if (size >= 1024 * 1024)
    snprintf(meta, sizeof(meta), "%.1f MB", (double)size / (1024.0 * 1024.0));
  else
    snprintf(meta, sizeof(meta), "%d KB", size / 1024);
  make_label(row, meta, FONT_SMALL, COL_TEXT_MUTED);

  app_row_ctx_t *ctx = calloc(1, sizeof(app_row_ctx_t));
  if (ctx) {
    ctx->fd = fd;
    snprintf(ctx->name, sizeof(ctx->name), "%s", name);
    lv_obj_add_event_cb(row, app_row_event_cb, LV_EVENT_ALL, ctx);
  }
  if (first && !*first)
    *first = row;
}

static void page_list(ui_page_t page) {
  bool is_apps = (page == UI_PAGE_APPS);
  build_chrome(page_titles[page], hints_list);

  lv_obj_t *list = create_scroll_list(content);
  const char *glob = is_apps ? "*.app" : "*.emu,*.game";
  appfs_handle_t fd = APPFS_INVALID_FD;
  const char *name = NULL;
  int size = 0;
  int count = 0;
  lv_obj_t *first = NULL;

  while (1) {
    fd = next_filtered_entry(fd, glob, &name, &size);
    if (fd == APPFS_INVALID_FD)
      break;
    add_app_row(list, name, fd, size, is_apps, &first);
    count++;
  }

  if (count == 0) {
    lv_obj_t *icon =
        make_label(list, is_apps ? LV_SYMBOL_DOWNLOAD : LV_SYMBOL_PLAY,
                   FONT_HERO, COL_BORDER);
    lv_obj_set_width(icon, lv_pct(100));
    lv_obj_set_style_text_align(icon, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_pad_top(icon, 14, 0);

    lv_obj_t *empty_title =
        make_label(list, is_apps ? "No applications yet" : "No games yet",
                   FONT_MEDIUM, COL_TEXT);
    lv_obj_set_width(empty_title, lv_pct(100));
    lv_obj_set_style_text_align(empty_title, LV_TEXT_ALIGN_CENTER, 0);

    char desc[128];
    if (!launcher_fileserver_get()) {
      snprintf(desc, sizeof(desc),
               "Enable File Server in Settings to upload files.");
    } else if (launcher_wifi_mode_get() == LAUNCHER_WIFI_AP) {
      snprintf(desc, sizeof(desc),
               "Connect to Wi-Fi 'ESPLAY' and upload\na file from http://192.168.4.1");
    } else if (launcher_wifi_sta_connected()) {
      snprintf(desc, sizeof(desc),
               "Open http://%s from a device\non the same network to upload.",
               launcher_wifi_sta_ip());
    } else {
      snprintf(desc, sizeof(desc),
               "Enable Wi-Fi Hotspot or connect to a\nnetwork in Settings to upload.");
    }
    lv_obj_t *empty_desc = make_label(list, desc, FONT_BASE, COL_TEXT_MUTED);
    lv_obj_set_width(empty_desc, lv_pct(100));
    lv_obj_set_style_text_align(empty_desc, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(empty_desc, LV_LABEL_LONG_WRAP);

    add_nav_row(list, LV_SYMBOL_REFRESH, "Refresh", page, true, NULL, &first);
  }

  if (hint_label) {
    if (count == 0) {
      lv_label_set_text(
          hint_label, "A Refresh  " LV_SYMBOL_BULLET "  B Back  " LV_SYMBOL_BULLET
                      "  MENU Settings");
    } else {
      lv_label_set_text_fmt(
          hint_label,
          "%d %s  " LV_SYMBOL_BULLET "  A Launch  " LV_SYMBOL_BULLET
          "  B Back  " LV_SYMBOL_BULLET "  MENU Settings",
          count, is_apps ? (count == 1 ? "app" : "apps")
                         : (count == 1 ? "game" : "games"));
    }
  }

  if (first)
    lv_group_focus_obj(first);
}

static setting_row_ctx_t *add_setting_row(lv_obj_t *list, const char *icon,
                                          const char *text, setting_id_t id,
                                          lv_obj_t **first) {
  lv_obj_t *row = create_row(list);
  lv_obj_t *icon_label = make_label(row, icon, FONT_MEDIUM, COL_ACCENT);
  lv_obj_set_width(icon_label, 22);

  lv_obj_t *label = make_label(row, text, FONT_MEDIUM, COL_TEXT);
  lv_obj_set_flex_grow(label, 1);
  lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);

  lv_obj_t *bar = NULL;
  if (id == SETTING_BRIGHTNESS || id == SETTING_VOLUME) {
    bar = lv_bar_create(row);
    lv_obj_set_size(bar, 52, 6);
    lv_bar_set_range(bar, 0, 100);
    make_bar(bar, 6);
  }

  lv_obj_t *value = make_label(row, "", FONT_BASE, COL_TEXT_MUTED);
  lv_obj_set_style_min_width(value, 42, 0);
  lv_obj_set_style_max_width(value, 112, 0);
  lv_label_set_long_mode(value, LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_align(value, LV_TEXT_ALIGN_RIGHT, 0);

  setting_row_ctx_t *ctx = calloc(1, sizeof(setting_row_ctx_t));
  if (ctx) {
    ctx->id = id;
    ctx->row = row;
    ctx->icon = icon_label;
    ctx->value = value;
    ctx->bar = bar;
    setting_rows[id] = ctx;
    format_setting_value(ctx);
    lv_obj_add_event_cb(row, setting_row_event_cb, LV_EVENT_ALL, ctx);
  }

  if (first && !*first)
    *first = row;
  return ctx;
}

static void page_settings(void) {
  build_chrome(page_titles[UI_PAGE_SETTINGS], hints_settings);
  memset(setting_rows, 0, sizeof(setting_rows));

  lv_obj_t *list = create_scroll_list(content);
  lv_obj_t *first = NULL;

  add_setting_row(list, LV_SYMBOL_TINT, "Brightness", SETTING_BRIGHTNESS, &first);
  add_setting_row(list, LV_SYMBOL_VOLUME_MAX, "Volume", SETTING_VOLUME, &first);
  add_setting_row(list, LV_SYMBOL_WIFI, "Wi-Fi", SETTING_WIFI, &first);
  add_setting_row(list, LV_SYMBOL_SD_CARD, "Storage", SETTING_STORAGE, &first);
  add_setting_row(list, LV_SYMBOL_BATTERY_FULL, "Battery", SETTING_BATTERY, &first);
  add_setting_row(list, LV_SYMBOL_LIST, "About ESPlay", SETTING_ABOUT, &first);
  add_setting_row(list, LV_SYMBOL_POWER, "Power Off", SETTING_POWER, &first);

  if (first)
    lv_group_focus_obj(first);
}

static lv_obj_t *create_info_card(lv_obj_t *parent) {
  lv_obj_t *card = lv_obj_create(parent);
  lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_style(card, &st_panel, 0);
  lv_obj_set_width(card, lv_pct(100));
  lv_obj_set_height(card, LV_SIZE_CONTENT);
  lv_obj_set_style_pad_row(card, 8, 0);
  lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
  return card;
}

static lv_obj_t *add_info_line_ret(lv_obj_t *parent, const char *key,
                                   const char *value) {
  lv_obj_t *row = lv_obj_create(parent);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(row, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(row, 0, 0);
  lv_obj_set_style_pad_all(row, 0, 0);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                        LV_FLEX_ALIGN_CENTER);

  make_label(row, key, FONT_BASE, COL_TEXT_MUTED);
  lv_obj_t *val = make_label(row, value, FONT_BASE, COL_TEXT);
  lv_obj_set_style_max_width(val, 190, 0);
  lv_label_set_long_mode(val, LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_align(val, LV_TEXT_ALIGN_RIGHT, 0);
  return val;
}

static void add_info_line(lv_obj_t *parent, const char *key,
                          const char *value) {
  add_info_line_ret(parent, key, value);
}

static void update_wifi_page(void) {
  if (!wifi_page_status)
    return;

  int mode = launcher_wifi_mode_get();
  const char *status = "Off";
  uint32_t status_color = COL_TEXT_MUTED;
  if (mode == LAUNCHER_WIFI_AP) {
    status = "Hotspot active";
    status_color = COL_SUCCESS;
  } else if (mode == LAUNCHER_WIFI_STA) {
    if (launcher_wifi_sta_connected()) {
      status = "Connected";
      status_color = COL_SUCCESS;
    } else if (launcher_wifi_sta_connecting()) {
      status = "Connecting...";
      status_color = COL_WARN;
    } else {
      status = "Not connected";
      status_color = COL_TEXT_MUTED;
    }
  }
  lv_label_set_text(wifi_page_status, status);
  lv_obj_set_style_text_color(wifi_page_status, lv_color_hex(status_color), 0);

  const char *ssid = "-";
  if (mode == LAUNCHER_WIFI_STA) {
    const char *sta_ssid = launcher_wifi_sta_ssid();
    if (sta_ssid[0])
      ssid = sta_ssid;
  } else if (mode == LAUNCHER_WIFI_AP) {
    ssid = ESPLAY_WIFI_SSID;
  }
  lv_label_set_text(wifi_page_ssid, ssid);

  const char *ip = "-";
  if (mode == LAUNCHER_WIFI_AP) {
    ip = "192.168.4.1";
  } else if (mode == LAUNCHER_WIFI_STA && launcher_wifi_sta_connected()) {
    const char *sta_ip = launcher_wifi_sta_ip();
    if (sta_ip[0])
      ip = sta_ip;
  }
  lv_label_set_text(wifi_page_ip, ip);

  bool fs = launcher_fileserver_get();
  char url[64];
  if (!fs) {
    snprintf(url, sizeof(url), "File server off");
  } else if (mode == LAUNCHER_WIFI_AP) {
    snprintf(url, sizeof(url), "http://192.168.4.1");
  } else if (mode == LAUNCHER_WIFI_STA && launcher_wifi_sta_connected()) {
    snprintf(url, sizeof(url), "http://%s", launcher_wifi_sta_ip());
  } else {
    snprintf(url, sizeof(url), "Not connected");
  }
  lv_label_set_text(wifi_page_url, url);
}

static void refresh_wifi_rows(void) {
  static const setting_id_t ids[] = {
      SETTING_WIFI, SETTING_WIFI_MODE, SETTING_AP_PASS,
      SETTING_STA_NETWORKS, SETTING_FILESERVER};
  for (size_t i = 0; i < sizeof(ids) / sizeof(ids[0]); i++) {
    if (setting_rows[ids[i]])
      format_setting_value(setting_rows[ids[i]]);
  }
  update_wifi_page();
}

static void page_wifi(void) {
  build_chrome(page_titles[UI_PAGE_WIFI], hints_settings);
  wifi_page_status = NULL;
  wifi_page_ssid = NULL;
  wifi_page_ip = NULL;
  wifi_page_url = NULL;

  lv_obj_t *list = create_scroll_list(content);
  lv_obj_t *first = NULL;

  add_nav_row(list, LV_SYMBOL_LEFT, "Back", UI_PAGE_SETTINGS, false, NULL,
              &first);

  lv_obj_t *card = create_info_card(list);
  lv_obj_set_style_pad_all(card, 10, 0);
  lv_obj_set_style_pad_row(card, 4, 0);
  make_label(card, LV_SYMBOL_WIFI "  Connection", FONT_BASE, COL_ACCENT);
  wifi_page_status = add_info_line_ret(card, "Status", "");
  wifi_page_ssid = add_info_line_ret(card, "SSID", "");
  wifi_page_ip = add_info_line_ret(card, "IP Address", "");
  wifi_page_url = add_info_line_ret(card, "Web UI", "");
  update_wifi_page();

  add_setting_row(list, LV_SYMBOL_WIFI, "Wi-Fi Mode", SETTING_WIFI_MODE,
                  &first);
  add_setting_row(list, LV_SYMBOL_EDIT, "Hotspot Password", SETTING_AP_PASS,
                  &first);
  add_setting_row(list, LV_SYMBOL_LIST, "Wi-Fi Networks",
                  SETTING_STA_NETWORKS, &first);
  add_setting_row(list, LV_SYMBOL_UPLOAD, "File Server", SETTING_FILESERVER,
                  &first);

  if (first)
    lv_group_focus_obj(first);
}

static void wifi_connect_ssid(const char *ssid, const char *password) {
  if (!launcher_wifi_sta_connect(ssid, password)) {
    ui_show_error("Wi-Fi Error", "Failed to start Wi-Fi connection.");
    return;
  }
  update_status_icons(true);
  ui_navigate(UI_PAGE_WIFI);
}

static void ap_password_done_cb(const char *text) {
  size_t len = strlen(text);
  if (len > 0 && len < 8) {
    ui_show_error("Invalid Password",
                  "Use 8-63 characters, or leave empty for an open hotspot.");
    return;
  }
  if (!launcher_wifi_ap_password_set(text)) {
    ui_show_error("Wi-Fi Error", "Unable to update hotspot password.");
    return;
  }
  refresh_wifi_rows();
}

static void sta_password_done_cb(const char *text) {
  size_t len = strlen(text);
  if (len > 0 && len < 8) {
    ui_show_error("Invalid Password",
                  "Wi-Fi password must be 8-63 characters.");
    return;
  }
  wifi_connect_ssid(pending_ssid, text);
}

static void wifi_scan_row_event_cb(lv_event_t *e) {
  lv_event_code_t code = lv_event_get_code(e);
  wifi_scan_row_ctx_t *ctx = lv_event_get_user_data(e);
  lv_obj_t *row = lv_event_get_target(e);

  if (code == LV_EVENT_DELETE) {
    free(ctx);
    return;
  }
  if (!ctx)
    return;

  if (code == LV_EVENT_FOCUSED) {
    scroll_row_visible(row);
  } else if (code == LV_EVENT_KEY) {
    uint32_t key = lv_event_get_key(e);
    if (key == LV_KEY_UP)
      lv_group_focus_prev(group);
    else if (key == LV_KEY_DOWN)
      lv_group_focus_next(group);
    else if (key == LV_KEY_HOME)
      ui_navigate(UI_PAGE_SETTINGS);
  } else if (code == LV_EVENT_CLICKED) {
    if (ctx->secure) {
      snprintf(pending_ssid, sizeof(pending_ssid), "%s", ctx->ssid);
      show_keyboard("Wi-Fi Password", "", 63, true, sta_password_done_cb);
    } else {
      wifi_connect_ssid(ctx->ssid, "");
    }
  } else if (code == LV_EVENT_CANCEL) {
    ui_navigate(UI_PAGE_WIFI);
  }
}

static void add_wifi_scan_row(lv_obj_t *list,
                              const launcher_wifi_scan_entry_t *entry,
                              lv_obj_t **first) {
  lv_obj_t *row = create_row(list);
  bool secure = entry->authmode != WIFI_AUTH_OPEN;
  make_label(row, secure ? LV_SYMBOL_EYE_CLOSE : LV_SYMBOL_WIFI, FONT_MEDIUM,
             secure ? COL_WARN : COL_ACCENT);

  lv_obj_t *label = make_label(row, entry->ssid, FONT_MEDIUM, COL_TEXT);
  lv_obj_set_flex_grow(label, 1);
  lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);

  char meta[24];
  snprintf(meta, sizeof(meta), "%d dBm", entry->rssi);
  make_label(row, meta, FONT_SMALL, COL_TEXT_MUTED);

  wifi_scan_row_ctx_t *ctx = calloc(1, sizeof(wifi_scan_row_ctx_t));
  if (ctx) {
    strlcpy(ctx->ssid, entry->ssid, sizeof(ctx->ssid));
    ctx->secure = secure;
    lv_obj_add_event_cb(row, wifi_scan_row_event_cb, LV_EVENT_ALL, ctx);
  }
  if (first && !*first)
    *first = row;
}

static void page_wifi_scan(void) {
  build_chrome(page_titles[UI_PAGE_WIFI_SCAN], hints_list);
  lv_obj_t *list = create_scroll_list(content);
  lv_obj_t *first = NULL;

  add_nav_row(list, LV_SYMBOL_LEFT, "Back", UI_PAGE_WIFI, false, NULL,
              &first);

  if (scan_page_waiting || launcher_wifi_scan_in_progress()) {
    lv_obj_t *spinner = lv_spinner_create(list);
    lv_obj_set_size(spinner, 28, 28);
    lv_obj_set_style_arc_color(spinner, lv_color_hex(COL_ACCENT),
                               LV_PART_INDICATOR);
    lv_obj_set_style_arc_width(spinner, 3, LV_PART_INDICATOR);
    lv_obj_t *label = make_label(list, "Scanning for networks...", FONT_BASE,
                                 COL_TEXT_MUTED);
    lv_obj_set_width(label, lv_pct(100));
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
  } else {
    launcher_wifi_scan_entry_t results[LAUNCHER_WIFI_MAX_SCAN];
    int count = launcher_wifi_scan_results(results, LAUNCHER_WIFI_MAX_SCAN);
    for (int i = 0; i < count; i++)
      add_wifi_scan_row(list, &results[i], &first);

    if (count == 0) {
      lv_obj_t *label = make_label(list, "No networks found", FONT_BASE,
                                   COL_TEXT_MUTED);
      lv_obj_set_width(label, lv_pct(100));
      lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    }
    add_nav_row(list, LV_SYMBOL_REFRESH, "Scan Again", UI_PAGE_WIFI_SCAN, true,
                NULL, &first);
  }

  if (hint_label)
    lv_label_set_text(hint_label,
                      "A Connect  " LV_SYMBOL_BULLET "  B Back  " LV_SYMBOL_BULLET
                      "  MENU Settings");
  if (first)
    lv_group_focus_obj(first);
}

static void kb_key_set(kb_key_t *key, const char *label, kb_action_t action,
                       char ch) {
  memset(key, 0, sizeof(*key));
  snprintf(key->label, sizeof(key->label), "%s", label);
  key->action = action;
  key->ch = ch;
}

static char kb_letter_char(char c) {
  if (kb.upper && c >= 'a' && c <= 'z')
    return (char)(c - 'a' + 'A');
  return c;
}

static void keyboard_update_selection(void) {
  for (int r = 0; r < kb.row_count; r++) {
    for (int c = 0; c < kb.row_lens[r]; c++) {
      lv_obj_t *btn = kb.keys[r][c].btn;
      if (!btn)
        continue;
      if (r == kb.sel_row && c == kb.sel_col)
        lv_obj_add_state(btn, LV_STATE_FOCUSED);
      else
        lv_obj_remove_state(btn, LV_STATE_FOCUSED);
    }
  }
}

static void keyboard_update_input(void) {
  if (!kb.input_label)
    return;
  char shown[82];
  size_t len = strlen(kb.value);
  size_t start = len > 24 ? len - 24 : 0;
  size_t pos = 0;
  for (size_t i = start; i < len && pos < sizeof(shown) - 3; i++)
    shown[pos++] = kb.masked ? '*' : kb.value[i];
  shown[pos++] = '_';
  shown[pos] = '\0';
  lv_label_set_text(kb.input_label, shown);
}

static void keyboard_rebuild(void) {
  if (!kb.grid)
    return;

  lv_obj_clean(kb.grid);
  memset(kb.keys, 0, sizeof(kb.keys));
  memset(kb.row_lens, 0, sizeof(kb.row_lens));

  int r = 0;
  if (!kb.symbols) {
    const char *rows[] = {"1234567890", "qwertyuiop", "asdfghjkl", "zxcvbnm"};
    kb.row_lens[r] = 10;
    for (int i = 0; i < 10; i++)
      kb_key_set(&kb.keys[r][i], (char[]){rows[0][i], '\0'}, KB_KEY_CHAR,
                 rows[0][i]);
    r++;
    kb.row_lens[r] = 10;
    for (int i = 0; i < 10; i++) {
      char ch = kb_letter_char(rows[1][i]);
      kb_key_set(&kb.keys[r][i], (char[]){ch, '\0'}, KB_KEY_CHAR, ch);
    }
    r++;
    kb.row_lens[r] = 10;
    for (int i = 0; i < 9; i++) {
      char ch = kb_letter_char(rows[2][i]);
      kb_key_set(&kb.keys[r][i], (char[]){ch, '\0'}, KB_KEY_CHAR, ch);
    }
    kb_key_set(&kb.keys[r][9], "Del", KB_KEY_DEL, 0);
    r++;
    kb.row_lens[r] = 10;
    kb_key_set(&kb.keys[r][0], "Shift", KB_KEY_SHIFT, 0);
    for (int i = 0; i < 7; i++) {
      char ch = kb_letter_char(rows[3][i]);
      kb_key_set(&kb.keys[r][i + 1], (char[]){ch, '\0'}, KB_KEY_CHAR, ch);
    }
    kb_key_set(&kb.keys[r][8], ".", KB_KEY_CHAR, '.');
    kb_key_set(&kb.keys[r][9], "_", KB_KEY_CHAR, '_');
    r++;
    kb.row_count = 5;
    kb.row_lens[r] = 5;
    kb_key_set(&kb.keys[r][0], "Cancel", KB_KEY_CANCEL, 0);
    kb_key_set(&kb.keys[r][1], "123#", KB_KEY_MODE, 0);
    kb_key_set(&kb.keys[r][2], "Space", KB_KEY_SPACE, 0);
    kb_key_set(&kb.keys[r][3], "Clear", KB_KEY_CLEAR, 0);
    kb_key_set(&kb.keys[r][4], "OK", KB_KEY_OK, 0);
  } else {
    const char *sym_rows[] = {"!@#$%^&*()", "-_=+[]{};:", "'\",./\\|~`?"};
    for (int row = 0; row < 3; row++) {
      kb.row_lens[r] = 10;
      for (int i = 0; i < 10; i++)
        kb_key_set(&kb.keys[r][i], (char[]){sym_rows[row][i], '\0'},
                   KB_KEY_CHAR, sym_rows[row][i]);
      r++;
    }
    kb.row_count = 4;
    kb.row_lens[r] = 5;
    kb_key_set(&kb.keys[r][0], "Cancel", KB_KEY_CANCEL, 0);
    kb_key_set(&kb.keys[r][1], "ABC", KB_KEY_MODE, 0);
    kb_key_set(&kb.keys[r][2], "Space", KB_KEY_SPACE, 0);
    kb_key_set(&kb.keys[r][3], "Clear", KB_KEY_CLEAR, 0);
    kb_key_set(&kb.keys[r][4], "OK", KB_KEY_OK, 0);
  }

  const int grid_w = 296;
  for (r = 0; r < kb.row_count; r++) {
    lv_obj_t *row_obj = lv_obj_create(kb.grid);
    lv_obj_remove_flag(row_obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(row_obj, lv_pct(100), 26);
    lv_obj_set_style_bg_opa(row_obj, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(row_obj, 0, 0);
    lv_obj_set_style_pad_all(row_obj, 0, 0);
    lv_obj_set_style_pad_column(row_obj, 2, 0);
    lv_obj_set_flex_flow(row_obj, LV_FLEX_FLOW_ROW);

    int n = kb.row_lens[r];
    int key_w = (grid_w - (n - 1) * 2) / n;
    for (int c = 0; c < n; c++) {
      lv_obj_t *btn = lv_button_create(row_obj);
      lv_obj_set_size(btn, key_w, 26);
      lv_obj_add_style(btn, &st_btn, 0);
      lv_obj_add_style(btn, &st_btn_focus, LV_STATE_FOCUSED);
      lv_obj_set_style_pad_all(btn, 0, 0);
      lv_obj_set_style_radius(btn, 6, 0);
      lv_obj_t *label = make_label(btn, kb.keys[r][c].label, FONT_SMALL,
                                   COL_TEXT);
      lv_obj_center(label);
      kb.keys[r][c].btn = btn;
    }
  }

  if (kb.sel_row >= kb.row_count)
    kb.sel_row = kb.row_count - 1;
  if (kb.sel_col >= kb.row_lens[kb.sel_row])
    kb.sel_col = kb.row_lens[kb.sel_row] - 1;
  if (kb.sel_row < 0)
    kb.sel_row = 0;
  if (kb.sel_col < 0)
    kb.sel_col = 0;
  keyboard_update_selection();
}

static void keyboard_discard(void) {
  if (kb.overlay) {
    lv_obj_t *overlay = kb.overlay;
    kb.overlay = NULL;
    kb.grid = NULL;
    kb.input_label = NULL;
    lv_obj_delete(overlay);
  }
  memset(&kb, 0, sizeof(kb));
}

static void close_keyboard_internal(bool rebuild) {
  if (!kb.overlay)
    return;
  keyboard_discard();
  if (rebuild)
    ui_navigate(current_page);
}

static void keyboard_activate(void) {
  if (kb.sel_row < 0 || kb.sel_row >= kb.row_count || kb.sel_col < 0 ||
      kb.sel_col >= kb.row_lens[kb.sel_row])
    return;
  kb_key_t *key = &kb.keys[kb.sel_row][kb.sel_col];
  size_t len = strlen(kb.value);

  switch (key->action) {
  case KB_KEY_CHAR:
    if (len < kb.max_len) {
      kb.value[len] = key->ch;
      kb.value[len + 1] = '\0';
      keyboard_update_input();
    }
    break;
  case KB_KEY_DEL:
    if (len > 0) {
      kb.value[len - 1] = '\0';
      keyboard_update_input();
    }
    break;
  case KB_KEY_SPACE:
    if (len < kb.max_len) {
      kb.value[len] = ' ';
      kb.value[len + 1] = '\0';
      keyboard_update_input();
    }
    break;
  case KB_KEY_CLEAR:
    kb.value[0] = '\0';
    keyboard_update_input();
    break;
  case KB_KEY_SHIFT:
    kb.upper = !kb.upper;
    keyboard_rebuild();
    break;
  case KB_KEY_MODE:
    kb.symbols = !kb.symbols;
    kb.sel_row = 0;
    kb.sel_col = 0;
    keyboard_rebuild();
    break;
  case KB_KEY_OK: {
    keyboard_done_cb_t cb = kb.done_cb;
    char text[65];
    snprintf(text, sizeof(text), "%s", kb.value);
    close_keyboard_internal(true);
    if (cb)
      cb(text);
    break;
  }
  case KB_KEY_CANCEL:
    close_keyboard_internal(true);
    break;
  }
}

static void keyboard_event_cb(lv_event_t *e) {
  lv_event_code_t code = lv_event_get_code(e);
  if (code == LV_EVENT_KEY) {
    uint32_t key = lv_event_get_key(e);
    if (key == LV_KEY_UP) {
      if (kb.sel_row > 0) {
        kb.sel_row--;
        if (kb.sel_col >= kb.row_lens[kb.sel_row])
          kb.sel_col = kb.row_lens[kb.sel_row] - 1;
        keyboard_update_selection();
      }
    } else if (key == LV_KEY_DOWN) {
      if (kb.sel_row < kb.row_count - 1) {
        kb.sel_row++;
        if (kb.sel_col >= kb.row_lens[kb.sel_row])
          kb.sel_col = kb.row_lens[kb.sel_row] - 1;
        keyboard_update_selection();
      }
    } else if (key == LV_KEY_LEFT) {
      int n = kb.row_lens[kb.sel_row];
      if (n > 0) {
        kb.sel_col = (kb.sel_col - 1 + n) % n;
        keyboard_update_selection();
      }
    } else if (key == LV_KEY_RIGHT) {
      int n = kb.row_lens[kb.sel_row];
      if (n > 0) {
        kb.sel_col = (kb.sel_col + 1) % n;
        keyboard_update_selection();
      }
    } else if (key == LV_KEY_ENTER) {
      keyboard_activate();
    }
  } else if (code == LV_EVENT_CANCEL) {
    close_keyboard_internal(true);
  }
}

static void show_keyboard(const char *title, const char *initial,
                          size_t max_len, bool masked,
                          keyboard_done_cb_t done_cb) {
  close_dialog_internal(false);
  keyboard_discard();
  lv_group_remove_all_objs(group);
  lv_obj_clean(screen);

  content = NULL;
  title_label = NULL;
  wifi_label = NULL;
  fileserver_label = NULL;
  battery_icon = NULL;
  battery_text = NULL;
  hint_label = NULL;
  battery_page_pct = NULL;
  battery_page_icon = NULL;
  battery_page_status = NULL;
  battery_page_bar = NULL;
  battery_page_voltage = NULL;
  battery_page_info = NULL;
  wifi_page_status = NULL;
  wifi_page_ssid = NULL;
  wifi_page_ip = NULL;
  wifi_page_url = NULL;
  memset(setting_rows, 0, sizeof(setting_rows));

  if (max_len > sizeof(kb.value) - 1)
    max_len = sizeof(kb.value) - 1;
  kb.max_len = max_len;
  kb.masked = masked;
  kb.done_cb = done_cb;
  kb.upper = false;
  kb.symbols = false;
  kb.sel_row = 0;
  kb.sel_col = 0;
  snprintf(kb.title, sizeof(kb.title), "%s", title ? title : "Input");
  if (initial) {
    size_t len = strlen(initial);
    if (len > max_len)
      len = max_len;
    memcpy(kb.value, initial, len);
    kb.value[len] = '\0';
  }

  lv_obj_t *overlay = lv_obj_create(screen);
  lv_obj_remove_flag(overlay, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(overlay, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_size(overlay, 320, 240);
  lv_obj_set_pos(overlay, 0, 0);
  lv_obj_set_style_bg_color(overlay, lv_color_hex(COL_BG_TOP), 0);
  lv_obj_set_style_bg_grad_color(overlay, lv_color_hex(COL_BG_BOTTOM), 0);
  lv_obj_set_style_bg_grad_dir(overlay, LV_GRAD_DIR_VER, 0);
  lv_obj_set_style_bg_opa(overlay, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(overlay, 0, 0);
  lv_obj_set_style_radius(overlay, 0, 0);
  lv_obj_set_style_pad_all(overlay, 0, 0);
  lv_obj_move_foreground(overlay);
  lv_obj_add_event_cb(overlay, keyboard_event_cb, LV_EVENT_ALL, NULL);
  kb.overlay = overlay;

  lv_obj_t *panel = lv_obj_create(overlay);
  lv_obj_remove_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_style(panel, &st_panel, 0);
  lv_obj_set_size(panel, 308, 232);
  lv_obj_center(panel);
  lv_obj_set_style_pad_all(panel, 6, 0);
  lv_obj_set_style_pad_row(panel, 4, 0);
  lv_obj_set_flex_flow(panel, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(panel, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                        LV_FLEX_ALIGN_START);

  make_label(panel, kb.title, FONT_BASE, COL_ACCENT);
  kb.input_label = make_label(panel, "_", FONT_BASE, COL_TEXT);
  lv_obj_set_size(kb.input_label, lv_pct(100), 22);
  lv_obj_set_style_bg_color(kb.input_label, lv_color_hex(COL_SURFACE_ALT), 0);
  lv_obj_set_style_bg_opa(kb.input_label, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(kb.input_label, 6, 0);
  lv_obj_set_style_pad_left(kb.input_label, 6, 0);
  lv_obj_set_style_pad_right(kb.input_label, 6, 0);
  lv_obj_set_style_text_align(kb.input_label, LV_TEXT_ALIGN_LEFT, 0);
  lv_label_set_long_mode(kb.input_label, LV_LABEL_LONG_CLIP);

  kb.grid = lv_obj_create(panel);
  lv_obj_remove_flag(kb.grid, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(kb.grid, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_style_bg_opa(kb.grid, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(kb.grid, 0, 0);
  lv_obj_set_style_pad_all(kb.grid, 0, 0);
  lv_obj_set_style_pad_row(kb.grid, 3, 0);
  lv_obj_set_flex_flow(kb.grid, LV_FLEX_FLOW_COLUMN);

  keyboard_rebuild();
  keyboard_update_input();

  lv_group_add_obj(group, overlay);
  lv_group_focus_obj(overlay);
}

static void page_storage(void) {
  build_chrome(page_titles[UI_PAGE_STORAGE], hints_nav);
  lv_obj_t *list = create_scroll_list(content);
  lv_obj_t *first = NULL;
  char line[96], b1[24], b2[24], b3[24];

  add_nav_row(list, LV_SYMBOL_LEFT, "Back", UI_PAGE_SETTINGS, false, list,
              &first);

  lv_obj_t *sd_card = create_info_card(list);
  make_label(sd_card, LV_SYMBOL_SD_CARD "  SD Card", FONT_MEDIUM, COL_TEXT);

  if (launcher_sdcard_mounted()) {
    uint32_t tot = 0, fr = 0;
    sdcard_get_free_space(&tot, &fr);
    uint64_t total_bytes = (uint64_t)tot * 1024ULL;
    uint64_t free_bytes = (uint64_t)fr * 1024ULL;
    uint64_t used_bytes =
        total_bytes > free_bytes ? total_bytes - free_bytes : 0;
    format_bytes(used_bytes, b1, sizeof(b1));
    format_bytes(total_bytes, b2, sizeof(b2));
    format_bytes(free_bytes, b3, sizeof(b3));
    snprintf(line, sizeof(line), "%s used of %s", b1, b2);
    make_label(sd_card, line, FONT_BASE, COL_TEXT_MUTED);
    lv_obj_t *bar = lv_bar_create(sd_card);
    lv_obj_set_width(bar, lv_pct(100));
    lv_bar_set_range(bar, 0, 100);
    lv_bar_set_value(bar, total_bytes ? (int32_t)((used_bytes * 100) / total_bytes) : 0,
                     LV_ANIM_OFF);
    make_bar(bar, 8);
    snprintf(line, sizeof(line), "%s free", b3);
    make_label(sd_card, line, FONT_SMALL, COL_TEXT_MUTED);
  } else {
    lv_obj_t *warn = make_label(
        sd_card,
        LV_SYMBOL_WARNING "  SD card not detected.\nInsert a FAT32 microSD card and reboot.",
        FONT_BASE, COL_WARN);
    lv_obj_set_width(warn, lv_pct(100));
    lv_label_set_long_mode(warn, LV_LABEL_LONG_WRAP);
  }

  lv_obj_t *app_card = create_info_card(list);
  make_label(app_card, LV_SYMBOL_DRIVE "  Internal Apps (AppFS)", FONT_MEDIUM,
             COL_TEXT);
  size_t app_total = appfsGetTotalMem();
  size_t app_free = appfsGetFreeMem();
  size_t app_used = app_total > app_free ? app_total - app_free : 0;
  format_bytes(app_used, b1, sizeof(b1));
  format_bytes(app_total, b2, sizeof(b2));
  format_bytes(app_free, b3, sizeof(b3));
  snprintf(line, sizeof(line), "%s used of %s", b1, b2);
  make_label(app_card, line, FONT_BASE, COL_TEXT_MUTED);
  lv_obj_t *app_bar = lv_bar_create(app_card);
  lv_obj_set_width(app_bar, lv_pct(100));
  lv_bar_set_range(app_bar, 0, 100);
  lv_bar_set_value(app_bar, app_total ? (int32_t)((app_used * 100) / app_total) : 0,
                   LV_ANIM_OFF);
  make_bar(app_bar, 8);
  snprintf(line, sizeof(line), "%s free", b3);
  make_label(app_card, line, FONT_SMALL, COL_TEXT_MUTED);

  if (first)
    lv_group_focus_obj(first);
}

static void page_battery(void) {
  build_chrome(page_titles[UI_PAGE_BATTERY], hints_nav);
  lv_obj_t *list = create_scroll_list(content);
  lv_obj_t *first = NULL;

  add_nav_row(list, LV_SYMBOL_LEFT, "Back", UI_PAGE_SETTINGS, false, list,
              &first);

  lv_obj_t *card = create_info_card(list);
  lv_obj_set_style_pad_all(card, 14, 0);
  lv_obj_set_flex_align(card, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                        LV_FLEX_ALIGN_CENTER);

  lv_obj_t *top = lv_obj_create(card);
  lv_obj_remove_flag(top, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(top, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_style_bg_opa(top, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(top, 0, 0);
  lv_obj_set_style_pad_all(top, 0, 0);
  lv_obj_set_style_pad_column(top, 10, 0);
  lv_obj_set_flex_flow(top, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(top, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                        LV_FLEX_ALIGN_CENTER);

  battery_page_icon = make_label(top, LV_SYMBOL_BATTERY_FULL, FONT_HERO, COL_ACCENT);
  battery_page_pct = make_label(top, "--%", FONT_HERO, COL_TEXT);

  battery_page_status = make_label(card, "", FONT_MEDIUM, COL_TEXT_MUTED);
  lv_obj_set_width(battery_page_status, lv_pct(100));
  lv_obj_set_style_text_align(battery_page_status, LV_TEXT_ALIGN_CENTER, 0);

  battery_page_bar = lv_bar_create(card);
  lv_obj_set_width(battery_page_bar, lv_pct(100));
  lv_bar_set_range(battery_page_bar, 0, 100);
  lv_bar_set_value(battery_page_bar, 0, LV_ANIM_OFF);
  make_bar(battery_page_bar, 10);
  lv_obj_set_style_pad_bottom(card, 4, 0);

  battery_page_voltage = make_label(card, "", FONT_BASE, COL_TEXT_MUTED);
  lv_obj_set_width(battery_page_voltage, lv_pct(100));
  lv_obj_set_style_text_align(battery_page_voltage, LV_TEXT_ALIGN_CENTER, 0);

  battery_page_info = make_label(
      card, "Li-Po battery (3.3 V - 4.2 V)\nCharged through the USB port",
      FONT_SMALL, COL_TEXT_MUTED);
  lv_obj_set_width(battery_page_info, lv_pct(100));
  lv_obj_set_style_text_align(battery_page_info, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_long_mode(battery_page_info, LV_LABEL_LONG_WRAP);

  update_battery_page();

  if (first)
    lv_group_focus_obj(first);
}

static void update_battery_page(void) {
  if (!battery_page_pct)
    return;

  battery_state bat = {0};
  if (!battery_level_read(&bat)) {
    lv_label_set_text(battery_page_pct, "--%");
    lv_label_set_text(battery_page_status, "Battery unavailable");
    lv_label_set_text(battery_page_voltage, "");
    return;
  }

  bool charging = (bat.state == CHARGING);
  lv_label_set_text(battery_page_icon, battery_symbol(bat.percentage, charging));
  lv_obj_set_style_text_color(
      battery_page_icon, lv_color_hex(charging ? COL_SUCCESS : COL_ACCENT), 0);
  lv_label_set_text_fmt(battery_page_pct, "%d%%", bat.percentage);
  lv_bar_set_value(battery_page_bar, bat.percentage, LV_ANIM_OFF);

  const char *status = (bat.state == CHARGING)       ? "Charging"
                       : (bat.state == FULL_CHARGED) ? "Fully charged"
                                                     : "On battery";
  lv_label_set_text(battery_page_status, status);
  lv_obj_set_style_text_color(
      battery_page_status,
      lv_color_hex(charging || bat.state == FULL_CHARGED ? COL_SUCCESS
                                                         : COL_TEXT_MUTED),
      0);
  lv_label_set_text_fmt(battery_page_voltage, "%d mV  " LV_SYMBOL_BULLET
                                              "  %.2f V",
                        bat.millivolts, bat.millivolts / 1000.0);
}

static void page_about(void) {
  build_chrome(page_titles[UI_PAGE_ABOUT], hints_nav);
  lv_obj_t *list = create_scroll_list(content);
  lv_obj_t *first = NULL;
  char buf[96];

  add_nav_row(list, LV_SYMBOL_LEFT, "Back", UI_PAGE_SETTINGS, false, list,
              &first);

  lv_obj_t *hero = lv_obj_create(list);
  lv_obj_remove_flag(hero, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(hero, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_style_bg_opa(hero, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(hero, 0, 0);
  lv_obj_set_style_pad_all(hero, 0, 0);
  lv_obj_set_flex_flow(hero, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(hero, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                        LV_FLEX_ALIGN_CENTER);
  make_label(hero, "ESPlay 3", FONT_HERO, COL_ACCENT);
  make_label(hero, "Retro Emulation Launcher", FONT_SMALL, COL_TEXT_MUTED);

  lv_obj_t *card = create_info_card(list);
  const esp_app_desc_t *desc = esp_app_get_description();
  add_info_line(card, "Launcher", launcher_version());
  if (desc) {
    add_info_line(card, "ESP-IDF", desc->idf_ver);
    snprintf(buf, sizeof(buf), "%s %s", desc->date, desc->time);
    add_info_line(card, "Built", buf);
  }

  esp_chip_info_t chip;
  esp_chip_info(&chip);
  snprintf(buf, sizeof(buf), "%s / %d cores", CONFIG_IDF_TARGET, chip.cores);
  add_info_line(card, "Chip", buf);

  uint8_t mac[6] = {0};
  if (esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP) == ESP_OK) {
    snprintf(buf, sizeof(buf), "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1],
             mac[2], mac[3], mac[4], mac[5]);
  } else {
    snprintf(buf, sizeof(buf), "unknown");
  }
  add_info_line(card, "MAC", buf);

  int wifi_mode = launcher_wifi_mode_get();
  if (wifi_mode == LAUNCHER_WIFI_AP) {
    const char *pass = launcher_wifi_ap_password();
    add_info_line(card, "Wi-Fi AP", "Hotspot");
    add_info_line(card, "SSID", ESPLAY_WIFI_SSID);
    add_info_line(card, "Password", pass[0] ? pass : "Open");
    add_info_line(card, "Web UI", "http://192.168.4.1");
  } else if (wifi_mode == LAUNCHER_WIFI_STA) {
    add_info_line(card, "Wi-Fi STA",
                  launcher_wifi_sta_connected()
                      ? "Connected"
                      : (launcher_wifi_sta_connecting() ? "Connecting"
                                                        : "Not connected"));
    add_info_line(card, "SSID", launcher_wifi_sta_ssid());
    if (launcher_wifi_sta_connected()) {
      add_info_line(card, "IP", launcher_wifi_sta_ip());
      if (launcher_fileserver_get()) {
        snprintf(buf, sizeof(buf), "http://%s", launcher_wifi_sta_ip());
        add_info_line(card, "Web UI", buf);
      }
    }
  } else {
    add_info_line(card, "Wi-Fi", "Disabled");
  }

  if (first)
    lv_group_focus_obj(first);
}

static void dialog_btn_event_cb(lv_event_t *e) {
  lv_event_code_t code = lv_event_get_code(e);
  lv_obj_t *btn = lv_event_get_target(e);

  if (code == LV_EVENT_KEY) {
    uint32_t key = lv_event_get_key(e);
    if ((key == LV_KEY_LEFT || key == LV_KEY_RIGHT) && dialog.has_cancel) {
      lv_obj_t *other = (btn == dialog.confirm_btn) ? dialog.cancel_btn
                                                    : dialog.confirm_btn;
      if (other)
        lv_group_focus_obj(other);
    }
  } else if (code == LV_EVENT_CLICKED) {
    dialog_action_cb_t cb =
        (btn == dialog.confirm_btn) ? dialog.confirm_cb : NULL;
    close_dialog_internal(true);
    if (cb)
      cb();
  } else if (code == LV_EVENT_CANCEL) {
    close_dialog_internal(true);
  }
}

static void close_dialog_internal(bool rebuild) {
  if (!dialog.overlay)
    return;
  lv_obj_t *overlay = dialog.overlay;
  dialog.overlay = NULL;
  dialog.confirm_btn = NULL;
  dialog.cancel_btn = NULL;
  dialog.confirm_cb = NULL;
  dialog.has_cancel = false;
  lv_obj_delete(overlay);
  if (rebuild)
    ui_navigate(current_page);
}

static lv_obj_t *create_dialog_button(lv_obj_t *parent, const char *text,
                                      bool primary) {
  lv_obj_t *btn = lv_button_create(parent);
  lv_obj_set_size(btn, 104, 34);
  lv_obj_add_style(btn, &st_btn, 0);
  lv_obj_add_style(btn, &st_btn_focus, LV_STATE_FOCUSED);
  if (primary) {
    lv_obj_set_style_border_color(btn, lv_color_hex(COL_ACCENT), 0);
  }
  lv_obj_t *label = make_label(btn, text, FONT_BASE, COL_TEXT);
  lv_obj_center(label);
  lv_obj_add_event_cb(btn, dialog_btn_event_cb, LV_EVENT_ALL, NULL);
  return btn;
}

static void show_dialog(const char *title, const char *message,
                        const char *confirm_text, dialog_action_cb_t confirm_cb,
                        bool has_cancel) {
  close_dialog_internal(false);
  lv_group_remove_all_objs(group);

  lv_obj_t *overlay = lv_obj_create(screen);
  lv_obj_remove_flag(overlay, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(overlay, 320, 240);
  lv_obj_set_pos(overlay, 0, 0);
  lv_obj_set_style_bg_color(overlay, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(overlay, LV_OPA_60, 0);
  lv_obj_set_style_border_width(overlay, 0, 0);
  lv_obj_set_style_radius(overlay, 0, 0);
  lv_obj_set_style_pad_all(overlay, 0, 0);
  lv_obj_move_foreground(overlay);

  lv_obj_t *panel = lv_obj_create(overlay);
  lv_obj_remove_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_style(panel, &st_panel, 0);
  lv_obj_set_width(panel, 264);
  lv_obj_set_height(panel, LV_SIZE_CONTENT);
  lv_obj_center(panel);
  lv_obj_set_flex_flow(panel, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(panel, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START,
                        LV_FLEX_ALIGN_START);
  lv_obj_set_style_pad_row(panel, 10, 0);

  make_label(panel, title, FONT_MEDIUM, COL_ACCENT);
  lv_obj_t *msg = make_label(panel, message, FONT_BASE, COL_TEXT);
  lv_obj_set_width(msg, lv_pct(100));
  lv_label_set_long_mode(msg, LV_LABEL_LONG_WRAP);

  lv_obj_t *btn_row = lv_obj_create(panel);
  lv_obj_remove_flag(btn_row, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(btn_row, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_style_bg_opa(btn_row, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(btn_row, 0, 0);
  lv_obj_set_style_pad_all(btn_row, 4, 0);
  lv_obj_set_style_pad_column(btn_row, 8, 0);
  lv_obj_set_flex_flow(btn_row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(btn_row, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER,
                        LV_FLEX_ALIGN_CENTER);

  dialog.overlay = overlay;
  dialog.confirm_cb = confirm_cb;
  dialog.has_cancel = has_cancel;
  dialog.cancel_btn = NULL;
  if (has_cancel) {
    dialog.cancel_btn = create_dialog_button(btn_row, "Cancel", false);
  }
  dialog.confirm_btn =
      create_dialog_button(btn_row, confirm_text ? confirm_text : "OK",
                           confirm_cb != NULL);
  if (dialog.cancel_btn)
    lv_group_focus_obj(dialog.cancel_btn);
  else
    lv_group_focus_obj(dialog.confirm_btn);
}

static void ui_navigate(ui_page_t page) {
  if (!initialized)
    return;
  close_dialog_internal(false);
  keyboard_discard();
  if (launch_overlay) {
    lv_obj_delete(launch_overlay);
    launch_overlay = NULL;
  }
  current_page = page;
  battery_page_pct = NULL;
  battery_page_icon = NULL;
  battery_page_status = NULL;
  battery_page_bar = NULL;
  battery_page_voltage = NULL;
  battery_page_info = NULL;
  wifi_page_status = NULL;
  wifi_page_ssid = NULL;
  wifi_page_ip = NULL;
  wifi_page_url = NULL;
  memset(setting_rows, 0, sizeof(setting_rows));
  lv_group_remove_all_objs(group);
  lv_obj_clean(screen);

  switch (page) {
  case UI_PAGE_HOME:
    page_home();
    break;
  case UI_PAGE_APPS:
  case UI_PAGE_GAMES:
    page_list(page);
    break;
  case UI_PAGE_SETTINGS:
    page_settings();
    break;
  case UI_PAGE_WIFI:
    page_wifi();
    break;
  case UI_PAGE_WIFI_SCAN:
    page_wifi_scan();
    break;
  case UI_PAGE_STORAGE:
    page_storage();
    break;
  case UI_PAGE_BATTERY:
    page_battery();
    break;
  case UI_PAGE_ABOUT:
    page_about();
    break;
  default:
    page_home();
    break;
  }
}

void ui_init(lv_obj_t *screen_arg, lv_group_t *group_arg) {
  screen = screen_arg;
  group = group_arg;
  lv_group_set_default(group);
  lv_group_set_wrap(group, true);
  init_styles();

  lv_obj_set_style_bg_color(screen, lv_color_hex(COL_BG_TOP), 0);
  lv_obj_set_style_bg_grad_color(screen, lv_color_hex(COL_BG_BOTTOM), 0);
  lv_obj_set_style_bg_grad_dir(screen, LV_GRAD_DIR_VER, 0);
  lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_all(screen, 0, 0);
  lv_obj_set_style_border_width(screen, 0, 0);
  lv_obj_set_style_radius(screen, 0, 0);

  initialized = true;
  last_battery_pct = -1;
  last_battery_state = -1;
  last_wifi_state = -1;
  last_fileserver_state = -1;
  ui_navigate(UI_PAGE_HOME);
}

void ui_tick(void) {
  if (!initialized)
    return;
  update_status_icons(false);
  if (current_page == UI_PAGE_BATTERY)
    update_battery_page();
  if (current_page == UI_PAGE_WIFI)
    refresh_wifi_rows();
  if (current_page == UI_PAGE_WIFI_SCAN && scan_page_waiting) {
    if (launcher_wifi_scan_poll()) {
      scan_page_waiting = false;
      ui_navigate(UI_PAGE_WIFI_SCAN);
    }
  }
}

void ui_show_launching(const char *name) {
  if (!initialized)
    return;
  if (launch_overlay) {
    lv_obj_delete(launch_overlay);
    launch_overlay = NULL;
  }
  lv_group_remove_all_objs(group);

  launch_overlay = lv_obj_create(screen);
  lv_obj_remove_flag(launch_overlay, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(launch_overlay, 320, 240);
  lv_obj_set_pos(launch_overlay, 0, 0);
  lv_obj_set_style_bg_color(launch_overlay, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(launch_overlay, LV_OPA_70, 0);
  lv_obj_set_style_border_width(launch_overlay, 0, 0);
  lv_obj_set_style_radius(launch_overlay, 0, 0);
  lv_obj_set_style_pad_all(launch_overlay, 0, 0);
  lv_obj_move_foreground(launch_overlay);

  lv_obj_t *panel = lv_obj_create(launch_overlay);
  lv_obj_remove_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_style(panel, &st_panel, 0);
  lv_obj_set_size(panel, 240, 128);
  lv_obj_center(panel);
  lv_obj_set_flex_flow(panel, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(panel, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                        LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(panel, 8, 0);

  lv_obj_t *spinner = lv_spinner_create(panel);
  lv_obj_set_size(spinner, 34, 34);
  lv_obj_set_style_arc_color(spinner, lv_color_hex(COL_ACCENT),
                             LV_PART_INDICATOR);
  lv_obj_set_style_arc_width(spinner, 4, LV_PART_INDICATOR);
  make_label(panel, "Launching", FONT_SMALL, COL_TEXT_MUTED);
  lv_obj_t *name_label = make_label(panel, name ? name : "", FONT_MEDIUM, COL_TEXT);
  lv_obj_set_style_max_width(name_label, 210, 0);
  lv_label_set_long_mode(name_label, LV_LABEL_LONG_DOT);

  lv_obj_update_layout(screen);
  lv_refr_now(lv_display_get_default());
}

void ui_show_error(const char *title, const char *message) {
  if (!initialized)
    return;
  if (launch_overlay) {
    lv_obj_delete(launch_overlay);
    launch_overlay = NULL;
  }
  show_dialog(title, message, "OK", NULL, false);
}
