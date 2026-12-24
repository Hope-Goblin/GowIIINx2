/* The start screen's Update: asks the repository's latest release for a newer program and puts it in this one's place. Only when the
 * player asks: nothing goes online by itself.
 *
 * A release has two files (switch2/tools/release.sh makes them): GowIIINx2.nro and update.txt, lines of "<name> <value>": build,
 * version, abi (GOW3_GAME_ABI: another one needs the game file made again), size, sha256. The program is written beside the
 * old one, checked whole, and only then renamed. The game file, the shaders and the saves are not touched. */
#ifdef GOW3_SW2
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <switch.h>
#include <mbedtls/sha256.h>
#include "../include/build_info.h"
#include "../include/game_file.h"
#include "../include/gow3_settings.h"
#include "../include/https.h"
#include "../include/ui_start.h"
#define L(pt, en, es) gow3_tr(pt, en, es)
#define RELEASE "https://github.com/hopegoblin-cr/GowIIINx2/releases/latest/download/"
extern const char gow3_cacert[], gow3_cacert_end[];
extern FILE *g_gow3_log_file;

static const char *title(void) { return L("Atualização", "Update", "Actualización"); }
static void page(const char *text, int bad) { ui_start_message(title(), text, bad, "B", L("Voltar", "Back", "Volver"), HidNpadButton_B | HidNpadButton_A | HidNpadButton_Plus, 0); }

typedef struct { char text[2048]; size_t size; } Note;
static int note_sink(void *user, const uint8_t *data, size_t size, uint64_t done, uint64_t total) {
    Note *n = user;
    (void)done;
    if (total >= sizeof(n->text) || n->size + size >= sizeof(n->text)) return 0;
    memcpy(n->text + n->size, data, size);
    n->text[n->size += size] = 0;
    return appletMainLoop();
}
/* the value of a line of update.txt */
static int value(const Note *n, const char *name, char *to, size_t room) {
    const size_t length = strlen(name);
    for (const char *line = n->text; line && *line; line = strchr(line, '\n'), line = line ? line + 1 : NULL)
        if (!strncmp(line, name, length) && line[length] == ' ') {
            const size_t k = strcspn(line + length + 1, "\r\n");
            if (!k || k >= room) return 0;
            memcpy(to, line + length + 1, k);
            to[k] = 0;
            return 1;
        }
    return 0;
}

typedef struct { FILE *f; mbedtls_sha256_context sha; uint64_t want; int full; } Program;
static int program_sink(void *user, const uint8_t *data, size_t size, uint64_t done, uint64_t total) {
    Program *p = user;
    if (total != p->want || !appletMainLoop()) return 0;
    if (fwrite(data, 1, size, p->f) != size) {
        p->full = 1;
        return 0;
    }
    mbedtls_sha256_update_ret(&p->sha, data, size);
    char detail[96];
    snprintf(detail, sizeof(detail), "%.1f / %.1f MB", (double)done / 1e6, (double)total / 1e6);
    ui_start_progress(title(), L("Baixando a nova versão. Não desligue o console.", "Downloading the new version. Do not turn the console off.",
                                 "Descargando la nueva versión. No apagues la consola."),
                      (double)done / (double)total, detail, "B", L("Cancelar", "Cancel", "Cancelar"), 0);
    return !(ui_start_pressed() & HidNpadButton_B);
}
static const char *trouble(int rc) {
    switch (rc) {
        case HTTPS_NO_NETWORK: return L("Sem conexão com o GitHub. Confira a internet do console e tente de novo.", "No connection to GitHub. Check the console's internet and try again.",
                                        "Sin conexión con GitHub. Revisa el internet de la consola e inténtalo de nuevo.");
        case HTTPS_NOT_TRUSTED: return L("Quem respondeu não provou ser o GitHub. Nada foi baixado.", "The answer did not prove to be from GitHub. Nothing was downloaded.",
                                         "La respuesta no demostró ser de GitHub. No se descargó nada.");
        case HTTPS_NOT_FOUND: return L("Ainda não há uma versão publicada.", "There is no published version yet.", "Todavía no hay una versión publicada.");
        default: return L("O download foi interrompido. Sua versão atual continua como estava.", "The download was cut short. Your current version is as it was.",
                          "La descarga se interrumpió. Tu versión actual sigue como estaba.");
    }
}

