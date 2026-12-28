/* The port's screens drawn on a PC, as .ppm files, with the console's own code (run.sh) */
#include <time.h>
#include "../../../switch/source/ui_start.c"
FILE *g_gow3_log_file;
Gow3Settings g_settings;
volatile uint8_t g_cheat_health, g_gfx_bloom;
uint8_t g_gfx_shadows, g_gfx_motion_blur;
void gow3_log_flush(void) {}
void hle_pad_vibration_stop(void) {}
void hle_pad_ui_focus(int on) { (void)on; }
static uint64_t s_give;
uint64_t hle_pad_ui_take(uint64_t *held) { if (held) *held = 0; const uint64_t v = s_give; s_give = 0; return v; }
void camera_diag_freeze(int on) { (void)on; }
int camera_diag_save(char *n, size_t s) { (void)n; (void)s; return 0; }
void gow3_dk_set_vcache(const char *w, int v) { (void)w; (void)v; }
void nx_clock_set_mhz(int m, unsigned v) { (void)m; (void)v; }
unsigned nx_clock_get_mhz(int m) { (void)m; return 0; }
void nx_clock_set_mode(int m) { (void)m; }
int nx_clock_is_system(void) { return 1; }
int gow3_settings_save(void) { return 1; }
void gow3_settings_defaults(Gow3Settings *s) { (void)s; }
int gow3_lang_system(void) { return GOW3_LANG_EN; }
int gow3_lang(void) { return g_settings.language ? g_settings.language : GOW3_LANG_EN; }
static double ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static void save(const char *name, const uint32_t *px, int w, int h) {
    char path[128];
    snprintf(path, sizeof(path), "%s.ppm", name);
    FILE *f = fopen(path, "wb");
    fprintf(f, "P6 %d %d 255\n", w, h);
    for (int i = 0; i < w * h; i++) fwrite(&px[i], 1, 3, f);
    fclose(f);
}
static uint32_t s_out[SCREEN_W * SCREEN_H];
static void shot(const char *name) {
    UiCanvas out = {s_out, SCREEN_W, SCREEN_H, SCREEN_W};
    s_shown = 1, s_bar_y = -1;
    const double t = ms();
    frame_draw(&out, 0.016f);
    printf("%s: frame %.1f ms\n", name, ms() - t);
    save(name, s_out, SCREEN_W, SCREEN_H);
}
static void panel(const char *name, uint64_t press) {
    uint32_t v;
    s_give = press;
    ui_settings_tick();
    const uint32_t *p = ui_settings_panel_lock(&v);
    save(name, p, UI_PANEL_W, UI_PANEL_H);
}
int main(int argc, char **argv) {
    g_settings = (Gow3Settings){.lines = 1080, .fps_cap = 60, .overlay_fps = 1, .depth_of_field = 1, .bloom = 1, .clock_mode = 1, .vibration = 1,
                                .dynamic_res = 1, .tap_help = 1, .switch_buttons = 1, .language = argc > 1 ? atoi(argv[1]) : 0};
    double t = ms();
    if (!ui_start_open()) return 1;
    printf("open %.0f ms\n", ms() - t);
    UiStartInfo in = {.can_play = 1, .shaders_ready = 1, .build = "GowIIINx2  \xc2\xb7  build 16"};
    t = ms();
    paint(&in);
    printf("page %.1f ms\n", ms() - t);
    shot("main");
    s_page = PAGE_OPTIONS;
    ui_options_open(0);
    paint(&in), shot("options");
    ui_options_press(HidNpadButton_R), ui_options_press(UI_BTN_DOWN), ui_options_press(UI_BTN_DOWN), paint(&in), shot("effects");
    ui_options_press(HidNpadButton_R), paint(&in), shot("game");
    ui_options_press(HidNpadButton_R), paint(&in), shot("system");
    s_page = PAGE_SHADERS, paint(&in), shot("shaders");
    in.can_play = 0, in.shaders_ready = 0, in.can_compile = 1, paint(&in), shot("shaders_bad");
    in.shaders_other = 1, paint(&in), shot("shaders_other"), ui_start_ask_shaders(&in), shot("ask_other");
    in.shaders_other = 0, ui_start_ask_shaders(&in), shot("ask_missing");
    s_page = PAGE_MAIN, s_choice = 2, in.problem = "The game's image (boot-linked.bin) is not in switch/gow3. Copy it from the PC build.", paint(&in), shot("main_bad");
    paint_page("Preparing", "Unpacking the shaders. This happens only once and takes up to a minute.", 0, 0.42, "dksh_pack.bin", "", ""), shot("progress");
    paint_page("Not enough memory", "The game needs 4.5 GB free and only 0.4 GB are.\n\nOpen the Homebrew Menu by holding R while starting an installed game.", 1, -1, NULL, "+", "Exit"), shot("error");
    ui_settings_request(), ui_settings_tick();
    panel("panel", UI_BTN_DOWN);
    panel("panel_game", HidNpadButton_R), panel("panel_game", HidNpadButton_R);
    const char *items[6] = {"Mount Olympus\nTitan difficulty, 14% complete\n23/12/2026 22:10", "The Underworld\nTitan difficulty, 31% complete\n23/12/2026 23:40", "New save", "New save", "New save", "New save"};
    gow3gpu_choice_begin("Load game", items, NULL, 6, 1);
    uint32_t v;
    save("choice", ui_choice_panel_lock(&v), UI_PANEL_W, UI_PANEL_H);
    ui_notice_show("Film left out", "This bonus film is not on the card.\nCopy it from your own game to see it.", 5);
    save("notice", ui_notice_panel_lock(&v), UI_PANEL_W, UI_NOTICE_H);
    return 0;
}
