"""A small RV32IMC simulator (each instruction decoded once into a function),
for trying the control firmware without the hardware."""
import struct
M = 0xFFFFFFFF


def sx(v, b): return (v & (1 << b) - 1) - ((v & 1 << b - 1) << 1)
def s32(v): return v - ((v & 0x80000000) << 1)


class CPU:
    def __init__(self, ram, size, io_rd, io_wr):
        self.ram = bytearray(ram.ljust(size, b'\0')); self.size = size
        self.x = [0] * 33                      # (32: where writes to x0 go)
        self.pc = 0; self.n = 0
        self.io_rd, self.io_wr = io_rd, io_wr
        self.cache = {}

    def load(self, a, n):
        if a + n <= self.size: return int.from_bytes(self.ram[a:a + n], 'little')
        return self.io_rd(a, n)

    def store(self, a, v, n):
        if a + n <= self.size: self.ram[a:a + n] = (v & (1 << 8 * n) - 1).to_bytes(n, 'little')
        else: self.io_wr(a, v & (1 << 8 * n) - 1, n)

    def run(self, count):
        cache, x = self.cache, self.x
        pc = self.pc
        for _ in range(count):
            f = cache.get(pc)
            if f is None: f = cache[pc] = self.decode(pc)
            pc = f()
        self.pc = pc; self.n += count

    # ---- compressed to full
    def expand(self, i):
        op, f3 = i & 3, i >> 13
        r1, r2 = i >> 7 & 31, i >> 2 & 31
        a, b = 8 + (i >> 7 & 7), 8 + (i >> 2 & 7)
        I = lambda im, rs, f, rd, o: (im & 0xFFF) << 20 | rs << 15 | f << 12 | rd << 7 | o
        S = lambda im, rs2, rs, f: (im >> 5 & 127) << 25 | rs2 << 20 | rs << 15 | f << 12 | (im & 31) << 7 | 0x23
        B = lambda im, rs, f: (im >> 12 & 1) << 31 | (im >> 5 & 63) << 25 | rs << 15 | f << 12 | (im >> 1 & 15) << 8 | (im >> 11 & 1) << 7 | 0x63
        J = lambda im, rd: (im >> 20 & 1) << 31 | (im >> 1 & 1023) << 21 | (im >> 11 & 1) << 20 | (im >> 12 & 255) << 12 | rd << 7 | 0x6F
        im6 = sx(i >> 7 & 32 | i >> 2 & 31, 6)
        if op == 0:
            lw = i >> 7 & 0x38 | i >> 4 & 4 | i << 1 & 0x40
            if f3 == 0 and i: return I(i >> 7 & 0x30 | i >> 1 & 0x3C0 | i >> 4 & 4 | i >> 2 & 8, 2, 0, b, 0x13)
            if f3 == 2: return I(lw, a, 2, b, 3)
            if f3 == 6: return S(lw, b, a, 2)
        elif op == 1:
            jo = sx(i >> 1 & 0x800 | i << 2 & 0x400 | i >> 1 & 0x300 | i << 1 & 0x80 | i >> 1 & 0x40 | i << 3 & 0x20 | i >> 7 & 0x10 | i >> 2 & 0xE, 12)
            bo = sx(i >> 4 & 0x100 | i << 1 & 0xC0 | i << 3 & 0x20 | i >> 7 & 0x18 | i >> 2 & 6, 9)
            if f3 == 0: return I(im6, r1, 0, r1, 0x13)
            if f3 == 1: return J(jo, 1)
            if f3 == 2: return I(im6, 0, 0, r1, 0x13)
            if f3 == 3:
                if r1 == 2: return I(sx(i >> 3 & 0x200 | i >> 2 & 0x10 | i << 1 & 0x40 | i << 4 & 0x180 | i << 3 & 0x20, 10), 2, 0, 2, 0x13)
                return (im6 & 0xFFFFF) << 12 | r1 << 7 | 0x37
            if f3 == 4:
                k = i >> 10 & 3
                if k < 2: return (0x40000000 if k else 0) | I(im6 & 31, a, 5, a, 0x13)
                if k == 2: return I(im6, a, 7, a, 0x13)
                return ((0x40000000 if not i >> 5 & 3 else 0) | b << 20 | a << 15 | (0, 4, 6, 7)[i >> 5 & 3] << 12 | a << 7 | 0x33)
            if f3 == 5: return J(jo, 0)
            return B(bo, a, f3 - 6)
        else:
            if f3 == 0: return I(im6 & 31, r1, 1, r1, 0x13)
            if f3 == 2: return I(i >> 7 & 0x20 | i >> 2 & 0x1C | i << 4 & 0xC0, 2, 2, r1, 3)
            if f3 == 6: return S(i >> 7 & 0x3C | i >> 1 & 0xC0, r2, 2, 2)
            if f3 == 4:
                if not r2: return I(0, r1, 0, i >> 12 & 1, 0x67)
                return r2 << 20 | (r1 if i >> 12 & 1 else 0) << 15 | r1 << 7 | 0x33
        raise Exception('bad compressed %04x at %x' % (i, self.pc))

    def decode(self, pc):
        x, ram, size, load, store = self.x, self.ram, self.size, self.load, self.store
        i = int.from_bytes(ram[pc:pc + 4], 'little')
        nx = pc + 4
        if i & 3 != 3: i = self.expand(i & 0xFFFF); nx = pc + 2
        op, rd, f3, r1, r2, f7 = i & 127, i >> 7 & 31, i >> 12 & 7, i >> 15 & 31, i >> 20 & 31, i >> 25
        im = sx(i >> 20, 12)
        d = rd or 32
        ifrom = int.from_bytes
        if op == 0x37:
            v = i & 0xFFFFF000
            def f(): x[d] = v; return nx
        elif op == 0x17:
            v = (i & 0xFFFFF000) + pc & M
            def f(): x[d] = v; return nx
        elif op == 0x6F:
            t = pc + sx((i >> 31) << 20 | (i >> 12 & 255) << 12 | (i >> 20 & 1) << 11 | (i >> 21 & 1023) << 1, 21) & M
            def f(): x[d] = nx; return t
        elif op == 0x67:
            def f():
                t = x[r1] + im & 0xFFFFFFFE
                x[d] = nx
                return t
        elif op == 0x63:
            t = pc + sx((i >> 31) << 12 | (i >> 7 & 1) << 11 | (i >> 25 & 63) << 5 | (i >> 8 & 15) << 1, 13) & M
            if f3 == 0: f = lambda: t if x[r1] == x[r2] else nx
            elif f3 == 1: f = lambda: t if x[r1] != x[r2] else nx
            elif f3 == 4: f = lambda: t if x[r1] ^ 0x80000000 < x[r2] ^ 0x80000000 else nx
            elif f3 == 5: f = lambda: t if x[r1] ^ 0x80000000 >= x[r2] ^ 0x80000000 else nx
            elif f3 == 6: f = lambda: t if x[r1] < x[r2] else nx
            else: f = lambda: t if x[r1] >= x[r2] else nx
        elif op == 3:
            n = 1 << (f3 & 3)
            if f3 < 2:
                def f(): x[d] = sx(load(x[r1] + im & M, n), 8 * n) & M; return nx
            else:
                def f():
                    a = x[r1] + im & M
                    x[d] = ifrom(ram[a:a + n], 'little') if a < size else load(a, n)
                    return nx
        elif op == 0x23:
            im2 = sx(f7 << 5 | rd, 12); n = 1 << f3
            def f(): store(x[r1] + im2 & M, x[r2], n); return nx
        elif op == 0x13:
            sh, u = im & 31, im & M
            if f3 == 0:
                def f(): x[d] = x[r1] + im & M; return nx
            elif f3 == 1:
                def f(): x[d] = x[r1] << sh & M; return nx
            elif f3 == 2:
                def f(): x[d] = int(s32(x[r1]) < im); return nx
            elif f3 == 3:
                def f(): x[d] = int(x[r1] < u); return nx
            elif f3 == 4:
                def f(): x[d] = x[r1] ^ u; return nx
            elif f3 == 5 and i >> 30 & 1:
                def f(): x[d] = s32(x[r1]) >> sh & M; return nx
            elif f3 == 5:
                def f(): x[d] = x[r1] >> sh; return nx
            elif f3 == 6:
                def f(): x[d] = x[r1] | u; return nx
            else:
                def f(): x[d] = x[r1] & u; return nx
        elif op == 0x33:
            if f7 == 1:
                assert f3 < 4, 'divide at %x' % pc
                g = (lambda a, b: a * b, lambda a, b: s32(a) * s32(b) >> 32, lambda a, b: s32(a) * b >> 32, lambda a, b: a * b >> 32)[f3]
            else:
                g = {0: lambda a, b: a + b, 1: lambda a, b: a << (b & 31), 2: lambda a, b: int(s32(a) < s32(b)), 3: lambda a, b: int(a < b),
                     4: lambda a, b: a ^ b, 5: lambda a, b: a >> (b & 31), 6: lambda a, b: a | b, 7: lambda a, b: a & b,
                     8: lambda a, b: a - b, 13: lambda a, b: s32(a) >> (b & 31)}[f3 | (f7 >> 5 & 1) << 3]
            def f(): x[d] = g(x[r1], x[r2]) & M; return nx
        elif op == 0x0F:
            def f(): return nx
        else:
            raise Exception('instruction %08x at %x' % (i, pc))
        return f
