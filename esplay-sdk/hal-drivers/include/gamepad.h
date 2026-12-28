#ifndef GAMEPAD_H
#define GAMEPAD_H

#include "sdkconfig.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef CONFIG_ESPLAY20_HW
#define A 32
#define B 33
#define START 36
#define SELECT 0
#define IO_Y ADC1_CHANNEL_7
#define IO_X ADC1_CHANNEL_6
#define MENU 13
#define L_BTN 36
#define R_BTN 34
#else
#define L_BTN 36
#define R_BTN 34
#define MENU 35
#endif

#define I2C_SDA 21
#define I2C_SCL 22
#define I2C_MASTER_FREQUENCY 100000
#define I2C_PORT I2C_NUM_0
#define I2C_ADDR_KEYPAD 0x20

enum {
  GAMEPAD_INPUT_START = 0,
  GAMEPAD_INPUT_SELECT,
  GAMEPAD_INPUT_UP,
  GAMEPAD_INPUT_DOWN,
  GAMEPAD_INPUT_LEFT,
  GAMEPAD_INPUT_RIGHT,
  GAMEPAD_INPUT_A,
  GAMEPAD_INPUT_B,
  GAMEPAD_INPUT_MENU,
  GAMEPAD_INPUT_L,
  GAMEPAD_INPUT_R,

  GAMEPAD_INPUT_MAX
};

typedef struct {
  uint8_t values[GAMEPAD_INPUT_MAX];
} input_gamepad_state;

void gamepad_init(void);
void input_gamepad_terminate(void);
void gamepad_read(input_gamepad_state *out_state);
input_gamepad_state gamepad_input_read_raw(void);

#endif
