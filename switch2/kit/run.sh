#!/bin/bash
# Run inside the image of switch2/game_file by the kit's .bat files and gowiiinx2.sh. /src: the repository, read-only; /port: a copy
# of it, where the build goes (a Docker volume); /game and /update: the dump, read-only; /result: the kit's out folder.
#   run.sh build | send <ip> | logs <ip>
# JOBS=n: compilers at once.
set -euo pipefail
export PYTHONUTF8=1 OLYMPUS_LANG=en
mode=${1:-}; shift || true
SD=/result/sd/switch/gow3
say() { echo; echo "=== $*"; }
# the full log of a build that stopped, where it can be found
trap 'rc=$?; if [ $rc != 0 ] && [ "$mode" = build ] && [ -s /port/out/gerar.log ]; then cp /port/out/gerar.log /result/build-log.txt; echo "The full log is out\\build-log.txt (no game data in it)."; fi' EXIT

sources() { # what the game file is made with, brought to /port: by content, so that what did not change is not compiled again
    cd /src
    find scripts gerar.py switch/include switch/source switch2 tools third_party/lz4 -type f -not -path "switch/source/game/*" -not -path "switch2/kit/out/*" -print0 |
        while IFS= read -r -d '' f; do
            cmp -s "$f" "/port/$f" || { mkdir -p "/port/$(dirname "$f")"; cp "$f" "/port/$f"; }
        done
    cd /port
}

build() {
    local upd=() eboot=/game/eboot.bin
    if [ -d /update ]; then
        upd=(--atualizacao /update)
        [ ! -f /update/eboot.bin ] || eboot=/update/eboot.bin
    fi
    python3 switch2/kit/check.py /game $([ -d /update ] && echo /update)
    # translated once for each copy of the game and set of tools; the tools also read which functions switch/source calls
    local key; key=$( (sha256sum < "$eboot"; find scripts switch2/tools switch/source switch/include -type f -not -path "switch/source/game/*" -print0 | sort -z | xargs -0 cat | sha256sum) | sha256sum | cut -d' ' -f1)
    if [ "$(cat out/translated 2>/dev/null)" != "$key" ]; then
        say "1 of 2: translating your game (a few minutes)"
        python3 scripts/pacote.py /game "${upd[@]}" --switch2 --ate codigo
        echo "$key" > out/translated
    fi
    say "2 of 2: compiling it for the Switch 2 (the long step the first time)"
    bash switch2/game_file/build.sh
    gcc -O2 -w -Ithird_party/lz4 -o out/wadz_pack tools/wadz/wadz_pack.c switch/source/wadz.c third_party/lz4/lz4.c third_party/lz4/lz4hc.c -lpthread
    mkdir -p "$SD"
    cp out/game.nro "$SD/game.bin"; cp out/boot-linked.bin /opt/recipes/recipes-hash2-aes.bin "$SD/"
    program
    mkdir -p /result/sd/gow3-game
    printf 'Copy your game folder here as it is, with its own name (CUSA01623 or CUSA01715): about 50 GB.\r\nThe folder with the update is not needed on the console.\r\n' > "/result/sd/gow3-game/PUT YOUR GAME FOLDER HERE.txt"
    say "Done. switch2/kit/out/sd has what goes to the root of the SD card"
}

program() { # the port itself, from the release: beside the folder, not in it
    rm -f "$SD/GowIIINx2.nro"
    cp /src/switch2/kit/GowIIINx2.nro "$SD/../" 2>/dev/null || cp /src/GowIIINx2.nro "$SD/../" 2>/dev/null || [ -f "$SD/../GowIIINx2.nro" ] ||
        echo "    note: GowIIINx2.nro is not in switch2/kit. Take it from the release and copy it to /switch yourself."
}

send() {
    [ -f "$SD/game.bin" ] || { echo "Nothing made yet: run step 1 first."; exit 1; }
    program
    python3 switch2/kit/console.py send "$1" /result $([ -d /game ] && echo /game) $([ -d /update ] && echo /update)
}

sources
case $mode in
    build) build;;
    send) send "$@";;
    logs) python3 switch2/kit/console.py logs "$1" /result;;
    *) echo "unknown: $mode" >&2; exit 2;;
esac
