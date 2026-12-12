"""A FAT32 card image held as {sector: 512 bytes}, for the simulations: an MBR
with one partition, long names, folders, and a reader to check what the
firmware wrote."""
import struct

SEC = 512
PART = 2048                # the partition's first sector
SPC = 8                    # 4 KB clusters
CLUSTERS = 70000
FC = 4                     # a folder's clusters
RES = 32
FATSZ = ((CLUSTERS + 2) * 4 + SEC - 1) // SEC
DATA = PART + RES + 2 * FATSZ


class Card:
    def __init__(self):
        self.s = {}
        self.fat = {0: 0x0FFFFFF8, 1: 0x0FFFFFFF}
        self.next = 2
        self.root = self.tree = {}

    def rd(self, n): return self.s.get(n, bytes(SEC))
    def wr(self, n, d): self.s[n] = bytes(d)

    def _alloc(self, data):
        n = max(1, (len(data) + SEC * SPC - 1) // (SEC * SPC))
        first = self.next
        for i in range(n):
            c = first + i
            self.fat[c] = c + 1 if i < n - 1 else 0x0FFFFFFF
            for k in range(SPC):
                part = data[(i * SPC + k) * SEC:(i * SPC + k + 1) * SEC]
                if part: self.wr(DATA + (c - 2) * SPC + k, part.ljust(SEC, b'\0'))
        self.next += n
        return first

    @staticmethod
    def _entries(name, i, cluster, size, isdir):
        short = ('F%07d' % i).encode() + b'   '
        ck = 0
        for b in short: ck = ((ck >> 1) | (ck & 1) << 7) + b & 0xFF
        u = name.encode('utf-16-le') + b'\0\0'
        while len(u) % 26: u += b'\xff\xff'
        if len(name) % 13 == 0: u = name.encode('utf-16-le')
        parts = [u[k:k + 26] for k in range(0, len(u), 26)]
        out = b''
        for k in range(len(parts) - 1, -1, -1):
            p = parts[k]
            out += bytes([k + 1 | (0x40 if k == len(parts) - 1 else 0)]) + p[:10] + b'\x0f\0' + bytes([ck]) + p[10:22] + b'\0\0' + p[22:]
        return out + short + struct.pack('<BBBHHHHHHHI', 0x10 if isdir else 0x20, 0, 0, 0, 0, 0, cluster >> 16, 0, 0, cluster & 0xFFFF, size)

    def build(self, tree):
        """tree: {name: bytes or a dict}"""
        self.next = 2 + FC                                # (2: the root)
        def folder(t, me, up):
            out = b'' if me == 2 else b''.join(n.ljust(11) + struct.pack('<BBBHHHHHHHI', 0x10, 0, 0, 0, 0, 0, c >> 16, 0, 0, c & 0xFFFF, 0) for n, c in ((b'.', me), (b'..', 0 if up == 2 else up)))
            for i, (n, v) in enumerate(t.items()):
                if isinstance(v, dict):
                    c = self.next; self.next += FC          # (every folder has FC clusters)
                    folder(v, c, me)
                    out += self._entries(n, i, c, 0, True)
                else:
                    out += self._entries(n, i, self._alloc(v) if v else 0, len(v), False)
            assert len(out) < SEC * SPC * FC
            for k in range(FC): self.fat[me + k] = me + k + 1 if k < FC - 1 else 0x0FFFFFFF
            for k in range(SPC * FC): self.wr(DATA + (me - 2) * SPC + k, out[k * SEC:(k + 1) * SEC].ljust(SEC, b'\0'))
        folder(tree, 2, 2)
        for f in range(2):
            for n in range((self.next + 127) // 128):
                self.wr(PART + RES + f * FATSZ + n, struct.pack('<128I', *[self.fat.get(n * 128 + i, 0) for i in range(128)]))
        total = RES + 2 * FATSZ + CLUSTERS * SPC
        b = b'\xeb\x58\x90MSDOS5.0' + struct.pack('<HBHBHHBHHHIIIHHIHH', SEC, SPC, RES, 2, 0, 0, 0xF8, 0, 63, 255, PART, total, FATSZ, 0, 0, 2, 1, 6)
        b = b.ljust(64, b'\0') + b'\x80\0\x29' + b'\x12\x34\x56\x78' + b'NEXTDOOM   FAT32   '
        boot = b.ljust(510, b'\0') + b'\x55\xaa'
        info = (b'RRaA' + bytes(480) + b'rrAa' + struct.pack('<II', CLUSTERS - self.next + 2, self.next)).ljust(508, b'\0') + b'\0\0\x55\xaa'
        for o in (0, 6): self.wr(PART + o, boot); self.wr(PART + o + 1, info)
        self.wr(0, bytes(446) + struct.pack('<BBBBBBBBII', 0, 0, 2, 0, 0x0C, 0, 0, 0, PART, total) + bytes(48) + b'\x55\xaa')
        return self

    # ---- reading back
    def _chain(self, c):
        d = b''
        while 2 <= c < 0x0FFFFFF8:
            d += b''.join(self.rd(DATA + (c - 2) * SPC + k) for k in range(SPC))
            c = struct.unpack_from('<I', self.rd(PART + RES + c // 128), c % 128 * 4)[0] & 0x0FFFFFFF
        return d

    def read(self, path):
        c, size, isdir = 2, None, True
        for want in path.strip('/').split('/'):
            d, ln, hit = self._chain(c), b'', None
            for i in range(0, len(d), 32):
                e = d[i:i + 32]
                if e[0] == 0: break
                if e[0] == 0xE5: ln = b''; continue
                if e[11] == 15: ln = e[1:11] + e[14:26] + e[28:32] + ln; continue
                n = ln.decode('utf-16-le').split('\0')[0] if ln else (e[:8].decode('latin1').strip() + ('.' + e[8:11].decode('latin1').strip()).rstrip('.'))
                ln = b''
                if n.lower() == want.lower(): hit = e
            if hit is None: return None
            c = struct.unpack_from('<H', hit, 20)[0] << 16 | struct.unpack_from('<H', hit, 26)[0]
            size, isdir = struct.unpack_from('<I', hit, 28)[0], bool(hit[11] & 16)
        return True if isdir else self._chain(c)[:size]
