#!/bin/bash
# switch2/tools/ui_preview/run.sh [language 0-3] [output folder]: the start screen and the menus as pictures, on a PC (needs gcc and FreeType)
set -e
here=$(cd "$(dirname "$0")" && pwd); src=$here/../../../switch/source; out=${2:-/tmp/ui_preview}
mkdir -p "$out"; cd "$out"
gcc -O2 -Wall -DGOW3_SW2 -I"$here" $(pkg-config --cflags freetype2) "$here/preview.c" "$src/ui_kit.c" "$src/ui_fonts.c" "$src/ui_settings.c" "$src/ui_choice.c" "$src/ui_kindness.c" \
    $(pkg-config --libs freetype2) -lm -lpthread -o preview
./preview "${1:-0}"
