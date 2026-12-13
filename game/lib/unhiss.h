// NEXTDOSVAULT: the hiss of the games' recorded effects (8 bits a sample)
// GPL-2.0 or later
//
// A recording of 8 bits has a hiss of about a step at its best, and those of the
// nineties more.  It can't be heard under what is loud and bright, only under what
// is dull or dies away: there the highs are nothing but hiss, and are taken off.
// How much of them there is, the bends between neighbouring samples tell.
#ifndef UNHISS_H
#define UNHISS_H
typedef struct { int a, b, y, k; } unhiss_t;     // two samples before, the filter: where it is, how open (of 4096)

// x: n samples, in 1/64 of a step of 8 bits.  hiss: the bends, in the same, that
// are taken for hiss alone (128 = 2 steps); three times that, and nothing is done
static inline void unhiss(int *x, int n, volatile unhiss_t *v, int hiss)
{
    int a = v->a, b = v->b, y = v->y, k = v->k, bends = 0, to, dk;
    if (n < 8) return;
    for (int i = 0; i < n; i++)
    {
        int c = x[i], d = c - 2 * b + a;
        bends += d < 0 ? -d : d;
        a = b; b = c;
    }
    v->a = a; v->b = b;
    bends /= n;
    to = bends >= 3 * hiss ? 4096 : bends <= hiss ? 900 : 900 + (bends - hiss) * 3196 / (2 * hiss);
    if (to > k) k = to;                         // (at once: the start of a sound is bright)
    dk = (to - k) / n;
    if (k >= 4096 && !dk) y = b;
    else for (int i = 0; i < n; i++) { y += ((x[i] - y) * (k >> 2)) >> 10; x[i] = y; k += dk; }
    v->y = y;
    v->k = to;
}
static inline void unhiss_start(volatile unhiss_t *v) { v->a = v->b = v->y = 0; v->k = 4096; }
#endif
