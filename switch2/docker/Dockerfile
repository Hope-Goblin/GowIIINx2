# The whole Switch 2 (kaiHEN) toolchain for this port, in one image:
#   docker build -t gowiiinx2 switch2/docker
# Nothing from the game is in it. Pinned to the revisions this port was compiled with (2026-12-22).

# --- devkitPro with libounce, OunceVK and libkaihen (ouncebrew/ounce-devkit's own installer)
FROM devkitpro/devkita64:latest@sha256:1fc388c3a0d34bd2045a6dadcb1020e069d5f876a187fd705de14b4440c00282 AS dkp
RUN dkp-pacman -Sy --noconfirm devkitA64 \
 && git clone -q https://github.com/ouncebrew/ounce-devkit /tmp/od \
 && git -C /tmp/od checkout -q 707bcc9f2ce4042bd34eff03b6d3f7eb2670aa2b \
 && sh /tmp/od/install.sh

FROM ubuntu:24.04@sha256:541f4bc68ba6724c7bbf055e3f8e9fd1be134f690a5521a22e7904249ed82f09
ENV DEBIAN_FRONTEND=noninteractive DEVKITPRO=/opt/devkitpro \
    CARGO_HOME=/opt/cargo RUSTUP_HOME=/opt/rustup \
    PATH=/opt/py/bin:/opt/cargo/bin:/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin
RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential git curl ca-certificates cmake ninja-build pkg-config zstd xz-utils \
    clang-20 libclang-20-dev llvm-20-dev libclang-cpp20-dev \
    python3 python3-pip python3-venv python3-mako python3-yaml python3-ply \
    flex bison glslang-tools spirv-tools libdrm-dev libexpat1-dev libzstd-dev zlib1g-dev \
 && rm -rf /var/lib/apt/lists/* \
 && python3 -m venv --system-site-packages /opt/py \
 && /opt/py/bin/pip install --no-cache-dir 'meson>=1.7' iced-x86==1.21.0
COPY --from=dkp /opt/devkitpro /opt/devkitpro

# --- drako3d: deko3d's API for the Switch 2 GPU, with this port's changes: compute queues that run out of command memory
# get more instead of ending the program, and a thread of its own for the present
COPY drako3d-gow3.patch /tmp/drako3d-gow3.patch
RUN git clone -q https://github.com/ouncebrew/drakotools /opt/src/drakotools \
 && git -C /opt/src/drakotools checkout -q 6569f54518b6cea88ef59c1b9486b3d163d31313 \
 && cd /opt/src/drakotools && meson setup b && ninja -C b \
 && find b -maxdepth 2 -type f -name 'drako*' -perm -u+x -exec cp {} /usr/local/bin/ \; \
 && git clone -q https://github.com/ouncebrew/drako3d /opt/drako3d \
 && git -C /opt/drako3d checkout -q 7ee3311e7ae37d00ce0a40429d74455b90400a3a \
 && git -C /opt/drako3d apply /tmp/drako3d-gow3.patch \
 && make -C /opt/drako3d -j"$(nproc)" && test -f /opt/drako3d/lib/libdrako3d.a

# --- glslang for the console (GLSL -> SPIR-V), without its optimizer
RUN git clone -q --depth 1 --branch 15.1.0 https://github.com/KhronosGroup/glslang /opt/src/glslang \
 && cmake -S /opt/src/glslang -B /opt/src/glslang/b2 -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/libounce/cmake/Switch2.cmake -DCMAKE_INSTALL_PREFIX=/opt/glslang-sw2 \
    -DBUILD_SHARED_LIBS=OFF -DENABLE_OPT=OFF -DENABLE_HLSL=OFF -DGLSLANG_TESTS=OFF \
    -DENABLE_GLSLANG_BINARIES=OFF -DENABLE_SPVREMAPPER=OFF -DENABLE_CTEST=OFF -DGLSLANG_ENABLE_INSTALL=ON \
 && ninja -C /opt/src/glslang/b2 install && test -f /opt/glslang-sw2/lib/libglslang.a

# --- uam2: the shader compiler, for the PC and (libuam2rt) for the console
RUN curl -sSf https://sh.rustup.rs | sh -s -- -y --profile minimal --default-toolchain 1.97.1 -c rust-src -c rustfmt \
 && cargo install --locked bindgen-cli cbindgen
ENV LIBCLANG_PATH=/usr/lib/llvm-20/lib CLANG_PATH=/usr/bin/clang-20
RUN git clone -q https://github.com/ouncebrew/uam2 /opt/uam2 \
 && git -C /opt/uam2 checkout -q 57adc81037550ed5c03bf31610fcfe2cc5db74f6 \
 && cd /opt/uam2 && meson setup build -Dbuildtype=release -Db_ndebug=true && ninja -C build \
 && ln -s /opt/uam2/build/source/uam2 /usr/local/bin/uam2 \
 && bash cross/rust/build-std-sysroot.sh \
 && meson setup build-switch2 --cross-file cross/switch2.cross -Druntime=true && ninja -C build-switch2 install \
 && test -f /opt/devkitpro/portlibs/switch2/lib/libuam2rt.a

# --- the same compiler as a library for the PC, for the shader baker (switch2/make.sh preload): glslang and uam2rt.
# source/horizon.c only stands in for libc functions the console lacks. Its last link fails under ninja (meson adds the PC's
# system libraries to an object that must leave them out) and is done again without them.
RUN apt-get update && apt-get install -y --no-install-recommends g++-14 && rm -rf /var/lib/apt/lists/* \
 && cmake -S /opt/src/glslang -B /opt/src/glslang/bh -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/opt/glslang-host \
    -DBUILD_SHARED_LIBS=OFF -DENABLE_OPT=OFF -DENABLE_HLSL=OFF -DGLSLANG_TESTS=OFF -DENABLE_GLSLANG_BINARIES=OFF \
    -DENABLE_SPVREMAPPER=OFF -DENABLE_CTEST=OFF -DGLSLANG_ENABLE_INSTALL=ON \
 && ninja -C /opt/src/glslang/bh install \
 && cd /opt/uam2 && echo 'typedef int uam2_pc_unit;' > source/horizon.c \
 && meson setup build-pcrt -Druntime=true -Dbuildtype=release -Db_ndebug=true \
 && { ninja -C build-pcrt -k 0 > /tmp/pcrt.log || true; } \
 && cmd=$(ninja -C build-pcrt -t commands source/uam2rt.o | tail -1 | tr ' ' '\n' | grep -vE '^(/usr/lib/|/lib/|-l)|\.so' | tr '\n' ' ') \
 && (cd build-pcrt && sh -c "$cmd") && mkdir -p /opt/uam2rt-host/lib /opt/uam2rt-host/include \
 && sh source/package_runtime.sh objcopy ar build-pcrt/source/uam2rt.o /opt/uam2rt-host/lib/libuam2rt.a \
    --keep-global-symbol=uam2rt_init --keep-global-symbol=uam2rt_exit --keep-global-symbol=uam2rt_compile_spirv \
 && cp include/uam2rt.h /opt/uam2rt-host/include/ && rm -rf build-pcrt

# GOW3rehooked's shader recipes (GPL-2.0-or-later: hashes and register values, no game data)
RUN mkdir -p /opt/recipes && curl -sSfL -o /opt/recipes/recipes-hash2-aes.bin \
    https://raw.githubusercontent.com/cuesta4/GOW3rehooked/e440a67/assets/shader_cache/recipes-hash2-aes.bin \
 && echo "2260976965f5e4b97fd624178473b7f2eb48be59486719190dbbd10aac7b85d7  /opt/recipes/recipes-hash2-aes.bin" | sha256sum -c

ENV DRAKO3D=/opt/drako3d UAM2RT_LIB=/opt/devkitpro/portlibs/switch2/lib/libuam2rt.a GLSLANG_SW2=/opt/glslang-sw2
WORKDIR /port
