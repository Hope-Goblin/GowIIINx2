/* The build's number: the start screen, the crash report, the safe-start record (x64ctx.c) and the log */
#pragma once
#define GOW3_BUILD 16
#define GOW3_BUILD_TEXT_(n) #n
#define GOW3_BUILD_TEXT(n) GOW3_BUILD_TEXT_(n)
#ifdef GOW3_SW2
#define GOW3_PORT_NAME "GowIIINx2"
#define GOW3_PORT_AUTHOR "by HopeGobling"
#else
#define GOW3_PORT_NAME "OlympusPort"
#define GOW3_PORT_AUTHOR "by devkakau"
#endif
#define GOW3_BUILD_NAME "build " GOW3_BUILD_TEXT(GOW3_BUILD)
