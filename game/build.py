#!/usr/bin/env python3
"""Builds the game programs (game/<name>/) into game/bin/<name>.bin.

    python build.py [name ...] [--sim]

Needs the RISC-V GCC that comes with Vivado 2026.2, or RISCV_PREFIX set to
another (".../riscv64-unknown-elf-").  A game's folder holds header.inc (its
title and files), its sources, and if it needs them sources.txt (more sources,
"folder/*.c" from game/) and flags.txt (extra flags; -I from game/ too), and
arch.txt if it is made for another CPU than ARCH's (Quake: rv32imf, the FPU's).
NG_NEWLIB set to a newlib's install folder (its include and lib) uses that one.
--sim makes the short versions for the simulation (build/<name>_sim.bin).
"""
import glob, os, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
PRE = os.environ.get('RISCV_PREFIX', r'D:\AMDDesignTools\2026.2\gnu\riscv\nt\bin\riscv64-unknown-elf-')
ARCH = ['-march=rv32im_zicsr', '-mabi=ilp32']
CFLAGS = ['-O2', '-ffunction-sections', '-fdata-sections', '-fno-common', '-Wall', '-fno-tree-loop-distribute-patterns', '-mstrict-align']
# (no static constructors either: game.ld stops at one)
CPPFLAGS = ['-std=gnu++17', '-fno-exceptions', '-fno-rtti', '-fno-threadsafe-statics']


def run(tool, *a):
    r = subprocess.run([PRE + tool + ('.exe' if os.name == 'nt' else ''), *a], capture_output=True, text=True)
    return r.returncode, r.stdout + r.stderr


def must(tool, *a):
    code, text = run(tool, *a)
    if text.strip(): print(text.strip())
    if code: sys.exit('%s failed' % tool)


def words(p):
    return open(p).read().split() if os.path.exists(p) else []


def build(name, sim):
    src = os.path.join(HERE, name)
    lib = os.path.join(HERE, 'lib')
    out = os.path.join(HERE, 'build', name + ('_sim' if sim else ''))
    os.makedirs(out, exist_ok=True)
    os.makedirs(os.path.join(HERE, 'bin'), exist_ok=True)
    arch = words(os.path.join(src, 'arch.txt')) or ARCH
    nl = os.environ.get('NG_NEWLIB')
    sysinc = ['-isystem', os.path.join(nl, 'include')] if nl else []
    syslib = ['-L' + os.path.join(nl, 'lib')] if nl else []
    extra = ['-I' + os.path.join(HERE, f[2:]) if f.startswith('-I') else f for f in words(os.path.join(src, 'flags.txt'))]
    inc = ['-I' + src, '-I' + lib]
    files = [os.path.join(lib, 'crt0.S'), os.path.join(lib, 'ngame.c'), os.path.join(lib, 'string.c')] + sorted(glob.glob(os.path.join(src, '*.c')) + glob.glob(os.path.join(src, '*.cpp')))
    for pat in words(os.path.join(src, 'sources.txt')):
        files += sorted(f for f in glob.glob(os.path.join(HERE, pat)) if os.path.basename(f) != 'doom_icon.c')

    # (an object is named after its source; a second source of that name, after its folder too)
    seen, obj = set(), {}
    for c in files:
        b = os.path.basename(c)
        if b in seen: b = os.path.relpath(c, HERE).replace('\\', '/').replace('/', '_')
        seen.add(b)
        obj[c] = os.path.join(out, b + '.o')

    def compile_one(c):
        o = obj[c]
        # (the hot parts of a game: "// NEXT: -O3" and the like in the first lines)
        opt = [l.split('NEXT:')[1].split() for l in open(c, encoding='latin-1').read(400).splitlines() if 'NEXT:' in l]
        cpp = c.endswith(('.cpp', '.cc'))
        return (o, *run('g++' if cpp else 'gcc', *arch, *sysinc, *CFLAGS, *(CPPFLAGS if cpp else []), *(['-DSIM'] if sim else []), *[f for f in extra if cpp or not f.startswith('-std=gnu++')], *sum(opt, []), *inc, *(['-fno-builtin'] if c.endswith('string.c') else []), *(['-fno-lto'] if os.path.dirname(c) == lib or c.endswith('alloc.c') else []), '-c', c, '-o', o))

    with ThreadPoolExecutor(os.cpu_count()) as ex:
        res = list(ex.map(compile_one, files))
    for o, code, text in res:
        if text.strip(): print(text.strip())
    if any(code for _, code, _ in res): sys.exit('did not compile')
    objs = [o for o, _, _ in res]
    assert len(set(objs)) == len(objs), 'two sources of one name'
    elf = os.path.join(out, name + '.elf')
    # hot.txt: functions to lie side by side in the memory, in this order
    ld = os.path.join(out, 'game.ld')
    hot = ' '.join('*(.text.%s)' % f for f in words(os.path.join(src, 'hot.txt')))
    own_ld = os.path.join(src, 'game.ld')          # (a game may lay out the SRAM its own way: Quake)
    with open(ld, 'w') as f: f.write(open(own_ld if os.path.exists(own_ld) else os.path.join(lib, 'game.ld')).read().replace('*(.text.start)', '*(.text.start) ' + hot))
    with open(os.path.join(out, 'objs.txt'), 'w') as f: f.write('\n'.join('"%s"' % o.replace('\\', '/') for o in objs))
    must('gcc', *arch, *CFLAGS, *syslib, *[f for f in extra if f.startswith(('-flto', '-O', '-Wl,'))], '-nostartfiles', '-Wl,--gc-sections', '-Wl,--no-warn-rwx-segments', '-T', ld,
         '-Wl,-Map=' + elf + '.map', '@' + os.path.join(out, 'objs.txt').replace('\\', '/'), '-lm', '-o', elf)
    b = os.path.join(HERE, 'build', name + '_sim.bin') if sim else os.path.join(HERE, 'bin', name + '.bin')
    must('objcopy', '-O', 'binary', elf, b)
    d = open(b, 'rb').read()
    assert d[4:8] == b'NGAM' and int.from_bytes(d[12:16], 'little') == len(d), 'bad header: %d bytes, says %d' % (len(d), int.from_bytes(d[12:16], 'little'))
    if sim:
        d += bytes(-len(d) % 2)
        with open(b[:-4] + '.hex', 'w') as f:
            f.write('\n'.join('%04x' % int.from_bytes(d[i:i + 2], 'little') for i in range(0, len(d), 2)) + '\n')
    must('size', elf)
    print(os.path.relpath(b, HERE), len(d), 'bytes')


if __name__ == '__main__':
    a = [x for x in sys.argv[1:] if not x.startswith('--')]
    for n in a or [os.path.basename(os.path.dirname(h)) for h in sorted(glob.glob(os.path.join(HERE, '*', 'header.inc')))
             if '--sim' in sys.argv or 'simtest' not in h]:
        build(n, '--sim' in sys.argv)
