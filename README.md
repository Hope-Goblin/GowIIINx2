# GowIIINx2

**Play your own copy of God of War III Remastered (PS4) natively on a Nintendo Switch 2.**
A free, open-source port by [Hope Goblin](https://github.com/Hope-Goblin).

![The GowIIINx2 start screen](docs/start-screen.jpg)

Welcome! This is not an emulator: your copy of the game is turned into a real Switch 2 program. You don't need to know how to
program. If you can drag a folder onto a file, you can do this. Take your time, and [ask for help](#something-went-wrong) if you
get stuck.

> **There are no game files here.** The download has only our own code. The game itself comes from your own copy, on your own PC, with
> the steps below. Please don't share what you make from it.

**Jump to:** [What you need](#what-you-need) · [Which game version](#which-version-of-the-game) · [Step by step](#step-by-step) ·
[Playing](#playing) · [Updating](#updating) · [Something went wrong?](#something-went-wrong) · [Questions](#questions)

---

## What you need

| | |
|---|---|
| **The game** | *God of War III Remastered* for **PS4**, with **update 01.02** ([which editions work](#which-version-of-the-game)) |
| **The console** | A Nintendo Switch 2 that already runs [kaiHEN](https://github.com/ouncebrew/kaihen) homebrew, the version of **November 27, 2026 or newer** |
| **On the console** | [OunceShell](https://github.com/kurumuz/ounceshell/), to receive the files over Wi-Fi (it comes with kaiHEN), and about **25 GB free** on the SD card |
| **The PC** | Windows, Linux or macOS with [Docker Desktop](https://www.docker.com/products/docker-desktop/) and about **8 GB free** |

New to homebrew? Set up kaiHEN first, following its own page, and read its warnings: it is young software with full access to
your console. This project can't help with that part.

## Which version of the game

You need **the game and its update**. Without the update, it stops at the first step.

| Edition | Base game | Update | Works? |
|---|---|---|---|
| United States | **CUSA01623** | **01.02** | ✅ Yes |
| Europe | **CUSA01715** | **01.02** | ✅ Yes |
| Any other CUSA number | | | ⚠️ Not tested. You can try: it warns you, then carries on |

With update 01.02, the US and European editions contain exactly the same program.

**These won't work:** the PS3 game, the base game without update 01.02, and `.pkg` files or encrypted copies (they must be extracted
and decrypted first).

### In which form?

| You have | Accepted | What to do with it |
|---|---|---|
| **The unpacked, decrypted game folder**, with update 01.02 already in it | ✅ **Yes** | Use the folder as it is |
| **The unpacked game folder, and the update in a folder of its own** | ✅ **Yes** | Keep both side by side, such as `CUSA01715` and `CUSA01715-patch` |
| The game without update 01.02 | ❌ No | Get the update too |
| `.pkg` files, or an encrypted copy (`eboot.bin` cannot be read) | ❌ No | They have to be unpacked and decrypted first. We can't help with that |
| A disc image (`.iso`) | ❌ No | The PS4 game is not used in that form |

On the SD card the same folder works in two ways: **as it is** (about 50 GB), or **compressed** by step 2 (about 24 GB). Either way it
goes into the folder `gow3-game` at the root of the card, with the name it has: `gow3-game/CUSA01715/eboot.bin`, for example.

Your copy should be a folder like this one:

```
CUSA01623/             (or CUSA01715)
├── eboot.bin          the program, decrypted
├── sce_module/        libc.prx and libSceFios2.prx
├── sce_sys/           param.sfo
├── EXEC/              the game's data, the biggest part
└── ENGLISH/ ...       the language folders
```

The update can already be applied (one folder), or be in a folder of its own beside the game, such as `CUSA01623-patch`.

**Not sure if yours is right?** Just try: step 1 checks your folder and tells you in plain words if something is missing.

## Step by step

### Before you start

1. Install [Docker Desktop](https://www.docker.com/products/docker-desktop/), open it, and wait until it says **Engine running**.
2. Download this project: the green **Code** button at the top of this page, then **Download ZIP**. Extract it to a short path, such
   as `C:\GowIIINx2`.
3. Download **`GowIIINx2.nro`** from the [latest release](https://github.com/Hope-Goblin/GowIIINx2/releases/latest), and put it in
   the folder **`switch2\kit`** of what you extracted. *No release there yet? Then build it yourself, with your game:
   [switch2/README.md](switch2/README.md) has the two commands. They make the whole package, so you can skip step 1.*
4. Open that folder, `switch2\kit`. Everything you need to click is there.

*On Linux or macOS? The steps are the same, with [one script](#linux-and-macos) in place of the `.bat` files.*

### Step 1: make your game file

Drag your **game folder** (the one with `eboot.bin`) onto **`1-make-game-file.bat`**.

It checks your copy and turns the game's program into one the Switch 2 understands. Expect 10 to 20 minutes the first time, plus the
download of the tools. You can walk away.

Is your update in a folder with another name? Open a Command Prompt in `switch2\kit` and give it both:

```
1-make-game-file.bat "C:\path\CUSA01623" "C:\path\update"
```

✅ *Done when it says* `Next: drag the same game folder onto 2-send-to-switch.bat.`

### Step 2: send everything to the console

1. On the Switch 2, open **OunceShell** and start its **FTP server**. It shows an address, such as `192.168.1.100:1337`.
2. On the PC, open **`console-ip.txt`** with Notepad, put that address in it, and save.
3. Drag the same **game folder** onto **`2-send-to-switch.bat`**.

It sends about 25 GB, which can take over an hour on Wi-Fi. Keep the console awake and plugged in. If it gets cut, run it again:
it goes on from where it stopped.

✅ *Done when it says* `On the console: close OunceShell...`

**Rather use a card reader?** Copy what is inside `switch2\kit\out\sd` to the root of the SD card, and your game folder, as it is, into
`gow3-game` there. The card should then look like this:

```
SD card
├── switch
│   ├── GowIIINx2.nro
│   └── gow3/              game.bin, boot-linked.bin and the rest that step 1 made
└── gow3-game
    └── CUSA01715/         your game folder (or CUSA01623), about 50 GB
```

### Step 3: open it and make the shaders

1. Close OunceShell.
2. **Hold R** while starting any installed game. The Homebrew Menu opens instead. *(Don't open it from the album: there is too little
   memory there.)*
3. Pick **GowIIINx2**, go to **Shaders**, and press **Y**.

Shaders are small programs that draw the game's effects. The console makes them once, from your own game. Leave it plugged in until it
finishes. You can stop at any time with **+**, and it goes on from there later.

*In a hurry? You can skip this and press Play. The game works, but it stops for a moment each time a new effect appears.*

### Step 4: play!

Choose **Play**. That's it. Enjoy!

> 🛑 **Never start a Switch 1 version of this port on a Switch 2** (`gow3_switch.nro`). It can leave the console on a black screen
> until you force it off. Don't keep it on the same SD card.

### A clean SD card later

You make your game file only once. To install again, on this card or a new one, no PC tools are needed, only copying:

1. Copy `GowIIINx2.nro` into `switch`, and `game.bin`, `boot-linked.bin` and, if you have them, the shader files (`tcache_aot.*`,
   `dksh_pack.*`, `recipes-hash2-aes.bin`, `modules.zst`) into `switch/gow3`. Keep them somewhere safe for this.
2. Copy your **game folder** as it is (about 50 GB) into `gow3-game` at the root of the card. Its name does not matter. If your update
   is in a folder of its own, leave it on the PC: step 1 has already put it in your game file.

Builds before 17 used `switch/gow3/game`. A game that is there still works.

`2-send-to-switch.bat` compresses the big files to save space (about 24 GB in all). The game reads both kinds, so plain copies
work just as well. Your saved games are in the `savedata` folder inside `switch/gow3`: copy it before you wipe a card.

### Linux and macOS

```sh
cd switch2/kit
./gowiiinx2.sh make /path/to/CUSA01623                        # add the update's folder at the end if it has another name
./gowiiinx2.sh send 192.168.1.100:1337 /path/to/CUSA01623
```

macOS has not been tried yet. Tell us how it goes!

## Playing

- **Options:** press **+** and **−** together at any time: resolution, frame rate, shadows, motion blur, bloom, depth of field and more.
- **Best experience:** docked or plugged in.
- **Rapid button presses:** there is an option that helps with the "press the button many times" moments.

**How well does it run?** It aims for 60 fps at 1080p, and lowers the resolution (down to 900 lines) in heavy scenes. So far only
the first part of the game has been played, so there may be surprises later on. There can be a short pause when a video starts or
a new area loads.

## Updating

Choose **Update** on the start screen. It looks for a newer version here, and only when you ask it to. If there is one, it downloads
it, checks it, and puts it in place. Your game, shaders and saves stay as they are, and the old version is kept beside the new one as
`GowIIINx2.nro.old`.

> ⚠️ This takes your console online. Consoles with homebrew can be banned from Nintendo's online services. If you keep yours
> offline, download the new `GowIIINx2.nro` on a PC and copy it over the old one in `/switch/` instead.

Once in a while a new version may need step 1 again. It tells you before it updates.

## Something went wrong?

| What you see | What to do |
|---|---|
| `Docker Desktop is not running` | Open Docker Desktop, wait for **Engine running**, and try again |
| `There is no eboot.bin` | Drag the folder that has `eboot.bin` directly inside it |
| `PROBLEM` next to a line about your copy | That line says what is missing. Compare it with [the editions that work](#which-version-of-the-game) |
| The PC runs out of memory in step 1 | In a Command Prompt, type `set JOBS=1`, then run `1-make-game-file.bat` from there |
| `The console did not answer` | Check the address in `console-ip.txt`, that the FTP server is open, and that both are on the same Wi-Fi |
| `Copy your game (the CUSA folder) into gow3-game` | It is not on the card yet, or it is an update without the game. There has to be `gow3-game/CUSA01715/eboot.bin`, with the folder `EXEC` beside it |
| `game.bin is missing` | Do steps 1 and 2 again: that is your game file |
| `kaiHEN did not load game.bin` | Update kaiHEN |
| The game closes or crashes | Open OunceShell's FTP server and run **`get-logs.bat`**. The logs go to `switch2\kit\out\logs` |

Still stuck? [Open an issue](https://github.com/Hope-Goblin/GowIIINx2/issues) and tell us which step you were on, with the last
lines of the window or the logs. Please never attach `game.bin`, `boot-linked.bin` or any game file.

## Questions

**Why do I have to make a file? Can't you share it?** `game.bin` is the game's own code, which isn't ours to give away.
`GowIIINx2.nro` is entirely ours, so that one you can download.

**Where do I get the game?** From your own copy. We can't help with finding or extracting it.

**Does it work on the first Switch?** This one doesn't. See [OlympusPort](https://github.com/KaueSantosOFC/OlympusPort), the
Switch 1 port it is built on.

**Can I donate?** No need! If you like this port, call your grandma, give blood, or donate to your local food bank. The start
screen has thirty ideas like these, a different one each time.

## For developers

How it works, how to build it and how to make a release: [switch2/README.md](switch2/README.md). In short: the game's x86-64 code is
translated to C and compiled for the console's ARM processor, a native runtime takes the place of the PS4's libraries, and the
game's graphics commands and shaders are translated for the console's GPU. Improvements are welcome. Run
`switch2/tools/clean_check.sh` before you publish a change: it makes sure nothing from the game slipped in.

## Thank you

GowIIINx2 stands on the work of many people:

- [OlympusPort](https://github.com/KaueSantosOFC/OlympusPort) by KaueSantosOFC, the Switch 1 port this one is built on
  ([its README](docs/olympusport/README.md)).
- [SpartanPort](https://github.com/FelipePrado0/SpartanPort) by Felipe Prado, where OlympusPort comes from.
- [GOW3rehooked](https://github.com/cuesta4/GOW3rehooked) by cuesta4, and [shadPS4](https://github.com/shadps4-emu/shadPS4), for
  the shader work.
- [blur-nx](https://github.com/brendongl/blur-nx) by brendongl, [murasama](https://github.com/RAM-1EL/murasama) by RAM-1EL and
  bloodborne-ounce by cpypwn, for lighting the way on Switch 2.
- [ouncebrew](https://github.com/ouncebrew), for kaiHEN, libounce, drako3d and uam2.

The full list is in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## License

[GPL-3.0](LICENSE.GPL-3.0) as a whole; the parts from OlympusPort are GPL-2.0-or-later ([LICENSE](LICENSE)).

Not affiliated with Sony Interactive Entertainment, Santa Monica Studio or Nintendo. God of War is a trademark of Sony Interactive
Entertainment.
