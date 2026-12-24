#!/usr/bin/env python3
"""Reads `objdump -d` on stdin and lists every SVC of the program (switch2/check-elf.sh); from blur-nx (brendongl)."""
import re, sys
allowed = lambda v: 0x01 <= v <= 0x29 or 0x2C <= v <= 0x2D or 0x32 <= v <= 0x36 or v == 0x80
fn = None; fn_addr = None
svcs = {}          # imm -> set of (fn, addr)
calls = {}         # target addr -> set of caller fn
cntvct = set()
head = re.compile(r"^([0-9a-f]+) <(.+)>:$")
ins = re.compile(r"^\s*[0-9a-f]+:\s+(\S+)\s*(.*)$")
for line in sys.stdin:
    m = head.match(line)
    if m:
        fn_addr, fn = m.group(1).lstrip("0"), m.group(2); continue
    m = ins.match(line)
    if not m: continue
    op, args = m.group(1), m.group(2)
    if op == "svc":
        svcs.setdefault(int(args.split("#")[1].split()[0], 16), set()).add((fn, fn_addr))
    elif op in ("bl", "b"):
        t = args.split()[0] if args else ""
        calls.setdefault(t, set()).add(fn)
    if "cntvct_el0" in args:
        cntvct.add(fn)
bad = False
# svcUnmapTransferMemory (libounce's tmemUnmap, from tmemClose) runs only on a mapped transfer memory: with no
# svcMapTransferMemory (0x51) in the program it is never reached
unreached = {0x52} if 0x51 not in svcs else set()
print("SVCs used:")
for imm in sorted(svcs):
    ok = allowed(imm) or imm in unreached
    where = ", ".join(sorted(f for f, _ in svcs[imm]))[:160]
    print(f"  svc 0x{imm:02x}  {'ok' if ok else 'NOT-ALLOWED'}  in {where}")
    if not ok:
        bad = True
        for f, a in svcs[imm]:
            callers = sorted(calls.get(a, ()))
            who = ", ".join(callers[:10]) or "(no direct call)"
            print(f"      {f} called from: {who}")
print(f"cntvct_el0 reads: {len(cntvct)} {sorted(cntvct)[:5]}")
bad = bad or bool(cntvct)
print("svc-audit: FAIL" if bad else "svc-audit: OK")
sys.exit(1 if bad else 0)
