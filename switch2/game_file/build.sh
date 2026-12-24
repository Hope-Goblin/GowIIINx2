#!/bin/bash
# The game file, from the game's translated code (switch/source/game, scripts/pacote.py's codigo step): out/game.nro
# Needs devkitA64 with libnx's headers and elf2nro, nothing else of the port's toolchain. JOBS=N compilers at once.
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd); ROOT=$(cd "$HERE/../.." && pwd); SW=$ROOT/switch
: "${DEVKITPRO:=/opt/devkitpro}"
BIN=$DEVKITPRO/devkitA64/bin/aarch64-none-elf-
[ -f "$SW/source/game/dispatch_table.c" ] || { echo "no switch/source/game: run scripts/pacote.py's codigo step" >&2; exit 1; }
NX=$DEVKITPRO/libnx/include; [ -d "$NX" ] || NX=$DEVKITPRO/libounce/include
mem=$(awk '/MemAvailable/{print int($2/2097152)}' /proc/meminfo); cpus=$(nproc)
JOBS=${JOBS:-$(( mem < 1 ? 1 : mem < cpus ? mem : cpus ))}
# the flags of switch/Makefile for the game's code: no fused multiply-add, no type-based aliasing (its comments say why)
FLAGS=(-O2 -w -ffunction-sections -mcpu=cortex-a78c+crypto -mtp=soft -fPIC -fvisibility=hidden -ffp-contract=off -fno-strict-aliasing
       -fomit-frame-pointer -fno-math-errno -fno-trapping-math -fno-asynchronous-unwind-tables
       -D__SWITCH__ -DGOW3_SW2 -DGOW3_X86_ORDER="${ORDER:-1}" -I"$SW/include" -I"$ROOT" -I"$NX")
# a folder for each set of flags and compiler
O=$ROOT/out/game_file/$( (printf '%s\n' "${FLAGS[@]}"; "${BIN}gcc" -dumpfullversion) | sha256sum | cut -c1-12)
mkdir -p "$O"
one() { # a part whose source and headers did not change is not compiled again
    local c=$1 o=$O/$(basename "${1%.*}").o
    [ -f "$o" ] && [ "$o" -nt "$c" ] && ! find "$SW/include" "$SW/source/game" -name '*.h' -newer "$o" | grep -q . && return 0
    "${BIN}gcc" "${FLAGS[@]}" -c "$c" -o "$o.tmp" && mv "$o.tmp" "$o"
    echo "    $(basename "$c")"
}
objects=()
for c in "$SW"/source/game/*.c "$HERE/info.c" "$HERE/start.s"; do
    objects+=("$O/$(basename "${c%.*}").o")
    while [ "$(jobs -rp | wc -l)" -ge "$JOBS" ]; do wait -n || { echo "a part of the game did not compile" >&2; exit 1; }; done
    one "$c" &
done
while [ "$(jobs -rp | wc -l)" -gt 0 ]; do wait -n || { echo "a part of the game did not compile" >&2; exit 1; }; done
wait
"${BIN}ld" -shared -Bsymbolic -T "$HERE/game.ld" -z now -z text --build-id=sha1 --hash-style=sysv --gc-sections \
    -u gow3_game_info -o "$O/game.elf" "${objects[@]}"
# what it asks for has to be in the program's list
"${BIN}nm" -u -D "$O/game.elf" | awk '{print $NF}' | sort > "$O/asks"
grep -oE 'GAME_IMPORT\([^)]*' "$SW/include/game_imports.h" | cut -d'(' -f2 | sort > "$O/has"
unknown=$(comm -23 "$O/asks" "$O/has" | tr '\n' ' ')
[ -z "$unknown" ] || { echo "not in switch/include/game_imports.h: $unknown" >&2; exit 1; }
"$DEVKITPRO/tools/bin/elf2nro" "$O/game.elf" "$ROOT/out/game.nro" > /dev/null
ls -la "$ROOT/out/game.nro"
