/* The port's settings: the panel over the game (A215: + and - pressed together open it, hle_pad.c; the renderer shows it at
 * the centre of the screen, gow3_render_dk.cpp) and the same list on the start screen (ui_start.c). Tabs with L/R, Up/Down
 * choose, Left/Right or A change (A runs an action), + or B close; what changed is saved to gow3_nx.ini. Everything
 * applies at once except the resolution's (at the next start). Texts in Portuguese, English and Spanish (gow3_lang).
 * The Switch 2 has no clocks to set and starts at 1080 lines and 60 fps: its tabs and values are its own. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>
#include <switch.h>
#include "../include/gow3_settings.h"
#include "../include/ui_choice.h"
#include "../include/ui_kit.h"
#include "../include/ui_options.h"

extern FILE *g_gow3_log_file;
void gow3_log_flush(void);
extern volatile uint8_t g_cheat_health; /* x64ctx.c */
void hle_pad_vibration_stop(void);      /* hle_pad.c (A332) */
extern volatile uint8_t g_gfx_bloom; /* x64ctx.c (A256) */
extern uint8_t g_gfx_shadows, g_gfx_motion_blur;
void hle_pad_ui_focus(int on);
uint64_t hle_pad_ui_take(uint64_t *held);
int ui_choice_is_open(void);
void camera_diag_freeze(int on);            /* camera_diag.c (A272) */
int camera_diag_save(char *name, size_t size);
void gow3_dk_set_vcache(const char *what, int value); /* gow3_render_dk.cpp */
void nx_clock_set_mhz(int m, unsigned mhz);          /* clocks_nx.c */
unsigned nx_clock_get_mhz(int m);
void nx_clock_set_mode(int mode);
int nx_clock_is_system(void);

#define L(pt, en, es) gow3_tr(pt, en, es)

enum {
    IT_RESOLUTION, IT_DYNAMIC, IT_FPS,
    IT_SHADOWS, IT_BLUR, IT_DOF, IT_BLOOM,
    IT_BUTTONS, IT_CUTSCENES, IT_VIBRATION, IT_TAP, IT_HEALTH,
    IT_LANGUAGE, IT_OVL_FPS, IT_OVL_SH, IT_LOG, IT_DIAG, IT_CAMREC, IT_RESET_ALL,
    IT_CLOCK_MODE, IT_CPU, IT_GPU, IT_MEM,
};
#define TAB_ITEMS 6
#ifdef GOW3_SW2
enum { TAB_IMAGE, TAB_EFFECTS, TAB_GAME, TAB_SYSTEM, TAB_COUNT, TAB_CLOCK = -1 };
static const int k_tab_items[TAB_COUNT][TAB_ITEMS + 1] = {
    {IT_RESOLUTION, IT_DYNAMIC, IT_FPS, -1},
    {IT_DOF, IT_BLOOM, IT_SHADOWS, IT_BLUR, -1},
    {IT_BUTTONS, IT_CUTSCENES, IT_VIBRATION, IT_TAP, IT_HEALTH, -1},
    {IT_LANGUAGE, IT_OVL_FPS, IT_LOG, IT_DIAG, IT_RESET_ALL, -1},
};
static const int k_lines[] = {720, 810, 900, 1080};
#else
enum { TAB_IMAGE, TAB_EFFECTS, TAB_CLOCK, TAB_GAME, TAB_SYSTEM, TAB_COUNT };
static const int k_tab_items[TAB_COUNT][TAB_ITEMS + 1] = {
    {IT_RESOLUTION, IT_FPS, IT_OVL_FPS, IT_OVL_SH, -1},
    {IT_DOF, IT_BLOOM, IT_SHADOWS, IT_BLUR, -1},
    {IT_CLOCK_MODE, IT_CPU, IT_GPU, IT_MEM, -1},
    {IT_BUTTONS, IT_CUTSCENES, IT_VIBRATION, IT_TAP, IT_HEALTH, -1},
    {IT_LANGUAGE, IT_LOG, IT_DIAG, IT_CAMREC, IT_RESET_ALL, -1},
};
static const int k_lines[] = {360, 405, 477, 540, 720};
#endif
static const int k_fps[] = {30, 60, 0};
static const int k_health[] = {0, 1, 3};
#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

