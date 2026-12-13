// "Build Engine & Tools" Copyright (c) 1993-1997 Ken Silverman
// Ken Silverman's official web site: "http://www.advsys.net/ken"
// See the included license file "BUILDLIC.TXT" for license info.
// This file has been modified from Ken Silverman's original release
// NEXTDOSVAULT: the drawing loops written anew (12/2026) after the ones of
// Chocolate Duke3D, for a CPU with 32 registers, no FPU and a short cache.

#include "platform.h"
#include "build.h"
#include "draw.h"

int32_t pixelsAllowed;
uint8_t *transluc = NULL;
static int transrev = 0;

extern int32_t asm1, asm4;
extern intptr_t asm2, asm3;

static int32_t bytesperline;            // from a pixel to the one below
void setBytesPerLine(int32_t n) { bytesperline = n; }
void settrans(int32_t type) { transrev = type; }

// what shows of colour c in front of colour d
#define MIX(c, d) (tr[rev ? (c) << 8 | (d) : (d) << 8 | (c)])

// ------------------------------------------------------------ floors and ceilings
static int hl_bits, hl_shift;
static uint8_t *hl_tex;
void sethlinesizes(int32_t xbits, int32_t ybits, uint8_t *tex)
{
    hl_shift = (256 - xbits) & 31;
    hl_bits = ybits & 31;
    hl_tex = tex;
}

// n + 1 pixels, from dest to the left
void hlineasm4(int32_t n, int32_t shade, uint32_t v, uint32_t u, uint8_t *dest)
{
    const uint8_t *tex = hl_tex, *pal = globalpalwritten + (shade & ~255);
    uint32_t du = asm1, dv = asm2;
    int s = hl_shift, b = hl_bits, r = (32 - b) & 31;
    uint8_t *end = dest - n - 1;
    if (n < 0) return;
    do {
        uint32_t c = tex[(u >> s) << b | v >> r];
        u -= du;
        v -= dv;
        *dest-- = pal[c];
    } while (dest != end);
}

static int ml_s, ml_b;
void msethlineshift(int32_t xbits, int32_t ybits) { ml_s = (256 - xbits) & 31; ml_b = ybits & 31; }

// to the right, with holes
void mhline(uint8_t *tex, int32_t u_, int32_t n, int32_t i4, int32_t v_, uint8_t *dest)
{
    const uint8_t *pal = (uint8_t *) asm3;
    uint32_t u = u_, v = v_, du = asm1, dv = asm2;
    int s = ml_s, b = ml_b, r = (32 - b) & 31;
    for (n >>= 16; n >= 0; n--, dest++) {
        uint32_t c = tex[(u >> s) << b | v >> r];
        if (c != 255) *dest = pal[c];
        u += du;
        v += dv;
    }
}

static int tl_s, tl_b;
void tsethlineshift(int32_t xbits, int32_t ybits) { tl_s = (256 - xbits) & 31; tl_b = ybits & 31; }

void thline(uint8_t *tex, int32_t u_, int32_t n, int32_t i4, int32_t v_, uint8_t *dest)
{
    const uint8_t *pal = (uint8_t *) asm3, *tr = transluc;
    uint32_t u = u_, v = v_, du = asm1, dv = asm2;
    int s = tl_s, b = tl_b, r = (32 - b) & 31, rev = transrev;
    for (n >>= 16; n >= 0; n--, dest++) {
        uint32_t c = tex[(u >> s) << b | v >> r];
        if (c != 255) { c = pal[c]; *dest = MIX(c, *dest); }
        u += du;
        v += dv;
    }
}

// ------------------------------------------------------------ sloped floors and ceilings
extern int32_t reciptable[2048];
extern int32_t globalx3, globaly3;
static const uint8_t *sl_tex;
static int32_t sl_step, sl_mask, sl_u, sl_v;
void setupslopevlin(int32_t bits, intptr_t tex, int32_t step)
{
    int x = bits & 31, y = bits >> 8 & 31;
    sl_tex = (const uint8_t *) tex;
    sl_step = step;
    sl_mask = ((1 << x) - 1) << y;
    sl_v = 32 - y;
    sl_u = (sl_v - x) & 31;
}

