# GowIIINx2: how the Switch 2 build works

A native Switch 2 build: [libounce](https://github.com/ouncebrew/libounce) in place of libnx,
[drako3d](https://github.com/ouncebrew/drako3d) (deko3d's API for the console's Ampere GPU) in place of deko3d, and
[uam2](https://github.com/ouncebrew/uam2)'s run-time compiler in place of UAM. Everything is behind `GOW3_SW2`; the
Switch 1 build is unchanged.

## Two files

| | What is in it | Who makes it |
|---|---|---|
| `GowIIINx2.nro` | the runtime, the renderer, the shader compiler, the menus: **nothing from the game** | `make.sh nro`, published in the releases |
| `game.nro` | the player's game, translated from x86-64 to C and compiled | `game_file/build.sh`, on the player's PC, from their own copy |

The program loads the game file as kaiHEN loads a shared library (`ldrRoLoadNro`, `switch/source/game_file.c`), so it needs the kaiHEN
of November 27, 2026 or newer. `switch/include/game_file.h` says how they meet: 46 names asked of the program, a table of functions
given to it, and `GOW3_GAME_ABI`, which goes up when old game files no longer fit. The game file needs only the stock devkitA64
image (`game_file/Dockerfile`), and `game_file/check.py` loads and runs it in an emulator.

## Making a release

    switch2/make.sh nro && switch2/tools/release.sh

`out/release` then has `GowIIINx2.nro` and `update.txt`. **Both** go into the GitHub release: the start screen's Update reads
`update.txt` from the latest one (`switch/source/updater.c`) and checks the program's SHA-256 against it. `release.sh` refuses a
program that has the game's code, its shaders or pieces of its image. Raise `GOW3_BUILD` (`switch/include/build_info.h`) for each
release: that number is what Update compares.

## The game's files

**No game files are included, nor anything made from them.** The translated code, `game.nro`, `boot-linked.bin` and the shader packs
come out of your own dump, on your PC, and `.gitignore` keeps them out of the repository. Do not publish them.

**State: playable on a console**, 60 fps at 1080 lines in most of what has been played, with the resolution going down to
900 in the heavy scenes. Only the first part of the game has been tried.

    docker build -t gowiiinx2 switch2/docker
    docker run --rm -v "$PWD:/port" -v /path/to/CUSA01623:/game:ro gowiiinx2 python3 scripts/pacote.py /game --switch2

## What is different, and why

| | Switch 1 | Switch 2 |
|---|---|---|
| Large reservations (`lazy_mem.c`) | address space, backed at the first touch by the exception handler, as process code memory | one zeroed heap block each, backed from the start: kaiHEN ends the program on any CPU fault, and refuses the process memory SVCs. "Mapped" now means "holds data", which is what its readers ask |
| Crash report | exception handler | the same one, with `__nx_exception_ignoredebug` = 1 (kaiHEN keeps a debug session on the program, which takes the fault otherwise; found in bloodborne-ounce), and `boot.txt` with each start-up step |
| Order of the game's memory accesses | plain C accesses | x86's: `tools/x86_order.py`, below |
| Shaders beforehand | [Y] on the console, or the PC tool with UAM | the PC tool with the console's own compiler (`make.sh preload`), a step of the build |
| Cores | game 0-2, GPU thread and shaders among them | game 0-3, background 3, GPU thread 4, shaders, films, audio decoding and the present 5 (by the kernel's core mask) |
| Clocks | clkrst / sys-clk | never asked for: a lookup of a missing service does not return |
| Sound | audout | audren, updated every audio frame |
| Shader compiler | UAM (GLSL) | glslang to SPIR-V, then uam2rt (`drako/`) |
| Vertex `precise` | dropped, with `invariant gl_Position` | kept: uam2 does not propagate `invariant`, and the EQUAL pass needs the pre-pass's exact depth |
| Free heap | newlib's `mallinfo` and `sbrk` | `heapGetFreeSize`: the others say 0 under libounce's mimalloc, and the texture budget would shrink for ever |
| GPU timestamps, system counter | 614.4 MHz, 19.2 MHz | nanoseconds, 31.25 MHz |
| Command memory | GPU cached | GPU uncached (stale commands otherwise, as other T239 ports found) |
| Output, default resolution | 720p, 540p at 30 fps | 1080p, 900 to 1080 lines (following the GPU) at 60 fps, with bloom; textures whole (512 pixels at most before), upload slots to match |
| OpenGL renderer | fallback | not built |

## Memory order

x86 shows a core's stores to the others in order, and the game publishes data between threads with plain stores and flags.
The recompiler writes plain C accesses, which ARM may reorder: a risk the diary already names, small on the Cortex-A57
and much larger on the A78C, and one every PS4 port that runs on this console had to deal with. After the last pass
(and after the comparison with `referencia.json`) `tools/x86_order.py` makes each scalar load a load-acquire (LDAPR) and
each store a store-release, except on the thread's own stack; vector accesses stay plain, as data between those. The
runtime does its part where the GPU thread writes the labels the game polls (`hle_gnm.c`, GUEST_PUBLISH).

The cost is not measured. `ORDER=0 switch2/make.sh nro` gives `GowIIINx2_fast.nro` without it,
to compare on the console: if both are stable the difference is what this costs.

## The port's own screens

`ui_kit.c` (drawing, on the CPU), `ui_start.c` (the start screen, progress and error pages), `ui_settings.c` (the options, on
the start screen and over the game with + and -) and `ui_choice.c` (the save list). Everything in them is drawn by code; the
letters are Cinzel and Alegreya Sans (SIL OFL, `third_party/fonts`). `tools/ui_preview/run.sh` draws all of them on a PC, and
`tools/icon/run.sh` makes the icon from the same picture.

## Checks

- `test/fake_game.py` + `make.sh nro`: the whole program without a dump. `test/order_cases.c` is compiled for x86-64 and
  goes through the recompiler, `promote_regs` and `x86_order`.
- `test/fake_wad.py`: hand-written PS4 shaders in a made-up WAD, through the whole shader baker.
- `test/cache_sizes.sh`: the structures in the shader cache are the same size for the PC's and the console's compiler.

- `check-elf.sh` runs on every ELF before the NRO is made: no NAND or system-write function linked, no SVC kaiHEN
  refuses, no `cntvct_el0`, no clock or audout service.
- `test/run.sh` (in the image) takes shaders through the port's whole route on the PC. `DUMP=dir test/run.sh` does it
  with the console's own (`/switch/gow3/dump_glsl` present: they are written to `/switch/gow3/glsl`).

## Files that change behaviour, for tests (`/switch/gow3/`, empty unless said)

`dk_vs_noprecise` (faster vertex stages, risk of holes) · `tex_max_dim`, `tex_budget_mb` (a number) · `perfil` (the
sampling profiler, off here) · `ajm_nucleo1`, `quatro_hosts` (thread layout) · the rest as on the Switch 1.

## Credits

The Switch 2 layer follows [blur-nx](https://github.com/brendongl/blur-nx) (brendongl) and
[murasama](https://github.com/RAM-1EL/murasama) (RAM-1EL): the uam2rt route, audren, and the ELF checks (nand-guard,
svc_audit) are theirs or after theirs, GPL-3.0. The combined work is therefore under GPL-3.0.
