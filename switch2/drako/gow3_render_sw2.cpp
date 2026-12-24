// Switch 2: what the rest of the port takes from the OpenGL renderer (gow3_render.cpp), which is not built there: the
// log sink and the heap's free space. The deko3d renderer is the only one.
#include "../../switch/gpulib/shim/gow3_render.h"
#include "../../switch/gpulib/shim/gow3_render_common.h"

#include <cstdint>
#include <cstdio>
#include <cstring>

/* <switch2/memory/heap.h>: libounce's allocator is mimalloc over the whole heap; newlib's break and mallinfo, which the
 * Switch 1 reads, say 0 there (the texture budget would then shrink all the time) */
extern "C" uint64_t heapGetFreeSize(void);

static void (*g_sink)(const char*) = nullptr;

extern "C" {
size_t gow3_heap_free_mb(void) { return size_t(heapGetFreeSize() >> 20); }
void gow3_render_note(const char* message) {
    if (g_sink) g_sink(message);
}
void gow3_render_set_log(void (*sink)(const char*)) {
    g_sink = sink;
    Gow3Common::SetLog(sink);
}
int gow3_render_init(int, int) { return 0; }
void gow3_render_draw(const uint32_t*, const Gow3Draw*) {}
void gow3_render_dispatch(const uint32_t*) {}
void gow3_render_fill(uint64_t, uint32_t, uint32_t) {}
int gow3_render_present(uint64_t, uint32_t, uint32_t) { return 0; }
void gow3_render_stats(Gow3RenderStats* out) { std::memset(out, 0, sizeof(*out)); }
const char* gow3_render_stage(void) { return "drako3d"; }
void gow3_render_compile_loop(void) {}
void gow3_render_compile_stop(void) {}
void gow3_render_phase_report(char* out, size_t size, double) {
    if (size) out[0] = 0;
}
}
