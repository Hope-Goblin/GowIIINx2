/* The start screen (include/ui_start.h). Drawn on the CPU at 1920x1080 (ui_kit.c) into the window's own images, which are
 * given back before the renderer opens it. Three layers: the picture (made once), the embers (every frame) and the texts
 * (drawn again only when something changes). */
#include <math.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>
#include "../include/gow3_settings.h"
#include "../include/ui_choice.h"
#include "../include/ui_kit.h"
#include "../include/ui_options.h"
#include "../include/ui_start.h"

#define L(pt, en, es) gow3_tr(pt, en, es)
#define SCREEN_W 1920
#define SCREEN_H 1080
#define LEFT 150
#define EMBERS 90

static Framebuffer s_fb;
static int s_open;
static UiCanvas s_picture, s_text;
static UiEmber s_embers[EMBERS];
static PadState s_pad;
static float s_shown = 0; /* 0 black to 1: the fade */
static float s_bar_y = -1, s_bar_to = -1; /* the slab behind the chosen entry of the first page */
static uint64_t s_last_ns;

static uint64_t now_ns(void) { return armTicksToNs(armGetSystemTick()); }

/* ---- a frame --------------------------------------------------------------------------------------------------------- */
#define BAR_H 78
#define BAR_W 760
static void frame_draw(UiCanvas *out, float seconds) {
    for (int y = 0; y < SCREEN_H; y++) memcpy(out->px + y * out->stride, s_picture.px + y * s_picture.stride, SCREEN_W * 4);
    ui_embers_step(s_embers, EMBERS, SCREEN_W, SCREEN_H, seconds);
    ui_embers_draw(out, s_embers, EMBERS);
    if (s_bar_to >= 0) {
        if (s_bar_y < 0) s_bar_y = s_bar_to;
        s_bar_y += (s_bar_to - s_bar_y) * (1.f - expf(-seconds * 22.f));
        const int y = (int)(s_bar_y + 0.5f);
        ui_fade_right(out, LEFT - 34, y, BAR_W, BAR_H, UI_BLOOD, 225);
        ui_rect(out, LEFT - 34, y, 6, BAR_H, UI_GOLD, 255);
    }
    ui_compose(out, &s_text, 0, SCREEN_H);
    if (s_shown < 1) {
        const uint32_t k = (uint32_t)(256.f * s_shown);
        for (int y = 0; y < SCREEN_H; y++) {
            uint32_t *d = out->px + y * out->stride;
            for (int x = 0; x < SCREEN_W; x++)
                d[x] = 0xff000000u | ((((d[x] & 0xff00ffu) * k) >> 8) & 0xff00ffu) | ((((d[x] & 0x00ff00u) * k) >> 8) & 0x00ff00u);
        }
    }
}
static void show(void) {
    if (!s_open) return;
    const uint64_t now = now_ns();
    float dt = s_last_ns ? (float)(now - s_last_ns) / 1e9f : 0.016f;
    if (dt > 0.1f) dt = 0.1f;
    s_last_ns = now;
    u32 stride = 0;
    uint32_t *px = framebufferBegin(&s_fb, &stride);
    if (!px) return;
    UiCanvas out = {px, SCREEN_W, SCREEN_H, (int)(stride / 4)};
    frame_draw(&out, dt);
    framebufferEnd(&s_fb);
    if (s_shown < 1) s_shown = s_shown + dt * 3.f > 1 ? 1 : s_shown + dt * 3.f;
}

static int canvas_make(UiCanvas *c) {
    c->px = memalign(64, (size_t)SCREEN_W * SCREEN_H * 4);
    c->w = c->stride = SCREEN_W, c->h = SCREEN_H;
    return c->px != NULL;
}
static void release(void) {
    free(s_picture.px), free(s_text.px);
    s_picture.px = s_text.px = NULL;
}

int ui_start_open(void) {
    if (s_open) return 1;
    padInitializeDefault(&s_pad);
    padUpdate(&s_pad);
    if (!ui_font_ready() || !canvas_make(&s_picture) || !canvas_make(&s_text)) {
        release();
        return 0;
    }
    if (R_FAILED(nwindowSetDimensions(nwindowGetDefault(), SCREEN_W, SCREEN_H)) ||
        R_FAILED(framebufferCreate(&s_fb, nwindowGetDefault(), SCREEN_W, SCREEN_H, PIXEL_FORMAT_RGBA_8888, 2))) {
        release();
        return 0;
    }
    if (R_FAILED(framebufferMakeLinear(&s_fb))) {
        framebufferClose(&s_fb);
        release();
        return 0;
    }
    ui_backdrop(&s_picture);
    ui_clear(&s_text);
    s_open = 1;
    s_shown = 0;
    s_last_ns = 0;
    return 1;
}

