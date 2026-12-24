/* Just enough of libnx for the port's screens to draw on a PC (preview.c) */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
typedef uint64_t u64; typedef uint32_t u32; typedef int32_t s32; typedef uint32_t Result; typedef int Mutex;
typedef struct { int x; } PadState; typedef struct { int x; } Framebuffer; typedef struct { int x; } NWindow;
typedef struct { void *address; size_t size; } PlFontData;
#define R_SUCCEEDED(r) ((r) == 0)
#define R_FAILED(r) ((r) != 0)
#define BIT64(n) (1ull << (n))
enum { PlServiceType_User, PlSharedFontType_Standard, PIXEL_FORMAT_RGBA_8888 };
#define HidNpadButton_A BIT64(0)
#define HidNpadButton_B BIT64(1)
#define HidNpadButton_X BIT64(2)
#define HidNpadButton_Y BIT64(3)
#define HidNpadButton_L BIT64(6)
#define HidNpadButton_R BIT64(7)
#define HidNpadButton_ZL BIT64(8)
#define HidNpadButton_ZR BIT64(9)
#define HidNpadButton_Plus BIT64(10)
#define HidNpadButton_Minus BIT64(11)
#define HidNpadButton_Left BIT64(12)
#define HidNpadButton_Up BIT64(13)
#define HidNpadButton_Right BIT64(14)
#define HidNpadButton_Down BIT64(15)
#define HidNpadButton_StickLLeft BIT64(16)
#define HidNpadButton_StickLUp BIT64(17)
#define HidNpadButton_StickLRight BIT64(18)
#define HidNpadButton_StickLDown BIT64(19)
static inline void mutexLock(Mutex *m) { (void)m; }
static inline void mutexUnlock(Mutex *m) { (void)m; }
static inline u64 armGetSystemTick(void) { static u64 t; return t += 300000000ull; }
static inline u64 armTicksToNs(u64 t) { return t; }
static inline u64 armNsToTicks(u64 t) { return t; }
static inline void svcSleepThread(int64_t n) { (void)n; }
static inline bool appletMainLoop(void) { return false; }
static inline void padInitializeDefault(PadState *p) { (void)p; }
static inline void padUpdate(PadState *p) { (void)p; }
static inline u64 padGetButtonsDown(PadState *p) { (void)p; return 0; }
static inline u64 padGetButtons(PadState *p) { (void)p; return 0; }
static inline NWindow *nwindowGetDefault(void) { return NULL; }
static inline Result nwindowSetDimensions(NWindow *w, u32 a, u32 b) { (void)w; (void)a; (void)b; return 0; }
static inline Result framebufferCreate(Framebuffer *f, NWindow *w, u32 a, u32 b, u32 c, u32 n) { (void)f; (void)w; (void)a; (void)b; (void)c; (void)n; return 0; }
static inline Result framebufferMakeLinear(Framebuffer *f) { (void)f; return 0; }
static inline void *framebufferBegin(Framebuffer *f, u32 *s) { (void)f; (void)s; return NULL; }
static inline void framebufferEnd(Framebuffer *f) { (void)f; }
static inline void framebufferClose(Framebuffer *f) { (void)f; }
static inline Result plInitialize(int t) { (void)t; return 1; }
static inline Result plGetSharedFontByType(PlFontData *f, int t) { (void)f; (void)t; return 1; }
