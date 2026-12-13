"""Makes next/fx.hex, the program of next/fx.v: the mix, the chorus, the reverb
and the tone controls.  The program is written here as sums of products and
put in order by this small assembler, which leaves the clocks each result takes.

An instruction (54 bits):
  [17:0] factor (1.0 = 2^16), or with [18] set the number of a setting (P)
  [24:19] register, [26:25] where the value comes from: 0 register, 1 the delay
  memory (the address given two instructions before), 2 input
  [27] a new sum begins, [28] the sum goes to register [34:29], [35] to the
  memory, at this instruction's address
  [49:36] memory address: [13] 0 the reverb's (8192), 1 the chorus's (1024),
  [51:50] 1 or 2: the chorus's slow wave is added, or its opposite
  [52] the sum is the left output, [53] the right
"""
import math, os
P = {n: i for i, n in enumerate('VM VS WA WB RG RW CW KB KT KL LG FA GA FB GB'.split())}
I = {n: i for i, n in enumerate('oL oR wL wR wE wC sL sR'.split())}
LAT = 4
regs = {}
def reg(n): return regs.setdefault(n, len(regs))

class Asm:
    def __init__(s): s.q, s.busy, s.ready = [], set(), {}
    def slot(s, i):
        while len(s.q) <= i: s.q.append(dict(c=0, par=0, r=0, k=0, st=0, wr=0, d=0, mw=0, a=0, lfo=0, ol=0, oR=0))
        return s.q[i]
    # dest = the sum of the terms (source, factor); a source is a register, an
    # input ('I', name) or the memory ('M', address[, wave]).  mem: also written there
    def mac(s, dest, terms, mem=None, out=None):
        t = len(s.q)
        for n, (src, k) in enumerate(terms):
            if isinstance(src, str): t = max(t, s.ready.get(src, 0))
            elif src[0] == 'M':
                t = max(t, 2)
                while t - 2 in s.busy: t += 1
            last = n == len(terms) - 1
            if last and mem is not None:
                while t in s.busy: t += 1
            q = s.slot(t)
            if isinstance(src, str): q['r'], q['k'] = reg(src), 0
            elif src[0] == 'I': q['r'], q['k'] = I[src[1]], 2
            else:
                q['k'] = 1; e = s.slot(t - 2); e['a'] = src[1]; e['lfo'] = src[2] if len(src) > 2 else 0; s.busy.add(t - 2)
            if isinstance(k, str): q['par'], q['c'] = 1, P[k]
            else:
                c = round(k * 65536); assert -131072 <= c < 131072, k; q['c'] = c & 0x3FFFF
            if n == 0: q['st'] = 1
            if last:
                if dest: q['wr'], q['d'] = 1, reg(dest); s.ready[dest] = t + LAT
                if mem is not None: q['mw'], q['a'] = 1, mem; s.busy.add(t)
                if out: q[out] = 1
            t += 1
    def words(s):
        s.slot(len(s.q) + LAT)
        return [q['c'] | q['par'] << 18 | q['r'] << 19 | q['k'] << 25 | q['st'] << 27 | q['wr'] << 28 | q['d'] << 29 | q['mw'] << 35
                | q['a'] << 36 | q['lfo'] << 50 | q['ol'] << 52 | q['oR'] << 53 for q in s.q]

RATE, TIME = 24000, 2.2                        # the reverb's samples a second; how long it would last at most
LINES = [601, 691, 773, 839, 919, 997, 1061, 1123]
DIFF = [107, 142, 277, 379]
CHORUS = 1 << 13
place, n = [], 0
for l in DIFF + LINES: place.append(n); n += l + 1
assert n <= 8192
DAMP = 0.62

