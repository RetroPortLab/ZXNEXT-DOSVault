#!/usr/bin/env python3
"""check_video.py folder: compares tb_video.v's frames with the picture they
should show, pixel by pixel"""
import os, sys

def px(x, y):
    if x in (0, 319) or y in (0, 199): return 255
    if x % 8 == 0 and y % 8 == 0: return 254
    return ((y >> 4) & 7) << 4 | ((x >> 4) & 15)
def pal(c): return 0xFFFFFF if c == 255 else 0xFF0000 if c == 254 else ((c * 0x12D6A5) ^ 0x3C5A69) & 0xFFFFFF      # (all 24 bits are used)
half = lambda c: (c >> 1) & 0x7F7F7F

def rows(n, d):            # the rows shown on n lines: a row is d fifths of a line high
    r, acc, out = 0, 0, []
    for _ in range(n):
        out.append((r, acc + 5 >= d))
        acc += 5
        if acc >= d: acc -= d; r += 1
    return out

#        name        width height x0  y0  hn  d  lines scan
MODES = [('v480_43', 720, 480, 40, 0, 2, 12, 480, 0), ('v480_sh', 720, 480, 40, 40, 2, 10, 400, 0), ('v15k', 1440, 240, 81, 20, 4, 5, 200, 0),
         ('v480_15', 720, 480, 40, 0, 2, 12, 480, 0), ('v720_43', 1280, 720, 160, 0, 3, 18, 720, 1), ('v720_sh', 1280, 720, 160, 60, 3, 15, 600, 0)]
bad_all = 0
for name, w, h, x0, y0, hn, d, n, scan in MODES:
    got = [int(l, 16) if 'x' not in l.lower() else -1 for l in open(os.path.join(sys.argv[1], name + '.txt')).read().split()]
    rs = rows(n, d)
    bad, first = 0, None
    if len(got) != w * h: print(name, 'size', len(got), 'not', w * h); bad_all += 1; continue
    for y in range(h):
        for x in range(w):
            want = 0
            if y0 <= y < y0 + n and x0 <= x < x0 + 320 * hn:
                r, last = rs[y - y0]
                want = pal(px((x - x0) // hn, r))
                if scan and last: want = half(want)
            if got[y * w + x] != want:
                bad += 1
                first = first or (x, y, hex(got[y * w + x]), hex(want))
    print(name, 'good' if not bad else '%d wrong, first %s' % (bad, first))
    bad_all += bad
sys.exit(bool(bad_all))
