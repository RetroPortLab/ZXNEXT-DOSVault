#!/usr/bin/env python3
"""Makes game/systemshock/next_timbres.h: the AdLib instruments of System
Shock's music, bank 45 of libADLMIDI's adldata.cpp ("AIL (System Shock)").

    python shock_opl.py adldata.cpp next_timbres.h
"""
import re, sys

s = open(sys.argv[1], encoding='latin-1').read()


def table(start):
    i = s.index(start)
    i = s.index('{', s.index('=', i)) + 1
    return re.sub(r'//.*', '', s[i:s.index('\n};', i)])


def rows(text):
    return [r for r in re.findall(r'\{((?:[^{}]|\{[^{}]*\})*)\}', text)]


adl = rows(table('const adldata adl['))
ins = rows(table('struct adlinsdata adlins['))
bank = [int(x) for x in re.findall(r'\d+', rows(table('short banks[')) [45])]
assert len(bank) == 256
out = ['// Made by tools/shock_opl.py from libADLMIDI\'s adldata.cpp (GPL-3): the',
       '// instruments of System Shock\'s AdLib music, 0-127 and the drums 128-255.',
       '// { modulator 20 60 80 E0, carrier 20 60 80 E0, 40, 40, C0, note }',
       'static const unsigned char timbres[256][12] = {']
for n in bank:
    f = [x.strip() for x in ins[n].split(',')]
    a = [int(x, 0) for x in re.findall(r'-?(?:0x[0-9A-Fa-f]+|\d+)', adl[int(f[0])])]
    m, c = a[0], a[1]
    b = [m >> k & 255 for k in (0, 8, 16, 24)] + [c >> k & 255 for k in (0, 8, 16, 24)] + [a[2], a[3], a[4], int(f[2])]
    out.append('\t{ ' + ', '.join('0x%02X' % (x & 255) for x in b) + ' },')
out.append('};')
open(sys.argv[2], 'w').write('\n'.join(out) + '\n')
