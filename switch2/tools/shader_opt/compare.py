#!/usr/bin/env python3
"""compare.py <opt program> <file.ps.glsl>...: each pixel stage before and after gow3_glsl_opt.cpp, drawn by a software GPU (Mesa's
llvmpipe) with the same random textures, constants and inputs; the outputs compared. pip install moderngl numpy"""
import re, subprocess, sys, tempfile, os
import numpy as np, moderngl
N = 64
ctx = moderngl.create_context(standalone=True, backend='egl', require=430)
rng = np.random.default_rng(7)

def vertex(src):
    outs, body = [], []
    for flat, loc, typ, name in re.findall(r'layout\(location = (\d+)\)\s*((?:flat |noperspective |centroid |sample )*)in (\w+) (\w+)', src) and \
            [(m[1], m[0], m[2], m[3]) for m in re.findall(r'layout\(location = (\d+)\)\s*((?:flat |noperspective |centroid |sample )*)in (\w+) (\w+)', src)]:
        q = flat.replace('sample ', '')
        outs.append(f'layout(location = {loc}) {q}out {typ} o{loc};')
        n = {'float': 1, 'vec2': 2, 'vec3': 3, 'vec4': 4}.get(typ)
        if n is None: return None
        k = [f'{rng.uniform(.1,1):.3f} + {rng.uniform(-.9,.9):.3f} * p.x + {rng.uniform(-.9,.9):.3f} * p.y' for _ in range(n)]
        body.append(f'o{loc} = {typ}({", ".join(k)});')
    return '#version 430\n' + '\n'.join(outs) + '\nvoid main() { vec2 p = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0; gl_Position = vec4(p * 2.0 - 1.0, 0.5, 1.0);\n' + '\n'.join(body) + ' }'

def run(src, vs, state):
    prog = ctx.program(vertex_shader=vs, fragment_shader=src)
    outs = len(re.findall(r'layout\(location = \d+\) out ', src))
    fbo = ctx.framebuffer([ctx.renderbuffer((N, N), 4, dtype='f4') for _ in range(max(outs, 1))])
    fbo.use(); fbo.clear(0, 0, 0, 0)
    for unit, t in state['tex'].items(): t.use(unit)
    for b, buf in state['ubo'].items(): buf.bind_to_uniform_block(b)
    for b, buf in state['ssbo'].items(): buf.bind_to_storage_buffer(b)
    ctx.vertex_array(prog, []).render(moderngl.TRIANGLES, vertices=3)
    return [np.frombuffer(fbo.read(components=4, attachment=i, dtype='f4'), 'f4').reshape(N, N, 4) for i in range(max(outs, 1))]

def setup(src):
    st = dict(tex={}, ubo={}, ssbo={}, keep=[])
    size = {}
    for unit, typ in re.findall(r'layout\(binding = (\d+)\) uniform (\w+) \w+;', src):
        unit = int(unit); img = lambda *s: rng.random(s, dtype='f4').astype('f4')
        if typ == 'sampler2D':
            t = ctx.texture((32, 16), 4, (img(16, 32, 4) * 255).astype('u1').tobytes()); size[unit] = (32, 16)
        elif typ == 'sampler3D': t = ctx.texture3d((8, 8, 8), 4, (img(8, 8, 8, 4) * 255).astype('u1').tobytes())
        elif typ == 'samplerCube': t = ctx.texture_cube((8, 8), 4, (img(6, 8, 8, 4) * 255).astype('u1').tobytes())
        elif typ == 'sampler2DArray': t = ctx.texture_array((16, 16, 4), 4, (img(4, 16, 16, 4) * 255).astype('u1').tobytes())
        elif typ == 'sampler2DShadow': t = ctx.depth_texture((16, 16), img(16, 16).tobytes()); t.compare_func = '<='
        else: return None
        t.filter = (moderngl.LINEAR, moderngl.LINEAR); st['tex'][unit] = t
    for b, name in re.findall(r'layout\(binding = (\d+), std140\) uniform (\w+)', src):
        d = rng.uniform(.05, 1.2, 4096 * 4).astype('f4')
        if name == 'Gow3Draw':
            d[:] = 1
            for u, (w, h) in size.items():
                if u < 15: d[132 + u * 4:134 + u * 4] = (1 / w, 1 / h)
            d[128] = 0
        if name == 'AuxData': d[:] = 0; d[2] = d[3] = 1
        st['ubo'][int(b)] = ctx.buffer(d.tobytes())
    for b in re.findall(r'layout\(binding = (\d+), std430\)', src):
        st['ssbo'][int(b)] = ctx.buffer(rng.uniform(.05, 1.2, 4096 * 4).astype('f4').tobytes())
    return st

bad = skipped = 0; worst = []
for f in sys.argv[2:]:
    src = open(f).read(); out = tempfile.mktemp('.glsl')
    subprocess.run([sys.argv[1], f, out], check=True, stdout=subprocess.DEVNULL)
    new = open(out).read(); os.unlink(out)
    vs = vertex(src); st = setup(src) if vs else None
    if not st: skipped += 1; continue
    try: a = run(src, vs, st)
    except Exception as e: skipped += 1; print('original', f, str(e)[:200].replace('\n', ' ')); continue
    try: b = run(new, vs, st)
    except Exception as e: bad += 1; print('BROKEN', f, str(e)[:300]); continue
    e = 0; drawn = 0
    for x, y in zip(a, b):
        fin = np.isfinite(x) & np.isfinite(y)
        if (np.isnan(x) != np.isnan(y)).mean() > .01: e = 9
        d = np.abs(np.clip(x, 0, 1) - np.clip(y, 0, 1))[fin]; drawn += np.abs(x[fin]).sum()
        # as the screen would show it: sRGB encoded, in 255ths
        s = lambda v: np.where(v > .0031308, 1.055 * np.maximum(v, 1e-9) ** (1 / 2.4) - .055, 12.92 * v)
        if d.size: e = max(e, float(np.abs(s(np.clip(x, 0, 1)) - s(np.clip(y, 0, 1)))[fin].max()) * 255)
    worst.append((e, os.path.basename(f), drawn))
    if not drawn: skipped += 1
worst.sort(reverse=True)
print(f'{len(worst)} compared, {bad} broken, {skipped} not compared or empty; largest differences in 255ths:')
for w in worst[:12]: print('  %.2f  %s' % w[:2])
v = np.array([w[0] for w in worst]); print('median %.3f, over 1: %d' % (np.median(v), (v > 1).sum()))
