/* The game file (Switch 2): the player's own game, translated and compiled on their PC, in a file of its own beside the program
 * (sdmc:/switch/gow3/game.nro). The program has nothing from the game in it, so it can be given away and updated alone.
 * switch2/game_file makes it; switch/source/game_file.c loads it.
 *
 * The two meet here: at 0x80 of the file, GameFileStart; in its data, GameFileInfo. What the file asks of the program is by
 * name, from game_imports.h. GOW3_GAME_ABI goes up when a program and a game file of different ages cannot work together:
 * X64Ctx or a structure of the interface changed, a new name is asked for that older programs lack, or the program calls a
 * function of the game that older files kept to themselves (switch2/tools/x86_calls.py reads which ones switch/source names). */
#ifndef GOW3_GAME_FILE_H
#define GOW3_GAME_FILE_H
#include "x64ctx.h"
#define GOW3_GAME_ABI 1
#define GOW3_GAME_MAGIC 0x47574f32454d4147ull /* "GAME2OWG" */
typedef struct {
    uint64_t magic;
    uint32_t dynamic, info; /* offsets in the image of its dynamic section and of its GameFileInfo */
} GameFileStart;
typedef struct {
    uint32_t abi, ctx_size;
    const X64DispatchEntry *table;
    const size_t *count;
    X64Func f_1fb880, f_1fbbc0; /* native_tiles.c calls these two */
} GameFileInfo;

/* NULL: loaded, and g_game_file is set. Otherwise why not, for the player */
const char *gow3_game_file_load(const char *path);
extern const GameFileInfo *g_game_file;
#endif
