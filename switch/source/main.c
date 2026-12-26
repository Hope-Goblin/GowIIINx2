#include <switch.h>
#include "four_core.h"
#include "../include/game_file.h"
#include "../include/game_folder.h"
#include "../include/lazy_mem.h"
#include "../include/gow3_settings.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <sys/stat.h>
#include <dirent.h>
#include <unistd.h>
#include "../include/switch_config.h"
#include "../include/gpu.h"
#include "../include/runtime_nx.h"
#include "../include/x64ctx.h"
#include "../include/hle.h"
#include "../include/build_info.h"
#include "../include/ui_start.h"

/* our own screens in Portuguese, English or Spanish (gow3_nx.ini language) */
#define L(pt, en, es) gow3_tr(pt, en, es)
#ifndef GOW3_VERSION
#define GOW3_VERSION "dev" /* switch/Makefile passes APP_VERSION */
#endif

typedef struct {
    uint64_t base, size, init, tls_address, tls_memsz, tls_filesz, tls_module;
} LinkedModuleInfo;

typedef struct {
    uint64_t vaddr, memsz, flags;
} SegmentInfo;

typedef struct {
    uint64_t target, kind;
    int64_t value, addend;
} RelocInfo;


static bool check_file(const char *base, const char *rel, size_t *out_size) {
    char path[512];
    if (rel && strlen(rel) > 0) {
        snprintf(path, sizeof(path), "%s/%s", base, rel);
    } else {
        snprintf(path, sizeof(path), "%s", base);
    }
    FILE *f = fopen(path, "rb");
    if (f) {
        if (out_size) {
            fseek(f, 0, SEEK_END);
            *out_size = (size_t)ftell(f);
        }
        fclose(f);
        return true;
    }
    return false;
}

static bool read_sfo_info(const char *sfo_path, char *out_title_id, size_t tid_len, char *out_ver, size_t ver_len) {
    FILE *f = fopen(sfo_path, "rb");
    if (!f) return false;
    uint8_t header[20];
    if (fread(header, 1, 20, f) != 20) { fclose(f); return false; }
    if (memcmp(header, "\0PSF", 4) != 0) { fclose(f); return false; }

    uint32_t key_table_start = *(uint32_t*)(header + 8);
    uint32_t data_table_start = *(uint32_t*)(header + 12);
    uint32_t entry_count = *(uint32_t*)(header + 16);

    for (uint32_t i = 0; i < entry_count && i < 64; i++) {
        uint8_t entry[16];
        fseek(f, 20 + i * 16, SEEK_SET);
        if (fread(entry, 1, 16, f) != 16) break;
        uint16_t key_off = *(uint16_t*)(entry);
        uint32_t val_len = *(uint32_t*)(entry + 4);
        uint32_t val_off = *(uint32_t*)(entry + 12);

        char key_name[64] = {0};
        fseek(f, key_table_start + key_off, SEEK_SET);
        fread(key_name, 1, sizeof(key_name) - 1, f);

        if (strcmp(key_name, "TITLE_ID") == 0 && out_title_id) {
            fseek(f, data_table_start + val_off, SEEK_SET);
            size_t to_read = (val_len < tid_len - 1) ? val_len : (tid_len - 1);
            fread(out_title_id, 1, to_read, f);
            out_title_id[to_read] = '\0';
        } else if (strcmp(key_name, "APP_VER") == 0 && out_ver) {
            fseek(f, data_table_start + val_off, SEEK_SET);
            size_t to_read = (val_len < ver_len - 1) ? val_len : (ver_len - 1);
            fread(out_ver, 1, to_read, f);
            out_ver[to_read] = '\0';
        }
    }
    fclose(f);
    return true;
}

static HleTlsInfo s_tls_info;
static uint64_t s_fios_module_init;


/* The game's Video Arena (textures and other GPU data), 1.25 GiB stock. When it fills, the
 * engine gives the textures that did not fit its fallback ones: Gaia's skin drawn with three
 * normal maps read as every format and size (log 154, "T# com formatos diferentes"). cuesta4's
 * "Bug Fix - Texture Corruption Fix" (patches/God_of_War_III_Remastered.xml) raises it to
 * 2.25 GiB; the Switch gets 1.75 GiB by default (sdmc:/switch/gow3/video_arena_mb, 1280-2304; log 154
 * left 1.2 GB of heap free),
 * as only the touched part takes memory. The GPU pool the game maps grows by as much. */
#define ARENA_STOCK 0x50000000u
static const uint8_t k_arena_sig[20] = {0x00, 0x00, 0x00, 0x43, 0x00, 0x00, 0x80, 0x3f, 0x00, 0x00, 0x00, 0x50,
                                        0x00, 0x00, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00};
static uint32_t video_arena_bytes(void) {
    static uint32_t s_bytes;
    if (s_bytes) return s_bytes;
    unsigned mb = 1792;
    FILE *f = fopen("sdmc:/switch/gow3/video_arena_mb", "r");
    if (f) {
        unsigned v = 0;
        if (fscanf(f, "%u", &v) == 1) mb = v;
        fclose(f);
    }
    if (mb < 1280) mb = 1280;
    if (mb > 2304) mb = 2304;
    s_bytes = (uint32_t)(mb & ~255u) << 20; /* multiples of 256 MB, like the patches */
    return s_bytes;
}

static void patch_video_arena(uint8_t *image, size_t size, FILE *log_f) {
    const uint32_t bytes = video_arena_bytes();
    uint8_t *at = NULL;
    for (size_t i = 0; i + sizeof(k_arena_sig) <= size; i += 4)
        if (image[i + 3] == 0x43 && !memcmp(image + i, k_arena_sig, sizeof(k_arena_sig))) { at = image + i; break; }
    if (!at) {
        if (log_f) fprintf(log_f, "[PATCH] Video Arena: assinatura nao encontrada, fica 1280 MB\n");
        return;
    }
    memcpy(at + 8, &bytes, 4);
    if (log_f) fprintf(log_f, "[PATCH] Video Arena: %u MB (padrao do jogo 1280 MB) em +0x%zx\n", bytes >> 20, (size_t)(at + 8 - image));
}

