#!/bin/bash
# In the image, after make.sh gpulib and preload: the shader cache made on the PC holds the translator's structures as they
# are in memory, and its version has their sizes. Same sizes and offsets for both compilers, or the console ignores it.
set -euo pipefail
cd "$(dirname "$0")/../.."; T=$(mktemp -d); BIN=${DEVKITPRO:-/opt/devkitpro}/devkitA64/bin/aarch64-none-elf-
cat > $T/s.cpp <<'C'
#include <cstddef>
#include "gow3_shader_internal.h"
#include "shader_recompiler/frontend/fetch_shader.h"
#include "shader_recompiler/info.h"
#include "shader_recompiler/runtime_info.h"
#include "shader_recompiler/backend/bindings.h"
#include "video_core/amdgpu/regs.h"
#define SIZE(n, T) extern "C" { char size_##n[sizeof(T)]; char align_##n[alignof(T)]; }
SIZE(InfoPersistent, Shader::InfoPersistent)
SIZE(RuntimeInfo, Shader::RuntimeInfo)
SIZE(Bindings, Shader::Backend::Bindings)
SIZE(VertexAttribute, Shader::Gcn::VertexAttribute)
SIZE(TextureSlot, Gow3::TextureSlot)
SIZE(BufferResource, Shader::BufferResource)
SIZE(ImageResource, Shader::ImageResource)
SIZE(SamplerResource, Shader::SamplerResource)
SIZE(Regs, AmdGpu::Regs)
C
F=switch/gpulib/build_sw2/CMakeFiles/gow3shader.dir/flags.make
get() { sed -n "s/^$1 = //p" $F; }
"${BIN}g++" $(get CXX_DEFINES) $(get CXX_INCLUDES) $(get CXX_FLAGS) -w -c $T/s.cpp -o $T/console.o
GOW3_SW2=1 AOT_PRINT_FLAGS=1 AOT_HASH_FROM=switch/gpulib/build_sw2 AOT_OUT=out/preload_sw2 bash tools/aot/build.sh > $T/flags
"${CXX:-g++-14}" $(cat $T/flags) -c $T/s.cpp -o $T/pc.o
for o in console pc; do "${BIN}nm" -S --defined-only $T/$o.o 2>/dev/null | awk '/ (size|align)_/{print $4, $2}' | sort > $T/$o.txt; done
[ -s $T/pc.txt ] || nm -S --defined-only $T/pc.o | awk '/ (size|align)_/{print $4, $2}' | sort > $T/pc.txt
if diff $T/console.txt $T/pc.txt; then echo "cache_sizes: $(wc -l < $T/pc.txt) sizes, the same on the console and the PC"; else echo "cache_sizes: DIFFERENT: the console would ignore the PC's cache" >&2; exit 1; fi
