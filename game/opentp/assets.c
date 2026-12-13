// NEXT: -O3
#include "assets.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint8_t *otp_load_file(const char *dir, const char *name, size_t *len)
{
    char path[256];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "otp: cannot open %s\n", path); return NULL; }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *buf = malloc(n > 0 ? (size_t)n : 1);
    if (buf && fread(buf, 1, (size_t)n, f) != (size_t)n) { free(buf); buf = NULL; }
    fclose(f);
    if (len) *len = (size_t)n;
    return buf;
}

int pal_load(Palette *p, const char *dir, const char *name)
{
    size_t n;
    uint8_t *d = otp_load_file(dir, name, &n);
    if (!d || n < 768) { free(d); return -1; }
    for (int i = 0; i < 768; i++) {
        int v = d[i] & 63;
        p->rgb[i] = (uint8_t)((v << 2) | (v >> 4)); /* 6 bits -> 8 bits */
    }
    free(d);
    return 0;
}

int pal_nearest(const Palette *p, int r, int g, int b)
{
    int best = 0, bd = 1 << 30;
    for (int i = 0; i < 256; i++) {
        int dr = p->rgb[i*3] - r, dg = p->rgb[i*3+1] - g, db = p->rgb[i*3+2] - b;
        int d = dr*dr + dg*dg + db*db;
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}

int spr_load(SpriteSet *s, const char *dir, const char *tab, const char *dat)
{
    size_t tl;
    uint8_t *t = otp_load_file(dir, tab, &tl);
    if (!t) return -1;
    s->dat = otp_load_file(dir, dat, &s->datlen);
    if (!s->dat) { free(t); return -1; }
    s->count = (int)(tl / 6);
    s->e = calloc((size_t)s->count, sizeof *s->e);
    for (int i = 0; i < s->count; i++) {
        const uint8_t *q = t + i * 6;
        s->e[i].off = (uint32_t)q[0] | (uint32_t)q[1] << 8 | (uint32_t)q[2] << 16 | (uint32_t)q[3] << 24;
        s->e[i].w = q[4];
        s->e[i].h = q[5];
        if (s->e[i].off >= s->datlen) s->e[i].w = s->e[i].h = 0;
    }
    free(t);
    return 0;
}

void spr_free(SpriteSet *s)
{
    free(s->e); free(s->dat);
    memset(s, 0, sizeof *s);
}

/* Format RLE des sprites Bullfrog (Theme Park) :
     0x00        -> fin de ligne
     0x80..0xFF  -> sauter (256 - n) pixels transparents
     0x01..0x7F  -> n pixels littéraux suivent */
void spr_draw(Surface8 *dst, const SpriteSet *s, int idx, int x0, int y0)
{
    spr_draw_ex(dst, s, idx, x0, y0, 0);
}

/* NEXT, the picture is one 320-dot-wide buffer, so a row is always PITCH away from
   the one before, whatever part of it dst covers */
#define PITCH 320
void spr_draw_ex(Surface8 *dst, const SpriteSet *s, int idx, int x0, int y0, int flip)
{
    if (idx < 0 || idx >= s->count) return;
    const SpriteEntry e = s->e[idx];
    if (!e.w || !e.h || x0 >= dst->w || y0 >= dst->h || x0 + e.w <= 0 || y0 + e.h <= 0) return;
    const uint8_t *p = s->dat + e.off, *end = s->dat + s->datlen;
    const int inside = x0 >= 0 && x0 + e.w <= dst->w, dw = dst->w;
    int last = dst->h - y0; if (last > e.h) last = e.h;
    int y = 0;
    uint8_t *row = dst->px + y0 * PITCH;
    for (; y < last && p < end; y++, row += PITCH) {
        int x = 0, show = y0 + y >= 0;
        for (;;) {
            unsigned b = *p++;
            if (!b) break;
            if (b & 0x80) { x += 256 - b; b = *p++; }
            if (show) {
                if (!flip) {
                    const uint8_t *q = p; unsigned n = b; int sx = x0 + x;
                    if (!inside) {
                        if (sx < 0) { unsigned k = (unsigned)-sx; if (k >= n) n = 0; else { n -= k; q += k; sx = 0; } }
                        if (n && sx + (int)n > dw) n = sx >= dw ? 0 : (unsigned)(dw - sx);
                    }
                    uint8_t *d = row + sx;
                    for (; n >= 4; n -= 4, d += 4, q += 4) { d[0] = q[0]; d[1] = q[1]; d[2] = q[2]; d[3] = q[3]; }
                    while (n--) *d++ = *q++;
                } else {
                    int sx = x0 + e.w - 1 - x;
                    for (unsigned i = 0; i < b; i++, sx--) if ((unsigned)sx < (unsigned)dw) row[sx] = p[i];
                }
            }
            x += b; p += b;
        }
    }
}

void spr_draw_color(Surface8 *dst, const SpriteSet *s, int idx, int x0, int y0, uint8_t color)
{
    if (idx < 0 || idx >= s->count) return;
    SpriteEntry e = s->e[idx];
    if (!e.w || !e.h) return;
    const uint8_t *p = s->dat + e.off, *end = s->dat + s->datlen;
    int x = 0, y = 0;
    while (y < e.h && p < end) {
        uint8_t b = *p++;
        if (b == 0) { x = 0; y++; continue; }
        if (b & 0x80) { x += 256 - b; if (p >= end) break; b = *p++; }
        int sy = y0 + y;
        for (int i = 0; i < b && p < end; i++, x++, p++)
            if (sy >= 0 && sy < dst->h && x0 + x >= 0 && x0 + x < dst->w) dst->px[sy * PITCH + x0 + x] = color;
    }
}

void surf_pset(Surface8 *s, int x, int y, uint8_t c)
{
    if (x >= 0 && y >= 0 && x < s->w && y < s->h) s->px[y * PITCH + x] = c;
}

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }

