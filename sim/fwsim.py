#!/usr/bin/env python3
"""Runs the control firmware (fw/build/fw.bin) in a simulator with an SD card,
pads and keys, and a stand-in for the running game, and checks the menu, the
game loader and the files a game asks for.

    python fwsim.py folder-for-the-pictures
"""
import os, struct, sys, zlib
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from rv32 import CPU
from fatimg import Card
OUT = sys.argv[1]
TOP = os.path.dirname(HERE)
PER_MS = 8000                      # instructions a millisecond (the real one: about 10,000)


def crc16(d):
    c = 0
    for b in d:
        c ^= b << 8
        for _ in range(8): c = (c << 1 ^ 0x1021 if c & 0x8000 else c << 1) & 0xFFFF
    return c


class SD:
    """an SDHC card on the SPI bus, a byte at a time"""
    def __init__(self, card): self.c = card; self.out = []; self.cmd = b''; self.acmd = 0; self.multi = None; self.w = None; self.idle = 1; self.log = []
    def block(self, n): d = self.c.rd(n); return [0xFF, 0xFE, *d, *crc16(d).to_bytes(2, 'big')]
    def byte(self, b):
        if not self.out and self.multi is not None: self.out = self.block(self.multi); self.multi += 1
        r = self.out.pop(0) if self.out else 0xFF
        if self.w is not None:
            lba, buf = self.w
            if buf is None:
                if b == 0xFE: self.w = (lba, b'')
                return r
            buf += bytes([b]); self.w = (lba, buf)
            if len(buf) == 514: self.c.wr(lba, buf[:512]); self.w = None; self.out = [0xE5, 0, 0]
            return r
        if self.cmd or b & 0xC0 == 0x40: self.cmd += bytes([b])
        if len(self.cmd) == 6:
            n, a = self.cmd[0] & 63, struct.unpack('>I', self.cmd[1:5])[0]
            self.cmd = b''
            ac, self.acmd = self.acmd, 0
            if n == 0: self.idle = 1; self.out = [0xFF, 1]
            elif n == 8: self.out = [0xFF, 1, 0, 0, 1, 0xAA]
            elif n == 55: self.acmd = 1; self.out = [0xFF, self.idle]
            elif n == 41 and ac: self.idle = 0; self.out = [0xFF, 0]
            elif n == 58: self.out = [0xFF, 0, 0xC0, 0xFF, 0x80, 0]
            elif n == 17: self.out = [0xFF, 0] + self.block(a)
            elif n == 18: self.out = [0xFF, 0]; self.multi = a
            elif n == 12: self.multi = None; self.out = [0xFF, 0, 0]
            elif n == 24: self.out = [0xFF, 0]; self.w = (a, None)
            else: self.out = [0xFF, 4]
        return r


