#!/usr/bin/env python3
"""Calls between the game's functions that carry only what the x86-64 calling convention lets them carry (Switch 2), on
the finished game sources (after scripts/pacote.py's passes and x86_order.py, before x86_relax.py).

scripts/live_calls.py keeps, around a call, every register that some later instruction may read. Three things made that
"nearly all of them, nearly everywhere":
  * a virtual call written `{ uint64_t target = ...; ({ ...x64_dispatch(ctx, target); ... }); }` was not recognized: it
    stored and reloaded the whole context;
  * the 1291 functions with a stack protector end in a call of __stack_chk_fail that stores the whole context: every
    register was alive to the end of each of them;
  * a call whose target is not known may read any register, and `xor ecx, ecx` "reads" ecx: registers the convention
    leaves undefined after a call were carried from call to call, down to the leaves.

Here a register is only carried where it can hold something, by the convention of the compiler that made the game (System
V, which abi_calls.py already relies on):
  entry        the arguments (rax, rdi, rsi, rdx, rcx, r8, r9, xmm0-7) that some caller may have set, and rsp; the
               callee-saved registers hold the caller's values, which the function only puts back: X64Ctx is left as found,
               so they are neither loaded nor pushed
  after a call rax, rdx, xmm0, xmm1 (those the callee may have set), and what is callee-saved; rsp is 8 above the pushed
               return address, by construction
  return       rax, rdx, xmm0, xmm1 that a caller reads
and a liveness analysis over all the functions keeps the stores and reloads of those that are read. The rest of a function
reached by a jump (a piece the recompiler split off) is not a call: it keeps the jumper's registers.
Also: the return address is not written to the guest stack for a direct call (nor read by its return), the registers are not
stored for a yield (the thread's own locals come back with its stack), the stack protector's compare is left out, and flags
nobody reads are not computed (x86_relax.py then finds fewer loads that decide something).

  python3 switch2/tools/x86_calls.py [folder] [--eboot out/eboot.elf] [--dry]
"""
import re
import struct
import sys
from collections import Counter, deque
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'scripts'))
import abi_calls as AB  # noqa: E402
import promote_regs as PR  # noqa: E402
MARK = '/* calls by the calling convention (switch2/tools/x86_calls.py) */'

GPRS = ['rax', 'rcx', 'rdx', 'rbx', 'rsp', 'rbp', 'rsi', 'rdi', 'r8', 'r9', 'r10', 'r11', 'r12', 'r13', 'r14', 'r15']
FLAGS = ['cf', 'pf', 'af', 'zf', 'sf', 'of', 'df']
NAMES = ['R_' + g for g in GPRS] + ['F_' + f for f in FLAGS] + ['V%d' % i for i in range(16)]
BIT = {n: 1 << i for i, n in enumerate(NAMES)}
ALL = (1 << len(NAMES)) - 1


def bits(*names):
    m = 0
    for n in names:
        m |= BIT[n]
    return m


RSP = BIT['R_rsp']
SAVED = bits('R_rbx', 'R_rbp', 'R_r12', 'R_r13', 'R_r14', 'R_r15')
VARGS = bits(*['V%d' % i for i in range(8)])
ARGS = bits('R_rax', 'R_rdi', 'R_rsi', 'R_rdx', 'R_rcx', 'R_r8', 'R_r9') | VARGS
RET = bits('R_rax', 'R_rdx', 'V0', 'V1')

LOCAL = r'(?:R_r(?:ax|cx|dx|bx|sp|bp|si|di|8|9|1[0-5])|F_(?:cf|pf|af|zf|sf|of|df)|V(?:1[0-5]|[0-9]))'
TOK = re.compile(r'\b(' + LOCAL + r')\b')
DEF = re.compile(r'(?:\b(' + LOCAL + r')\s*(?:[-+*/|&^]|<<|>>)?=(?!=))|(?:&\s*(' + LOCAL + r')\b)|(?:\b(' + LOCAL + r')(?:\[|\.))|(?:(?:\+\+|--)(' + LOCAL + r'))|(?:(' + LOCAL + r')(?:\+\+|--))')
COMMENT = re.compile(r'/\*.*?\*/')
COND = re.compile(r'\b(if|else|for|while|switch|do|case|default)\b')
FUNC = re.compile(r'^(static inline [^\n]*?)?void (fi?_0x[0-9a-f]+)\(X64Ctx \*ctx\) \{\n', re.M)
PRO = re.compile(r'^    (const )?(uint64_t|uint8_t|xv128) (\w+) = (ctx->\w+|xv_ctx_ld\(&ctx->vec\[\d+\]\));$')
PRO0 = re.compile(r'^    (?:const )?(?:uint64_t|uint8_t|xv128) (\w+) = (?:0|\{0\}); /\* not read')
LABEL = re.compile(r'^(L_0x[0-9a-f]+):\s*$')
GOTO = re.compile(r'\bgoto (L_0x[0-9a-f]+);')
STORE = re.compile(r'ctx->(\w+) = ([RF]_\w+); ?')
VSTORE = re.compile(r'xv_ctx_st\(&ctx->vec\[(\d+)\], (V\d+)\); ?')
LOAD = re.compile(r'([RF]_\w+) = ctx->(\w+); ?')
VLOAD = re.compile(r'(V\d+) = xv_ctx_ld\(&ctx->vec\[(\d+)\]\); ?')
CALLEE = r'(?:X64_CALL_DIRECT\(ctx, 0x[0-9a-f]+ULL, (?P<d>f_0x[0-9a-f]+)\)|(?P<i>fi_0x[0-9a-f]+)\(ctx\)|x64_dispatch\(ctx, (?P<x>.*?)\))'
CALL = re.compile(r'^(?P<ind>\s*)\(\{ (?P<tick>X64_LEAF_TICK\(ctx\); +)?(?P<pre>(?:ctx->\w+ = [RF]_\w+; |xv_ctx_st\(&ctx->vec\[\d+\], V\d+\); )*) ?'
                  r'(?P<call>' + CALLEE + r'); (?P<post>(?:[RF]_\w+ = ctx->\w+; ?|V\d+ = xv_ctx_ld\(&ctx->vec\[\d+\]\); ?)*)\s*\}\);(?P<close> \})?\s*$')
