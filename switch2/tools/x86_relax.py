#!/usr/bin/env python3
"""After x86_order.py: the loads that cannot tell a thread anything about another one go back to plain loads (Switch 2).

x86's load order matters to the game where a thread reads a flag, an index or a pointer another thread published and then
reads what was published with it. On ARM the second read is already ordered when its ADDRESS comes from the first (an address
dependency); it is not when the first only DECIDES that the second happens (a compare and a branch). So a load keeps its
acquire when its value can reach

  * a flag computation (every compare and test: `F_xx = ...`), a branch or a SETcc / CMOVcc, directly or through other registers;
  * the caller or a callee as a number (a return in rax, an argument register narrower than a pointer): decided on there;
  * memory (stored again: another function may read it back and decide), when it is not a whole pointer copied;

and every load of a function that pauses or uses an atomic keeps it. What is left are the operands of address
computations, of vector and float code and of copies. Stores are all still releases: what is published stays in order.

The value is followed over the function's own control flow, register by register (R_xxx locals); past LIMIT statements the
load keeps its acquire.   X64_LDN(ADDR) -> X64_PLN(ADDR) (x64order.h)

Two more kinds need no test or no order at all:
  * the function's own spill slots, [rbp - n] below every local whose address it takes (the compiler puts them last): no
    other thread can know of them (x86_order.py leaves them ordered in every function with a loop);
  * a place of the image at a multiple of the access' size: ordered, without the alignment test (X64_LAN, X64_SAN).

  python3 switch2/tools/x86_relax.py [folder] [--stats]
"""
import re
import sys
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'scripts'))
sys.path.insert(0, str(Path(__file__).resolve().parent))
from csource import func_end  # noqa: E402
from x86_order import FUNC, close  # noqa: E402

# (spin_yield is in every loop the recompiler wrote: the load a loop waits on decides, and is kept by the analysis)
SYNC = re.compile(r'SPIN_POINT|__atomic_|x64_cas128|x64_pause')

MARK = '/* loads relaxed (switch2/tools/x86_relax.py) */'
LOAD = re.compile(r'X64_LD(8|16|32|64)\(')
LABEL = re.compile(r'^(L_0x[0-9a-f]+):[ \t]*$', re.M)
GOTO = re.compile(r'\bgoto (L_0x[0-9a-f]+)')
REG = re.compile(r'\bR_(\w+)\b')
FLAG_SET = re.compile(r'\bF_\w+ = |\bctx->(?:zf|cf|sf|of|pf|af) = ')
CALL = re.compile(r'X64_CALL|x64_call|x64_dispatch|\bfi?_0x[0-9a-f]+\(|X64_LEAF|X64_TAIL')
ASSIGN = re.compile(r'(?:^|[\s{;(])R_(\w+) = ')
LIMIT = 400
SAVED = {'rbx', 'rbp', 'r12', 'r13', 'r14', 'r15'}  # kept across a call: the callee gives them back as they were
YIELD = re.compile(r'do \{ if \(__builtin_expect\(--spin_n == 0, 0\)\) \{.*?\} \} while \(0\);')
ARGS = {'rdi', 'rsi', 'rdx', 'rcx', 'r8', 'r9'}


def statements(body):
    """[(label or None, text)]: one entry per x86 instruction."""
    out, at, name = [], 0, None
    for m in LABEL.finditer(body):
        out.append((name, body[at:m.start()], at))
        name, at = m[1], m.end()
    out.append((name, body[at:], at))
    return out


def ends_flow(text):
    t = text.rstrip()
    last = t.rsplit('\n', 1)[-1].strip() if t else ''
    return bool(re.search(r'(?:^|\} )(?:goto L_0x[0-9a-f]+;|return;)\s*\}?$', last)) and not last.startswith('if ')


def analyse(body):
    st = statements(body)
    index = {n: i for i, (n, _, _) in enumerate(st) if n}
    info = []
    for i, (_, text, _) in enumerate(st):
        text = YIELD.sub(lambda m: ' ' * len(m[0]), text)  # its saves and reloads change nothing
        succ = [index[g] for g in GOTO.findall(text) if g in index]
        known = all(g in index for g in GOTO.findall(text))
        if not ends_flow(text) and i + 1 < len(st):
            succ.append(i + 1)
        call = bool(CALL.search(text))
        sets = set(ASSIGN.findall(text))
        info.append({'t': text, 'succ': succ, 'known': known, 'call': call, 'sets': sets, 'flag': bool(FLAG_SET.search(text)),
                     'ret': 'return' in text or i + 1 == len(st), 'branch': bool(re.search(r'\bif \(', text)),
                     'uses': set(REG.findall(text))})
    return st, info


