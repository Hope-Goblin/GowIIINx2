/* The console's own relocation code on a PC, for check.py: gcc -shared -fPIC -I<switch/include> -o check.so check.c */
#include "../../switch/source/game_reloc.h"
static const char *s_names[256];
static uint64_t s_at[256];
static int s_count;
static uint64_t find(const char *name) {
    for (int i = 0; i < s_count; i++) if (!strcmp(s_names[i], name)) return s_at[i];
    return 0;
}
void check_import(const char *name, uint64_t at) { s_names[s_count] = name, s_at[s_count++] = at; }
const char *check_relocate(uint8_t *image, uint64_t size, uint64_t base, const char **missing) { return game_file_relocate(image, size, base, find, missing); }
uint64_t check_ctx_size(void) { return sizeof(X64Ctx); }
