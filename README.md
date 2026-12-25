# GowIIINx2

**Play your own copy of God of War III Remastered (PS4) natively on a Nintendo Switch 2.**
A free, open-source port by [Hope Goblin](https://github.com/Hope-Goblin).

> [!TIP]
> **[Download the latest release](https://github.com/Hope-Goblin/GowIIINx2/releases/latest)** and follow the installation instructions on that page.
> Under **Assets**, choose the file ending in **`-SD.zip`**. **No compilation required.** The ZIP includes the launcher, runtime and prebuilt shaders.

1. Extract the SD ZIP to the root of your exFAT card and merge the `switch` folders if prompted.
2. Copy your own unpacked, decrypted PS4 game folder into `/gow3-game/`. Keep the whole `CUSA01623` (US) or `CUSA01715` (Europe) folder intact.
3. Hold **R** while starting an installed game to open the Homebrew Menu. Choose **GowIIINx2** and select **Play**.

The game runs directly from the card. Keep the CUSA folder there. The new SD layout has not yet been tested on hardware.

![The GowIIINx2 start screen](docs/start-screen.jpg)

**Jump to:** [What you need](#what-you-need) · [Which game version](#which-version-of-the-game) · [Preparing the files yourself](#preparing-the-game-files-yourself) · [Step by step](#step-by-step) ·
[Playing](#playing) · [Updating](#updating) · [Something went wrong?](#something-went-wrong) · [Questions](#questions)

---

## What you need

| Item | Requirement |
| --- | --- |
| Game | Your own unpacked, decrypted copy of *God of War III Remastered* for **PS4**. The included runtime uses **update 01.02**. |
| Console | A Nintendo Switch 2 running [kaiHEN](https://github.com/ouncebrew/kaihen) from **November 27, 2026 or later**. |
| Storage | An **exFAT SD card** with about **52 GB free** for the direct copy, including about 50 GB for the game. |
| Download | The [latest SD ZIP](https://github.com/Hope-Goblin/GowIIINx2/releases/latest). For version 0.17, select `GowIIINx2-0.17-SD.zip`. |

If you're new to homebrew, read the warnings on the kaiHEN project page before setting it up.

## Which version of the game

| PS4 edition | Folder | Expected file on the SD card |
| --- | --- | --- |
| United States | `CUSA01623` | `/gow3-game/CUSA01623/eboot.bin` |
| Europe | `CUSA01715` | `/gow3-game/CUSA01715/eboot.bin` |

Both editions use the same program with update 01.02. Other CUSA numbers are untested.

### In which form?

Copy the **whole game folder**, including `eboot.bin`, `EXEC/`, `sce_module/`, `sce_sys/` and the language folders.
If your copy already has the update applied, keep it intact. If your update is in a separate folder such as
`CUSA01715-patch`, leave that folder on the PC. The SD package already supplies the runtime for 01.02.

The PS3 version, disc images, encrypted copies and unopened `.pkg` files won't work.

## Preparing the game files yourself

**The port has no unpacking step.** The PS4 version has no ISO to extract on the console: the game is read straight from
the unpacked folder you put in `/gow3-game/`. You prepare that folder on your PC, once.

1. Start from an unpacked, decrypted copy of your own game. Making that copy happens outside this project, and nothing here
   can open a `.pkg` or decrypt files.
2. Check that these are directly inside the CUSA folder:

   ```
   CUSA01623/            (or CUSA01715)
   ├── eboot.bin
   ├── EXEC/
   │   └── WAD/          (about 410 .WAD files)
   ├── sce_module/       (with libc.prx and libSceFios2.prx)
   ├── sce_sys/          (with param.sfo)
   └── the language folders
   ```

3. Copy the folder to `/gow3-game/` on the SD card.

> [!IMPORTANT]
> Don't delete the CUSA folder from the SD card after installing. It isn't a leftover installer: the game reads it the
> whole time you play. The copy on your PC isn't used by the console, so whether to keep it as a backup is up to you.

### Optional: compress the files to save space

The large `.WAD` files can be compressed on the PC. The port reads them as they are, so you don't unpack them again.
This takes the game from about 50 GB to about 25 GB and leaves out the bonus videos. The network transfer under
[For developers](#for-developers) does it as it sends. To do it by hand and use a card reader, run this from the root of the
source on Linux or WSL, with Python 3 and GCC installed:

```sh
python3 scripts/pacote.py /path/to/CUSA01623 --switch2 --de jogo --ate jogo
```

If your update is in a separate folder, add `--atualizacao /path/to/update`. Your original folder isn't changed. Copy the
`gow3-game` folder from `out/jogo_sd` to the root of the SD card. It replaces the uncompressed folder, so keep only one of
them on the card. To keep the bonus videos, add `--com-bonus`.

## Step by step

### Before you start

Back up any existing saves in `/switch/gow3/savedata/`. If you're updating an older installation, see [Updating](#updating).

### Copy the SD package

1. Open the [latest release](https://github.com/Hope-Goblin/GowIIINx2/releases/latest) and select the asset ending in **`-SD.zip`**.
   The standalone `GowIIINx2.nro` and `update.txt` support the updater. GitHub's source archives are for developers.
2. Extract the contents directly to the SD card. If your extractor creates a folder named after the ZIP, move the two
   folders **inside** it to the card's root. Merge `switch` with any existing folder of that name.
3. Copy your game into `/gow3-game/`. Check these paths before putting the card back in the console.

| Path | What you should see |
| --- | --- |
| `/switch/GowIIINx2.nro` | The launcher |
| `/switch/gow3/` | `game.bin`, `boot-linked.bin` and the other runtime and shader files from the ZIP |
| `/gow3-game/CUSA01715/` or `/gow3-game/CUSA01623/` | The game folder with `eboot.bin` and `EXEC/` directly inside |

### Launch the game

Hold **R** while opening an installed game. This gives the Homebrew Menu the application memory it needs.
Choose **GowIIINx2**, then **Play**. There's no separate console installation.

If the launcher reports missing shaders, open **Shaders** and press **Y**. Keep the console plugged in while it works.
Press **+** to pause and resume later.

> [!WARNING]
> Keep the original Switch version, `gow3_switch.nro`, off your Switch 2 card. It can freeze the console.

### A clean SD card later

Extract the latest SD ZIP, copy your CUSA folder again and restore `/switch/gow3/savedata/` from your backup.
An older installation under `/switch/gow3/game/` still works. The port also reads the compressed game files created by
the optional PC transfer tool.

## Playing

- **Options:** press **+** and **−** together at any time: resolution, frame rate, shadows, motion blur, bloom, depth of field and more.
- **Best experience:** docked or plugged in.
- **Rapid button presses:** there is an option that helps with the "press the button many times" moments.

**How well does it run?** It aims for 60 fps at 1080p, and lowers the resolution (down to 900 lines) in heavy scenes. So far only
the first part of the game has been played, so there may be surprises later on. There can be a short pause when a video starts or
a new area loads.

## Updating

Back up `/switch/gow3/savedata/` before updating. For a full update, extract the new SD ZIP over the existing folders.
Leave your game and saves in place.

For a launcher-only update, choose **Update** on the start screen. It checks for a release when you ask, verifies the new
launcher and keeps the previous copy as `GowIIINx2.nro.old`. If the update needs other files, follow that release's instructions.

> [!NOTE]
> The built-in updater goes online. If you keep the console offline, you can copy the standalone `GowIIINx2.nro`
> into `/switch/` by hand. The updater reads `update.txt` automatically.

## Something went wrong?

| What you see | What to check |
| --- | --- |
| GowIIINx2 is missing from the Homebrew Menu | Check for `/switch/GowIIINx2.nro` at the card's root. |
| `Copy your game (the CUSA folder) into gow3-game` | Check the [edition and file path](#which-version-of-the-game). The CUSA folder must contain both `eboot.bin` and `EXEC/`. |
| `game.bin is missing` | Extract the full SD ZIP again. Confirm that `/switch/gow3/game.bin` exists. |
| `kaiHEN did not load game.bin` | Check that kaiHEN is from November 27, 2026 or later. |
| Missing shaders | Choose **Shaders** and press **Y**. |
| **Shaders** says `from another version`, or objects are missing or flicker | The shader set may not match the program, and then the game doesn't use it. Choose **Shaders** and press **Y** to make it again. |
| The game closes or crashes | For diagnostics, the optional source kit includes `switch2/kit/get-logs.bat`. With OunceShell's FTP server running, it retrieves logs to `switch2/kit/out/logs`. |

Still stuck? [Open an issue](https://github.com/Hope-Goblin/GowIIINx2/issues) with the error and the last few lines of
the log. Please leave game files out of the report.

## Questions

**Do I need to build anything?** No. The [SD ZIP](https://github.com/Hope-Goblin/GowIIINx2/releases/latest) includes the
prebuilt program. You supply the PS4 game folder and keep it on the card.

**Where do I get the game?** From your own copy. We can't help with finding or extracting it.

**Does it work on the first Switch?** This one doesn't. See [OlympusPort](https://github.com/KaueSantosOFC/OlympusPort), the
Switch 1 port it is built on.

**Can I donate?** No need! If you like this port, call your grandma, give blood, or donate to your local food bank. The start
screen has thirty ideas like these, a different one each time.

## For developers

The [technical guide](switch2/README.md) covers the native runtime, renderer, source build and release tooling.
The port translates x86-64 code to C for the ARM processor and adapts the PS4 graphics commands for the Switch 2 GPU.
Run `switch2/tools/clean_check.sh` before submitting source changes.

<details>
<summary>Optional PC build and compressed network transfer</summary>

These steps are for people who want to generate their own files. Players using the SD ZIP can skip this section.

1. Download the source via **Code → Download ZIP**. Extract it to a short path such as `C:\GowIIINx2`.
2. Install [Docker Desktop](https://www.docker.com/products/docker-desktop/), allow about 8 GB free on the PC and wait for **Engine running**.
3. Put the standalone [`GowIIINx2.nro`](https://github.com/Hope-Goblin/GowIIINx2/releases/latest) in `switch2\kit`.
4. For this build, supply both the game and update **01.02**, merged or in sibling folders. Open `switch2\kit`.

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

</details>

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