int gow3_update(const char *self) {
    char path[512], fresh[520], old[520], text[640];
    const size_t n = self ? strlen(self) : 0;
    snprintf(path, sizeof(path), "%s", n > 4 && n < sizeof(path) && !strncmp(self, "sdmc:/", 6) && !strcasecmp(self + n - 4, ".nro") ? self : "sdmc:/switch/gow3/GowIIINx2.nro");
    snprintf(fresh, sizeof(fresh), "%s.new", path);
    snprintf(old, sizeof(old), "%s.old", path);
    if (!(ui_start_message(title(), L("Procurar uma nova versão no GitHub?\n\nO console vai se conectar à internet. Um console com homebrew pode ser banido dos "
                                      "serviços online da Nintendo: se você o mantém offline, copie a nova versão pelo PC.",
                                      "Look for a new version on GitHub?\n\nThe console will go online. A console with homebrew can be banned from Nintendo's online "
                                      "services: if you keep yours offline, copy the new version from a PC instead.",
                                      "¿Buscar una nueva versión en GitHub?\n\nLa consola se conectará a internet. Una consola con homebrew puede ser baneada de los "
                                      "servicios en línea de Nintendo: si la mantienes sin conexión, copia la nueva versión desde un PC."),
                           0, "A", L("Procurar      B  Voltar", "Look      B  Back", "Buscar      B  Volver"), HidNpadButton_A | HidNpadButton_B | HidNpadButton_Plus, 0) & HidNpadButton_A))
        return 0;
    ui_start_progress(title(), L("Procurando...", "Looking...", "Buscando..."), -1, NULL, "", "", 1);
    if (R_FAILED(socketInitializeDefault())) {
        page(trouble(HTTPS_NO_NETWORK), 1);
        return 0;
    }
    int updated = 0, detail = 0;
    static Note note;
    note.size = 0, note.text[0] = 0;
    int rc = https_get(RELEASE "update.txt", gow3_cacert, (size_t)(gow3_cacert_end - gow3_cacert), note_sink, &note, &detail);
    char build[16] = "", version[32] = "", abi[16] = "", size[24] = "", sha[80] = "";
    if (g_gow3_log_file) fprintf(g_gow3_log_file, "[ATUALIZAR] update.txt: %d (%d), %u bytes\n", rc, detail, (unsigned)note.size);
    if (rc != HTTPS_OK) {
        page(trouble(rc), rc != HTTPS_NOT_FOUND);
        goto end;
    }
    if (!value(&note, "build", build, sizeof(build)) || !value(&note, "version", version, sizeof(version)) || !value(&note, "abi", abi, sizeof(abi)) ||
        !value(&note, "size", size, sizeof(size)) || !value(&note, "sha256", sha, sizeof(sha)) || strlen(sha) != 64) {
        page(trouble(HTTPS_BROKEN), 1);
        goto end;
    }
    if (atoi(build) <= GOW3_BUILD) {
        snprintf(text, sizeof(text), L("Você já tem a versão mais nova (build %d).", "You already have the newest version (build %d).", "Ya tienes la versión más nueva (build %d)."), GOW3_BUILD);
        page(text, 0);
        goto end;
    }
    snprintf(text, sizeof(text), L("Há uma nova versão: %s (build %s, %.0f MB). A sua é a build %d.%s", "There is a new version: %s (build %s, %.0f MB). Yours is build %d.%s",
                                   "Hay una nueva versión: %s (build %s, %.0f MB). La tuya es la build %d.%s"),
             version, build, strtod(size, NULL) / 1e6, GOW3_BUILD,
             atoi(abi) == GOW3_GAME_ABI ? "" : L("\n\nEla precisa de um game.nro novo: depois de atualizar, o jogo só abre quando você o fizer de novo no PC.",
                                                 "\n\nIt needs a new game.nro: after updating, the game only opens once you make that file again on the PC.",
                                                 "\n\nNecesita un game.nro nuevo: después de actualizar, el juego solo abre cuando lo hagas de nuevo en el PC."));
    if (!(ui_start_message(title(), text, 0, "A", L("Atualizar      B  Voltar", "Update      B  Back", "Actualizar      B  Volver"), HidNpadButton_A | HidNpadButton_B | HidNpadButton_Plus, 0) & HidNpadButton_A)) goto end;

    Program p = {.f = fopen(fresh, "wb"), .want = strtoull(size, NULL, 10)};
    if (!p.f) {
        page(L("Não foi possível gravar no cartão SD.", "The SD card could not be written to.", "No se pudo escribir en la tarjeta SD."), 1);
        goto end;
    }
    mbedtls_sha256_init(&p.sha);
    mbedtls_sha256_starts_ret(&p.sha, 0);
    rc = https_get(RELEASE "GowIIINx2.nro", gow3_cacert, (size_t)(gow3_cacert_end - gow3_cacert), program_sink, &p, &detail);
    unsigned char got[32];
    char hex[65];
    mbedtls_sha256_finish_ret(&p.sha, got);
    mbedtls_sha256_free(&p.sha);
    for (int i = 0; i < 32; i++) snprintf(hex + 2 * i, 3, "%02x", got[i]);
    const int closed = fclose(p.f) == 0;
    const int good = rc == HTTPS_OK && closed && !strcasecmp(hex, sha);
    if (g_gow3_log_file) fprintf(g_gow3_log_file, "[ATUALIZAR] build %s: %d (%d), %s\n", build, rc, detail, good ? "conferido" : hex);
    if (!good) {
        remove(fresh);
        if (p.full || !closed) page(L("O cartão SD está cheio.", "The SD card is full.", "La tarjeta SD está llena."), 1);
        else page(trouble(HTTPS_BROKEN), 1);
        goto end;
    }
    remove(old);
    const int kept = rename(path, old) == 0;
    if (rename(fresh, path) != 0) {
        if (kept) rename(old, path);
        remove(fresh);
        page(L("Não foi possível trocar o arquivo. Sua versão atual continua como estava.", "The file could not be replaced. Your current version is as it was.",
               "No se pudo reemplazar el archivo. Tu versión actual sigue como estaba."), 1);
        goto end;
    }
    updated = 1; /* the old one stays as GowIIINx2.nro.old, to go back to */
    snprintf(text, sizeof(text), L("Pronto: build %s. Abra o GowIIINx2 de novo para usar a nova versão.", "Done: build %s. Open GowIIINx2 again to use the new version.",
                                   "Listo: build %s. Abre GowIIINx2 de nuevo para usar la nueva versión."), build);
    ui_start_message(title(), text, 0, "A", L("Sair", "Exit", "Salir"), HidNpadButton_A | HidNpadButton_Plus | HidNpadButton_B, 0);
end:
    socketExit();
    return updated;
}
#endif
