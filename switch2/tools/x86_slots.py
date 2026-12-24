#!/usr/bin/env python3
"""The game's spill slots as locals of the C function (Switch 2), after x86_calls.py, before x86_relax.py.

x86 has 16 registers and the game's compiler kept what did not fit in its stack frame, [rbp - n]: written and read back
through guest memory, where GCC must do every one of those accesses (another function could see them). A slot nobody else
can see becomes a local, and with the ARM's 31 + 32 registers most stay in one.

A slot is one the function reaches only as [rbp - n], in a frame it sets up itself, when
  * it lies below every local whose address is taken (the compiler puts the spills last), and nothing in the frame is
    reached with an index, no pointer to the frame is used with an index or a negative displacement (an array walked from
    its end), rsp is not copied to a register;
  * it is both written and read by the function: a place only written, or only read, is part of something others use too
    (an object whose second base is passed on, an array filled here and read by a loop), and counts as a local whose
    address is taken;
  * the function is whole (no piece of it was split off into another: x86_calls.py's list, /* whole */).

  python3 switch2/tools/x86_slots.py [folder] [--dry]
"""
import re
import sys
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
MARK = '/* spill slots as locals (switch2/tools/x86_slots.py) */'
FUNC = re.compile(r'^(?:static )?(?:inline __attribute__\(\(always_inline\)\) )?void (fi?_0x[0-9a-f]+)\(X64Ctx \*ctx\) \{\n', re.M)
WHOLE = '    /* whole (x86_calls.py) */\n'
FRAME = re.compile(r'^    R_rbp = \(uint64_t\)\(R_rsp\);$', re.M)
SETS_RBP = re.compile(r'\bR_rbp = (?!=)')
RSP_COPY = re.compile(r'\bR_(?!rsp\b|rbp\b)\w+ = (?:\((?:uint64_t|uint32_t)\)|\()*R_rsp\b')
LEA = re.compile(r'\bR_(\w+) = (?:\((?:uint64_t|uint32_t)\)|\()*R_rbp \+ 0x([0-9a-f]{16})ULL')
ADDR = r'X64_ADDR\(R_rbp \+ 0x([0-9a-f]{16})ULL, 0x[0-9a-f]+\)'
USES = [
    ('load', re.compile(r'X64_(?:LD|PL)(8|16|32|64)\((' + ADDR + r')\)'), 8),
    ('store', re.compile(r'X64_ST(8|16|32|64)\((' + ADDR + r'), '), 8),
    ('store', re.compile(r'\*\(uint(8|16|32|64)_t\*\)\((' + ADDR + r')\) = (?!=)'), 8),
    ('load', re.compile(r'\*\(uint(8|16|32|64)_t\*\)\((' + ADDR + r')\)(?! = )'), 8),
]
VLOAD = re.compile(r'xv_ld\((' + ADDR + r'), (4|8|16)\)')
VSTORE = re.compile(r'xv_st\((' + ADDR + r'), \(xv128\)\(r\), (4|8|16)\)')
ANY = re.compile(r'\bR_rbp\b')
STATS, WHY = Counter(), Counter()


def signed(h):
    v = int(h, 16)
    return v - (1 << 64) if v >> 63 else v


def frame_pointers(body):
    regs = {m[1] for m in LEA.finditer(body)}
    more = True
    copies = re.findall(r'\bR_(\w+) = \(uint64_t\)\(R_(\w+)\);', body)
    while more:
        more = False
        for d, s in copies:
            if s in regs and d not in regs:
                regs.add(d)
                more = True
    return regs


