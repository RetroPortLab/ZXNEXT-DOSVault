#!/usr/bin/env python3
"""Where a game's time goes: prof.py game.elf prof.txt [lines]  (ngemu -P)"""
import bisect, os, subprocess, sys
nm = os.environ.get('RISCV_PREFIX', r'D:\AMDDesignTools\2026.2\gnu\riscv\nt\bin\riscv64-unknown-elf-') + ('nm.exe' if os.name == 'nt' else 'nm')
syms = sorted((int(l.split()[0], 16), l.split()[2]) for l in subprocess.run([nm, sys.argv[1]], capture_output=True, text=True).stdout.splitlines()
              if len(l.split()) == 3 and l.split()[1] in 'tTWw' and not l.split()[2].startswith('.'))
at = [s[0] for s in syms]
t = {}; ic = {}
for l in open(sys.argv[2]):
    a, n, c = l.split()
    i = bisect.bisect_right(at, int(a, 16) + 15) - 1
    if i >= 0: t[syms[i][1]] = t.get(syms[i][1], 0) + int(n); ic[syms[i][1]] = ic.get(syms[i][1], 0) + int(c)
total = sum(t.values())
for k, v in sorted(t.items(), key=lambda x: -x[1])[:int(sys.argv[3]) if len(sys.argv) > 3 else 25]: print('%5.1f%%  %6.1f Mclk %5.2f each  %s' % (v * 100 / total, v / 1e6, v / ic[k], k))
