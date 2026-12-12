#!/usr/bin/env python3
"""check_sound.py sound.txt: what tb_sound.v heard, stretch by stretch"""
import math, sys
v = [tuple(map(int, l.split())) for l in open(sys.argv[1]) if 'x' not in l]
print(len(v), 'samples')
def stretch(name, a, b):
    s = v[int(a * 48):int(b * 48)]
    for side in (0, 1):
        x = [t[side] for t in s]; mean = sum(x) / len(x); x = [t - mean for t in x]
        rms = math.sqrt(sum(t * t for t in x) / len(x))
        best = max(((abs(sum(t * complex(math.cos(2 * math.pi * f * i / 48000), math.sin(2 * math.pi * f * i / 48000)) for i, t in enumerate(x))), f) for f in range(100, 3000, 10))) if rms > 5 else (0, 0)
        print('%-22s %s rms %6.0f peak %6.0f mean %5.0f strongest %d Hz' % (name, 'LR'[side], rms, max(map(abs, x)), mean, best[1]))
stretch('note', 12, 40); stretch('key up', 70, 80); stretch('silence', 82, 85); stretch('samples, stereo', 86, 104); stretch('samples, mono', 106, 114); stretch('paused', 116, 119)
