/* Where the player puts the game (Switch 2, build 17): sdmc:/gow3-game, the unpacked folder with whatever name it has (CUSA01715), or
 * what is in it. The folders of the builds before, in sdmc:/switch/gow3, still work */
#ifdef GOW3_SW2
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include "../include/game_folder.h"
/* the game: the program and its data. A folder with only the update has no EXEC, and nothing of it is read on the console: its
 * program is already in game.nro and boot-linked.bin */
static int holds_game(const char *dir) {
    char path[600];
    struct stat st;
    snprintf(path, sizeof(path), "%s/eboot.bin", dir);
    if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) return 0;
    snprintf(path, sizeof(path), "%s/EXEC", dir);
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}
static int look_in(const char *top, char *out, size_t size, int deeper) {
    if (holds_game(top)) {
        snprintf(out, size, "%s", top);
        return 1;
    }
    DIR *d = opendir(top);
    if (!d) return 0;
    char subs[32][256];
    int n = 0;
    for (struct dirent *e; n < 32 && (e = readdir(d));)
        if (e->d_name[0] != '.' && strlen(e->d_name) < sizeof(subs[0])) strcpy(subs[n++], e->d_name);
    closedir(d);
    char dir[600];
    for (int i = 0; i < n; i++) {
        snprintf(dir, sizeof(dir), "%s/%s", top, subs[i]);
        if (holds_game(dir)) {
            snprintf(out, size, "%s", dir);
            return 1;
        }
    }
    for (int i = 0; deeper && i < n; i++) { /* a folder in a folder is an easy slip */
        snprintf(dir, sizeof(dir), "%s/%s", top, subs[i]);
        if (look_in(dir, out, size, 0)) return 1;
    }
    return 0;
}
int gow3_find_game(const char *card, char *out, size_t size) {
    static const char *const places[] = {"gow3-game", "switch/gow3/game", "switch/gow3"};
    char dir[600];
    snprintf(dir, sizeof(dir), "%s/%s", card, places[0]);
    mkdir(dir, 0777); /* so that it is there to paste into */
    for (int i = 0; i < 3; i++) {
        snprintf(dir, sizeof(dir), "%s/%s", card, places[i]);
        if (look_in(dir, out, size, i == 0)) return 1;
    }
    return 0;
}
#endif