static bool load_game_image(const char *boot_path, FILE *log_f, X64Ctx *out_ctx, uint64_t *out_entry) {
    FILE *f = fopen(boot_path, "rb");
    if (!f) {
        if (log_f) fprintf(log_f, "[ERRO] Nao foi possivel abrir %s\n", boot_path);
        return false;
    }
    char magic[8];
    if (fread(magic, 1, 8, f) != 8 || memcmp(magic, "G3PROBE5", 8) != 0) {
        if (log_f) fprintf(log_f, "[ERRO] Assinatura invalida de boot-linked.bin\n");
        fclose(f);
        return false;
    }
    uint64_t size, entry, ns, nr, ni, flags;
    fread(&size, 8, 1, f);
    fread(&entry, 8, 1, f);
    fread(&ns, 8, 1, f);
    fread(&nr, 8, 1, f);
    fread(&ni, 8, 1, f);
    fread(&flags, 8, 1, f);

    uint64_t procparam;
    fread(&procparam, 8, 1, f);
    uint64_t main_tls[4];
    fread(main_tls, 8, 4, f);
    uint64_t module_count;
    fread(&module_count, 8, 1, f);

    LinkedModuleInfo modules[8];
    for (uint64_t i = 0; i < module_count && i < 8; i++) {
        fread(&modules[i], sizeof(LinkedModuleInfo), 1, f);
    }

    uint64_t binding_count;
    fread(&binding_count, 8, 1, f);
    uint64_t *bound_addrs = calloc(ni > 0 ? ni : 1, sizeof(uint64_t));
    for (uint64_t i = 0; i < binding_count; i++) {
        uint64_t b[3];
        fread(b, 8, 3, f);
        if (bound_addrs && b[0] < ni) {
            bound_addrs[b[0]] = b[1]; /* b[0]=import index, b[1]=vaddr in linked module */
        }
    }

    SegmentInfo *segments = calloc(ns, sizeof(SegmentInfo));
    fread(segments, sizeof(SegmentInfo), ns, f);

    char (*import_names)[128] = calloc(ni > 0 ? ni : 1, 128);
    fread(import_names, 128, ni, f);

    RelocInfo *relocs = calloc(nr, sizeof(RelocInfo));
    fread(relocs, sizeof(RelocInfo), nr, f);

    /* Allocate memory for game image (64KB aligned) */
    size_t alloc_sz = (size + 0xFFFF) & ~0xFFFF;
    uint8_t *image = (uint8_t*)memalign(0x10000, alloc_sz);
    if (!image) {
        if (log_f) fprintf(log_f, "[ERRO] Falha ao alocar %zu bytes para imagem\n", alloc_sz);
        if (bound_addrs) free(bound_addrs);
        if (import_names) free(import_names);
        free(segments); free(relocs); fclose(f);
        return false;
    }
    memset(image, 0, alloc_sz);
    if (fread(image, 1, size, f) != size) {
        if (log_f) fprintf(log_f, "[ERRO] Leitura truncada da imagem\n");
        if (bound_addrs) free(bound_addrs);
        if (import_names) free(import_names);
        free(image); free(segments); free(relocs); fclose(f);
        return false;
    }
    fclose(f);

    /* Host stack canary and dummy data buffer for unresolved data imports */
    static uint64_t g_host_stack_chk_guard = 0x595e9fbd94fda766ULL;
    static uint64_t g_dummy_data[8] = { 0x595e9fbd94fda766ULL, 0, 0, 0, 0, 0, 0, 0 };

    /* Apply Relocations */
    uint64_t resolved_bindings = 0;
    for (uint64_t i = 0; i < nr; i++) {
        uint64_t tgt = relocs[i].target;
        if (tgt + 8 <= alloc_sz) {
            if (relocs[i].kind == 0) {
                *(uint64_t*)(image + tgt) = (uint64_t)(image + relocs[i].value + relocs[i].addend);
            } else if ((relocs[i].kind == 1 || relocs[i].kind == 2) && (uint64_t)relocs[i].value < ni) {
                uint64_t exp_vaddr = bound_addrs ? bound_addrs[relocs[i].value] : 0;
                if (relocs[i].kind == 1) {
                    /* All function imports (bound or unbound) route to HLE stub 0x70000000 + import_idx */
                    *(uint64_t*)(image + tgt) = 0x70000000ULL + relocs[i].value;
                    resolved_bindings++;
                } else if (exp_vaddr != 0) {
                    *(uint64_t*)(image + tgt) = (uint64_t)(image + exp_vaddr + relocs[i].addend);
                    resolved_bindings++;
                } else if (relocs[i].kind == 2) {
                    /* Data symbol (e.g. __stack_chk_guard) */
                    if (import_names && strstr(import_names[relocs[i].value], "f7uOxY9mM1U") != NULL) {
                        *(uint64_t*)(image + tgt) = (uint64_t)&g_host_stack_chk_guard;
                    } else {
                        *(uint64_t*)(image + tgt) = (uint64_t)&g_dummy_data[0];
                    }
                    resolved_bindings++;
                }
            }
        }
    }
    patch_video_arena(image, size, log_f);

    /* FIOS2 calls run the game's own libSceFios2 module (recompiled), bound by the linker */
    for (uint64_t i = 0; i < ni && i < X64_MAX_IMPORTS; i++) {
        if (bound_addrs && bound_addrs[i] && strstr(import_names[i], "#libSceFios2"))
            g_import_redirect[i] = bound_addrs[i];
    }
    s_fios_module_init = module_count > 1 ? modules[1].init : 0;

    /* Imports handled by NID-based HLE modules (threads, ...) */
    hle_registry_init((const char (*)[128])import_names, ni);
    s_tls_info.main_tls_image = main_tls[0];
    s_tls_info.main_tls_filesz = main_tls[1];
    s_tls_info.main_tls_memsz = main_tls[2];
    s_tls_info.main_tls_align = main_tls[3];
    for (uint64_t m = 0; m < module_count && m < 8; m++) {
        uint64_t id = modules[m].tls_module;
        if (id < 8) {
            s_tls_info.module_tls[id].image = modules[m].tls_address;
            s_tls_info.module_tls[id].filesz = modules[m].tls_filesz;
            s_tls_info.module_tls[id].memsz = modules[m].tls_memsz;
        }
    }
    if (bound_addrs) free(bound_addrs);
    if (import_names) free(import_names);

    free(segments);
    free(relocs);

    /* Engine globals (heaps, pools, descriptors) are set up by the game itself: its global
     * constructors run from .init (0x20) and its memory init from x64_run_memory_init(). */

    /* Allocate 8MB guest stack */
    size_t stack_sz = 8 * 1024 * 1024;
    void *stack = memalign(0x1000, stack_sz);
    x64_ctx_init(out_ctx, (uintptr_t)image, stack, stack_sz);
    *out_entry = entry;

    if (log_f) {
        fprintf(log_f, "[INFO] Imagem carregada: base=%p, tamanho=%zu MB, entry=0x%llx, relocs=%llu, modulos=%llu\n",
                image, alloc_sz / (1024*1024), (unsigned long long)entry, (unsigned long long)nr, (unsigned long long)module_count);
        for (uint64_t m = 0; m < module_count; m++) {
            fprintf(log_f, "  Modulo %llu: base=0x%llx, size=0x%llx, init=0x%llx\n",
                    (unsigned long long)m, (unsigned long long)modules[m].base,
                    (unsigned long long)modules[m].size, (unsigned long long)modules[m].init);
        }
        fflush(log_f);
    }
    return true;
}