int anim_load(AnimSet *a, const char *dir, const char *sta, const char *fra, const char *ele)
{
    size_t ns, nf, ne;
    uint8_t *s = otp_load_file(dir, sta, &ns), *f = otp_load_file(dir, fra, &nf), *e = otp_load_file(dir, ele, &ne);
    if (!s || !f || !e) { free(s); free(f); free(e); return -1; }
    a->nstart = (int)(ns / 2); a->nfra = (int)(nf / 8); a->nele = (int)(ne / 10);
    a->start = malloc(sizeof *a->start * a->nstart);
    a->fra = malloc(sizeof *a->fra * a->nfra);
    a->ele = malloc(sizeof *a->ele * a->nele);
    for (int i = 0; i < a->nstart; i++) a->start[i] = rd16(s + i*2);
    for (int i = 0; i < a->nfra; i++) {
        const uint8_t *q = f + i*8;
        a->fra[i] = (AnimFrame){ rd16(q), q[2], q[3], rd16(q+4), rd16(q+6) };
    }
    for (int i = 0; i < a->nele; i++) {
        const uint8_t *q = e + i*10;
        a->ele[i] = (AnimElem){ rd16(q), (int16_t)rd16(q+2), (int16_t)rd16(q+4), rd16(q+6), rd16(q+8) };
    }
    /* Les fichiers sont en coordonnées SVGA (case 48×32). En mode 320×200 (0xDE5F6 = 8, case 24×16,
       celui des sprites MSPR-0 et MBLK-0), le jeu divise par 2 les x, y des éléments (MELE +2, +4)
       et la largeur, la hauteur des frames (MFRA +2, +3) au chargement. */
    for (int i = 0; i < a->nele; i++) { a->ele[i].x = (int16_t)(a->ele[i].x / 2); a->ele[i].y = (int16_t)(a->ele[i].y / 2); }
    for (int i = 0; i < a->nfra; i++) { a->fra[i].w = (uint8_t)(a->fra[i].w / 2); a->fra[i].h = (uint8_t)(a->fra[i].h / 2); }
    free(s); free(f); free(e);
    return 0;
}

void anim_free(AnimSet *a)
{
    free(a->start); free(a->fra); free(a->ele);
    memset(a, 0, sizeof *a);
}

int anim_first(const AnimSet *a, int anim)
{
    return (anim >= 0 && anim < a->nstart) ? a->start[anim] : 0;
}

int anim_next(const AnimSet *a, int frame)
{
    return (frame >= 0 && frame < a->nfra) ? a->fra[frame].next : 0;
}

int anim_tiny_dx, anim_tiny_dy;   /* 0xD667C = 8 : 0x209B5 → 0x67182(taille / 0xD6640, taille / 0xD6642) */
void anim_draw(Surface8 *dst, const SpriteSet *s, const AnimSet *a, int frame, int x, int y)
{
    if (frame <= 0 || frame >= a->nfra) return;
    if (anim_tiny_dx > 0 && anim_tiny_dy > 0) {
        int dx = anim_tiny_dx, dy = anim_tiny_dy, w = a->fra[frame].w / dx, h = a->fra[frame].h / dy;
        anim_tiny_dx = anim_tiny_dy = 0;
        if (w > 0 && h > 0) anim_draw_scaled(dst, s, a, frame, x, y, w, h);   /* 0x67182 : rien si une taille vaut 0 */
        anim_tiny_dx = dx; anim_tiny_dy = dy;
        return;
    }
    int e = a->fra[frame].elem, guard = 0;
    while (e > 0 && e < a->nele && guard++ < 256) {
        const AnimElem *el = &a->ele[e];
        spr_draw_ex(dst, s, el->tab_off / 6, x + el->x, y + el->y, el->flags & 1);
        e = el->next;
    }
}

