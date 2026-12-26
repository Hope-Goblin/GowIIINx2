/* The port's screens before the game (source/ui_start.c): the start screen, the progress of long jobs, the errors */
#pragma once
#include <stddef.h>
#include <stdint.h>
typedef struct {
    int can_play;         /* the game's image is on the card */
    const char *problem;  /* why not, or something to know; NULL: nothing */
    int shaders_ready;    /* the pre-compiled set is there, and is this version's */
    int shaders_other;    /* it is there, but another version's: the game will not use it */
    int can_compile;      /* the recipes for compiling on the console are there */
    const char *build;    /* shown in the corner */
} UiStartInfo;
enum { UI_START_EXIT, UI_START_PLAY, UI_START_COMPILE, UI_START_UPDATE };

int ui_start_open(void);  /* takes the screen: 0 when it could not */
void ui_start_close(int fade);
int ui_start_run(UiStartInfo *info);
int ui_start_ask_shaders(const UiStartInfo *info); /* Play without a usable set: UI_START_COMPILE, UI_START_PLAY, or UI_START_EXIT: back */
/* Update (updater.c, Switch 2). self: this program's own path. 1: replaced, the program ends */
int gow3_update(const char *self);

/* one page: a title, a line about what is going on, the share done (0 to 1; below 0: no bar), a smaller line, and what a
 * button does ("" none). Drawn at most some 15 times a second, `now` 1: at once */
void ui_start_progress(const char *title, const char *text, double share, const char *detail, const char *button, const char *button_text, int now);
/* a page with a text that waits for one of `buttons` (HidNpadButton_*); returns the ones pressed, 0 when the program is
 * being closed. seconds > 0: also ends by itself (returning 0) */
uint64_t ui_start_message(const char *title, const char *text, int bad, const char *button, const char *button_text, uint64_t buttons, int seconds);
/* the buttons pressed since the last call */
uint64_t ui_start_pressed(void);
/* the start screen's suggestion of the day (ui_kindness.c): the same one until the program ends */
const char *ui_kindness(uint32_t chance);
