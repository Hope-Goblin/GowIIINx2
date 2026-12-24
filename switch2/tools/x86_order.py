#!/usr/bin/env python3
"""x86's memory order for the recompiled game code on the Switch 2 (run by scripts/pacote.py --switch2, after every
other pass and after the check against scripts/referencia.json).

x86 never lets a core see another core's stores out of order, and the game relies on it: a thread fills a structure and
then sets a flag or an index with a plain store. The recompiler writes plain C accesses, so ARM may reorder them. The
Switch 1's Cortex-A57 did so seldom enough for the port to work (PROGRESSO_2026-10-20.md, "risco conhecido"); the
Cortex-A78C keeps far more accesses in flight. The PS4 ports that run on the Switch 2 (bloodborne-ounce and what is
built on it) all needed this layer.

  *(uintN_t*)(ADDR)            -> X64_LDN(ADDR)       load-acquire (LDAPR: x86's load order, not sequential consistency)
  *(uintN_t*)(ADDR) = VALUE;   -> X64_STN(ADDR, VALUE);  store-release (STLR)

switch/include/x64order.h defines them; with GOW3_X86_ORDER=0 they are the plain accesses of before, so one source gives
both programs. Left plain:
  * the thread's own stack (rsp; rbp where the function sets it from rsp) and its TLS block (fs), except loads in a
    function that spins, pauses or uses an atomic: it may wait there for another thread to write a local of its frame;
  * vector and x87/float accesses (xv_load, xv_store, memcpy): data, not flags. What is stored before a flag is ordered
    by the flag's store-release, what is loaded after it by the flag's load-acquire;
  * LOCK-prefixed operations and XCHG: sequentially consistent already.

  python3 switch2/tools/x86_order.py [folder]     default switch/source/game; files already done are skipped
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'scripts'))
from csource import func_end  # noqa: E402

MARK = '/* x86 order (switch2/tools/x86_order.py) */'
FUNC = re.compile(r'^(?:static (?:inline )?)?(?:__attribute__\(\([^\n]*?\)\) )?(?:void|int|uint\d+_t|static[^\n(]*?) \w+\([^;\n]*\) \{\n', re.M)
DEREF = re.compile(r'\*\((?:const |volatile )*uint(8|16|32|64)_t ?\*\)(?:\(uintptr_t\))?\(')
STACK = re.compile(r'\b(?:R_rsp|ctx->rsp)\b')
FRAME = re.compile(r'\b(?:R_rbp|ctx->rbp)\b')
SETS_FRAME = re.compile(r'\b(?:R_rbp|ctx->rbp) = \(?(?:\(uint64_t\)\(?)?(?:R_rsp|ctx->rsp)\b')
TLS = re.compile(r'\bctx->fs_base\b|\bFS_BASE\b')
SYNC = re.compile(r'spin_yield|SPIN_POINT|spin_counter|spin_n\b|__atomic_|x64_cas128|x64_pause')


def close(text, at):
    """Index just past the ')' that closes the '(' at `at`."""
    depth = 0
    for i in range(at, len(text)):
        c = text[i]
        if c == '(':
            depth += 1
        elif c == ')':
            depth -= 1
            if not depth:
                return i + 1
    raise ValueError('unbalanced parentheses')


def statement_end(text, at):
    """Index of the ';' that ends the expression at `at`."""
    depth = 0
    for i in range(at, len(text)):
        c = text[i]
        if c in '([{':
            depth += 1
        elif c in ')]}':
            depth -= 1
        elif c == ';' and depth == 0:
            return i
    raise ValueError('no end of statement')


def rewrite(body, frame, sync, count):
    out, at = [], 0
    while True:
        m = DEREF.search(body, at)
        if not m:
            out.append(body[at:])
            return ''.join(out)
        out.append(body[at:m.start()])
        end = close(body, m.end() - 1)
        addr = body[m.end():end - 1]
        own = bool(TLS.search(addr) or STACK.search(addr) or (frame and FRAME.search(addr)))
        store = re.match(r'\s*=(?!=)\s*', body[end:])
        if store:
            stop = statement_end(body, end + store.end())
            value = rewrite(body[end + store.end():stop], frame, sync, count)
            if own:
                count['own'] += 1
                out.append(body[m.start():end] + store.group(0) + value)
            else:
                count['store'] += 1
                out.append(f'X64_ST{m[1]}({addr}, {value})')
            at = stop
            continue
        if re.match(r'\s*(?:[-+*/%&|^]|<<|>>)=(?!=)|\s*(?:\+\+|--)', body[end:]):
            count['compound'] += 1  # none expected: reported
            out.append(body[m.start():end])
        elif own and not sync:
            count['own'] += 1
            out.append(body[m.start():end])
        else:
            count['load'] += 1
            out.append(f'X64_LD{m[1]}({addr})')
        at = end


def convert(text, count):
    out, at = [], 0
    for m in FUNC.finditer(text):
        if m.start() < at:
            continue
        end = func_end(text, m.end() - 2)
        body = text[m.end():end]
        out.append(text[at:m.end()])
        out.append(rewrite(body, bool(SETS_FRAME.search(body)), bool(SYNC.search(body)), count))
        count['functions'] += 1
        at = end
    out.append(text[at:])
    return ''.join(out)


def main():
    folder = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / 'switch/source/game'
    files = sorted(p for p in folder.glob('*.c') if p.name != 'dispatch_table.c')
    count = dict.fromkeys(('functions', 'load', 'store', 'own', 'compound'), 0)
    done = 0
    for p in files:
        text = p.read_text(encoding='utf-8')
        if text.startswith(MARK):
            done += 1
            continue
        p.write_text(MARK + '\n#include "x64order.h"\n' + convert(text, count), encoding='utf-8')
    print(f"x86_order: {len(files) - done} files ({done} already done), {count['functions']} functions: "
          f"{count['load']} loads, {count['store']} stores ordered; {count['own']} of the thread's own left plain")
    if count['compound']:
        sys.exit(f"x86_order: {count['compound']} compound assignments to memory were left unordered")
    if files and not done and not count['load']:
        sys.exit('x86_order: no access found: the generated code changed shape')


if __name__ == '__main__':
    main()