void ui_start_close(int fade) {
    if (!s_open) return;
    for (float k = 1; fade && k > 0; k -= 0.09f) {
        s_shown = k;
        const float keep = s_shown;
        show();
        s_shown = keep;
    }
    framebufferClose(&s_fb);
    release();
    s_open = 0;
}

uint64_t ui_start_pressed(void) {
    padUpdate(&s_pad);
    return padGetButtonsDown(&s_pad);
}

/* ---- the pages ------------------------------------------------------------------------------------------------------- */
enum { PAGE_MAIN, PAGE_OPTIONS, PAGE_SHADERS };
#ifdef GOW3_SW2
enum { M_PLAY, M_OPTIONS, M_SHADERS, M_UPDATE, M_EXIT, M_COUNT };
#else
enum { M_PLAY, M_OPTIONS, M_SHADERS, M_EXIT, M_COUNT, M_UPDATE };
#endif
#define ENTRY_Y 424 /* the first entry of the first page, and from one to the next */
#define ENTRY_STEP 85
static int s_page, s_choice;

static void footer(UiCanvas *c, const char *build) {
    ui_key_band(c, LEFT, SCREEN_H - 132, SCREEN_W - 2 * LEFT, 2, UI_BRONZE, 130);
    if (build) ui_text_right(c, UI_BODY, 26, SCREEN_W - LEFT, SCREEN_H - 68, UI_DIM, build);
}
static void page_title(UiCanvas *c, const char *text) {
    ui_text_metal(c, UI_TITLE, 72, LEFT, 176, UI_RGB(252, 230, 178), UI_RGB(168, 112, 50), text);
    ui_rect(c, LEFT, 208, 1010, 1, UI_BRONZE, 200);
    ui_diamond(c, LEFT, 208, 7, UI_GOLD, 255);
}

