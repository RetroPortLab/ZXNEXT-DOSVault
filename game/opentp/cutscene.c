#include "cutscene.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t *slurp(const char *dir, const char *name, long *len)
{
    char path[256];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc((size_t)n + 16);
    if (b && fread(b, 1, (size_t)n, f) != (size_t)n) { free(b); b = NULL; }
    fclose(f);
    if (b) { memset(b + n, 0, 16); if (len) *len = n; }
    return b;
}

static unsigned u16(const uint8_t *p) { return p[0] | p[1] << 8; }
static uint32_t u32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

void cutscene_free(Cutscene *c) { free(c->dat); free(c->anm); memset(c, 0, sizeof *c); }

int cutscene_load(Cutscene *c, const char *dir, const char *dat, const char *pal, const char *anm)
{
    memset(c, 0, sizeof *c);
    long dl = 0, pl = 0;
    c->dat = slurp(dir, dat, &dl);
    c->anm = slurp(dir, anm, &c->anm_len);
    uint8_t *p = slurp(dir, pal, &pl);
    if (!c->dat || !c->anm || !p || pl < 768 || dl < 9 || u32(c->dat) != 0x414E494Du || c->anm_len < 6) {
        free(p); cutscene_free(c); return -1;
    }
    memcpy(c->pal, p, 768); free(p);
    long o = 9; while (o < dl && c->dat[o]) o++;          /* 0x5BD48 : après « MINA », la taille et le nom */
    o++;
    if (dl - o < 320 * 200) { cutscene_free(c); return -1; }
    c->px = c->dat + o;
    c->nframes = (int)u16(c->anm); c->w = 320; c->h = 200;   /* 0x81EAC(0x140, 0) */
    c->pos = 6; c->cur = 1;
    return 0;
}

/* 0x8203D : delta par mots (FLC type 7) */
static void ss2(Cutscene *c, const uint8_t *s, const uint8_t *end)
{
    int w = c->w;
    uint8_t *row = c->px, *lim = c->px + 320 * 200;
    unsigned lines = u16(s); s += 2;
    while (lines-- && s + 2 <= end) {
        unsigned op;
        for (;;) {                                       /* mots de contrôle : saut de lignes / dernier octet */
            op = u16(s); s += 2;
            if (!(op & 0x8000)) break;
            if (op & 0x4000) row += (long)(-(int16_t)op) * w;
            else { if (row + w - 1 < lim) row[w - 1] = (uint8_t)op; op = u16(s); s += 2; break; }   /* cas impair : jamais rencontré dans les fichiers (largeur 320, paire) */
        }
        uint8_t *d = row;
        for (unsigned k = 0; k < op && s + 2 <= end; k++) {
            d += *s++;
            int8_t n = (int8_t)*s++;
            if (n > 0) { for (; n > 0; n--) { if (d + 2 <= lim) { d[0] = s[0]; d[1] = s[1]; } d += 2; s += 2; } }
            else if (n < 0) { for (; n < 0; n++) { if (d + 2 <= lim) { d[0] = s[0]; d[1] = s[1]; } d += 2; } s += 2; }
        }
        row += w;
        if (row >= lim) break;
    }
}

/* 0x81EC9 : une trame ; 0x5C6F4 : on rejoue depuis le début après la dernière */
int cutscene_next(Cutscene *c)
{
    if (!c->anm || c->cur > c->nframes) return 0;
    while (c->pos + 6 <= c->anm_len) {
        const uint8_t *f = c->anm + c->pos;
        uint32_t sz = u32(f); unsigned ty = u16(f + 4);
        if (sz < 6 || c->pos + (long)sz > c->anm_len) return 0;
        c->pos += sz;
        if (ty == 0xAF12) { c->w = (int)u16(f + 8) ? (int)u16(f + 8) : 320; continue; }   /* 0x82002 */
        if (ty != 0xF1FA) return 0;
        unsigned n = u16(f + 6);
        const uint8_t *q = f + 16, *end = f + sz;
        for (unsigned k = 0; k < n && q + 6 <= end; k++) {
            uint32_t cs = u32(q); unsigned ct = u16(q + 4);
            if (cs < 6 || q + cs > end) break;
            if (ct == 7) ss2(c, q + 6, q + cs);           /* 4 (palette) et le reste sont sautés (0x8202C) */
            q += cs;
        }
        c->cur++;
        return 1;
    }
    return 0;
}

