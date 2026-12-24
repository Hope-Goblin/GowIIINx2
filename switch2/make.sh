#!/bin/bash
# The Switch 2 (kaiHEN) build, inside the image of switch2/docker:
#   switch2/make.sh uam      out/uam_sw2/gow3_uam.o        the shader compiler (glslang + uam2rt) as one object
#   switch2/make.sh gpulib   switch/gpulib/build_sw2/libgow3shader.a
#   switch2/make.sh nro      switch/GowIIINx2.nro           needs switch/source/game (scripts/pacote.py codigo)
#   switch2/make.sh          the three
#   switch2/make.sh preload  out/preload_sw2/gow3_preload   the PC tool that compiles the game's shaders beforehand (needs gpulib)
# ORDER=0 with nro: switch/GowIIINx2_fast.nro, the game's memory accesses without x86's order (switch2/tools/x86_order.py)
# JOBS=N compilers at once (default: one per 2 GB of memory, at most the processors).
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
: "${DEVKITPRO:=/opt/devkitpro}" "${DRAKO3D:=/opt/drako3d}" "${GLSLANG_SW2:=/opt/glslang-sw2}"
: "${UAM2RT_LIB:=$DEVKITPRO/portlibs/switch2/lib/libuam2rt.a}"
export DEVKITPRO DRAKO3D
mem=$(awk '/MemAvailable/{print int($2/2097152)}' /proc/meminfo); cpus=$(nproc)
JOBS=${JOBS:-$(( mem < 1 ? 1 : mem < cpus ? mem : cpus ))}
BIN=$DEVKITPRO/devkitA64/bin/aarch64-none-elf-
CPU=$(awk '/^SWITCH2_CPU/{print $3}' "$DEVKITPRO/libounce/switch2_cpu.mk")

# one object with only the interface global: join <gcc prefix> <folder> <libraries...>
join() {
    local bin=$1 out=$2; shift 2
    "${bin}ld" -r --force-group-allocation -o "$out/joined.o" "$out/api.o" --start-group "$@" --end-group
    "${bin}objcopy" --keep-global-symbol=gow3_uam_compile --keep-global-symbol=gow3_uam_set_safe_sched \
        --keep-global-symbol=gow3_uam_set_ldg "$out/joined.o" "$out/gow3_uam.o"
    rm -f "$out/joined.o"
}
uam() {
    local out=$ROOT/out/uam_sw2
    mkdir -p "$out"
    "${BIN}g++" $CPU -mtp=soft -fPIE -O2 -std=gnu++20 -ffunction-sections -fdata-sections -D__SWITCH__ -D__SWITCH2__ \
        -I"$(dirname "$UAM2RT_LIB")/../include" -I"$GLSLANG_SW2/include" -I"$DEVKITPRO/libounce/include" \
        -c "$ROOT/switch2/drako/gow3_uam_sw2.cpp" -o "$out/api.o"
    # one object with only the interface global: Mesa's, Rust's and glslang's names (its spv:: headers are another
    # version than SPIRV-Cross's) stay out of the port's
    join "$BIN" "$out" "$GLSLANG_SW2"/lib/*.a "$UAM2RT_LIB"
    ls -la "$out/gow3_uam.o"
}
gpulib() {
    local b=$ROOT/switch/gpulib/build_sw2
    [ -f "$b/CMakeCache.txt" ] || cmake -S "$ROOT/switch/gpulib" -B "$b" -DCMAKE_BUILD_TYPE=Release -DGOW3_SW2=ON \
        -DCMAKE_TOOLCHAIN_FILE="$DEVKITPRO/libounce/cmake/Switch2.cmake"
    make -C "$b" -j"$JOBS"
}
nro() {
    [ -f "$ROOT/switch/source/game/dispatch_table.c" ] || { echo "no switch/source/game: run scripts/pacote.py's codigo step" >&2; exit 1; }
    make -C "$ROOT/switch" GOW3_SW2=1 ORDER="${ORDER:-1}" -j"$JOBS"
    ls -la "$ROOT"/switch/GowIIINx2*.nro
}
# the shader baker (tools/aot) with the same compiler as the console's, built for the PC: same GLSL, same module bytes
preload() {
    : "${UAM2RT_HOST:=/opt/uam2rt-host}" "${GLSLANG_HOST:=/opt/glslang-host}"
    local out=$ROOT/out/uam_sw2_host hash=switch/gpulib/build_sw2
    [ -f "$ROOT/$hash/gow3_translator_hash.h" ] || { echo "no $hash/gow3_translator_hash.h: run switch2/make.sh gpulib first" >&2; exit 1; }
    mkdir -p "$out"
    "${CXX:-g++-14}" -O2 -std=gnu++20 -fPIC -I"$UAM2RT_HOST/include" -I"$GLSLANG_HOST/include" \
        -c "$ROOT/switch2/drako/gow3_uam_sw2.cpp" -o "$out/api.o"
    join "" "$out" "$GLSLANG_HOST"/lib/*.a "$UAM2RT_HOST/lib/libuam2rt.a"
    # the console names the cache by the translator's sources: the same hash, or it would refuse the PC's files
    [ -f "$ROOT/out/preload_sw2/gen/gow3_translator_hash.h" ] && ! cmp -s "$ROOT/$hash/gow3_translator_hash.h" "$ROOT/out/preload_sw2/gen/gow3_translator_hash.h" &&
        rm -rf "$ROOT/out/preload_sw2"
    (cd "$ROOT" && GOW3_SW2=1 CXX="${CXX:-g++-14}" AOT_OUT=out/preload_sw2 AOT_HASH_FROM=$hash AOT_UAM_OBJ="$out/gow3_uam.o" JOBS="$JOBS" \
        bash tools/aot/build.sh)
    [ -x "$ROOT/out/preload_sw2/gow3_aot" ] || { grep -m5 error "$ROOT/out/preload_sw2/errors.txt" >&2; exit 1; }
    ln -sf gow3_aot "$ROOT/out/preload_sw2/gow3_preload"
}
if [ $# -eq 0 ]; then set -- uam gpulib nro; fi
for step in "$@"; do echo "=== $step (JOBS=$JOBS)"; $step; done