static void paint_main(UiCanvas *c, const UiStartInfo *in) {
    ui_text_metal(c, UI_TITLE, 104, LEFT - 4, 262, UI_RGB(252, 230, 178), UI_RGB(160, 104, 46), "GOD OF WAR III");
    ui_diamond(c, LEFT + 6, 314, 7, UI_BLOOD, 255);
    ui_rect(c, LEFT + 20, 314, 620, 1, UI_BRONZE, 220);
    ui_text(c, UI_BODY, 32, LEFT, 362, UI_MUTED, L("GowIIINx2, por HopeGoblin  \xc2\xb7  Nintendo Switch 2", "GowIIINx2, by HopeGoblin  \xc2\xb7  Nintendo Switch 2",
                                                   "GowIIINx2, por HopeGoblin  \xc2\xb7  Nintendo Switch 2"), SCREEN_W);
    const char *const name[M_COUNT] = {L("Jogar", "Play", "Jugar"), L("Opções", "Options", "Opciones"), "Shaders",
#ifdef GOW3_SW2
                                     L("Atualizar", "Update", "Actualizar"),
#endif
                                     L("Sair", "Exit", "Salir")};
    for (int i = 0; i < M_COUNT; i++) {
        const int y = ENTRY_Y + i * ENTRY_STEP, sel = i == s_choice, dead = i == M_PLAY && !in->can_play;
        if (sel) s_bar_to = (float)y;
        const int end = ui_text(c, UI_HEAD, 48, LEFT, y + 55, dead ? UI_DIM : sel ? UI_RGB(255, 240, 210) : UI_MUTED, name[i], SCREEN_W);
        if (i == M_SHADERS) {
            const char *state = in->shaders_ready ? L("prontos", "ready", "listos")
                                : in->shaders_other ? L("de outra versão", "from another version", "de otra versión") : L("incompletos", "incomplete", "incompletos");
            ui_text(c, UI_BODY, 28, end + 24, y + 52, in->shaders_ready ? (sel ? UI_BONE : UI_DIM) : UI_WARN, state, SCREEN_W);
        }
    }
    if (in->problem) ui_text_wrap(c, UI_BODY, 30, LEFT, 894, 1000, 38, in->can_play ? UI_MUTED : UI_WARN, in->problem);
    else {
        const uint64_t tick = armGetSystemTick();
        ui_diamond(c, LEFT + 6, 901, 5, UI_BLOOD, 255);
        ui_text(c, UI_BODY, 28, LEFT + 24, 911, UI_GOLD, ui_kindness((uint32_t)(tick ^ tick >> 13) * 2654435761u >> 8), SCREEN_W);
    }
    footer(c, in->build);
    const int x = ui_button(c, LEFT, SCREEN_H - 68, 28, "A", L("Escolher", "Select", "Elegir"));
    ui_button(c, x, SCREEN_H - 68, 28, "+", L("Sair", "Exit", "Salir"));
}
static void paint_options(UiCanvas *c, const UiStartInfo *in) {
    page_title(c, L("Opções", "Options", "Opciones"));
    ui_options_paint(c, LEFT, 256, 1010, 780);
    footer(c, in->build);
    int x = ui_button(c, LEFT, SCREEN_H - 68, 28, "A", L("Mudar", "Change", "Cambiar"));
    x = ui_button(c, x, SCREEN_H - 68, 28, "L R", L("Abas", "Tabs", "Pestañas"));
    x = ui_button(c, x, SCREEN_H - 68, 28, "B", L("Voltar", "Back", "Volver"));
    ui_text(c, UI_BODY, 26, x + 10, SCREEN_H - 68, UI_DIM, L("No jogo: + e - juntos", "In the game: + and - together", "En el juego: + y - juntos"), SCREEN_W);
}
static void paint_shaders(UiCanvas *c, const UiStartInfo *in) {
    page_title(c, "Shaders");
    int y = 290;
    ui_text(c, UI_HEAD, 40, LEFT, y, in->shaders_ready ? UI_GOLD : UI_WARN,
            in->shaders_ready ? L("Tudo pronto", "All ready", "Todo listo")
            : in->shaders_other ? L("O conjunto é de outra versão", "The set is from another version", "El conjunto es de otra versión") : L("O conjunto está incompleto", "The set is incomplete", "El conjunto está incompleto"), SCREEN_W);
    y = ui_text_wrap(c, UI_BODY, 32, LEFT, y + 62, 1000, 42, UI_BONE,
                     in->shaders_ready
                         ? L("Os shaders do jogo estão compilados para o Switch 2. Não é preciso fazer nada aqui.",
                             "The game's shaders are compiled for the Switch 2. There is nothing to do here.",
                             "Los shaders del juego están compilados para Switch 2. No hay que hacer nada aquí.")
                     : in->shaders_other && in->can_compile
                         ? L("Os shaders no cartão foram feitos para outra versão do port, e o jogo não os usa: objetos podem faltar ou piscar. Faça-os de novo aqui.",
                             "The shaders on the card were made for another version of the port, and the game does not use them: objects may be missing or flicker. Make them again here.",
                             "Los shaders de la tarjeta se hicieron para otra versión del port, y el juego no los usa: pueden faltar objetos o parpadear. Hazlos de nuevo aquí.")
                     : in->shaders_other
                         ? L("Os shaders no cartão foram feitos para outra versão do port, e o jogo não os usa. "
                             "Falta recipes-hash2-aes.bin em switch/gow3 para fazê-los aqui: copie de novo os arquivos desta versão.",
                             "The shaders on the card were made for another version of the port, and the game does not use them. "
                             "To make them here, recipes-hash2-aes.bin is missing from switch/gow3: copy this version's files again.",
                             "Los shaders de la tarjeta se hicieron para otra versión del port, y el juego no los usa. "
                             "Para hacerlos aquí falta recipes-hash2-aes.bin en switch/gow3: copia de nuevo los archivos de esta versión.")
                     : in->can_compile
                         ? L("Os shaders são feitos aqui, a partir do seu jogo, uma vez só. Sem eles o jogo abre, mas para um instante a cada efeito novo.",
                             "The shaders are made here, from your own game, only once. Without them the game opens, but stops for a moment at each new effect.",
                             "Los shaders se hacen aquí, a partir de tu juego, una sola vez. Sin ellos el juego abre, pero se detiene un instante en cada efecto nuevo.")
                         : L("Faltam arquivos do conjunto. O jogo abre, mas compila os que faltam enquanto você joga, com pausas nos efeitos novos. "
                             "Falta recipes-hash2-aes.bin em switch/gow3 para fazê-los aqui: copie de novo os arquivos feitos no PC.",
                             "Some files of the set are missing. The game starts, but compiles what is missing while you play, with pauses at new effects. "
                             "To make them here, recipes-hash2-aes.bin is missing from switch/gow3: copy the files made on the PC again.",
                             "Faltan archivos del conjunto. El juego abre, pero compila los que faltan mientras juegas, con pausas en efectos nuevos. "
                             "Para hacerlos aquí falta recipes-hash2-aes.bin en switch/gow3: copia de nuevo los archivos hechos en el PC."));
    y += 34;
    if (in->can_compile) {
        const int x = ui_button(c, LEFT, y, 30, "Y", "");
        ui_text_wrap(c, UI_BODY, 30, x - 20, y, 900, 40, UI_MUTED,
                     in->shaders_ready ? L("Fazer tudo de novo", "Make them all again", "Hacerlos todos de nuevo")
                                       : L("Fazer agora. Deixe o console na tomada: demora", "Make them now. Keep the console plugged in: it takes a while",
                                           "Hacerlos ahora. Deja la consola enchufada: tarda"));
        y += 70;
    }
    footer(c, in->build);
    ui_button(c, LEFT, SCREEN_H - 68, 28, "B", L("Voltar", "Back", "Volver"));
}
static void paint(const UiStartInfo *in) {
    ui_clear(&s_text);
    s_bar_to = -1;
    if (s_page != PAGE_MAIN) {
        ui_rect(&s_text, 0, 0, 1230, SCREEN_H, 0, 120);
        ui_fade_right(&s_text, 1230, 0, 240, SCREEN_H, 0, 120);
    }
    if (s_page == PAGE_MAIN) paint_main(&s_text, in);
    else if (s_page == PAGE_OPTIONS) paint_options(&s_text, in);
    else paint_shaders(&s_text, in);
}

