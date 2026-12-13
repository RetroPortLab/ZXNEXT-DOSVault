"""Makes next/wavetable.hex, the interpolator of next/wavetable.v: 4 taps at
256 places between two samples, 18 bits, 1.0 = 2^17; address {tap, place}, tap
0 the oldest sample.  A windowed sinc (Kaiser), each place adding up to 1.0."""
import math, os
CUT, BETA = 0.42, 3.0
def i0(x):
    s = t = 1.0
    for k in range(1, 40): t *= (x / 2 / k) ** 2; s += t
    return s
def h(x):                                  # x: -2 .. 2 samples
    if abs(x) >= 2: return 0.0
    return i0(BETA * math.sqrt(1 - (x / 2) ** 2)) / i0(BETA) * (1 if x == 0 else math.sin(2 * math.pi * CUT * x) / (2 * math.pi * CUT * x))
rom = [0] * 1024
for f in range(256):
    c = [h((f + .5) / 256 + 1 - k) for k in range(4)]
    q = [round(v / sum(c) * 131072) for v in c]
    q[1 if f < 128 else 2] += 131072 - sum(q)
    for k in range(4): rom[k << 8 | f] = q[k]
assert all(-131072 <= v < 131072 for v in rom)
if __name__ == '__main__':
    p = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'next', 'wavetable.hex')
    open(p, 'w', newline='\n').write(''.join('%05X\n' % (v & 0x3FFFF) for v in rom))