TAIL = re.compile(r'^(?P<head>\s*(?:default: )?\{ )(?P<tick>X64_LEAF_TICK\(ctx\); +)?(?P<pre>(?:ctx->\w+ = [RF]_\w+; |xv_ctx_st\(&ctx->vec\[\d+\], V\d+\); )*) ?'
                  r'(?P<call>' + CALLEE + r'); return; \}(?P<close>[ }]*)\s*$')
RETURN = re.compile(r'^(?P<head>.*?)\{ (?P<pre>(?:ctx->\w+ = [RF]_\w+; |xv_ctx_st\(&ctx->vec\[\d+\], V\d+\); )*)return; \}\s*$')
ENDSPILL = re.compile(r'^    (?:(?:ctx->\w+ = [RF]_\w+|xv_ctx_st\(&ctx->vec\[\d+\], V\d+\)); ?)+$')
YIELD = re.compile(r'(\{ (?:spin_n = 0x1000; )?)((?:ctx->\w+ = [RF]_\w+; |xv_ctx_st\(&ctx->vec\[\d+\], V\d+\); )*)x64_spin_yield\(ctx\); ((?:[RF]_\w+ = ctx->\w+; ?|V\d+ = xv_ctx_ld\(&ctx->vec\[\d+\]\); ?)*)')
SIMPLE = re.compile(r'^\s*(' + LOCAL + r') = ([^;{}]*);\s*$')
AFTER = re.compile(r'^(.*return; \}|\s*goto L_0x[0-9a-f]+;)\s*(?:(?:ctx->\w+ = [RF]_\w+|xv_ctx_st\(&ctx->vec\[\d+\], V\d+\)); ?)+$')
YIELDS = re.compile(r'ctx->rsp = R_rsp; (x64_spin_yield\(ctx\)|gow3_anim_espera\(ctx)')  # what may run guest code of its own below rsp
UCOMI = re.compile(r'^\s*XV_UCOMI_L\([^;]*\);\s*$')
UCOMI_SETS = bits('F_of', 'F_sf', 'F_zf', 'F_pf', 'F_cf')
PUSH_RA = re.compile(r'^(\s*)R_rsp -= 8; \*\(uint64_t\*\)R_rsp = IMG \+ 0x[0-9a-f]+ULL;$')
PUSH = re.compile(r'^    \{ uint64_t v = (R_\w+); R_rsp -= 8; \*\(uint64_t\*\)R_rsp = v; \}$')
RET_ADDR = 'ctx->rip = *(uint64_t*)R_rsp; R_rsp += 8;'
CHK = 'x64_dispatch(ctx, 0x2e9cd0ULL)'
OTHER_CTX = re.compile(r'\b(\w+)\(\s*(?:\(\s*struct X64Ctx \*\s*\))?ctx\s*[,)]')
KNOWN = {'X64_CALL_DIRECT', 'x64_dispatch', 'x64_spin_yield', 'X64_LEAF_TICK', 'X64_SPIN_POINT', 'gow3_anim_espera', 'x64_unimpl'}
TABLES = {x.strip() for x in (Path(__file__).with_name('jump_tables.txt')).read_text().split('\n') if x.startswith('L_')}
STATS = Counter()
WHY = Counter()


def mask(text):
    m = 0
    for t in TOK.findall(text):
        m |= BIT[t]
    return m


def defs(text):
    m = 0
    for g in DEF.findall(text):
        for t in g:
            if t:
                m |= BIT[t]
    return m


def stores(text):
    return [(m[2] if m.re is STORE else m[2], m[0]) for m in sorted([*STORE.finditer(text), *VSTORE.finditer(text)], key=lambda m: m.start())]


def loads(text):
    return [(m[1], m[0]) for m in sorted([*LOAD.finditer(text), *VLOAD.finditer(text)], key=lambda m: m.start())]


class Func:
    pass