def program(even):
    a = Asm()
    # the music chips, a little of each on the other side; the synth
    # (what the chips make over 10 kHz is the steps of their sums: a hiss over quiet music)
    for s in 'LR':
        a.mac('i' + s, [('i' + s, .27), (('I', 'o' + s), .73)])
        a.mac('o' + s + '2', [('o' + s + '2', .27), ('i' + s, .73)])
    a.mac('tL', [('oL2', .9), ('oR2', .3), (('I', 'wL'), 1)])
    a.mac('tR', [('oR2', .9), ('oL2', .3), (('I', 'wR'), 1)])
    a.mac('tE', [(('I', 'wE'), 1), ('oL2', .25), ('oR2', .25)])
    a.mac('tC', [(('I', 'wC'), 1), ('oL2', .2), ('oR2', .2)])
    a.mac('tS', [(('I', 'sL'), .13), (('I', 'sR'), .13)])
    a.mac('mL', [('tL', 'VM'), (('I', 'sL'), 'VS')])
    a.mac('mR', [('tR', 'VM'), (('I', 'sR'), 'VS')])
    a.mac(None, [('tC', 'VM')], mem=CHORUS)
    a.mac('eI', [('tE', 'VM'), ('tS', 'VS')])
    # the chorus: 7 to 10 ms late, moving
    for side, w, f, g in (('L', 1, 'FA', 'GA'), ('R', 2, 'FB', 'GB')):
        a.mac('c' + side, [(('M', CHORUS + 337, w), f), (('M', CHORUS + 336, w), g)])
    # the reverb's input: without what is above 6 kHz, every second sample
    a.mac('d1', [('d1', .45), ('eI', .55)])
    a.mac('d2', [('d2', .45), ('d1', .55)])
    if even:
        a.mac('lo', [('lo', .955), ('d2', .045)])              # under 170 Hz: not in the reverb
        a.mac('x0', [('d2', 1), ('lo', -1)])
        for i, l in enumerate(DIFF):
            a.mac('z', [(('M', place[i] + l), 1)])
            a.mac('v', [('x%d' % i, 1), ('z', -.6)], mem=place[i])
            a.mac('x%d' % (i + 1), [('z', 1), ('v', .6)])
        for i, l in enumerate(LINES):
            g = 10 ** (-3 * l / RATE / TIME)
            a.mac('l%d' % i, [(('M', place[4 + i] + l), g * DAMP), ('l%d' % i, 1 - DAMP)])
        a.mac('s', [('l%d' % i, -.25) for i in range(8)])
        for i in range(8):
            a.mac(None, [('l%d' % i, 'RG'), ('s', 'RG'), ('x4', .35 if i in (0, 3, 5, 6) else -.35)], mem=place[4 + i])
        a.mac('pL', [('rL', 1)])
        a.mac('pR', [('rR', 1)])
        a.mac('rL', [('l%d' % i, .5 if i in (0, 3, 4, 7) else -.5) for i in range(8)])
        a.mac('rR', [('l%d' % i, .5 if i in (0, 2, 5, 7) else -.5) for i in range(8)])
        a.mac('vL', [('rL', .5), ('pL', .5)])
        a.mac('vR', [('rR', .5), ('pR', .5)])
    else:
        a.mac('vL', [('rL', 1)])
        a.mac('vR', [('rR', 1)])
    for s in 'LR':
        a.mac('a' + s, [('m' + s, 1), ('c' + s, 'CW'), ('v' + s, 'RW')])
        a.mac('b' + s, [('b' + s, .98055), ('a' + s, .01945)])       # bass: under 150 Hz
        a.mac('h' + s, [('h' + s, .592), ('a' + s, .408)])           # treble: over 4 kHz
        a.mac('n' + s, [('h' + s, -1)])
        a.mac('u' + s, [('a' + s, 1), ('b' + s, 'KB'), ('a' + s, 'KT'), ('n' + s, 'KT')])
    # (the filter of the menu: y goes KL of its way to u)
    for s in 'LR':
        a.mac('w' + s, [('u' + s, 1), ('y' + s, -1)])
        a.mac('y' + s, [('y' + s, 1), ('w' + s, 'KL')])
    for s, o, out in (('L', 'R', 'ol'), ('R', 'L', 'oR')):
        a.mac('f' + s, [('y' + s, 'WA'), ('y' + o, 'WB')])
        a.mac('o' + s, [('f' + s, 'LG')], out=out)
    w = a.words()
    print('%s: %d instructions' % ('even' if even else 'odd', len(w)))
    assert len(w) <= 252
    return w + [0] * (256 - len(w))

if __name__ == '__main__':
    rom = program(True) + program(False)
    print('%d registers, %d of 8192 places' % (len(regs), n)); assert len(regs) <= 64
    p = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'next', 'fx.hex')
    open(p, 'w', newline='\n').write(''.join('%014X\n' % v for v in rom))
