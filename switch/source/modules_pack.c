/* The shader modules in one packed file (Switch 2): sdmc:/switch/gow3/modules.zst, made on the PC from the player's own game by
 * switch2/tools/shader_opt/pack.py; without it the ones in dksh_pack are used. Never inside the program: they are the game's. A module is named by the source the translation gives, not by its code: a set compiled by a
 * better optimizer takes the place of the card's without the 550 MB of records there being made again.
 *
 * The file: "GDKM", count, bytes, 0; count entries of {hash, offset, size}, sorted by hash; the modules. ~200 MB unpacked, by a
 * thread of its own while the game's image loads; a reader waits for the part it wants. */
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>
#ifdef GOW3_SW2
#define ZSTD_STATIC_LINKING_ONLY /* stableOutBuffer */
#include <zstd.h>
#include "four_core.h"
extern FILE *g_gow3_log_file;
#define MODULES_PATH "sdmc:/switch/gow3/modules.zst"
static uint8_t *s_packed; /* the file, freed once unpacked */
static size_t s_packed_size;

typedef struct { uint64_t hash; uint32_t offset, size; } Entry;
static uint8_t *s_data;
static uint64_t s_size;
static _Atomic uint64_t s_ready;
static _Atomic int s_state; /* 0 not started, 1 unpacking, 2 whole, -1 failed */
static Thread s_thread;

static void unpack(void *arg) {
    (void)arg;
    const uint64_t t0 = armGetSystemTick();
    ZSTD_DStream *z = ZSTD_createDStream();
    const size_t packed = s_packed_size;
    /* straight into its place (stableOutBuffer): without that zstd keeps a window of its own, another 128 MB */
    int ok = z && !ZSTD_isError(ZSTD_DCtx_setParameter(z, ZSTD_d_windowLogMax, 28)) && !ZSTD_isError(ZSTD_DCtx_setParameter(z, ZSTD_d_stableOutBuffer, 1));
    ZSTD_inBuffer in = {s_packed, 0, 0};
    ZSTD_outBuffer out = {s_data, s_size, 0};
    size_t r = 1;
    while (ok && r) {
        if (in.pos == in.size) {
            if (in.size == packed) break;
            in.size = in.size + (64u << 10) < packed ? in.size + (64u << 10) : packed;
        }
        const size_t had = out.pos, ate = in.pos;
        r = ZSTD_decompressStream(z, &out, &in);
        ok = !ZSTD_isError(r) && (out.pos != had || in.pos != ate);
        if (ok) atomic_store_explicit(&s_ready, out.pos, memory_order_release);
    }
    ok = ok && out.pos == s_size;
    if (z) ZSTD_freeDStream(z);
    free(s_packed);
    s_packed = NULL;
    atomic_store(&s_state, ok ? 2 : -1);
    if (g_gow3_log_file)
        fprintf(g_gow3_log_file, "[SHADERS] modulos de modules.zst: %llu de %llu MB em %.0f ms%s\n", (unsigned long long)(out.pos >> 20),
                (unsigned long long)(s_size >> 20), (double)armTicksToNs(armGetSystemTick() - t0) / 1e6, ok ? "" : ", FALHOU: os do cartao");
}

void gow3_modules_start(void) {
    if (atomic_load(&s_state)) return;
    FILE *f = fopen(MODULES_PATH, "rb");
    if (f && fseek(f, 0, SEEK_END) == 0) {
        const long n = ftell(f);
        if (n > 16 && n < (64l << 20) && (s_packed = malloc((size_t)n)) && fseek(f, 0, SEEK_SET) == 0 && fread(s_packed, 1, (size_t)n, f) == (size_t)n) s_packed_size = (size_t)n;
    }
    if (f) fclose(f);
    s_size = s_packed_size ? ZSTD_getFrameContentSize(s_packed, s_packed_size) : 0;
    if (s_size < 16 || s_size > (1ull << 30) || !(s_data = malloc(s_size))) {
        free(s_packed);
        s_packed = NULL;
        atomic_store(&s_state, -1);
        return;
    }
    atomic_store(&s_state, 1);
    if (R_FAILED(threadCreate(&s_thread, unpack, NULL, NULL, 0x10000, 0x2D, four_core_compile())) || R_FAILED(threadStart(&s_thread))) unpack(NULL);
}

static int wait_for(uint64_t end) {
    while (atomic_load_explicit(&s_ready, memory_order_acquire) < end) {
        if (atomic_load(&s_state) != 1) return atomic_load_explicit(&s_ready, memory_order_acquire) >= end;
        svcSleepThread(1000000);
    }
    return 1;
}
/* the module `hash`, or NULL: not in the set (or no set) */
const uint8_t *gow3_modules_find(uint64_t hash, uint32_t *size) {
    uint32_t head[4];
    if (atomic_load(&s_state) <= 0 || !wait_for(sizeof(head))) return NULL;
    memcpy(head, s_data, sizeof(head));
    if (head[0] != 0x4d4b4447u || !wait_for(sizeof(head) + (uint64_t)head[1] * sizeof(Entry))) return NULL;
    const Entry *e = (const Entry *)(s_data + sizeof(head));
    uint32_t lo = 0, hi = head[1];
    while (lo < hi) {
        const uint32_t mid = (lo + hi) / 2;
        if (e[mid].hash < hash) lo = mid + 1;
        else hi = mid;
    }
    if (lo == head[1] || e[lo].hash != hash || (uint64_t)e[lo].offset + e[lo].size > s_size || !wait_for((uint64_t)e[lo].offset + e[lo].size)) return NULL;
    *size = e[lo].size;
    return s_data + e[lo].offset;
}
int gow3_modules_count(void) {
    uint32_t head[4];
    if (atomic_load(&s_state) <= 0 || !wait_for(sizeof(head))) return 0;
    memcpy(head, s_data, sizeof(head));
    return head[0] == 0x4d4b4447u ? (int)head[1] : 0;
}
#else
void gow3_modules_start(void) {}
const uint8_t *gow3_modules_find(uint64_t hash, uint32_t *size) { (void)hash; (void)size; return NULL; }
int gow3_modules_count(void) { return 0; }
#endif
