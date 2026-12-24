/* What the program finds in the game file (switch/include/game_file.h) */
#include "game_file.h"
void f_0x1fb880(X64Ctx *ctx);
void f_0x1fbbc0(X64Ctx *ctx);
__attribute__((visibility("hidden"), used)) GameFileInfo gow3_game_info = {GOW3_GAME_ABI, sizeof(X64Ctx), g_x64_dispatch_table, &g_x64_dispatch_count, f_0x1fb880, f_0x1fbbc0};
