"""Makes next/resample.hex, the filter of next/resample.v: 16 taps at 256
places between two samples, 18 bits, 1.0 = 2^17.  The second half of the taps
is the first half mirrored, so 8 x 256 are kept: address {tap, place}.
A windowed sinc (Kaiser, beta 6) with its edge at 0.45 of the input's rate."""
import math, os
CUT, BETA, TAPS = 0.45, 6.0, 16
def i0(x):
    s = t = 1.0
    for k in range(1, 40): t *= (x / 2 / k) ** 2; s += t
    return s
def h(t):
    x = t - TAPS / 2
    w = i0(BETA * math.sqrt(max(0, 1 - (x / (TAPS / 2)) ** 2))) / i0(BETA)
    return w * 2 * CUT * (1 if x == 0 else math.sin(2 * math.pi * CUT * x) / (2 * math.pi * CUT * x))
rom = [0] * 2048
for f in range(128):
    c = [h(k + (f + .5) / 256) for k in range(TAPS)]
    s = sum(c); q = [round(v / s * 131072) for v in c]
    q[8 if f >= 128 else 7] += 131072 - sum(q)            # each place's taps add up to 1.0
    for k in range(8): rom[k << 8 | f] = q[k]; rom[k << 8 | 255 - f] = q[15 - k]
assert all(-131072 <= v < 131072 for v in rom)
p = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'next', 'resample.hex')
open(p, 'w', newline='\n').write(''.join('%05X\n' % (v & 0x3FFFF) for v in rom))
