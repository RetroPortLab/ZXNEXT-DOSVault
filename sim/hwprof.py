#!/usr/bin/env python3
"""Quake's profile from the Next (prof 1, then timedemo demo1: prof.bin in the saves folder)
hwprof.py quake.elf prof.bin [ngemu prof.txt sim_seconds] [lines]
Lists the time per function on the Next; with the simulator's profile of the same build
(ngemu -P), shows both and where the Next is slower."""
import bisect, os, struct, subprocess, sys, tempfile
pre = os.environ.get('RISCV_PREFIX', 'riscv64-unknown-elf-')
elf, pf = sys.argv[1], sys.argv[2]
sim = sys.argv[3] if len(sys.argv) > 4 else None
sim_s = float(sys.argv[4]) if sim else 0
lines = int(sys.argv[5 if sim else 3]) if len(sys.argv) > (5 if sim else 3) else 30

syms = sorted((int(l.split()[0], 16), l.split()[2]) for l in subprocess.run([pre + 'nm', elf], capture_output=True, text=True).stdout.splitlines()
              if len(l.split()) == 3 and l.split()[1] in 'tTWw' and not l.split()[2].startswith('.'))
at = [s[0] for s in syms]
def fn(a):
    i = bisect.bisect_right(at, a) - 1
    return syms[i][1] if i >= 0 else '?'

d = open(pf, 'rb').read()
magic, ver, shift, bins, n, other, crc, us = struct.unpack('<8I', d[:32])
if magic != 0x4650514E: sys.exit('not a profile')
counts = struct.unpack(('<%dI' if ver == 1 else '<%dH') % bins, d[32:32 + bins * (4 if ver == 1 else 2)])
with tempfile.NamedTemporaryFile() as t:
    subprocess.run([pre + 'objcopy', '-O', 'binary', '-j', '.header', '-j', '.text', '-j', '.rodata', elf, t.name], check=True)
    img = open(t.name, 'rb').read().ljust(0x60000, b'\0')
s = 0
for (w,) in struct.iter_unpack('<I', img[0x800:0x60000]): s = (s * 31 + w) & 0xFFFFFFFF
if s != crc: print('Warning: this profile is from another build of Quake (%08x, elf %08x)' % (crc, s))
hw_s = us / 1e6
print('Next: %d samples over %.1f s (%d outside the program)' % (n, hw_s, other))
hw = {}
for i, c in enumerate(counts):
    if c: k = fn((i << shift) + (1 << shift) // 2); hw[k] = hw.get(k, 0) + c
tot = sum(hw.values()) + other
hws = {k: v * hw_s / tot for k, v in hw.items()}
if not sim:
    for k, v in sorted(hws.items(), key=lambda x: -x[1])[:lines]: print('%5.1f%%  %5.2f s  %s' % (v * 100 / hw_s, v, k))
    sys.exit()
st = {}
for l in open(sim):
    a, c, _ = l.split()
    k = fn(int(a, 16) + 8); st[k] = st.get(k, 0) + int(c)
stot = sum(st.values())
sims = {k: v * sim_s / stot for k, v in st.items()}
print('%-28s %7s %7s %7s' % ('function', 'Next s', 'sim s', 'more'))
keys = sorted(set(hws) | set(sims), key=lambda k: -(hws.get(k, 0) - sims.get(k, 0)))
for k in keys[:lines]: print('%-28s %7.2f %7.2f %+7.2f' % (k[:28], hws.get(k, 0), sims.get(k, 0), hws.get(k, 0) - sims.get(k, 0)))
print('... busiest on the Next:')
for k, v in sorted(hws.items(), key=lambda x: -x[1])[:15]: print('%-28s %7.2f %7.2f %+7.2f' % (k[:28], v, sims.get(k, 0), v - sims.get(k, 0)))
