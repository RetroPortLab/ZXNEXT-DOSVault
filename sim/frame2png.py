#!/usr/bin/env python3
"""frame2png.py frame.hex out.png: the simulated picture (32-bit words, as
$writememh writes them) in the hardware test's palette, enlarged 2 x"""
import struct, sys, zlib
w = [l.split('//')[0].strip() for l in open(sys.argv[1]) if not l.startswith(('@', '/'))]
px = bytearray()
for x in ' '.join(w).split():
    px += bytes(int(x[i:i + 2].replace('x', '0').replace('X', '0'), 16) for i in (6, 4, 2, 0))
pal = []
for i in range(256):
    h, l = i >> 5, (i & 31) * 255 // 31
    pal.append(bytes((l if h == 0 or h & 1 else 0, l if h == 0 or h & 2 else 0, l if h == 0 or h & 4 else 0)))
rows = b''
for y in range(200):
    r = b''.join(pal[p] * 2 for p in px[y * 320:y * 320 + 320])
    rows += (b'\0' + r) * 2
def chunk(t, d): return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
open(sys.argv[2], 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', 640, 400, 8, 2, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(rows)) + chunk(b'IEND', b''))
