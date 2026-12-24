#!/usr/bin/env python3
"""Magic Carpet: makes game/magiccarpet/gen/ from the engine's table lists.

    python tools/mc_tables.py <Magic-Carpet-port>/src/mcengine/tables

The Magic Carpet port's own build copies constant tables out of carpet.exe
into its source.  We can't publish those, so here the headers only name the
tables, and next_exe.cpp fills them in from the player's own carpet.exe when
the game starts.  This writes which table lies where; no data of the game.
GPL-3.0 or later
"""
import pathlib, sys

T = {'u8': ('uint8_t', 1), 'i8': ('int8_t', 1), 'u16': ('uint16_t', 2), 'i16': ('int16_t', 2),
     'u32': ('uint32_t', 4), 'i32': ('int32_t', 4)}
src = pathlib.Path(sys.argv[1])
out = pathlib.Path(__file__).resolve().parents[1] / 'game' / 'magiccarpet' / 'gen'
out.mkdir(parents=True, exist_ok=True)
defs, rows, total = [], [], 0
for f in sorted(src.glob('*.tables')):
    h = ['// Made by tools/mc_tables.py: filled in from carpet.exe by next_exe.cpp', '#pragma once', '#include <cstdint>', '']
    for line in f.read_text().splitlines():
        p = line.split('#')[0].split()
        if not p:
            continue
        name, (ctype, size), addr, n = p[0], T[p[1]], int(p[2], 16), int(p[3], 0)
        h.append('extern %s %s[%d];' % (ctype, name, n))
        defs.append('%s %s[%d];' % (ctype, name, n))
        rows.append('\t{ %s, 0x%05x, %d },' % (name, addr, n * size))
        total += n * size
    (out / (f.stem + '_tables.h')).write_text('\n'.join(h) + '\n')
(out / 'exe_tables.inc').write_text('// Made by tools/mc_tables.py: %d bytes in all\n' % total + '\n'.join(defs)
    + '\n\nstatic const struct { void *to; uint32_t at, bytes; } kTables[] = {\n' + '\n'.join(rows) + '\n};\n')
print(len(rows), 'tables,', total, 'bytes')