def clean(lines):
    """yields without the context, the stack protector's compare always equal, zero idioms without their operand"""
    out = []
    label = None
    sp = 'ctx->rsp = R_rsp; ' if any(l.startswith('    uint64_t R_rsp = ') for l in lines) else ''
    for l in lines:
        if l.startswith('L_0x'):
            label = l.split(':')[0]
        if label in TABLES and l.lstrip().startswith('default: {'):
            l = '        default: __builtin_unreachable(); /* no such entry in the table */'
            STATS['tables closed'] += 1
        elif 'x64_spin_yield(ctx)' in l:
            new = YIELD.sub(lambda m: m[1] + sp + 'x64_spin_yield(ctx); ', l)
            STATS['yields'] += new != l
            l = new
        elif 'x64_unimpl(ctx' in l:
            # it notes the instruction and changes nothing
            m = re.match(r'^(\s*)\(\{ .*?(x64_unimpl\(ctx, [^;]*\)); .*\}\);$', l)
            l = m[1] + m[2] + ';' if m else l
        elif 'return; }' in l or 'goto L_' in l:
            m = AFTER.match(l)  # what follows the last return, never reached
            l = m[1] if m else l
        out.append(l)
    lines = out
    # __stack_chk_fail
    if any(CHK in l for l in lines):
        label_at, units = {}, []
        for j, l in enumerate(lines):
            m = LABEL.match(l)
            if m:
                label_at[m[1]] = j
        for j, l in enumerate(lines):
            if CHK not in l:
                continue
            k = j - 1
            while k > 0 and not LABEL.match(lines[k]):
                k -= 1
            name = LABEL.match(lines[k])[1]
            ref = [i for i, x in enumerate(lines) if ('goto ' + name + ';') in x]
            # what comes right before the label
            p = k - 1
            while p > 0 and not lines[p].strip():
                p -= 1
            before = lines[p].strip()
            ok = all(re.fullmatch(r'\s*if \(!F_zf\) goto ' + name + ';', lines[i]) for i in ref)
            m = re.fullmatch(r'if \(F_zf\) goto (L_0x[0-9a-f]+);', before)
            closed = before.startswith('goto ') or before.endswith('return; }')
            if not ok or not (m or closed):
                WHY['protector left: ' + (before[:40] if ok else 'reached another way')] += 1
                continue
            for i in ref:
                lines[i] = '    /* stack protector */'
            if m:
                lines[p] = '    goto %s; /* stack protector */' % m[1]
            for i in range(k + 1, j + 1):
                lines[i] = '    __builtin_unreachable();' if i == j else ''
            STATS['protectors'] += 1
    # xor r, r / sub r, r / vxorps x, y, y
    for j, l in enumerate(lines):
        m = re.match(r'^(\s*uint(?:8|16|32|64)_t op1 = )(.*);$', l)
        if m and TOK.search(m[2]):
            k = [i for i in range(j + 1, min(j + 6, len(lines))) if lines[i].strip()][:2]
            if len(k) == 2:
                m2 = re.match(r'^(\s*uint(?:8|16|32|64)_t op2 = )(.*);$', lines[k[0]])
                if m2 and m2[2] == m[2] and 'X64_' not in m[2] and re.fullmatch(r'\s*uint\d+_t res = op1 [-^] op2;', lines[k[1]]):
                    lines[j], lines[k[0]] = m[1] + '0;', m2[1] + '0;'
                    STATS['zero idioms'] += 1
            continue
        m = re.match(r'^(\s*xv_u32 a = \(xv_u32\))\((V\d+)\)(; xv_u32 b = \(xv_u32\))\(\2\)(; xv_u64 r = \{0\};)$', l)
        if m:
            k = next((i for i in range(j + 1, min(j + 4, len(lines))) if lines[i].strip()), j)
            if re.fullmatch(r'\s*for \(int i = 0; i < 2; i\+\+\) \{ r\[i\] = XV_u64\(a\)\[i\] \^ XV_u64\(b\)\[i\]; \}', lines[k]):
                lines[j] = m[1] + '((xv128){0})' + m[3] + '((xv128){0})' + m[4]
                STATS['zero idioms'] += 1
    return lines


def promoted(name, body, jumped):
    """registers in locals for the functions scripts/promote_regs.py left in the context (many calls for their size: the
    calls cost little now)"""
    b = re.sub(r'X64_CALL_DIRECT\(ctx, 0x[0-9a-f]+ULL, f_(0x[0-9a-f]+)\)', r'x64_dispatch(ctx, D_\1)', body)
    b = re.sub(r'do \{ X64_LEAF_TICK\(ctx\); fi_(0x[0-9a-f]+)\(ctx\); \} while \(0\)', r'x64_dispatch(ctx, I_\1)', b)
    if re.search(r'\bfi?_0x|X64_LEAF|x64_unimpl|\bgow3_\w+\(', b):
        return None
    PR.MAX_CALL_DENSITY = 1e9
    try:
        new = PR.promote(name, b)
    except Exception as e:  # noqa: BLE001
        WHY['not promoted: %r' % e] += 1
        return None
    if new is None or re.search(r'ctx->vec', VSTORE.sub('', VLOAD.sub('', new))) and 'xv_ctx' not in new:
        return None
    AB.TAIL_TARGETS = jumped
    new = AB.process_function(name, new)

    def leaf(m):
        return m[1] + 'X64_LEAF_TICK(ctx); ' + m[2] + 'fi_' + m[3] + '(ctx)'
    new = re.sub(r'(\{ )((?:ctx->\w+ = [RF]_\w+; |xv_ctx_st\(&ctx->vec\[\d+\], V\d+\); )*) ?x64_dispatch\(ctx, I_(0x[0-9a-f]+)\)', leaf, new)
    new = re.sub(r'x64_dispatch\(ctx, D_(0x[0-9a-f]+)\)', r'X64_CALL_DIRECT(ctx, \1ULL, f_\1)', new)
    if re.search(r'\b[DI]_0x', new):
        return None
    STATS['promoted here'] += 1
    return new.rstrip('\n')


def constant(lines, j):
    """what a statement sets rax to: a number, or False for anything else"""
    m = re.fullmatch(r'\s*R_rax = (?:\(R_rax & ~0xFFULL\) \| )?\(*(?:\(?uint\d+_t\)?\(*)*(0x[0-9a-f]+)(?:ULL)?\)*;', lines[j])
    if m:
        return int(m[1], 16) & 0xff
    if re.fullmatch(r'\s*R_rax = \(uint64_t\)(?:\(uint32_t\))?\(res\);', lines[j]):
        near = [x.strip() for x in lines[max(0, j - 8):j] if x.strip()][-3:]
        if len(near) == 3 and near[0].endswith('op1 = 0;') and near[1].endswith('op2 = 0;'):
            return 0
    return False