def addresses(text):
    """The parts of `text` inside address operands: registers used only there order what is loaded by dependency."""
    spans, at = [], 0
    for m in re.finditer(r'X64_ADDR\(|X64_(?:LD|PL|ST)\d+\(|\*\((?:const |volatile )*[\w ]+ ?\*\)(?:\(uintptr_t\))?\(', text):
        if m.start() < at:
            continue
        open_at = m.end() - 1
        try:
            end = close(text, open_at)
        except ValueError:
            continue
        if text[m.start():].startswith('X64_ST'):  # the address is the first operand only
            depth = 0
            for k in range(open_at, end):
                if text[k] == '(':
                    depth += 1
                elif text[k] == ')':
                    depth -= 1
                elif text[k] == ',' and depth == 1:
                    end = k
                    break
        spans.append((open_at, end))
        at = end
    return spans


def outside(text, reg, spans):
    """Whether R_reg is read anywhere but in an address operand (or as the target of an assignment)."""
    for m in re.finditer(rf'\bR_{reg}\b', text):
        if any(a <= m.start() < b for a, b in spans):
            continue
        if re.match(r' = (?!=)', text[m.end():]):
            continue
        return True
    return False


def needs(info, start, reg, width, spans_of, why):
    """Whether the value in `reg` after statement `start` may decide something."""
    seen, work = set(), [(s, reg) for s in info[start]['succ']]
    if not info[start]['known'] or info[start]['ret']:
        why['unknown flow'] += 1
        return True
    while work:
        i, r = work.pop()
        if (i, r) in seen:
            continue
        seen.add((i, r))
        if len(seen) > LIMIT:
            why['long'] += 1
            return True
        s = info[i]
        if not s['known']:
            why['unknown flow'] += 1
            return True
        used = r in s['uses']
        if s['call']:
            # an argument or a value kept across the call: pointers are followed by address there, numbers decide
            if r in ARGS or r == 'rax' or r == 'r10' or r == 'r11':
                if width < 64 and r in ARGS:
                    why['argument'] += 1
                    return True
                continue  # caller-saved: gone after the call
        elif used:
            spans = spans_of(i)
            if outside(s['t'], r, spans):
                if s['flag'] or s['branch'] or '?' in s['t']:
                    why['decides'] += 1
                    return True
                stored = re.search(r'X64_ST(\d+)\(|\*\([^;]*?\) = ', s['t'])
                targets = [x for x in s['sets'] if x != 'rsp']
                if stored and not targets:
                    if width < 64:
                        why['stored'] += 1
                        return True
                elif targets:
                    work += [(n, x) for x in targets if x != r for n in s['succ']]
                    if r in targets:
                        work += [(n, r) for n in s['succ']]
                        continue
                    if stored and width < 64:
                        why['stored'] += 1
                        return True
                elif re.search(r'\bV\d+\b|xv_|\bX_|ctx->vec|ctx->st', s['t']):
                    pass  # float code: compared there only through flags, seen above
                else:
                    why['other use'] += 1
                    return True
        # overwritten: gone, unless only on one side of a condition, or put back after a call
        if r in s['sets'] and not s['branch'] and '?' not in s['t'] and not (s['call'] and r in SAVED):
            continue
        if s['ret'] and r == 'rax':
            why['returned'] += 1
            return True
        work += [(n, r) for n in s['succ']]
    return False


SLOT = re.compile(r'X64_LD(8|16|32|64)\((X64_ADDR\(R_rbp \+ 0x([0-9a-f]{16})ULL(?:, 0x[0-9a-f]+)?\)\))')
FRAME_BASE = re.compile(r'\bR_rbp = \(?(?:\(uint64_t\)\(?)?R_rsp\b')
RSP_VALUE = re.compile(r'\bR_(?!rsp\b|rbp\b)\w+ = (?:\((?:uint64_t|uint32_t)\)|\()*R_rsp\b')
FRAME_USE = re.compile(r'\bR_rbp\b')
GLOBAL = re.compile(r'X64_(LD|ST)(16|32|64)\((X64_ADDR\()?\(?(IMG|ctx->image_base) \+ 0x([0-9a-f]+)ULL\)?(?=[,)])')


