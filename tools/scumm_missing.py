#!/usr/bin/env python3
"""Makes game/scumm/next_missing.S: ScummVM's SCUMM engine refers to code for
games and machines that game/scumm does not have (Macintosh, FM-Towns, NES,
Amiga, Humongous games, the debugger ...).  Each name the linker still lacks is
defined there as next_missing, which ends the program with a message.

    python tools/scumm_missing.py [throttle]   (after a build of the program that
                                          ends with "undefined reference")

Look at the list it prints: a name that a supported game needs must not be in it.
RISCV_PREFIX as for game/build.py.
"""
import os, re, subprocess, sys
HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(HERE, 'game'))
import build
prog = sys.argv[1] if len(sys.argv) > 1 else 'scumm'
out = os.path.join(HERE, 'game', 'build', prog)
objs = [o.strip('"') for o in open(os.path.join(out, 'objs.txt')).read().split() if 'next_missing' not in o]
arch = build.words(os.path.join(HERE, 'game', prog, 'arch.txt'))
wrap = [f for f in build.words(os.path.join(HERE, 'game', prog, 'flags.txt')) if f.startswith('-Wl,')]
code, text = build.run('gcc', *arch, *wrap, '-nostartfiles', '-Wl,--gc-sections', '-Wl,--no-demangle', '-Wl,--noinhibit-exec',
                       '-T', os.path.join(out, 'game.ld'), *objs, '-lm', '-o', os.path.join(out, 'missing.elf'))
names = sorted(set(re.findall(r"undefined reference to [`'](\w+)'", text)) - {'next_missing_called'})
with open(os.path.join(HERE, 'game', prog, 'next_missing.S'), 'w', newline='\n') as f:
    f.write('''# NEXTDOSVAULT: the functions of ScummVM that only versions of the games for
# other machines, or later games, would call: they end the program with a message
# (next_main.cpp).  Made by tools/scumm_missing.py
# GPL-3.0 or later
	.text
	.align 2
next_missing:
	mv a0, ra
	tail next_missing_called
''')
    for n in names: f.write('\t.global %s\n\t.set %s, next_missing\n' % (n, n))
print(subprocess.run([build.PRE + 'c++filt' if os.path.exists(build.PRE + 'c++filt') else 'c++filt'], input='\n'.join(names), capture_output=True, text=True).stdout)
print(len(names), 'names')
