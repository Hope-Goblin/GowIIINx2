/* On-screen list for the system dialogs (save list of sceSaveDataDialog: "Save game",
 * "Load game", "Delete save"): the PS4 draws its own system window; here the list is drawn on
 * the CPU (ui_kit.c) into a panel that the renderer blits over
 * the frame (gow3_render_dk.cpp DrawChoiceOverlay). While it is open the game reads a neutral
 * controller (the PS4 gives the system window the input).
 *
 * Controls (by position, like the game): bottom button (B, Cross) chooses, right button (A,
 * Circle) goes back, Up/Down or the left stick move.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>
#include "../include/ui_choice.h"
#include "../include/ui_kit.h"
#include "../include/gow3_settings.h"

#define L(pt, en, es) gow3_tr(pt, en, es)

extern FILE *g_gow3_log_file;
void hle_pad_ui_focus(int on);
uint64_t hle_pad_ui_take(uint64_t *held);

#define MAX_ITEMS 40
#define ITEM_TEXT 200
#define VISIBLE 4

static Mutex s_lock;
static struct {
    int active, count, focus, top;
    char title[64];
    char items[MAX_ITEMS][ITEM_TEXT];
    uint64_t open_ns, repeat_ns;
    int repeat_dir;
} s_ui;
static uint32_t s_panel[UI_PANEL_W * UI_PANEL_H];
static uint32_t s_version;

static void log_line(const char *fmt, const char *a, int b) {
    if (!g_gow3_log_file) return;
    fprintf(g_gow3_log_file, fmt, a, b);
    fflush(g_gow3_log_file);
}

/* the console's own font for what the port's do not have (a save's name in Japanese); 0 without the port's letters */
int ui_font_ready(void) {
    static volatile int s_tried;
    if (!ui_kit_init()) return 0;
    if (!s_tried) {
        s_tried = 1;
        PlFontData font;
        if (R_SUCCEEDED(plInitialize(PlServiceType_User)) && R_SUCCEEDED(plGetSharedFontByType(&font, PlSharedFontType_Standard)))
            ui_kit_fallback_font(font.address, font.size);
    }
    return 1;
}

const uint32_t *ui_panel_stone(void) {
    static uint32_t s_stone[UI_PANEL_W * UI_PANEL_H];
    static Mutex s_stone_lock;
    static int s_made;
    mutexLock(&s_stone_lock);
    if (!s_made) {
        UiCanvas c = {s_stone, UI_PANEL_W, UI_PANEL_H, UI_PANEL_W};
        ui_stone_panel(&c);
        s_made = 1;
    }
    mutexUnlock(&s_stone_lock);
    return s_stone;
}

static void render_panel(void) {
    UiCanvas c = {s_panel, UI_PANEL_W, UI_PANEL_H, UI_PANEL_W};
    memcpy(s_panel, ui_panel_stone(), sizeof(s_panel));
    ui_text_metal(&c, UI_TITLE, 46, 48, 76, UI_RGB(250, 226, 170), UI_RGB(170, 116, 54), s_ui.title);
    char place[24];
    snprintf(place, sizeof(place), "%d / %d", s_ui.focus + 1, s_ui.count);
    ui_text_right(&c, UI_STRONG, 28, UI_PANEL_W - 48, 74, UI_MUTED, place);
    ui_rect(&c, 48, 100, UI_PANEL_W - 96, 1, UI_BRONZE, 170);
    const int item_h = 138, list_y = 112;
    for (int i = s_ui.top; i < s_ui.count && i < s_ui.top + VISIBLE; i++) {
        const int y = list_y + (i - s_ui.top) * item_h, sel = i == s_ui.focus;
        if (sel) {
            ui_fade_right(&c, 32, y + 4, UI_PANEL_W - 64, item_h - 8, UI_BLOOD, 215);
            ui_rect(&c, 32, y + 4, 5, item_h - 8, UI_GOLD, 255);
        } else {
            ui_rect(&c, 48, y + item_h - 1, UI_PANEL_W - 96, 1, UI_BRONZE, 60);
        }
        /* label lines: title, subtitle, date */
        const char *line = s_ui.items[i];
        for (int n = 0, ly = y + 48; line && n < 3; n++) {
            ui_text(&c, n ? UI_BODY : UI_STRONG, n ? 28 : 36, 64, ly, n ? (sel ? UI_RGB(222, 196, 176) : UI_MUTED) : UI_BONE, line, UI_PANEL_W - 60);
            line = strchr(line, '\n');
            if (line) line++;
            ly += n ? 33 : 38;
        }
    }
    if (s_ui.top > 0) ui_arrow(&c, UI_PANEL_W / 2, 101, 11, 2, UI_GOLD);
    if (s_ui.top + VISIBLE < s_ui.count) ui_arrow(&c, UI_PANEL_W / 2, UI_PANEL_H - 82, 11, 3, UI_GOLD);
    const int x = ui_button(&c, 48, UI_PANEL_H - 30, 26, "B", L("Confirmar", "Confirm", "Confirmar"));
    ui_button(&c, x, UI_PANEL_H - 30, 26, "A", L("Voltar", "Back", "Volver"));
    s_version++;
}

/* the game names its lists in English: shown in the launcher and menu language (2026-12-13) */
static const char *translate(const char *s) {
    if (!strcmp(s, "Save game")) return L("Salvar jogo", "Save game", "Guardar partida");
    if (!strcmp(s, "Load game")) return L("Carregar jogo", "Load game", "Cargar partida");
    if (!strcmp(s, "Delete save")) return L("Apagar jogo salvo", "Delete save", "Borrar partida guardada");
    if (!strcmp(s, "New save")) return L("Novo jogo salvo", "New save", "Nueva partida guardada");
    return s;
}

