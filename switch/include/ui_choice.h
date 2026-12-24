/* On-screen list of the system dialogs (source/ui_choice.c), drawn by the renderer */
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* the panels' size on a 1920x1080 screen (scaled with the window) */
#define UI_PANEL_W 1200
#define UI_PANEL_H 760
/* their background (UI_PANEL_W x UI_PANEL_H), made at the first call (~60 ms: the start screen asks for it ahead) */
const uint32_t *ui_panel_stone(void);
int ui_font_ready(void); /* the letters, with the console's own font behind them */
int gow3gpu_choice_begin(const char *title, const char *const *items, const char *const *images, int count, int focus);
int gow3gpu_choice_poll(void);
/* The panel (UI_PANEL_W x UI_PANEL_H RGBA8) while a list is open, locked until
 * ui_choice_panel_unlock; NULL (not locked) when none is open. `version` changes with it. */
const uint32_t *ui_choice_panel_lock(uint32_t *version);
void ui_choice_panel_unlock(void);
/* A short notice at the centre of the screen for `seconds` (A304: a bonus video left off the SD card): a title and up
 * to three lines ('\n'), drawn now; the panel is UI_PANEL_W wide (the same rows as the list) and UI_NOTICE_H tall */
#define UI_NOTICE_H 210
void ui_notice_show(const char *title, const char *text, int seconds);
const uint32_t *ui_notice_panel_lock(uint32_t *version);
void ui_notice_panel_unlock(void);
#ifdef __cplusplus
}
#endif
