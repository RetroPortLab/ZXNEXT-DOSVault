// NEXTDOSVAULT: the packed recordings of next/wavetable.v, made as a song's
// instruments are read.  Each 32-bit word stands for a few samples: [31:28] how
// far its numbers are moved up, [27:25] one of eight guesses from the two
// samples before, and under that the differences from the guess, the first
// lowest: 4 of 6 bits, 5 of 5 or 6 of 4.
// GPL-2.0 or later
#ifndef PACK_H
#define PACK_H
enum { PACK_16, PACK_6, PACK_5, PACK_4, PACK_FORMS };
static const unsigned char pack_bits[PACK_FORMS] = { 16, 6, 5, 4 }, pack_count[PACK_FORMS] = { 2, 4, 5, 6 };
static const short pack_c[8][2] = { { 0, 0 }, { 60, 0 }, { 115, -52 }, { 98, -55 }, { 122, -60 }, { 127, -64 }, { 80, -24 }, { 106, -44 } };

// in: the samples, of which n count (the rest of the word's are in[n-1] again);
// h: the two samples before as they will be decoded (h[0] the newest)
static inline unsigned int pack_word(const short *in, int n, int form, int *h)
{
    int bits = pack_bits[form], count = pack_count[form], top = (1 << (bits - 1)) - 1;
    int best = 1 << 30, f = 0, sh = 0, a = h[0], b = h[1], s[8];
    unsigned int w;
    for (int i = 0; i < count; i++) s[i] = in[i < n ? i : n - 1];
    for (int k = 0; k < 8; k++)
    {
        int c1 = pack_c[k][0], c2 = pack_c[k][1], p1 = a, p2 = b, most = 0;
        for (int i = 0; i < count; i++)
        {
            int d = s[i] - ((p1 * c1 + p2 * c2) >> 6);
            p2 = p1; p1 = s[i];
            d ^= d >> 31;
            if (d > most) most = d;
        }
        if (most < best) { best = most; f = k; }
    }
    while (best >> sh > top) sh++;
    w = (unsigned int) sh << 28 | (unsigned int) f << 25;
    for (int i = 0; i < count; i++)
    {
        int g = (a * pack_c[f][0] + b * pack_c[f][1] + 32) >> 6, d = s[i] - g, v;
        d = sh ? (d + (1 << (sh - 1))) >> sh : d;
        d = d > top ? top : d < -top - 1 ? -top - 1 : d;
        w |= ((unsigned int) d & ((1u << bits) - 1)) << (i * bits);
        v = g + (d * (1 << sh));
        v = v > 32767 ? 32767 : v < -32768 ? -32768 : v;
        b = a; a = v;
    }
    h[0] = a; h[1] = b;
    return w;
}
static inline void unpack_word(unsigned int w, int form, int *h, short *out)
{
    int bits = pack_bits[form], sh = w >> 28, f = w >> 25 & 7;
    for (int i = 0; i < pack_count[form]; i++)
    {
        int d = (int) (w << (32 - bits - i * bits)) >> (32 - bits);
        int v = ((h[0] * pack_c[f][0] + h[1] * pack_c[f][1] + 32) >> 6) + d * (1 << sh);
        v = v > 32767 ? 32767 : v < -32768 ? -32768 : v;
        h[1] = h[0]; h[0] = v; *out++ = v;
    }
}
#endif