static Mutex s_lock;
static uint32_t s_panel[UI_PANEL_W * UI_PANEL_H];
static uint32_t s_version;
static volatile int s_active, s_request;
static int s_live; /* over the game (else on the start screen, before the renderer) */
static int s_tab, s_focus, s_dirty, s_lines_at_start = -1, s_buttons_at_start = -1;
static uint64_t s_open_ns, s_repeat_ns, s_clock_draw_ns;
static uint64_t s_repeat_bits;
static char s_status[128];

static const char *tab_name(int t) {
    if (t == TAB_CLOCK) return L("Clock", "Clock", "Reloj");
    switch (t) {
    case TAB_IMAGE: return L("Imagem", "Image", "Imagen");
    case TAB_EFFECTS: return L("Efeitos", "Effects", "Efectos");
    case TAB_GAME: return L("Jogo", "Game", "Juego");
    default: return L("Sistema", "System", "Sistema");
    }
}

static void log_text(const char *text) {
    if (!g_gow3_log_file) return;
    fprintf(g_gow3_log_file, "[MENU] %s\n", text);
    gow3_log_flush();
}

/* the items of a tab that make sense where the list is shown */
static int tab_items(int tab, int *out) {
    int n = 0;
    for (int i = 0; k_tab_items[tab][i] >= 0; i++)
        if (s_live || k_tab_items[tab][i] != IT_DIAG) out[n++] = k_tab_items[tab][i];
    return n;
}

/* the index of `value` in a list (the nearest one when it is not there) */
static int index_of(const int *list, int count, int value) {
    int best = 0;
    for (int i = 1; i < count; i++)
        if (abs(list[i] - value) < abs(list[best] - value)) best = i;
    return best;
}
static int step(const int *list, int count, int value, int dir) { return list[(index_of(list, count, value) + dir + count) % count]; }

static void render_set(const char *what, int value) {
    if (s_live) gow3_dk_set_vcache(what, value); /* before the renderer starts, it reads g_settings itself */
}

/* the mode, then (the project's mode only) the rates */
static void apply_clocks(void) {
    nx_clock_set_mode(g_settings.clock_mode);
    nx_clock_set_mhz(0, (unsigned)g_settings.cpu_mhz);
    nx_clock_set_mhz(1, (unsigned)g_settings.gpu_mhz);
    nx_clock_set_mhz(2, (unsigned)g_settings.mem_mhz);
}

/* everything that applies while playing */
static void apply_all(void) {
    render_set("fpscap", g_settings.fps_cap);
    render_set("overlay", g_settings.overlay_fps);
    render_set("overlaysh", g_settings.overlay_shaders);
    render_set("dof", g_settings.depth_of_field);
    render_set("dinamica", g_settings.dynamic_res);
    g_gfx_bloom = (uint8_t)g_settings.bloom;
    g_gfx_shadows = (uint8_t)g_settings.shadows;
    g_gfx_motion_blur = (uint8_t)g_settings.motion_blur;
    g_cheat_health = (uint8_t)g_settings.infinite_health;
    apply_clocks();
}

