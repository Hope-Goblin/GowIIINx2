#!/usr/bin/env python3
"""pack.py <out.zst> <folder with dksh_pack.bin and .idx>...: the modules of a bake (or of its parts) in one packed file
(sdmc:/switch/gow3/modules.zst, switch/source/modules_pack.c). Only needed to give new modules to a card whose shader
files are older: a bake made with this source has them already. Needs the zstd program."""
import struct, subprocess, sys, pathlib
out, found, data = pathlib.Path(sys.argv[1]), {}, bytearray()
for part in map(pathlib.Path, sys.argv[2:]):
    idx, modules = (part / 'dksh_pack.idx').read_bytes(), (part / 'dksh_pack.bin').read_bytes()
    assert struct.unpack_from('<II', idx) == (0x584b4447, 1), part
    for h, offset, size in struct.iter_unpack('<QII', idx[8:]):
        if h in found: continue
        module = modules[offset:offset + size]
        assert len(module) == size and module[:4] == b'DKSH', (part, hex(h))
        found[h] = (len(data), size)
        data += module
base = 16 + 16 * len(found)
head = struct.pack('<IIII', 0x4d4b4447, len(found), base + len(data), 0)
head += b''.join(struct.pack('<QII', h, base + found[h][0], found[h][1]) for h in sorted(found))
out.parent.mkdir(parents=True, exist_ok=True)
raw = out.with_suffix('.raw')
raw.write_bytes(head + data)
subprocess.run(['zstd', '-q', '-f', '-19', '--long=27', '-T2', str(raw), '-o', str(out)], check=True)
raw.unlink()
print(f'{out}: {len(found)} modules, {base + len(data)} bytes, {out.stat().st_size} packed')
