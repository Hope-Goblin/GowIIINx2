#!/bin/bash
# switch2/tools/clean_check.sh: what git would publish holds nothing made from the game. Exits 1 with the list otherwise.
cd "$(dirname "$0")/../.." || exit 1
bad=0; say() { echo "NOT CLEAN: $*"; bad=1; }
while IFS= read -r -d '' f; do
    [ -f "$f" ] || continue
    case $f in
        switch/source/game/*|switch/source/game_*/*|*boot-linked*|*tcache_aot*.bin|*tcache_aot*.idx|*dksh_pack*.bin|*dksh_pack*.idx|*.nro|*.nso|*.elf|*.pkg|*.prx|*.sfo|*.xvag|*.XVAG|*.bsf|*.wad|*.WAD|*.dksh|*eboot*|*.log|*.zst)
            say "$f" ;;
    esac
    head=$(head -c 8 "$f" | od -An -tx1 | tr -d ' \n')
    case $head in
        4f153d1d*|7f454c46*|0050534600*|4733504f42453*) say "$f (a program or a game file by its first bytes)" ;; # SELF, ELF, param.sfo, G3PROBE
        00504b47*|7f434e54*) say "$f (a PS4 package)" ;;
    esac
    [ "$(stat -c %s "$f")" -gt 2000000 ] && say "$f (over 2 MB)"
    # the recompiled code names every function by its address in the game
    [ "$(grep -c -a -E '^(static )?void f_0x[0-9a-f]+\(X64Ctx' "$f")" -gt 20 ] && say "$f (translated game code)"
done < <(git ls-files -co --exclude-standard -z)
[ $bad = 0 ] && echo "clean: $(git ls-files -co --exclude-standard | wc -l) files, nothing from the game"
exit $bad
