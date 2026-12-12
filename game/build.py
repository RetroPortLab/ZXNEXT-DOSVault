#!/usr/bin/env python3
"""Builds the game programs (game/<name>/) into game/bin/<name>.bin.

    python build.py [name ...] [--sim]

Needs the RISC-V GCC that comes with Vivado 2026.2, or RISCV_PREFIX set to
another (".../riscv64-unknown-elf-").  A game's folder holds header.inc (its
title and files), its sources, and if it needs them extra flags in flags.txt.
--sim makes the short versions for the simulation (build/<name>_sim.bin).
"""
import glob, os, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
PRE = os.environ.get('RISCV_PREFIX', r'D:\AMDDesignTools\2026.2\gnu\riscv\nt\bin\riscv64-unknown-elf-')
ARCH = ['-march=rv32im_zicsr', '-mabi=ilp32']
CFLAGS = ['-O2', '-ffunction-sections', '-fdata-sections', '-fno-common', '-Wall', '-fno-tree-loop-distribute-patterns']


def run(tool, *a):
    subprocess.run([PRE + tool + ('.exe' if os.name == 'nt' else ''), *a], check=True)


def build(name, sim):
    src = os.path.join(HERE, name)
    out = os.path.join(HERE, 'build', name + ('_sim' if sim else ''))
    os.makedirs(out, exist_ok=True)
    os.makedirs(os.path.join(HERE, 'bin'), exist_ok=True)
    extra = open(os.path.join(src, 'flags.txt')).read().split() if os.path.exists(os.path.join(src, 'flags.txt')) else []
    inc = ['-I' + src, '-I' + os.path.join(HERE, 'lib')]
    objs = []
    lib = os.path.join(HERE, 'lib')
    for c in [os.path.join(lib, 'crt0.S'), os.path.join(lib, 'ngame.c')] + sorted(glob.glob(os.path.join(src, '**', '*.c'), recursive=True)):
        o = os.path.join(out, os.path.basename(c) + '.o')
        assert o not in objs, o
        run('gcc', *ARCH, *CFLAGS, *(['-DSIM'] if sim else []), *extra, *inc, '-c', c, '-o', o)
        objs.append(o)
    elf = os.path.join(out, name + '.elf')
    run('gcc', *ARCH, '-nostartfiles', '-Wl,--gc-sections', '-Wl,--no-warn-rwx-segments', '-T', os.path.join(lib, 'game.ld'),
        '-Wl,-Map=' + elf + '.map', *objs, '-lm', '-o', elf)
    b = os.path.join(HERE, 'build', name + '_sim.bin') if sim else os.path.join(HERE, 'bin', name + '.bin')
    run('objcopy', '-O', 'binary', elf, b)
    d = open(b, 'rb').read()
    assert d[4:8] == b'NGAM' and int.from_bytes(d[12:16], 'little') == len(d), 'bad header: %d bytes, says %d' % (len(d), int.from_bytes(d[12:16], 'little'))
    if sim:
        d += bytes(-len(d) % 2)
        with open(b[:-4] + '.hex', 'w') as f:
            f.write('\n'.join('%04x' % int.from_bytes(d[i:i + 2], 'little') for i in range(0, len(d), 2)) + '\n')
    run('size', elf)
    print(os.path.relpath(b, HERE), len(d), 'bytes')


if __name__ == '__main__':
    a = [x for x in sys.argv[1:] if not x.startswith('--')]
    for n in a or [os.path.basename(os.path.dirname(h)) for h in sorted(glob.glob(os.path.join(HERE, '*', 'header.inc')))]:
        build(n, '--sim' in sys.argv)