int ui_start_run(UiStartInfo *in) {
    if (!s_open) return UI_START_EXIT;
    static int been;
    s_page = PAGE_MAIN;
    if (!been) s_choice = in->can_play ? M_PLAY : M_SHADERS;
    been = 1;
    ui_panel_stone(); /* the game's panels' background, made while nothing is in a hurry */
    paint(in);
    uint64_t repeat_bits = 0, repeat_ns = 0;
    while (appletMainLoop()) {
        const uint64_t down = ui_start_pressed();
        const uint64_t press = ui_repeat(down, padGetButtons(&s_pad), now_ns(), &repeat_bits, &repeat_ns);
        int again = 0;
        if (s_page == PAGE_MAIN) {
            if (press & HidNpadButton_Plus) return UI_START_EXIT;
            if (press & UI_BTN_UP) s_choice = (s_choice + M_COUNT - 1) % M_COUNT, again = 1;
            else if (press & UI_BTN_DOWN) s_choice = (s_choice + 1) % M_COUNT, again = 1;
            else if (press & HidNpadButton_A) {
                again = 1;
                if (s_choice == M_EXIT) return UI_START_EXIT;
                if (s_choice == M_PLAY && in->can_play) return UI_START_PLAY;
                if (s_choice == M_UPDATE) return UI_START_UPDATE;
                if (s_choice == M_OPTIONS) s_page = PAGE_OPTIONS, ui_options_open(0);
                if (s_choice == M_SHADERS) s_page = PAGE_SHADERS;
            }
        } else if (s_page == PAGE_OPTIONS) {
            if (press & (HidNpadButton_B | HidNpadButton_Plus)) ui_options_close(), s_page = PAGE_MAIN, again = 1;
            else if (press) again = ui_options_press(press);
        } else {
            if (press & (HidNpadButton_B | HidNpadButton_Plus)) s_page = PAGE_MAIN, again = 1;
            else if ((press & HidNpadButton_Y) && in->can_compile) return UI_START_COMPILE;
        }
        if (again) paint(in);
        show(); /* waits for the screen */
    }
    if (s_page == PAGE_OPTIONS) ui_options_close();
    return UI_START_EXIT;
}