def parse(name, body):
    f = Func()
    f.name, f.why, f.inline = name, None, name.startswith('fi_')
    f.lines = clean(body.split('\n'))
    f.sites, f.tails, f.returns, f.refs, f.al, f.indirect = [], [], [], set(), {}, set()
    lines = f.lines
    i = 0
    while i < len(lines) and 'registers promoted' not in lines[i]:
        i += 1
    if i == len(lines):
        f.why = 'not promoted'
        return f
    i += 1
    f.pro = {}
    while i < len(lines):
        m = PRO.match(lines[i])
        if m:
            f.pro[m[3]] = i
        elif not PRO0.match(lines[i]):
            break
        i += 1
    units = [[None, []]]
    stack = []
    for j in range(i, len(lines)):
        raw = lines[j]
        m = LABEL.match(raw)
        if m:
            units.append([m[1], []])
            continue
        line = YIELDS.sub(r'(void)R_rsp; \1', COMMENT.sub('', raw))
        s = line.strip()
        if not s:
            continue
        recs = units[-1][1]
        cond, depth0 = any(stack), not stack
        for h in OTHER_CTX.finditer(line):
            if h[1] not in KNOWN and not h[1].startswith('fi_0x'):
                f.why = f.why or 'calls ' + h[1]
        c = CALL.match(line)
        if c:
            pre, post = stores(c['pre']), loads(c['post'])
            callee = c['d'] or c['i']
            const = re.fullmatch(r'0x([0-9a-f]+)ULL', c['x'] or '')
            smask = 0
            for loc, _ in pre:
                smask |= BIT[loc]
            r = ('C', j, callee, smask, mask(c['x'] or ''))
            if cond:
                f.why = f.why or 'a call under a condition'
            if const:
                f.refs.add('f_0x' + const[1])
            recs.append(r)
            f.sites.append(r)
            if not callee and not const:
                f.indirect.add(j)
            if c['close'] and stack:
                stack.pop()
            continue
        t = TAIL.match(line)
        if t:
            callee = t['d'] or t['i']
            const = re.fullmatch(r'0x([0-9a-f]+)ULL', t['x'] or '')
            smask = 0
            for loc, _ in stores(t['pre']):
                smask |= BIT[loc]
            inner = t['head'].lstrip().startswith('default')
            r = ('J', j, callee, smask, mask(t['x'] or ''), 'f_0x' + const[1] if const else None, inner or cond or not depth0)
            recs.append(r)
            f.tails.append(r)
            continue
        if ('X64_CALL_DIRECT(' in line or 'x64_dispatch(' in line or re.search(r'\bfi_0x[0-9a-f]+\(ctx\)', line)):
            f.why = f.why or 'a call written another way'
        m = RETURN.match(line)
        if m and 'ctx->' not in m['head'].replace(RET_ADDR, '').replace('ctx->terminated = true;', ''):
            smask = 0
            for loc, _ in stores(m['pre']):
                smask |= BIT[loc]
            r = ('E', j, smask, mask(m['head']), bool(cond or not depth0 or COND.search(m['head'])))
            recs.append(r)
            f.returns.append(r)
            continue
        if ENDSPILL.match(raw) and not any(x.strip() for x in lines[j + 1:]):
            smask = 0
            for loc, _ in stores(raw):
                smask |= BIT[loc]
            r = ('E', j, smask, 0, False)
            recs.append(r)
            f.returns.append(r)
            continue
        rest = VSTORE.sub('', STORE.sub('', VLOAD.sub('', LOAD.sub('', line))))
        rest = rest.replace('ctx->spin_counter', '').replace('ctx->terminated', '').replace('ctx->rip', '')
        if 'return;' in line:
            f.why = f.why or 'a return written another way'
        if re.search(r'ctx->(?!fs_base|gs_base|image_base|hook_flag|stack_)', rest) or STORE.search(line) or VSTORE.search(line) or LOAD.search(line) or VLOAD.search(line):
            f.why = f.why or 'uses the context itself: ' + re.sub(r'0x[0-9a-f]+|\d+', '#', s)[:50]
        targets = tuple(GOTO.findall(line))
        sm = SIMPLE.match(line)
        if depth0 and s.startswith('goto '):
            recs.append(('G', j, targets))
        elif s.startswith('__builtin_unreachable()'):
            recs.append(('G', j, ()))
        elif sm and not cond:
            recs.append(('T', j, mask(sm[2]), BIT[sm[1]], BIT[sm[1]]))
        else:
            u = UCOMI.match(line)
            d = defs(line) | (UCOMI_SETS if 'XV_UCOMI_L(' in line else 0)
            pm = PUSH.match(raw)
            if targets:
                recs.append(('B', j, targets, mask(line), d))
            recs.append(('T', j, mask(line), UCOMI_SETS if u and not cond else 0, d, pm[1] if pm else None))
        for k, ch in enumerate(line):
            if ch == '{':
                seg = line[:k]
                cut = max(seg.rfind(';'), seg.rfind('}'), seg.rfind('{'))
                stack.append(bool(COND.search(seg[cut + 1:])))
            elif ch == '}':
                if stack:
                    stack.pop()
                else:
                    f.why = f.why or 'braces'
    f.units = units
    f.index = {u[0]: k for k, u in enumerate(units) if u[0]}
    f.ends = [bool(u[1]) and (u[1][-1][0] in 'G' or (u[1][-1][0] == 'J' and not u[1][-1][6]) or (u[1][-1][0] == 'E' and not u[1][-1][4])) for u in units]
    for u in units:
        for r in u[1]:
            for t in (r[2] if r[0] in 'GB' else ()):
                if t not in f.index:
                    f.why = f.why or 'a jump out of the function'
    f.callees = {r[2] for r in f.sites if r[2]}
    # al tells a variadic function how many vector registers it was passed: a constant set just before the call
    if not f.why:
        joined = {t for u in units for r in u[1] if r[0] in 'GB' for t in r[2]}
        flat = []
        for u in units:
            if u[0] in joined:
                flat.append(None)
            for r in u[1]:
                if r[0] == 'C':
                    f.al[r[1]] = None
                    for q in reversed(flat):
                        if q is None or q[0] in 'GJE':
                            break
                        if q[0] == 'C':
                            f.al[r[1]] = False
                            break
                        if q[0] == 'T' and q[4] & BIT['R_rax']:
                            f.al[r[1]] = constant(lines, q[1])
                            break
                flat.append(r)
    return f