def private_slots(body, count):
    """Plain loads for the slots of the function's frame no address of which leaves it."""
    if not FRAME_BASE.search(body):
        return body
    if RSP_VALUE.search(body):
        return body  # an address made from rsp: where it falls is not known here
    lowest = 0  # the lowest local whose address is taken (rbp - n), or used other than by a direct access
    for m in FRAME_USE.finditer(body):
        before, after = body[max(0, m.start() - 60):m.start()], body[m.end():m.end() + 40]
        if re.match(r' = ', after) or re.search(r'ctx->rbp = $', before) or re.search(r'uint64_t v = $', before):
            continue  # set up, saved, restored or pushed
        k = re.match(r' \+ 0x([0-9a-f]{16})ULL', after)
        if not k:
            return body  # rbp itself as a value, or with an index: anything in the frame may be reached
        off = int(k[1], 16) - (1 << 64)
        if off >= 0 or off < -(1 << 24):
            continue  # above the frame: the caller's
        if re.search(r'(?:X64_(?:LD|ST|PL)\d+|xv_ld|xv_st|xv_load|xv_store|\*\(uint\d+_t ?\*\))\((?:X64_ADDR\()?$', before):
            continue  # a direct access
        lowest = min(lowest, off)

    def one(m):
        if int(m[3], 16) - (1 << 64) + 16 > lowest:
            return m[0]
        count['own slots'] += 1
        return f'X64_PL{m[1]}({m[2]}'
    return SLOT.sub(one, body)


def aligned_globals(body, count):
    def one(m):
        if int(m[5], 16) % (int(m[2]) // 8):
            return m[0]
        count['aligned globals'] += 1
        return m[0].replace('X64_LD', 'X64_LA', 1) if m[1] == 'LD' else m[0].replace('X64_ST', 'X64_SA', 1)
    return GLOBAL.sub(one, body)


def convert_function(body, count, why):
    if not SYNC.search(body):
        body = private_slots(body, count)
    return aligned_globals(relax(body, count, why), count)


def relax(body, count, why):
    n = len(LOAD.findall(body))
    if not n:
        return body
    if SYNC.search(body):
        count['kept: spins or atomic'] += n
        return body
    st, info = analyse(body)
    cache = {}

    def spans_of(i):
        if i not in cache:
            cache[i] = addresses(info[i]['t'])
        return cache[i]
    out, at = [], 0
    for i, (_, text, pos) in enumerate(st):
        for m in LOAD.finditer(text):
            width = int(m[1])
            keep = True
            s = info[i]
            targets = [x for x in s['sets'] if x != 'rsp']
            if s['call'] or s['flag'] or s['branch'] or '?' in text:
                why['read by the decision itself'] += 1
            elif len(LOAD.findall(text)) > 1:
                why['two loads'] += 1
            elif len(targets) == 1:
                keep = needs(info, i, targets[0], width, spans_of, why)
            elif not targets and re.search(r'\bV\d+\b|xv_|ctx->vec|ctx->st', text) and 'X64_ST' not in text:
                keep = False
            else:
                why['other'] += 1
            count['kept' if keep else 'plain'] += 1
            if not keep:
                out.append(body[at:pos + m.start()] + f'X64_PL{width}(')
                at = pos + m.end()
    out.append(body[at:])
    return ''.join(out)


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    folder = Path(args[0]) if args else ROOT / 'switch/source/game'
    count, why = Counter(), Counter()
    for p in sorted(folder.glob('*.c')):
        text = p.read_text(encoding='utf-8')
        if p.name == 'dispatch_table.c' or text.startswith(MARK):
            continue
        out, at = [], 0
        for m in FUNC.finditer(text):
            if m.start() < at:
                continue
            end = func_end(text, m.end() - 2)
            out.append(text[at:m.end()] + convert_function(text[m.end():end], count, why))
            at = end
        out.append(text[at:])
        if '--stats' not in sys.argv:
            p.write_text(MARK + '\n' + ''.join(out), encoding='utf-8')
    total = sum(count.values())
    if total:
        print('x86_relax: ' + ', '.join(f'{k} {v} ({v * 100 // total}%)' for k, v in count.most_common()))
        print('  kept because: ' + ', '.join(f'{k} {v}' for k, v in why.most_common()))


if __name__ == '__main__':
    main()
