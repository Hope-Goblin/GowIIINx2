#!/usr/bin/env python3
"""make_buttons.py <CUSA01715 folder> [preview.png]

The Switch's button pictures (launcher option "Button pictures"): writes switch/gpulib/shim/gow3_buttons_data.inc, which
gow3_buttons.h puts over the game's own pictures as the renderer loads them. Every picture is drawn here, letters included.
Your copy of the game is read for one thing: the checksum by which the renderer knows each of its pictures.
Needs Pillow and numpy; run by hand when a picture changes, the result is in the repository."""
import math
import os
import struct
import sys

import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, '../../../switch/gpulib/shim/gow3_buttons_data.inc')
SS = 8  # drawn this many times larger
LIGHT, RING = (240, 240, 240), (237, 237, 237)


# --- letters: masks in a box of height 1 ------------------------------------------------------------------------------

def letter(ch, h):
    """A mask (L) of the letter, h pixels tall."""
    S = 4
    H = h * S
    t = .205  # stroke
    W = {'A': .92, 'B': .74, 'X': .92, 'Y': .92, 'L': .62, 'R': .80, 'Z': .74, '+': .8, '-': .8}[ch]
    im = Image.new('L', (max(1, round(W * H)), H), 0)
    d = ImageDraw.Draw(im)

    def poly(*p, fill=255):
        d.polygon([(x * H, y * H) for x, y in p], fill)

    def rect(x0, y0, x1, y1, fill=255):
        d.rectangle((x0 * H, y0 * H, x1 * H - 1, y1 * H - 1), fill)

    def bowl(x0, y0, x1, y1, fill=255):  # square on the left, round on the right
        r = (y1 - y0) / 2
        rect(x0, y0, x1 - r, y1, fill)
        d.pieslice(((x1 - 2 * r) * H, y0 * H, x1 * H - 1, y1 * H - 1), -90, 90, fill)

    if ch == 'A':
        m, a = W / 2, .135
        poly((0, 1), (m - a, 0), (m + a, 0), (W, 1), (W - .23, 1), (m, .20), (.23, 1))
        rect(.22, .60, W - .22, .60 + t * .85)
    elif ch == 'B':
        bowl(0, 0, W - .05, .54), bowl(0, .46, W, 1)
        bowl(t, t * .8, W - .05 - t, .54 - t * .42, 0), bowl(t, .46 + t * .42, W - t, 1 - t * .8, 0)
    elif ch == 'X':
        poly((0, 0), (.25, 0), (W, 1), (W - .25, 1)), poly((W, 0), (W - .25, 0), (0, 1), (.25, 1))
    elif ch == 'Y':
        m = W / 2
        poly((0, 0), (.24, 0), (m, .37), (W - .24, 0), (W, 0), (m + t / 2, .58), (m + t / 2, 1), (m - t / 2, 1), (m - t / 2, .58))
    elif ch == 'L':
        rect(0, 0, t, 1), rect(0, 1 - t * .9, W, 1)
    elif ch == 'R':
        poly((.30, .52), (.54, .50), (W, 1), (W - .245, 1))
        bowl(0, 0, W - .06, .60), bowl(t, t * .8, W - .06 - t, .60 - t * .8, 0), rect(0, 0, t, 1)
    elif ch == 'Z':
        rect(0, 0, W, t * .9), rect(0, 1 - t * .9, W, 1), poly((W - .26, t * .8), (W, t * .8), (.26, 1 - t * .8), (0, 1 - t * .8))
    else:
        rect(0, .5 - t * .5, W, .5 + t * .5)
        if ch == '+':
            rect(W / 2 - t * .5, .1, W / 2 + t * .5, .9)
    return im.resize((max(1, im.width // S), h), Image.BOX)


def text(im, s, cx, cy, h, color):
    """s centred on (cx, cy) of im, h tall."""
    h = max(1, round(h))
    g = [letter(c, h) for c in s]
    gap = round(h * .13)
    x = cx - (sum(m.width for m in g) + gap * (len(g) - 1)) / 2
    for m in g:
        fill = color if isinstance(color, Image.Image) else Image.new('RGBA', m.size, (*color, 255))
        im.paste(fill.resize(m.size), (round(x), round(cy - h / 2)), m)
        x += m.width + gap


# --- the pictures -----------------------------------------------------------------------------------------------------

def shade(w, h, top=(59, 59, 64), bottom=(23, 23, 26)):
    k = np.linspace(0, 1, h)[:, None, None]
    a = np.array(top) * (1 - k) + np.array(bottom) * k
    return Image.fromarray(np.repeat(a, w, 1).astype(np.uint8), 'RGB').convert('RGBA')


def prompt(s, w=64, h=64):
    """A button beside a text: a dark disc, or a plate for the shoulder buttons (as in God of War I and II's port)."""
    W, H = w * SS, h * SS
    m, ring = Image.new('L', (W, H), 0), Image.new('L', (W, H), 0)
    u = SS * min(w, h) / 64
    if s in 'ABXY+-':
        r = 29.5 * u
        box = (W / 2 - r, H / 2 - r, W / 2 + r, H / 2 + r)
        ImageDraw.Draw(m).ellipse(box, 255), ImageDraw.Draw(ring).ellipse(box, outline=255, width=round(3.2 * u))
        size = 33 if s not in '+-' else 38
    else:
        box = (W / 2 - 30.5 * u, H / 2 - 19 * u, W / 2 + 30.5 * u, H / 2 + 19 * u)
        big, small = 15 * u, 7 * u  # the outer top corner is rounder, as on the controller
        d0, d1 = ImageDraw.Draw(m), ImageDraw.Draw(ring)
        for (dr, bx, g) in ((d0, box, 0), (d1, box, 0), (d1, tuple(v + e for v, e in zip(box, (3.2 * u, 3.2 * u, -3.2 * u, -3.2 * u))), 3.2 * u)):
            f = 0 if g else 255
            left = 'L' in s
            for lx, ty, r in ((0, 0, big if left else small), (1, 0, small if left else big), (0, 1, small), (1, 1, small)):
                r -= g
                x0 = bx[0] if not lx else bx[2] - 2 * r
                y0 = bx[1] if not ty else bx[3] - 2 * r
                dr.ellipse((x0, y0, x0 + 2 * r, y0 + 2 * r), f)
            tl, tr, b = (big if left else small) - g, (small if left else big) - g, small - g
            dr.polygon([(bx[0] + tl, bx[1]), (bx[2] - tr, bx[1]), (bx[2], bx[1] + tr), (bx[2], bx[3] - b), (bx[2] - b, bx[3]),
                        (bx[0] + b, bx[3]), (bx[0], bx[3] - b), (bx[0], bx[1] + tl)], f)
        size = 25
    im = Image.new('RGBA', (W, H), (30, 30, 33, 0))
    im.paste(shade(W, H), (0, 0), m)
    im.paste(Image.new('RGBA', (W, H), (*RING, 255)), (0, 0), ring)
    text(im, s, W / 2, H / 2, size * u, LIGHT)
    return im


def qte(s):
    """A quick time event's button: light on black (the game adds the glow and the ring around it)."""
    n = 128 * SS
    im = Image.new('RGBA', (n, n), (0, 0, 0, 255))
    ImageDraw.Draw(im).ellipse((n * .11, n * .11, n * .89, n * .89), (10, 10, 10, 255))
    text(im, s, n / 2, n / 2, n * .52, LIGHT)
    return im


def qte_pair(upright, turned):
    """L1 below, L2 above it and upside down: the two halves of one picture."""
    n = 256 * SS // 2
    im = Image.new('RGBA', (n, n), (0, 0, 0, 255))
    text(im, turned, n * .5, n * (1 - .295), n * .21, (248, 248, 248))
    im = im.rotate(180)
    text(im, upright, n * .5, n * .705, n * .21, (248, 248, 248))
    return im


def ember(s):
    """L1/R1 of the weapons page: burning letters on a dark coin (its outline is another picture of the game)."""
    n = 144 * 4
    y, x = np.mgrid[0:n, 0:n] / (n / 2) - 1
    r = np.sqrt(x * x + y * y)[..., None]
    k = np.clip((.80 - r) / .55, 0, 1)
    a = (np.array((4, 2, 2)) * (1 - k) + np.array((52, 24, 24)) * k).astype(np.uint8)
    im = Image.fromarray(a, 'RGB').convert('RGBA')
    g = np.linspace(0, 1, 64)[:, None, None]
    fire = Image.fromarray(np.repeat(np.array((255, 214, 40)) * (1 - g) + np.array((236, 84, 8)) * g, 8, 1).astype(np.uint8), 'RGB').convert('RGBA')
    text(im, s, n / 2, n / 2, n * .36, fire)
    return im


def pad_face(s, x, y, w, h, cx, top):
    """A face button of the controller drawn on the Controls page, rings included: the w x h pixels of that picture at
    (x, y); its outer ring is 63 wide around cx and starts at top."""
    im = Image.new('RGBA', (w * SS, h * SS), (2, 0, 0, 255))
    d = ImageDraw.Draw(im)
    c = (232, 86, 64)
    for rx, t, b, line in ((31.4, 0, 57, 2.4), (27.4, 8, 55.6, 1.7)):
        d.ellipse([v * SS for v in (cx - rx - x, top + t - y, cx + rx - x, top + b - y)], outline=c, width=round(line * SS))
    text(im, s, (cx - x) * SS, (top + 32 - y) * SS, 29 * SS, c)
    return im


# --- BC1 and BC3 ------------------------------------------------------------------------------------------------------

def bc(im, alpha):
    a = np.asarray(im.convert('RGBA'), np.float64)
    h, w = a.shape[:2]
    a = np.pad(a, ((0, -h % 4), (0, -w % 4), (0, 0)), 'edge')
    out = b''
    q = lambda c: np.array([round(c[0] / 255 * 31), round(c[1] / 255 * 63), round(c[2] / 255 * 31)])
    up = lambda c: c * 255. / np.array([31, 63, 31])
    for y in range(0, a.shape[0], 4):
        for x in range(0, a.shape[1], 4):
            p = a[y:y + 4, x:x + 4].reshape(16, 4)
            if alpha:
                v = p[:, 3].round()
                a0, a1 = int(v.max()), int(v.min())
                if a0 == a1:
                    out += struct.pack('<BB6x', a0, a1)
                else:
                    lv = np.array([a0, a1] + [((7 - i) * a0 + i * a1) / 7 for i in range(1, 7)])
                    ix = np.abs(v[:, None] - lv).argmin(1)
                    out += struct.pack('<BB', a0, a1) + sum(int(i) << 3 * n for n, i in enumerate(ix)).to_bytes(6, 'little')
            c = p[:, :3]
            use = c[p[:, 3] > 0] if alpha and (p[:, 3] > 0).any() else c
            m = use.mean(0)
            ax = np.linalg.svd(use - m)[2][0] if len(use) > 1 else np.ones(3) / 3 ** .5
            s = (use - m) @ ax
            best = None
            for trim in (0, .04, .08):  # the ends of the line through the colours
                lo, hi = s.min() + trim * np.ptp(s), s.max() - trim * np.ptp(s)
                e0, e1 = q(np.clip(m + hi * ax, 0, 255)), q(np.clip(m + lo * ax, 0, 255))
                n0, n1 = (int(e[0]) << 11 | int(e[1]) << 5 | int(e[2]) for e in (e0, e1))
                if n0 < n1:
                    n0, n1, e0, e1 = n1, n0, e1, e0
                u0, u1 = up(e0), up(e1)
                lv = np.array([u0, u1, (2 * u0 + u1) / 3, (u0 + 2 * u1) / 3]) if n0 != n1 else np.array([u0] * 4)
                dist = ((c[:, None] - lv) ** 2).sum(2)
                err = (dist.min(1) * (p[:, 3] > 0 if alpha else 1)).sum()
                if best is None or err < best[0]:
                    best = err, n0, n1, dist.argmin(1)
            out += struct.pack('<HHI', best[1], best[2], sum(int(i) << 2 * n for n, i in enumerate(best[3])))
    return out


def unbc(b, w, h, alpha):
    """For the preview."""
    hd = bytearray(128)
    hd[:4] = b'DDS '
    struct.pack_into('<7I', hd, 4, 124, 0x1007, h, w, 0, 0, 0)
    struct.pack_into('<II4s', hd, 76, 32, 4, b'DXT5' if alpha else b'DXT1')
    struct.pack_into('<I', hd, 108, 0x1000)
    import io
    return Image.open(io.BytesIO(bytes(hd) + b)).convert('RGBA')


# --- the game's pictures: where each is in EXEC/WAD/PS4_LE/R_UI.WAD (its name there is of its contents) -----------------

def whole(im):
    return [(0, 0, None, im)]


def jobs():
    j = [('TXBA40AFD2.DB428DFA', whole(prompt('A'))), ('TX1BBACF4D.2E0253CF', whole(prompt('B'))),
         ('TX573C282A.E4490DC0', whole(prompt('X'))), ('TX64F3D812.CD2FFD2F', whole(prompt('Y'))),
         ('TX91A47980.237DCEAF', whole(prompt('L'))), ('TX5CED5AE9.16303354', whole(prompt('R'))),
         ('TX6FC83ACE.80BC4E8C', whole(prompt('ZL'))), ('TX67E86446.3AAC9982', whole(prompt('ZR'))),
         ('TXD43D1443.2B12201C', whole(prompt('-', 64, 40))),  # the touchpad's right half, which the port has on -
         ('TX9D590CC8.27D5BB88', whole(qte('A'))), ('TX7FF61BF7.CC842B4F', whole(qte('B'))),
         ('TXE8889579.E5F96F15', whole(qte('X'))), ('TX1F5FC983.E279E7A6', whole(qte('Y'))),
         ('TXFB91136E.B22AD3A4', whole(qte_pair('L', 'ZL'))), ('TX0FFF3CCB.E7CE8D75', whole(qte_pair('R', 'ZR'))),
         ('TX717943C8.BB70650A', [(736, 688, (144, 144), ember('L')), (880, 688, (144, 144), ember('R'))]),
         ('TXCE352DC5.E93C485F', [(x, y, (w, h), pad_face(s, x, y, w, h, cx, top)) for s, x, y, w, h, cx, top in (
             ('X', 752, 176, 64, 64, 784.4, 175.2), ('Y', 688, 224, 64, 64, 720.4, 232),
             ('A', 816, 224, 64, 64, 849.9, 232), ('B', 752, 288, 64, 48, 784.4, 288.4))])]
    return j


def checksum(b):
    h = 0xcbf29ce484222325
    for (v,) in struct.iter_unpack('<Q', b):
        h = (h ^ v) * 0x100000001b3 & 0xffffffffffffffff
        h ^= h >> 29
    return h


def main():
    wad = open(os.path.join(sys.argv[1], 'EXEC/WAD/PS4_LE/R_UI.WAD'), 'rb').read()
    pics, parts, words, shots = [], [], [], []
    for name, draw in jobs():
        at = wad.index(name.encode() + b'.dds\0') - 8
        dds = wad.index(b'DDS ', at)
        h, w = struct.unpack_from('<II', wad, dds + 12)
        levels, four = max(1, struct.unpack_from('<I', wad, dds + 28)[0]), wad[dds + 84:dds + 88]
        alpha = four == b'DXT5'
        bs, off, sums, made = 16 if alpha else 8, dds + 128, [], []
        for l in range(min(levels, 8)):
            lw, lh = max(1, w >> l), max(1, h >> l)
            n = ((lw + 3) // 4) * ((lh + 3) // 4) * bs
            level = wad[off:off + n]
            off += n
            if l < 3 and max(lw, lh) >= 32:
                sums.append(checksum(level))
            for x, y, size, im in draw:
                if size is None:
                    px, py, pw, ph = 0, 0, lw, lh
                else:
                    px, py, pw, ph = x >> l, y >> l, size[0] >> l, size[1] >> l
                    if px % 4 or py % 4 or pw % 4 or ph % 4:
                        continue  # too small to be seen: the game's own stays
                blocks = bc(im.resize((pw, ph), Image.BOX if min(pw, ph) < 32 else Image.LANCZOS), alpha)
                if l == 0:
                    old = unbc(wad[dds + 128:dds + 128 + n], lw, lh, alpha).crop((px, py, px + pw, py + ph))
                    shots.append((old, unbc(blocks, pw, ph, alpha)))
                made.append((l, px // 4, py // 4, (pw + 3) // 4, (ph + 3) // 4, blocks))
        for l, bx, by, bw, bh, blocks in made:
            parts.append((l, bx, by, bw, bh, len(words)))
            b = [blocks[i:i + bs] for i in range(0, len(blocks), bs)]
            i = 0
            while i < len(b):  # a count, then the block it repeats
                n = 1
                while i + n < len(b) and b[i + n] == b[i]:
                    n += 1
                words.append(n)
                words += struct.unpack('<%dQ' % (bs // 8), b[i])
                i += n
        pics.append((name, w, h, bs, sums, len(made)))
    with open(OUT, 'w', newline='\n') as f:
        f.write('/* Written by switch2/tools/buttons/make_buttons.py: the pictures are drawn there, none of them is the game\'s. */\n')
        f.write('const ButtonPicture kButtonPictures[] = { /* the game\'s picture (size, bytes per block, checksums of its first levels), parts */\n')
        for name, w, h, bs, sums, n in pics:
            s = ', '.join('0x%016xull' % v for v in (sums + [0, 0, 0])[:3])
            f.write(f'    {{{w}, {h}, {bs}, {{{s}}}, {n}}},\n')
        f.write('};\nconst ButtonPart kButtonParts[] = { /* level; x, y, width, height in blocks; where in kButtonBlocks */\n')
        f.write(''.join('    {%d, %d, %d, %d, %d, %d},\n' % p for p in parts))
        f.write('};\nconst uint64_t kButtonBlocks[] = { /* times, block */\n')
        for i in range(0, len(words), 8):
            f.write(' '.join('0x%xull,' % v for v in words[i:i + 8]) + '\n')
        f.write('};\n')
    print(f'{len(pics)} pictures, {len(parts)} parts, {len(words) * 8 >> 10} KB; {os.path.getsize(OUT) >> 10} KB of text')
    if len(sys.argv) > 2:
        S = 170
        sh = Image.new('RGB', (S * 11, (S * 2 + 10) * 2), (70, 70, 110))
        for i, pair in enumerate(shots):
            for k, im in enumerate(pair):
                im = im.resize((S - 8, max(1, (S - 8) * im.height // im.width)), Image.LANCZOS)
                sh.paste(im, (i % 11 * S + 4, i // 11 * (S * 2 + 10) + k * S + 4), im)
        sh.save(sys.argv[2])


main()
