/* game_folder.c. card: "sdmc:" on the console. out: the folder with eboot.bin and EXEC. 0: there is none */
#pragma once
#include <stddef.h>
int gow3_find_game(const char *card, char *out, size_t size);