// 8 times 1 / a (krecipasm in engine.c)
static inline int32_t recip8(int32_t a)
{
    uint32_t n = a < 0 ? -(uint32_t) a : a;
    if (!n) return reciptable[0] >> 2;
    int z = __builtin_clz(n), e = 31 - z;
    int32_t r = reciptable[(n << z) << 1 >> 21] >> ((e - 3) & 31);
    return r ^ (a >> 31);
}

// n pixels, from dest upwards; each has its own shade.  The place in the
// picture is worked out anew every 8 pixels.
void slopevlin(intptr_t dest_, uint32_t r, int32_t shades, int32_t n, int32_t u0, int32_t v0)
{
    uint8_t *dest = (uint8_t *) dest_;
    const uint8_t *tex = sl_tex;
    uint8_t **shade = (uint8_t **) shades;
    int32_t a = asm3 + asm1, da = asm1, gx = globalx3, gy = globaly3, step = sl_step, mask = sl_mask;
    uint32_t u = u0 + gx * (r << 3), v = v0 + gy * (r << 3);
    int su = sl_u, sv = sl_v;
    r <<= 0;
    int32_t last = r;
    while (n > 0) {
        int32_t next = recip8(a), d = next - last;
        uint32_t du = gx * d, dv = gy * d;
        int k = n < 8 ? n : 8;
        last = next;
        a += da;
        n -= k;
        do {
            uint32_t c = tex[(u >> su & mask) + (v >> sv)];
            u += du;
            v += dv;
            *dest = (*shade--)[c];
            dest += step;
        } while (--k);
    }
}

// ------------------------------------------------------------ walls
static int vl_shift, mv_shift;
void setupvlineasm(int32_t s) { vl_shift = s & 31; }
void setupmvlineasm(int32_t s) { mv_shift = s & 31; }

// n + 1 pixels down
int32_t vlineasm1(int32_t dv, uint8_t *pal, int32_t n, int32_t v_, uint8_t *tex, uint8_t *dest)
{
    uint32_t v = v_;
    int s = vl_shift, step = bytesperline;
    for (; n >= 0; n--) {
        *dest = pal[tex[v >> s]];
        v += dv;
        dest += step;
    }
    return v;
}
int32_t prevlineasm1(int32_t dv, uint8_t *pal, int32_t n, int32_t v, uint8_t *tex, uint8_t *dest)
{
    return vlineasm1(dv, pal, n, v, tex, dest);
}

int32_t mvlineasm1(int32_t dv, uint8_t *pal, int32_t n, int32_t v_, uint8_t *tex, uint8_t *dest)
{
    uint32_t v = v_;
    int s = mv_shift, step = bytesperline;
    for (; n >= 0; n--) {
        uint32_t c = tex[v >> s];
        if (c != 255) *dest = pal[c];
        v += dv;
        dest += step;
    }
    return v;
}

int32_t tvlineasm1(int32_t dv, uint8_t *pal, int32_t n, int32_t v_, uint8_t *tex, uint8_t *dest)
{
    const uint8_t *tr = transluc;
    uint32_t v = v_;
    int s = globalshiftval & 31, step = bytesperline, rev = transrev;
    for (; n >= 0; n--) {
        uint32_t c = tex[v >> s];
        if (c != 255) { c = pal[c]; *dest = MIX(c, *dest); }
        v += dv;
        dest += step;
    }
    return v;
}