/* The game's video arena (base at +0x14b92e8, size at +0x3cd918, both u64), for the renderer:
 * pointers inside it are stored arena-relative, the others as 32-bit self-relative offsets
 * (FUN_000dbaa0) that our far-apart regions overflow (log 162: the Styx water) */
static uintptr_t s_guest_image_base;
uint64_t gow3_video_arena(uint64_t *size) {
    if (!s_guest_image_base) { *size = 0; return 0; }
    *size = *(volatile uint64_t *)(s_guest_image_base + 0x3cd918ULL);
    return *(volatile uint64_t *)(s_guest_image_base + 0x14b92e8ULL);
}
/* the guest image, for readers of the engine's globals (hle_gnm.c, A269); 0 before it loads */
uintptr_t gow3_image_base(void) { return s_guest_image_base; }

/* --- [Y] pre-compilar (A204): the community tool's pre-loading run on the console itself ------------------------- */
#define RECIPES_PATH "sdmc:/switch/gow3/recipes-hash2-aes.bin"
#define PRECOMPILE_PROGRAMS 0 /* 0: the whole game (A205; A204 tested the first 2000) */
size_t gow3_heap_free_mb(void);
void gow3_rp_enable(int on); /* precomp/alloc_wrap.cpp (A210) */
void gow3_rp_thread_done(void);
int gow3_precompilar(const char *wads, const char *recipes, const char *out, int max, void (*say)(const char *),
                     int (*progress)(int done, int total),
                     int (*keepalive)(const char *what, int done, int total)); /* tools/aot/aot_main.cpp (GOW3_AOT_CONSOLE) */
static u64 s_pre_t0, s_pre_rate_t0;
/* A300: the [Y] at the game's CPU rate (gow3_nx.ini, 1785 MHz by default). The clocks were set only by the game's
 * watchdog, which starts after this menu: the pre-compilation, all CPU, ran at the system's 1020 MHz (91070 programs,
 * over an hour, 2026-12-08). clocks_nx.c sets them up here and the progress callbacks set them again every 3 s (the
 * system resets them, e.g. on a performance mode change); sdmc:/switch/gow3/clock_off leaves them alone */
void nx_clock_tick(char *line, size_t size); /* clocks_nx.c */
unsigned nx_clock_get_mhz(int m);
void nx_clock_set_mode(int mode);
int nx_clock_is_system(void);
static u64 s_pre_clock_at;
/* tools/aot/aot_main.cpp asks it before the blocks (A300): the SD card's free bytes, -1 unknown */
long long gow3_sd_free_bytes(void) {
    FsFileSystem *fs = fsdevGetDeviceFileSystem("sdmc");
    s64 free_bytes = 0;
    return fs && R_SUCCEEDED(fsFsGetFreeSpace(fs, "/", &free_bytes)) ? (long long)free_bytes : -1;
}
static void precompile_clock(void) {
    if (s_pre_clock_at && armTicksToNs(armGetSystemTick() - s_pre_clock_at) < 3000000000ULL) return;
    s_pre_clock_at = armGetSystemTick();
    nx_clock_tick(NULL, 0);
}
static int s_pre_rate_first = -1;
static char s_pre_said[256];
static double s_pre_share;
static const char *pre_title(void) { return L("Compilando", "Compiling", "Compilando"); }
static void precompile_draw(const char *detail, int now) {
    ui_start_progress(pre_title(), s_pre_said, s_pre_share, detail, "+", L("Parar (depois continua daqui)", "Stop (it goes on from here later)",
                                                                          "Detener (luego sigue desde aquí)"), now);
}
static void precompile_say(const char *msg) {
    snprintf(s_pre_said, sizeof(s_pre_said), "%s", msg);
    if (g_gow3_log_file) { fprintf(g_gow3_log_file, "[PRECOMPILAR] %s\n", msg); gow3_log_flush(); }
    precompile_draw(NULL, 1);
}
/* 0: the player or the system wants it stopped */
static int precompile_goes_on(void) {
    if (!appletMainLoop()) return 0;
    if (ui_start_pressed() & HidNpadButton_Plus) {
        precompile_say(L("Parado.", "Stopped.", "Detenido."));
        return 0;
    }
    precompile_clock();
    return 1;
}
static int precompile_progress(int done, int total) {
    /* done < 0: WADs scanned (-done of total); else programs tried of total. Called for every program */
    if (!precompile_goes_on()) return 0;
    char detail[160];
    if (done < 0) {
        s_pre_share = total ? (double)-done / total : 0;
        snprintf(detail, sizeof(detail), L("Lendo o jogo: %d de %d", "Reading the game: %d of %d", "Leyendo el juego: %d de %d"), -done, total);
    } else {
        /* the rate of this session's programs (a resumed run starts past the blocks done) */
        if (s_pre_rate_first < 0) s_pre_rate_first = done, s_pre_rate_t0 = armGetSystemTick();
        const double run = (double)armTicksToNs(armGetSystemTick() - s_pre_rate_t0) / 1e9;
        const double rate = done > s_pre_rate_first ? run / (done - s_pre_rate_first) : 0;
        s_pre_share = total ? (double)done / total : 0;
        snprintf(detail, sizeof(detail), L("%d de %d programas, faltam cerca de %.0f min", "%d of %d programs, about %.0f min left",
                                           "%d de %d programas, faltan unos %.0f min"), done, total, rate * (total - done) / 60);
        if (g_gow3_log_file && done % 100 == 0) {
            fprintf(g_gow3_log_file, "[PRECOMPILAR] %d de %d, %.2f s cada, heap %u MB\n", done, total, rate, (unsigned)gow3_heap_free_mb());
            gow3_log_flush();
        }
    }
    precompile_draw(detail, 0);
    return 1;
}
/* the long steps without programs (the recipes, writing the list, joining): the screen and the system kept alive */
static int precompile_keepalive(const char *what, int done, int total) {
    if (!precompile_goes_on()) return 0;
    char detail[160];
    snprintf(detail, sizeof(detail), "%s: %d / %d", what, done, total);
    s_pre_share = total ? (double)done / total : 0;
    precompile_draw(detail, 0);
    return 1;
}