int gow3gpu_choice_begin(const char *title, const char *const *items, const char *const *images, int count, int focus) {
    (void)images;
    if (count <= 0) return 0;
    if (!ui_font_ready()) {
        log_line("[UI] fonte do sistema indisponivel: lista '%s' (%d itens) cancelada\n", title, count);
        return 0;
    }
    mutexLock(&s_lock);
    memset(&s_ui, 0, sizeof(s_ui));
    snprintf(s_ui.title, sizeof(s_ui.title), "%s", translate(title));
    s_ui.count = count < MAX_ITEMS ? count : MAX_ITEMS;
    for (int i = 0; i < s_ui.count; i++) snprintf(s_ui.items[i], ITEM_TEXT, "%s", translate(items[i] ? items[i] : ""));
    s_ui.focus = focus >= 0 && focus < s_ui.count ? focus : 0;
    s_ui.top = s_ui.focus >= VISIBLE ? s_ui.focus - VISIBLE + 1 : 0;
    s_ui.open_ns = armTicksToNs(armGetSystemTick());
    hle_pad_ui_take(NULL); /* presses before the list opened do not count */
    hle_pad_ui_focus(1);
    render_panel();
    s_ui.active = 1;
    mutexUnlock(&s_lock);
    log_line("[UI] lista '%s' aberta com %d itens\n", title, count);
    return 1;
}

/* -1 still choosing, -2 cancelled, otherwise the chosen index */
int gow3gpu_choice_poll(void) {
    mutexLock(&s_lock);
    if (!s_ui.active) { mutexUnlock(&s_lock); return -2; }
    uint64_t held;
    const uint64_t down = hle_pad_ui_take(&held);
    const uint64_t now = armTicksToNs(armGetSystemTick());
    int result = -1, move = 0;
    const uint64_t up_bits = HidNpadButton_Up | HidNpadButton_StickLUp, down_bits = HidNpadButton_Down | HidNpadButton_StickLDown;
    if (down & up_bits) move = -1;
    else if (down & down_bits) move = 1;
    /* held: repeats after 0.4 s, every 0.12 s */
    const int dir = held & up_bits ? -1 : held & down_bits ? 1 : 0;
    if (move) { s_ui.repeat_dir = move; s_ui.repeat_ns = now + 400000000ull; }
    else if (dir && dir == s_ui.repeat_dir && now >= s_ui.repeat_ns) { move = dir; s_ui.repeat_ns = now + 120000000ull; }
    else if (!dir) s_ui.repeat_dir = 0;
    if (move) {
        s_ui.focus = (s_ui.focus + move + s_ui.count) % s_ui.count;
        if (s_ui.focus < s_ui.top) s_ui.top = s_ui.focus;
        if (s_ui.focus >= s_ui.top + VISIBLE) s_ui.top = s_ui.focus - VISIBLE + 1;
        render_panel();
    }
    /* a short delay so a press that opened the list is not taken as the choice */
    if (now - s_ui.open_ns > 250000000ull) {
        if (down & HidNpadButton_B) result = s_ui.focus;
        else if (down & HidNpadButton_A) result = -2;
    }
    if (result != -1) {
        s_ui.active = 0;
        hle_pad_ui_focus(0);
    }
    mutexUnlock(&s_lock);
    if (result != -1) log_line("[UI] lista fechada: %s %d\n", result < 0 ? "voltar" : "escolha", result);
    return result;
}

int ui_choice_is_open(void) { return s_ui.active; }

const uint32_t *ui_choice_panel_lock(uint32_t *version) {
    mutexLock(&s_lock);
    if (!s_ui.active) { mutexUnlock(&s_lock); return NULL; }
    *version = s_version;
    return s_panel;
}

void ui_choice_panel_unlock(void) { mutexUnlock(&s_lock); }

/* ---- the notice (A304) ---- */
static Mutex s_notice_lock;
static uint32_t s_notice[UI_PANEL_W * UI_NOTICE_H];
static uint32_t s_notice_version;
static uint64_t s_notice_until; /* system tick */

void ui_notice_show(const char *title, const char *text, int seconds) {
    if (!ui_font_ready()) return;
    mutexLock(&s_notice_lock);
    UiCanvas c = {s_notice, UI_PANEL_W, UI_NOTICE_H, UI_PANEL_W};
    ui_stone_panel(&c);
    ui_text(&c, UI_HEAD, 34, 44, 62, UI_GOLD, title, UI_PANEL_W - 40);
    const char *line = text;
    for (int n = 0, y = 108; line && n < 3; n++, y += 36) {
        ui_text(&c, UI_BODY, 29, 44, y, UI_BONE, line, UI_PANEL_W - 40);
        line = strchr(line, '\n');
        if (line) line++;
    }
    s_notice_version++;
    s_notice_until = armGetSystemTick() + armNsToTicks((uint64_t)seconds * 1000000000ULL);
    mutexUnlock(&s_notice_lock);
    log_line("[UI] aviso: %s (%d s)\n", title, seconds);
}

const uint32_t *ui_notice_panel_lock(uint32_t *version) {
    if (!s_notice_until || armGetSystemTick() > s_notice_until) return NULL;
    mutexLock(&s_notice_lock);
    *version = s_notice_version;
    return s_notice;
}

void ui_notice_panel_unlock(void) { mutexUnlock(&s_notice_lock); }
