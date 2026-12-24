#!/bin/bash
# switch2/tools/icon/run.sh: makes switch2/icon.jpg from the start screen's picture (gcc, FreeType, python3 with cv2)
set -e
here=$(cd "$(dirname "$0")" && pwd); src=$here/../../../switch/source; t=$(mktemp -d)
gcc -O2 -DGOW3_SW2 -I"$here/../ui_preview" -I"$src/../include" $(pkg-config --cflags freetype2) "$here/icon.c" "$src/ui_kit.c" "$src/ui_fonts.c" $(pkg-config --libs freetype2) -lm -lpthread -o "$t/icon"
"$t/icon" "$t/icon.ppm"
python3 -c "import cv2; cv2.imwrite('$here/../../icon.jpg', cv2.resize(cv2.imread('$t/icon.ppm'), (256, 256), interpolation=cv2.INTER_AREA), [1, 95])"
rm -r "$t"