def convert(body):
    if WHOLE not in body:
        WHY['a piece, or not promoted'] += 1
        return body
    if not FRAME.search(body):
        WHY['no frame'] += 1
        return body
    if len(FRAME.findall(body)) != 1 or RSP_COPY.search(body):
        WHY['frame not simple'] += 1
        return body
    for m in SETS_RBP.finditer(body):
        rest = body[m.end():m.end() + 40]
        if not (rest.startswith('(uint64_t)(R_rsp);') or rest.startswith('(uint64_t)(*(uint64_t*)R_rsp);') or
                re.match(r'(?:0|ctx->rbp);', rest)):
            WHY['rbp used for something else'] += 1
            return body
    uses, spans = [], []  # (offset, size, kind, start of the address, end)
    for kind, rx, div in USES:
        for m in rx.finditer(body):
            uses.append((signed(m[3]), int(m[1]) // div, kind, m.start(2), m.end(2)))
    for kind, rx in (('load', VLOAD), ('store', VSTORE)):
        for m in rx.finditer(body):
            uses.append((signed(m[2]), int(m[3]), kind, m.start(1), m.end(1)))
    if not uses:
        return body
    covered = {}
    for u in uses:
        covered.setdefault(u[3], u)
    uses = list(covered.values())
    starts = {u[3] for u in uses}
    lowest = 0
    for m in ANY.finditer(body):
        if m.start() - len('X64_ADDR(') in starts:
            continue
        before, after = body[max(0, m.start() - 24):m.start()], body[m.end():m.end() + 60]
        if after.startswith(' = ') or before.endswith('uint64_t v = ') or before.endswith('ctx->rbp = '):
            continue
        if re.match(r'\);', after) and before.endswith('R_rsp = (uint64_t)('):
            continue
        k = re.match(r' \+ 0x([0-9a-f]{16})ULL', after)
        if not k:
            WHY['frame used with an index'] += 1
            return body
        off = signed(k[1])
        if off < 0:
            lowest = min(lowest, off)
    for r in frame_pointers(body):
        if re.search(r'\bR_%s \+ \(R_|\(R_%s \* [1248]\)|\bR_%s \+ 0xf{8}|\bR_\w+ \+ \(R_%s \*' % (r, r, r, r), body):
            WHY['a frame pointer with an index'] += 1
            return body
    while True:
        groups = []
        for u in sorted((u for u in uses if u[0] + u[1] <= lowest), key=lambda u: (u[0], -u[1])):
            if groups and u[0] < groups[-1][1]:
                groups[-1][1] = max(groups[-1][1], u[0] + u[1])
                groups[-1][2].append(u)
            else:
                groups.append([u[0], u[0] + u[1], [u]])
        lone = [g for g in groups if {u[2] for u in g[2]} != {'load', 'store'}]
        if not lone:
            break
        lowest = min(g[0] for g in lone)
    if not groups:
        WHY['nothing private'] += 1
        return body
    STATS['functions'] += 1
    decl, edits = [], []
    for lo, hi, us in groups:
        name = 'S_%x' % -lo
        sizes = {(u[0], u[1]) for u in us}
        if len(sizes) == 1:
            size = hi - lo
            t = 'xv128' if size == 16 else 'uint%d_t' % (size * 8)
            decl.append('    %s %s;' % (t, name))
            STATS['slots of one size'] += 1
        else:
            decl.append('    _Alignas(16) uint8_t %s[%d];' % (name, hi - lo))
            STATS['mixed slots'] += 1
        for u in us:
            STATS[u[2] + 's'] += 1
            edits.append((u[3], u[4], 'X64_SLOT(%s)' % (name if len(sizes) == 1 else '%s[%d]' % (name, u[0] - lo))))
    for a, b, new in sorted(edits, reverse=True):
        body = body[:a] + new + body[b:]
    body = re.sub(r'X64_(?:LD|PL)(8|16|32|64)\(X64_SLOT', r'X64_PL\1(X64_SLOT', body)
    body = re.sub(r'X64_ST(8|16|32|64)\(X64_SLOT', r'X64_PS\1(X64_SLOT', body)
    return body.replace(WHOLE, WHOLE + '\n'.join(decl) + '\n', 1)


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    game = Path(args[0]) if args else ROOT / 'switch/source/game'
    for p in sorted(game.glob('game_*.c')):
        t = p.read_text()
        if MARK in t:
            sys.exit(p.name + ': already processed')
        out, pos = [], 0
        for m in FUNC.finditer(t):
            end = t.find('\n}\n', m.end())
            out += [t[pos:m.end()], convert(t[m.end():end])]
            pos = end
        out.append(t[pos:])
        if '--dry' not in sys.argv:
            p.write_text(MARK + '\n#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"\n#pragma GCC diagnostic ignored "-Wuninitialized"\n' + ''.join(out))
    print('x86_slots:', dict(STATS))
    print('  left:', dict(WHY))


if __name__ == '__main__':
    main()
