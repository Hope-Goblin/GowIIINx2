#!/usr/bin/env python3
"""check.py <game.nro>: loads a game file as the console does (switch/source/game_reloc.h, compiled for this PC) and runs some of its
functions in an ARM emulator, with every import caught. Needs gcc and the unicorn package. Says OK, or stops at what is wrong."""
import ctypes, re, struct, subprocess, sys, tempfile
from pathlib import Path
from unicorn import Uc, UC_ARCH_ARM64, UC_MODE_ARM, UC_HOOK_CODE, UcError
from unicorn.arm64_const import UC_ARM64_REG_X0, UC_ARM64_REG_LR, UC_ARM64_REG_PC, UC_ARM64_REG_SP, UC_ARM64_REG_CPACR_EL1, UC_CPU_ARM64_MAX

here = Path(__file__).resolve().parent
inc = here.parents[1] / 'switch/include'
so = Path(tempfile.mkdtemp()) / 'check.so'
subprocess.run(['gcc', '-shared', '-fPIC', '-w', '-O1', f'-I{inc}', '-o', so, here / 'check.c'], check=True)
lib = ctypes.CDLL(str(so))
lib.check_import.argtypes = [ctypes.c_char_p, ctypes.c_uint64]
lib.check_relocate.argtypes = [ctypes.c_void_p, ctypes.c_uint64, ctypes.c_uint64, ctypes.POINTER(ctypes.c_char_p)]
lib.check_relocate.restype = ctypes.c_char_p
lib.check_ctx_size.restype = ctypes.c_uint64

data = Path(sys.argv[1]).read_bytes()
magic, _, size, _, to, ts, ro, rs, do, ds, bss = struct.unpack_from('<11I', data, 0x10)
assert magic == 0x304f524e and size == len(data) == ts + rs + ds and to == 0 and ro == ts and do == ts + rs, 'not a whole NRO'
assert not any(x & 0xfff for x in (size, bss, ts, rs, ds)), 'segments not in whole pages'
BASE, IMPORTS, STACK, CTX = 0x7100000000, 0x7200000000, 0x7300000000, 0x7400000000
names = re.findall(r'GAME_IMPORT\((\w+)\)', re.sub(r'/\*.*?\*/', '', (inc / 'game_imports.h').read_text(), flags=re.S))
keep = [n.encode() for n in names]
for i, n in enumerate(keep):
    lib.check_import(n, IMPORTS + i * 16)
image = ctypes.create_string_buffer(data + bytes(bss), size + bss)
missing = ctypes.c_char_p()
wrong = lib.check_relocate(image, size + bss, BASE, ctypes.byref(missing))
assert wrong is None, f'{wrong} {missing.value}'
info, = struct.unpack_from('<I', image, 0x8c)
abi, ctx_size, table, count_at, fa, fb = struct.unpack_from('<IIQQQQ', image, info)
count, = struct.unpack_from('<Q', image, count_at - BASE)
want = int(re.search(r'GOW3_GAME_ABI (\d+)', (inc / 'game_file.h').read_text())[1])
assert (abi, ctx_size) == (want, lib.check_ctx_size()), ('interface', abi, ctx_size)
entries = [struct.unpack_from('<QQ', image, table - BASE + 16 * i) for i in range(count)]
assert all(BASE + 0x90 <= f < BASE + ts for _, f in entries), 'a function outside the code'
assert all(a[0] < b[0] for a, b in zip(entries, entries[1:])), 'the table is not in order'
assert {fa, fb} <= {f for _, f in entries} or fa != fb
print(f'{count} functions, {len(names)} names offered')

# every function once, with registers that point at empty memory: into the code and back, or to an import, is what is looked for
uc = Uc(UC_ARCH_ARM64, UC_MODE_ARM)
uc.ctl_set_cpu_model(UC_CPU_ARM64_MAX)  # the order of memory uses LDAPR, newer than the default processor
uc.mem_map(BASE, size + bss)
uc.mem_write(BASE, image.raw)
for at, n in ((IMPORTS, 0x10000), (STACK, 0x100000), (CTX, 0x200000)):
    uc.mem_map(at, n)
uc.mem_write(IMPORTS, struct.pack('<I', 0xd65f03c0) * 0x4000)  # ret
uc.reg_write(UC_ARM64_REG_CPACR_EL1, 3 << 20)
asked, end = {}, IMPORTS + 0xf000
uc.hook_add(UC_HOOK_CODE, lambda u, a, s, d: asked.__setitem__(a, asked.get(a, 0) + 1), begin=IMPORTS, end=IMPORTS + 16 * len(names))
back = other = 0
why = {}
for rva, f in entries[::max(1, count // 1500)]:
    ctx = bytearray(ctx_size)
    for r in range(16):
        struct.pack_into('<Q', ctx, 8 * r, CTX + 0x100000 + r * 0x2000)
    uc.mem_write(CTX, bytes(ctx))
    uc.mem_write(CTX + 0xe0000, bytes(0x40000))
    uc.reg_write(UC_ARM64_REG_X0, CTX), uc.reg_write(UC_ARM64_REG_SP, STACK + 0xf0000), uc.reg_write(UC_ARM64_REG_LR, end)
    try:
        uc.emu_start(f, end, count=20000)
        back += uc.reg_read(UC_ARM64_REG_PC) == end
        other += uc.reg_read(UC_ARM64_REG_PC) != end
    except UcError as e:  # the game's own pointers lead nowhere here; a jump to nowhere is another matter
        pc = uc.reg_read(UC_ARM64_REG_PC)
        assert BASE <= pc < BASE + ts or IMPORTS <= pc < IMPORTS + 0x10000, f'{rva:#x} went to {pc:#x}: {e}'
        other += 1
        why[str(e)] = why.get(str(e), 0) + 1
print(f'{back} ran to the end, {other} stopped at data that is not here; asked for {len(asked)} different names')
assert not any('INSN' in w or 'instruction' in w for w in why), why
assert back > other // 8 and asked
print('OK')