/* 0x67182 / 0x66DFA : image dessinée agrandie à (W, H) ; chaque élément est placé et étiré dans le rapport
   (taille de l'image << 8) / (W ou H), au plus proche voisin. */
/* NEXT, one row of the sprite at a time, no big buffers */
void spr_draw_scaled(Surface8 *dst, const SpriteSet *s, int idx, int x0, int y0, int dw, int dh, int flip)
{
    if (idx < 0 || idx >= s->count || dw <= 0 || dh <= 0) return;
    SpriteEntry e = s->e[idx];
    if (!e.w || !e.h) return;
    uint8_t buf[256], msk[256];
    const uint8_t *p = s->dat + e.off, *end = s->dat + s->datlen;
    const int fx = (e.w << 16) / dw;
    for (int y = 0, j = 0; y < e.h && j < dh && p < end; y++) {
        int x = 0, want = j * e.h / dh == y;
        if (want) memset(msk, 0, e.w);
        while (p < end) {
            unsigned b = *p++;
            if (!b) break;
            if (b & 0x80) { x += 256 - b; if (p >= end) break; b = *p++; }
            if (want) for (unsigned i = 0; i < b; i++) if (x + (int)i < e.w) { buf[x + i] = p[i]; msk[x + i] = 1; }
            x += b; p += b;
        }
        for (; want && j < dh && j * e.h / dh == y; j++) {
            int ty = y0 + j;
            if (ty < 0 || ty >= dst->h) continue;
            uint8_t *row = dst->px + ty * PITCH;
            for (int i = 0, sx16 = 0; i < dw; i++, sx16 += fx) {
                int sx = sx16 >> 16, tx = x0 + i;
                if (flip) sx = e.w - 1 - sx;
                if (tx >= 0 && tx < dst->w && sx >= 0 && msk[sx]) row[tx] = buf[sx];
            }
        }
    }
}

void anim_draw_scaled(Surface8 *dst, const SpriteSet *s, const AnimSet *a, int frame, int x, int y, int w, int h)
{
    if (frame <= 0 || frame >= a->nfra || w <= 0 || h <= 0) return;
    int fw = a->fra[frame].w, fh = a->fra[frame].h;
    if (!fw || !fh) { anim_draw(dst, s, a, frame, x, y); return; }
    int kx = (fw << 8) / w, ky = (fh << 8) / h, e = a->fra[frame].elem, guard = 0;
    if (kx <= 0) kx = 1;
    if (ky <= 0) ky = 1;
    while (e > 0 && e < a->nele && guard++ < 256) {
        const AnimElem *el = &a->ele[e];
        int idx = el->tab_off / 6;
        if (idx >= 0 && idx < s->count)
            spr_draw_scaled(dst, s, idx, x + (el->x << 8) / kx, y + (el->y << 8) / ky,
                            (s->e[idx].w << 8) / kx, (s->e[idx].h << 8) / ky, el->flags & 1);
        e = el->next;
    }
}

/* 0x1D87A état 0x24 → 0x66DFA : seulement le premier élément de l'image, agrandi dans le rapport (w, h) / taille */
void anim_draw_scaled1(Surface8 *dst, const SpriteSet *s, const AnimSet *a, int frame, int x, int y, int w, int h)
{
    if (frame <= 0 || frame >= a->nfra || w <= 0 || h <= 0) return;
    int fw = a->fra[frame].w, fh = a->fra[frame].h, e = a->fra[frame].elem;
    if (!fw || !fh || e <= 0 || e >= a->nele) return;
    int kx = (fw << 8) / w, ky = (fh << 8) / h;
    if (kx <= 0) kx = 1;
    if (ky <= 0) ky = 1;
    const AnimElem *el = &a->ele[e];
    int idx = el->tab_off / 6;
    if (idx >= 0 && idx < s->count)
        spr_draw_scaled(dst, s, idx, x + (el->x << 8) / kx, y + (el->y << 8) / ky, (s->e[idx].w << 8) / kx, (s->e[idx].h << 8) / ky, el->flags & 1);
}

void surf_fill(Surface8 *s, uint8_t c) { for (int y = 0; y < s->h; y++) memset(s->px + y * PITCH, c, (size_t)s->w); }

int raw_load(Surface8 *s, const char *dir, const char *name)
{
    size_t n;
    uint8_t *d = otp_load_file(dir, name, &n);
    if (!d || n < 64000) { free(d); return -1; }
    s->w = 320; s->h = 200; s->px = d;
    return 0;
}