/* true: the run ended well and the game starts next, in this process (A214: a restart through the loader met the first
 * copy's threads and mappings and died). can_start: the game's image is there. */
static bool precompile_menu(const char *found_path, bool can_start) {
    if (!found_path) {
        ui_start_message(pre_title(), L("Os arquivos do jogo não foram encontrados.", "The game's files were not found.", "No se encontraron los archivos del juego."),
                         1, "B", L("Voltar", "Back", "Volver"), HidNpadButton_B, 0);
        return false;
    }
    char wads[512];
    snprintf(wads, sizeof(wads), "%s/EXEC/WAD/PS4_LE", found_path);
    precompile_clock();
    /* A305: no sleep while it runs (an hour with no button pressed); the screen may still dim. Back on at the end */
    const Result sleep_rc = appletSetAutoSleepDisabled(true);
    s_pre_share = 0;
    precompile_say(L("Deixe o console na tomada. Ele não vai dormir até terminar.", "Keep the console plugged in. It will not sleep until this ends.",
                     "Deja la consola enchufada. No entrará en reposo hasta terminar."));
    s_pre_t0 = armGetSystemTick();
    const size_t heap_before = gow3_heap_free_mb();
    /* per-thread heaps while it runs (A210: newlib's malloc has one lock; precomp/alloc_wrap.cpp) */
    gow3_rp_enable(1);
    const int rc = gow3_precompilar(wads, RECIPES_PATH, "sdmc:/switch/gow3/precompilado", PRECOMPILE_PROGRAMS, precompile_say, precompile_progress,
                                    precompile_keepalive);
    gow3_rp_enable(0);
    gow3_rp_thread_done(); /* this thread's cached memory back to the heap (A216) */
    if (R_SUCCEEDED(sleep_rc)) appletSetAutoSleepDisabled(false);
    if (g_gow3_log_file) {
        fprintf(g_gow3_log_file, "[PRECOMPILAR] fim: %d em %.0f s; heap livre: %u MB antes, %u MB depois\n", rc,
                (double)armTicksToNs(armGetSystemTick() - s_pre_t0) / 1e9, (unsigned)heap_before, (unsigned)gow3_heap_free_mb());
        gow3_log_flush();
    }
    if (rc == 0 && can_start)
        return !(ui_start_message(L("Pronto", "Done", "Listo"), L("O jogo abre em 5 segundos.", "The game starts in 5 seconds.", "El juego abre en 5 segundos."), 0, "+",
                                  L("Sair", "Exit", "Salir"), HidNpadButton_Plus, 5));
    ui_start_message(rc ? L("Não terminou", "Not finished", "No terminó") : L("Pronto", "Done", "Listo"), s_pre_said, rc != 0, "A", L("Sair", "Exit", "Salir"), ~0ull, 0);
    return false;
}

#ifdef GOW3_SW2
void gow3_boot_mark(const char *step); /* crash_handler.c */
#define BOOT_MARK(step) gow3_boot_mark(step)
#define WINDOW_W 1920 /* the console's screen and the dock's output */
#define WINDOW_H 1080
#else
#define BOOT_MARK(step) ((void)0)
#define WINDOW_W 1280
#define WINDOW_H 720
#endif

