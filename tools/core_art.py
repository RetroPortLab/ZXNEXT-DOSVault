#!/usr/bin/env python3
"""The cores-screen pictures, step 2: core_art.cs's 258 x 108 raw RGB, with the
Retro Port Lab logo put on pixel for pixel, to a core.nxi and a preview.
    core_art.py n in.rgb logo.txt out.nxi preview.png     (n: the picture, 1 to 6)
The logo (assets/retro_port_lab_logo.txt, read from Tyke's own pictures) keeps
its exact colours; the rest is dithered, but for picture 5 and plain grounds."""
import struct, sys, zlib
from collections import Counter
W, H, SCALE = 258, 108, 4
FIXED = bytes.fromhex("000001002a01ff01920125017b01e40159000301fd00f000fc01b70055001700")
SKY, FLOOR = (36, 36, 109), (0, 0, 72)
n, src = int(sys.argv[1]), open(sys.argv[2], 'rb').read()
mug, word = [p.split('\n') for p in open(sys.argv[3]).read().strip('\n').split('\n\n')]
INK = {'R': (6, 1, 1), 'B': (1, 2, 6), 'K': (0, 0, 0)}                        # 0 to 7 each
PAPER, RED, CYAN, WHITE = (6, 6, 6), (7, 1, 1), (0, 5, 7), (7, 7, 7)
put = {}                                                                  # the pixels that are the logo's
def stamp(x, y, rows, colour=None):
    for j, r in enumerate(rows):
        for i, c in enumerate(r):
            if c != '.': put[x + i, y + j] = colour or INK[c]
def box(x, y, w, h, side, top, stripe=3):                                    # the grey card in its red and blue border
    for j in range(h):
        for i in range(w):
            edge = i < side or i >= w - side or j < top or j >= h - top
            put[x + i, y + j] = (CYAN if j // stripe & 1 else RED) if edge else PAPER
def card(x, y, side=2, top=2):                                             # mug and words, 55 x 50 and a margin
    w = 59 + 2 * side; box(x, y, w, 53 + 2 * top, side, top)
    stamp(x + side + 7, y + top + 1, mug); stamp(x + side + 2, y + top + 46, word)
if n == 1:
    cx, cy = 54, 53.5
    for y in range(H):
        for x in range(W):
            d = ((x + .5 - cx) ** 2 + (y + .5 - cy) ** 2) ** .5
            if d < 40: put[x, y] = PAPER if d < 33 else CYAN if (y - 13) // 4 & 1 else RED
    stamp(31, 31, mug); stamp(153, 92, word, WHITE)
if n == 2: card(59, 11, 15, 3)
if n == 3: card(192, 25, 2, 2)
if n == 4:
    box(28, 45, 79, 56, 0, 3); stamp(45, 48, mug)
    stamp(40, 92, word)
if n == 5: card(12, 25, 2, 2)
if n == 6: card(21, 23, 2, 2)
def adjust(c):
    if n == 5: return list(c)
    g = 0.299 * c[0] + 0.587 * c[1] + 0.114 * c[2]
    return [(g + (v - g) * 1.15 - 128) * 1.1 + 128 for v in c]
s3 = lambda c: tuple(min(7, max(0, round(v * 7 / 255))) for v in c)
px = []
for i in range(0, len(src), 3):
    c = tuple(src[i:i + 3]); px.append(list(map(float, c)) if c in (SKY, FLOOR) else adjust(c))
first = list(dict.fromkeys([s3(SKY), s3(FLOOR)] + list(put.values())))
cols = first + [c for c, _ in Counter(s3(c) for i, c in enumerate(px) if (i % W, i // W) not in put).most_common() if c not in first][:211 - len(first)]
val = [tuple(v * 255 / 7 for v in c) for c in cols]
near = {}
def pick(c):
    k = tuple(round(v / 4) for v in c)
    if k not in near: near[k] = min(range(len(val)), key=lambda i: sum((a - b) ** 2 for a, b in zip(val[i], c)))
    return near[k]
idx = [0] * (W * H)
for y in range(H):
    for x in range(W):
        p = y * W + x; c = px[p]; raw = tuple(src[p * 3:p * 3 + 3])
        if (x, y) in put: idx[p] = cols.index(put[x, y]); continue
        if raw in (SKY, FLOOR): idx[p] = 0 if raw == SKY else 1; continue
        i = idx[p] = pick(c)
        if n == 5: continue
        e = [a - b for a, b in zip(c, val[i])]
        for dx, dy, f in ((1, 0, 7), (-1, 1, 3), (0, 1, 5), (1, 1, 1)):
            if 0 <= x + dx < W and y + dy < H:
                q = px[p + dx + dy * W]
                for k in range(3): q[k] += e[k] * f / 16
pal = bytearray(512); pal[:32] = FIXED
for i, (r, g, b) in enumerate(cols): pal[32 + 2 * i] = r << 5 | g << 2 | b >> 1; pal[33 + 2 * i] = b & 1
pal[454:456] = b"\xe3\x01"
open(sys.argv[4], 'wb').write(bytes(pal) + bytes(16 + idx[y * W + x] for x in range(W) for y in range(H)))
d = open(sys.argv[4], 'rb').read()
rgb = [bytes((d[2 * i] >> 5, d[2 * i] >> 2 & 7, (d[2 * i] & 3) << 1 | d[2 * i + 1] & 1)) for i in range(256)]
rgb = [bytes(v * 255 // 7 for v in c) for c in rgb]
rows = b''.join((b'\0' + b''.join(rgb[d[512 + x * H + y]] * SCALE for x in range(W))) * SCALE for y in range(H))
ch = lambda t, b: struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b))
open(sys.argv[5], 'wb').write(b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', W * SCALE, H * SCALE, 8, 2, 0, 0, 0)) + ch(b'IDAT', zlib.compress(rows)) + ch(b'IEND', b''))
print(len(d), 'bytes,', len(cols), 'colours')