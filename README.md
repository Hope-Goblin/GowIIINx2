# GowIIINx2

**Play your own copy of God of War III Remastered (PS4) natively on a Nintendo Switch 2.**
A free, open-source port by [Hope Goblin](https://github.com/Hope-Goblin).

> [!TIP]
> **[Download GowIIINx2-0.18-SD.zip](https://github.com/Hope-Goblin/GowIIINx2/releases/download/v0.18-sd/GowIIINx2-0.18-SD.zip)** or choose the file ending in **`-SD.zip`** under [Release assets](https://github.com/Hope-Goblin/GowIIINx2/releases/latest).
> The SD ZIP includes the launcher and runtime. **You don't need a PC kit, Docker or a compiler.** You supply your own unpacked, decrypted PS4 game folder.

## Step by step

If you already play on this card, [back up your saves](#updating) before updating.

1. **Extract the SD ZIP to the root of your exFAT SD card.** You should see `/switch/` and `/gow3-game/` side by side. Merge the `switch` folders if prompted.
2. **Copy your entire PS4 game folder into `/gow3-game/`.** Keep its original name, either `CUSA01623` (US) or `CUSA01715` (Europe). Check the paths below before launching.
3. **Hold R** while starting an installed game to open the Homebrew Menu. Choose **GowIIINx2** and select **Play**. If asked to rebuild shaders, accept and keep the console plugged in. Press **+** to pause and resume later.

### Which folder do I use?

| Folder on the SD card | What goes there |
| --- | --- |
| `/gow3-game/` | **Your PS4 game.** Copy the whole CUSA folder here and leave it on the card. The game reads it directly. |
| `/switch/gow3/` | **The port's files.** Leave this folder as extracted. The SD ZIP already puts `game.bin`, `boot-linked.bin` and the other runtime files here. |

You can ignore **`GAME FILES GO HERE.txt`** in `/switch/gow3/`. It refers to the runtime files already included in the ZIP. Your CUSA folder goes only in `/gow3-game/`.

## Which version of the game?

Use your own copy of **God of War III Remastered for PS4**. This release targets **update 01.02**. Look for the path that matches your edition.

| PS4 edition | Expected file on the SD card |
| --- | --- |
| United States | `/gow3-game/CUSA01623/eboot.bin` |
| Europe | `/gow3-game/CUSA01715/eboot.bin` |

You should see `EXEC/` next to `eboot.bin` when you open the CUSA folder. If you see a second CUSA folder inside the first, move the inner folder up one level. Other CUSA numbers are untested.

![The GowIIINx2 start screen](docs/start-screen.jpg)

[Requirements](#what-you-need) · [Game folder](#preparing-the-game-files-yourself) · [Playing](#playing) · [Updating](#updating) · [Troubleshooting](#something-went-wrong) · [FAQ](#questions) · [Optional PC build](#making-your-game-files)

## What you need

- A Nintendo Switch 2 running [kaiHEN](https://github.com/ouncebrew/kaihen) from **November 27, 2026 or later**. Read the project's warnings before setting up homebrew.
- An **exFAT SD card** with about **52 GB free** for a direct copy, including about 50 GB for the game.
- The **SD ZIP** for a first installation. The standalone `GowIIINx2.nro` updates the launcher on an existing installation. GitHub's source code archives are for developers.

> [!WARNING]
> Keep the original Switch version, `gow3_switch.nro`, off your Switch 2 card. It can freeze the console.

## Preparing the game files yourself

Start with your own unpacked, decrypted PS4 folder. The port cannot open a `.pkg`, unpack a disc image or decrypt a game. The PS3 version is incompatible.

Copy the **whole** CUSA folder, including `eboot.bin`, `EXEC/WAD/`, `sce_module/`, `sce_sys/` and the language folders. If your game already has the update applied, keep it intact. If the update is in a separate folder such as `CUSA01715-patch`, leave that folder on the computer for the SD installation.

### A clean SD card later

Extract the complete SD ZIP again, copy your CUSA folder to `/gow3-game/` and restore `/switch/gow3/user/savedata/` from your backup. Older installations under `/switch/gow3/game/` still work. The port also reads compressed game files created by the optional PC transfer tool.

## Playing

- **Options:** press **+** and **−** together at any time: resolution, frame rate, shadows, motion blur, bloom, depth of field and more.
- **Best experience:** docked or plugged in.
- **Rapid button presses:** there is an option that helps with the "press the button many times" moments.

**How well does it run?** It aims for 60 fps at 1080p, and lowers the resolution (down to 900 lines) in heavy scenes. So far only
the first part of the game has been played, so there may be surprises later on. There can be a short pause when a video starts or
a new area loads.

## Updating

Back up `/switch/gow3/user/savedata/` before updating.
Leave your game and saves in place.

Choose **Update** on the start screen. It checks for a release when you ask, verifies the new
launcher and keeps the previous copy as `GowIIINx2.nro.old`. If the update needs other files, follow that release's instructions.

> [!NOTE]
> The built-in updater goes online. If you keep the console offline, you can copy the standalone `GowIIINx2.nro`
> into `/switch/` by hand. The updater reads `update.txt` automatically.

## Something went wrong?

| What you see | What to check |
| --- | --- |
| GowIIINx2 is missing from the Homebrew Menu | Check for `/switch/GowIIINx2.nro` at the card's root. |
| `Copy your game (the CUSA folder) into gow3-game` | Check the [edition and file path](#which-version-of-the-game). The CUSA folder must contain both `eboot.bin` and `EXEC/`. |
| `game.bin is missing` | Extract the complete `-SD.zip` again. Check for `/switch/gow3/game.bin` and `/switch/gow3/boot-linked.bin`. Keep your PS4 files in `/gow3-game/`. |
| `kaiHEN did not load game.bin` | Check that kaiHEN is from November 27, 2026 or later. |
| Missing shaders | Accept the prompt on **Play**, or choose **Shaders** and press **Y**. |
| **Shaders** says `from another version`, or objects are missing or flicker | The shader set may not match the program, and then the game doesn't use it. Choose **Shaders** and press **Y** to make it again. |
| The game closes or crashes | For diagnostics, the [source tree](switch2/kit/) includes `switch2/kit/get-logs.bat`. With OunceShell's FTP server running, it retrieves logs to `switch2/kit/out/logs`. |

Still stuck? [Open an issue](https://github.com/Hope-Goblin/GowIIINx2/issues) with the error and the last few lines of
the log. Please leave game files out of the report.

## Questions

**Where is the `-PC-kit.zip` mentioned in older instructions?** The v0.18 SD release has no separate PC kit. Download `GowIIINx2-0.18-SD.zip` and follow [Step by step](#step-by-step). It includes the files you would otherwise build on a PC.

**I already extracted the ZIP. Do I need to add anything to `/switch/gow3/`?** No. Only add your own CUSA folder to `/gow3-game/`. [Check the two folders](#which-folder-do-i-use).

**Where do I get the game?** From your own copy. We can't help with finding or extracting it.

**Does it work on the first Switch?** This one doesn't. See [OlympusPort](https://github.com/KaueSantosOFC/OlympusPort), the
Switch 1 port it is built on.

**Can I donate?** No need! If you like this port, call your grandma, give blood, or donate to your local food bank. The start
screen has thirty ideas like these, a different one each time.

## Making your game files

**Optional.** If you installed the SD ZIP, you can skip this section.

<details>
<summary>Optional PC build and Wi-Fi transfer for advanced users</summary>

These tools let you generate your own runtime files from a PS4 copy with update **01.02**.

1. Download **Source code (zip)** and the standalone **`GowIIINx2.nro`** from the [same release](https://github.com/Hope-Goblin/GowIIINx2/releases/tag/v0.18-sd). Extract the entire source tree to a short path on your PC.
2. Copy `GowIIINx2.nro` into `switch2/kit/` inside the source tree. Keep all the other source folders in place.
3. Install [Docker Desktop](https://www.docker.com/products/docker-desktop/), allow about 8 GB free on the PC and wait for **Engine running**.
4. Supply the game and update **01.02**, merged or in sibling folders. On Windows, open `switch2/kit/` and follow the steps below.

### Step 1: make your game file

Drag your **game folder** (the one with `eboot.bin`) onto **`1-make-game-file.bat`**.

It checks your copy and turns the game's program into one the Switch 2 understands. Expect 10 to 20 minutes the first time, plus the
download of the tools. You can walk away.

Is your update in a folder with another name? Open a Command Prompt in `switch2\kit` and pass both paths in this command.

```
1-make-game-file.bat "C:\path\CUSA01623" "C:\path\update"
```

You can continue when you see `Next: drag the same game folder onto 2-send-to-switch.bat.`

### Step 2: send everything to the console

1. On the Switch 2, open **OunceShell** and start its **FTP server**. It shows an address, such as `192.168.1.100:1337`.
2. On the PC, open **`console-ip.txt`** with Notepad, put that address in it, and save.
3. Drag the same **game folder** onto **`2-send-to-switch.bat`**.

It sends about 25 GB, which can take over an hour on Wi-Fi. Keep the console awake and plugged in. If the transfer stops, run the script again to resume it.

You can continue when you see `On the console: close OunceShell...`

For a card reader, copy the contents of `switch2\kit\out\sd` to the root of the SD card and place your CUSA folder in
`/gow3-game/`. For the network transfer with [OunceShell](https://github.com/kurumuz/ounceshell/), allow about 25 GB
free for the compressed files. Close OunceShell before starting the game.

### Step 3: open it and make the shaders

Hold **R** while starting an installed game. Open **GowIIINx2**, choose **Shaders** and press **Y** if required.

### Step 4: play!

Choose **Play**. If the PC ran out of memory during the build, set `JOBS=1` before running the first script again.
If the console did not answer during transfer, check `console-ip.txt`, OunceShell and the Wi-Fi connection.

### Linux and macOS

```sh
cd switch2/kit
./gowiiinx2.sh make /path/to/CUSA01623                        # add the update's folder at the end if it has another name
./gowiiinx2.sh send 192.168.1.100:1337 /path/to/CUSA01623
```

macOS has not been tried yet. Tell us how it goes!

### Optional: compress the files to save space

The large `.WAD` files can be compressed on the PC. The port reads them as they are, so you don't unpack them again.
This takes the game from about 50 GB to about 25 GB and leaves out the bonus videos. The Wi-Fi transfer above compresses the files as it sends them. To do it by hand and use a card reader, run this from the root of the
source on Linux or WSL, with Python 3 and GCC installed.

```sh
python3 scripts/pacote.py /path/to/CUSA01623 --switch2 --de jogo --ate jogo
```

If your update is in a separate folder, add `--atualizacao /path/to/update`. Your original folder isn't changed. Copy the
`gow3-game` folder from `out/jogo_sd` to the root of the SD card. It replaces the uncompressed folder, so keep only one of
them on the card. To keep the bonus videos, add `--com-bonus`.

</details>

## For developers

The [technical guide](switch2/README.md) covers the native runtime, renderer, source build and release tooling.
The port translates x86-64 code to C for the ARM processor and adapts the PS4 graphics commands for the Switch 2 GPU.
Run `switch2/tools/clean_check.sh` before submitting source changes.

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