/* the log so far, copied to sdmc:/switch/gow3/diagnostico/ (to send with a bug report) */
static void save_diagnostic(void) {
    gow3_log_flush();
    svcSleepThread(300000000ULL); /* the log's writer thread empties its ring */
    mkdir("sdmc:/switch/gow3/diagnostico", 0777);
    char name[128];
    const time_t t = time(NULL);
    struct tm tm;
    localtime_r(&t, &tm);
    snprintf(name, sizeof(name), "sdmc:/switch/gow3/diagnostico/diag_%04d%02d%02d_%02d%02d%02d.log", tm.tm_year + 1900, tm.tm_mon + 1,
             tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
    FILE *in = fopen("sdmc:/switch/gow3/gow3.log", "rb");
    FILE *out = in ? fopen(name, "wb") : NULL;
    size_t total = 0;
    if (in && out) {
        static char buf[64 * 1024];
        size_t n;
        while ((n = fread(buf, 1, sizeof(buf), in)) > 0) total += fwrite(buf, 1, n, out);
    }
    if (out) fclose(out);
    if (in) fclose(in);
    if (out)
        snprintf(s_status, sizeof(s_status), L("Gravado: diagnostico/%s (%u KB)", "Saved: diagnostico/%s (%u KB)", "Guardado: diagnostico/%s (%u KB)"),
                 strrchr(name, '/') + 1, (unsigned)(total >> 10));
    else
        snprintf(s_status, sizeof(s_status), "%s", L("Não foi possível gravar o diagnóstico", "Could not save the diagnostic",
                                                     "No se pudo guardar el diagnóstico"));
    log_text(s_status);
}


static const char *lang_name(int lang) {
    switch (lang) {
    case GOW3_LANG_PT: return "Português";
    case GOW3_LANG_EN: return "English";
    case GOW3_LANG_ES: return "Español";
    default: return L("Automático", "Automatic", "Automático");
    }
}

/* the option's own place for an on/off one */
static int *flag_of(int item) {
    switch (item) {
    case IT_DYNAMIC: return &g_settings.dynamic_res;
    case IT_SHADOWS: return &g_settings.shadows;
    case IT_BLUR: return &g_settings.motion_blur;
    case IT_DOF: return &g_settings.depth_of_field;
    case IT_BLOOM: return &g_settings.bloom;
    case IT_CUTSCENES: return &g_settings.skip_cutscenes;
    case IT_VIBRATION: return &g_settings.vibration;
    case IT_TAP: return &g_settings.tap_help;
    case IT_BUTTONS: return &g_settings.switch_buttons;
    case IT_OVL_FPS: return &g_settings.overlay_fps;
    case IT_OVL_SH: return &g_settings.overlay_shaders;
    case IT_LOG: return &g_settings.detailed_log;
    default: return NULL;
    }
}
static int is_action(int item) { return item == IT_DIAG || item == IT_CAMREC || item == IT_RESET_ALL; }

static void value_text(int item, char *out, size_t size) {
    const char *on = L("Ligado", "On", "Activado"), *off = L("Desligado", "Off", "Desactivado");
    const int *flag = flag_of(item);
    if (flag) {
        if (item == IT_DYNAMIC && *flag) snprintf(out, size, "%dp - %dp", g_settings.lines * 5 / 6, g_settings.lines);
        else if (item == IT_BUTTONS) snprintf(out, size, "%s", *flag ? "Switch" : "PlayStation");
        else snprintf(out, size, "%s", *flag ? on : off);
        return;
    }
    switch (item) {
    case IT_RESOLUTION: snprintf(out, size, "%dp", g_settings.lines); break;
    case IT_FPS:
        if (g_settings.fps_cap == 0) snprintf(out, size, "%s", L("Sem limite", "No limit", "Sin límite"));
        else snprintf(out, size, "%d fps", g_settings.fps_cap);
        break;
    case IT_CLOCK_MODE:
        snprintf(out, size, "%s", g_settings.clock_mode == GOW3_CLOCK_SYSTEM ? L("Manual (sistema)", "Manual (system)", "Manual (sistema)")
                                                                            : L("Padrão do projeto", "Project default", "Predeterminado"));
        break;
    case IT_CPU: case IT_GPU: case IT_MEM: {
        /* the rate in use; in the project's mode with the one asked when the system holds another */
        const int m = item - IT_CPU;
        const int want = m == 0 ? g_settings.cpu_mhz : m == 1 ? g_settings.gpu_mhz : g_settings.mem_mhz;
        const unsigned got = nx_clock_get_mhz(m);
        if (!got) snprintf(out, size, "%s", nx_clock_is_system() ? L("do sistema", "system's", "del sistema") : "?");
        else if (nx_clock_is_system() || (int)got == want) snprintf(out, size, "%u MHz", got);
        else snprintf(out, size, L("%u MHz (pedido %d)", "%u MHz (asked %d)", "%u MHz (pedido %d)"), got, want);
        break;
    }
    case IT_HEALTH:
        snprintf(out, size, "%s", g_settings.infinite_health == 0 ? off
                                  : g_settings.infinite_health == 1 ? "Kratos" : L("Todos", "Everyone", "Todos"));
        break;
    case IT_LANGUAGE:
        if (g_settings.language == GOW3_LANG_AUTO) snprintf(out, size, "%s (%s)", lang_name(GOW3_LANG_AUTO), lang_name(gow3_lang_system()));
        else snprintf(out, size, "%s", lang_name(g_settings.language));
        break;
    default: out[0] = 0;
    }
}

static const char *label(int item) {
    switch (item) {
#ifdef GOW3_SW2
    case IT_RESOLUTION: return L("Resolução máxima", "Highest resolution", "Resolución máxima");
#else
    case IT_RESOLUTION: return L("Resolução", "Resolution", "Resolución");
#endif
    case IT_DYNAMIC: return L("Resolução dinâmica", "Dynamic resolution", "Resolución dinámica");
    case IT_FPS: return L("Taxa de quadros", "Frame rate", "Velocidad de cuadros");
    case IT_SHADOWS: return L("Sombras dinâmicas", "Dynamic shadows", "Sombras dinámicas");
    case IT_BLUR: return L("Desfoque de movimento", "Motion blur", "Desenfoque de movimiento");
    case IT_DOF: return L("Profundidade de campo", "Depth of field", "Profundidad de campo");
    case IT_BLOOM: return L("Brilho das luzes (bloom)", "Light glow (bloom)", "Resplandor (bloom)");
    case IT_BUTTONS: return L("Imagens dos botões", "Button pictures", "Dibujos de los botones");
    case IT_CUTSCENES: return L("Pular os filmes", "Skip the films", "Saltar las películas");
    case IT_VIBRATION: return L("Vibração", "Vibration", "Vibración");
    case IT_TAP: return L("Ajuda ao apertar rápido", "Rapid press help", "Ayuda al pulsar rápido");
    case IT_HEALTH: return L("Vida infinita", "Infinite health", "Vida infinita");
    case IT_LANGUAGE: return L("Idioma destes menus", "Language of these menus", "Idioma de estos menús");
    case IT_OVL_FPS: return L("Contador de quadros", "Frame rate counter", "Contador de cuadros");
    case IT_OVL_SH: return L("Contador de shaders", "Shader counter", "Contador de shaders");
    case IT_LOG: return L("Log detalhado", "Detailed log", "Log detallado");
    case IT_DIAG: return L("Salvar relatório", "Save a report", "Guardar un informe");
    case IT_CAMREC: return L("Salvar a câmera (13 s)", "Save the camera (13 s)", "Guardar la cámara (13 s)");
    case IT_RESET_ALL: return L("Restaurar os padrões", "Restore the defaults", "Restaurar valores");
    case IT_CLOCK_MODE: return L("Modo de clock", "Clock mode", "Modo de reloj");
    case IT_CPU: return "CPU";
    case IT_GPU: return "GPU";
    case IT_MEM: return L("Memória", "Memory", "Memoria");
    default: return "";
    }
}

static const char *hint(int item) {
    switch (item) {
    case IT_RESOLUTION:
        return s_live && g_settings.lines != s_lines_at_start
                   ? L("Vale na próxima vez que o jogo abrir.", "Applies the next time the game starts.", "Se aplica la próxima vez que abras el juego.")
                   : L("Quantas linhas o jogo desenha. Padrão: " GOW3_DEFAULT_LINES_TEXT "p. Mudar pede reiniciar o jogo.",
                       "How many lines the game draws. Default: " GOW3_DEFAULT_LINES_TEXT "p. A change needs the game restarted.",
                       "Cuántas líneas dibuja el juego. Por defecto: " GOW3_DEFAULT_LINES_TEXT "p. Un cambio requiere reiniciar el juego.");
    case IT_DYNAMIC: return L("Baixa a resolução só nas cenas pesadas, para manter a taxa de quadros. Desligada: sempre a máxima.",
                              "Lowers the resolution in heavy scenes only, to hold the frame rate. Off: always the highest one.",
                              "Baja la resolución solo en escenas pesadas, para mantener los cuadros. Desactivada: siempre la máxima.");
    case IT_FPS:
#ifdef GOW3_SW2
        return L("Padrão: 60. Sem limite: a imagem pode cortar.", "Default: 60. No limit: the picture may tear.",
                 "Por defecto: 60. Sin límite: la imagen puede cortarse.");
#else
        return L("Padrão: 30. Sem limite: a imagem pode cortar.", "Default: 30. No limit: the picture may tear.",
                 "Por defecto: 30. Sin límite: la imagen puede cortarse.");
#endif
    case IT_SHADOWS: return L("As sombras do jogo original. Experimental: custa GPU e a resolução pode baixar mais.",
                              "The original game's shadows. Experimental: costs GPU time, so the resolution may drop more.",
                              "Las sombras del juego original. Experimental: cuesta GPU y la resolución puede bajar más.");
    case IT_BLUR: return L("O desfoque de movimento do jogo original. Experimental: custa GPU.",
                           "The original game's motion blur. Experimental: costs GPU time.",
                           "El desenfoque de movimiento del juego original. Experimental: cuesta GPU.");
    case IT_DOF: return L("Fundo desfocado em cenas e closes.", "Blurred background in scenes and close-ups.",
                          "Fondo desenfocado en escenas y primeros planos.");
    case IT_BLOOM: return L("Brilho em volta das luzes e do fogo. Desligado: menos trabalho para a GPU.",
                            "Glow around lights and fire. Off: less work for the GPU.",
                            "Resplandor alrededor de luces y fuego. Desactivado: menos trabajo para la GPU.");
    case IT_BUTTONS:
        return s_live && g_settings.switch_buttons != s_buttons_at_start
                   ? L("Vale na próxima vez que o jogo abrir.", "Applies the next time the game starts.", "Se aplica la próxima vez que abras el juego.")
                   : L("Os botões que o jogo mostra na tela. Os controles não mudam. Mudar pede reiniciar o jogo.",
                       "The buttons the game shows on screen. The controls stay the same. A change needs the game restarted.",
                       "Los botones que el juego muestra en pantalla. Los controles no cambian. Un cambio requiere reiniciar el juego.");
    case IT_CUTSCENES: return L("Pula os filmes assim que começam.", "Skips the films as soon as they start.",
                                "Salta las películas en cuanto empiezan.");
    case IT_VIBRATION: return L("Vibração do controle.", "The controller's rumble.", "Vibración del mando.");
    case IT_TAP: return L("Nas cenas de apertar A (círculo) sem parar, cada toque rápido conta duas vezes.",
                          "When the game asks to press A (Circle) over and over, each quick press counts twice.",
                          "Cuando el juego pide pulsar A (círculo) sin parar, cada toque rápido cuenta dos veces.");
    case IT_HEALTH: return L("Vida cheia o tempo todo. \"Todos\" inclui os inimigos.", "Full health all the time. \"Everyone\" includes the enemies.",
                             "Vida llena todo el tiempo. \"Todos\" incluye a los enemigos.");
    case IT_LANGUAGE: return L("O texto do jogo segue as Opções do próprio jogo.", "The game's own text follows the game's Options.",
                               "El texto del juego sigue las Opciones del propio juego.");
    case IT_OVL_FPS: return L("Quadros por segundo e resolução no canto da tela.", "Frames per second and resolution in the corner of the screen.",
                              "Cuadros por segundo y resolución en la esquina de la pantalla.");
    case IT_OVL_SH: return L("Shaders sendo lidos ou compilados (SH).", "Shaders being loaded or compiled (SH).", "Shaders cargándose o compilándose (SH).");
    case IT_LOG: return L("Mede o jogo e grava muito mais em gow3.log. Só para investigar um problema.",
                          "Measures the game and writes far more to gow3.log. Only to look into a problem.",
                          "Mide el juego y escribe mucho más en gow3.log. Solo para investigar un problema.");
    case IT_DIAG: return L("Copia o log para switch/gow3/diagnostico no cartão, para relatar um problema.",
                           "Copies the log to switch/gow3/diagnostico on the card, to report a problem.",
                           "Copia el log a switch/gow3/diagnostico en la tarjeta, para reportar un problema.");
    case IT_CAMREC: return L("Abra o menu logo depois do problema: grava a câmera dos 13 s antes dele.",
                             "Open the menu right after the problem: saves the camera of the 13 s before it.",
                             "Abre el menú justo después del problema: guarda la cámara de los 13 s anteriores.");
    case IT_RESET_ALL: return L("Todas as opções voltam ao padrão. O idioma fica.", "Every option goes back to its default. The language stays.",
                                "Todas las opciones vuelven a su valor. El idioma se mantiene.");
    case IT_CLOCK_MODE:
        return g_settings.clock_mode == GOW3_CLOCK_SYSTEM
                   ? L("Manual: o jogo não mexe nos clocks. Valem os do Horizon OC, sys-clk ou do console.",
                       "Manual: the game leaves the clocks alone (Horizon OC, sys-clk or the console's).",
                       "Manual: el juego no toca los relojes. Valen los de Horizon OC, sys-clk o la consola.")
                   : L("Padrão: o jogo usa CPU 1785, GPU 768 e memória 1600 MHz (recomendado).",
                       "Default: the game uses CPU 1785, GPU 768 and memory 1600 MHz (recommended).",
                       "Predeterminado: el juego usa CPU 1785, GPU 768 y memoria 1600 MHz (recomendado).");
    case IT_CPU: case IT_GPU: case IT_MEM:
        return L("Clock em uso. Para outros valores, use o modo Manual com o Horizon OC ou sys-clk.",
                 "The clock in use now. For other rates, use Manual mode with Horizon OC or sys-clk.",
                 "Reloj en uso ahora. Para otros valores, usa el modo Manual con Horizon OC o sys-clk.");
    default: return "";
    }
}

/* the tabs and the list, in 1080-line pixels: x, y the top left corner, `w` wide; the hint goes at hint_y */
void ui_options_paint(UiCanvas *c, int x, int y, int w, int hint_y) {
    int at = x;
    for (int t = 0; t < TAB_COUNT; t++) {
        const int sel = t == s_tab, tw = ui_text_width(UI_HEAD, 30, tab_name(t));
        ui_text(c, UI_HEAD, 30, at, y + 30, sel ? UI_GOLD : UI_MUTED, tab_name(t), x + w);
        if (sel) {
            ui_rect(c, at, y + 44, tw, 3, UI_BLOOD, 255);
            ui_diamond(c, at + tw / 2, y + 45, 7, UI_GOLD, 255);
        }
        at += tw + 48;
    }
    ui_rect(c, x, y + 45, w, 1, UI_BRONZE, 150);
    ui_button(c, x + w - 78, y + 30, 22, "L", "");
    ui_button(c, x + w - 32, y + 30, 22, "R", "");
    int items[TAB_ITEMS];
    const int n = tab_items(s_tab, items), row = 68;
    char value[96];
    for (int i = 0; i < n; i++) {
        const int item = items[i], ry = y + 70 + i * row, sel = i == s_focus, base = ry + 44;
        if (sel) {
            ui_fade_right(c, x - 16, ry + 2, w + 16, row - 4, UI_BLOOD, 215);
            ui_rect(c, x - 16, ry + 2, 5, row - 4, UI_GOLD, 255);
        } else {
            ui_rect(c, x, ry + row - 1, w, 1, UI_BRONZE, 60);
        }
        ui_text(c, sel ? UI_STRONG : UI_BODY, 34, x + 12, base, sel ? UI_BONE : UI_RGB(206, 194, 176), label(item), x + w);
        if (is_action(item)) {
            if (sel) ui_button(c, x + w - 48, base, 26, "A", "");
            continue;
        }
        value_text(item, value, sizeof(value));
        if (sel) ui_arrow(c, x + w - 18, base - 11, 9, 1, UI_GOLD);
        const int vx = ui_text_right(c, UI_STRONG, 32, x + w - 44, base, sel ? UI_GOLD : UI_MUTED, value);
        if (sel) ui_arrow(c, vx - 26, base - 11, 9, 0, UI_GOLD);
    }
    if (s_status[0]) ui_text_wrap(c, UI_BODY, 27, x, hint_y, w, 33, UI_GOOD, s_status);
    else if (n > 0) ui_text_wrap(c, UI_BODY, 27, x, hint_y, w, 33, UI_MUTED, hint(items[s_focus]));
}

static void render(void) {
    UiCanvas c = {s_panel, UI_PANEL_W, UI_PANEL_H, UI_PANEL_W};
    memcpy(s_panel, ui_panel_stone(), sizeof(s_panel));
    ui_text_metal(&c, UI_TITLE, 46, 48, 72, UI_RGB(250, 226, 170), UI_RGB(170, 116, 54), L("Opções", "Options", "Opciones"));
    ui_options_paint(&c, 48, 104, UI_PANEL_W - 96, UI_PANEL_H - 140);
    int x = ui_button(&c, 48, UI_PANEL_H - 28, 26, "< >", L("Mudar", "Change", "Cambiar"));
    x = ui_button(&c, x, UI_PANEL_H - 28, 26, "L R", L("Abas", "Tabs", "Pestañas"));
    ui_button(&c, x, UI_PANEL_H - 28, 26, "B", L("Voltar ao jogo", "Back to the game", "Volver al juego"));
    s_version++;
}

/* Left/Right (dir -1/1) or A (dir 1, or run an action) on the focused item */
static void change(int item, int dir, int action) {
    s_status[0] = 0;
    int *flag = flag_of(item);
    if (flag) {
        *flag = !*flag;
        s_dirty = 1;
        apply_all();
        if (item == IT_VIBRATION && !*flag && s_live) hle_pad_vibration_stop(); /* a rumble going on now stops at once */
        return;
    }
    switch (item) {
    case IT_RESOLUTION: g_settings.lines = step(k_lines, COUNT(k_lines), g_settings.lines, dir); break;
    case IT_FPS:
        g_settings.fps_cap = step(k_fps, COUNT(k_fps), g_settings.fps_cap, dir);
        render_set("fpscap", g_settings.fps_cap);
        break;
    case IT_CLOCK_MODE:
        g_settings.clock_mode = g_settings.clock_mode == GOW3_CLOCK_SYSTEM ? GOW3_CLOCK_PROJECT : GOW3_CLOCK_SYSTEM;
        apply_clocks();
        break;
    case IT_LANGUAGE:
        g_settings.language = (g_settings.language + (dir < 0 ? GOW3_LANG_COUNT - 1 : 1)) % GOW3_LANG_COUNT;
        break;
    case IT_HEALTH:
        g_settings.infinite_health = step(k_health, COUNT(k_health), g_settings.infinite_health, dir);
        g_cheat_health = (uint8_t)g_settings.infinite_health;
        break;
    case IT_DIAG:
        if (action) save_diagnostic();
        return;
    case IT_CAMREC: {
        if (!action) return;
        char name[128];
        const int n = camera_diag_save(name, sizeof(name));
        if (n > 0)
            snprintf(s_status, sizeof(s_status), L("Gravado: diagnostico/%s (%d quadros)", "Saved: diagnostico/%s (%d frames)",
                                                   "Guardado: diagnostico/%s (%d cuadros)"), strrchr(name, '/') + 1, n);
        else
            snprintf(s_status, sizeof(s_status), "%s", n ? L("Não foi possível gravar a câmera", "Could not save the camera", "No se pudo guardar la cámara")
                                                         : L("Câmera: nada gravado ainda", "Camera: nothing recorded yet", "Cámara: nada grabado todavía"));
        log_text(s_status);
        return;
    }
    case IT_RESET_ALL: {
        if (!action) return;
        const int language = g_settings.language; /* a reset should not change the language under the player */
        gow3_settings_defaults(&g_settings);
        g_settings.language = language;
        apply_all();
        snprintf(s_status, sizeof(s_status), "%s", L("Tudo no padrão.", "Everything is at its default.", "Todo en su valor por defecto."));
        break;
    }
    default: return;
    }
    s_dirty = 1;
}

/* held directions repeat after 0.4 s, every 0.12 s */
uint64_t ui_repeat(uint64_t down, uint64_t held, uint64_t now, uint64_t *bits, uint64_t *next) {
    const uint64_t dirs = UI_BTN_UP | UI_BTN_DOWN | UI_BTN_LEFT | UI_BTN_RIGHT;
    if (down & dirs) {
        *bits = down & dirs;
        *next = now + 400000000ull;
    } else if (*bits && (held & *bits) && now >= *next) {
        down |= held & *bits;
        *next = now + 120000000ull;
    } else if (!(held & *bits)) {
        *bits = 0;
    }
    return down;
}

void ui_options_open(int live) {
    s_live = live;
    s_tab = s_focus = s_dirty = 0;
    s_status[0] = 0;
}
int ui_options_press(uint64_t press) {
    int items[TAB_ITEMS];
    const int n = tab_items(s_tab, items);
    if (press & (HidNpadButton_L | HidNpadButton_ZL)) s_tab = (s_tab + TAB_COUNT - 1) % TAB_COUNT, s_focus = 0, s_status[0] = 0;
    else if (press & (HidNpadButton_R | HidNpadButton_ZR)) s_tab = (s_tab + 1) % TAB_COUNT, s_focus = 0, s_status[0] = 0;
    else if (press & UI_BTN_UP) s_focus = (s_focus + n - 1) % n, s_status[0] = 0;
    else if (press & UI_BTN_DOWN) s_focus = (s_focus + 1) % n, s_status[0] = 0;
    else if (press & UI_BTN_LEFT) change(items[s_focus], -1, 0);
    else if (press & UI_BTN_RIGHT) change(items[s_focus], 1, 0);
    else if (press & HidNpadButton_A) change(items[s_focus], 1, 1);
    else return 0;
    return 1;
}
void ui_options_close(void) {
    if (s_dirty) gow3_settings_save();
    log_text(s_dirty ? "fechado (configuracoes gravadas)" : "fechado");
    s_dirty = 0;
}

static void open_menu(void) {
    if (ui_choice_is_open()) return; /* the save list has the input */
    if (!ui_kit_init()) {
        log_text("fontes indisponiveis: menu nao aberto");
        return;
    }
    mutexLock(&s_lock);
    if (s_lines_at_start < 0) s_lines_at_start = g_settings.lines, s_buttons_at_start = g_settings.switch_buttons;
    ui_options_open(1);
    s_repeat_bits = 0;
    s_open_ns = armTicksToNs(armGetSystemTick());
    camera_diag_freeze(1); /* what led to the menu stays for its Camera item */
    hle_pad_ui_take(NULL);
    hle_pad_ui_focus(1);
    render();
    s_active = 1;
    mutexUnlock(&s_lock);
    log_text("aberto");
}

static void close_menu(void) {
    mutexLock(&s_lock);
    s_active = 0;
    mutexUnlock(&s_lock);
    camera_diag_freeze(0);
    hle_pad_ui_focus(0);
    ui_options_close();
}

void ui_settings_request(void) { s_request = 1; }
int ui_settings_active(void) { return s_active; }

void ui_settings_tick(void) {
    if (s_request) {
        s_request = 0;
        if (!s_active) open_menu();
        return;
    }
    if (!s_active) return;
    uint64_t held;
    const uint64_t down = hle_pad_ui_take(&held);
    const uint64_t now = armTicksToNs(armGetSystemTick());
    if (now - s_open_ns < 200000000ull) return; /* the presses that opened it */
    if (down & (HidNpadButton_Plus | HidNpadButton_B)) {
        close_menu();
        return;
    }
    const uint64_t press = ui_repeat(down, held, now, &s_repeat_bits, &s_repeat_ns);
    if (!press) {
        /* the Clock tab shows the rates in use: drawn again every second (a clock manager such as sys-clk applies a
         * change at its own next tick, after the press that asked for it) */
        if (s_tab == TAB_CLOCK && now - s_clock_draw_ns >= 1000000000ull) {
            s_clock_draw_ns = now;
            mutexLock(&s_lock);
            render();
            mutexUnlock(&s_lock);
        }
        return;
    }
    if (press & HidNpadButton_A) {
        int items[TAB_ITEMS];
        tab_items(s_tab, items);
        if (items[s_focus] == IT_DIAG) {
            /* copying the log takes a moment: not with the panel locked (the renderer would wait) */
            save_diagnostic();
            mutexLock(&s_lock);
            render();
            mutexUnlock(&s_lock);
            return;
        }
    }
    mutexLock(&s_lock);
    ui_options_press(press);
    render();
    mutexUnlock(&s_lock);
}

const uint32_t *ui_settings_panel_lock(uint32_t *version) {
    mutexLock(&s_lock);
    if (!s_active) {
        mutexUnlock(&s_lock);
        return NULL;
    }
    *version = s_version;
    return s_panel;
}

void ui_settings_panel_unlock(void) { mutexUnlock(&s_lock); }
