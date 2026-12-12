#!/usr/bin/env python3
"""The cores-screen picture, step 2: photo_cut.ps1's 258 x 108 raw RGB to
core.nxi, and a preview made by reading that core.nxi back.
    photo_nxi.py in.rgb core.nxi preview.png
(The format, and the dithering to the Next's 9-bit colours, as NEXTOric's
tools/mknxi.py and photo_nxi.py, without needing Pillow.)"""
import struct, sys, zlib
from collections import Counter
W, H, SCALE = 258, 108, 4
FIXED = bytes.fromhex("000001002a01ff01920125017b01e40159000301fd00f000fc01b70055001700")
SKY, FLOOR = (36, 36, 109), (0, 0, 72)
src = open(sys.argv[1], 'rb').read()
def adjust(c):                                    # a little more colour and contrast
    g = 0.299 * c[0] + 0.587 * c[1] + 0.114 * c[2]
    return [(g + (v - g) * 1.15 - 128) * 1.1 + 128 for v in c]
px = []
for i in range(0, len(src), 3):
    c = tuple(src[i:i + 3]); px.append(list(map(float, c)) if c in (SKY, FLOOR) else adjust(c))
s3 = lambda c: tuple(min(7, max(0, round(v * 7 / 255))) for v in c)
bg = [s3(SKY), s3(FLOOR)]
cols = bg + [c for c, _ in Counter(map(s3, px)).most_common() if c not in bg][:209]
val = [tuple(v * 255 / 7 for v in c) for c in cols]
near = {}
def pick(c):
    k = tuple(round(v / 4) for v in c)
    if k not in near: near[k] = min(range(len(val)), key=lambda i: sum((a - b) ** 2 for a, b in zip(val[i], c)))
    return near[k]
idx = [0] * (W * H)
for y in range(H):
    for x in range(W):
        p = y * W + x; c = px[p]
        raw = tuple(src[p * 3:p * 3 + 3])
        if raw in (SKY, FLOOR): idx[p] = 0 if raw == SKY else 1; continue    # (the background stays plain)
        i = idx[p] = pick(c)
        e = [a - b for a, b in zip(c, val[i])]
        for dx, dy, f in ((1, 0, 7), (-1, 1, 3), (0, 1, 5), (1, 1, 1)):
            if 0 <= x + dx < W and y + dy < H:
                q = px[p + dx + dy * W]
                for k in range(3): q[k] += e[k] * f / 16
pal = bytearray(512); pal[:32] = FIXED
for i, (r, g, b) in enumerate(cols): pal[32 + 2 * i] = r << 5 | g << 2 | b >> 1; pal[33 + 2 * i] = b & 1
pal[454:456] = b"\xe3\x01"
open(sys.argv[2], 'wb').write(bytes(pal) + bytes(16 + idx[y * W + x] for x in range(W) for y in range(H)))
d = open(sys.argv[2], 'rb').read()
rgb = [bytes((d[2 * i] >> 5, d[2 * i] >> 2 & 7, (d[2 * i] & 3) << 1 | d[2 * i + 1] & 1)) for i in range(256)]
rgb = [bytes(v * 255 // 7 for v in c) for c in rgb]
rows = b''.join((b'\0' + b''.join(rgb[d[512 + x * H + y]] * SCALE for x in range(W))) * SCALE for y in range(H))
ch = lambda t, b: struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b))
open(sys.argv[3], 'wb').write(b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', W * SCALE, H * SCALE, 8, 2, 0, 0, 0)) + ch(b'IDAT', zlib.compress(rows)) + ch(b'IEND', b''))
print(len(d), 'bytes,', len(cols), 'colours')