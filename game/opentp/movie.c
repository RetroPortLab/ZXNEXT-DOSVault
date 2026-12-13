#include "movie.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned u16(const uint8_t *p) { return p[0] | p[1] << 8; }
static uint32_t u32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

/* NEXT, the film stays on the card, one piece of a picture is in memory at a time */
static int get(Movie *m, long at, uint32_t n)
{
    if (n > m->cap) {
        uint8_t *b = realloc(m->data, n + 16);
        if (!b) return -1;
        m->data = b; m->cap = n;
    }
    if (m->at != at && fseek(m->f, at, SEEK_SET)) return -1;
    m->at = at + (long)n;
    if (fread(m->data, 1, n, m->f) != n) { m->at = -1; return -1; }
    memset(m->data + n, 0, 16);
    return 0;
}

int movie_open(Movie *m, const char *dir, const char *name)
{
    memset(m, 0, sizeof *m);
    char path[256];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    m->f = fopen(path, "rb");
    if (!m->f) return -1;
    fseek(m->f, 0, SEEK_END); m->len = ftell(m->f); m->at = -1;
    if (get(m, 0, 12) || u16(m->data + 4) != 0xAF12) { movie_close(m); return -1; }
    m->nframes = (int)u16(m->data + 6);
    m->start = u32(m->data);
    m->pos = m->start;
    return 0;
}

void movie_rewind(Movie *m) { m->pos = m->start; m->frame = 0; }
void movie_close(Movie *m) { if (m->f) fclose(m->f); free(m->data); memset(m, 0, sizeof *m); }

static void ss2(Movie *m, const uint8_t *s, const uint8_t *end)         /* 7 */
{
    uint8_t *row = m->px, *lim = m->px + 64000;
    unsigned lines = u16(s); s += 2;
    while (lines-- && s + 2 <= end && row < lim) {
        unsigned op;
        for (;;) {
            op = u16(s); s += 2;
            if (!(op & 0x8000)) break;
            if (op & 0x4000) row += (long)(-(int16_t)op) * 320;
            else { if (row + 319 < lim) row[319] = (uint8_t)op; op = u16(s); s += 2; break; }
        }
        uint8_t *dd = row;
        for (unsigned k = 0; k < op && s + 2 <= end; k++) {
            dd += *s++;
            int8_t c = (int8_t)*s++;
            if (c > 0) { for (; c > 0; c--) { if (dd + 2 <= lim) { dd[0] = s[0]; dd[1] = s[1]; } dd += 2; s += 2; } }
            else if (c < 0) { for (; c < 0; c++) { if (dd + 2 <= lim) { dd[0] = s[0]; dd[1] = s[1]; } dd += 2; } s += 2; }
        }
        row += 320;
    }
}

static void lc(Movie *m, const uint8_t *s, const uint8_t *end)          /* 0x0C */
{
    unsigned y = u16(s), lines = u16(s + 2); s += 4;
    for (unsigned l = 0; l < lines && s < end && y < 200; l++, y++) {
        uint8_t *dd = m->px + y * 320, *lim = m->px + (y + 1) * 320;
        unsigned pk = *s++;
        while (pk-- && s < end) {
            dd += *s++;
            int8_t c = (int8_t)*s++;
            if (c > 0) { for (; c > 0; c--, s++) { if (dd < lim) *dd = *s; dd++; } }
            else if (c < 0) { uint8_t v = *s++; for (; c < 0; c++) { if (dd < lim) *dd = v; dd++; } }
        }
    }
}

static void brun(Movie *m, const uint8_t *s, const uint8_t *end)        /* 0x0F */
{
    for (int y = 0; y < 200 && s < end; y++) {
        uint8_t *dd = m->px + y * 320, *lim = dd + 320;
        s++;                                                /* nombre de paquets (ignoré) */
        while (dd < lim && s < end) {
            int8_t c = (int8_t)*s++;
            if (c > 0) { uint8_t v = *s++; for (; c > 0 && dd < lim; c--) *dd++ = v; }
            else if (c < 0) { for (; c < 0 && dd < lim; c++) *dd++ = *s++; }
        }
    }
}

static void pal(Movie *m, const uint8_t *s, const uint8_t *end)         /* 4 */
{
    unsigned pk = u16(s), idx = 0; s += 2;
    while (pk-- && s + 2 <= end) {
        idx += *s++;
        unsigned c = *s++; if (!c) c = 256;
        for (; c && idx < 256 && s + 3 <= end; c--, idx++, s += 3) memcpy(m->pal + idx * 3, s, 3);
    }
}

int movie_next(Movie *m)
{
    if (!m->f || m->frame >= m->nframes) return 0;
    while (m->pos + 16 <= m->len) {
        if (get(m, m->pos, 6)) return 0;
        uint32_t sz = u32(m->data); unsigned ty = u16(m->data + 4);
        if (ty == 0xAF12) { if (sz < 6) return 0; m->pos += sz; continue; }
        if (ty != 0xF1FA || get(m, m->pos + 6, 10)) return 0;
        unsigned n = u16(m->data);
        long q = m->pos + 16;
        for (unsigned k = 0; k < n && q + 6 <= m->len; k++) {
            if (get(m, q, 6)) return 0;
            uint32_t cs = u32(m->data); unsigned ct = u16(m->data + 4);
            if (cs < 6 || q + (long)cs > m->len || cs > 200000) return 0;
            if (ct == 7 || ct == 0x0C || ct == 0x0F || ct == 4 || ct == 0x10) {
                if (get(m, q + 6, cs - 6)) return 0;
                const uint8_t *b = m->data, *e = b + cs - 6;
                if (ct == 7) ss2(m, b, e);
                else if (ct == 0x0C) lc(m, b, e);
                else if (ct == 0x0F) brun(m, b, e);
                else if (ct == 4) pal(m, b, e);
                else if (cs - 6 >= 64000) memcpy(m->px, b, 64000);
            }
            q += cs;
        }
        m->pos = q;                                         /* 0x60E30: the size of the picture is not used */
        m->frame++;
        return 1;
    }
    return 0;
}