/* ---- one page of its own --------------------------------------------------------------------------------------------- */
static void paint_page(const char *title, const char *text, int bad, double share, const char *detail, const char *button, const char *button_text) {
    UiCanvas *c = &s_text;
    ui_clear(c);
    s_bar_to = -1;
    ui_rect(c, 0, 0, 1230, SCREEN_H, 0, 120);
    ui_fade_right(c, 1230, 0, 240, SCREEN_H, 0, 120);
    page_title(c, title);
    int y = ui_text_wrap(c, UI_BODY, 34, LEFT, 290, 1000, 46, bad ? UI_BONE : UI_RGB(214, 202, 184), text);
    if (share >= 0) {
        const int w = (int)(1000 * (share > 1 ? 1 : share));
        y += 30;
        ui_rect(c, LEFT, y, 1000, 14, 0, 170);
        ui_rect(c, LEFT, y, w, 14, UI_BLOOD, 255);
        ui_rect(c, LEFT, y, w, 3, UI_RGB(230, 90, 50), 255);
        ui_frame(c, LEFT - 3, y - 3, 1006, 20, UI_BRONZE, 255, 1);
        if (w > 0) ui_diamond(c, LEFT + w, y + 7, 12, UI_GOLD, 255);
        char percent[16];
        snprintf(percent, sizeof(percent), "%d%%", (int)(share * 100));
        ui_text_right(c, UI_STRONG, 34, LEFT + 1000, y - 20, UI_GOLD, percent);
        y += 66;
    }
    if (detail && detail[0]) ui_text_wrap(c, UI_BODY, 28, LEFT, y, 1000, 38, UI_MUTED, detail);
    footer(c, NULL);
    if (button && button[0]) ui_button(c, LEFT, SCREEN_H - 68, 28, button, button_text);
}

void ui_start_progress(const char *title, const char *text, double share, const char *detail, const char *button, const char *button_text, int now) {
    static uint64_t last;
    const uint64_t t = now_ns();
    if (!s_open || (!now && t - last < 66000000ull)) return;
    last = t;
    paint_page(title, text, 0, share, detail, button, button_text);
    if (now) s_shown = 1; /* a page before work that shows nothing: not left half dark */
    show();
}

uint64_t ui_start_message(const char *title, const char *text, int bad, const char *button, const char *button_text, uint64_t buttons, int seconds) {
    const uint64_t until = seconds > 0 ? now_ns() + (uint64_t)seconds * 1000000000ull : 0;
    if (s_open) paint_page(title, text, bad, -1, NULL, button, button_text);
    while (appletMainLoop()) {
        const uint64_t down = ui_start_pressed() & buttons;
        if (down) return down;
        if (until && now_ns() >= until) return 0;
        if (s_open) show();
        else svcSleepThread(16000000ull);
    }
    return 0;
}

/* Play without a set the game will use: make it first, or play all the same. UI_START_COMPILE, UI_START_PLAY, or
 * UI_START_EXIT for back to the start screen (and when the program is being closed) */
int ui_start_ask_shaders(const UiStartInfo *in) {
    const char *text = in->shaders_other
        ? L("Os shaders no cartão foram feitos para outra versão do port, e o jogo não os usa. Sem eles, objetos podem faltar ou piscar.\n\n"
            "Fazê-los agora leva uns 45 minutos, uma vez só, com o console na tomada. Dá para parar e continuar depois.",
            "The shaders on the card were made for another version of the port, and the game does not use them. Without them, objects may be missing or flicker.\n\n"
            "Making them now takes about 45 minutes, only once, with the console plugged in. You can stop and go on later.",
            "Los shaders de la tarjeta se hicieron para otra versión del port, y el juego no los usa. Sin ellos pueden faltar objetos o parpadear.\n\n"
            "Hacerlos ahora lleva unos 45 minutos, una sola vez, con la consola enchufada. Puedes parar y seguir después.")
        : L("Os shaders ainda não foram feitos, ou o conjunto está incompleto. Sem eles, objetos podem faltar ou piscar.\n\n"
            "Fazê-los agora leva uns 45 minutos, uma vez só, com o console na tomada. Dá para parar e continuar depois.",
            "The shaders have not been made yet, or the set is incomplete. Without them, objects may be missing or flicker.\n\n"
            "Making them now takes about 45 minutes, only once, with the console plugged in. You can stop and go on later.",
            "Los shaders aún no se han hecho, o el conjunto está incompleto. Sin ellos pueden faltar objetos o parpadear.\n\n"
            "Hacerlos ahora lleva unos 45 minutos, una sola vez, con la consola enchufada. Puedes parar y seguir después.");
    const uint64_t press = ui_start_message(L("Fazer os shaders antes?", "Make the shaders first?", "¿Hacer antes los shaders?"), text, 0, "A",
                                            L("Fazer agora      Y  Jogar assim mesmo      B  Voltar", "Make them now      Y  Play anyway      B  Back",
                                              "Hacerlos ahora      Y  Jugar igualmente      B  Volver"),
                                            HidNpadButton_A | HidNpadButton_Y | HidNpadButton_B, 0);
    return press & HidNpadButton_A ? UI_START_COMPILE : press & HidNpadButton_Y ? UI_START_PLAY : UI_START_EXIT;
}
