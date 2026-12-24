#!/usr/bin/env python3
"""A made-up WAD with a few hand-written PS4 shaders, in the game's container format, to test the shader baker
(switch2/make.sh preload) without any game file:  fake_wad.py <folder>   (needs llvm-mc-20)

<folder>/game/CUSA01623/EXEC/WAD/PS4_LE/TEST.WAD and <folder>/own.tsv, the recipe lines gow3_preload takes last."""
import re
import struct
import subprocess
import sys
from pathlib import Path

VS = """
v_mov_b32_e32 v4, 1.0
v_mov_b32_e32 v5, 0
v_cvt_f32_u32_e32 v6, v0
v_mul_f32_e32 v7, 0.5, v6
v_add_f32_e32 v7, v7, v4
exp pos0 v6, v7, v5, v4 done
exp param0 v7, v6, v5, v4
s_endpgm
"""
PS = {
    'interp': """
s_mov_b32 m0, s0
v_interp_p1_f32 v2, v0, attr0.x
v_interp_p2_f32 v2, v1, attr0.x
v_interp_p1_f32 v3, v0, attr0.y
v_interp_p2_f32 v3, v1, attr0.y
v_mul_f32_e32 v4, v2, v3
v_max_f32_e32 v5, 0.5, v4
v_mov_b32_e32 v6, 1.0
exp mrt0 v2, v3, v5, v6 done vm
s_endpgm
""",
    'flat': """
v_mov_b32_e32 v0, 1.0
v_mov_b32_e32 v1, 0.5
exp mrt0 v0, v1, v1, v0 done vm
s_endpgm
"""}
MASK = (1 << 64) - 1


def assemble(text):
    r = subprocess.run(['llvm-mc-20', '--triple=amdgcn', '-mcpu=bonaire', '-show-encoding'], input=text, capture_output=True, text=True)
    if r.returncode or 'error' in r.stderr:
        sys.exit(r.stderr)
    code = b''.join(bytes(int(x, 16) for x in m.split(',')) for m in re.findall(r'encoding: \[([^\]]+)\]', r.stdout))
    code = struct.pack('<II', 0xBEEB03FF, 0) + code
    code += b'\0' * (-len(code) % 8)
    return code[:4] + struct.pack('<I', len(code) // 8 - 1) + code[8:]


def fnv(code):
    h = 1469598103934665603
    for (w,) in struct.iter_unpack('<I', code):
        h = ((h ^ w) * 1099511628211) & MASK
        if w == 0xBF810000:
            break
    return h


def shader(code, kind, regs):
    """Its Gnmx header (no user data), its code and the OrbShdr footer."""
    fixed = 60 if kind == 0 else 40
    header = struct.pack('<4sIII', b'\0\0\0\0', 0, 256, 0xFFFFFFFF) + b''.join(struct.pack('<I', r) for r in regs)
    header = header.ljust(max(fixed, 256), b'\0')
    footer = b'OrbShdr\0' + struct.pack('<I', len(code) << 8 | kind << 2) + b'\0' * 16
    return header + code + footer


def main():
    out = Path(sys.argv[1])
    wads = out / 'game/CUSA01623/EXEC/WAD/PS4_LE'
    wads.mkdir(parents=True, exist_ok=True)
    rsrc1 = 0xC0 << 12 | 1 << 6 | 3
    vs = assemble(VS)
    blob, lines = b'WADTEST\0' * 32, []
    for n, (name, text) in enumerate(PS.items()):
        ps = assemble(text)
        blob += shader(vs, 1, [rsrc1, 0, 0, 0, 0]).ljust(4096, b'\0')
        blob += shader(ps, 0, [rsrc1, 1 << 1, 0, 9, 2, 2, 1, 0, 0x10, 15]).ljust(4096, b'\0')
        for targets, fmt in ((1, 10), (2, 12)):  # an 8-bit and a 16-bit float colour target
            col = f'0:{fmt}/{0 if fmt == 10 else 7}/0/9/4567'
            lines.append(f'{len(lines)}\t{fnv(vs):016x}\t{fnv(ps):016x}\t{targets:016x}\t0\t{n:016x}\t0\t0\tRFETCH\tRVS\tRPS\tPSIN 0\tCOL {col}')
    (wads / 'TEST.WAD').write_bytes(blob)
    (out / 'own.tsv').write_text('\n'.join(lines) + '\n')
    print(f'{len(lines)} programs, WAD of {len(blob)} bytes')


if __name__ == '__main__':
    main()
