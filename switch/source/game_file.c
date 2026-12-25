/* Loads the game file (include/game_file.h): an NRO that kaiHEN's RO service maps, as it does for a shared library */
#ifdef GOW3_SW2
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <switch.h>
#include "../include/gow3_settings.h"
#include "game_reloc.h"
#define L(pt, en, es) gow3_tr(pt, en, es)
extern FILE *g_gow3_log_file;
const GameFileInfo *g_game_file;

/* only the addresses are used: every name as bytes, under another C name than its own declaration's */
#define GAME_IMPORT(name) extern char import_##name[] __asm__(#name);
#include "../include/game_imports.h"
#undef GAME_IMPORT
#define GAME_IMPORT(name) {#name, import_##name},
static const struct { const char *name; char *at; } s_imports[] = {
#include "../include/game_imports.h"
};
static uint64_t find_import(const char *name) {
    for (size_t i = 0; i < sizeof(s_imports) / sizeof(s_imports[0]); i++)
        if (!strcmp(s_imports[i].name, name)) return (uint64_t)(uintptr_t)s_imports[i].at;
    return 0;
}

const char *gow3_game_file_load(const char *path) {
    static char text[512];
    const uint64_t t0 = armGetSystemTick();
    const char *again = L("O arquivo do jogo (game.bin) não serve para esta versão. Faça-o de novo no PC.",
                          "The game file (game.bin) does not go with this version. Make it again on the PC.",
                          "El archivo del juego (game.bin) no sirve para esta versión. Hazlo de nuevo en el PC.");
    FILE *f = fopen(path, "rb");
    if (!f) return L("Falta game.bin em switch/gow3. Ele é gerado no PC, a partir do seu jogo.", "game.bin is missing from switch/gow3. It is made on the PC, from your game.",
                     "Falta game.bin en switch/gow3. Se genera en el PC, a partir de tu juego.");
    uint8_t head[sizeof(NroStart) + sizeof(NroHeader)];
    NroHeader h;
    uint8_t *memory = NULL;
    int ok = fread(head, 1, sizeof(head), f) == sizeof(head);
    if (ok) {
        memcpy(&h, head + sizeof(NroStart), sizeof(h));
        ok = h.magic == NROHEADER_MAGIC && h.size > 0x1000 && !((h.size | h.bss_size) & 0xfff) && h.size < (256u << 20) && h.bss_size < (256u << 20);
    }
    if (ok) {
        memory = memalign(0x1000, (size_t)h.size + h.bss_size);
        ok = memory && fseek(f, 0, SEEK_SET) == 0 && fread(memory, 1, h.size, f) == h.size;
    }
    fclose(f);
    if (!ok) {
        free(memory);
        return again;
    }
    memset(memory + h.size, 0, h.bss_size);
    Result rc = ldrRoInitialize();
    uint64_t base = 0;
    if (R_SUCCEEDED(rc)) rc = ldrRoLoadNro(&base, (uint64_t)(uintptr_t)memory, h.size, (uint64_t)(uintptr_t)memory + h.size, h.bss_size);
    if (R_FAILED(rc)) {
        free(memory);
        snprintf(text, sizeof(text), L("O kaiHEN não carregou game.bin (0x%x). Atualize o kaiHEN: é preciso a versão de 27/11/2026 ou mais nova.",
                                       "kaiHEN did not load game.bin (0x%x). Update kaiHEN: the version of November 27, 2026 or newer is needed.",
                                       "kaiHEN no cargó game.bin (0x%x). Actualiza kaiHEN: hace falta la versión del 27/11/2026 o más nueva."), rc);
        if (g_gow3_log_file) fprintf(g_gow3_log_file, "[JOGO] ldrRoLoadNro: 0x%x\n", rc);
        return text;
    }
    const char *missing = NULL, *wrong = game_file_relocate((uint8_t *)base, (uint64_t)h.size + h.bss_size, base, find_import, &missing);
    if (!wrong) {
        GameFileStart start;
        memcpy(&start, (uint8_t *)base + 0x80, sizeof(start));
        const GameFileInfo *info = (const GameFileInfo *)(base + start.info);
        if (info->abi != GOW3_GAME_ABI || info->ctx_size != sizeof(X64Ctx)) wrong = "another version";
        else g_game_file = info;
    }
    if (g_gow3_log_file)
        fprintf(g_gow3_log_file, "[JOGO] %s: %u KB em 0x%llx, %.0f ms: %s %s\n", path, (unsigned)(h.size >> 10), (unsigned long long)base,
                (double)armTicksToNs(armGetSystemTick() - t0) / 1e6, wrong ? wrong : "pronto", missing ? missing : "");
    return wrong ? again : NULL; /* never unloaded: the program ends */
}
#endif
