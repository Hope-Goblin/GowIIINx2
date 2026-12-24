/* The drawing the port's own screens share (source/ui_kit.c): the start screen, the settings, the save list and the
 * notices. Plain CPU drawing on RGBA8 pixels (0xAABBGGRR), premultiplied where the canvas is a see-through layer.
 * Nothing here touches the console, so the same file also draws on a PC (switch2/tools/ui_preview). */
#pragma once
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    uint32_t *px;
    int w, h, stride; /* in pixels */
} UiCanvas;

typedef enum { UI_TITLE, UI_HEAD, UI_BODY, UI_STRONG, UI_FONT_COUNT } UiFont;

#define UI_RGB(r, g, b) (((uint32_t)(b) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(r))
#define UI_BONE UI_RGB(236, 226, 208)
#define UI_MUTED UI_RGB(164, 150, 132)
#define UI_DIM UI_RGB(104, 94, 84)
#define UI_GOLD UI_RGB(226, 182, 100)
#define UI_BRONZE UI_RGB(128, 92, 48)
#define UI_BLOOD UI_RGB(150, 26, 20)
#define UI_WARN UI_RGB(240, 110, 80)
#define UI_GOOD UI_RGB(160, 196, 120)
#define UI_STONE UI_RGB(17, 14, 13)

int ui_kit_init(void); /* 1 when the letters are ready; any thread, any number of times */
/* another font (the console's own) for the characters the port's do not have, such as a save's name in Japanese */
void ui_kit_fallback_font(const void *data, size_t size);

int ui_text_width(UiFont font, int px, const char *text); /* up to the end or a '\n' */
/* one line from x on, on the baseline y, cut at max_x; returns where it ended */
int ui_text(UiCanvas *c, UiFont font, int px, int x, int y, uint32_t rgb, const char *text, int max_x);
int ui_text_right(UiCanvas *c, UiFont font, int px, int right, int y, uint32_t rgb, const char *text);
void ui_text_center(UiCanvas *c, UiFont font, int px, int cx, int y, uint32_t rgb, const char *text);
/* words wrapped at `width`; returns the baseline after the last line */
int ui_text_wrap(UiCanvas *c, UiFont font, int px, int x, int y, int width, int line_h, uint32_t rgb, const char *text);
/* letters in two tones from top to bottom, with a shadow (the titles) */
int ui_text_metal(UiCanvas *c, UiFont font, int px, int x, int y, uint32_t top, uint32_t bottom, const char *text);

void ui_rect(UiCanvas *c, int x, int y, int w, int h, uint32_t rgb, int alpha);
void ui_fade_right(UiCanvas *c, int x, int y, int w, int h, uint32_t rgb, int alpha); /* full at the left, nothing at the right */
void ui_frame(UiCanvas *c, int x, int y, int w, int h, uint32_t rgb, int alpha, int thick);
void ui_diamond(UiCanvas *c, int cx, int cy, int r, uint32_t rgb, int alpha);
void ui_arrow(UiCanvas *c, int cx, int cy, int r, int dir, uint32_t rgb); /* 0 left, 1 right, 2 up, 3 down */
void ui_key_band(UiCanvas *c, int x, int y, int w, int unit, uint32_t rgb, int alpha); /* a Greek key border, 7 units tall */
/* a controller button and what it does; returns where it ended */
int ui_button(UiCanvas *c, int x, int y, int px, const char *button, const char *text);
void ui_clear(UiCanvas *c); /* see-through */

void ui_stone_panel(UiCanvas *c);  /* the background of the panels shown over the game */
void ui_backdrop(UiCanvas *c);     /* the start screen's: a mountain at night. ~0.1 s, drawn once */
typedef struct { float x, y, vx, vy, size, heat; } UiEmber;
void ui_embers_step(UiEmber *e, int count, int w, int h, float seconds);
void ui_embers_draw(UiCanvas *c, const UiEmber *e, int count); /* over an opaque picture */
/* `layer` (premultiplied) over `base` into `out`, the rows y0 to y1 */
void ui_compose(UiCanvas *out, const UiCanvas *layer, int y0, int y1);
#ifdef __cplusplus
}
#endif