class HW:
    def __init__(self, card, other=None):
        self.sds = [SD(card) if card else None, SD(other) if other else None]; self.sram = bytearray(4 << 20); self.reg = [0] * 64
        self.rx = 0xFF; self.sel = 1; self.which = 0; self.burst = []; self.crc = 0
        self.kbd = []; self.joy = 0; self.memb = 0; self.btn = 0; self.ev = []; self.pads = []; self.rq = None
        self.osd = [bytearray(256) for _ in range(16)]; self.osd_on = 0; self.ob = None; self.fg = self.bg = bytes(16); self.writes = []
        self.cpu = CPU(open(os.path.join(TOP, 'fw', 'build', 'fw.bin'), 'rb').read(), 61440, self.rd, self.wr)
        self.pi = None                 # a Pi on the header: PiModel

    def spi(self, b): return self.sds[self.which].byte(b) if not self.sel and self.sds[self.which] else 0xFF

    def rd(self, a, n):
        if a >> 28 == 2: o = a & 0x3FFFFF; return int.from_bytes(self.sram[o:o + n], 'little')
        assert a >> 28 == 1 and n == 4, 'read %x' % a
        r = a >> 2 & 63
        if r == 2: return self.rx
        if r == 4: return 0x100 | self.kbd.pop(0) if self.kbd else 0
        if r == 6: return self.memb & 0xFFFFFFFF
        if r == 7: return self.memb >> 32
        if r == 0x0A: return 15
        if r == 0x0D: return self.btn << 16 | (self.joy >> 11 & 63) << 8 | self.joy & 63
        if r == 0x0E: return self.cpu.n // PER_MS + self.cpu_part()
        if r == 0x18:
            v = int.from_bytes(bytes(self.burst[:4]), 'little'); self.burst = self.burst[4:]; return v
        if r == 0x1A: return self.joy
        if r == 0x1F: return self.crc
        if r == 0x22: return 1 << 31 | self.rq if self.rq is not None else 0
        if r in (0x1C, 0x1D, 0x21): return self.reg[r]
        if 0x28 <= r <= 0x2F: return self.pi.rd(r - 0x28) if self.pi else (0 if r != 0x28 else 0)
        return 0

    def cpu_part(self): self.t = getattr(self, 't', 0) + 1; return self.t // 60       # (time goes on in a polling loop)

    def wr(self, a, v, n):
        if a >> 28 == 2: o = a & 0x3FFFFF; self.sram[o:o + n] = v.to_bytes(n, 'little'); return
        assert a >> 28 == 1 and n == 4, 'write %x' % a
        r = a >> 2 & 63
        self.reg[r] = v
        if r == 0:
            if v & 4: self.ob = bytearray()
            elif self.ob:
                c = self.ob[0]
                if c >> 4 == 4: self.osd_on = c & 1
                elif c >> 5 == 1: self.osd[c & 15] = self.ob[1:257]
                elif c == 0x60: self.fg, self.bg = self.ob[1:17], self.ob[17:33]
                self.ob = None
        elif r == 1 and self.ob is not None: self.ob.append(v & 255)
        elif r == 2: self.rx = self.spi(v & 255)
        elif r == 3: self.sel = v & 1; self.which = v >> 1 & 1; self.div = v >> 8
        elif r == 0x18:
            d = [self.spi(0xFF) for _ in range(v)]
            self.crc = int(crc16(d) != 0); self.burst = d
        elif r == 0x20: (self.pads if v >> 30 == 3 else self.ev).append(v)
        elif r == 0x22: self.rq = None
        elif r == 0x1C and not v & 1: self.rq = None
        elif 0x28 <= r <= 0x2F and self.pi: self.pi.wr(r - 0x28, v)

    # ---- from outside
    def ms(self, n): self.cpu.run(n * PER_MS)
    def key(self, *codes):
        for c in codes:
            e = [0xE0] if c & 0x100 else []
            self.kbd += e + [c & 255]; self.ms(25)
            self.kbd += e + [0xF0, c & 255]; self.ms(25)
    def pad(self, bits, ms=40): self.joy = bits; self.ms(ms); self.joy = 0; self.ms(ms)
    def text(self):
        """the menu's text, by the font's shapes"""
        out = []
        for l in self.osd: out.append(''.join(FONT.get(bytes(l[c * 8:c * 8 + 8]), FONT.get(bytes(b & 0x7F for b in l[c * 8:c * 8 + 8]), '?')) for c in range(32)).rstrip())
        return out
    def png(self, name):
        rows = b''
        col = lambda c: bytes(((c >> 5) * 255 // 7, (c >> 2 & 7) * 255 // 7, (c & 3) * 85))
        for y in range(128):
            l = self.osd[y >> 3]
            r = b''.join((col(self.fg[y >> 3]) if l[x] >> (y & 7) & 1 else col(self.bg[y >> 3])) * 2 for x in range(256))
            rows += (b'\0' + r) * 2
        ch = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
        open(os.path.join(OUT, name + '.png'), 'wb').write(b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', 512, 256, 8, 2, 0, 0, 0)) + ch(b'IDAT', zlib.compress(rows)) + ch(b'IEND', b''))
    def show(self, name):
        print('---- %s %s' % (name, '' if self.osd_on else '(menu closed)'))
        if self.osd_on: print('\n'.join('|%-32s|' % t for t in self.text())); self.png(name)

    def ask(self, op, h=0, at=0, mem=0, n=0):
        """what a game does to ask for something (service.h)"""
        struct.pack_into('<iiIIiiI', self.sram, 0x200000, op, h, at, mem, n, 0x55555555, 0)
        self.rq = 0x200000
        for _ in range(400):
            self.ms(1)
            if self.rq is None: return struct.unpack_from('<iI', self.sram, 0x200000 + 20)
        return None


def font():
    import re
    f = {}
    t = open(os.path.join(TOP, 'fw', 'font.h')).read()
    g = [bytes(int(v, 16) for v in re.findall(r'0x([0-9a-fA-F]+)', m)) for m in re.findall(r'\{([^{}]*)\}', t)]
    for i, b in enumerate(g):
        if len(b) == 8 and 32 + i < 127: f.setdefault(b, chr(32 + i))
    return f
FONT = font()

hwt = open(os.path.join(TOP, 'game', 'bin', 'hwtest.bin'), 'rb').read()
def prog(title, files, flags=1, contract=None, actions=''):
    """a stand-in program with a header of its own, 90 KB"""
    b = bytearray(os.urandom(90000)); b[:2048] = hwt[:2048]
    off = HDR
    struct.pack_into('<I', b, off['bytes'], len(b)); struct.pack_into('<I', b, off['flags'], flags)
    if contract: struct.pack_into('<I', b, off['contract'], contract)
    b[0x20:0x40] = title.encode().ljust(32, b'\0'); b[0x40:0x60] = b'/nextdosvault/doom'.ljust(32, b'\0')
    b[0x80:0x280] = files.encode().ljust(512, b'\0'); b[0x280:0x480] = actions.encode().ljust(512, b'\0')
    return bytes(b)
HDR = {'contract': 8, 'bytes': 12, 'flags': 16}
assert struct.unpack_from('<I', hwt, HDR['bytes'])[0] == len(hwt), 'the header has moved'


def vault(t, old=False):
    """a card, its games' folders inside /nextdosvault and the settings beside them; the
    game programs in /nextdosvault/programs and the Pi's in /nextdosvault (0.37), or with
    old, beside the core in /machines/nextdosvault as before"""
    v = {g: t.pop(g) for g in ('doom', 'wolf3d', 'duke3d', 'dune2', 'cnc', 'redalert', 'pinball', 'descent', 'descent2') if g in t}
    if 'nextdosvault.cfg' in v.get('doom', {}): v['nextdosvault.cfg'] = v['doom'].pop('nextdosvault.cfg')
    m = t.get('machines', {}).get('nextdosvault', {})
    if not old:
        if 'games' in m: v['programs'] = m.pop('games')
        if 'pilink.bin' in m: v['pilink.bin'] = m.pop('pilink.bin')
    if v: t['nextdosvault'] = v
    return Card().build(t)

class PiModel:
    """the Pi on the header, as next/pi_link.v shows it: its console (an
    AlpineNext that asks for a login) and the link's test runs"""
    def __init__(self, login=True):
        self.out = []; self.line = b''; self.heredoc = None; self.file = b''; self.armed = 0; self.res = [0] * 8
        self.logged = not login; self.want_pw = False; self.started = 0
        self.say(b'\r\nnextpi login: ' if login else b'# ')
    def say(self, b): self.out += list(b)
    def rd(self, r):
        if r == 0: return 0x200
        if r == 1: return 0x100 | self.out.pop(0) if self.out else 0
        if r == 2: return 1 | self.armed << 1
        return self.res[r]
    def wr(self, r, v):
        if r == 0: self.char(v & 255)
        elif r == 2 and not v & 2: self.armed = 0
        elif r == 3:
            n = v >> 8; self.res[4] = n * 20 + 7; self.res[5] = n; self.res[6] = 480;  # 10 us self.res[7] = 0
    def char(self, c):
        if c == 3: self.armed = 0; self.line = b''; self.say(b'^C\r\n# ' if self.logged else b''); return
        if c != 13: self.line += bytes([c]); return
        l = self.line.decode(); self.line = b''
        self.say(l.encode() + b'\r\n')                       # the echo
        if self.heredoc is not None:
            if l == 'DVPI': import base64; self.file = base64.b64decode(''.join(self.heredoc)); self.heredoc = None
            else: self.heredoc.append(l)
            return
        if not self.logged:
            if self.want_pw: self.want_pw = False; self.logged = l == 'nextpi'; self.say(b'# ' if self.logged else b'Login incorrect\r\nnextpi login: ')
            elif l == 'root': self.want_pw = True; self.say(b'Password: ')
            else: self.say(b'Password: '); self.want_pw = True
            return
        if "echo PI''RDY" in l: self.say(b'PIRDY\r\n')
        if "echo D''OK" in l: self.say(b'DOK\r\n')
        if "echo R''OK" in l: self.say(b'ROK\r\n')
        if l.startswith('base64 -d >$D/dvpilink'): self.heredoc = []
        if 'wc -c' in l and '= %d ]' % len(self.file) in l: self.say(b'SZOK\r\n')
        if l.endswith('$D/dvpilink'): self.armed = 1; self.started += 1; self.say(b'PILINK ready\r\n')
        self.say(b'# ')


# ------------------------------------------------------------------ the test
if __name__ == '__main__':
    UP, DOWN, LEFT, RIGHT, ENTER, ESC, F12 = 0x175, 0x172, 0x16B, 0x174, 0x5A, 0x76, 0x07
    wad = os.urandom(300000)
    doom = prog('Doom', 'doom.wad:The Ultimate Doom;doom1.wad:Doom (shareware);doom2.wad:Doom II;freedoom1.wad:Freedoom Phase 1;tnt.wad:Final Doom: TNT')
    mods = {'a long name for an add-on, longer than a line of the menu %02d.wad' % i: b'x' for i in range(30)}
    card = vault({'machines': {'nextdosvault': {'games': {'hwtest.bin': hwt, 'doom.bin': doom, 'new.bin': prog('New', '*:Too new a game', 0, 2), 'readme.txt': b'no'}},
                                      'next': {'config.ini': b'scandoubler=1\r\n'}},
                         'doom': {'doom2.wad': wad, 'DOOM1.WAD': b'IWAD' + bytes(50), 'mods': mods, 'one.wad': b'PWAD', 'notes.txt': b'hello', 'nextdosvault.cfg': b'debug=1\n'}})
    hw = HW(card)
    bad = []
    def check(ok, what):
        print(('good: ' if ok else 'WRONG: ') + what)
        if not ok: bad.append(what)

    hw.ms(700)
    hw.show('1 main'); t = hw.text()
    check(hw.osd_on and 'NEXTDOSVAULT 1.02' in t[0] and 'choose one' in t[1], 'the menu opens on a new card')
    check(hw.reg[0x1B] & 0x4000 and hw.reg[0x1B] & 8, 'a new install starts at 720p, 4:3')
    hw.key(ENTER); hw.ms(200); hw.show('2 games'); t = hw.text()
    check('Doom (shareware)' in t[1] and 'Doom II' in t[2] and 'Too new' in t[3] and 'Hardware test' in t[4], 'the games found, in order')
    hw.key(DOWN, ENTER); hw.ms(600)
    check(not hw.osd_on and hw.reg[0x1C] & 3 == 1, 'Doom II starts')
    check(hw.sram[:0x480] == doom[:0x480] and hw.sram[0x800:90000] == doom[0x800:], 'the program is in the SRAM, whole')
    a = bytes(hw.sram[0x480:0x800]).split(b'\0')[0].decode(); print(a)
    check('data=/nextdosvault/doom/doom2.wad\n' in a and 'saves=/nextdosvault/doom/saves/doom2\n' in a, 'its arguments')

    # what the game asks for
    hw.sram[0x201000:0x201040] = b'/nextdosvault/doom/doom2.wad'.ljust(64, b'\0')
    r = hw.ask(1, mem=0x201000); check(r == (0, len(wad)), 'open: %s' % (r,)); h = r[0]
    r = hw.ask(2, h, 123457, 0x300000, 70001); check(r[0] == 70001 and hw.sram[0x300000:0x300000 + 70001] == wad[123457:123457 + 70001], 'read from the middle')
    r = hw.ask(2, h, 0, 0x300001, 999); check(r[0] == 999 and hw.sram[0x300001:0x300001 + 999] == wad[:999], 'read back at the start, to an odd address')
    r = hw.ask(2, h, 299990, 0x300000, 100); check(r[0] == 10, 'a read past the end stops there')
    r = hw.ask(2, 5, 0, 0x300000, 100); check(r[0] < 0, 'a file that is not open is refused')
    r = hw.ask(2, h, 0, 0x3FFFF0, 100); check(r[0] < 0, 'a read past the end of the memory is refused')
    hw.sram[0x201000:0x201040] = b'/nextdosvault/doom/saves/doom2/game1.sav'.ljust(64, b'\0')
    r = hw.ask(1, at=1, mem=0x201000); w = r[0]; check(w == 1, 'a save is made')
    r = hw.ask(3, w, 0, 0x300000, 5000); hw.ask(4, w)
    check(card.read('/nextdosvault/doom/saves/doom2/game1.sav') == bytes(hw.sram[0x300000:0x300000 + 5000]), 'and is on the card')
    hw.sram[0x201100:0x201110] = b'loading levels\0\0'
    hw.ask(6, mem=0x201100)

    # events
    hw.ev = []; hw.pad(1 << 4); hw.ms(20)
    check(hw.ev == [0x40000000 | 0x11D, 0x40000000 | 0x1D], "the pad's B is Ctrl: " + str([hex(e) for e in hw.ev]))
    hw.ev = []; hw.pads = []; hw.pad(1 << 3); check(hw.ev == [0x400001C8, 0x400000C8] and hw.pads == [0xC0000008, 0xC0000000], 'up is the cursor key, and the pad as it is')
    hw.ev = []; hw.key(0x1C); check(hw.ev == [0x4000011E, 0x4000001E], 'the letter A')
    hw.ev = []; hw.pad(1 << 10); hw.ms(80); check(hw.ev == [0x40000101, 0x40000001], 'Start let go is Esc')
    hw.ev = []; hw.memb = 1 << 49; hw.ms(40); hw.memb = 0; hw.ms(40); check(hw.ev == [0x40000139, 0x40000039], "the Next's Space")
    hw.ev = []; hw.memb = (1 << 5) | (1 << 3); hw.ms(40); hw.memb = 0; hw.ms(40); check(hw.ev == [0x40000129, 0x40000029], "EXTEND + C is ` (Quake's console)")
    hw.ev = []; hw.pad(1 << 10 | 1 << 6)
    check(hw.osd_on and hw.reg[0x1C] & 2, 'Start + Z opens the menu and the game pauses'); check(all(not e & 0x100 for e in hw.ev[-1:]), 'no key is left down')
    hw.show('3 running')
    hw.key(DOWN, ENTER); hw.ms(100); hw.show('4 add-ons')
    hw.key(DOWN); hw.key(ENTER); hw.ms(150)
    for _ in range(16): hw.key(DOWN); hw.ms(60)
    hw.show('5 many files')
    hw.key(ENTER); hw.ms(150); hw.show('6 chosen')
    for n, name in ((3, '7 game options'), (1, '8 controls'), (1, '9 picture'), (1, '10 sound')):
        hw.key(*[DOWN] * n, ENTER); hw.ms(60); hw.show(name)
        if n == 1 and name[0] == '8':
            hw.key(DOWN, DOWN, ENTER); hw.ms(60); hw.show('8a buttons'); hw.key(ENTER); hw.ms(30); hw.pad(1 << 5); hw.ms(60); hw.show('8b button learnt')
            check('C' == hw.text()[1].split()[-1] and 'B' == hw.text()[2].split()[-1], 'Fire takes C, and Use the B it had')
            hw.key(ESC); hw.ms(40)
        if name == '9 picture':
            check(hw.reg[0x21] & 0xC7 == 0 and hw.text()[4].split()[-1] == '0', 'a new install: brightness 0, no vsync')
            hw.key(DOWN, DOWN, DOWN); hw.key(LEFT, LEFT); hw.ms(40); hw.key(DOWN, ENTER); hw.ms(60); t = hw.text(); hw.show('9b darker, vsync')
            check(t[4].split()[-1] == '-2' and 'on' in t[5] and hw.reg[0x21] & 0xC7 == 0xC2, 'brightness -2 and vsync reach the game: %x' % hw.reg[0x21])
            hw.key(UP); hw.key(RIGHT, RIGHT, RIGHT, RIGHT, RIGHT, RIGHT, RIGHT, RIGHT); hw.ms(60)
            check('+4' in hw.text()[4] and hw.reg[0x21] & 0xC7 == 0x84, 'brightness stops at +4')
        if name == '10 sound':
            hw.key(ENTER); hw.ms(60); t = hw.text(); hw.show('10b no instruments')
            check('General MIDI' in t[1] and '.sf2' in t[15], 'General MIDI without its file says what it needs')
        hw.key(ESC); hw.ms(40)
    cfg = (card.read('/nextdosvault/nextdosvault.cfg') or b'').decode(); print(cfg)
    own = (card.read('/nextdosvault/doom/doom2.cfg') or b'').decode(); print(own)
    check('light=8\n' in own and 'vsync=1\n' in cfg, 'brightness is the game\'s own, vsync is shared')
    check('game_data=doom2.wad' in cfg and 'addon' not in cfg and 'addon1=/nextdosvault/doom/mods/' in own.lower() and 'button Fire=C\nbutton Use, open=B\n' in own, 'the two settings files')
    hw.key(ESC); hw.ms(40); check(not hw.osd_on and hw.reg[0x1C] & 3 == 1, 'Esc goes back to the game')
    # an internet game
    hw.pad(1 << 10 | 1 << 6); hw.pad(0); hw.ms(60); hw.key(*[DOWN] * 8, ENTER); hw.ms(60); t = hw.text(); hw.show('10c internet')
    check('not this one' in t[1] and 'choose there' in t[2] and '149.248.206.177' in t[3] and 'Names over heads' in t[5] and 'on' in t[5] and 'co-operative' in t[6], 'the internet page; this game cannot be played there')
    hw.key(ESC); hw.ms(40); hw.key(ESC); hw.ms(60)
    doomnet = prog('Doom', 'doom2.wad:Doom II', 5)
    cardn = vault({'machines': {'nextdosvault': {'games': {'doom.bin': doomnet}}}, 'doom': {'doom2.wad': wad}})
    was = hw; hw = HW(cardn); hw.ms(1200); hw.key(ENTER); hw.ms(300); hw.key(ENTER); hw.ms(1500)
    check(b'connect' not in hw.sram[0x480:0x800], 'a game for one has no server')
    hw.pad(1 << 10 | 1 << 6); hw.pad(0); hw.ms(60); check(hw.reg[0x1C] & 2, 'and is paused by the menu')
    hw.key(*[DOWN] * 8, ENTER); hw.ms(60)
    hw.key(DOWN, RIGHT, RIGHT, RIGHT, DOWN, ENTER); hw.ms(40); hw.show('10d typing'); hw.key(*[0x66] * 15); hw.ms(60)
    hw.key(0x23, 0x44, 0x44, 0x3A, 0x49, 0x24, 0x22, 0x4E, 0x16, 0x4C, 0x1E); hw.ms(60); check('doom.ex-1:2|' in hw.text()[3], 'typing an address'); hw.key(ENTER); hw.ms(60)
    hw.key(DOWN, ENTER); hw.ms(30); hw.key(*[0x66] * 6); hw.key(0x2C); hw.pad(1 << 3); hw.ms(40); hw.pad(1); hw.ms(60); check('uu' in hw.text()[4], 'a name with the pad: ' + hw.text()[4]); hw.key(ENTER); hw.ms(40)
    hw.key(DOWN, LEFT, DOWN, RIGHT, DOWN, RIGHT, DOWN); hw.key(*[RIGHT] * 11); hw.ms(60); t = hw.text(); hw.show('10e set'); check('3' in t[2] and 'off' in t[5] and 'deathmatch' in t[6] and '12 or E2M3' in t[8], 'what is played')
    cfg = cardn.read('/nextdosvault/nextdosvault.cfg').decode(); check('server=doom.ex-1:2\nplayer=uu\n' in cfg and 'net_level=12\n' in cfg and 'net_room=3\n' in cfg and 'net_names=0\n' in cfg, 'it is kept')
    hw.key(*[UP] * 7, ENTER); hw.ms(1500); a = bytes(hw.sram[0x480:0x800]).split(b'\0')[0].decode(); print(a)
    check('names=0\nplayer=uu\narg=-connect\narg=doom.ex-1:2\narg=-deathmatch\narg=-skill\narg=4\narg=-level\narg=12\narg=-class\narg=0\narg=-room\narg=3\n' in a and not hw.osd_on and hw.reg[0x1C] & 1, 'and the game is told')
    hw.pad(1 << 10 | 1 << 6); hw.pad(0); hw.ms(60); check(hw.osd_on and not hw.reg[0x1C] & 2, 'the menu does not pause a game with others')
    print('args: %d bytes of 896' % len(a))
    # Hexen has classes, Strife only deathmatch
    for title, data, flags in (('Hexen', 'hexen.wad', 13), ('Strife', 'strife1.wad', 21)):
        cardn = vault({'machines': {'nextdosvault': {'games': {title.lower() + '.bin': prog(title, data + ':' + title, flags)}}}, 'doom': {data: wad}})
        hw = HW(cardn); hw.ms(1200); hw.key(ENTER); hw.ms(300); hw.key(ENTER); hw.ms(1500)
        hw.pad(1 << 10 | 1 << 6); hw.pad(0); hw.ms(60); hw.key(*[DOWN] * 8, ENTER); hw.ms(60); hw.key(*[DOWN] * 8, RIGHT, RIGHT); hw.ms(60); t = hw.text(); hw.show('10f ' + title)
        if title == 'Hexen': check('co-operative' in t[6] and 'class' in t[9] and 'ma' in t[9].split('class')[1], 'Hexen: a class')
        else: check('deathmatch' in t[6] and 'hter' in t[9], 'Strife: always deathmatch, and no class')
        hw.key(*[UP] * 8, ENTER); hw.ms(1500); a = bytes(hw.sram[0x480:0x800]).split(b'\0')[0].decode()
        check('arg=-class\narg=%d\n' % (2 if title == 'Hexen' else 0) in a, 'and the game is told: ' + title)
    hw = was
    # the game ends itself
    hw.sram[0x201100:0x201120] = b'out of memory'.ljust(32, b'\0')
    hw.ask(7, mem=0x201100); hw.ms(100)
    check(hw.osd_on and not hw.reg[0x1C] & 1 and 'out of memory' in hw.text()[15], 'a game that ends opens the menu with its reason'); hw.show('11 ended')
    check((card.read('/nextdosvault/nextdosvault.log') or b'').startswith(b'loading levels\n'), 'the log')
    # a game for a newer core
    hw.key(ENTER); hw.ms(200); hw.key(DOWN, ENTER); hw.ms(200); check('newer core' in hw.text()[15], 'a program for a newer core is refused'); hw.show('12 newer')
    # switched on again
    hw.key(UP, ENTER); hw.ms(100)
    cfg = card.read('/nextdosvault/nextdosvault.cfg').decode().replace('game=new.bin', 'game=doom.bin').replace('game_data=*', 'game_data=doom2.wad')
    import re
    own = re.sub('addon1=.*', 'addon1=/nextdosvault/doom/one.wad', card.read('/nextdosvault/doom/doom2.cfg').decode())
    card2 = vault({'machines': {'nextdosvault': {'games': {'doom.bin': doom}, 'one.sf2': b'RIFF' + bytes(60)}}, 'doom': {'doom2.wad': wad, 'one.wad': b'PWAD', 'doom2.cfg': own.encode(), 'nextdosvault.cfg': cfg.encode()}})
    hw = HW(card2); hw.ms(1200)
    check(not hw.osd_on and hw.reg[0x1C] & 1 and b'addon=/nextdosvault/doom/one.wad\n' in hw.sram[0x480:0x800], 'switched on again, it goes straight to the last game, with its add-on')
    check('general_midi=1' in own and b'\ngm=0:/machines/nextdosvault/one.sf2\n' in hw.sram[0x480:0x800], 'and with the instruments for General MIDI')
    hw.sram[0x201000:0x201040] = b'0:/machines/nextdosvault/one.sf2'.ljust(64, b'\0')
    check(hw.ask(1, mem=0x201000) == (0, 64), 'which the game can open')
    # two files of instruments: the menu's choice
    two = {'another.sf2': b'RIFF' + bytes(60), 'gm.dls': b'x', 'TimGM6mb.sf2': b'RIFF' + bytes(70), 'readme.txt': b'x'}
    card3 = vault({'machines': {'nextdosvault': dict(two, games={'doom.bin': doom})}, 'doom': {'doom2.wad': wad, 'doom2.cfg': own.encode(), 'nextdosvault.cfg': cfg.encode()}})
    hw = HW(card3); hw.ms(1200); hw.pad(1 << 10 | 1 << 6); hw.pad(0); hw.ms(60)
    hw.key(*[DOWN] * 7, ENTER); hw.ms(100); t = hw.text(); hw.show('14 instruments'); check('another.sf2' in t[2], 'the instruments by name')
    hw.key(DOWN, ENTER); hw.ms(60); check('TimGM6mb.sf2' in hw.text()[2] and 'next start' in hw.text()[15], 'the next file')
    hw.show('15 the next'); hw.key(ENTER); hw.ms(60); check('another.sf2' in hw.text()[2], 'round to the first')
    hw.key(LEFT); hw.ms(60); check('TimGM6mb.sf2' in hw.text()[2], 'and back from it to the last')
    check('instruments=TimGM6mb.sf2\n' in card3.read('/nextdosvault/nextdosvault.cfg').decode(), 'it is kept')
    hw = HW(card3); hw.ms(1200)
    check(b'\ngm=0:/machines/nextdosvault/TimGM6mb.sf2\n' in hw.sram[0x480:0x800], 'and the game is told')
    # the programs on the Next's card, the WADs on the other
    boot = vault({'machines': {'nextdosvault': {'games': {'doom.bin': doom}}}, 'doom': {'Put your WAD files here.txt': b'x'}}, old=True)     # (a card from before 0.37)
    ext = vault({'doom': {'doom2.wad': wad, 'doom1.wad': b'IWAD' + bytes(50)}})
    hw = HW(boot, ext); hw.ms(1500); hw.key(ENTER); hw.ms(300); hw.show('13 two cards'); t = hw.text()
    check('Doom (shareware)' in t[1] and 'Doom II' in t[2], 'the WADs on the second card are found')
    hw.key(DOWN, ENTER); hw.ms(900)
    check(not hw.osd_on and hw.reg[0x1C] & 1 and hw.sram[0x800:90000] == doom[0x800:], 'a game starts from the two cards')
    hw.sram[0x201000:0x201040] = b'/nextdosvault/doom/doom2.wad'.ljust(64, b'\0')
    check(hw.ask(1, mem=0x201000) == (0, len(wad)), 'and opens its WAD there')
    check(ext.read('/nextdosvault/nextdosvault.cfg') and not boot.read('/nextdosvault/nextdosvault.cfg'), 'the settings are with the WADs')
    # everything on the second card but the core, as v0.5 had it
    ext2 = vault({'machines': {'nextdosvault': {'games': {'doom.bin': doom}}}, 'doom': {'doom2.wad': wad}})
    hw = HW(vault({'machines': {'nextdosvault': {'core.cfg': b'x'}}}), ext2); hw.ms(1500); hw.key(ENTER); hw.ms(300)
    check('Doom II' in hw.text()[1], 'all of it on the second card')
    # Wolfenstein 3D and Spear of Destiny: the same names, so the saves' folders go by the extension
    wolf = open(os.path.join(TOP, 'game', 'bin', 'wolf.bin'), 'rb').read()
    card4 = vault({'machines': {'nextdosvault': {'games': {'wolf.bin': wolf}}}, 'wolf3d': {'VSWAP.WL6': b'x' * 100, 'VSWAP.SOD': b'x' * 100}})
    for n, (name, ext) in enumerate((('Wolfenstein 3D', 'wl6'), ('Spear of Destiny', 'sod'))):
        hw = HW(card4); hw.ms(1500)
        if not hw.osd_on: hw.pad(1 << 10 | 1 << 6); hw.pad(0); hw.ms(60)
        hw.key(ENTER); hw.ms(300); t = hw.text(); hw.show('16 wolf')
        check(name in t[1 + n], name + ' is found')
        if n: hw.key(DOWN); hw.ms(60)
        hw.key(ENTER); hw.ms(1500)
        a = bytes(hw.sram[0x480:0x800]).split(b'\0')[0].decode()
        check('data=/nextdosvault/wolf3d/vswap.%s\n' % ext in a and 'saves=/nextdosvault/wolf3d/saves/%s\n' % ext in a, 'its arguments: ' + a.replace('\n', ' '))
    # Duke Nukem 3D: one file, no add-ons
    duke = open(os.path.join(TOP, 'game', 'bin', 'duke.bin'), 'rb').read()
    hw = HW(vault({'machines': {'nextdosvault': {'games': {'duke.bin': duke}}}, 'duke3d': {'DUKE3D.GRP': b'x' * 100}})); hw.ms(1500)
    if not hw.osd_on: hw.pad(1 << 10 | 1 << 6); hw.pad(0); hw.ms(60)
    hw.key(ENTER); hw.ms(300); t = hw.text(); hw.show('17 duke')
    check('Duke Nukem 3D' in t[1], 'Duke Nukem 3D is found')
    hw.key(ENTER); hw.ms(1500)
    a = bytes(hw.sram[0x480:0x800]).split(b'\0')[0].decode()
    check('data=/nextdosvault/duke3d/duke3d.grp\n' in a and 'saves=/nextdosvault/duke3d/saves' in a, 'its arguments: ' + a.replace('\n', ' '))
    # Dune II: its first data file, one entry for the lot
    dun = open(os.path.join(TOP, 'game', 'bin', 'dune2.bin'), 'rb').read()
    hw = HW(vault({'machines': {'nextdosvault': {'games': {'dune2.bin': dun}}}, 'dune2': {'DUNE.PAK': b'x' * 100, 'ENGLISH.PAK': b'x' * 100}})); hw.ms(1500)
    if not hw.osd_on: hw.pad(1 << 10 | 1 << 6); hw.pad(0); hw.ms(60)
    hw.key(ENTER); hw.ms(300); t = hw.text(); hw.show('19 dune')
    check('Dune II' in t[1] and not 'Dune' in t[2], 'Dune II is found, once')
    hw.key(ENTER); hw.ms(1500)
    a = bytes(hw.sram[0x480:0x800]).split(b'\0')[0].decode()
    check('data=/nextdosvault/dune2/dune.pak\n' in a.lower() and 'saves=/nextdosvault/dune2/saves/dune' in a.lower(), 'its arguments: ' + a.replace('\n', ' '))
    # Command & Conquer: found by its first file, and it asks for the Pi
    cnc = open(os.path.join(TOP, 'game', 'bin', 'cnc.bin'), 'rb').read()
    hw = HW(vault({'machines': {'nextdosvault': {'games': {'cnc.bin': cnc}}}, 'cnc': {'CONQUER.MIX': b'x' * 100, 'LOCAL.MIX': b'x' * 100}})); hw.ms(1500)
    if not hw.osd_on: hw.pad(1 << 10 | 1 << 6); hw.pad(0); hw.ms(60)
    hw.key(ENTER); hw.ms(300); t = hw.text(); hw.show('19 cnc')
    check('Command & Conquer' in t[1] and not 'Command' in t[2], 'Command & Conquer is found, once')
    hw.key(ENTER); hw.ms(3000)
    a = bytes(hw.sram[0x480:0x800]).split(b'\0')[0].decode()
    check('data=/nextdosvault/cnc/conquer.mix\n' in a.lower() and 'saves=/nextdosvault/cnc/saves' in a.lower(), 'its arguments: ' + a.replace('\n', ' '))
    # Red Alert: found by the program's own file, once (the CDs' files are in folders)
    ra = open(os.path.join(TOP, 'game', 'bin', 'redalert.bin'), 'rb').read()
    hw = HW(vault({'machines': {'nextdosvault': {'games': {'redalert.bin': ra, 'cnc.bin': cnc}}}, 'cnc': {'CONQUER.MIX': b'x' * 100}, 'redalert': {'REDALERT.MIX': b'x' * 100, 'allied': {'MAIN.MIX': b'x' * 100}}})); hw.ms(1500)
    if not hw.osd_on: hw.pad(1 << 10 | 1 << 6); hw.pad(0); hw.ms(60)
    hw.key(ENTER); hw.ms(300); t = hw.text(); hw.show('21 redalert')
    r = [i for i, l in enumerate(t) if 'Red Alert' in l]
    check(len(r) == 1 and any('Command & Conquer' in l for l in t), 'Red Alert is found, once, beside Command & Conquer')
    for _ in range(r[0] - 1): hw.key(DOWN); hw.ms(60)
    hw.key(ENTER); hw.ms(3000)
    a = bytes(hw.sram[0x480:0x800]).split(b'\0')[0].decode()
    check('data=/nextdosvault/redalert/redalert.mix\n' in a.lower() and 'saves=/nextdosvault/redalert/saves' in a.lower(), 'its arguments: ' + a.replace('\n', ' '))
    # Pinball Fantasies: in a folder of the pinball games' own
    pin = open(os.path.join(TOP, 'game', 'bin', 'fantasies.bin'), 'rb').read()
    hw = HW(vault({'machines': {'nextdosvault': {'games': {'fantasies.bin': pin}}}, 'pinball': {'fantasies': {'INTRO.PRG': b'x' * 100, 'TABLE1.PRG': b'x' * 100}}})); hw.ms(1500)
    if not hw.osd_on: hw.pad(1 << 10 | 1 << 6); hw.pad(0); hw.ms(60)
    hw.key(ENTER); hw.ms(300); t = hw.text(); hw.show('20 fantasies')
    check('Pinball Fantasies' in t[1] and not 'Pinball' in t[2], 'Pinball Fantasies is found, once')
    hw.key(ENTER); hw.ms(3000)
    a = bytes(hw.sram[0x480:0x800]).split(b'\0')[0].decode()
    check('data=/nextdosvault/pinball/fantasies/intro.prg\n' in a.lower() and 'saves=/nextdosvault/pinball/saves/' in a.lower(), 'its arguments: ' + a.replace('\n', ' '))
    # Pinball Dreams, beside it
    pin2 = open(os.path.join(TOP, 'game', 'bin', 'dreams.bin'), 'rb').read()
    hw = HW(vault({'machines': {'nextdosvault': {'games': {'fantasies.bin': pin, 'dreams.bin': pin2}}}, 'pinball': {'fantasies': {'INTRO.PRG': b'x' * 100}, 'dreams': {'PD.EXE': b'x' * 100}}})); hw.ms(1500)
    if not hw.osd_on: hw.pad(1 << 10 | 1 << 6); hw.pad(0); hw.ms(60)
    hw.key(ENTER); hw.ms(300); t = hw.text(); hw.show('20 dreams')
    check('Pinball Dreams' in t[1] and 'Pinball Fantasies' in t[2] and 'Pinball' not in t[3], 'both pinball games are found, once each')
    hw.key(ENTER); hw.ms(3000)
    a = bytes(hw.sram[0x480:0x800]).split(b'\0')[0].decode()
    check('data=/nextdosvault/pinball/dreams/pd.exe\n' in a.lower() and 'saves=/nextdosvault/pinball/saves/' in a.lower(), 'its arguments: ' + a.replace('\n', ' '))
    # Descent and Descent 2: each found once, and an add-on mission is offered
    d1, d2 = (open(os.path.join(TOP, 'game', 'bin', n + '.bin'), 'rb').read() for n in ('descent', 'descent2'))
    hw = HW(vault({'machines': {'nextdosvault': {'games': {'descent.bin': d1, 'descent2.bin': d2}}},
                   'descent': {'DESCENT.HOG': b'x' * 100, 'DESCENT.PIG': b'x' * 100}, 'descent2': {'DESCENT2.HOG': b'x' * 100, 'MINES.MN2': b'x' * 100, 'MINES.HOG': b'x' * 100}})); hw.ms(1500)
    if not hw.osd_on: hw.pad(1 << 10 | 1 << 6); hw.pad(0); hw.ms(60)
    hw.key(ENTER); hw.ms(300); t = hw.text(); hw.show('19 descent')
    check('Descent' in t[1] and 'Descent 2' in t[2] and 'Descent' not in t[3], 'Descent and Descent 2 are found, once each')
    hw.key(DOWN); hw.ms(60); hw.key(ENTER); hw.ms(3000)
    a = bytes(hw.sram[0x480:0x800]).split(b'\0')[0].decode()
    check('data=/nextdosvault/descent2/descent2.hog\n' in a.lower() and 'saves=/nextdosvault/descent2/saves' in a.lower(), 'its arguments: ' + a.replace('\n', ' '))
    # each game its own actions and settings: Duke's jump and crouch, then Wolfenstein, and Duke again
    card5 = vault({'machines': {'nextdosvault': {'games': {'wolf.bin': wolf, 'duke.bin': duke}}}, 'wolf3d': {'VSWAP.WL6': b'x' * 100}, 'duke3d': {'DUKE3D.GRP': b'x' * 100}})
    BIT = {n: 1 << (4 + i) for i, n in enumerate(('B', 'C', 'Z', 'Y', 'X', 'A', 'Start'))}; BIT['Mode'] = 1 << 22
    def keys(*names):
        hw.ev = []; j = 0
        for n in names: j |= BIT[n]; hw.joy = j; hw.ms(40)
        for n in reversed(names): j &= ~BIT[n]; hw.joy = j; hw.ms(40)
        hw.ms(80); return [(e & 0xFF, e >> 8 & 1) for e in hw.ev]
    hw = HW(card5); hw.ms(1500)
    hw.key(ENTER); hw.ms(300); hw.key(ENTER); hw.ms(1500)
    check(keys('X') == [(0x35, 1), (0x35, 0)], "Duke's X jumps: %s" % keys('X'))
    k = keys('Y', 'X'); check(k == [(0x38, 1), (0x2C, 1), (0x2C, 0), (0x38, 0)], 'Y and X crouch: %s' % k)
    k = keys('Y', 'C'); check((0x1C, 1) in k and (0x39, 1) not in k, 'Y and C use the item: %s' % k)
    k = keys('Y', 'B'); check((0x1D, 1) in k and (0x1D, 0) in k, 'Y and B still fire: %s' % k)
    hw.pad(1 << 10 | 1 << 6); hw.ms(60); hw.key(*[DOWN] * 3, ENTER); hw.ms(60); hw.key(DOWN, DOWN); hw.show('18 controls'); hw.key(ENTER); hw.ms(60); hw.show('19 duke buttons')
    hw.key(*[DOWN] * 11, ENTER); hw.ms(30); hw.joy = BIT['Y']; hw.ms(40); hw.joy |= BIT['A']; hw.ms(40); hw.joy = 0; hw.ms(60); hw.show('20 a button with Strafe')
    check(any('Y+A' in l and 'Jetpack' in l for l in hw.text()), 'the jetpack on Y and A')
    hw.key(*[UP] * 7); hw.key(ENTER); hw.ms(30); hw.pad(BIT['Mode']); hw.ms(60); hw.show('21 jump on Mode')
    check(any('Jump' in l and 'Mode' in l for l in hw.text()), 'Jump on Mode')
    hw.key(UP, ENTER); hw.ms(30); hw.joy = BIT['Y']; hw.ms(60); hw.joy = 0; hw.ms(60)
    check(any('Strafe  ' in l and ' Y' in l for l in hw.text()), 'Strafe keeps Y')
    hw.key(ESC, ESC, ESC); hw.ms(60)
    check(not hw.osd_on and keys('Mode') == [(0x35, 1), (0x35, 0)], 'Mode jumps')
    k = keys('Y', 'A'); check((0x24, 1) in k and (0x2A, 1) not in k, 'Y and A are the jetpack: %s' % k)
    hw.pad(1 << 10 | 1 << 6); hw.ms(60); hw.key(ENTER); hw.ms(300); hw.key(DOWN, ENTER); hw.ms(1500)
    k = keys('X'); check(k == [(0x1A, 1), (0x1A, 0)], "Wolfenstein's X is the weapon before: %s" % k)
    own = card5.read('/nextdosvault/duke3d/duke3d.cfg').decode(); print(own)
    check('button Jump=Mode' in own and 'button Jetpack=Y+A' in own and 'button Map=X' in own, "Duke's own file")
    hw.pad(1 << 10 | 1 << 6); hw.ms(60); hw.key(ENTER); hw.ms(300); hw.key(UP, ENTER); hw.ms(1500)
    check(keys('Mode') == [(0x35, 1), (0x35, 0)], "back in Duke, Mode jumps")
    hw = HW(card5); hw.ms(1800); check(not hw.osd_on and keys('Mode') == [(0x35, 1), (0x35, 0)], 'and when switched on again')
    # 0.22: the Pi link test
    pib = os.urandom(3720)
    cardd = vault({'machines': {'nextdosvault': {'pilink.bin': pib, 'games': {'hwtest.bin': hwt, 'doom.bin': doom}}}, 'doom': {'doom2.wad': wad}})     # 0.38: no debug=1
    hw = HW(cardd); hw.ms(1200); hw.key(ENTER); hw.ms(200); t = hw.text(); check(not any('Hardware test' in l for l in t) and any('Doom' in l for l in t), 'no test program without debug=1')
    hw.key(ESC); hw.ms(100); hw.key(*[UP] * 4); hw.ms(100); check(not any('Pi link' in l for l in hw.text()), 'no Pi link test without debug=1')
    cardp = vault({'machines': {'nextdosvault': {'pilink.bin': pib}}, 'doom': {'nextdosvault.cfg': b'debug=1\n'}})
    hw = HW(cardp); hw.ms(1200); hw.key(UP, UP, UP); hw.ms(40); check('Pi link test' in hw.text()[hw.text().index(next(l for l in hw.text() if 'Pi link' in l))], 'the Pi link test is on the main page')
    hw.key(ENTER); hw.ms(800); t = hw.text(); hw.show('22 no pi')
    check(any('No Pi found' in l for l in t), 'without a Pi it says so')
    hw.key(ESC); hw.ms(60); check(hw.text()[0].strip().startswith('NEXTDOSVAULT 1.02'), 'Esc goes back to the menu')
    hw = HW(cardp); hw.pi = PiModel(); hw.ms(1200); hw.key(UP, UP, UP, ENTER); hw.ms(20000); t = hw.text(); hw.show('23 pi link test')
    print('\n'.join(t))
    check(hw.pi.file == pib, 'the program reaches the Pi whole (%d of %d bytes)' % (len(hw.pi.file), len(pib)))
    check(hw.pi.started == 1 and sum(l.endswith('10us') for l in t) == 8 and all(l.split()[-2] == '0' for l in t if l.endswith('10us')), 'logged in, started, eight runs shown')
    check(all('  4.80     0      10us' in l for l in t if l.endswith('10us')), 'the speed worked out: words x 2 bytes x 48 MHz / clocks')
    check(not hw.pi.armed, 'the Pi program is stopped afterwards (Ctrl-C) and the link let go')
    hw.key(ESC); hw.ms(60); check(hw.text()[0].strip().startswith('NEXTDOSVAULT 1.02'), 'and back to the menu')
    print('\n%s' % ('ALL GOOD' if not bad else 'WRONG: ' + '; '.join(bad)))
    sys.exit(bool(bad))