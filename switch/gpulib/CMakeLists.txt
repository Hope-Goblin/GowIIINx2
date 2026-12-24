# GCN shader translation for the Switch build: shadPS4's shader recompiler (GCN -> SPIR-V) and
# SPIRV-Cross (SPIR-V -> GLSL), built as one static library for devkitA64.
#   aarch64-none-elf-cmake -S switch/gpulib -B switch/gpulib/build && make -C switch/gpulib/build
cmake_minimum_required(VERSION 3.16)
project(gow3shader CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../..)
set(DEVKITPRO $ENV{DEVKITPRO})
set(SHADPS4 ${ROOT}/gpu/shadps4)
set(TP ${ROOT}/gpu/third_party)

file(GLOB_RECURSE RECOMPILER_SOURCES ${SHADPS4}/shader_recompiler/*.cpp)
file(GLOB_RECURSE SIRIT_SOURCES ${TP}/sirit/src/*.cpp)
set(SPIRV_CROSS ${ROOT}/third_party/SPIRV-Cross)
set(SPIRV_CROSS_SOURCES
    ${SPIRV_CROSS}/spirv_cross.cpp ${SPIRV_CROSS}/spirv_parser.cpp
    ${SPIRV_CROSS}/spirv_cross_parsed_ir.cpp ${SPIRV_CROSS}/spirv_cfg.cpp
    ${SPIRV_CROSS}/spirv_glsl.cpp)
file(GLOB SHIM_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/shim/*.cpp)
# Switch 2 (switch2/README.md): drako3d instead of deko3d, no OpenGL renderer
option(GOW3_SW2 "Build for the Switch 2 (libounce, drako3d)" OFF)
if(GOW3_SW2)
    set(DRAKO3D "$ENV{DRAKO3D}" CACHE PATH "a drako3d checkout, built")
    list(FILTER SHIM_SOURCES EXCLUDE REGEX "/gow3_render\\.cpp$")
    list(APPEND SHIM_SOURCES ${ROOT}/switch2/drako/gow3_render_sw2.cpp)
endif()
list(APPEND SHIM_SOURCES ${SHADPS4}/video_core/amdgpu/pixel_format.cpp ${SHADPS4}/video_core/amdgpu/tiling.cpp)
# the console's own pre-loading (A204): the community tool's steps inside the NRO (main.c's menu, [Y])
list(APPEND SHIM_SOURCES ${ROOT}/tools/aot/aot_main.cpp ${ROOT}/tools/aot/contrato.cpp) # A274: contrato.cpp, the game data configurations

add_library(gow3shader STATIC ${RECOMPILER_SOURCES} ${SIRIT_SOURCES} ${SPIRV_CROSS_SOURCES} ${SHIM_SOURCES})
# gow3_translator_hash.h: the translator's sources hashed at every build (translator_hash.cmake)
add_custom_target(translator_hash ALL
    COMMAND ${CMAKE_COMMAND} -DROOT=${ROOT} -DOUT=${CMAKE_CURRENT_BINARY_DIR}/gow3_translator_hash.h
            -P ${CMAKE_CURRENT_SOURCE_DIR}/translator_hash.cmake
    BYPRODUCTS ${CMAKE_CURRENT_BINARY_DIR}/gow3_translator_hash.h)
add_dependencies(gow3shader translator_hash)
target_include_directories(gow3shader PRIVATE
    ${CMAKE_CURRENT_BINARY_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/shim
    ${ROOT}/gpu/shim
    ${SHADPS4}
    ${TP}/gcn/include
    ${TP}/sirit/include
    ${TP}/sirit/src
    ${TP}/sirit/externals/SPIRV-Headers/include
    ${ROOT}/third_party/magic_enum/include
    ${TP}/half/include
    ${ROOT}/third_party/boost
    ${ROOT}/third_party/fmt/include
    ${SPIRV_CROSS}
    ${ROOT}/tools/aot/include_console
    ${DEVKITPRO}/portlibs/switch/include)
target_compile_definitions(gow3shader PRIVATE FMT_HEADER_ONLY NDEBUG __SWITCH__ BOOST_CONTAINER_USER_DEFINED_THROW_CALLBACKS GOW3_AOT_CONSOLE)
if(GOW3_SW2)
    target_include_directories(gow3shader BEFORE PRIVATE ${ROOT}/switch2/drako ${DRAKO3D}/include)
    target_compile_definitions(gow3shader PRIVATE GOW3_SW2)
    # gow3_dk_ext.cpp writes commands with drako3d's own writer
    set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/shim/gow3_dk_ext.cpp PROPERTIES
        COMPILE_DEFINITIONS "__DK_INTERNAL__;DK_GPU_AMPERE=1"
        COMPILE_OPTIONS "-I${DRAKO3D}/source/ampere;-I${DRAKO3D}/source/maxwell;-I${DRAKO3D}/source;-I${DRAKO3D}/build;-I${DRAKO3D}/release")
endif()
target_compile_options(gow3shader PRIVATE -O2 -ffunction-sections -fno-strict-aliasing
    -Wno-deprecated-declarations -Wno-missing-field-initializers)