int main(int argc, char* argv[]) {
    (void)argc, (void)argv;
    BOOT_MARK("main");
    /* the process's cores, and the forwarder's four-core NPDM (A181), before any thread is made */
    four_core_init();

    SwitchConfig config = {
        .render_width  = SWITCH_RENDER_540P_WIDTH,
        .render_height = SWITCH_RENDER_540P_HEIGHT,
        .target_fps    = 30,
        .enable_boost  = true,
        .show_overlay  = true,
    };

    /* address space for the game's direct memory on demand, before any thread takes stack space */
    lazy_mem_set_pool_size((size_t)0x59200000 + (video_arena_bytes() - ARENA_STOCK));
    lazy_mem_init(1600u << 20);

    /* The kernel places the process's main stack at random in the stack region; now and then
     * it splits the region so that no span holds the game's GPU pool nor its engine arena, which
     * then come out of the heap and leave it nearly empty (log 108: black screen, no sound).
     * Only a new process changes it: loading the NRO again through the homebrew loader keeps the
     * process, its stack and the mappings (log 109: the reloaded NRO crashed in tmemCreate). */
    const bool bad_layout = !lazy_mem_pool_fits();

    if (!nx_runtime_init(&config)) {
        return 1;
    }

    /* Open diagnostic engine log */
#ifdef GOW3_SW2
    {
        void gow3_run_mode_begin(void); /* x64ctx.c */
        gow3_run_mode_begin();
    }
#endif
    FILE *log_f = fopen("sdmc:/switch/gow3/gow3.log", "w");
    if (!log_f) {
        log_f = fopen("gow3.log", "w");
    }
    if (log_f) {
        /* 256 KB buffer: the log reaches the SD card when the watchdog flushes it (log 214) */
        static char log_buf[256 * 1024];
        setvbuf(log_f, log_buf, _IOFBF, sizeof(log_buf));
        /* writes go to a memory ring, a writer thread takes them to the SD card (log_ring.c) */
        extern FILE *gow3_log_ring_open(FILE *real);
        log_f = gow3_log_ring_open(log_f);
        g_gow3_log_file = log_f;
        /* Mesa and nouveau report GPU errors on stderr */
        freopen("sdmc:/switch/gow3/stderr.log", "w", stderr);
        setvbuf(stderr, NULL, _IONBF, 0);
        fprintf(log_f, "=== " GOW3_PORT_NAME " " GOW3_VERSION ", " GOW3_BUILD_NAME " ===\n");
        gow3_log_flush();
    }
    lazy_mem_report_init();
    /* the player's settings (gow3_nx.ini, the in-game menu; A215): before the renderer, the clocks and the pad */
    gow3_settings_load();
    const bool screen = ui_start_open(); /* false: no start screen, the game opens at once */
    if (!screen && log_f) fprintf(log_f, "[LAUNCHER] tela inicial indisponivel\n");
    {
        FILE *flag = fopen("sdmc:/switch/gow3/mem_stack_region", "r");
        lazy_mem_set_force_code(!flag);
        if (flag) fclose(flag);
        FILE *no_near = fopen("sdmc:/switch/gow3/mem_no_near", "r");
        lazy_mem_set_near(!no_near);
        if (no_near) fclose(no_near);
        if (log_f) fprintf(log_f, "[MEM] regiao proxima da arena: %s\n", no_near ? "desligada (mem_no_near)" : "ligada");
        if (log_f) fprintf(log_f, "[MEM] reservas grandes (pool da GPU, arena): %s\n",
                           flag ? "onde couberem primeiro (mem_stack_region)" : "sempre na regiao ASLR, como memoria de codigo");
    }
    /* A302: the bad layout comes from the kernel's draw for this process; only a new process draws again. Started by the
     * HOME menu's forwarder, the program restarts itself (appletRestartProgram: the forwarder loads this NRO again in a
     * new process; SwitchWakerHD's reload). Under a title takeover a restart would open that other game: closed by hand.
     * sdmc:/switch/gow3/relayout_count stops it after 5 bad draws in a row (a layout that never fits) */
    {
        const char *count_path = "sdmc:/switch/gow3/relayout_count";
        int tries = 0;
        FILE *cf = fopen(count_path, "r");
        if (cf) {
            if (fscanf(cf, "%d", &tries) != 1) tries = 0;
            fclose(cf);
        }
        if (!bad_layout && tries) remove(count_path);
        if (bad_layout) {
            const bool can_restart = four_core_is_forwarder() && appletGetAppletType() == AppletType_Application && tries < 5;
            if (log_f) {
                fprintf(log_f, "[MEM] layout sem lugar para o pool nem para a arena: o jogo nao inicia neste processo%s (tentativa %d)\n",
                        can_restart ? ", reabrindo sozinho" : ", feche e abra de novo", tries + 1);
                fclose(log_f);
                g_gow3_log_file = NULL;
            }
            const char *title = L("Abra de novo", "Open it again", "Ábrelo de nuevo");
            const char *why = L("O sistema arrumou a memória de um jeito em que o jogo não cabe. Acontece de vez em quando, ao acaso.",
                                "The system laid out the memory in a way the game does not fit in. It happens now and then, at random.",
                                "El sistema ordenó la memoria de una forma en la que el juego no cabe. Pasa de vez en cuando, al azar.");
            char text[512];
            bool cancelled = false;
            if (can_restart) {
                snprintf(text, sizeof(text), "%s\n\n%s", why, L("Reabrindo sozinho em 2 segundos.", "Reopening by itself in 2 seconds.", "Reabriendo solo en 2 segundos."));
                cancelled = ui_start_message(title, text, 1, "+", L("Sair", "Exit", "Salir"), HidNpadButton_Plus, 2) != 0;
                if (!cancelled) {
                    if ((cf = fopen(count_path, "w"))) {
                        fprintf(cf, "%d\n", tries + 1);
                        fclose(cf);
                    }
                    static const char arg[] = "gow3 relayout";
                    appletRestartProgram(arg, sizeof arg); /* on success the system ends this process */
                }
            }
            if (!cancelled) {
                snprintf(text, sizeof(text), "%s\n\n%s", why, L("Feche o jogo pelo menu HOME e abra de novo.", "Close the game from the HOME menu and open it again.",
                                                                "Cierra el juego desde el menú HOME y ábrelo de nuevo."));
                ui_start_message(title, text, 1, "+", L("Sair", "Exit", "Salir"), HidNpadButton_Plus, 0);
            }
            ui_start_close(1);
            return 0;
        }
    }
    lazy_mem_selftest();
    BOOT_MARK("log open, settings read");
    { extern void gow3_tlb_teste(void); gow3_tlb_teste(); } /* A325: medida do TLB com sdmc:/switch/gow3/tlb_teste (tlb_teste.c) */

    /* Candidate search paths for the game dump */
    const char *candidates[] = {
        "sdmc:/switch/gow3/game",
        "sdmc:/switch/gow3/game/CUSA01623",
        "sdmc:/switch/gow3/CUSA01623",
        "sdmc:/switch/gow3",
        "game",
        "game/CUSA01623",
        "romfs:/game",
        NULL
    };

    const char *found_path = NULL;
    size_t eboot_sz = 0;
#ifdef GOW3_SW2
    static char game_folder[512];
    if (gow3_find_game("sdmc:", game_folder, sizeof(game_folder))) found_path = game_folder;
#endif
    for (int i = 0; !found_path && candidates[i] != NULL; i++) {
        if (check_file(candidates[i], "eboot.bin", &eboot_sz)) {
            found_path = candidates[i];
            break;
        }
    }

    size_t libc_sz = 0, fios_sz = 0, sfo_sz = 0, boot_linked_sz = 0, dep_sz = 0;
    bool has_libc = false, has_fios = false, has_sfo = false, has_dep = false;
    char title_id[32] = "Desconhecido";
    char app_ver[16] = "0.00";

    if (found_path) {
        strncpy(g_game_base_path, found_path, sizeof(g_game_base_path) - 1);
        g_game_base_path[sizeof(g_game_base_path) - 1] = '\0';
        has_libc = check_file(found_path, "sce_module/libc.prx", &libc_sz);
        has_fios = check_file(found_path, "sce_module/libSceFios2.prx", &fios_sz);
        has_sfo  = check_file(found_path, "sce_sys/param.sfo", &sfo_sz);
        has_dep  = check_file(found_path, "EXEC/WAD/PS4_LE/DEPENDENCYGRAPH.IFF", &dep_sz);
        if (has_sfo) {
            char sfo_file[512];
            snprintf(sfo_file, sizeof(sfo_file), "%s/sce_sys/param.sfo", found_path);
            read_sfo_info(sfo_file, title_id, sizeof(title_id), app_ver, sizeof(app_ver));
        }
    }
    if (!has_dep) {
        has_dep = check_file("sdmc:/switch/gow3", "EXEC/WAD/PS4_LE/DEPENDENCYGRAPH.IFF", &dep_sz);
    }

    /* Check boot-linked.bin in switch/gow3/ or found_path */
    char boot_linked_path[512] = "";
    bool has_boot_linked = false;
    if (check_file("sdmc:/switch/gow3", "boot-linked.bin", &boot_linked_sz)) {
        snprintf(boot_linked_path, sizeof(boot_linked_path), "sdmc:/switch/gow3/boot-linked.bin");
        has_boot_linked = true;
    } else if (found_path && check_file(found_path, "boot-linked.bin", &boot_linked_sz)) {
        snprintf(boot_linked_path, sizeof(boot_linked_path), "%s/boot-linked.bin", found_path);
        has_boot_linked = true;
    }

    /* Process Memory Information */
    u64 total_mem = 0, used_mem = 0;
    svcGetInfo(&total_mem, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0);
    svcGetInfo(&used_mem, InfoType_UsedMemorySize, CUR_PROCESS_HANDLE, 0);
    bool is_app = (appletGetAppletType() == AppletType_Application);
    if (log_f) {
        fprintf(log_f, "[INFO] DEPENDENCYGRAPH.IFF: %s (%.1f KB)\n", has_dep ? "ENCONTRADO" : "FALLBACK SEGURO", (double)dep_sz / 1024.0);
        fflush(log_f);
    }

#ifdef GOW3_SW2
    {
        /* 3.5 GB of the game's own reservations plus the renderer's. Started from the album, or over a small game, the
         * loader's heap is less: said here, before the game runs into it */
        const u64 heap = heapGetTotalSize();
        char mark[96];
        snprintf(mark, sizeof(mark), "heap %llu MB, %llu MB free, cores 0x%llx", (unsigned long long)(heap >> 20),
                 (unsigned long long)(heapGetFreeSize() >> 20), (unsigned long long)four_core_mask());
        BOOT_MARK(mark);
        if (heapGetFreeSize() < (4608ULL << 20)) {
            char text[512];
            snprintf(text, sizeof(text), L("O jogo precisa de 4,5 GB livres e só há %.1f GB.\n\nAbra o Homebrew Menu segurando R ao iniciar um jogo instalado.",
                                           "The game needs 4.5 GB free and there are only %.1f GB.\n\nOpen the Homebrew Menu by holding R while starting an installed game.",
                                           "El juego necesita 4,5 GB libres y solo hay %.1f GB.\n\nAbre el Homebrew Menu manteniendo R al iniciar un juego instalado."),
                     (double)(heapGetFreeSize() >> 20) / 1024.0);
            ui_start_message(L("Memória insuficiente", "Not enough memory", "Memoria insuficiente"), text, 1, "+", L("Sair", "Exit", "Salir"), HidNpadButton_Plus, 0);
            ui_start_close(1);
            return 0;
        }
    }
#endif
    (void)eboot_sz;
    if (log_f)
        fprintf(log_f, "[INFO] jogo em %s (%s v%s); boot-linked.bin %.1f MB; libc %d, Fios2 %d, param.sfo %d; memoria %llu de %llu MB; %s\n",
                found_path ? found_path : "(nao encontrado)", title_id, app_ver, (double)boot_linked_sz / (1024.0 * 1024.0), has_libc, has_fios, has_sfo,
                (unsigned long long)((total_mem - used_mem) >> 20), (unsigned long long)(total_mem >> 20), is_app ? "aplicativo" : "applet");
    precompile_clock(); /* Switch 1: the clocks of the Clock tab from here on */

    BOOT_MARK("start screen");
    const char *problem = NULL, *game_problem = NULL; /* game_problem: the game file (Switch 2) */
    if (!found_path)
#ifdef GOW3_SW2
        problem = L("Copie o seu jogo (a pasta CUSA) para gow3-game no cartão.", "Copy your game (the CUSA folder) into gow3-game on the card.",
                    "Copia tu juego (la carpeta CUSA) en gow3-game en la tarjeta.");
#else
        problem = L("Os arquivos do jogo não estão em switch/gow3/game no cartão.", "The game's files are not in switch/gow3/game on the card.",
                    "Los archivos del juego no están en switch/gow3/game en la tarjeta.");
#endif
    else if (!has_boot_linked)
        problem = L("Falta boot-linked.bin em switch/gow3. Ele é gerado no PC, a partir do seu jogo.", "boot-linked.bin is missing from switch/gow3. The PC build makes it from your game.",
                    "Falta boot-linked.bin en switch/gow3. Se genera en el PC, a partir de tu juego.");
#ifdef GOW3_SW2
    else { /* as game.bin the Homebrew Menu does not show it as a program of its own */
        const char *game_file = "sdmc:/switch/gow3/game.bin";
        struct stat game_st;
        problem = game_problem = gow3_game_file_load(stat(game_file, &game_st) == 0 ? game_file : "sdmc:/switch/gow3/game.nro");
    }
#else
    else if (!is_app)
        problem = L("Pouca memória: abra pelo atalho do Sphaira ou segure R ao abrir um jogo.", "Little memory: open it from the Sphaira shortcut, or hold R while opening a game.",
                    "Poca memoria: ábrelo desde el acceso de Sphaira o mantén R al abrir un juego.");
#endif
    size_t unused = 0;
    extern int gow3_dk_shader_set_matches(void); /* gow3_render_dk.cpp */
    const bool shader_set = check_file("sdmc:/switch/gow3", "tcache_aot.bin", &unused) && check_file("sdmc:/switch/gow3", "tcache_aot.idx", &unused) &&
                            check_file("sdmc:/switch/gow3", "dksh_pack.bin", &unused) && check_file("sdmc:/switch/gow3", "dksh_pack.idx", &unused);
    const bool shader_set_ours = shader_set && gow3_dk_shader_set_matches();
    if (shader_set && !shader_set_ours && log_f) fprintf(log_f, "[SHADERS] the set on the card is from another version of the port: make it again (Shaders, Y)\n");
    UiStartInfo info = {
        .can_play = found_path && has_boot_linked && !game_problem,
        .problem = problem,
        .shaders_ready = shader_set_ours,
        .shaders_other = shader_set && !shader_set_ours,
        .can_compile = check_file(RECIPES_PATH, "", &unused),
        .build = GOW3_PORT_NAME "  \xc2\xb7  " GOW3_BUILD_NAME,
    };
    bool start_engine = !screen && info.can_play;
    if (screen) {
        int choice;
        for (;;) {
            choice = ui_start_run(&info);
#ifdef GOW3_SW2
            if (choice == UI_START_UPDATE) {
                if (!gow3_update(argc > 0 ? argv[0] : NULL)) continue;
                choice = UI_START_EXIT;
            }
#endif
            /* the set is missing or another version's, and can be made here: asked before the game opens without it */
            if (choice == UI_START_PLAY && !info.shaders_ready && info.can_compile) {
                choice = ui_start_ask_shaders(&info);
                if (choice == UI_START_EXIT && appletMainLoop()) continue; /* B: the start screen again */
            }
            break;
        }
        start_engine = choice == UI_START_PLAY || (choice == UI_START_COMPILE && precompile_menu(found_path, info.can_play));
    }

    if (start_engine && info.can_play) {
#ifdef GOW3_SW2
        void gow3_run_mode_started(void); /* x64ctx.c */
        gow3_run_mode_started();
        void gow3_modules_start(void); /* modules_pack.c: while the game's image loads */
        gow3_modules_start();
#endif
        ui_start_progress(L("Carregando", "Loading", "Cargando"), L("Aperte + e - juntos durante o jogo para abrir as opções.", "Press + and - together during the game for the options.",
                                                                    "Pulsa + y - juntos durante el juego para abrir las opciones."), -1, NULL, "", "", 1);

        X64Ctx ctx;
        uint64_t entry_point = 0;

        BOOT_MARK("loading boot-linked.bin");
        if (load_game_image(boot_linked_path, log_f, &ctx, &entry_point)) {
            BOOT_MARK("game image loaded; opening the GPU");
            g_gow3_log_file = log_f;
            s_guest_image_base = ctx.image_base;
#ifdef GOW3_SW2
            ctx.dispatch_table = g_game_file->table;
            ctx.dispatch_count = *g_game_file->count;
#else
            ctx.dispatch_table = g_x64_dispatch_table;
            ctx.dispatch_count = g_x64_dispatch_count;
#endif
#ifdef GOW3_SW2
            x64_direct_init(ctx.dispatch_table, ctx.dispatch_count);
            if (log_f) fprintf(log_f, "[MODO] %s\n", gow3_run_mode() & 2 ? "seguro: extras desligados" : "normal");
            {
                char mark[32];
                snprintf(mark, sizeof(mark), "mode %d", gow3_run_mode());
                BOOT_MARK(mark);
            }
#endif

            if (log_f) fprintf(log_f, "[LAUNCHER] imagem carregada, entrada 0x%llx\n", (unsigned long long)entry_point);
            /* the window given back before the GPU thread takes it */
            ui_start_close(1);
            /* stdout from here on: a file (A212b: a printf after the exit drew into the closed console, a crash in
             * ConsoleSwRenderer_drawChar a few seconds into the game; UAM/mesa print some messages there) */
            if (freopen("sdmc:/switch/gow3/stdout.log", "w", stdout)) setvbuf(stdout, NULL, _IOLBF, 4096);

            /* OpenGL (switch-mesa) on the GPU thread; sdmc:/switch/gow3/no_gpu skips it */
            size_t dummy_sz = 0;
            bool skip_gpu = check_file("sdmc:/switch/gow3", "no_gpu", &dummy_sz);
            if (!skip_gpu && gpu_start(WINDOW_W, WINDOW_H)) {
                BOOT_MARK("GPU ready");
                if (log_f) {
                    fprintf(log_f, "[GPU] Thread de GPU pronta, janela %dx%d.\n", WINDOW_W, WINDOW_H);
                    gow3_log_flush();
                }
            } else if (log_f) {
                BOOT_MARK(skip_gpu ? "GPU skipped (no_gpu)" : "GPU FAILED: the picture stays black (gow3.log says why)");
                fprintf(log_f, "[GPU] %s.\n", skip_gpu ? "Desativada (no_gpu)" : "Falha ao criar o contexto OpenGL");
                gow3_log_flush();
            }

            /* What the PS4 libc does before main: user_malloc_init (0xa0) ends in the engine
             * platform/memory init 0x15cdc0. The mspace part is not needed (malloc is HLE). */
            if (log_f) {
                fprintf(log_f, "[INIT] Init de memoria do motor (f_0x15cdc0)...\n");
                gow3_log_flush();
            }
            {   /* Emulator check: does a null access reach the crash handler? (file present = test) */
                FILE *probe = fopen("sdmc:/switch/gow3/probe_nullderef", "r");
                bool probe_now = probe != NULL;
#ifdef GOW3_SW2
                {
                    extern int gow3_attempt(void);
                    extern void gow3_step_note(const char *text);
                    if (gow3_attempt() == 0) gow3_step_note(GOW3_BUILD_NAME);
                }
#endif
                if (probe_now) {
                    if (probe) fclose(probe);
                    if (log_f) { fprintf(log_f, "[PROBE] acesso nulo proposital...\n"); gow3_log_flush(); }
                    volatile uint32_t *null_ptr = (volatile uint32_t *)(uintptr_t)8;
                    *null_ptr = 1;
                    if (log_f) { fprintf(log_f, "[PROBE] acesso nulo foi IGNORADO pelo ambiente\n"); gow3_log_flush(); }
                }
            }
            x64_watch_init(&ctx);
            /* Guest threads run on the three cores an application gets; the file
             * sdmc:/switch/gow3/single_core keeps them on one (the cooperative mode of old builds) */
            size_t single_sz = 0;
            hle_thread_init_main(&ctx, &s_tls_info, check_file("sdmc:/switch/gow3", "single_core", &single_sz) ? 1
                                                     /* a 4th host on core 3 only on request (quatro_hosts): at 0x2C it
                                                      * took the system core while the game's threads spun and the whole
                                                      * console froze at start (A184, 25/11); no gain measured (A183) */
#ifdef GOW3_SW2
                                                     /* core 3 is an ordinary one: main on core 0 alone, everyone else on
                                                      * 1-3 (sdmc:/switch/gow3/tres_hosts: the older layout) */
                                                     : four_core_gpu() == 4 && !check_file("sdmc:/switch/gow3", "tres_hosts", &single_sz) ? 4
#endif
                                                     : four_core_background(-1) == 3 && check_file("sdmc:/switch/gow3", "quatro_hosts", &single_sz) ? 4 : 3);
            BOOT_MARK("game threads ready; engine memory start-up");
            x64_call(&ctx, 0x15cdc0ULL);
            BOOT_MARK("engine memory ready");
            if (s_fios_module_init) {
                /* module_start(argc, argv, ...) of libSceFios2: its static constructors */
                ctx.rdi = 0; ctx.rsi = 0; ctx.rdx = 0;
                uint64_t r = x64_call(&ctx, s_fios_module_init);
                if (log_f) { fprintf(log_f, "[INIT] libSceFios2 module_start retornou %d\n", (int)r); gow3_log_flush(); }
            }
            if (log_f) {
                fprintf(log_f, "[INIT] Memoria do motor pronta: base=0x%llx heap_atual=0x%llx\n",
                        (unsigned long long)*(uint64_t*)(ctx.image_base + 0x46feb0ULL),
                        (unsigned long long)*(uint64_t*)(ctx.image_base + 0x4762f8ULL));
                gow3_log_flush();
            }

            /* Reset stack pointer for guest _start entry */
            ctx.rsp = (ctx.stack_top - 64) & ~((uintptr_t)15);

            if (log_f) {
                fprintf(log_f, "[INIT] Subsystems de memoria prontos: string_pool=%p, string_base=%p, dynastring_head=%p, tree_root=%p\n",
                        (void*)*(uint64_t*)(ctx.image_base + 0x15c47c0ULL),
                        (void*)*(uint64_t*)(ctx.image_base + 0x15c47c8ULL),
                        (void*)*(uint64_t*)(ctx.image_base + 0x15c2190ULL),
                        (void*)*(uint64_t*)(ctx.image_base + 0x15c21a0ULL));
                gow3_log_flush();
            }

            gpu_present(-1);

            if (log_f) {
                fprintf(log_f, "[INFO] Disparando f_0x144060 (_start)...\n");
                gow3_log_flush();
            }

            /* Setup Guest Arguments for f_0x144060 (_start) */
            static const char *guest_argv[] = {"/app0/eboot.bin", NULL};
            struct {
                uint64_t argc;
                const char **argv;
            } guest_params = { 1, guest_argv };
            ctx.rdi = (uintptr_t)&guest_params;
            ctx.rsi = 0; /* exit callback */

            x64_watchdog_start(&ctx);
            BOOT_MARK("entering the game (_start)");

            /* Execute entry point of God of War III on AArch64 (_start never returns normally) */
            x64_call(&ctx, 0x144060ULL);

            if (log_f) {
                fprintf(log_f, "[INFO] f_0x144060 retornou (terminado=%d, exit_code=%d)\n",
                        ctx.terminated, ctx.exit_code);
                gow3_log_flush();
            }

            gpu_stop();

            ui_start_open();
            ui_start_message(L("O jogo terminou", "The game ended", "El juego terminó"), L("Você já pode sair.", "You can leave now.", "Ya puedes salir."), 0, "+",
                             L("Sair", "Exit", "Salir"), HidNpadButton_Plus, 0);
            ui_start_close(1);
        } else {
            ui_start_message(L("O jogo não abriu", "The game did not start", "El juego no abrió"),
                             L("boot-linked.bin não pôde ser lido. Copie-o de novo do PC para switch/gow3.", "boot-linked.bin could not be read. Copy it from the PC to switch/gow3 again.",
                               "No se pudo leer boot-linked.bin. Cópialo de nuevo del PC a switch/gow3."), 1, "+", L("Sair", "Exit", "Salir"), HidNpadButton_Plus, 0);
            ui_start_close(1);
        }
    } else {
        ui_start_close(1);
    }

    if (log_f) {
        fprintf(log_f, "=== Execucao finalizada com sucesso ===\n");
        fclose(log_f);
    }

    nx_runtime_exit();
    return 0;
}
