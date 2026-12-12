#!/usr/bin/env python3
"""ngemu's pictures (*.raw) to PNGs, or to one sheet.
    raw2png.py folder            each
    raw2png.py folder sheet.png [columns] [name ...]
"""
import glob, os, struct, sys, zlib
W, H = 320, 200


def load(f):
    d = open(f, 'rb').read()
    pal = [d[64000 + i * 3:64003 + i * 3] for i in range(256)]
    return [b''.join(pal[v] for v in d[y * W:y * W + W]) for y in range(H)]


def save(f, rows):
    ch = lambda t, b: struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b))
    open(f, 'wb').write(b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', len(rows[0]) // 3, len(rows), 8, 2, 0, 0, 0)) +
                        ch(b'IDAT', zlib.compress(b''.join(b'\0' + r for r in rows), 6)) + ch(b'IEND', b''))


folder = sys.argv[1]
if len(sys.argv) < 3:
    for f in glob.glob(os.path.join(folder, '*.raw')):
        if os.path.getsize(f) == 64768: save(f[:-4] + '.png', load(f))
else:
    cols = int(sys.argv[3]) if len(sys.argv) > 3 else 4
    names = [os.path.join(folder, n + '.raw') for n in sys.argv[4:]] or sorted(f for f in glob.glob(os.path.join(folder, '*.raw')) if os.path.getsize(f) == 64768)
    pics = [load(f) for f in names]
    rows = []
    for i in range(0, len(pics), cols):
        line = pics[i:i + cols] + [[b'\x40' * (W * 3)] * H] * (cols - len(pics[i:i + cols]))
        rows += [b'\0\0\0\0\0\0'.join(p[y] for p in line) for y in range(H)] + [bytes((W * cols + 2 * (cols - 1)) * 3)] * 2
    save(sys.argv[2], rows)
    print([os.path.basename(n)[:-4] for n in names])
