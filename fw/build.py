#!/usr/bin/env python3
"""Builds the control CPU's firmware (RV32IMC, PicoRV32) into fw/hex/fw_?.hex,
the 15 block RAMs of 1K x 32 that Vivado reads.

    python build.py [--uart | --sim]     (--uart: debug text on joystick pin 7;
        --sim: for sim/tb_core.v, into fw/build/simhex)

Needs the RISC-V GCC that comes with Vivado 2026.2, or RISCV_PREFIX set to
another (".../riscv64-unknown-elf-").
"""
import os, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
PRE = os.environ.get('RISCV_PREFIX', r'D:\AMDDesignTools\2026.2\gnu\riscv\nt\bin\riscv64-unknown-elf-')
WORDS = 15360
STACK = 1408                       # the least the stack must have left
# (zmmul: the control CPU has no divider; lib.c divides)
ARCH = ['-march=rv32ic_zmmul', '-mabi=ilp32']
CFLAGS = ['-Os', '-ffreestanding', '-fno-common', '-fno-strict-aliasing', '-ffunction-sections', '-fdata-sections', '-msave-restore',
          '-fno-tree-loop-distribute-patterns', '-Wall', '-Wno-unused-function', '-Wno-empty-body', '-Wno-override-init', '-Wno-format-truncation']
SRCS = ['main.c', 'games.c', 'serve.c', 'pi.c', 'lib.c', 'sd.c', 'osd.c', 'input.c', 'fatfs/ff.c', 'fatfs/ffunicode.c']


def tool(name, *a, out=False):
    r = subprocess.run([PRE + name + ('.exe' if os.name == 'nt' else ''), *a], check=True, stdout=subprocess.PIPE if out else None, text=True)
    return r.stdout


b = os.path.join(HERE, 'build'); os.makedirs(b, exist_ok=True)
# (0.67) the version comes from ../VERSION, the one place it is written
ver = open(os.path.join(HERE, '..', 'VERSION')).read().strip()
open(os.path.join(b, 'version.h'), 'w', newline='\n').write('#define CORE_VERSION "%s"\n' % ver)
SIM = '--sim' in sys.argv
h = os.path.join(HERE, 'build', 'simhex') if SIM else os.path.join(HERE, 'hex'); os.makedirs(h, exist_ok=True)
objs = []
inc = ['-I' + HERE, '-I' + os.path.join(HERE, 'fatfs'), '-I' + b]
for s in ['start.S'] + SRCS:
    o = os.path.join(b, 'start.o' if s == 'start.S' else os.path.basename(s) + '.o')
    tool('gcc', *ARCH, *CFLAGS, *(['-DUART_DEBUG'] if '--uart' in sys.argv else []), *(['-DSIM'] if SIM else []), *inc, '-c', os.path.join(HERE, s), '-o', o)
    objs.append(o)
libgcc = tool('gcc', '-march=rv32imc', '-mabi=ilp32', '-print-libgcc-file-name', out=True).strip()
elf = os.path.join(b, 'fw.elf')
tool('gcc', *ARCH, '-nostdlib', '-nostartfiles', '-Wl,--gc-sections', '-Wl,--no-warn-rwx-segments', '-Wl,--build-id=none', '-T', os.path.join(HERE, 'link.ld'),
     '-Wl,-Map=' + elf + '.map', *objs, libgcc, '-o', elf)
syms = {l.split()[2]: int(l.split()[0], 16) for l in tool('nm', elf, out=True).splitlines() if len(l.split()) == 3}
left = syms['__stack_top'] - syms['__bss_end']
dis = tool('objdump', '-d', elf, out=True)
assert not any(('\t' + i) in dis for i in ('div\t', 'divu\t', 'rem\t', 'remu\t')), 'a divide instruction got in'
tool('objcopy', '-O', 'binary', elf, os.path.join(b, 'fw.bin'))
d = open(os.path.join(b, 'fw.bin'), 'rb').read()
print('firmware: %d bytes, %d with its data, of %d; %d left for the stack' % (len(d), syms['__bss_end'], WORDS * 4, left))
if left < STACK: sys.exit('too big: the stack needs %d' % STACK)
d += bytes(WORDS * 4 - len(d))
w = ['%08x' % int.from_bytes(d[i:i + 4], 'little') for i in range(0, len(d), 4)]
for i in range(WORDS // 1024):
    open(os.path.join(h, 'fw_%c.hex' % (97 + i)), 'w', newline='\n').write('\n'.join(w[i * 1024:(i + 1) * 1024]) + '\n')