static uint8_t *tv_pal0, *tv_pal1;
void setuptvlineasm2(int32_t s, int32_t pal0, int32_t pal1) { tv_pal0 = (uint8_t *) pal0; tv_pal1 = (uint8_t *) pal1; }
// two columns; asm1 and asm2 become where they got to in their pictures
void tvlineasm2(uint32_t v1, uint32_t dv0, uintptr_t tex0, uintptr_t tex1, uint32_t v0, uintptr_t dest)
{
    int rows = (int32_t) (asm2 - 1 - dest) / bytesperline;
    int32_t dv1 = asm1;
    asm1 = tvlineasm1(dv0, tv_pal0, rows, v0, (uint8_t *) tex0, (uint8_t *) dest);
    asm2 = tvlineasm1(dv1, tv_pal1, rows, v1, (uint8_t *) tex1, (uint8_t *) dest + 1);
}

// 4 columns side by side
void vlineasm4(int32_t rows, intptr_t dest_)
{
    uint8_t *dest = (uint8_t *) dest_;
    const uint8_t *t0 = (uint8_t *) bufplce[0], *t1 = (uint8_t *) bufplce[1], *t2 = (uint8_t *) bufplce[2], *t3 = (uint8_t *) bufplce[3];
    uint32_t v0 = vplce[0], v1 = vplce[1], v2 = vplce[2], v3 = vplce[3];
    uint32_t d0 = vince[0], d1 = vince[1], d2 = vince[2], d3 = vince[3];
    int s = vl_shift, step = bytesperline;
    uint8_t *end = dest + rows * step;
    if (rows <= 0) return;
    if (palookupoffse[0] == palookupoffse[3] && palookupoffse[1] == palookupoffse[2] && palookupoffse[0] == palookupoffse[1]) {
        const uint8_t *pal = palookupoffse[0];
        if (!(dest_ & 3)) do {
            uint32_t a = t0[v0 >> s], b = t1[v1 >> s], c = t2[v2 >> s], d = t3[v3 >> s];
            v0 += d0; v1 += d1; v2 += d2; v3 += d3;
            a = pal[a]; b = pal[b]; c = pal[c]; d = pal[d];
            *(uint32_t *) dest = a | b << 8 | c << 16 | d << 24;
            dest += step;
        } while (dest != end);
        else do {
            uint32_t a = t0[v0 >> s], b = t1[v1 >> s], c = t2[v2 >> s], d = t3[v3 >> s];
            v0 += d0; v1 += d1; v2 += d2; v3 += d3;
            a = pal[a]; b = pal[b]; c = pal[c]; d = pal[d];
            dest[0] = a; dest[1] = b; dest[2] = c; dest[3] = d;
            dest += step;
        } while (dest != end);
    } else {
        const uint8_t *p0 = palookupoffse[0], *p1 = palookupoffse[1], *p2 = palookupoffse[2], *p3 = palookupoffse[3];
        do {
            uint32_t a = t0[v0 >> s], b = t1[v1 >> s], c = t2[v2 >> s], d = t3[v3 >> s];
            v0 += d0; v1 += d1; v2 += d2; v3 += d3;
            dest[0] = p0[a]; dest[1] = p1[b]; dest[2] = p2[c]; dest[3] = p3[d];
            dest += step;
        } while (dest != end);
    }
    vplce[0] = v0; vplce[1] = v1; vplce[2] = v2; vplce[3] = v3;
}

// the same with holes: a column after the other, for the pictures' sake
void mvlineasm4(int32_t rows, intptr_t dest)
{
    for (int i = 0; i < 4; i++)
        vplce[i] = mvlineasm1(vince[i], palookupoffse[i], rows - 1, vplce[i], (uint8_t *) bufplce[i], (uint8_t *) dest + i);
}

