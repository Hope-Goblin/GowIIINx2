/* The settings list (source/ui_settings.c), shown over the game and on the start screen (source/ui_start.c) */
#pragma once
#include <stdint.h>
#include "ui_kit.h"
#define UI_BTN_UP ((uint64_t)(HidNpadButton_Up | HidNpadButton_StickLUp))
#define UI_BTN_DOWN ((uint64_t)(HidNpadButton_Down | HidNpadButton_StickLDown))
#define UI_BTN_LEFT ((uint64_t)(HidNpadButton_Left | HidNpadButton_StickLLeft))
#define UI_BTN_RIGHT ((uint64_t)(HidNpadButton_Right | HidNpadButton_StickLRight))
void ui_options_open(int live); /* live: the game is running (its options apply at once) */
void ui_options_paint(UiCanvas *c, int x, int y, int w, int hint_y);
int ui_options_press(uint64_t press); /* 1: something to draw again */
void ui_options_close(void);          /* saves what changed */
uint64_t ui_repeat(uint64_t down, uint64_t held, uint64_t now, uint64_t *bits, uint64_t *next);
