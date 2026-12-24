#!/bin/bash
# What a release on GitHub has: out/release/GowIIINx2.nro and update.txt, which the program's Update reads (switch/source/updater.c)
# Refuses a program with anything from the game in it. After switch2/make.sh nro.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd); SW=$ROOT/switch; O=$ROOT/out/release
NRO=$SW/GowIIINx2.nro; ELF=$SW/GowIIINx2.elf
nm=${DEVKITPRO:-/opt/devkitpro}/devkitA64/bin/aarch64-none-elf-nm
[ -f "$NRO" ] && [ "$NRO" -nt "$ELF" ] || { echo "no fresh $NRO: run switch2/make.sh nro" >&2; exit 1; }
# the game's functions are f_0x...; its table and image; the shader packs start with these
if "$nm" "$ELF" | grep -qE ' (f_0x[0-9a-f]+|g_x64_dispatch_table)$'; then echo "the game's code is in the program" >&2; exit 1; fi
python3 - "$NRO" "$ROOT/out/game.nro" "$ROOT/out/boot-linked.bin" <<'P'
import sys, pathlib
nro = pathlib.Path(sys.argv[1]).read_bytes()
for magic in (b'GDKX', b'GDKM', b'DKSH'):  # a pack, with more than the name in the code that reads it
    n = nro.count(magic)
    if n > 4: sys.exit(f'{n} x {magic} in the program: shaders?')
for other in map(pathlib.Path, sys.argv[2:]):  # and pieces of the game itself, where they are at hand
    if not other.is_file(): continue
    data, found, tried = other.read_bytes(), 0, 0
    for at in range(0x1000, len(data) - 64, 4096):
        piece = data[at:at + 48]
        if len(set(piece)) < 16: continue
        tried += 1
        found += piece in nro
    print(f'{other.name}: {found} of {tried} pieces in the program')
    if found * 100 > tried: sys.exit('the program has pieces of the game')  # zlib's tables are in both: one or two are nothing
P
mkdir -p "$O"; cp "$NRO" "$O/"
build=$(awk '/#define GOW3_BUILD /{print $3; exit}' "$SW/include/build_info.h"); abi=$(awk '/#define GOW3_GAME_ABI /{print $3; exit}' "$SW/include/game_file.h")
version=$(awk '/^APP_VERSION/{v=$3} END{print v}' "$SW/Makefile") # the Switch 2's is the last one
printf 'build %s\nversion %s\nabi %s\nsize %s\nsha256 %s\n' "$build" "$version" "$abi" "$(stat -c %s "$NRO")" "$(sha256sum "$NRO" | cut -d' ' -f1)" > "$O/update.txt"
cat "$O/update.txt"; ls -la "$O"