def forward(f, start, retd):
    """what may hold something at each call, jump and return: (per record index, at the returns)"""
    units, n = f.units, len(f.units)
    inn = [None] * n
    inn[0] = start
    at = {}
    work = deque([0])
    while work:
        k = work.popleft()
        d = inn[k]

        def to(t, v):
            old = inn[t]
            new = v if old is None else old | v
            if new != old:
                inn[t] = new
                if t not in work:
                    work.append(t)
        for r in units[k][1]:
            c = r[0]
            if c == 'T':
                d |= r[4]
            elif c == 'C':
                at[r[1]] = d
                d = (d & SAVED) | RSP | retd(r[2])
            elif c == 'B':
                for t in r[2]:
                    to(f.index[t], d | r[4])
            elif c == 'G':
                for t in r[2]:
                    to(f.index[t], d)
            else:
                at[r[1]] = d
        if not f.ends[k] and k + 1 < n:
            to(k + 1, d)
    return at


def backward(f, reads, retlive, dead=None):
    """live at entry, live after every call; what each call reads: reads(record), each return: retlive"""
    units, n = f.units, len(f.units)
    live_in = [0] * n
    after, push_live = {}, {}
    changed = True
    while changed:
        changed = False
        for k in range(n - 1, -1, -1):
            live = live_in[k + 1] if k + 1 < n and not f.ends[k] else 0
            for r in reversed(units[k][1]):
                c = r[0]
                if c == 'T':
                    if len(r) > 5 and r[5] and f.drop_push & BIT[r[5]]:
                        live |= RSP
                        continue
                    if dead is not None and r[3] and not live & r[3]:
                        dead.add(r[1])
                    elif dead is not None:
                        dead.discard(r[1])
                    live = (live & ~r[3]) | r[2]
                elif c == 'B':
                    live |= r[3]
                    for t in r[2]:
                        live |= live_in[f.index[t]]
                elif c == 'G':
                    live = 0
                    for t in r[2]:
                        live |= live_in[f.index[t]]
                elif c == 'C':
                    after[r[1]] = live
                    live = (live & ~(RET & ~0) if False else live) | reads(r) | r[4] | RSP
                elif c == 'J':
                    live = (live if r[6] else 0) | reads(r) | r[4]
                else:
                    live = (live if r[4] else 0) | (r[2] & retlive) | r[3]
            if live != live_in[k]:
                live_in[k] = live
                changed = True
    return live_in[0], after


def address_taken(eboot, texts):
    """functions something may reach without naming them in a call"""
    out = set()
    d = eboot.read_bytes()
    for p in range(0, len(d) - 24, 8):
        if d[p + 8] == 8:
            _, info, add = struct.unpack_from('<QQQ', d, p)
            if info == 8 and add < 0x2000000:
                out.add('f_0x%x' % add)
    for t in texts.values():
        for m in re.finditer(r'IMG \+ (0x[0-9a-f]+)|image_base \+ (0x[0-9a-f]+)', PUSH_ALL.sub('', t)):
            out.add('f_' + (m[1] or m[2]))
    for p in [*(ROOT / 'switch/source').glob('*.[ch]*'), *(ROOT / 'switch/include').glob('*.h')]:
        for m in re.finditer(r'0x[0-9a-fA-F]{4,8}', p.read_text(errors='replace')):
            out.add('f_' + m[0].lower())
    return out


