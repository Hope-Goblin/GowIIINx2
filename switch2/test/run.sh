#!/bin/bash
# In the image: SPIR-V of each shader here through the port's route to a Switch 2 module. DUMP=dir: also every *.glsl there
# (the console's sdmc:/switch/gow3/glsl, written with dump_glsl)
set -uo pipefail
cd "$(dirname "$0")"; T=$(mktemp -d); X=../../third_party/SPIRV-Cross
g++ -w -O1 -std=c++20 -I$X -o $T/t glsl_test.cpp $X/spirv_{glsl,cross,parser,cross_parsed_ir,cfg}.cpp || exit 1
fail=0; n=0
one() { # source stage-ext
    local stage; case $2 in vert) stage=vert;; frag) stage=frag;; geom) stage=geom;; comp) stage=comp;; esac
    $T/t "$1" $T/o.$2 || return 1
    glslangValidator -V --target-env vulkan1.1 --auto-map-locations -S $2 $T/o.$2 -o $T/o.spv > $T/log 2>&1 || { cat $T/log; cp $T/o.$2 /tmp/failed.$2; return 1; }
    uam2 -s $stage -o $T/o.dksh ${ASM:+-a $T/o.asm} $T/o.spv > $T/log 2>&1 || { cat $T/log; return 1; }
    [ -s $T/o.dksh ]
}
for f in *.vert *.frag *.comp; do
    e=${f##*.}; glslangValidator -V --target-env vulkan1.1 -S $e $f -o $T/in.spv > $T/log || { cat $T/log; exit 1; }
    n=$((n+1)); one $T/in.spv $e && echo "ok   $f $(stat -c%s $T/o.dksh) bytes" || { echo "FAIL $f"; fail=1; }
    [ -n "${ASM:-}" ] && cp $T/o.asm $ASM/$f.asm && cp $T/o.$e $ASM/$f.glsl
done
for f in renderer/*.glsl ${DUMP:+$DUMP/*.glsl}; do
    case $f in *vs.glsl) e=vert;; *ps.glsl) e=frag;; *gs.glsl) e=geom;; *cs.glsl) e=comp;; *) continue;; esac
    n=$((n+1)); one $f $e && echo "ok   $f" || { echo "FAIL $f"; fail=1; }
done
echo "$n shaders, $([ $fail = 0 ] && echo all compiled || echo FAILURES)"; exit $fail
