#pragma once

enum {
  MENU_SAVE_STATE = 0,
  MENU_EXIT,
  MENU_SAVE_EXIT,
  MENU_RESET,
  MENU_LOAD,
  MENU_CONTINUE
};

int showMenu(void);
char *rom_select_menu(void);