PUSH_ALL = re.compile(r'\*\(uint64_t\*\)(?:R_|ctx->)rsp = (?:IMG|ctx->image_base) \+ 0x[0-9a-f]+(?:ULL)?;')


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    game = Path(args[0]) if args else ROOT / 'switch/source/game'
    eboot = Path(sys.argv[sys.argv.index('--eboot') + 1]) if '--eboot' in sys.argv else ROOT / 'out/eboot.elf'
    if '--eboot' in sys.argv:
        args.remove(str(eboot)) if str(eboot) in args else None
    texts, funcs, where = {}, {}, {}
    for p in sorted(game.glob('game_*.c')):
        t = p.read_text()
        if MARK in t:
            sys.exit(p.name + ': already processed')
        texts[p] = t
    jumps = {'f_0x' + (a or b) for t in texts.values() for a, b in re.findall(
        r'(?:x64_dispatch\(ctx, 0x([0-9a-f]+)ULL\)|X64_CALL_DIRECT\(ctx, 0x[0-9a-f]+ULL, f_0x([0-9a-f]+)\)); return;', t)}
    for p, t in texts.items():
        for m in FUNC.finditer(t):
            end = t.find('\n}\n', m.end())
            body = t[m.end():end]
            where.setdefault(m[2], []).append((p, m.end(), end))
            if m[2] in funcs:
                STATS['copies'] += 1
                if funcs[m[2]].src != body:
                    sys.exit(m[2] + ': two different bodies')
                continue
            use = body
            if 'registers promoted' not in body and '--no-promote' not in sys.argv:
                use = promoted(m[2], body, jumps) or body
            f = parse(m[2], use)
            f.body, f.src = use, body
            funcs[m[2]] = f
    good = {n: f for n, f in funcs.items() if not f.why}
    for f in funcs.values():
        if f.why:
            WHY[f.why] += 1
    # who can be reached how
    called = {r[2] for f in good.values() for r in f.sites if r[2]}
    ext = address_taken(eboot, texts) & set(funcs)
    addressed = set(ext)
    for n, f in funcs.items():
        if f.why:
            ext |= set(re.findall(r'\bfi?_0x[0-9a-f]+\b', f.body))
            ext |= {'f_0x' + x for x in re.findall(r'(?:x64_dispatch\(ctx, |image_base \+ )0x([0-9a-f]+)ULL', f.body)}
        else:
            ext |= f.refs | {r[5] for r in f.tails if r[5]}
    jumped = {r[2] or r[5] for f in good.values() for r in f.tails if r[2] or r[5]}
    for f in funcs.values():
        if f.why:
            jumped |= {'f_0x' + (a or b) for a, b in re.findall(r'(?:x64_dispatch\(ctx, 0x([0-9a-f]+)ULL\)|X64_CALL_DIRECT\(ctx, 0x[0-9a-f]+ULL, f_0x([0-9a-f]+)\)); return;', f.body)}
    for n in good:
        if n.startswith('f_') and (int(n[4:], 16) >= 0x2e9c90 or (n not in called and n not in jumped)):
            ext.add(n)
    # a function something calls keeps the convention at its entry; what is only jumped to may be a piece of the jumper
    called_bad = {x for f in funcs.values() if f.why for x in re.findall(r'\bf_0x[0-9a-f]+\b', re.sub(r'(?:X64_CALL_DIRECT|x64_dispatch)\([^;\n]*\); return;', '', f.body))}
    genuine = called | called_bad | addressed | {n for n in ext if n not in jumped}
    pieces = {n for n in jumped if n not in genuine}
    STATS['pieces'] = len(pieces)

    def to_piece(r):
        t = r[2] or r[5]
        if t is None:
            return r[6]  # what a jump table does not name
        if r[5] and 0x2e9c90 <= int(r[5][4:], 16) <= 0x2eae40:
            return False
        return t not in genuine
    for f in good.values():
        f.cs_tails = any(to_piece(r) for r in f.tails)
        f.restore = f.name in pieces or f.cs_tails
        f.entry_all = f.name in pieces
        f.drop_push = 0
        if True:
            # the pushes of the first straight run, of registers still as they came (rax: only to align the stack)
            ok = (0 if f.restore else SAVED) | (0 if f.entry_all else BIT['R_rax'])
            seen = 0
            m = 0
            for r in [r for u in f.units[:1] for r in u[1]] + ([] if len(f.units) < 2 else [r for u in f.units[1:12] for r in u[1]]):
                if r[0] != 'T':
                    break
                if len(r) > 5 and r[5] and BIT[r[5]] & ok and not seen & BIT[r[5]] and not m & BIT[r[5]]:
                    m |= BIT[r[5]]
                    f.push_lines = getattr(f, 'push_lines', []) + [r[1]]
                seen |= r[4]
            # one push of each in the whole function
            for r in [r for u in f.units for r in u[1]]:
                if r[0] == 'T' and len(r) > 5 and r[5] and r[1] not in getattr(f, 'push_lines', []):
                    m &= ~BIT[r[5]]
            f.drop_push = m
    ra_readers = {n for n, f in funcs.items() if re.search(r'(?:R_|ctx->)rbp \+ 0x8ULL', f.body)}
    # 1. what each function itself may give back
    retd = {n: 0 for n in good}
    users = {}
    for n, f in good.items():
        for r in f.sites + f.tails:
            if r[2]:
                users.setdefault(r[2], set()).add(n)

    def rd(c):
        return retd[c] if c in retd else RET
    work, queued = deque(good), set(good)
    while work:
        n = work.popleft()
        queued.discard(n)
        f = good[n]
        at = forward(f, 0, rd)
        v = 0
        for r in f.returns:
            v |= at.get(r[1], 0)
        for r in f.tails:
            if r[1] in at:
                v |= rd(r[2]) if r[2] else RET
        v &= RET
        if v | retd[n] != retd[n]:
            retd[n] |= v
            for u in users.get(n, ()):
                if u not in queued:
                    queued.add(u)
                    work.append(u)
    # 2. what may come in
    din = {n: (ALL if f.entry_all else (ARGS if n in ext else 0) | RSP | SAVED) for n, f in good.items()}
    at_all = {}
    work, queued = deque(good), set(good)
    while work:
        n = work.popleft()
        queued.discard(n)
        f = good[n]
        at = at_all[n] = forward(f, din[n], rd)
        for r in f.sites + f.tails:
            c = r[2]
            if c in din and r[1] in at:
                v = at[r[1]] & (ALL if r[0] == 'J' and to_piece(r) else ARGS)
                if v | din[c] != din[c]:
                    din[c] |= v
                    if c not in queued:
                        queued.add(c)
                        work.append(c)
    # 3. what is read, what is wanted back
    reads_of = {n: 0 for n in good}
    wanted = {n: (RET | SAVED | RSP if n in ext or f.entry_all else 0) for n, f in good.items()}

    unknown, trial = [ARGS], [False]
    variadic = set()

    def needs(f, r):
        """the registers a call may read, whatever they hold"""
        j, c = r[1], r[2]
        piece = r[0] == 'J' and to_piece(r)
        if c in reads_of:
            v = reads_of[c]
        elif piece:
            v = 0 if trial[0] else ALL
        elif trial[0]:
            v = 0
        elif j in f.indirect:
            v = unknown[0]
        else:
            v = ARGS
            if not c and f.al.get(j) is False:
                v &= ~VARGS | bits('V0', 'V1')  # an import, not a variadic one: none takes more
        if not piece:
            v &= ~SAVED  # X64Ctx keeps what the callers had there: this function's own values are not the callee's business
        al = f.al.get(j)
        if al is False and not c:
            v &= ~BIT['R_rax']
        if al not in (None, False) and al <= 8 and (c in variadic or (not c and j not in f.indirect)):
            v &= ~sum(BIT['V%d' % i] for i in range(al if c else max(al, 2), 8))
        return v

    def reads_at(n):
        at, f = at_all[n], good[n]

        def g(r):
            d = at.get(r[1], 0)
            v = needs(f, r)
            if r[0] == 'J' and to_piece(r):
                return (v | SAVED) & d & r[3] | RSP
            return v & d & r[3] | RSP
        return g
    result = {}

    def settle():
        work, queued = deque(good), set(good)
        rounds = 0
        while work:
            rounds += 1
            n = work.popleft()
            queued.discard(n)
            f = good[n]
            entry, after = backward(f, reads_at(n), wanted[n])
            result[n] = (entry, after)
            # a register this function never writes reaches its callees through the context
            rs = entry & sum(BIT[x] for x in f.pro if x in BIT)
            at = at_all[n]
            for r in f.sites + f.tails:
                if r[1] in at:
                    v = needs(f, r)
                    rs |= v & ~r[3] & at[r[1]]
            rs &= din[n]
            if rs != reads_of[n]:
                reads_of[n] = rs
                for u in users.get(n, ()):
                    if u not in queued:
                        queued.add(u)
                        work.append(u)
            for r in f.sites:
                c = r[2]
                if c in wanted and r[1] in after:
                    v = after[r[1]] & RET
                    if v | wanted[c] != wanted[c]:
                        wanted[c] |= v
                        if c not in queued:
                            queued.add(c)
                            work.append(c)
            for r in f.tails:
                c = r[2]
                if c in wanted and wanted[n] | wanted[c] != wanted[c]:
                    wanted[c] |= wanted[n]
                    if c not in queued:
                        queued.add(c)
                        work.append(c)

        return rounds
    # What a call with an unknown target needs is what some function reached that way reads: first as if such calls read
    # nothing, then with what the functions something may reach without a name were seen to read
    trial[0] = True
    for n, f in good.items():
        e, _ = backward(f, reads_at(n), 0)
        if e & VARGS == VARGS and e & BIT['R_rax']:
            variadic.add(n)
    print('variadic:', sorted(variadic))
    unknown[0] = 0
    kept_wanted = dict(wanted)
    for n in wanted:
        wanted[n] = 0
    trial[0] = True
    settle()
    first = {n: reads_of[n] for n in good}
    mentioned, foreign = 0, {}
    for n, f in funcs.items():
        if f.why and n.startswith('f_'):
            m, met = 0, set()
            for x, i, eq in re.findall(r'(?:ctx->|\bR_)(?:(r\w+)|vec\[(\d+)\])( = (?!=))?', re.sub(r'xv_ctx_ld\(&ctx->vec\[\d+\]\)|R_\w+ = ctx->\w+;|ctx->\w+ = R_\w+;|xv_ctx_st\(&ctx->vec\[\d+\], V\d+\)|uint64_t R_', '', f.body)):
                x = 'V' + i if i else 'R_' + x
                if x in BIT and x not in met:
                    met.add(x)
                    m |= 0 if eq else BIT[x]
            for x in re.findall(r'\bV\d+\b', re.sub(r'xv_ctx_st[^;]*;|V\d+ = xv_ctx_ld[^;]*;', '', f.body)):
                m |= BIT[x]
            mentioned |= m & ARGS
            for x in NAMES:
                if m & ARGS & BIT[x] and x[0] == 'V' and int(x[1:]) > 2:
                    foreign.setdefault(x, []).append(n)
    if '--roots' in sys.argv:
        t0 = dict(reads_of)
        for n in good:
            reads_of[n] = 0
        roots = {}
        for n, f in good.items():
            e, _ = backward(f, reads_at(n), 0)
            for x in ('R_r8', 'R_r9', 'V3', 'V4', 'V5', 'V6', 'V7'):
                if e & BIT[x] & din[n] and x in f.pro:
                    roots.setdefault(x, []).append(n)
        print('ROOTS', {k: (len(v), v[:14]) for k, v in roots.items()})
        reads_of.update(t0)
    trial[0] = False
    seen = Counter()
    for n in good:
        if n in ext:
            for x in NAMES:
                if reads_of[n] & ARGS & BIT[x]:
                    seen[x] += 1
    print(foreign, {x: [n for n in good if n in ext and first[n] & BIT[x]][:12] for x in ('V3', 'V4', 'V5', 'V6', 'V7')})
    print('really read by functions reached without a name:', dict(seen), '; the ones left alone mention', [x for x in NAMES if mentioned & BIT[x]])
    back = Counter()
    for n, f in good.items():
        for r in f.sites:
            if not r[2]:
                for x in ('R_rax', 'R_rdx', 'V0', 'V1'):
                    if result[n][1].get(r[1], 0) & BIT[x]:
                        back[x] += 1
    print('really wanted back from a call without a name:', dict(back))
    wanted.update(kept_wanted)
    for n in good:
        reads_of[n] = 0
    unknown[0] = ARGS
    rounds = settle()
    STATS['rounds'] = rounds
    # 4. written back
    f_named = {x for f in funcs.values() if f.why for x in re.findall(r'\bf_0x[0-9a-f]+\b', f.body)}
    odd, by = Counter(), Counter()
    new_body = {}
    for n, f in good.items():
        lines = f.lines
        at, (entry, after) = at_all[n], result[n]
        dead = set()
        backward(f, reads_at(n), wanted[n], dead)
        g = reads_at(n)
        for r in f.sites:
            j = r[1]
            if j not in at:
                continue  # never reached
            c = CALL.match(COMMENT.sub('', lines[j]))
            need = g(r)
            live = after.get(j, 0)
            keep = [t for x, t in stores(c['pre']) if BIT[x] & need]
            back = rd(r[2])
            kpost = [t for x, t in loads(c['post']) if BIT[x] & live & back and x != 'R_rsp']
            STATS['calls'] += 1
            for x, _ in stores(c['pre']):
                if BIT[x] & need:
                    by[('unnamed ' if not r[2] else 'foreign ' if r[2] not in good else 'known ') + x] += 1
            STATS['stores before'] += len(stores(c['pre']))
            STATS['stores after'] += len(keep)
            STATS['reloads before'] += len(loads(c['post']))
            STATS['reloads after'] += len(kpost)
            for x, _ in loads(c['post']):
                if BIT[x] & live & ~back & ~RSP & ~SAVED:
                    odd[x] += 1
            sp = 'R_rsp += 8; ' if any(x == 'R_rsp' for x, _ in loads(c['post'])) else ''
            if not sp and live & RSP:
                sp = 'R_rsp += 8; '
            to = re.fullmatch(r'x64_dispatch\(ctx, 0x([0-9a-f]+)ULL\)', c['call'])
            call = c['call']
            if to and 0x2e9c90 <= int(to[1], 16) <= 0x2eae40 and not int(to[1], 16) & 15:
                call = call.replace('x64_dispatch', 'x64_import')
                STATS['imports'] += 1
            lines[j] = (c['ind'] + '({ ' + (c['tick'] or '') + ''.join(t.rstrip() + ' ' for t in keep).replace('xv_ctx_st(', 'xv_ctx_sta(') +
                        call + '; ' + sp + ''.join(t.rstrip() + ' ' for t in kpost) + '});' + (c['close'] or ''))
            if r[2] and r[2] not in ra_readers:
                k = j - 1
                while not lines[k].strip():
                    k -= 1
                m = PUSH_RA.match(lines[k])
                if m:
                    lines[k] = m[1] + 'R_rsp -= 8;'
                    STATS['return addresses'] += 1
        for r in f.tails:
            j = r[1]
            if j not in at:
                continue
            c = TAIL.match(COMMENT.sub('', lines[j]))
            need = g(r) | (SAVED if f.restore else 0)
            keep = [t for x, t in stores(c['pre']) if BIT[x] & need]
            STATS['tail stores before'] += len(stores(c['pre']))
            STATS['tail stores after'] += len(keep)
            piece = to_piece(r)
            lines[j] = c['head'] + (c['tick'] or '') + ''.join(t.rstrip() + ' ' for t in keep).replace('xv_ctx_st(', 'xv_ctx_st(' if piece else 'xv_ctx_sta(') + c['call'] + '; return; }' + c['close']
        for r in f.returns:
            j = r[1]
            raw = lines[j].replace(RET_ADDR, 'R_rsp += 8;')
            want = (wanted[n] & (RET & at.get(j, 0) | RSP)) | (SAVED if f.restore else 0)
            if ENDSPILL.match(raw) and 'return;' not in raw:
                keep = [t for x, t in stores(raw) if BIT[x] & want]
                lines[j] = '    ' + ''.join(t.rstrip() + ' ' for t in keep).replace('xv_ctx_st(', 'xv_ctx_sta(')
                continue
            m = RETURN.match(raw)
            keep = [t for x, t in stores(m['pre']) if BIT[x] & want]
            STATS['returns'] += 1
            STATS['return stores before'] += len(stores(m['pre']))
            STATS['return stores after'] += len(keep)
            lines[j] = m['head'] + '{ ' + ''.join(t.rstrip() + ' ' for t in keep).replace('xv_ctx_st(', 'xv_ctx_sta(') + 'return; }'
        for j in getattr(f, 'push_lines', []):
            if f.drop_push & BIT[PUSH.match(lines[j])[1]]:
                lines[j] = '    R_rsp -= 8;'
                STATS['pushes'] += 1
        for x, j in f.pro.items():
            if x in BIT and not BIT[x] & entry:
                m = PRO.match(lines[j])
                lines[j] = '    %s %s = %s;' % (m[2], x, '{0}' if m[2] == 'xv128' else '0')
                STATS['entry loads cut'] += 1
            elif x in BIT:
                STATS['entry loads kept'] += 1
        for j in dead:
            if re.match(r'^\s*F_\w+ = [^;]*;\s*$', lines[j]):
                lines[j] = ''
                STATS['flags'] += 1
        if not f.restore and not f.entry_all:
            k = next(i for i, l in enumerate(lines) if 'registers promoted' in l)
            lines[k] += '\n    /* whole (x86_calls.py) */'
        new_body[n] = '\n'.join(lines)
    for k, v in sorted(STATS.items()):
        print(f'{k}: {v}')
    print('stored for a call:', dict(sorted(by.items())))
    print('left alone:', dict(WHY))
    print('live after a call and not given back by it:', dict(odd))
    if '--facts' in sys.argv:  # for a test: name, whether anything may call it, what it gives back
        for n in good:
            print('FACT', n, int(n in ext), hex(wanted[n]), hex(din[n]))
    if '--dry' in sys.argv:
        return
    # functions only their own file calls, by name: the compiler may inline them and give them its own convention
    used_in = {}
    for p, t in texts.items():
        for x in set(re.findall(r'X64_CALL_DIRECT\(ctx, 0x[0-9a-f]+ULL, (f_0x[0-9a-f]+)\)', t)):
            used_in.setdefault(x, set()).add(p)
    own = {}
    for n in good:
        if n.startswith('f_') and n not in ext and n not in f_named and used_in.get(n) == {where[n][0][0]}:
            own[n] = where[n][0][0]
    STATS['own file only'] = len(own)
    print('own file only:', len(own))
    for name in ('game_funcs.h', 'dispatch_table.c'):
        q = game / name
        if q.exists():
            q.write_text('\n'.join(l for l in q.read_text().split('\n') if not (set(re.findall(r'\bf_0x[0-9a-f]+\b', l)) & set(own))))
    for p, t in texts.items():
        out, pos = [], 0
        spots = sorted((a, b, n) for n, places in where.items() if n in new_body for q, a, b in places if q == p)
        for a, b, n in spots:
            out += [t[pos:a], new_body[n]]
            pos = b
        out.append(t[pos:])
        whole = ''.join(out)
        mine = {n for n, q in own.items() if q == p}
        whole = re.sub(r'^void (f_0x[0-9a-f]+)\(X64Ctx \*ctx\)( \{|;)$', lambda m: ('static ' if m[1] in mine else '') + m[0] if m[1] not in own or m[1] in mine else '', whole, flags=re.M)
        out = [whole]
        p.write_text(MARK + '\n#pragma GCC diagnostic ignored "-Wunused-but-set-variable"\n' + ''.join(out))


if __name__ == '__main__':
    main()