// ------------------------------------------------------------ turned pictures
// A line of the screen goes through the picture at any angle: du and dv are
// the 16 bits behind the point, whole is the step in front of it, and a
// carry out of u's adds a column (tall).
static uint32_t rh_du, rh_dv, rh_whole, rh_tall;
static uint8_t *rh_pal;
void setuprhlineasm4(int32_t du, int32_t dv, int32_t whole, int32_t pal, int32_t tall, int32_t i6)
{
    rh_du = du; rh_dv = dv; rh_whole = whole; rh_pal = (uint8_t *) pal; rh_tall = tall;
}
void rhlineasm4(int32_t n, uint8_t *tex, int32_t i3, uint32_t u, uint32_t v, int32_t dest)
{
    uint32_t du = rh_du, dv = rh_dv, whole = rh_whole, tall = rh_tall;
    const uint8_t *pal = rh_pal;
    uint8_t *d = (uint8_t *) dest - 1, *end = d - n;
    if (n <= 0) return;
    do {
        *d-- = pal[*tex];
        tex -= whole + (u < du ? tall : 0) + (v < dv);
        u -= du;
        v -= dv;
    } while (d != end);
}

static uint32_t rm_du, rm_dv, rm_whole, rm_tall;
static uint8_t *rm_pal;
void setuprmhlineasm4(int32_t du, int32_t dv, int32_t whole, int32_t pal, int32_t tall, int32_t i6)
{
    rm_du = du; rm_dv = dv; rm_whole = whole; rm_pal = (uint8_t *) pal; rm_tall = tall;
}
void rmhlineasm4(int32_t n, intptr_t tex_, int32_t i3, int32_t u_, int32_t v_, int32_t dest)
{
    const uint8_t *tex = (uint8_t *) tex_, *pal = rm_pal;
    uint32_t u = u_, v = v_, du = rm_du, dv = rm_dv, whole = rm_whole, tall = rm_tall;
    uint8_t *d = (uint8_t *) dest - 1, *end = d - n;
    if (n <= 0) return;
    do {
        uint32_t c = *tex;
        if (c != 255) *d = pal[c];
        d--;
        tex -= whole + (u < du ? tall : 0) + (v < dv);
        u -= du;
        v -= dv;
    } while (d != end);
}

// the same down a column (n is one more than there are pixels)
static uint32_t sv_du, sv_dv, sv_whole, sv_tall;
static uint8_t *sv_pal;
static void sv_setup(uint8_t *pal, int32_t whole, int32_t du, int32_t tall, int32_t yv)
{
    sv_pal = pal; sv_du = du; sv_tall = tall; sv_dv = (uint32_t) yv << 16; sv_whole = whole + (yv >> 16);
}
void setupspritevline(int32_t pal, int32_t whole, int32_t du, int32_t tall, int32_t yv, int32_t i6) { sv_setup((uint8_t *) pal, whole, du, tall, yv); }
void msetupspritevline(int32_t pal, int32_t whole, int32_t du, int32_t tall, int32_t yv, int32_t i6) { sv_setup((uint8_t *) pal, whole, du, tall, yv); }
void tsetupspritevline(uint8_t *pal, int32_t whole, int32_t du, int32_t tall, int32_t yv) { sv_setup(pal, whole, du, tall, yv); }

#define SV_LOOP(DRAW) \
    const uint8_t *pal = sv_pal; \
    uint32_t v = v_, u = u_, du = sv_du, dv = sv_dv, whole = sv_whole, tall = sv_tall; \
    int step = bytesperline; \
    while (--n > 0) { \
        uint32_t c = *tex; \
        DRAW \
        dest += step; \
        u += du; \
        v += dv; \
        tex += whole + (u < du ? tall : 0) + (v < dv); \
    }
void spritevline(int32_t i1, uint32_t v_, int32_t n, uint32_t u_, uint8_t *tex, uint8_t *dest)
{
    SV_LOOP(*dest = pal[c];)
}
void mspritevline(int32_t i1, int32_t v_, int32_t n, int32_t u_, uint8_t *tex, uint8_t *dest)
{
    SV_LOOP(if (c != 255) *dest = pal[c];)
}
void DrawSpriteVerticalLine(int32_t v_, int32_t n, uint32_t u_, uint8_t *tex, uint8_t *dest)
{
    const uint8_t *tr = transluc;
    int rev = transrev;
    SV_LOOP(if (c != 255) { c = pal[c]; *dest = MIX(c, *dest); })
}