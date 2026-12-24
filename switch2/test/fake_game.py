#!/usr/bin/env python3
"""A stand-in for the game's recompiled code (switch/source/game), so the whole program compiles and links before there is
a dump:  fake_game.py [folder]   order_cases.c goes through the real recompiler and passes; every game function the
runtime names is an empty one. scripts/pacote.py's codigo step replaces the folder."""
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def sh(*cmd):
    return subprocess.run([str(c) for c in cmd], check=True, capture_output=True, text=True).stdout


def recompile(tmp):
    elf, out = tmp / 'cases.elf', tmp / 'game_000.c'
    sh('gcc', '-O2', '-fno-ipa-ra', '-fPIC', '-fno-omit-frame-pointer', '-mavx', '-mbmi', '-fno-stack-protector', '-fcf-protection=none',
       '-fno-tree-vectorize', '-ffreestanding', '-nostdlib', '-static', '-no-pie', '-Wl,-Ttext=0x400000,--build-id=none', '-e', 'test_all',
       Path(__file__).with_name('order_cases.c'), '-o', elf)
    names = {n: int(a, 16) - 0x400000 for a, _, n in (l.split() for l in sh('nm', elf).splitlines() if ' T ' in l)}
    args = [x for a in names.values() for x in ('--entry', hex(a + 0x400000))]
    sh(sys.executable, ROOT / 'tools/x64recomp/recompiler.py', '--elf', elf, '--out', out, *args)
    s = out.read_text()
    s = re.sub(r'(?m)^( +)f_0x([0-9a-f]+)\(ctx\);', r'\1x64_dispatch(ctx, 0x\2ULL);', s)  # as recompile_all writes calls
    s = s[:s.index('const X64DispatchEntry g_x64_dispatch_table')]
    out.write_text(s)
    sh(sys.executable, ROOT / 'scripts/promote_regs.py', out)
    s = out.read_text().replace('#include "runtime/x64ctx.h"', '#include "../../include/x64ctx.h"\n#include "../../include/x64simd.h"')
    out.write_text(s)
    return elf, names


def main():
    game = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / 'switch/source/game'
    if (game / 'dispatch_table.c').exists() and 'STAND-IN' not in (game / 'dispatch_table.c').read_text()[:200]:
        sys.exit(f'{game} holds the real game code: left alone')
    shutil.rmtree(game, ignore_errors=True)
    game.mkdir(parents=True)
    named = set()
    for p in (ROOT / 'switch/source').glob('*.c'):
        named |= {int(x, 16) for x in re.findall(r'\bf_0x([0-9a-f]{4,})\b', p.read_text(errors='replace'))}
    with tempfile.TemporaryDirectory() as t:
        _, cases = recompile(Path(t))
        shutil.copy(Path(t) / 'game_000.c', game)
    named -= set(cases.values())
    everything = sorted(named | set(cases.values()))
    out = ['/* STAND-IN for the game (switch2/test/fake_game.py): nothing here is from it */', '#include "../../include/x64ctx.h"', '']
    out += [f'void f_0x{a:x}(X64Ctx *ctx) {{ (void)ctx; }}' for a in sorted(named)]
    out += [f'void f_0x{a:x}(X64Ctx *ctx);' for a in sorted(cases.values())]
    out += ['const X64DispatchEntry g_x64_dispatch_table[] = {'] + [f'    {{ 0x{a:x}ULL, f_0x{a:x} }},' for a in everything] + ['};']
    out += ['const size_t g_x64_dispatch_count = sizeof(g_x64_dispatch_table) / sizeof(g_x64_dispatch_table[0]);', '']
    (game / 'dispatch_table.c').write_text('\n'.join(out))
    (game / 'game_funcs.h').write_text('#pragma once\nstruct X64Ctx;\n' + ''.join(f'void f_0x{a:x}(struct X64Ctx *ctx);\n' for a in everything))
    sh(sys.executable, ROOT / 'switch2/tools/x86_order.py', game)
    print(f'stand-in game code: {len(everything)} functions in {game}')


if __name__ == '__main__':
    main()
