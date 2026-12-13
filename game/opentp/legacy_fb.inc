/* NEXTDOSVAULT: OpenTP's code for the screens of 1994, at the size of the game's own VGA mode: 320 x 200 dots.
   The places in MAIN.EXE's tables are for 640 x 400, two units a dot: everything here takes units. */
#define LT 2
#define LFS 1
#define LFX 0
#define LFY 0
static uint32_t LFbuf[320 * 200 / 4];
static Surface8 LF = { (uint8_t *)LFbuf, 320, 200 };
static int LCX0, LCY0, LCX1 = 640, LCY1 = 400;
static int lmx, lmy, lmdown, lmpress, lmrpress;
static Game *LFg;
static const Palette *LFpal;
int LF_skip;                                                     /* a step of the game's time without a picture */

static int lf_inside(int x, int y) { return x >= LCX0 && x < LCX1 && y >= LCY0 && y < LCY1; }
static void lf_px(int x, int y, int c)
{
    if (!LF_skip && lf_inside(x, y)) LF.px[(y >> 1) * 320 + (x >> 1)] = (uint8_t)c;
}
static void lf_px2(int x, int y, int c) { lf_px(x, y, c); }
static void lf_geom(Game *g) { (void)g; }
static void mouse_world(Game *g, int *wx, int *wy) { *wx = g->ui.mx >> 1; *wy = g->ui.my >> 1; }
static void lf_mouse(Game *g, int press)
{
    LFg = g; LCX0 = LCY0 = 0; LCX1 = 640; LCY1 = 400;
    lmx = g->ui.mx; lmy = g->ui.my; lmdown = g->ui.down & 1; lmpress = press; lmrpress = 0;
}
static void lf_begin(Game *g) { lf_mouse(g, g->ui.pressed); lmrpress = g->ui.rpressed; }
static void render_world(Game *g);
static void lf_world(int x0, int y0, int x1, int y1)             /* the park in a part of the screen */
{
    Game *g = LFg;
    if (LF_skip) return;
    int cx = g->w.camx, cy = g->w.camy, ww = world_w, wh = world_h; Surface8 fb = g->fb;
    g->w.camx = (int16_t)(cx + (x0 >> 1)); g->w.camy = (int16_t)(cy + (y0 >> 1));
    g->fb.px = LF.px + (y0 >> 1) * 320 + (x0 >> 1); g->fb.w = world_w = (x1 - x0) >> 1; g->fb.h = world_h = (y1 - y0) >> 1;
    render_world(g);
    g->w.camx = (int16_t)cx; g->w.camy = (int16_t)cy; g->fb = fb; world_w = ww; world_h = wh;
}
static void lf_present(Game *g, const Palette *pal) { (void)g; LFpal = pal; }

static void lf_fill(int x, int y, int w, int h, int c)
{
    if (LF_skip || w <= 0 || h <= 0) return;
    int x1 = (x >> 1) + (w >> 1), y1 = (y >> 1) + (h >> 1), x0 = x >> 1, y0 = y >> 1;
    if (x0 < LCX0 >> 1) x0 = LCX0 >> 1;
    if (y0 < LCY0 >> 1) y0 = LCY0 >> 1;
    if (x1 > LCX1 >> 1) x1 = LCX1 >> 1;
    if (y1 > LCY1 >> 1) y1 = LCY1 >> 1;
    if (x1 <= x0) return;
    for (; y0 < y1; y0++) memset(LF.px + y0 * 320 + x0, c, (size_t)(x1 - x0));
}
static void lf_hv(int x0, int y0, int x1, int y1, int c)         /* the end is not drawn */
{
    if (x0 == x1) for (int y = y0; y + 1 < y1; y += 2) lf_px(x0, y, c);
    else for (int x = x0; x + 1 < x1; x += 2) lf_px(x, y0, c);
}
static void lf_line(int x0, int y0, int x1, int y1, int c)
{
    x0 >>= 1; y0 >>= 1; x1 >>= 1; y1 >>= 1;
    int dx = abs(x1 - x0), dy = -abs(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, e = dx + dy;
    for (;;) {
        lf_px(x0 * 2, y0 * 2, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * e;
        if (e2 >= dy) { e += dy; x0 += sx; }
        if (e2 <= dx) { e += dx; y0 += sy; }
    }
}
/* a picture, dot for dot; col >= 0: all of it in that colour */
static void lf_spr(const SpriteSet *s, int idx, int x0, int y0, int sc, int col)
{
    (void)sc;
    if (LF_skip || !s || idx < 0 || idx >= s->count) return;
    if (LCX0 == 0 && LCY0 == 0 && LCX1 == 640 && LCY1 == 400) {
        Surface8 to = { LF.px, 320, 200 };
        if (col < 0) spr_draw(&to, s, idx, x0 >> 1, y0 >> 1); else spr_draw_color(&to, s, idx, x0 >> 1, y0 >> 1, (uint8_t)col);
        return;
    }
    SpriteEntry e = s->e[idx];
    const uint8_t *p = s->dat + e.off, *end = s->dat + s->datlen;
    int x = 0, y = 0;
    while (y < e.h && p < end) {
        uint8_t b = *p++;
        if (b == 0) { x = 0; y++; continue; }
        if (b & 0x80) { x += 256 - b; if (p >= end) break; b = *p++; }
        for (int i = 0; i < b && p < end; i++, x++, p++) lf_px(x0 + x * 2, y0 + y * 2, col < 0 ? *p : col);
    }
}
static int lf_sw(const SpriteSet *s, int k, int sc) { return s && k >= 0 && k < s->count ? s->e[k].w * sc : 0; }
static int lf_sh(const SpriteSet *s, int k, int sc) { return s && k >= 0 && k < s->count ? s->e[k].h * sc : 0; }

/* the tiny letters (0xBA2FC): 3 x 6 dots, 4 dots apart */
static void lf_tiny(Game *g, int x, int y, const char *t, int c)
{
    for (const unsigned char *p = (const unsigned char *)t; *p; p++, x += 8) {
        unsigned ch = *p; if (ch < 0x20 || ch > 0x7F) ch = '?';
        const uint8_t *gl = &g->rules.tab[0xBA2FC - 0xB0000 + (ch - 0x20) * 6];
        for (int r = 0; r < 6; r++) {
            int pat = (gl[r] / 2 + 1) & 7;
            for (int b = 0; b < 3; b++) if ((pat >> (2 - b)) & 1) lf_px(x + b * 2, y + r * 2, c);
        }
    }
}
static int lf_tiny_w(const char *t) { return (int)strlen(t) * 8; }
static void lf_tiny_c(Game *g, int x0, int x1, int y, const char *t, int c)
{
    int x = (x0 + x1 - lf_tiny_w(t)) >> 1;
    lf_tiny(g, x < 0 ? 0 : x, y, t, c);
}
/* the game's letters (MFONT-0) */
static int lf_mf_glyph(Game *g, int c) { return g->rules.tab[0xB51C1 - 0xB0000 + (c & 0xFF)]; }
static int lf_mfont(Game *g, int x, int y, const char *t, int mode, int col)
{
    const SpriteSet *f = &g->font; int ref = lf_sh(f, g->rules.tab[0xB5218 - 0xB0000], 2);
    for (const unsigned char *p = (const unsigned char *)t; *p; p++) {
        if (*p == ' ') { x += 8; continue; }
        int k = lf_mf_glyph(g, *p), dy = 0;
        if (!k) continue;
        if (*p == ',' || *p == '.') dy = ref - lf_sh(f, k, 2); else if (*p == '-') dy = ref / 2; else if (*p == '+' || *p == ':') dy = 2;
        lf_spr(f, k, x, y + dy, 2, mode == 0 ? col : -1);
        x += lf_sw(f, k, 2) + 2;
    }
    return x;
}
static int lf_mfont_w(Game *g, const char *t)
{
    int x = 0;
    for (const unsigned char *p = (const unsigned char *)t; *p; p++) {
        if (*p == ' ') { x += 8; continue; }
        int k = lf_mf_glyph(g, *p); if (k) x += lf_sw(&g->font, k, 2) + 2;
    }
    return x;
}
static void lf_mfont_c(Game *g, int x0, int x1, int y, const char *t, int mode, int col)
{
    int x = (x0 + x1 - lf_mfont_w(g, t)) >> 1;
    lf_mfont(g, x < 0 ? 0 : x, y, t, mode, col);
}
static void lf_finish(Game *g)                                   /* the mouse's pointer, and the picture goes out */
{
    if (LF_skip) return;
    Surface8 to = { LF.px, 320, 200 };
    int p = game_pointer(g);
    if (p) spr_draw(&to, &g->pointer, p, g->ui.mx >> 1, g->ui.my >> 1);
    tp_show(LF.px, (!LFpal || LFpal == &g->pal) ? (g->screen == SCREEN_GAME ? g->vpal.rgb : g->pal.rgb) : LFpal->rgb);
}
static void lf_film(const uint8_t *px, const uint8_t *pal6)      /* a film's picture, its colours in 6 bits */
{
    static uint8_t rgb[768];
    if (LF_skip) return;
    if (px) memcpy(LF.px, px, 320 * 200); else memset(LF.px, 0, 320 * 200);
    for (int i = 0; i < 768; i++) rgb[i] = pal6 ? (uint8_t)(pal6[i] << 2 | (pal6[i] >> 4 & 3)) : 0;
    tp_show(LF.px, rgb);
}

/* ------------------------------------------------------------------ cadres (0x3E149, 0x3E705, 0x3E553 …) */
static int LC(Game *g, int i) { return g->rules.tab[0xB67BE - 0xB0000 + i]; }   /* 0xB14DA → 0xB67BE */
static void lf_bevel(int x0, int y0, int x1, int y1, int c5, int c6)            /* 0x3E149 */
{
    lf_hv(x0, y0, x1, y0, c6);
    lf_hv(x1, y0 + LT, x1, y1, c5);
    lf_hv(x0 + LT, y1, x1 + LT, y1, c5);
    lf_hv(x0, y0 + LT, x0, y1, c6);
}
static void lf_frame(Game *g, int x0, int y0, int x1, int y1, int raised, int base)   /* 0x3E705 */
{
    int a = raised ? LC(g, 1) : LC(g, 3), b = raised ? LC(g, 3) : LC(g, 1);
    lf_hv(x0 + 2 * LT, y0, x1 - LT, y0, a);
    lf_hv(x0, y0 + 2 * LT, x0, y1 - LT, a);
    lf_hv(x1, y0 + 2 * LT, x1, y1 - LT, b);
    lf_hv(x0 + 2 * LT, y1, x1 - LT, y1, b);
    if (raised) lf_bevel(x0 + LT, y0 + LT, x1 - LT, y1 - LT, LC(g, 4), LC(g, 2));
    else lf_bevel(x0 + LT, y0 + LT, x1 - LT, y1 - LT, LC(g, 2), LC(g, 4));
    const SpriteSet *m = &g->mreq;
    lf_spr(m, base, x0, y0, 2, -1);
    lf_spr(m, base + 1, x1 - 3 * LT, y0, 2, -1);
    lf_spr(m, base + 2, x0, y1 - 3 * LT, 2, -1);
    lf_spr(m, base + 3, x1 - 3 * LT, y1 - 3 * LT, 2, -1);
}
static void lf_box(Game *g, int x0, int y0, int x1, int y1)    /* 0x3E553 (type 10) */
{ lf_fill(x0 + 2 * LT, y0 + 2 * LT, x1 - x0 - 3 * LT, y1 - y0 - 3 * LT, LC(g, 0)); lf_frame(g, x0, y0, x1, y1, 0, 0xA5); }
static void lf_field(Game *g, int x0, int y0, int x1, int y1)  /* 0x3E5E4 (type 9) */
{ lf_fill(x0 + 2 * LT, y0 + 2 * LT, x1 - x0 - 2 * LT, y1 - y0 - 2 * LT, LC(g, 0)); lf_frame(g, x0, y0, x1, y1, 0, 0xA1); }
static void lf_plain(int x0, int y0, int x1, int y1)            /* 0x3E0D4 (type 15) */
{ lf_fill(x0, y0, x1 - x0 + LT, y1 - y0 + LT, 0x41); lf_bevel(x0, y0, x1, y1, 0x42, 0x40); }

/* ------------------------------------------------------------------ gabarits 0xB67C4 (0x3CC79 et ses 24 cas) */
typedef struct { int t, x0, y0, x1, y1, pa; } LfEl;
typedef struct { int x0, y0, x1, y1, code, img; } LfBtn;       /* 0xCE898 : 10 octets par bouton */
static LfBtn LB[48]; static int LBn, LBpress = -1;              /* 0xD778B, 0xD778C */

static const uint8_t *lf_layout(Game *g, int id)                /* 0x408D3 : premier gabarit de cet id */
{
    int a = 0xB67C4;
    while (a < 0xB7500 && g->rules.tab[a - 0xB0000] != 0xFE) {
        const uint8_t *e = &g->rules.tab[a - 0xB0000];
        int hdr = e[0] >= 0x7E; for (int j = 1; j < 11 && hdr; j++) if (e[j]) hdr = 0;
        if (hdr && e[0] == id) return e + 11;
        a += 11;
    }
    return NULL;
}
static int lf_el(const uint8_t *e, LfEl *o)
{
    o->t = e[0]; o->x0 = (int16_t)(e[1] | e[2] << 8); o->y0 = (int16_t)(e[3] | e[4] << 8);
    o->x1 = (int16_t)(e[5] | e[6] << 8); o->y1 = (int16_t)(e[7] | e[8] << 8); o->pa = e[9] | e[10] << 8;
    return o->t != 0xFF;
}

static void lf_draw_layout(Game *g, int id)
{
    const uint8_t *e = lf_layout(g, id);
    if (!e) return;
    const SpriteSet *m = &g->mreq;
    LfEl l;
    for (; lf_el(e, &l); e += 11) {
        switch (l.t) {
        case 6: {                                                /* mosaïque, pas = taille − 0xD778A */
            int sw = lf_sw(m, l.pa, 2) - LT, sh = lf_sh(m, l.pa, 2) - LT;
            if (sw <= 0 || sh <= 0) break;
            for (int y = l.y0; y <= l.y1 - sh; y += sh) for (int x = l.x0; x <= l.x1 - sw; x += sw) lf_spr(m, l.pa, x, y, 2, -1);
            break;
        }
        case 1: lf_fill(l.x0, l.y0, l.x1 - l.x0 + LT, l.y1 - l.y0 + LT, l.pa == 0xFFFF ? LC(g, 0) : l.pa & 0xFF); break;
        case 20: lf_fill(l.x0, l.y0, l.x1 - l.x0 + LT, l.y1 - l.y0 + LT, l.pa & 0xFF); break;
        case 4: case 7: lf_spr(m, l.pa, l.x0, l.y0, 2, -1); break;
        case 3: lf_hv(l.x0, l.y0, l.x1 + LT, l.y0, l.pa); lf_hv(l.x1, l.y0, l.x1, l.y1 + LT, l.pa);      /* 0x3E34E */
                lf_hv(l.x0, l.y1, l.x1 + LT, l.y1, l.pa); lf_hv(l.x0, l.y0, l.x0, l.y1 + LT, l.pa); break;
        case 10: case 8: lf_box(g, l.x0, l.y0, l.x1, l.y1); break;
        case 9: lf_field(g, l.x0, l.y0, l.x1, l.y1); break;
        case 11: lf_bevel(l.x0, l.y0, l.x1, l.y1, l.pa & 0xFF, l.pa >> 8); break;
        case 5: lf_line(l.x0, l.y0, l.x1, l.y1, l.pa & 0xFF); break;
        case 2: {
            const char *s = lang(g, l.pa);
            if (l.x1 == 0) lf_mfont(g, l.x0, l.y0, s, l.y1, LC(g, 5));
            else lf_mfont_c(g, l.x0, l.x1, l.y0, s, l.y1, LC(g, 5));
            break;
        }
        case 15: lf_plain(l.x0, l.y0, l.x1, l.y1); break;
        case 19: lf_frame(g, l.x0, l.y0, l.x1, l.y1, 0, 0xA5); break;
        case 22: lf_fill(l.x0, l.y0, l.x1 - l.x0 + LT, l.y1 - l.y0 + LT, LC(g, 0)); lf_bevel(l.x0, l.y0, l.x1, l.y1, 0x21, 0x42); break;
        case 23: {                                               /* liste : cadre, colonne de gauche, rangées tracées */
            lf_box(g, l.x0, l.y0, l.x1, l.y1);
            lf_fill(l.x0 + 6, l.y0 + 6, l.x1 - l.x0 - 10, 0x16, 0x41);
            lf_fill(l.x1 - 0x38, l.y0 + 0x18, 0x34, l.y1 - l.y0 - 0x1C, 0x41);
            for (int y = l.y0 + 0x28; y < l.y1; y += 0xE) lf_line(l.x0 + 6, y, l.x1 - 0x32, y, 0x41);
            break;
        }
        case 64: case 65:                                        /* 0x36001 : bouton enregistré */
            if ((l.pa & 0xFF) == 0x20 && g->lg_obj > 0) {        /* 0x3D187 : pas de bouton 0x20 si l'objet est à l'état 4, 6 ou 0x1C */
                int st = g->w.o[g->lg_obj].state & 0xFF;
                if (st == 4 || st == 6 || st == 0x1C) break;
            }
            if (LBn < 48) { LfBtn *b = &LB[LBn++]; b->x0 = l.x0; b->y0 = l.y0; b->x1 = l.x1; b->y1 = l.y1; b->code = l.pa & 0xFF; b->img = l.t == 64; }
            break;
        default: break;                                          /* 16, 18, 21, 24 : propres à chaque écran */
        }
    }
}

/* 0x3CC79 : tous les gabarits d'un écran 0xB762D + n × 0x15 */
static void lf_draw_screen(Game *g, int n)
{
    LBn = 0;
    for (int i = 0; i < 10; i++) {
        int id = g->rules.tab[0xB762D - 0xB0000 + n * 0x15 + i];
        if (id == 0xFD) break;
        lf_draw_layout(g, id);
    }
}

/* 0x40858 : genre de bouton — 1 simple, 2 case du carrousel (cadre en relief, pas d'image), 3 répété tant qu'on appuie */
static int lf_btype(int c)
{
    if (c < 0x13) return c > 1 && (c < 0x10 || c > 0x11) ? 1 : 3;
    if (c < 0x15) return 3;
    if (c < 0x17) return 1;
    if (c < 0x18) return 2;
    if (c > 0x18) { if (c < 0x21) return 1; if (c < 0x23) return 3; }
    return 0;
}
/* 0x3D72B : boutons (illustrés : 0xB7537 normal / 0xB7539 enfoncé ; sinon cadre simple) ; renvoie le code cliqué */
static int lf_buttons(Game *g, int (*off)(Game *, int))
{
    static int rep;
    int hit = -1;
    if (!lmdown) LBpress = -1;
    for (int i = 0; i < LBn; i++) {
        LfBtn *b = &LB[i];
        int in = lmx >= b->x0 && lmx < b->x1 && lmy >= b->y0 && lmy < b->y1, dis = off && off(g, b->code), ty = lf_btype(b->code);
        if (in && lmpress && !dis) { LBpress = i; hit = b->code; g->ui.clicks++; rep = 0; }
        else if (in && lmdown && LBpress == i && ty == 3 && ++rep > 8 && (rep & 1)) hit = b->code;   /* répétition */
        if (!b->img) { lf_plain(b->x0, b->y0, b->x1, b->y1); continue; }
        if (ty == 2) { if (LBpress != i) lf_frame(g, b->x0 + 4, b->y0 + 4, b->x1 - 4, b->y1 - 4, 1, 0xA9); continue; }
        if (dis) continue;
        int s = g->rules.tab[(LBpress == i && in ? 0xB7539 : 0xB7537) - 0xB0000 + b->code * 6] | g->rules.tab[(LBpress == i && in ? 0xB753A : 0xB7538) - 0xB0000 + b->code * 6] << 8;
        lf_spr(&g->mreq, s, b->x0, b->y0, 2, -1);
    }
    if (hit >= 0) lmpress = 0;
    return hit;
}

/* champ de valeurs : 0x3F377 sur le n-ième champ du gabarit (centré entre x0 et x1, y0 + 4) */
static int lf_field_at(Game *g, int id, int k, int *x0, int *x1, int *y0)
{
    const uint8_t *e = lf_layout(g, id); LfEl l; int n = 0;
    for (; e && lf_el(e, &l); e += 11, n++) if (n == k) { *x0 = l.x0; *x1 = l.x1; *y0 = l.y0; return 1; }
    return 0;
}
static void lf_value(Game *g, int id, int k, const char *t)
{
    int x0, x1, y0;
    if (lf_field_at(g, id, k, &x0, &x1, &y0)) lf_mfont_c(g, x0, x1, y0 + 4, t, 0, LC(g, 5));
}

/* ------------------------------------------------------------------ couleurs fixes (0x10F2C… : 0x80250 sur la palette) */
static int lf_rgb(Game *g, int r, int gg, int b) { return pal_nearest(&g->pal, r * 255 / 63, gg * 255 / 63, b * 255 / 63); }
enum { K770, K772, K773, K775, K777, K778, K779, K77A, K77C, K77D, K77E, K780, K781, K783, K76B, K76F, K_878, K__N };
static int KC_[K__N], KC_ok;
static int KC(Game *g, int k)
{
    if (!KC_ok) {
        static const uint8_t RGB[K__N][3] = { { 0x38, 0x20, 0x0F }, { 0x3F, 0x30, 0x17 }, { 0, 0, 0 }, { 0, 0x3F, 0 }, { 0x10, 0x1F, 0x36 },
            { 0x19, 0x2C, 0x3F }, { 0x2F, 0x3F, 0x3F }, { 0, 0, 0x10 }, { 0x3F, 0, 0 }, { 0x3F, 0, 0x3F }, { 0x3F, 0x3F, 0x3F },
            { 0x3F, 0x33, 0x1F }, { 0x3F, 0x3F, 0x26 }, { 0x3F, 0x17, 0x17 }, { 0x3F, 0x30, 0 }, { 0x19, 0x19, 0x1E }, { 0x3F, 0x23, 0x23 } };
        for (int i = 0; i < K__N; i++) KC_[i] = lf_rgb(g, RGB[i][0], RGB[i][1], RGB[i][2]);
        KC_ok = 1;
    }
    return KC_[k];
}
/* 0xD7870 : couleurs des séries */
static int lf_gcol(Game *g, int i)
{
    static const int M[11] = { K773, K77E, K77C, K76F, K775, K77A, K76B, K77D, K_878, K772, K783 };
    return KC(g, M[i < 0 || i > 10 ? 0 : i]);
}

/* ------------------------------------------------------------------ graphiques 0x5877B (et boutons 0x5969C) */
static void lf_graph_buttons(Game *g)
{
    const uint8_t *T = &g->rules.tab[0xBA0B0 - 0xB0000];
    for (int i = 0; i < 3; i++) {                                /* échelles : 1 an / 12 ans / 48 ans */
        int x0 = i * 0x7E + 0xBC + i * 4, x1 = x0 + 0x7E;
        if (lmpress && lmx > x0 && lmx < x1 && lmy > 0xDA && lmy < 0xEA) { g->lg_gscale = i; lmpress = 0; g->ui.clicks++; }
    }
    for (int i = 0; i < 3; i++) {
        int x0 = i * 0x7E + 0xBC + i * 4, x1 = x0 + 0x7E, on = g->lg_gscale == i;
        const char *t = lang_group(&g->lang, 20, T[i * 2 + 1]);
        lf_fill(x0 + 2, 0xDC, x1 - x0 - 2, 0xE, KC(g, on ? K778 : K780));
        lf_bevel(x0, 0xDA, x1, 0xEA, KC(g, on ? K779 : K781), KC(g, on ? K777 : K770));
        lf_tiny_c(g, x0, x1, 0xDE, t ? t : "", KC(g, on ? K773 : K770));
    }
    for (int i = 0; i < 9; i++) {                                /* séries */
        int y0 = i * 0x10 + 0x36 + i * 2, y1 = y0 + 0x10;
        if (lmpress && lmx > 0x1C && lmx < 0x9A && lmy > y0 && lmy < y1) { g->lg_gsel ^= 1 << i; lmpress = 0; g->ui.clicks++; }
        int on = g->lg_gsel >> i & 1, col = lf_gcol(g, g->rules.tab[0xBA0CA - 0xB0000 + i * 4]);
        const char *t = lang_group(&g->lang, 20, T[6 + i * 2 + 1]);
        lf_fill(0x1E, y0 + 2, 0x7C, y1 - y0 - 2, KC(g, on ? K778 : K780));
        lf_bevel(0x1C, y0, 0x9A, y1, KC(g, on ? K779 : K781), KC(g, on ? K777 : K770));
        lf_tiny_c(g, 0x1C, 0x9A, y0 + 4, t ? t : "", col);
    }
}

static void lf_graph(Game *g, int p1, int base, int h, int step, int buttons)
{
    const Park *p = &g->w.park; int32_t clock = g->w.clock;
    int ax = KC(g, K770);
    lf_line(p1 - step * 11 - 8, base + 2, p1 + 0x56, base + 2, ax);
    lf_line(p1 - step * 11 - 8, base - h - 2, p1 + 0x56, base - h - 2, ax);
    if (buttons) lf_graph_buttons(g);
    int sc = g->lg_gscale < 0 || g->lg_gscale > 2 ? 0 : g->lg_gscale, mul = sc == 0 ? 1 : sc == 1 ? 12 : 48;
    for (int k = 0; k < 9; k++) {
        if (!(g->lg_gsel >> k & 1)) continue;
        const uint8_t *S = &g->rules.tab[0xBA0C8 - 0xB0000 + k * 4];
        const int32_t *v = p->ghist[k][sc];
        int32_t hi = (int32_t)0xFA0A1F00, lo = 100000000;
        for (int j = 11; j >= 0 && (int64_t)mul * (11 - j) * 1000 < clock; j--) { if (v[j] > hi) hi = v[j]; if (v[j] < lo) lo = v[j]; }
        if (hi == lo) { hi <<= 1; lo = 0; }
        int64_t rg = (int64_t)hi - lo; if (!rg) rg = 1;
        int col = lf_gcol(g, S[2]);
        int y = S[0] == 0 ? base - (int)(((int64_t)v[11] - lo) * h / rg) : base + (int)((int64_t)h * (v[11] - lo) / rg) - h;
        char t[64]; const char *nm = lang_group(&g->lang, 20, S[3]);
        snprintf(t, sizeof t, "%s:%d", nm ? nm : "", (int)v[11]);
        lf_tiny(g, p1 + 4, y - 3, t, col);
        int x = p1;
        for (int j = 11; j > 0 && (int64_t)mul * (12 - j) * 1000 < clock; j--) {
            int xn = p1 - (12 - j) * step;
            int yn = S[0] == 0 ? base - (int)((int64_t)h * ((int64_t)v[j - 1] - lo) / rg) : base + (int)((int64_t)h * ((int64_t)v[j - 1] - lo) / rg) - h;
            if (yn < base - h) yn = base - h; else if (yn > base) yn = base;
            lf_line(x, y, xn, yn, col);
            x = xn; y = yn;
        }
    }
    int m = (clock % 12000) / 1000, yr = clock / 12000, y4 = yr - (yr & 3);
    for (int i = 0; i < 12; i++) {                               /* graduations du bas */
        int x = p1 - i * step; char t[16];
        if (sc == 0) { const char *mn = lang_group(&g->lang, 17, m); snprintf(t, sizeof t, "%s", mn ? mn : ""); if (--m < 0) m = 11; }
        else if (sc == 1) snprintf(t, sizeof t, "%d", yr--);
        else { snprintf(t, sizeof t, "%d", y4); y4 -= 4; }
        lf_tiny(g, x + 2 - (lf_tiny_w(t) >> 1), base + 10, t, ax);
        lf_line(x, base + 2, x, base + 6, ax);
    }
}

/* ------------------------------------------------------------------ banque (écran 0, 0x3A569) */
static int lf_bank(Game *g)
{
    Park *p = &g->w.park; const Country *c = &g->rules.country[p->country];
    lf_draw_screen(g, 0);
    char t[96]; const char *rg = lang_group(&g->lang, 21, c->name);
    snprintf(t, sizeof t, "%s - %s", rg ? rg : "", p->park_name);
    lf_mfont(g, 0x1C, 0xC, t, 0, LC(g, 5));
    const char *a = lang_group(&g->lang, 20, 0x50 / 4), *b = lang_group(&g->lang, 20, 0x54 / 4);
    snprintf(t, sizeof t, "%s: %d.%d%%", a ? a : "", c->inflation / 100, c->inflation % 100); lf_tiny(g, 0x1C, 0x1A, t, LC(g, 5));
    snprintf(t, sizeof t, "%s: %d.%d%%", b ? b : "", c->interest / 100, c->interest % 100); lf_tiny(g, 0x1C, 0x26, t, LC(g, 5));
    lf_graph(g, 0x1FC, 0xC4, 0xAA, 0x1E, 1);
    snprintf(t, sizeof t, "%d", (int)p->money); lf_value(g, 0x98, 0, t);
    snprintf(t, sizeof t, "%d", (int)p->value); lf_value(g, 0x98, 1, t);
    snprintf(t, sizeof t, "%d", (int)p->loan); lf_value(g, 0x98, 2, t);
    snprintf(t, sizeof t, "%d", (int)p->entry_price); lf_value(g, 0x98, 4, t);
    return lf_buttons(g, NULL);
}

static void lf_money(char *t, long v)                             /* 0x4C0B2 : %d, %dK (≥ 1000), %dM (≥ 10 000 000) */
{
    long a = v < 0 ? -v : v;
    if (a >= 10000000) sprintf(t, "%ldM", v / 1000000); else if (a >= 1000) sprintf(t, "%ldK", v / 1000); else sprintf(t, "%ld", v);
}

/* ------------------------------------------------------------------ panneau du bas (0x4DE1A, 0x4DFAC, 0x4E359) */
typedef struct { int x0, y0, x1, y1, s0, s1; } LfPE;
static LfPE lf_pe(Game *g, int e)                                 /* table 0xB93C3, ordonnées recalculées par 0x4DFAC */
{
    int a = 0xB93C3 + e * 12; LfPE r;
    r.x0 = (int16_t)lg16(g, a); r.y0 = (int16_t)lg16(g, a + 2); r.x1 = (int16_t)lg16(g, a + 4); r.y1 = (int16_t)lg16(g, a + 6);
    r.s0 = lg8(g, a + 8); r.s1 = lg8(g, a + 9);
    if (e >= 4 && e <= 15) { r.y0 = 400 - 0x28; r.y1 = 400; }
    if (e >= 16 && e <= 21) { r.y0 = 400 - 0x28; r.y1 = 400 - 0xC; }
    return r;
}
static void lf_hp(Game *g, int spr, int x, int y) { lf_spr(&g->hpanel, spr, x, y, 1, -1); }

/* nom défilant 0x4FB79 : fenêtre de n caractères, décalage off */
static void lf_ticker(Game *g, int x, int y, int n, int off, const char *t, int col)
{
    int len = (int)strlen(t); if (!len) return;
    if (len < n) { lf_tiny(g, x, y, t, col); return; }
    char b[64]; int k = off % len;
    for (int i = 0; i < n && i < 63; i++) { if (k >= len) k = 0; b[i] = t[k++]; }
    b[n < 63 ? n : 63] = 0;
    lf_tiny(g, x, y, b, col);
}

static int lf_up_name(Game *g, const char *src, char *dst, int n)   /* chaînes LANG en majuscules sans accents */
{
    int o = 0;
    for (const unsigned char *p = (const unsigned char *)src; *p && o < n - 1; p++) {
        unsigned c = *p;
        if (c == 0xC3 && p[1]) { unsigned d = *++p; c = (d & 0x1F) >= 0x08 && (d & 0x1F) <= 0x0B ? 'E' : (d & 0x1F) <= 0x06 ? 'A' : (d & 0x1F) == 0x07 ? 'C'
                                 : (d & 0x1F) >= 0x0C && (d & 0x1F) <= 0x0F ? 'I' : (d & 0x1F) >= 0x12 && (d & 0x1F) <= 0x16 ? 'O' : 'U'; }
        else if (c >= 0x80) continue;
        dst[o++] = (char)toupper((int)c);
    }
    dst[o] = 0; (void)g;
    return o;
}

static void lf_panel(Game *g, int main_view)
{
    World *w = &g->w; Park *p = &w->park; const Rules *r = &g->rules;
    for (int e = 4; e < 16; e++) {                                /* 0x4DE1A : icônes (choisie : seconde image) */
        LfPE q = lf_pe(g, e);
        lf_hp(g, e <= 13 && g->legacy_sel == e ? q.s1 : q.s0, q.x0, q.y0 - 4);
    }
    char t[96];
    if (main_view) {                                              /* date « %d %s » dans un petit cadre */
        int m = (w->clock % 12000) / 1000, dpm = g->rules.tab[0xB7E06 - 0xB0000 + m];
        const char *mn = lang_group(&g->lang, 17, m);
        snprintf(t, sizeof t, "%d %s", (w->clock % 1000) / (dpm + 1) + 1, mn ? mn : "");
        lf_fill(2, 2, 8 * 6 + 6, 14, KC(g, K77E));
        lf_bevel(0, 0, 8 * 6 + 8, 16, KC(g, K76F), lf_rgb(g, 0x15, 0x15, 0x15));
        lf_tiny(g, 6, 4, t, KC(g, K773));
    }
    if (main_view) {                                              /* voyants en haut à droite (0x4E359) */
        int blink = (w->clock & 0xF) > 7, nm = 0, nc = 0, na = 0;
        for (int i = 1; i < MAX_OBJ; i++) if (w->o[i].cls == CL_STAFF) {   /* K+0xCC / +0xD0 / +0xD4 : mécaniciens, nettoyeurs, artistes */
            int it = r->staff[w->o[i].type].init; nm += it == 8; nc += it == 0x16; na += it == 2;
        }
        LfPE q;
        if (w->new_item && blink) { q = lf_pe(g, 22); lf_hp(g, q.s0, q.x0, q.y0); }
        if (na) { q = lf_pe(g, 23); lf_hp(g, q.s0, q.x0, q.y0); }
        if (nm) { q = lf_pe(g, 24); lf_hp(g, q.s0, q.x0, q.y0); }
        if (nc) { q = lf_pe(g, 26); lf_hp(g, q.s0, q.x0, q.y0); }
    }
    LfPE f = lf_pe(g, 12), mo = lf_pe(g, 13);                    /* icône visage : bus et visiteurs */
    int bx = f.x0 + 4, by = f.y1 - 0xE, bx1 = f.x1 - 4, bh = 0xC;
    lf_fill(bx, by, bx1 - bx - 2, 0xC, 0xD9);
    if (p->last_bus & 0xFF) lf_fill(bx, by, (bx1 - bx - 2) * (p->last_bus & 0xFF) / ((p->bus_cap & 0xFF) ? (p->bus_cap & 0xFF) : 1), bh, 0xDF);
    unsigned pres = (uint16_t)p->present;
    if (pres) {
        int hh = (pres / 0x17C + 1) & ~1;
        if (hh > 1) lf_fill(bx, by + bh - hh, bx1 - bx - 2, hh, 0x18);
        by += bh - 2 - hh;
        int ww = ((pres / 10) % 0x26 + 1) & ~1;
        if (ww > 1) lf_fill(bx1 - 2 - ww, by, ww, 2, 0x18);
        int32_t hv = rivals_player_k32(&g->sim, 0xAE), H = p->happy_hi, L = p->happy_lo;   /* K+0xAE comparé à K+0 / K+2 */
        int fs = 0xB93BC + (H + 300 < hv ? 0 : H + 50 < hv ? 1 : H - 50 < hv ? 2 : L + 50 < hv ? 3 : L - 50 < hv ? 4 : L - 300 < hv ? 5 : 6);
        lf_hp(g, g->rules.tab[fs - 0xB0000], f.x0 + 0xC, f.y0 + 2);
    }
    int col;                                                      /* argent, ou bénéfice clignotant */
    if (w->clock % 1000 < 0xFA && (w->clock & 0xF) > 7) { lf_money(t, p->profit); col = p->profit < 0 ? KC(g, K77C) : KC(g, K773); }
    else { lf_money(t, p->money - p->committed); col = KC(g, K77E); }
    lf_tiny(g, (mo.x0 + mo.x1 - lf_tiny_w(t)) >> 1, mo.y1 - 0xE, t, col);

    /* objet choisi (0xD6678) : jauges 16..21 et nom défilant */
    const char *name = NULL; char nb[96]; int ncol = KC(g, K773);
    LfPE e16 = lf_pe(g, 16), e17 = lf_pe(g, 17), e18 = lf_pe(g, 18), e19 = lf_pe(g, 19), e20 = lf_pe(g, 20), e21 = lf_pe(g, 21);
    if (g->tool == TOOL_ITEM && g->tool_def >= 0 && g->defs[g->tool_def].kind == ITEM_RIDE) {   /* outil 5 : « nom @ prix » en rouge */
        const ItemDef *d = &g->defs[g->tool_def];
        char nm[48]; lf_up_name(g, mdl_name(g, 0, d->model), nm, sizeof nm);
        snprintf(nb, sizeof nb, "%s @ %ld   ", nm, (long)def_cost(g, d)); name = nb; ncol = KC(g, K77C);
    } else if (g->lg_selobj > 0 && w->o[g->lg_selobj].cls != CL_FREE) {
        const Obj *o = &w->o[g->lg_selobj];
        switch (o->cls) {
        case CL_PEEP: lf_hp(g, e18.s0, e18.x0, e18.y0 - 4); lf_up_name(g, lang(g, 90 + (o->type & 7)), nb, sizeof nb); name = nb; break;
        case CL_RIDE: {
            lf_up_name(g, mdl_name(g, 0, o->model), nb, sizeof nb); name = nb;
            int mx = w->r_seats[o->model] ? w->r_seats[o->model] : 1, k = o->seats * 7 / mx; if (k > 7) k = 7;
            lf_hp(g, e16.s0 + k, e16.x0, e16.y0 - 4);                                         /* places (+0x26) */
            if (w->r_dur[o->model]) { k = o->ride_time * 7 / w->r_dur[o->model]; if (k > 7) k = 7; if (k < 0) k = 0; lf_hp(g, e17.s0 + k, e17.x0, e17.y0 - 4); }   /* durée (+0x34) */
            int rel = w->r_rel[o->model] ? w->r_rel[o->model] : 1;
            if (!o->mech || (w->clock & 0xF) < 8) { k = (int)((((int64_t)o->wear << 7) / rel) * 7 >> 8); if (k > 7) k = 7; lf_hp(g, e19.s0 + k, e19.x0, e19.y0 - 4); }   /* usure */
            else lf_hp(g, e20.s0 + 2, e19.x0, e19.y0 - 4);
            lf_hp(g, e18.s0, e18.x0, e18.y0 - 4);
            lf_hp(g, e20.s0 + (o->open == 0 ? 0 : o->open == 0xFF ? 2 : 1), e20.x0, e20.y0 - 4);   /* +0x4B */
            k = 6 - o->delay; if (k < 0) k = 0; if (k > 6) k = 6;
            lf_hp(g, e21.s0 + k, e21.x0, e21.y0 - 4);                                         /* vitesse (+0x13) */
            break;
        }
        case CL_SHOP: lf_hp(g, e18.s0, e18.x0, e18.y0 - 4); lf_up_name(g, mdl_name(g, 1, o->model), nb, sizeof nb); name = nb; break;
        case CL_TOILET: lf_hp(g, e18.s0, e18.x0, e18.y0 - 4); lf_up_name(g, mdl_name(g, 3, o->model), nb, sizeof nb); name = nb; break;
        case CL_STAFF: {
            const StaffType *st = &r->staff[o->type];
            lf_hp(g, e18.s0, e18.x0, e18.y0 - 4);
            if (main_view) {
                lf_hp(g, o->state < 10 || o->state > 16 ? 0xA2 / 6 : e20.s0 + 2, e20.x0, e20.y0 - 4);
                if (st->init == 0x16) {
                    if (o->state == 0x2C || o->state == 0x2E) {
                        lf_hp(g, 0x186 / 6, e16.x0, e16.y0 - 4); lf_hp(g, 0x18C / 6, e17.x0, e17.y0 - 4);
                        lf_hp(g, o->state == 0x2E ? 0x192 / 6 : 0x198 / 6, e21.x0, e21.y0 - 4);
                    } else if (o->state == 0x16 || o->state == 0x18 || o->state == 0x1C || o->state == 0x24 || o->state == 0x26 || o->state == 0x28 || o->state == 0x30)
                        lf_hp(g, 0x19E / 6, e16.x0, e16.y0 - 4);
                } else if (o->state == 8) lf_hp(g, 0x9C / 6, e19.x0, e19.y0 - 4);
            }
            lf_up_name(g, mdl_name(g, 2, o->type), nb, sizeof nb); name = nb;
            break;
        }
        default: break;
        }
    }
    if (name) { LfPE q = lf_pe(g, 14); lf_ticker(g, q.x0 + 0xC, q.y1 - 0x10, 8, g->lg_tick++ >> 2, name, ncol); }
}

/* ------------------------------------------------------------------ grande police (0x3F714 / 0x3F7BD) : MFONT, table 0xB50C1 */
static int lf_big_w(Game *g, const char *t)
{
    int x = 0;
    for (const unsigned char *p = (const unsigned char *)t; *p; p++) {
        if (*p == ' ') { x += 0x20; continue; }
        int k = g->rules.tab[0xB50C1 - 0xB0000 + *p];
        if (k) x += (lf_sw(&g->font, k, 1) - 2) * 2;
    }
    return x;
}
static void lf_big(Game *g, int x, int y, const char *t)
{
    for (const unsigned char *p = (const unsigned char *)t; *p; p++) {
        if (*p == ' ') { x += 0x20; continue; }
        int k = g->rules.tab[0xB50C1 - 0xB0000 + *p];
        if (!k) continue;
        lf_spr(&g->font, k, x, y, 2, -1);
        x += (lf_sw(&g->font, k, 1) - 2) * 2;
    }
}

/* ------------------------------------------------------------------ fiches d'objets (0x3854C) */
static void lf_vfmt(Game *g, int id, int k, const char *fmt, ...)
{
    char t[96]; va_list ap; va_start(ap, fmt); vsnprintf(t, sizeof t, fmt, ap); va_end(ap);
    lf_value(g, id, k, t);
}
static const char *lgg(Game *g, int grp, int i) { const char *s = lang_group(&g->lang, grp, i); return s ? s : ""; }

/* écran n (6, 7..10, 0xC, 0xD, 0x11, 0x15) de l'objet o ; renvoie le code du bouton cliqué */
static int lf_info(Game *g, int n, int oi)
{
    World *w = &g->w; Park *p = &w->park; const Rules *r = &g->rules; Obj *o = &w->o[oi];
    lf_draw_screen(g, n);
    lf_world(22, 72, 560, 240);                                   /* trou du gabarit 0x9A : type 21, vue centrée sur l'objet */
    char name[96] = "";
    switch (n) {
    case 0xD: {                                                   /* attraction (écran 0x14) */
        lf_vfmt(g, 0x98, 0, "%d", (int)w->r_cost[o->model]);     /* +0xA2 */
        lf_vfmt(g, 0x98, 1, "%d", (int)o->carried);              /* +0x3C */
        lf_value(g, 0x98, 2, lgg(g, 23, w->r_excite[o->model] / 10));
        int d = w->r_dur[o->model], rl = w->r_rel[o->model], v = d ? (int)(((unsigned)d * (unsigned)rl) >> 14) : 8;
        lf_value(g, 0x98, 3, lgg(g, 23, !d ? 8 : v < 10 ? v : 9));
        lf_vfmt(g, 0x98, 4, "%d(%d)", o->seats, w->r_seats[o->model]);
        char nm[64]; lf_up_name(g, mdl_name(g, 0, o->model), nm, sizeof nm);
        snprintf(name, sizeof name, "%s %d %d", nm, w->r_version[o->model] / 10, w->r_version[o->model] % 10);
        break;
    }
    case 0xC: {                                                   /* boutique (écran 0x16) */
        const ShopModel *sm = &r->shop[o->model];
        lf_value(g, 0x98, 0, lang(g, sm->goods));                 /* LANG [+0x53] */
        lf_vfmt(g, 0x98, 1, "%d", (int)o->served);
        if (sm->stock < 0) lf_vfmt(g, 0x98, 2, "%d", w->s_value[o->model]);
        else lf_vfmt(g, 0x98, 2, "%d AT %d", p->stock[sm->stock].qty, p->stock[sm->stock].cost);
        lf_vfmt(g, 0x98, 3, "%d", w->s_price[o->model]);
        if (sm->seas_type != 6) lf_value(g, 0x98, 4, lang(g, 0x474 / 4 + w->s_seas[o->model]));
        lf_up_name(g, mdl_name(g, 1, o->model), name, sizeof name);
        break;
    }
    case 0x11: {                                                  /* stand de jeu (écran 0x23) */
        const ShopModel *sm = &r->shop[o->model];
        lf_value(g, 0x98, 0, lgg(g, 23, sm->appeal / 10));        /* +0x69 */
        lf_vfmt(g, 0x98, 1, "%d/%d", (int)o->prizes, (int)o->served);
        lf_vfmt(g, 0x98, 2, "%d%%", w->s_chance[o->model]);
        lf_vfmt(g, 0x98, 3, "%d", w->s_value[o->model]);
        lf_vfmt(g, 0x98, 4, "%d", w->s_price[o->model]);
        lf_up_name(g, mdl_name(g, 1, o->model), name, sizeof name);
        break;
    }
    case 7: case 8: case 9: case 10: {                            /* employé (écran 0x1C) */
        const StaffType *st = &r->staff[o->type];
        unsigned age = (uint16_t)(w->clock - o->built); if (!age) age = 2;
        lf_vfmt(g, 0x98, 0, "%d", age / 1000);
        lf_vfmt(g, 0x98, 4, "%d", o->salary);                    /* +0x9A */
        if (st->init == 2) { lf_vfmt(g, 0x98, 1, "%d", o->count_b & 0xFF); lf_vfmt(g, 0x98, 2, "%d", 0); }   /* +0x5A ; +0x42 jamais écrit */
        else if (st->init == 8) lf_vfmt(g, 0x98, 1, "%d", o->count_b);   /* +0x2A */
        const uint8_t *el = lf_layout(g, 0x8A);                  /* jauge : (+0x34 / âge) entier, × largeur, 172 au plus */
        if (el) {
            LfEl b; lf_el(el + 3 * 11, &b);
            unsigned q = (unsigned)(o->count_a / (int)age); if (q > 0x55) q = 0x55;
            unsigned wd = q * (unsigned)(b.x1 - b.x0 + 2 * LT); if (wd > 0xAC) wd = 0xAC;
            lf_fill(0x22, 0xE2, (int)wd, 6, 0xDE);
        }
        lf_up_name(g, mdl_name(g, 2, o->type), name, sizeof name);
        break;
    }
    case 6: {                                                     /* visiteur (écran 0x42) */
        unsigned t = (unsigned)(w->clock - o->born);
        lf_value(g, 0xA1, 0, lgg(g, 24, t < 12000 ? (int)(t / 1000) : 11));
        lf_vfmt(g, 0xA1, 1, "%d", o->rides & 0xFF);
        int h = o->happy, H = p->happy_hi, L = p->happy_lo;
        int k = H + 1000 < h ? 12 : H + 500 < h ? 13 : H + 200 < h ? 14 : H < h ? 15 : H - 50 < h ? 16
              : L + 50 < h ? 17 : L - 50 < h ? 18 : L - 200 < h ? 19 : L - 500 < h ? 20 : 21;
        lf_value(g, 0xA1, 2, lgg(g, 24, k));
        lf_vfmt(g, 0xA1, 4, "%d", (int)o->money);
        lf_up_name(g, lang(g, 90 + (o->type & 0xFF)), name, sizeof name);
        break;
    }
    case 0x15:                                                    /* toilettes (écran 0x60) */
        lf_vfmt(g, 0x98, 0, "%d", (int)o->carried);
        lf_up_name(g, mdl_name(g, 3, o->model), name, sizeof name);
        break;
    }
    const uint8_t *e9a = lf_layout(g, 0x9A);                     /* nom : cadre 5 du gabarit 0x9A, grande police centrée */
    if (e9a) {
        LfEl b; lf_el(e9a + 5 * 11, &b);
        lf_big(g, (b.x0 + b.x1 - lf_big_w(g, name)) / 2, b.y0 + 10, name);
    }
    return lf_buttons(g, NULL);
}

/* ------------------------------------------------------------------ listes (0x3671D à l'ouverture, 0x37E6D chaque image) */
typedef struct { intptr_t key; int v4, v6, v8, obj; char name[48]; } LfRow;   /* 0xD382C : 0xE octets par ligne */
static LfRow LR[50]; static int LRn, LRscr = -1, lf_sortmode = 1;
static void lf_list_build(Game *g, int n)
{
    World *w = &g->w; const Rules *r = &g->rules;
    int cls = n == 0xE ? CL_RIDE : n == 0xF ? CL_SHOP : CL_STAFF;
    LRn = 0;
    for (int i = 1; i < MAX_OBJ && LRn < 0x32; i++) {
        const Obj *o = &w->o[i];
        if (o->cls != cls) continue;
        LfRow *l = &LR[LRn]; memset(l, 0, sizeof *l); l->obj = i;
        if (cls == CL_RIDE) {
            l->key = o->model; lf_up_name(g, mdl_name(g, 0, o->model), l->name, sizeof l->name);
            l->v4 = o->carried; l->v6 = LRn; l->v8 = (int16_t)o->wear;          /* +0x3C, rang d'origine, +0x2E */
        } else if (cls == CL_STAFF) {
            l->key = o->type; lf_up_name(g, mdl_name(g, 2, o->type), l->name, sizeof l->name);
            unsigned age = (unsigned)(w->clock - o->built); if (!age) age = 1;
            unsigned pc = (unsigned)((o->count_a * 100) & 0xFFFFFFFFu) / age; pc &= 0xFF; if (pc > 100) pc = 100;   /* octet */
            l->v4 = (int)pc; l->v6 = 100 - (int)pc; l->v8 = o->salary;      /* +0x34, +0x3E, +0x9A */
        } else {
            const ShopModel *sm = &r->shop[o->model];
            l->key = o->model; lf_up_name(g, mdl_name(g, 1, o->model), l->name, sizeof l->name);
            l->v4 = sm->stock < 0 ? w->s_price[o->model] : (int16_t)(w->s_price[o->model] - w->park.stock[sm->stock].cost);
            l->v6 = o->served;                                                  /* +0x14 */
        }
        LRn++;
    }
    g->lg_row = 0;                                                /* 0xB14DE : la ligne de l'objet choisi */
    for (int k = 0; k < LRn; k++) if (LR[k].obj == g->lg_selobj) { g->lg_row = k; break; }
    LRscr = n;
}
static int lf_row_cmp(const void *a, const void *b)              /* 0x3F2C5 selon 0xD779B */
{
    const LfRow *x = a, *y = b;
    if (lf_sortmode == 1) return (int)(y->key - x->key);
    if (lf_sortmode == 2) return (int16_t)y->v6 - (int16_t)x->v6;
    if (lf_sortmode == 3) return (int16_t)y->v8 - (int16_t)x->v8;
    return 0;
}

static int lf_list(Game *g, int n)
{
    if (LRscr != n) lf_list_build(g, n);
    lf_draw_screen(g, n);
    const uint8_t *e = lf_layout(g, 0x92);
    if (!e) return -1;
    LfEl B, C; lf_el(e, &B); lf_el(e + 11, &C);
    char t[48];
    snprintf(t, sizeof t, "%d", LRn); lf_mfont_c(g, C.x0, C.x1, C.y0 + 6, t, 0, LC(g, 5));
    int col = LC(g, 5), top = 0, sel = g->lg_row;
    if (sel >= 0xC && LRn >= 0x18) top = LRn - 0xC < sel ? LRn - 0x18 : sel - 0xC;
    int y = B.y0 + 0x1E;
    for (int k = 0; k < 0x18 && top < LRn; k++, top++) {
        if (lmpress && top != sel && lmx >= B.x0 + 6 && lmx <= B.x1 && lmy >= y && lmy <= y + 10) { g->lg_row = top; lmpress = 0; g->ui.clicks++; }
        if (top == sel) {
            lf_hv(B.x0 + 8, y, B.x1 - 4, y, 0x20); lf_hv(B.x0 + 8, y + 0xC, B.x1 - 4, y + 0xC, 0x20);
            y += 2;
            lf_fill(B.x0 + 8, y, B.x1 - B.x0 - 0xC, 10, 0x21);
            lf_hv(B.x0 + 6, y, B.x0 + 6, y + 10, 0x20); lf_hv(B.x1 - 4, y, B.x1 - 4, y + 10, 0x20);
        } else if (top == sel + 1) y += 2;
        const LfRow *l = &LR[top];
        lf_mfont(g, B.x0 + 0xC, y, l->name, 0, col);
        if (n == 0x10) {
            snprintf(t, sizeof t, "%d%%", l->v6); lf_mfont_c(g, B.x0 + 0xFA, B.x0 + 0x15E, y, t, 0, col);
            snprintf(t, sizeof t, "%d", l->v8); lf_mfont_c(g, B.x0 + 0x15E, B.x0 + 0x1C2, y, t, 0, col);
        } else if (n == 0xE) {
            snprintf(t, sizeof t, "%d", l->v4); lf_mfont_c(g, B.x0 + 0xFA, B.x0 + 0x15E, y, t, 0, col);
            snprintf(t, sizeof t, "%d", l->v6); lf_mfont_c(g, B.x0 + 0x15E, B.x0 + 0x1C2, y, t, 0, col);
        } else {
            snprintf(t, sizeof t, "%d", l->v4); lf_mfont_c(g, B.x0 + 0xDC, B.x0 + 0x140, y, t, 0, col);
            snprintf(t, sizeof t, "%d", l->v6); lf_mfont_c(g, B.x0 + 0x140, B.x0 + 0x1A4, y, t, 0, col);
            snprintf(t, sizeof t, "%d", l->v4 * l->v6); lf_mfont_c(g, B.x0 + 0x1A4, B.x0 + 0x208, y, t, 0, col);
        }
        y += 0xC;
    }
    int code = lf_buttons(g, NULL);
    switch (code) {
    case 0: if (g->lg_row + 1 < LRn) g->lg_row++; break;
    case 1: if (g->lg_row > 0) g->lg_row--; break;
    case 12: lf_sortmode = lf_sortmode % 3 + 1; qsort(LR, (size_t)LRn, sizeof *LR, lf_row_cmp); break;
    }
    return code;
}

/* ------------------------------------------------------------------ vignette d'un article (0x3EF1D) : première image de
   son animation, centrée, réduite seulement si elle dépasse le cadre */
static void lf_spr_m(const SpriteSet *s, int idx, int x0, int y0, int mirror, int w256)
{
    if (LF_skip || !s || idx < 0 || idx >= s->count) return;
    Surface8 to = { LF.px, 320, 200 };
    if (w256 == 256) { spr_draw_ex(&to, s, idx, x0 >> 1, y0 >> 1, mirror); return; }
    spr_draw_scaled(&to, s, idx, x0 >> 1, y0 >> 1, s->e[idx].w * w256 >> 8, s->e[idx].h * w256 >> 8, mirror);
}
static void lf_icon(Game *g, int x0, int y0, int x1, int y1, int frame)
{
    const AnimSet *a = &g->anim; const SpriteSet *s = &g->spr;
    if (frame <= 0 || frame >= a->nfra) return;
    const AnimFrame *f = &a->fra[frame];
    int mx = 0x7FFF, my = 0x7FFF, bw = (x1 - x0) >> 1, bh = (y1 - y0) >> 1, guard = 0, fw = -0x7FFF, fh = -0x7FFF;
    for (int e = f->elem; e > 0 && e < a->nele && guard++ < 256; e = a->ele[e].next) {   /* NEXT: the size of what is drawn (the file's own is not for the wide ones) */
        const AnimElem *el = &a->ele[e]; int k = el->tab_off / 6;
        if ((el->flags & 0x80) || k >= s->count) continue;
        if (el->x < mx) mx = el->x;
        if (el->y < my) my = el->y;
        if (el->x + s->e[k].w > fw) fw = el->x + s->e[k].w;
        if (el->y + s->e[k].h > fh) fh = el->y + s->e[k].h;
    }
    int sc = 256; fw -= mx; fh -= my;
    if (fw <= 0 || fh <= 0) return;
    if (bw < fw || bh < fh) { int sx = (bw << 8) / fw, sy = (bh << 8) / fh; sc = sx < sy ? sx : sy; }
    int ox = (x0 >> 1) + (bw - (fw * sc >> 8)) / 2, oy = (y0 >> 1) + (bh - (fh * sc >> 8)) / 2;
    guard = 0;
    for (int e = f->elem; e > 0 && e < a->nele && guard++ < 256; e = a->ele[e].next) {
        const AnimElem *el = &a->ele[e];
        if (el->flags & 0x80) continue;
        lf_spr_m(s, el->tab_off / 6, (ox + ((el->x - mx) * sc >> 8)) * 2, (oy + ((el->y - my) * sc >> 8)) * 2, el->flags & 1, sc);
    }
}

/* texte coupé aux espaces dans un cadre (0x40BBC) : on avance de largeur + 2 (espace 8) ; au-delà de x1, on écrit jusqu'au
   dernier espace et l'on reprend après lui, à la ligne suivante (hauteur 0xD7765 + 2) */
static void lf_wrap(Game *g, int x0, int y0, int x1, int y1, const char *t, int col)
{
    int hgt = lf_sh(&g->font, g->rules.tab[0xB5218 - 0xB0000], 2), y = y0;
    char line[256];
    while (*t) {
        int x = x0, i = 0, sp = 0;
        for (;; i++) {
            if (!t[i]) { snprintf(line, sizeof line, "%s", t); lf_mfont(g, x0, y, line, 0, col); return; }
            x += t[i] == ' ' ? 8 : lf_sw(&g->font, lf_mf_glyph(g, (unsigned char)t[i]), 2) + 2;
            if (x >= x1) break;
            if (t[i] == ' ') sp = i;
        }
        int n = sp < 255 ? sp : 255;
        memcpy(line, t, (size_t)n); line[n] = 0;
        lf_mfont(g, x0, y, line, 0, col);
        t += sp + 1;
        y += hgt + 2;
        if (y > y1) return;
    }
}

/* ------------------------------------------------------------------ écrans d'achat (0x360C5 + 0x370EC) */
static int lf_buy(Game *g, int scr, LgItem *it, int n)
{
    World *w = &g->w; const Rules *r = &g->rules;
    lf_draw_screen(g, scr);
    const uint8_t *e = lf_layout(g, 0x83);
    if (!e) return -1;
    for (int k = g->lg_cur - 2, s = 0; k <= g->lg_cur + 2; k++, s++) {         /* carrousel : 5 cadres */
        LfEl b; lf_el(e + s * 11, &b);
        if (k < 0 || k >= n) continue;
        if (it[k].dear) lf_fill(b.x0 + 8, b.y0 + 8, b.x1 - 8 - (b.x0 + 8), b.y1 - 8 - (b.y0 + 8), KC(g, K77C));
        const ItemDef *d = &g->defs[it[k].def];
        lf_icon(g, b.x0 + 8, b.y0 + 8, b.x1 - 8, b.y1 - 8, anim_first(&g->anim, d->anim));
    }
    LfEl nb; lf_el(e + 5 * 11, &nb);
    char t[96];
    if (!n) return lf_buttons(g, NULL);
    const ItemDef *d = &g->defs[it[g->lg_cur].def];
    if (scr == 1) snprintf(t, sizeof t, "%s %d.%d", mdl_name(g, 0, d->model), w->r_version[d->model] / 10, w->r_version[d->model] % 10);
    else snprintf(t, sizeof t, "%s", d->name[0] ? mdl_name(g, d->kind == ITEM_STAFF ? 2 : d->kind == ITEM_SHOP ? 1 : 3, d->model) : "");
    char up[96]; lf_up_name(g, t, up, sizeof up);
    lf_mfont_c(g, nb.x0, nb.x1, nb.y0 + 6, up, 0, LC(g, 5));
    const uint8_t *f80 = lf_layout(g, 0x80); LfEl db; if (f80) lf_el(f80, &db);
    int col = LC(g, 5);
    if (scr == 1) {
        int m = d->model, dd = w->r_dur[m], rl = w->r_rel[m], v = dd ? (int)(((unsigned)dd * (unsigned)rl) >> 14) : 8;
        lf_value(g, 0x98, 0, lgg(g, 23, w->r_excite[m] / 10));
        lf_value(g, 0x98, 1, lgg(g, 23, !dd ? 8 : v < 10 ? v : 9));
        lf_vfmt(g, 0x98, 2, "%d", w->r_seats[m]);
        lf_vfmt(g, 0x98, 4, "%d", (int)w->r_cost[m]);
        if (f80) lf_wrap(g, db.x0 + 0x10, db.y0 + 4, db.x1 - 0x10, db.y1 - 8, lgg(g, 5, r->ride[m].desc), col);
    } else if (scr == 2) {
        const ShopModel *sm = &r->shop[d->model]; int m = d->model, y = 0x100;
        if (sm->cat == 8) {
            lf_mfont(g, 0x16, y, lang(g, 0x458 / 4), 0, col); lf_value(g, 0x98, 0, lgg(g, 23, sm->appeal / 10));
            lf_mfont(g, 0x16, y += 0x14, lang(g, 0x464 / 4), 0, col); lf_vfmt(g, 0x98, 1, "%d", w->s_value[m]);
            lf_mfont(g, 0x16, y += 0x14, lang(g, 0x468 / 4), 0, col); lf_vfmt(g, 0x98, 2, "%d", w->s_price[m]);
        } else {
            lf_mfont(g, 0x16, y, lang(g, 0x1E0 / 4), 0, col); lf_value(g, 0x98, 0, lang(g, sm->goods));
            lf_mfont(g, 0x16, y += 0x14, lang(g, 0x1D8 / 4), 0, col);
            lf_vfmt(g, 0x98, 1, "%d", sm->stock < 0 ? w->s_value[m] : w->park.stock[sm->stock].cost);
            lf_mfont(g, 0x16, y += 0x14, lang(g, 0x1DC / 4), 0, col); lf_vfmt(g, 0x98, 2, "%d", w->s_price[m]);
        }
        lf_mfont(g, 0x16, y += 0x28, lang(g, 0x3C4 / 4), 0, col); lf_vfmt(g, 0x98, 4, "%ld", it[g->lg_cur].price);
        if (f80) lf_wrap(g, db.x0 + 0x10, db.y0 + 4, db.x1 - 0x10, db.y1 - 8, lgg(g, 13, sm->desc), col);
    } else if (scr == 3) {
        lf_value(g, 0x98, 1, "?");                                   /* 0xB016B */
        lf_vfmt(g, 0x98, 3, "%d", r->staff[d->model].salary);          /* +0x24 */
        if (f80) lf_wrap(g, db.x0 + 0x10, db.y0 + 4, db.x1 - 0x10, db.y1 - 8, lgg(g, 14, r->staff[d->model].desc), col);
    } else {
        lf_vfmt(g, 0x98, 4, "%ld", it[g->lg_cur].price);
        if (f80) lf_wrap(g, db.x0 + 0x10, db.y0 + 4, db.x1 - 0x10, db.y1 - 8, lgg(g, 15, r->decor[d->model].desc), col);
    }
    return lf_buttons(g, NULL);
}

/* ------------------------------------------------------------------ état des visiteurs (0x36BFC à l'ouverture, 0x398DF) */
typedef struct { int16_t x, y, tx, home, frame; uint8_t dir, type, state, mood, timer; } LfWalk;   /* 0xCC818 : 15 octets */
static LfWalk PW[40];
static int lf_rnd(Game *g) { return rnd(&g->sim, 0x8000); }                       /* 0x18B92 brut */
static int lf_panim(Game *g, int type, int k) { return anim_first(&g->anim, g->rules.tab[0xB49F4 - 0xB0000 + type * 0x24 + k * 2] | g->rules.tab[0xB49F5 - 0xB0000 + type * 0x24 + k * 2] << 8); }

static void lf_moods(Game *g)                                                     /* 0x4091A */
{
    World *w = &g->w; Park *p = &w->park; int pres = (int16_t)p->present, i = 0;
    if (pres > 0) {
        int a = (uint16_t)p->n_happy * 0x14 / pres & 0xFF, b = (uint16_t)p->n_meh * 0x14 / pres & 0xFF, c = (0x14 - a) & 0xFF;
        for (; a; a--) { if (i < 40) PW[i].mood = 1; i++; }
        for (; b; b--) { if (i < 40) PW[i].mood = 2; i++; }
        for (; c; c--) { if (i < 40) PW[i].mood = 3; i++; }
        for (; i < 0x14; i++) PW[i].mood = 6;
    }
    int n4 = 0, n1 = 0, n2 = 0, n3 = 0;
    for (int k = 1; k < MAX_OBJ; k++) {
        const Obj *o = &w->o[k]; if (o->cls != CL_PEEP) continue;
        if ((int8_t)o->food < 4) { if ((int8_t)o->drink < 4) n3++; else n2++; }
        else if ((int8_t)o->drink < 4) n1++; else n4++;
    }
    int tot = n4 + n3 + n2 + n1;
    if (tot) {
        int k = 0x14;
        for (int c = n3 * 0x14 / tot; c; c--) { if (k < 40) PW[k].mood = 8; k++; }
        for (int c = n2 * 0x14 / tot; c; c--) { if (k < 40) PW[k].mood = 4; k++; }
        for (int c = n1 * 0x14 / tot; c; c--) { if (k < 40) PW[k].mood = 5; k++; }
        for (; k < 0x28; k++) PW[k].mood = 6;
    }
}

static void lf_visitors_init(Game *g)                                            /* 0x36BFC */
{
    const uint8_t *e = lf_layout(g, 0x99); LfEl b; lf_el(e, &b);
    int c18 = 0, c20 = 0, c1c = 0, c14 = 0, pres = (int16_t)g->w.park.present;
    for (int k = 0, tx = 0x34; tx < 0x24F; k++, tx += 0x1C) {
        LfWalk *a = &PW[k], *z = &PW[0x14 + k];
        z->state = a->state = pres < 1 ? 3 : 1;
        a->type = (uint8_t)(lf_rnd(g) % 8); z->type = (uint8_t)(lf_rnd(g) % 8);
        a->y = 0x62; z->y = 0xAA; a->tx = z->tx = (int16_t)tx;
        if (!(lf_rnd(g) & 0x10)) { a->x = (int16_t)(b.x0 - 0x1E - c18++ * 0x14); z->x = (int16_t)(b.x1 + 0x1E + c20++ * 0x14); }
        else { a->x = (int16_t)(b.x1 + 0x14 + c1c++ * 0x14); z->x = (int16_t)(b.x0 - 0x14 - c14++ * 0x14); }
        a->home = a->x; z->home = z->x;
        a->dir = a->home < 0 ? 1 : 3; z->dir = z->home < 0 ? 1 : 3;
        a->frame = (int16_t)lf_panim(g, a->type, a->dir); z->frame = (int16_t)lf_panim(g, z->type, z->dir);
        a->timer = z->timer = 0;
    }
    lf_moods(g);
    g->lg_row = 0;                                                                /* 0xB14ED */
}

static void lf_anim_at(Game *g, int frame, int x, int y)                        /* 0x209B5 : image d'animation à l'échelle 1 */
{
    const AnimSet *a = &g->anim;
    if (frame <= 0 || frame >= a->nfra) return;
    int guard = 0;
    for (int e = a->fra[frame].elem; e > 0 && e < a->nele && guard++ < 256; e = a->ele[e].next)
        lf_spr_m(&g->spr, a->ele[e].tab_off / 6, x + a->ele[e].x * 2, y + a->ele[e].y * 2, a->ele[e].flags & 1, 256);
}
static int lf_first_spr(Game *g, int frame)
{
    const AnimSet *a = &g->anim;
    if (frame <= 0 || frame >= a->nfra) return -1;
    int e = a->fra[frame].elem; return e > 0 && e < a->nele ? a->ele[e].tab_off / 6 : -1;
}

static int lf_visitors(Game *g)
{
    World *w = &g->w; Park *p = &w->park; const Rules *r = &g->rules;
    int pres = (int16_t)p->present;
    int C[6] = { KC(g, K76F), lf_rgb(g, 0x15, 0x15, 0x15), 0, 0, KC(g, K77E), 0 };
    C[0] = lf_rgb(g, 0x3F, 0x3F, 0x22); C[2] = lf_rgb(g, 0x10, 0x28, 9); C[3] = lf_rgb(g, 0x12, 0x22, 0x3A); C[5] = lf_rgb(g, 0x2A, 0x3E, 0x3F);
    lf_draw_screen(g, 0x13);
    const uint8_t *e = lf_layout(g, 0x99);
    LfEl el[16]; int ne = 0; for (const uint8_t *q = e; q && ne < 16 && lf_el(q, &el[ne]); q += 11) ne++;
    /* textes et légende posés à l'ouverture (0x36BFC) */
    lf_mfont_c(g, el[1].x0, el[1].x1, el[1].y0 + 6, lang(g, 0x4DC / 4), 1, LC(g, 5));
    static const int LEG[3] = { 0x92, 0x36, 0xA7 };
    for (int k = 0; k < 3; k++) {
        LfEl *b = &el[2 + k];
        lf_fill(LT + b->x0, b->y0 + LT, b->x1 - b->x0 - LT, b->y1 - b->y0 - LT, LEG[k]);
        lf_mfont(g, b->x1 + 8, b->y0, lang(g, (0x4C4 + 4 * k) / 4), 0, LC(g, 5));
    }
    char t[64];
    snprintf(t, sizeof t, "%s %d", lgg(g, 6, 0xCC / 4), pres); lf_mfont(g, 0x132, 0xE, t, 0, LC(g, 5));
    snprintf(t, sizeof t, "%s %d", lgg(g, 6, 0xD0 / 4), p->last_bus & 0xFF); lf_mfont(g, 0x132, 0x1A, t, 0, LC(g, 5));
    for (int k = 0; k < 0x14; k++) {                                              /* bulles au-dessus de la première rangée */
        LfWalk *a = &PW[k];
        if (a->state != 2 && a->state != 4) continue;
        int s = a->mood == 1 ? 0x5B8 / 6 : a->mood == 2 ? 0x5C4 / 6 : a->mood == 3 ? 0x5BE / 6 : -1;
        if (s >= 0) lf_spr(&g->mreq, s, a->x - 0x12, a->y - 0x16, 1, -1);
    }
    for (int k = 0; k < 40; k++) {
        LfWalk *a = &PW[k];
        int base = g->rules.tab[0xB49F4 - 0xB0000 + a->type * 0x24] | g->rules.tab[0xB49F5 - 0xB0000 + a->type * 0x24] << 8;
        if (a->timer-- == 0) {
            a->frame = (int16_t)anim_next(&g->anim, a->frame);
            if (a->state >= 1 && a->state <= 3) a->timer = 3; else if (a->state == 4) a->timer = 2; else if (a->state == 5) a->timer = 3;
        }
        switch (a->state) {
        case 1:
            if (a->dir == 1) { a->x += 8; if (a->x < a->tx) break; } else { a->x -= 8; if (a->x > a->tx) break; }
            a->x = a->tx; a->state = 2; a->dir = 2; a->frame = (int16_t)anim_first(&g->anim, base + a->dir);
            if (a->mood == 3) a->dir = 0;
            else if ((a->mood >= 4 && a->mood <= 6) || a->mood == 8) a->state = 5;
            break;
        case 2:
            if ((lf_rnd(g) & 0x5F) == 0x5F) {
                int k2 = 0;
                if (a->mood == 1) { int q = lf_rnd(g) % 3; k2 = q == 0 ? 3 : q == 1 ? 7 : 10; }
                else if (a->mood == 2) k2 = lf_rnd(g) % 2 ? 6 : 2;
                else if (a->mood == 3) k2 = lf_rnd(g) % 2 ? 9 : 5;
                a->state = 4; a->timer = 0; a->frame = (int16_t)lf_panim(g, a->type, k2);
            }
            break;
        case 3:
            if (a->x != a->home) a->x += a->dir == 1 ? 8 : -8;
            if (pres > 0) { a->state = 1; a->dir = a->home < 0 ? 1 : 3; a->frame = (int16_t)anim_first(&g->anim, base + a->dir); a->timer = 0; }
            break;
        case 4:
            if (a->frame > 0 && a->frame < g->anim.nfra && (g->anim.fra[a->frame].flags & 1)) {
                a->dir = a->mood == 3 ? 0 : 2; a->state = 2; a->frame = (int16_t)anim_first(&g->anim, base + a->dir);
            }
            break;
        case 5: {
            int an = a->mood == 4 ? 0x434 / 2 - 1 : 0, sp;
            an = a->mood == 4 ? 0x432 / 2 : a->mood == 5 ? 0x434 / 2 : a->mood == 6 ? 0x4E4 / 2 : a->mood == 8 ? 0x430 / 2 : -1;
            if (an >= 0 && (sp = lf_first_spr(g, anim_first(&g->anim, an))) >= 0 && a->frame > 0 && a->frame < g->anim.nfra)
                lf_spr(&g->spr, sp, a->x - 0x14, a->y - g->anim.fra[a->frame].h * 2 - lf_sh(&g->spr, sp, 2) + 4, 2, -1);
            break;
        }
        }
        if (pres == 0 && a->state != 4 && a->state != 3) {
            a->state = 3; a->dir = a->home < a->x ? 3 : 1; a->frame = (int16_t)anim_first(&g->anim, base + a->dir);
        }
        lf_anim_at(g, a->frame, a->x - el[0].x0 + 4, a->y - el[0].y0 + 4);
    }
    if ((w->clock & 0xF) == 0xF) lf_moods(g);
    /* pensées : en-têtes (cadres 5 / 6) et trois par colonne (cadres 8..10 / 11..13) */
    int pg = g->lg_row;
    for (int k = 0; k < 2; k++) {
        if (pg >= r->nthought[k]) continue;
        LfEl *b = &el[5 + k];
        int cat = r->thought[k][pg].cat;
        lf_fill(b->x0 + 2, b->y0 + 2, 0x12, 0xE, C[cat < 6 ? cat : 0]);
        lf_mfont_c(g, b->x0, b->x1, b->y0 + 4, lgg(g, 19, cat), 1, LC(g, 5));
    }
    for (int k = 0; k < 2; k++) {
        if (pg > r->nthought[k]) continue;
        for (int j = 0; j < 3 && pg + j < r->nthought[k]; j++) {
            LfEl *b = &el[8 + 3 * k + j];
            int sp = lf_first_spr(g, anim_first(&g->anim, r->thought[k][pg + j].anim));
            if (sp >= 0) lf_spr(&g->spr, sp, b->x0, b->y0, 2, -1);
            lf_wrap(g, b->x0 + 0x32, b->y0, b->x1, b->y1, lgg(g, 19, r->thought[k][pg + j].text), LC(g, 5));
        }
    }
    int code = lf_buttons(g, NULL);
    int mx = r->nthought[0] > r->nthought[1] ? r->nthought[0] : r->nthought[1];
    if (code == 0 && g->lg_row + 1 < mx) g->lg_row++;                            /* 0xB14ED < 0xB14EF / 0xB14F0 */
    if (code == 1 && g->lg_row > 0) g->lg_row--;
    return code;
}

/* ------------------------------------------------------------------ carte (0x40641 à l'ouverture, 0x3F975 chaque image)
   Fond MMAP-0.DAT, 64 × 64 cases de 8 × 4 points à (0x40, 0x4C) colorées par 0xB44DB[type × 4], objets réduits
   (0x67182 : largeur / 6, hauteur / 8), cadre de la vue en pointillé blanc ; un clic y centre la vue et ferme. */
static uint8_t *MAPBG; static int MAPBG_ok = -1;
/* 0x209B5 avec 0xD667C = 8 → 0x67182 : chaque élément de l'image réduit (1 point sur 6 × 8, repère des objets de la
   carte), placé depuis l'origine (ox, oy) à ses décalages réduits de même */
static void lf_map_anim(Game *g, int frame, int ox, int oy)
{
    const AnimSet *a = &g->anim;
    if (frame <= 0 || frame >= a->nfra) return;
    int guard = 0;
    for (int e = a->fra[frame].elem; e > 0 && e < a->nele && guard++ < 256; e = a->ele[e].next) {
        const AnimElem *el = &a->ele[e]; int sp = el->tab_off / 6;
        if (sp <= 0 || sp >= g->spr.count) continue;
        SpriteEntry se = g->spr.e[sp];
        const uint8_t *p = g->spr.dat + se.off, *end = g->spr.dat + g->spr.datlen;
        int x = 0, y = 0;
        while (y < se.h && p < end) {
            uint8_t b = *p++;
            if (b == 0) { x = 0; y++; continue; }
            if (b & 0x80) { x += 256 - b; if (p >= end) break; b = *p++; }
            for (int k = 0; k < b && p < end; k++, x++, p++)
                if (!(y % 8) && !(x % 6)) lf_px(ox + (el->x + ((el->flags & 1) ? se.w - 1 - x : x)) / 6 * 2, oy + (el->y + y) / 8 * 2, *p);
        }
    }
}
static void lf_scaled_anim(Game *g, int frame, int cx, int by, int W, int H)
{
    const AnimSet *a = &g->anim;
    if (frame <= 0 || frame >= a->nfra || W <= 0 || H <= 0) return;
    const AnimFrame *f = &a->fra[frame];
    int mx = 0x7FFF, my = 0x7FFF, guard = 0;
    for (int e = f->elem; e > 0 && e < a->nele && guard++ < 256; e = a->ele[e].next) { if (a->ele[e].x < mx) mx = a->ele[e].x; if (a->ele[e].y < my) my = a->ele[e].y; }
    if (!f->w || !f->h) return;
    guard = 0;
    for (int e = f->elem; e > 0 && e < a->nele && guard++ < 256; e = a->ele[e].next) {
        const AnimElem *el = &a->ele[e]; int sp = el->tab_off / 6;
        if (el->flags & 0x80 || sp < 0 || sp >= g->spr.count) continue;
        SpriteEntry se = g->spr.e[sp];
        const uint8_t *p = g->spr.dat + se.off, *end = g->spr.dat + g->spr.datlen; int x = 0, y = 0;
        while (y < se.h && p < end) {                            /* one dot of 6 x 8 */
            uint8_t b = *p++;
            if (b == 0) { x = 0; y++; continue; }
            if (b & 0x80) { x += 256 - b; if (p >= end) break; b = *p++; }
            if (!(y & 7)) for (int k = 0; k < b; k++) {
                int i = (el->flags & 1) ? se.w - 1 - (x + k) : x + k;
                if (i % 6 == 0) lf_px(cx - W + (el->x - mx + i) / 6 * 2, by - H * 2 + (el->y - my + y) / 8 * 2, p[k]);
            }
            x += b; p += b;
        }
    }
}

/* 0x7F0B0 + 0x55EFA(src, dst, 400) : les fonds d'écran (MMAP-0, MSTATE-0, MSHARE-0, MRES-0, MSTOCK-0) sont des images
   brutes de 320 × 200 (64 000 octets, sans compression) ; en SVGA chaque point est doublé dans les deux sens
   (640 × 400) et les lignes 400 à 479 sont mises à zéro. */
/* NEXT: one picture is in memory at a time; a background is known by its file's name */
static uint8_t *lf_load_bg(Game *g, const char *name)
{
    char p[300]; snprintf(p, sizeof p, "%s/%s", g->datadir, name);
    FILE *f = fopen(p, "rb"); if (!f) return NULL;
    fclose(f);
    return (uint8_t *)name;
}
static void lf_bg(const uint8_t *bg)
{
    static const uint8_t *have; static uint32_t pix[320 * 200 / 4];
    if (LF_skip) return;
    if (!bg) { lf_fill(0, 0, 640, 400, 0); return; }
    if (have != bg) {
        char p[300]; snprintf(p, sizeof p, "%s/%s", LFg->datadir, (const char *)bg);
        FILE *f = fopen(p, "rb"); memset(pix, 0, sizeof pix);
        if (f) { if (fread(pix, 1, sizeof pix, f) == sizeof pix) have = bg; fclose(f); }
    }
    memcpy(LF.px, pix, sizeof pix);
}
static void lf_bg400(const uint8_t *bg) { lf_bg(bg); }
/* ... and one set of a screen's own sprites: the set before goes, its ok back to "not loaded" */
static SpriteSet *EX_set; static int *EX_ok;
static int ex_load(int *ok, SpriteSet *s, const char *dir, const char *tab, const char *dat)
{
    if (EX_set) { spr_free(EX_set); *EX_ok = -1; EX_set = NULL; }
    if (spr_load(s, dir, tab, dat)) return -1;
    EX_set = s; EX_ok = ok;
    return 0;
}

static int lf_map(Game *g)
{
    World *w = &g->w;
    if (MAPBG_ok < 0) { MAPBG = lf_load_bg(g, "MMAP-0.DAT"); MAPBG_ok = MAPBG != NULL; }
    lf_bg(MAPBG);
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++)
        lf_fill(0x40 + x * 8, 0x4C + y * 4, 8, 4, g->rules.tab[0xB44DB - 0xB0000 + w->map[y][x].type * 4]);
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) {             /* objets de la case */
        const Tile *t = &w->map[y][x];
        if (t->dmodel && t->dmodel <= g->rules.ndecor && g->rules.decor[t->dmodel - 1].id < 0) {   /* arbre : occupant négatif (0x40DA6) */
            int v = -g->rules.decor[t->dmodel - 1].id;                 /* 0x3F975 : animation 0xB44C1[−occupant], en (case + 5, case + 2) */
            int an = g->rules.tab[0xB44C1 - 0xB0000 + 2 * v] | g->rules.tab[0xB44C2 - 0xB0000 + 2 * v] << 8;
            lf_map_anim(g, anim_first(&g->anim, an), 0x40 + x * 8 + 5, 0x4C + y * 4 + 2);
            continue;                                                  /* une case d'arbre n'a pas d'objet */
        }
        if (t->bld > 0 && w->o[t->bld].ax == x && w->o[t->bld].ay == y) {
            const Obj *o = &w->o[t->bld]; const AnimFrame *f = o->frame > 0 && o->frame < g->anim.nfra ? &g->anim.fra[o->frame] : NULL;
            if (f) lf_scaled_anim(g, o->frame, 0x40 + x * 8 + 4, 0x4C + y * 4 + 4, f->w / 6, f->h / 8);
        }
        for (int q = t->occ, guard = 0; q > 0 && q < MAX_OBJ && guard < 64; q = w->o[q].tnext, guard++) {
            const Obj *o = &w->o[q]; const AnimFrame *f = o->frame > 0 && o->frame < g->anim.nfra ? &g->anim.fra[o->frame] : NULL;
            if (f) lf_scaled_anim(g, o->frame, 0x40 + x * 8 + 4, 0x4C + y * 4 + 4, f->w / 6, f->h / 8);
        }
    }
    char nm[64]; lf_up_name(g, w->park.park_name, nm, sizeof nm);
    lf_big(g, 0x14C - lf_big_w(g, nm) / 2, 0x16, nm);
    /* cadre de la vue : 640 / 48 = 13 cases de large, (32 + 400 − 1) / 32 = 15 de haut, centré sur la vue actuelle */
    int ctx, cty; screen_to_tile(g, world_w / 2, world_h / 2, &ctx, &cty);
    int tw = 0x18 * lg_vs(g), th = 0x10 * lg_vs(g), vw = 640 / tw, vh = (th + 400 - 1) / th, vx = ctx - vw / 2, vy = cty - vh / 2, clicked = 0;   /* 0xD663A / 0xD6654 : 0x18 × 0x10 en SVGA */
    if (lmx >= 0x40 && lmx <= 0x40 + 64 * 8 && lmy >= 0x4C && lmy <= 0x4C + 64 * 4) {
        vx = (lmx - 0x40) / 8 - vw / 2; vy = (lmy - 0x4C) / 4 - (vh + 0) / 2; clicked = 1;
    }
    if (vx < 0) vx = 0;
    if (vx + vw > 64) vx = 64 - vw;
    if (vy < 0) vy = 0;
    if (vy + vh > 64) vy = 64 - vh;
    static unsigned dots; int white = KC(g, K77E);
    for (int i = 0; i < vw * 8; i++) { if (++dots & 8) lf_px(0x40 + vx * 8 + i, 0x4C + vy * 4, white); if (++dots & 8) lf_px(0x40 + vx * 8 + i, 0x4C + (vy + vh) * 4, white); }
    for (int i = 0; i < (vh - 2) * 4; i++) { if (++dots & 8) lf_px(0x40 + vx * 8, 0x4C + (vy + 1) * 4 + i, white); if (++dots & 8) lf_px(0x40 + (vx + vw) * 8, 0x4C + (vy + 1) * 4 + i, white); }
    if (lmpress && clicked) {                                    /* 0x184DF : la vue sur ces cases, retour au parc */
        int tx = vx + vw / 2, ty = vy + vh / 2;
        w->camx = (int16_t)(tx * 24 + ty * 8 + 12 - world_w / 2); w->camy = (int16_t)(ty * 16 + 8 - world_h / 2);
        lmpress = 0; g->ui.clicks++;
        return 1;
    }
    return 0;
}

/* ------------------------------------------------------------------ livre de comptes (0x77A55 à l'ouverture, 0x77B08)
   Fond MSTATE-0.DAT avec sa palette MSTAP-0.DAT ; éléments 0xBE511 (11 octets : genre, x, y, l, h, texte) :
   1 nom du parc (MFONT), 2 texte LANG 6, 3 lignes (colonnes = x des éléments 3..7 × 4, pas 6, jusqu'à y de l'élément 7 − 6),
   8 solde final, 9 zone qui ferme (avec Entrée / Espace). Couleur 0x5A. */
static uint8_t *LEDBG; static Palette LEDPAL; static int LED_ok = -1;
static int lf_ledger(Game *g, Palette **pal)
{
    Park *p = &g->w.park;
    if (LED_ok < 0) {
        LEDBG = lf_load_bg(g, "MSTATE-0.DAT"); LED_ok = LEDBG != NULL;
        if (pal_load(&LEDPAL, g->datadir, "MSTAP-0.DAT") != 0) LEDPAL = g->pal;
    }
    *pal = &LEDPAL;
    lf_bg(LEDBG);
    const uint8_t *T = &g->rules.tab[0xBE511 - 0xB0000];
    int col = 0x5A, bottom = (int16_t)(T[7 * 11 + 3] | T[7 * 11 + 4] << 8), closed = 0;
    char t[96];
    for (int k = 0; T[k * 11]; k++) {
        const uint8_t *e = &T[k * 11]; int ty = e[0], x = (int16_t)(e[1] | e[2] << 8), y = (int16_t)(e[3] | e[4] << 8);
        if (ty == 1) { char nm[64]; lf_up_name(g, p->park_name, nm, sizeof nm); lf_mfont(g, x, y, nm, 0, col); }
        else if (ty == 2) lf_tiny(g, x, y, lgg(g, 6, e[9] | e[10] << 8), col);
        else if (ty == 3) {
            int cx[5]; for (int c = 0; c < 5; c++) cx[c] = (int16_t)(T[(k + c) * 11 + 1] | T[(k + c) * 11 + 2] << 8) * 4;
            int first = p->nledger - (bottom - y) / 12; if (first < 0) first = 0;
            int32_t bal = p->led_open;
            for (int i = 0; i < first; i++) bal += p->ledger[i].amount;
            for (int i = first; i < p->nledger && y < bottom - 12; i++, y += 12) {
                const LedgerLine *l = &p->ledger[i];
                snprintf(t, sizeof t, "%d %s", l->day, lgg(g, 17, l->month)); lf_tiny(g, cx[0], y, t, col);
                lf_tiny(g, cx[1], y, lgg(g, 10, l->cat), col);   /* 0xD7BB0 */
                if (l->amount < 0) { snprintf(t, sizeof t, "%d", -l->amount); lf_tiny(g, cx[2], y, t, col); }
                else if (l->amount) { snprintf(t, sizeof t, "%d", l->amount); lf_tiny(g, cx[3], y, t, col); }
                bal += l->amount; snprintf(t, sizeof t, "%d", bal); lf_tiny(g, cx[4], y, t, col);
            }
        } else if (ty == 8) {
            int32_t bal = p->led_open; for (int i = 0; i < p->nledger; i++) bal += p->ledger[i].amount;
            snprintf(t, sizeof t, "%d", bal); lf_tiny(g, x, y, t, col);
        } else if (ty == 9) {
            int w = e[5] | e[6] << 8, h = e[7] | e[8] << 8;
            if (lmpress && lmx >= x && lmx < x + w && lmy >= y && lmy < y + h) { closed = 1; lmpress = 0; g->ui.clicks++; g->click_snd = 0x1A; }   /* 0x77B08 : BUTTON3 */
        }
    }
    return closed;
}

/* ------------------------------------------------------------------ bourse (0x4B11E ouverture, 0x4B56C image)
   Fond MSHARE-0.DAT, palette du jeu. Titres (petite police, groupe LANG 6 n° 66..71) posés sur le fond à l'ouverture.
   Ligne d'un joueur 0x4BDD6 : « %02d » J+0x95, nom (0x4C50B), argent 0x4C0B2(J+10 − J+0xE), « %03d » actions,
   « %5d » cours K+0x66. Liste de droite 0x4C167 (pas 0x0E depuis 0x32) : icône de tendance (animations 675..678),
   marques 682 (actions libres), 679 (il en a du joueur), 680 (le joueur en a), 3 lettres du nom, cours sans ses deux
   derniers chiffres. Parc choisi 0xB93B9 : sa ligne en 0xDC, au-dessus ceux qui ont de ses actions, en dessous celles
   qu'il a. Acheter (0x238..0x267, 0x104..0x123) → ordre 0x2E, vendre (y 0x128..0x145) → ordre 0x30, quitter
   (y 0x148..0x165). Messages 0x7C16C (groupe 6 n° 0x4A / 0x4B / 0x4C, 200 images). Son 0x0E en boucle. */
static int16_t lf_r16(const uint8_t *b, int o) { int16_t v; memcpy(&v, b + o, 2); return v; }
static int32_t lf_r32(const uint8_t *b, int o) { int32_t v; memcpy(&v, b + o, 4); return v; }
static void lf_commas(char *out, long v, int width, int mode)     /* 0x56E7E, modes 1 (à gauche) et 2 (sans espaces de fin) */
{
    char d[24], *o = out; int neg = v < 0;
    if (neg) { v = -v; width--; }
    int L = sprintf(d, "%ld", v), first = L < 4 ? L + 1 : (L % 3 ? L % 3 : 3);
    if (L >= 4) width -= (L - first) / 3;
    if (neg) *o++ = '-';
    for (int i = 0; i < width; i++) {
        if (i < L) { if (i == first || (i > first && (i - first) % 3 == 0)) *o++ = ','; *o++ = d[i]; }
        else if (mode == 2) break; else *o++ = ' ';
    }
    *o = 0;
}
static int lf_rgbp(const Palette *pal, int r, int gg, int b) { return pal_nearest(pal, r * 255 / 63, gg * 255 / 63, b * 255 / 63); }
static void lf_msgbar(Game *g, const Palette *pal, const char *t)  /* 0x7C16C(palette, texte) : bandeau noir en bas, texte blanc */
{
    lf_fill(0, 400 - 14 - 2, 0x280, lf_sh(&g->font, g->rules.tab[0xB5218 - 0xB0000], 2) + 4, lf_rgbp(pal, 0, 0, 0));
    lf_mfont(g, 4, 400 - 14, t, 0, lf_rgbp(pal, 0x3F, 0x3F, 0x3F));
}
static const char *lf_pname(Game *g, int k, char *buf, int n)     /* 0x4C50B : nom du parc d'un joueur */
{
    const uint8_t *J = g->w.riv.J[k];
    if (k == 0) lf_up_name(g, g->w.park.park_name, buf, n);
    else lf_up_name(g, lgg(g, 1, J[1]), buf, n);                  /* 0xD7B98 = groupe 1 ; J+0 = 1 ou 6 (autre joueur humain) n'existe pas ici */
    return buf;
}
static void lf_stock_row(Game *g, int x, int y, int k, int col, int col2, int shares)   /* 0x4BDD6 */
{
    const Rivals *R = &g->w.riv; const uint8_t *J = R->J[k]; char t[64], nm[64];
    sprintf(t, "%02d", (uint16_t)lf_r16(J, 0x95)); lf_tiny(g, x, y, t, col);
    lf_tiny(g, x + 0x20, y, lf_pname(g, k, nm, sizeof nm), col);
    lf_money(t, lf_r32(J, 10) - lf_r32(J, 0xE)); lf_tiny(g, x + 0x102, y, t, col2);
    sprintf(t, "%03d", (uint16_t)shares); lf_tiny(g, x + 0x132, y, t, col);
    sprintf(t, "%5d", (int)lf_r32(R->K[k], 0x66)); lf_tiny(g, x + 0x154, y, t, col);
}
static void lf_stock_item(Game *g, int x, int y, int k, int col)             /* 0x4C167 */
{
    const Rivals *R = &g->w.riv; const uint8_t *K = R->K[k]; char t[64], nm[64];
    int32_t price = lf_r32(K, 0x66), cap = ((uint16_t)lf_r16(K, 0x62) / 10) * price;
    int a = -1;
    if (cap < lf_r32(K, 0x6E)) {
        if (lf_r32(K, 0x72) < cap) { if (lf_r32(K, 0x6A) < price) a = 675; else if (price < lf_r32(K, 0x6A)) a = 677; }
        else a = 678;
    } else a = 676;
    if (a >= 0) lf_anim_at(g, anim_first(&g->anim, a), x + 0x68, y + 10);
    int his = lf_r16(R->J[k], 0xA3) != 0, mine = lf_r16(R->J[0], 0xA3 + k * 2) != 0;   /* il a des actions du joueur ; le joueur en a de lui */
    if (lf_r16(K, 0x60) != 0) {
        int px = x + 0x74, py = y + 10;
        if (his) { px = x + 0x72; py = y + 8; }
        if (mine) { px -= 2; py -= 2; }
        lf_anim_at(g, anim_first(&g->anim, 682), px, py);
    }
    if (his) lf_anim_at(g, anim_first(&g->anim, 679), mine ? x + 0x72 : x + 0x74, mine ? y + 8 : y + 10);
    if (mine) lf_anim_at(g, anim_first(&g->anim, 680), x + 0x74, y + 10);
    lf_pname(g, k, nm, sizeof nm); nm[3] = 0;
    lf_mfont(g, x, y, nm, 0, col);
    int n = sprintf(t, "%d", (int)price); if (n > 1) t[n - 2] = 0;
    lf_mfont(g, x + 0x3C, y, t, 0, col);
}
static uint8_t *STKBG; static int STK_ok = -1, STK_sel = -2, STK_msg, STK_cnt;
static void lf_stock_open(Game *g)                                /* 0x4B11E */
{
    if (STK_ok < 0) { STKBG = lf_load_bg(g, "MSHARE-0.DAT"); STK_ok = STKBG != NULL; }
    if (STK_sel == -2) STK_sel = (int8_t)g->rules.tab[0xB93B9 - 0xB0000];
    STK_msg = 0;
    if (g->music) { music_sfx_loop(g->music, SFX_ATMOS, 0); g->atmos_vol = 0; music_sfx_loop(g->music, 0x0E, 127); }   /* 0x81984(0, 0x15), 0x81AD0(0, 0x0E) */
}
static void lf_stock_close(Game *g) { if (g->music) music_sfx_loop(g->music, 0x0E, 0); }   /* 0x80350(0, 0x0E) ; la foule reprend seule */
static int lf_stock(Game *g)                                      /* 0x4B56C ; renvoie 1 quand on quitte */
{
    Sim *s = &g->sim; Rivals *R = &g->w.riv; char t[96];
    int full = g->w.park.mode == 2;                               /* 0xD66F1 == 2 */
    rivals_sync_in(s);
    lf_bg(STKBG);
    int c1 = lf_rgb(g, 10, 0x17, 0x2A);
    lf_tiny(g, 0x28, 10, lgg(g, 6, 66), c1); lf_tiny(g, 0x1B4, 10, lgg(g, 6, 71), c1);
    lf_tiny(g, 0x28, 0x18, lgg(g, 6, 67), c1); lf_tiny(g, 100, 0x18, lgg(g, 6, 68), c1);
    lf_tiny(g, 0x28, 0xEA, lgg(g, 6, 70), lf_rgb(g, 0x40, 0x1E, 0x1E));
    lf_tiny(g, 0x28, 0xCE, lgg(g, 6, 69), lf_rgb(g, 0x25, 0x2A, 3));
    if (!full) lf_msgbar(g, &g->pal, lgg(g, 6, 58));
    if (STK_sel != -1 && (STK_sel < 0 || STK_sel >= NPLAYERS || !R->J[STK_sel][0])) STK_sel = -1;
    int c0 = lf_rgb(g, 0x11, 0x21, 0x3A);
    int hp = (uint16_t)lf_r16(R->J[0], 2) % NPLAYERS;
    lf_stock_row(g, 0x30, 0x26, 0, lf_rgb(g, 0x18, 0x2C, 0x40), c0, lf_r16(R->K[hp], 0x60));
    long total = 0;
    for (int k = 0; k < NPLAYERS; k++)
        if (lf_r16(R->J[0], 0xA3 + k * 2) != 0 && R->J[k][0])
            total += (long)(uint16_t)lf_r16(R->J[0], 0xA3 + k * 2) * lf_r32(R->K[(uint16_t)lf_r16(R->J[k], 2) % NPLAYERS], 0x66);
    lf_commas(t, total, 0xD, 1); lf_tiny(g, 0x1B4, 0x18, t, c0);
    for (int k = 0, y = 0x32; k < NPLAYERS; k++, y += 0xE) {
        if (!R->J[k][0]) continue;
        int col = c0;
        if (lmx > 0x1B7 && lmx < 0x226 && y <= lmy && lmy < y + 0xE && full) {
            if (!lmpress) col = lf_rgb(g, 0x19, 0x19, 0x1E);          /* 0xD776F */
            else { lmpress = 0; STK_sel = k; }
        }
        if (STK_sel == k) col = lf_rgb(g, 0x3F, 0x3F, 0x3F);
        lf_stock_item(g, 0x1B8, y, k, col);
    }
    if (STK_sel != -1) {
        int sc = lf_rgb(g, 0x3F, 0x3F, 0x3F);
        lf_stock_row(g, 0x30, 0xDC, STK_sel, sc, sc, lf_r16(R->K[STK_sel], 0x60));
        for (int j = 0, y = 0xBE; j < NPLAYERS && y > 6 + 0x22; j++) {
            int v = lf_r16(R->J[j], 0xA3 + STK_sel * 2);
            if (v) { lf_stock_row(g, 0x30, y, j, sc, sc, v); y -= 0xC; }
        }
        for (int j = 0, y = 0xFA; j < NPLAYERS && y < 400 - 6; j++) {
            int v = lf_r16(R->J[STK_sel], 0xA3 + j * 2);
            if (v) { lf_stock_row(g, 0x30, y, j, sc, sc, v); y += 0xC; }
        }
        if (lmpress && full) {
            if (lmx >= 0x238 && lmy >= 0x104 && lmx <= 0x267 && lmy <= 0x123) {            /* acheter */
                if (lf_r16(R->K[STK_sel], 0x60) == 0) { STK_msg = 0x4C; STK_cnt = 200; music_sfx(g->music, 0x1F, 1); }
                else if (lf_r32(R->K[STK_sel], 0x66) < lf_r32(R->J[0], 10) - lf_r32(R->J[0], 0xE)) { music_sfx(g->music, 0x1E, 1); rivals_share_cmd(s, STK_sel, 1); }   /* ordre 0x2E */
                else { STK_msg = 0x4B; STK_cnt = 200; music_sfx(g->music, 0x1F, 1); }
                lmpress = 0;
            } else if (lmx > 0x237 && lmy > 0x127 && lmx < 0x268 && lmy < 0x146) {         /* vendre */
                if (lf_r16(R->J[0], 0xA3 + STK_sel * 2) == 0) { music_sfx(g->music, 0x1F, 1); STK_msg = 0x4A; STK_cnt = 200; }
                else { music_sfx(g->music, 0x1A, 1); rivals_share_cmd(s, STK_sel, 0); }   /* ordre 0x30 */
                lmpress = 0;
            }
        }
    }
    if (STK_msg) { lf_msgbar(g, &g->pal, lgg(g, 6, STK_msg)); if (--STK_cnt == 0) STK_msg = 0; }
    if (lmpress && lmx > 0x237 && lmy > 0x147 && lmx < 0x268 && lmy < 0x166) {
        lmpress = 0; music_sfx(g->music, 0x19, 1);   /* 0x80FE0 */
        return 1;
    }
    return 0;
}

/* ------------------------------------------------------------------ recherche (0x515A0 ouverture, 0x51780 image)
   Fond MRES-0.DAT, palette MRSPAL-0.DAT (tout l'écran), sprites MRSSPR-0 (à la place de MSPR, rechargé en sortant),
   tous dessinés × 2 (0x20F4C → 0x66DFA). Couleur des textes 0xD7773 : noir choisi sur la palette du jeu.
   Fiches de 0x1D octets à 0xB97F9 (copiées une fois, le jeu les modifie) : +0 domaine, +1 fiche texte (0x14 octets
   à 0xB9759), +2 maximum (32 bits), +6 x, +8 y, +0xA l, +0xC h, +0xE marge (signée), +0xF / +0x11 aiguille,
   +0x13 / +0x15 pastilles, +0x17 / +0x19 bouton, +0x1B image du bouton (0..3), +0x1C tours qu'il lui reste (0x53E6E).
   Fiches 0..5 : budget de chaque domaine (K+0x114, maximum = budget total) ; 6 : budget total K+0x112 (maximum 9999) et
   bouton des points libres ; 7 : points libres K+0x110 ; 8..13 : avancement K+0x120 sur 0xD3588 ; 14..19 : 24 pastilles,
   dépensé B+0x64C sur coût B+0x664. Actifs : K+0x248 + n° de fiche (domaines finis à 0, fiches 6 et 7 toujours à 1).
   Souris : boutons gauche (0xDE5AC) et droit (0xDE5AA) TENUS, donc répétés à chaque image.
   Bugs d'origine corrigés : 1) les deux boucles de répartition des points libres sont écrites « tant que reste ≠ 0
   || 200 < tour » (boucle sans fin si aucun domaine ne peut les prendre, par exemple bouton droit sur les points libres
   quand toutes les recherches sont finies) : arrêt à 200 tours ; 2) dans la répartition « on reprend », le compte
   des domaines lit K+0x248 à un index périmé (variable non initialisée quand le budget total vient de baisser) :
   index du domaine. Comportement d'origine conservé : en SVGA agrandi, la colonne d'avancement (0x11AF4, décalage
   par « shr » d'un nombre négatif) n'est dessinée que pleine ; seule l'aiguille bouge. */
static uint8_t RF[20][0x1D], RT[10][0x14], RAN[6]; static uint16_t RC1[10], RC2[10];
static uint8_t *RESBG; static Palette RESPAL; static SpriteSet RSPR; static int RES_ok = -1, RES_key;
static int ru16(int f, int o) { return (uint16_t)(RF[f][o] | RF[f][o + 1] << 8); }
static int32_t rfmax(int f) { int32_t v; memcpy(&v, &RF[f][2], 4); return v; }
static void rfsetmax(int f, int32_t v) { memcpy(&RF[f][2], &v, 4); }
static int rt16(int t, int o) { return (uint16_t)(RT[t][o] | RT[t][o + 1] << 8); }
static int rtab16(Game *g, uint32_t a) { return (uint16_t)(g->rules.tab[a - 0xB0000] | g->rules.tab[a + 1 - 0xB0000] << 8); }
static void rturn(int f, int d)                                   /* tours à faire au bouton f (et l'inverse à celui des points libres) */
{
    RF[f][0x1C] = (uint8_t)((int8_t)RF[f][0x1C] + d); RF[6][0x1C] = (uint8_t)((int8_t)RF[6][0x1C] - d);
}
static void rmoved(int f, int old, int now, int32_t max)          /* après un réglage d'un domaine à la souris */
{
    rturn(f, (int8_t)(((now - old) * 0x20) / max));
    if ((int8_t)RF[f][0x1C] == 0 && now != old) rturn(f, (now - old) / abs(now - old));
}
static void lf_knob(int f)                                        /* 0x53E6E */
{
    int8_t fr = (int8_t)RF[f][0x1B], n = (int8_t)RF[f][0x1C];
    if (n >= 1) { fr++; n--; } else if (n < 0) { fr--; n++; }
    if (fr < 0) fr = 3; else if (fr > 3) fr = 0;
    RF[f][0x1B] = (uint8_t)fr; RF[f][0x1C] = (uint8_t)n;
}
static void lf_spr_rows(const SpriteSet *s, int idx, int x0, int y0, int rows)   /* sprite × 2, ses `rows` premières rangées */
{
    if (!s || idx < 0 || idx >= s->count) return;
    SpriteEntry e = s->e[idx];
    const uint8_t *p = s->dat + e.off, *end = s->dat + s->datlen;
    int x = 0, y = 0;
    while (y < e.h && y < rows && p < end) {
        uint8_t b = *p++;
        if (b == 0) { x = 0; y++; continue; }
        if (b & 0x80) { x += 256 - b; if (p >= end) break; b = *p++; }
        for (int i = 0; i < b && p < end; i++, x++, p++) lf_px(x0 + x * 2, y0 + y * 2, *p);
    }
}
static void lf_res_open(Game *g)                                  /* 0x515A0 */
{
    Park *p = &g->w.park;
    if (RES_ok < 0) {
        memcpy(RF, &g->rules.tab[0xB97F9 - 0xB0000], sizeof RF); memcpy(RT, &g->rules.tab[0xB9759 - 0xB0000], sizeof RT);
        RESBG = lf_load_bg(g, "MRES-0.DAT");
        if (pal_load(&RESPAL, g->datadir, "MRSPAL-0.DAT") != 0) RESPAL = g->pal;
        RES_ok = RESBG && ex_load(&RES_ok, &RSPR, g->datadir, "MRSSPR-0.TAB", "MRSSPR-0.DAT") == 0;
    }
    if (p->res_total < 1) p->res_total = 1;
    rfsetmax(7, p->res_total);                                    /* 0xB98C6 */
    for (int f = 0; f < 6; f++) rfsetmax(f, p->res_total);
    RES_key = 0;
    if (g->music) { music_sfx_loop(g->music, SFX_ATMOS, 0); g->atmos_vol = 0; music_sfx_loop(g->music, 7, 127); }   /* 0x81984(0, 0x15), 0x81AD0(0, 7) */
}
static void lf_leave(Game *g)                                     /* sons en boucle des écrans plein cadre (Échap) */
{
    if (!g->music) return;
    if (g->lg_scr == 0x144) music_sfx_loop(g->music, 0x0E, 0);
    if (g->lg_scr == 0x14E) music_sfx_loop(g->music, 7, 0);
}
static int lf_research(Game *g)                                   /* 0x51780 ; renvoie 1 quand on quitte */
{
    Park *p = &g->w.park; const SpriteSet *S = &RSPR;
    int mode = p->mode, clk = lmdown, dwn = (g->ui.down & 2) != 0, mx = lmx, my = lmy, black = lf_rgb(g, 0, 0, 0);
    uint8_t act[8]; for (int d = 0; d < 8; d++) act[d] = d < 6 ? !p->res_done[d] : 1;
    int8_t full[6] = { 0 }; int l54 = 0, q = 0; char t[32];
    if (!RES_ok) { lf_fill(0, 0, 640, 400, 0); return clk; }
    lf_bg(RESBG);
    for (int f = 8; f < 14; f++) { int32_t v = g->sim.res_next[f - 8]; rfsetmax(f, v ? v : 1); }
    for (int f = 0; f < 8; f++) {
        int d = RF[f][0], x = ru16(f, 6), y = ru16(f, 8), w = ru16(f, 0xA), h = ru16(f, 0xC), m = (int8_t)RF[f][0xE];
        int32_t mv = rfmax(f);
        if (d < 6) {
            if (act[f] != 1 || !mode) continue;
            int16_t *pt = &p->res_budget[d], *fr = &p->res_free; int old = *pt, bx = ru16(f, 0x17), by = ru16(f, 0x19);
            int step = mv / 32; if (!step) step = (int16_t)mv;
            int onb = bx < mx && by < my && mx < bx + S->e[4].w && my < by + S->e[4].h;
            if (clk && x < mx && mx < x + w && y < my && my < y + h) {                    /* dans la colonne : niveau de la souris */
                int sum = *fr + *pt, lim = mv - ((my - y) * mv) / h;
                *pt = (int16_t)(sum < lim ? sum : lim); *fr = (int16_t)(sum - *pt); rmoved(f, old, *pt, mv);
            } else if (clk && x < mx && mx < x + w && y + h < my && my < y + h + m) {     /* dessous : rien */
                *fr = (int16_t)(*fr + *pt); *pt = 0; rmoved(f, old, *pt, mv);
            } else if (clk && x < mx && mx < x + w && y - m < my && my < y) {             /* dessus : tout ce qui est libre */
                int sum = *fr + *pt;
                *pt = (int16_t)(sum < mv ? sum : mv); *fr = (int16_t)(sum - *pt); rmoved(f, old, *pt, mv);
            } else if (clk && onb) {                                                        /* bouton, gauche : + 1/32 */
                if (*fr < step) { if (*fr) { rturn(f, 1); *pt = (int16_t)(*pt + *fr); *fr = 0; } }
                else { rturn(f, 1); *pt = (int16_t)(*pt + step); *fr = (int16_t)(*fr - step); }
            } else if (dwn && onb) {                                                        /* bouton, droit : − 1/32 */
                if (*pt < step) { if (*pt) { rturn(f, -1); *fr = (int16_t)(*fr + *pt); *pt = 0; } }
                else { rturn(f, -1); *pt = (int16_t)(*pt - step); *fr = (int16_t)(*fr + step); }
            }
        } else if (d == 6) {
            if (!act[f]) continue;
            int old = p->res_total;
            if (clk && mode) {
                int b4x0 = rtab16(g, 0xB9A4D), b4y0 = rtab16(g, 0xB9A4F), b4x1 = rtab16(g, 0xB9A51), b4y1 = rtab16(g, 0xB9A53);
                int b5x0 = rtab16(g, 0xB9A45), b5y0 = rtab16(g, 0xB9A47), b5x1 = rtab16(g, 0xB9A49), b5y1 = rtab16(g, 0xB9A4B);
                if (x < mx && mx < x + w && y < my && my < y + h) p->res_total = (int16_t)(mv - ((mx - x) * mv) / w);
                else if (x + w < mx && mx < m + x + w + S->e[1].w && y < my && my < y + h) p->res_total = 1;
                else if (x - m < mx && mx < x && y < my && my < y + h) p->res_total = (int16_t)mv;
                else if (b4x0 < mx && mx < b4x1 && b4y0 < my && my < b4y1) { if (p->res_total > 1) p->res_total--; }
                else if (b5x0 < mx && mx < b5x1 && b5y0 < my && my < b5y1 && p->res_total < mv) p->res_total++;
            }
            if (p->res_total != old) {                                                      /* les budgets suivent, en proportion */
                p->res_free = p->res_total;
                for (int k = 0; k < 6; k++) {
                    int r = (p->res_budget[k] << 13) / rfmax(k);
                    rfsetmax(k, p->res_total);
                    p->res_budget[k] = (int16_t)((r * rfmax(k)) / 0x2000);
                    p->res_free = (int16_t)(p->res_free - p->res_budget[k]);
                }
                rfsetmax(7, p->res_total);
                if (p->res_free < 0) { l54 = -p->res_free; p->res_free = 0; }
            }
        } else if (d == 7 && act[f]) {
            int bx = ru16(6, 0x17), by = ru16(6, 0x19);                                    /* bouton de la fiche 6 (0xB98BE) */
            int in = bx < mx && by < my && mx < bx + S->e[8].w && my < by + S->e[8].h, st = mv / 32;
            if (clk && p->res_free < p->res_total && in && mode) {                          /* gauche : on reprend aux domaines */
                if (mv < 0x20 || p->res_total < st + p->res_free) { l54 = p->res_total - p->res_free; p->res_free = p->res_total; }
                else { l54 = st; p->res_free = (int16_t)(p->res_free + st); }
                RF[6][0x1C] = (uint8_t)((int8_t)RF[6][0x1C] + 1);
                for (int k = 0, c = 0; k < 6 && c < l54; k++) if (act[k] == 1) { RF[k][0x1C] = (uint8_t)((int8_t)RF[k][0x1C] - 1); c++; }
            } else if (dwn && p->res_free > 0 && in && mode) {                              /* droit : on leur rend */
                if (mv < 0x20 || p->res_free - st < 0) { l54 = -p->res_free; p->res_free = 0; }
                else { l54 = -st; p->res_free = (int16_t)(p->res_free - st); }
                RF[6][0x1C] = (uint8_t)((int8_t)RF[6][0x1C] - 1);
                for (int k = 0, c = 0; k < 6 && l54 < c; k++) if (act[k] == 1) { RF[k][0x1C] = (uint8_t)((int8_t)RF[k][0x1C] + 1); c--; }
            }
            for (int it = 0; l54 != 0 && it <= 200; it++) {                                /* répartition entre les domaines actifs */
                int n = 0;
                for (int k = 0; k < 6; k++) if (act[k] && !full[k]) n++;
                if (n == 1) q = l54; else if (n > 1) q = l54 / n;
                if (q == 0) q = l54 < 0 ? -1 : 1;
                for (int k = 0; l54 != 0 && k < 6; k++) {
                    if (!act[k]) continue;
                    int16_t *pt = &p->res_budget[k];
                    if (l54 < 0) {
                        if (rfmax(k) < *pt - q) { l54 -= rfmax(k) - *pt; *pt = (int16_t)rfmax(k); full[k] = 1; }
                        else { *pt = (int16_t)(*pt - q); l54 -= q; }
                    } else {
                        if (*pt < q) { l54 -= *pt; *pt = 0; full[k] = 1; }
                        else { *pt = (int16_t)(*pt - q); l54 -= q; }
                    }
                }
            }
        }
    }
    for (int f = 0; f < 6; f++) {                                                           /* colonnes des domaines */
        int d = RF[f][0], x = ru16(f, 6), y = ru16(f, 8), h = ru16(f, 0xC), tt = RF[f][1];
        int l40 = h - (h * p->res_budget[d]) / rfmax(f); l40 -= l40 % 2;
        if (l40 < 1) { l40 = 0; lf_spr(S, (RAN[f] >> 2) + 0x16, x, y, 2, -1); if (++RAN[f] > 8) RAN[f] = 0; }
        if (l40 < h) {
            int idx = (RAN[f] >> 2) + 0x16;
            if (l40 > 0 && S->e[idx].h - l40 / 2 > 1) lf_spr_rows(S, idx, x, y + l40, S->e[idx].h - l40 / 2);
            if (++RAN[f] > 8) RAN[f] = 0;
        }
        lf_knob(f);
        lf_spr(S, RF[f][0x1B] + 4, ru16(f, 0x17), ru16(f, 0x19), 2, -1);
        sprintf(t, "%d", p->res_budget[d]); lf_tiny_c(g, rt16(tt, 0), rt16(tt, 2), rt16(tt, 4), t, black);
        lf_ticker(g, rt16(tt, 6), rt16(tt, 8), 9, RC1[tt]++ >> 3, lgg(g, 12, RT[tt][0xA]), black);
        if (!act[f]) lf_tiny_c(g, rt16(tt, 0xB), rt16(tt, 0xB) + 0x48, rt16(tt, 0xD), lgg(g, 12, 15), black);
        else lf_ticker(g, rt16(tt, 0xB), rt16(tt, 0xD), 9, RC2[tt]++ >> 2, lgg(g, 12, RT[tt][0xF]), black);
    }
    for (int f = 8; f < 14; f++) {                                                          /* avancement : colonne et aiguille */
        int d = RF[f][0], x = ru16(f, 6), y = ru16(f, 8), h = ru16(f, 0xC), l40;
        int s5 = (int16_t)(h - (h * (int16_t)p->res_points[d]) / rfmax(f)); s5 -= s5 % 2;
        if (h < s5) l40 = h;
        else if (s5 < 1) { lf_spr(S, 25, x, y, 2, -1); l40 = 0; }
        else l40 = s5;                                                                      /* 0x11AF4 : rien en SVGA agrandi */
        lf_spr(S, 7 - (l40 * 7) / h + 12, ru16(f, 0xF), ru16(f, 0x11), 2, -1);
    }
    for (int f = 14; f < 20; f++) {                                                         /* dépenses : 24 pastilles */
        int d = RF[f][0], x0 = ru16(f, 0x13), x = x0, y = ru16(f, 0x15);
        int n = p->res_cost[d] ? (int)((int64_t)p->res_spent[d] * 0x18 / p->res_cost[d]) : 0x18;   /* coût nul : division par 0 dans l'original */
        if (n > 0x18) n = 0x18;
        for (int i = 1; i < 0x19; i++) { lf_spr(S, n < i ? 21 : 20, x, y, 2, -1); x += 0xE; if (i % 6 == 0) { x = x0; y += 0xC; } }
    }
    int x6 = ru16(6, 6), y6 = ru16(6, 8), w6 = ru16(6, 0xA), t6 = RF[6][1], t7 = RF[7][1];
    int l3c = w6 - (p->res_total * w6) / rfmax(6); if (l3c < 0) l3c = 0;
    lf_spr(S, 1, x6 + l3c, y6, 2, -1);                                                      /* curseur du budget total */
    sprintf(t, "%d", p->res_total); lf_tiny_c(g, rt16(t6, 0), rt16(t6, 2), rt16(t6, 4), t, black);
    lf_knob(6);
    lf_spr(S, RF[6][0x1B] + 8, ru16(6, 0x17), ru16(6, 0x19), 2, -1);
    int x7 = ru16(7, 6), y7 = ru16(7, 8), w7 = ru16(7, 0xA), sw = S->e[3].w, i;            /* barre des points libres */
    int l34 = ((w7 - l3c) * p->res_free) / (rfmax(7) * sw);
    for (i = 0; i < (l34 & 0xFFFF) + 1; i++) lf_spr(S, 3, x7 + w7 - sw * i, y7, 2, -1);
    if (S->e[2].w < sw * (l34 & 0xFFFF)) lf_spr(S, 2, x7 + w7 - sw * i, y7, 2, -1);
    sprintf(t, "%d", p->res_free); lf_tiny_c(g, rt16(t7, 0), rt16(t7, 2), rt16(t7, 4), t, black);
    if (!mode) lf_msgbar(g, &RESPAL, lgg(g, 6, 58));
    if ((clk && rtab16(g, 0xB9A3D) < mx && mx < rtab16(g, 0xB9A41) && rtab16(g, 0xB9A3F) < my && my < rtab16(g, 0xB9A43)) || RES_key) {
        RES_key = 0;
        if (g->music) music_sfx_loop(g->music, 7, 0);                                       /* 0x80350(0, 7) ; la foule reprend seule */
        return 1;
    }
    return 0;
}

/* ------------------------------------------------------------------ entrepôt (0x798D7 ouverture, 0x79A04 image)
   Fond MSTOCK-0.DAT, palette MSTPAL-0.DAT, sprites MSTSPR-0 dessinés À L'ÉCHELLE 1 (appels directs à 0x55BD4, sans
   0x20F4C). Marchandises 0xD3C00 (7 mots : nom, coût, stock, en route, commande préparée, délai, compteur) ;
   fiches de 0xC1 octets à 0xBE58B par marchandise (mots : +0 / +2 position du stock, +4 sprite d'une unité, +6 sprite
   du camion, +8 sprite de la caisse, +0xA..+0x10 case à cliquer, +0x12 / +0x14 camion, +0x18 x de la caisse,
   +0x1A / +0x1C sa course en y ; octets +0x1E..+0x20 couleur du titre ; +0x21 / +0x71 : 40 positions x / y des unités).
   Une marchandise est montrée si la DERNIÈRE boutique de la table qui l'utilise est disponible (+0x66 & 1).
   Agrandissement : case 0xBEA1B..0xBEA1F, bas lu dans la fiche de la marchandise de la dernière boutique (+0x496,
   comme l'original) ; dessin de l'entrepôt 0x7B19C (0xBEAD2 : gauche, milieu, droite, nombre de milieux).
   Commande préparée (+8) gardée dans Game.order_q (non sauvegardée). Clics : bouton gauche tenu (0xDE5AC), remis à 0
   après chaque action sauf sur la barre de quantité. */
static uint8_t *STOBG; static Palette STPAL; static SpriteSet SSPR; static int STO_ok = -1, STO_sel = 0, STO_key;
static int stw(Game *g, uint32_t a) { return (int16_t)(g->rules.tab[a - 0xB0000] | g->rules.tab[a + 1 - 0xB0000] << 8); }
static int32_t sti(Game *g, uint32_t a) { int32_t v; memcpy(&v, &g->rules.tab[a - 0xB0000], 4); return v; }
static void lf_sfmt(char *o, size_t n, const char *f, long a, long b)   /* format LANG : seulement des %d (et %%) */
{
    long v[2] = { a, b }; int k = 0; size_t u = 0;
    while (*f && u + 1 < n) {
        if (f[0] == '%' && f[1] == '%') { o[u++] = '%'; f += 2; continue; }
        if (*f == '%') {
            const char *e = f + 1; while (*e && strchr("-+ 0123456789", *e)) e++;
            int L = (int)(e - f); if (*e == 'l') e++;
            if ((*e == 'd' || *e == 'i' || *e == 'u') && L < 12) {
                char sp[16]; memcpy(sp, f, L); memcpy(sp + L, "ld", 3);
                u += (size_t)snprintf(o + u, n - u, sp, k < 2 ? v[k] : 0L); k++; f = e + 1;
                if (u >= n) u = n - 1;
                continue;
            }
        }
        o[u++] = *f++;
    }
    o[u] = 0;
}
static void lf_ware(Game *g, int x, int y, int L)                 /* 0x7B19C : l'entrepôt au niveau L et sa capacité */
{
    const uint8_t *T = &g->rules.tab[0xBEAD2 - 0xB0000 + L * 4]; const SpriteSet *S = &SSPR; char t[96];
    int sp = T[0] + 0x15;
    lf_spr(S, sp, x, y, 1, -1); x += lf_sw(S, sp, 2);
    for (int i = 0; i < T[3]; i++) { sp = T[1] + 0x15; lf_spr(S, sp, x, y, 1, -1); x += lf_sw(S, sp, 2); }
    sp = T[2] + 0x15; lf_spr(S, sp, x, y, 1, -1);
    int lh = lf_sh(&g->font, g->rules.tab[0xB5218 - 0xB0000], 2);
    snprintf(t, sizeof t, "%s %d", lgg(g, 6, 63), (uint16_t)stw(g, 0xB7930 + L * 2));
    lf_mfont(g, x + 8 + lf_sw(S, sp, 2), y + lf_sh(S, sp, 2) / 2 - lh / 2, t, 0, lf_rgb(g, 0, 0, 0));
}
static void lf_sto_open(Game *g)                                  /* 0x798D7 */
{
    if (STO_ok < 0) {
        STOBG = lf_load_bg(g, "MSTOCK-0.DAT");
        if (pal_load(&STPAL, g->datadir, "MSTPAL-0.DAT") != 0) STPAL = g->pal;
        STO_ok = STOBG && ex_load(&STO_ok, &SSPR, g->datadir, "MSTSPR-0.TAB", "MSTSPR-0.DAT") == 0;
    }
    STO_key = 0;
}
static int lf_stock_room(Game *g)                                 /* 0x79A04 ; renvoie 1 quand on quitte */
{
    World *w = &g->w; Park *p = &w->park; const Rules *r = &g->rules; const SpriteSet *S = &SSPR;
    int black = lf_rgbp(&STPAL, 0, 0, 0), white = lf_rgbp(&STPAL, 0x3F, 0x3F, 0x3F), c2c = lf_rgbp(&STPAL, 0x10, 0x10, 0x10),
        c30 = lf_rgbp(&STPAL, 0x20, 0x20, 0x20), c34 = lf_rgbp(&STPAL, 0x30, 0x30, 0x30);
    int clk = lmdown, mx = lmx, my = lmy, full = p->mode == 2, ok = full && !p->fail_s;
    int l1c = lf_sh(&g->font, g->rules.tab[0xB5218 - 0xB0000], 2) + 2;
    char t[160]; uint8_t av[8] = { 0 }; uint32_t rec = 0xBE58B;
    if (!STO_ok) { lf_fill(0, 0, 640, 400, 0); return clk; }
    lf_bg(STOBG);
    for (int i = 0; i < r->nshop; i++) { int k = r->shop[i].stock; if (k >= 0 && k < 8) av[k] = k >= 0 && (w->s_avail[i] & 1); }
    for (int i = 0; i < r->nshop; i++) {                                                   /* unités en stock */
        int k = r->shop[i].stock; if (k < 0 || k >= NSTOCK || !av[k]) continue;
        const Stock *st = &p->stock[k]; uint32_t R = 0xBE58B + k * 0xC1;
        int n = (int)((st->qty * 100L / (uint16_t)p->warehouse_cap) * 0x28 / 100);
        while (--n >= 0) lf_spr(S, (uint16_t)stw(g, R + 4), stw(g, R + 0x21 + n * 2), stw(g, R + 0x71 + n * 2), 1, -1);
        snprintf(t, sizeof t, "%d", st->qty); lf_tiny(g, stw(g, R), stw(g, R + 2), t, black);
    }
    lf_ware(g, 0x18A, 0x78, p->warehouse_level);
    for (int i = 0; i < r->nshop; i++) {                                                   /* livraisons, cases à cliquer */
        int k = r->shop[i].stock; uint32_t R = 0xBE58B + k * 0xC1; rec = R;
        if (k < 0 || k >= NSTOCK || !av[k]) {
            if (k >= -1) lf_fill(stw(g, R + 0xA), stw(g, R + 0xC), stw(g, R + 0xE) - stw(g, R + 0xA), stw(g, R + 0x10) - stw(g, R + 0xC), white);
            continue;
        }
        const Stock *st = &p->stock[k];
        if (st->ordered) {
            int dl = (uint16_t)st->delay ? (uint16_t)st->delay : 1;
            int l28 = (((uint16_t)stw(g, R + 0x1C) - (uint16_t)stw(g, R + 0x1A)) + 8) * (int)((uint16_t)st->elapsed * 100L / dl) / 100;
            int cs = (uint16_t)stw(g, R + 8), cx = stw(g, R + 0x18), ch = lf_sh(S, cs, 2);
            lf_spr(S, (uint16_t)stw(g, R + 6), stw(g, R + 0x12), stw(g, R + 0x14), 1, -1);
            int y = stw(g, R + 0x1A) + l28 - ch;
            lf_spr(S, cs, cx, (int16_t)y, 1, -1);
            if (y - 4 > 0) lf_line(lf_sw(S, cs, 2) / 2 + cx, 0, cx + lf_sw(S, cs, 2) / 2, y - 4, black);
            if (y + ch - ch / 3 > 0) { snprintf(t, sizeof t, "%d", st->ordered); lf_tiny(g, cx + 4, (y + ch - ch / 3) & 0xFFFE, t, black); }
        }
        if ((uint16_t)stw(g, R + 0xA) <= mx && (uint16_t)stw(g, R + 0xC) <= my && mx < (uint16_t)stw(g, R + 0xE) && my < (uint16_t)stw(g, R + 0x10) && clk) {
            if (ok) { music_sfx(g->music, 0x19, 0); STO_sel = k; }
            clk = 0;
        }
    }
    lf_spr(S, 19, 0x14C, 0xA0, 1, -1); lf_spr(S, 20, 0x148, 0x142, 1, -1);
    int ux0 = (uint16_t)stw(g, 0xBEA1B), uy0 = (uint16_t)stw(g, 0xBEA1D), ux1 = (uint16_t)stw(g, 0xBEA1F);
    if (clk && ux0 <= mx && uy0 <= my && mx < ux1 && my < (uint16_t)stw(g, rec + 0x496)) { if (ok) STO_sel = 6; clk = 0; }
    if (p->warehouse_level < p->warehouse_max && (w->clock & 0xF) > 7)
        lf_fill(ux0, uy0, ux1 - ux0, stw(g, 0xBEA21) - uy0, white);
    if (STO_sel == 6) {
        if (p->warehouse_level < p->warehouse_max && p->warehouse_level < 19) {
            int L = p->warehouse_level;
            lf_ware(g, 0x18A, 0xF0, L + 1);
            lf_sfmt(t, sizeof t, lgg(g, 6, 50), sti(g, 0xB78E4 + L * 4), (uint16_t)stw(g, 0xB7932 + L * 2));
            int bw = lf_mfont_w(g, lgg(g, 6, 29)), l4c = bw + 8;
            lf_bevel(0x18A, 0x168, bw + 0x192, l1c + 0x170, c2c, c34);
            lf_mfont(g, 0x18E, 0x16E, lgg(g, 6, 29), 0, black);
            if (clk && 0x189 < mx && 0x167 < my && mx < l4c + 0x18A && my < l1c + 0x170) {   /* agrandir (pas de contrôle de l'argent) */
                if (ok) {
                    music_sfx(g->music, 0x1A, 0);
                    p->warehouse_level++; p->warehouse_cap = (uint16_t)stw(g, 0xB7930 + p->warehouse_level * 2);
                    ledger(&g->sim, 0x14, -sti(g, 0xB78E0 + p->warehouse_level * 4));
                }
                clk = 0;
            }
            lf_wrap(g, 0x192, 0xAE, 0x270, 400, t, black);
        }
    } else if (STO_sel >= 0 && STO_sel < NSTOCK) {
        Stock *st = &p->stock[STO_sel]; uint32_t R = 0xBE58B + STO_sel * 0xC1; int *nw = &g->order_q[STO_sel];
        const uint8_t *C = &g->rules.tab[R + 0x1E - 0xB0000];
        lf_fill(0x166, 0x60, 0x11A, 0x14, lf_rgbp(&STPAL, C[0], C[1], C[2]));
        lf_mfont_c(g, 0x16C, 0x268, 100, lang(g, r->stock_lang[STO_sel]), 0, black);
        struct { int grp; long v; } L1[3] = { { 5, (uint16_t)st->cost }, { 6, (uint16_t)st->qty }, { 7, (long)(uint16_t)st->qty * (uint16_t)st->cost } };
        for (int i = 0; i < 3; i++) {
            lf_mfont(g, 0x18A, l1c * (i + 1) + 0xAC, lgg(g, 6, L1[i].grp), 0, black);
            snprintf(t, sizeof t, "%-5ld", L1[i].v); lf_mfont(g, 0x22A, l1c * (i + 1) + 0xAC, t, 0, black);
        }
        if (st->ordered) {
            lf_mfont(g, 0x18A, l1c * 5 + 0xAC, lgg(g, 6, 8), 0, black);
            snprintf(t, sizeof t, "%-5d", (uint16_t)st->ordered); lf_mfont(g, 0x22A, l1c * 5 + 0xAC, t, 0, black);
            lf_mfont(g, 0x18A, l1c * 6 + 0xAC, lgg(g, 6, 7), 0, black);
            snprintf(t, sizeof t, "%-5ld", (long)(uint16_t)st->cost * (uint16_t)st->ordered); lf_mfont(g, 0x22A, l1c * 6 + 0xAC, t, 0, black);
            lf_mfont(g, 0x18A, l1c * 7 + 0xAC, lgg(g, 6, 9), 0, black);
            int c = (int)(w->clock - (uint16_t)st->elapsed) + (uint16_t)st->delay, mo = (c % 12000) / 1000;
            snprintf(t, sizeof t, "%d %s", (c % 1000) / (g->rules.tab[0xB7E06 - 0xB0000 + mo] + 1) + 1, lgg(g, 17, mo));
            lf_mfont(g, 0x22A, l1c * 7 + 0xAC, t, 0, black);
        }
        lf_mfont(g, 0x192, 0x124 - l1c, lgg(g, 6, 10), 0, black);
        int cap = (uint16_t)p->warehouse_cap ? (uint16_t)p->warehouse_cap : 1;
        lf_fill(0x192, 0x124, (int)((*nw * 100L / cap) * 0xE6 / 100), 0x20, c30);
        lf_bevel(0x192, 0x124, 0x278, 0x144, c2c, c34);
        lf_sfmt(t, sizeof t, lgg(g, 6, 48), *nw, 0); lf_mfont(g, 0x18A, 0x14A, t, 0, black);
        lf_sfmt(t, sizeof t, lgg(g, 6, 65), (long)(uint16_t)st->cost * *nw, 0); lf_mfont(g, 0x18A, l1c + 0x14A, t, 0, black);
        if (clk && 0x191 < mx && 0x123 < my && mx < 0x278 && my < 0x144 && ok) {          /* quantité : glisser */
            music_sfx(g->music, 0x29, 0);
            *nw = (mx < 0x276 || 0x27A < mx) ? (uint16_t)((uint16_t)p->warehouse_cap * (mx - 0x192) / 0xE6) : (uint16_t)p->warehouse_cap;
        }
        int bw = lf_mfont_w(g, lgg(g, 6, 54)), l4c = bw + 8;
        lf_bevel(0x18A, 0x168, bw + 0x192, l1c + 0x170, c2c, c34);
        lf_mfont(g, 0x18E, 0x16E, lgg(g, 6, 54), 0, black);
        if (full) { if (p->fail_s) lf_msgbar(g, &STPAL, lgg(g, 6, 96)); }
        else lf_msgbar(g, &STPAL, lgg(g, 6, 58));
        if (clk && 0x189 < mx && 0x167 < my && mx < l4c + 0x18A && my < l1c + 0x16C) {      /* commander (même pendant un désaccord) */
            if (*nw && full) {
                music_sfx(g->music, 0x1F, 0);
                int d = (*nw < (uint16_t)st->ordered ? 0xE10 : 0xA28) + (rnd(&g->sim, 0x8000) & 0xFFFF) % 1000;
                d = (int16_t)(d - 2 * (d / (0xB - p->warehouse_level / 2)));
                if (d < 0xFA) d = 0xFA;
                st->delay = (int16_t)d; st->elapsed = 1; st->ordered = (int16_t)*nw; *nw = 0;
            }
            clk = 0;
        }
    }
    if (STO_key || (clk && 0x237 < mx && 0x167 < my && mx < 0x268 && my < 0x186)) {
        STO_key = 0; music_sfx(g->music, 0x1A, 0);
        return 1;
    }
    return 0;
}

/* ------------------------------------------------------------------ renommer un modèle (0x3854C → 0x793B1)
   Clic sur le titre d'une fiche (cadre 5 du gabarit 0x9A, sauf écran 0x42 du visiteur) : le nom courant est copié
   dans 0xD77A8 et la boîte modale s'ouvre : cadre 0x3E673 (fond LC 0, bord 0x3E705) de (0xA0, 160) à (0x1E0, 320),
   question LANG 6 n° 53 centrée en y 176 couleur (0x21,0x21,0x21), champ (0xB0, 208)-(0x1D0, 0xD7765 + 212) en relief
   0xD7781 / 0xD7770, texte noir 0x3DA5E (défile vers la gauche s'il déborde) et curseur plein couleur 0x33 ;
   boutons MREQ 185 (OK, à gauche) et 187 (annuler, à droite) à l'échelle 1 (0x55BD4), en y = 336 − 2 h, zone de clic de hauteur 2 h.
   Saisie 0x3B496 (champ 7, curseur 0xB7864[7]) : chiffres, lettres et espace insérés au curseur tant que la longueur
   est < 16 ; effacement arrière, ← →, Entrée ou ↓ = valider (Début, Fin, Suppr de l'original : touches non reprises).
   Validé : le nom est recopié dans la fiche vivante du modèle (attraction 0xCCED0, boutique 0xD3C62, personnel
   0xD35C0, décor 0xCCA70) → World.mname. Bug d'origine corrigé : le bouton « annuler » ne fermait pas la boîte
   (0x3854C rappelle 0x793B1 tant qu'il ne rend pas 1) ; ici il ferme sans rien changer, comme Échap (ajout). */
static char RN_buf[36]; static int RN_on, RN_cur = -1, RN_kind, RN_model, RN_key, RN_q = 53;   /* RN_q : question (groupe 6) */   /* 0xD77A8, 0xD77CC, 0xB7864[7] */
static int lf_title_hit(Game *g)
{
    const uint8_t *e = lf_layout(g, 0x9A); LfEl b;
    if (!e || !lmdown) return 0;
    lf_el(e + 5 * 11, &b);
    return b.x0 <= lmx && lmx < b.x1 && b.y0 <= lmy && lmy < b.y1;
}
static void lf_rn_start(Game *g, int kind, int m)
{
    lf_up_name(g, mdl_name(g, kind, m), RN_buf, sizeof RN_buf);
    RN_kind = kind; RN_model = m; RN_cur = -1; RN_key = 0; RN_on = 1;
    g->ui.typed[0] = 0; g->ui.backspace = 0; lmpress = 0;
}
static void lf_rn_store(Game *g)
{
    if (RN_model < 0 || RN_model >= 32) return;
    snprintf(g->w.mname[RN_kind][RN_model], sizeof g->w.mname[0][0], "%.16s", RN_buf);
}
static int rn_adv(Game *g, unsigned char c) { return c == ' ' || !c ? 8 : lf_sw(&g->font, lf_mf_glyph(g, c), 2) + 2; }
static int rn_curw(Game *g, unsigned char c) { int w = c == ' ' || !c ? 6 : lf_sw(&g->font, lf_mf_glyph(g, c), 2); return w ? w : 2; }
static int lf_rename(Game *g)                                     /* 0x793B1 : 1 validé, −1 annulé, 0 en cours */
{
    int len = (int)strlen(RN_buf), ok = 0;
    if (RN_cur < 0) RN_cur = len;                                 /* 0x3B496 : −1 → longueur */
    for (int k = 0; k < g->ui.backspace; k++) if (RN_cur > 0) { memmove(RN_buf + RN_cur - 1, RN_buf + RN_cur, (size_t)(len - RN_cur + 1)); RN_cur--; len--; }
    for (const unsigned char *t = (const unsigned char *)g->ui.typed; *t; t++) {
        unsigned char c = *t;
        if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == ' ') || len >= 0x10) continue;
        memmove(RN_buf + RN_cur + 1, RN_buf + RN_cur, (size_t)(len - RN_cur + 1)); RN_buf[RN_cur++] = (char)c; len++;
    }
    g->ui.typed[0] = 0; g->ui.backspace = 0;
    if (RN_key == 1) ok = 1;
    else if (RN_key == 2) ok = -1;
    else if (RN_key == 3) { if (RN_cur > 0) RN_cur--; }
    else if (RN_key == 4) { if (RN_cur < len) RN_cur++; }
    RN_key = 0;
    int t0 = 400 / 3, t1 = 400 - 400 / 3, lh = lf_sh(&g->font, g->rules.tab[0xB5218 - 0xB0000], 2);
    lf_fill(0xA0 + 2 * LT, t0 + 2 * LT, 0x1E0 - 0xA0 - 2 * LT, t1 - t0 - 2 * LT, LC(g, 0));   /* 0x3E673 */
    lf_frame(g, 0xA0, t0, 0x1E0, t1, 1, 0xA9);
    lf_mfont_c(g, 0xB0, 0x1D0, t0 + 0x10, lgg(g, 6, RN_q), 0, lf_rgb(g, 0x21, 0x21, 0x21));
    int x0 = 0xB0, x1 = 0x1D0, y0 = t0 + 0x30, y1 = lh + y0 + 4, black = lf_rgb(g, 0, 0, 0), cx = 0, cw = 6, x;
    lf_bevel(x0, y0 - 2, x1, y1 + 2, lf_rgb(g, 0x3F, 0x3F, 0x26), lf_rgb(g, 0x38, 0x20, 0x0F));
    int tot = 0; for (int i = 0; i <= RN_cur && i < len; i++) tot += rn_adv(g, (unsigned char)RN_buf[i]);
    char one[2] = { 0, 0 };
    if (tot < (x1 - x0) - 4) {                                    /* 0x3DA5E : de gauche à droite */
        x = x0 + 4;
        for (int i = 0; x < x1 && RN_buf[i]; i++) {
            one[0] = RN_buf[i]; lf_mfont(g, x, y0 + 4, one, 0, black);
            if (i == RN_cur) { cx = x; cw = rn_curw(g, (unsigned char)RN_buf[i]); }
            x += rn_adv(g, (unsigned char)RN_buf[i]);
        }
    } else {                                                      /* trop long : depuis la droite, en partant du curseur */
        x = x1; cx = x; cw = rn_curw(g, (unsigned char)RN_buf[RN_cur]);
        for (int i = RN_cur; x0 < x && i >= 0; i--) {
            unsigned char c = (unsigned char)RN_buf[i];
            x -= rn_adv(g, c); one[0] = (char)c; lf_mfont(g, x, y0 + 4, one, 0, black);
            if (i == RN_cur) { cx = x; cw = rn_curw(g, c); }
        }
    }
    if (!cx) { cx = x; cw = 6; }
    lf_fill(cx, y0 + 4, cw, y1 - y0 - 6, 0x33);
    const SpriteSet *M = &g->mreq;                                /* 0x55BD4 direct : boutons à l'échelle 1, zone de clic 2 h */
    int oy = t1 + 0x10 - lf_sh(M, 185, 1) * 2, cxb = 0x1D0 - lf_sw(M, 187, 2), cy = t1 + 0x10 - lf_sh(M, 187, 1) * 2;
    lf_spr(M, 185, 0xB0, oy, 1, -1);
    if (lmpress && 0xB0 < lmx && lmx < 0xB0 + lf_sw(M, 185, 2) && oy < lmy && lmy < oy + lf_sh(M, 185, 1) * 2) ok = 1;
    else if (ok != 1) {
        lf_spr(M, 187, cxb, cy, 1, -1);
        if (lmpress && cxb < lmx && lmx < cxb + lf_sw(M, 187, 2) && cy < lmy && lmy < cy + lf_sh(M, 187, 1) * 2) ok = -1;
    }
    if (ok) { music_sfx(g->music, 0x1A, 0); lmpress = 0; }
    return ok;
}

/* 0x78F89 (écran 0x4A, appelée par 0x78B7E) : boîte oui / non. Cadre 0x3E673 de (0xA0, 160) à (0x1E0, 320), titre
   (nom du modèle) 0x3F377 centré entre 0xB0 et 0x1D0 en y 176, texte 0x40BBC coupé dans (0xB0, 192)-(0x1D0, 256), couleur
   (0x21, 0x21, 0x21) ; MREQ 185 (oui, à gauche) et 187 (non, à droite) à l'échelle 1, en y = 336 − 2 h, zone de clic de
   hauteur 2 h ; son 0x1A. 1 oui, −1 non, 0 en attente (le jeu reste en écran 0x4A, simulation arrêtée). */
static void dem_texts(Game *g, int o, char *title, size_t tn, char *body, size_t bn);
static int lf_demolish(Game *g)
{
    char title[64], body[200]; int ok = 0;
    dem_texts(g, g->dem_obj, title, sizeof title, body, sizeof body);
    int t0 = 400 / 3, t1 = 400 - 400 / 3, col = lf_rgb(g, 0x21, 0x21, 0x21);
    lf_fill(0xA0 + 2 * LT, t0 + 2 * LT, 0x1E0 - 0xA0 - 2 * LT, t1 - t0 - 2 * LT, LC(g, 0));
    lf_frame(g, 0xA0, t0, 0x1E0, t1, 1, 0xA9);
    lf_mfont_c(g, 0xB0, 0x1D0, t0 + 0x10, title, 0, col);
    lf_wrap(g, 0xB0, t0 + 0x20, 0x1D0, t1 - 0x40, body, col);
    const SpriteSet *M = &g->mreq;
    int oy = t1 + 0x10 - lf_sh(M, 185, 1) * 2, cxb = 0x1D0 - lf_sw(M, 187, 2), cy = t1 + 0x10 - lf_sh(M, 187, 1) * 2;
    lf_spr(M, 185, 0xB0, oy, 1, -1);
    if (lmpress && 0xB0 < lmx && lmx < 0xB0 + lf_sw(M, 185, 2) && oy < lmy && lmy < oy + lf_sh(M, 185, 1) * 2) ok = 1;
    else {
        lf_spr(M, 187, cxb, cy, 1, -1);
        if (lmpress && cxb < lmx && lmx < cxb + lf_sw(M, 187, 2) && cy < lmy && lmy < cy + lf_sh(M, 187, 1) * 2) ok = -1;
    }
    if (ok) { music_sfx(g->music, 0x1A, 0); lmpress = 0; }
    return ok;
}

/* ------------------------------------------------------------------ listes rapides (clic droit sur les icônes d'achat)
   0x1788D : icône 4 → fenêtre 0 (chemins, table 0xB3BDE copiée en 0xD37DC), 6 → 1 (attractions disponibles, et B+0x680 = 2),
   7 → 2 (boutiques), 8 → 3 (décor), 9 → 4 (personnel) ; fermée (+9 = 2) : 0x6A85C l'ouvre en haut de la pile, sinon
   0x6AA49 la remonte. Fenêtres de 0x24F octets à 0xD6BCE : x, y, l, h, état (+9 : 2 fermée, 4 ouverte, 6 croix tenue,
   8 déplacement, 10 agrandissement, 0xC / 0x10 boutons tenus), cases de 0xD octets (+0xA : nom LANG, image, prix 32 bits,
   outil, modèle, trop cher, nombre posé), taille d'une case +0x212 / +0x214, niveau +0x216 dans 0xB5094 (nombre maxi,
   colonnes, rangées), écran d'achat +0x217, variable choisie +0x219, titre +0x221, pile +0x249 / +0x24B, case sous la
   souris +0x24D (−6 aucune, −1 croix, −2 / −4 déplacement, −3 / −7 boutons, −5 coin). Contenu 0x6CD44 trié par prix
   (0x811AA, comparateur 0x6A83E), recalculé à chaque image (0x6BCDA) : « trop cher » suit l'argent.
   Souris 0x6B9CB + 0x6AE91 ; clic gauche sur une case pas trop chère = l'objet est choisi et son outil pris, la fenêtre
   se ferme (0xB14BF ≠ 0) ; clic droit = son écran d'achat (sauf chemins), fenêtre fermée. Dessin 0x6BF89 (repère SVGA).
   Ajout du remake : une fenêtre sous la souris garde le clic pour elle (le monde et le panneau ne le reçoivent pas). */
typedef struct { int name, frame, cost, tool, model, dear, count; } QItem;
typedef struct { int x, y, w, h, st, cw, ch, lvl, hov, dx, dy, prev, next, scr, title, n; QItem it[40]; } QWin;
static QWin QW[5] = { { .st = 2, .hov = -6, .prev = -1, .next = -1 }, { .st = 2, .hov = -6, .prev = -1, .next = -1 },
                      { .st = 2, .hov = -6, .prev = -1, .next = -1 }, { .st = 2, .hov = -6, .prev = -1, .next = -1 },
                      { .st = 2, .hov = -6, .prev = -1, .next = -1 } };
static int Q_top = -1, Q_bot = -1, Q_cur = -1;                   /* 0xB14B9 haut, 0xB14BB bas, 0xB14BD sous la souris */
static int qb(Game *g, int lvl, int k) { return g->rules.tab[0xB5094 - 0xB0000 + lvl * 3 + k]; }
static void qsort_asc(QItem *a, int n)                            /* 0x811AA (pivot au milieu, pile), comparateur 0x6A83E */
{
    int sb[32], sn[32], sp = 0, base = 0;
#define QC(x, y) (a[x].cost - a[y].cost)
#define QS(x, y) do { QItem t_ = a[x]; a[x] = a[y]; a[y] = t_; } while (0)
    for (;;) {
        while (n < 2) { if (sp == 0) return; sp--; base = sb[sp]; n = sn[sp]; }
        if (n == 2) { if (0 < QC(base, base + 1)) QS(base, base + 1); n = 0; continue; }
        QS(base, base + n / 2);
        int last = base, m = 0, lastne = 0;
        for (int i = 1; i < n; i++) {
            int c = QC(base + i, base);
            if (c < 1) { last++; m++; if (m != i) QS(base + i, last); }
            if (c != 0) lastne = m;
        }
        if (m == n - 1 && lastne == 0) { n = 0; continue; }
        if (m != 0) QS(base, last);
        int n2 = n - m - 1;
        if (m != lastne) m = lastne + 1;
        int right = last + 1;
        if (m < n2) { sb[sp] = right; sn[sp] = n2; n = m; }
        else { sb[sp] = base; sn[sp] = m; base = right; n = n2; }
        sp++;
    }
#undef QC
#undef QS
}
static int qw_fill(Game *g, int k)                                /* 0x6CD44 */
{
    QWin *q = &QW[k]; World *w = &g->w; Park *p = &w->park; const Rules *r = &g->rules;
    long cash = (long)p->money - p->committed; int n = 0;
    static const int TITLE[5] = { 0x348 / 4, 0x338 / 4, 0x33C / 4, 0x340 / 4, 0x344 / 4 }, SCR[5] = { 0, 1, 2, 4, 3 };
    for (int i = 0; n < 40; i++) {
        QItem t = { 0 };
        if (k == 0) {
            const uint8_t *e = &g->rules.tab[0xB3BDE - 0xB0000 + i * 0xB];
            if (!(e[0] | e[1] << 8)) break;
            t.name = e[0] | e[1] << 8; t.frame = anim_first(&g->anim, e[2] | e[3] << 8); t.cost = (int16_t)(e[6] | e[7] << 8);
            t.tool = e[8] | e[9] << 8; t.count = e[10];
        } else if (k == 1) {
            if (i >= r->nride) break;
            if (!(w->r_avail[i] & 1)) continue;
            t.name = r->ride[i].lang; t.frame = anim_first(&g->anim, r->ride[i].icon); t.cost = w->r_cost[i]; t.count = w->r_count[i];
        } else if (k == 2) {
            if (i >= r->nshop) break;
            if (!(w->s_avail[i] & 1)) continue;
            t.name = r->shop[i].lang; t.frame = anim_first(&g->anim, r->shop[i].icon); t.cost = r->shop[i].cost; t.tool = 6; t.count = w->s_count[i];
        } else if (k == 3) {
            if (i >= r->ndecor) break;
            if (!(w->d_avail[i] & 1)) continue;
            t.name = r->decor[i].lang; t.frame = anim_first(&g->anim, r->decor[i].anim); t.cost = r->decor[i].cost; t.tool = r->decor[i].tool; t.count = w->d_count[i];
        } else {
            if (i >= r->nstaff) break;
            t.name = r->staff[i].lang; t.frame = anim_first(&g->anim, r->staff[i].act); t.cost = p->wage[i]; t.tool = 9; t.count = w->st_count[i] & 0xFF;
        }
        t.model = i; t.dear = cash < t.cost;
        q->it[n++] = t;
    }
    q->scr = SCR[k]; q->title = TITLE[k];
    qsort_asc(q->it, n);
    return n;
}
static void qw_fit(Game *g, int k)                                /* 0x6BCDA */
{
    QWin *q = &QW[k];
    int n = qw_fill(g, k); q->n = n;
    q->lvl = 0;
    while (qb(g, q->lvl, 0) <= n && q->lvl < 15) q->lvl++;
    for (int i = n; i < qb(g, q->lvl, 0) && i < 40; i++) q->it[i].name = 0;
    if (!q->lvl) return;
    int C = qb(g, q->lvl, 1), R = qb(g, q->lvl, 2), ymin = (int16_t)(g->rules.tab[0xB9531 - 0xB0000] | g->rules.tab[0xB9532 - 0xB0000] << 8);
    if (!q->w) {                                                  /* première ouverture : en (0x70, souris − 0x14) */
        q->x = 0x70; q->y = lmy - 0x14; if (q->y < ymin) q->y = ymin;
        q->cw = 0x69; q->ch = 0x48;
    } else {
        q->cw = (q->w - 8) / C + 2; q->ch = (q->h - 0x28) / R + 2;
        if (q->cw < 0x46) q->cw = 0x46;
        if (q->ch < 0x20) q->ch = 0x20;
    }
    if (q->cw > 0x140) q->cw = 0x140;
    if (q->ch > 0x100) q->ch = 0x100;
    q->cw &= ~1; q->ch &= ~1;
    q->w = C * (q->cw - 2) + 8; q->h = R * (q->ch - 2) + 0x28;
    if (0x280 < q->x + q->w) q->x = 0x280 - q->w;
    if (400 < q->y + q->h) q->y = 400 - q->h;
}
static void qw_open(Game *g, int k)                               /* 0x6A85C */
{
    QWin *q = &QW[k];
    if (Q_top == -1) { Q_bot = k; q->prev = -1; } else { QW[Q_top].next = k; q->prev = Q_top; }
    Q_top = k; q->next = -1; q->st = 4;
    qw_fit(g, k);
    q->hov = -6;
}
static void qw_front(Game *g, int k)                              /* 0x6AA49 */
{
    (void)g; QWin *q = &QW[k];
    if (Q_top == k) {
        if (Q_bot == k) return;
        Q_top = q->prev; QW[Q_top].next = -1; QW[Q_bot].prev = k; q->next = Q_bot; q->prev = -1; Q_bot = k;
    } else {
        if (Q_bot == k) { Q_bot = q->next; QW[Q_bot].prev = -1; }
        else { QW[q->prev].next = q->next; QW[q->next].prev = q->prev; }
        QW[Q_top].next = k; q->prev = Q_top; q->next = -1; Q_top = k;
    }
    q->st = 4; q->hov = -6;
}
static void qw_close(int k)                                       /* 0x6A912 */
{
    QWin *q = &QW[k];
    if (Q_top == Q_bot) { Q_top = Q_bot = -1; Q_cur = -1; }
    else if (Q_top == k) { Q_top = q->prev; QW[Q_top].next = -1; }
    else if (Q_bot == k) { Q_bot = q->next; QW[Q_bot].prev = -1; }
    else { QW[q->prev].next = q->next; QW[q->next].prev = q->prev; }
    q->st = 2;
}
static void qw_min(Game *g, int k)                                /* 0x6ADDB : cases au plus petit, bord droit gardé */
{
    QWin *q = &QW[k]; int ow = q->w;
    q->cw = 0x46; q->ch = 0x20;
    q->w = qb(g, q->lvl, 1) * (q->cw - 2) + 8; q->h = qb(g, q->lvl, 2) * (q->ch - 2) + 0x28;
    q->x = q->x + ow - q->w;
}
static void qw_max(Game *g, int k)                                /* 0x6AC07 : tout l'écran sous la marge du haut */
{
    QWin *q = &QW[k]; int C = qb(g, q->lvl, 1), R = qb(g, q->lvl, 2);
    q->x = 0; q->y = (int16_t)(g->rules.tab[0xB9531 - 0xB0000] | g->rules.tab[0xB9532 - 0xB0000] << 8); q->w = 0x280; q->h = 400 - q->y;
    q->cw = (q->w - 8) / C + 2; q->ch = (q->h - 0x28) / R + 2;
    if (q->cw < 0x46) q->cw = 0x46;
    if (q->ch < 0x20) q->ch = 0x20;
    if (q->cw > 0x140) q->cw = 0x140;
    if (q->ch > 0x100) q->ch = 0x100;
    q->cw &= ~1; q->ch &= ~1;
    q->w = C * (q->cw - 2) + 8; q->h = R * (q->ch - 2) + 0x28;
}
static void qw_mouse(Game *g, int k)                              /* 0x6AE91 */
{
    QWin *q = &QW[k];
    int x = q->x, y = q->y, x1 = x + q->w, y1 = y + q->h, mx = lmx, my = lmy, C = lmdown;
    int ymin = (int16_t)(g->rules.tab[0xB9531 - 0xB0000] | g->rules.tab[0xB9532 - 0xB0000] << 8);
    switch (q->st) {
    case 4:
        q->hov = -6;
        if (lmpress) {
            if (y + 2 <= my && my <= y + 0xE) {                                   /* barre de titre */
                if (x + 2 <= mx && mx <= x + 0xE) { q->st = 6; q->hov = -1; lmpress = 0; }
                else if ((x + 0x12 <= mx && mx <= x1 - 0x12 && !q->lvl) || (x + 0x12 <= mx && mx <= x1 - 0x22)) {
                    q->dx = mx - x; q->dy = my - y; if (k != Q_top) qw_front(g, k);
                    q->st = 8; q->hov = -2; lmpress = 0;
                } else if (x1 - 0x1E <= mx && mx <= x1 - 0x12) { q->st = 0x10; q->hov = -7; lmpress = 0; }
                else if (x1 - 0xE <= mx && mx <= x1 - 2) { q->st = 0xC; q->hov = -3; lmpress = 0; }
            } else if (y1 - 0xE <= my && my <= y1 - 2 && q->lvl) {               /* barre du bas */
                if (x + 2 <= mx && mx <= x1 - 0x12) {
                    q->dx = mx - x; q->dy = my - y; if (k != Q_top) qw_front(g, k);
                    q->st = 8; q->hov = -4; lmpress = 0;
                } else if (x1 - 0xE <= mx && mx <= x1 - 2) { q->st = 10; q->dx = x1 - mx; q->dy = y1 - my; q->hov = -5; lmpress = 0; }
            }
        }
        if (q->hov == -6 && q->lvl && x + 2 <= mx && mx <= x1 - 2 && y + 0x12 <= my && my <= y1 - 0x12) {   /* case sous la souris */
            int i = 0, cy = y + 0x14;
            for (int rr = qb(g, q->lvl, 2); rr; rr--) {
                int cx = x + 4;
                for (int cc = qb(g, q->lvl, 1); cc; cc--) {
                    if (i < 40 && q->it[i].name) {
                        if (cx + 2 <= mx && mx <= q->cw + cx - 2 && cy + 0xE <= my && my <= q->ch + cy - 2) { q->hov = i; break; }
                        i++;
                    }
                    cx += q->cw - 2;
                }
                cy += q->ch - 2;
            }
        }
        break;
    case 6:                                                                       /* croix tenue */
        if (!C) {
            if (x + 2 <= mx && mx <= x + 0xE && y + 2 <= my && my <= y + 0xE) qw_close(k); else q->st = 4;
            q->hov = -6;
        }
        q->hov = (x + 2 <= mx && mx <= x + 0xE && y + 2 <= my && my <= y + 0xE) ? -1 : -6;
        break;
    case 8:                                                                       /* déplacement */
        if (!C) { q->st = 4; q->hov = -6; break; }
        { int nx = mx - q->dx; if (nx < 0) nx = 0; else if (0x27F < nx + q->w) nx = 0x280 - q->w;
          int ny = my - q->dy; if (ny < ymin) ny = ymin; else if (400 <= ny + q->h) ny = 400 - q->h - 2;
          q->x = nx & ~1; q->y = ny & ~1; q->hov = q->dy < 0x1F ? -2 : -4; }
        break;
    case 10:                                                                      /* coin : agrandir */
        if (!C) { q->st = 4; q->hov = -6; break; }
        { int C1 = qb(g, q->lvl, 1), R1 = qb(g, q->lvl, 2);
          int sw = mx + q->dx < 0x280 ? (mx - q->x) + q->dx - 8 : 0x27A - q->x;
          int c = (int16_t)sw / C1 + 2; if (c < 0x46) c = 0x46; else if (c > 0x140) c = 0x140;
          q->cw = c & ~1; q->w = (q->cw - 2) * C1 + 8;
          int sh = my + q->dy < 400 ? (my - q->y) + q->dy - 0x28 : (400 - q->y) - 0x26;
          c = (int16_t)sh / R1 + 2; if (c < 0x20) c = 0x20; else if (c > 0x100) c = 0x100;
          q->ch = c & ~1; q->h = (q->ch - 2) * R1 + 0x28; q->hov = -5; }
        break;
    case 0xC:                                                                     /* bouton de droite : cases au plus petit */
        if (!C) { if (x1 - 0xE <= mx && mx <= x1 - 2 && y + 2 <= my && my <= y + 0xE) qw_min(g, k); q->st = 4; q->hov = -6; }
        q->hov = (x1 - 0x1E <= mx && mx <= x1 - 0x12 && y + 2 <= my && my <= y + 0xE) ? -7 : -6;   /* (sic) 0x6AE91 */
        break;
    case 0x10:                                                                    /* bouton du milieu : plein écran */
        if (!C) { if (x1 - 0x1E <= mx && mx <= x1 - 0x12 && y + 2 <= my && my <= y + 0xE) qw_max(g, k); q->st = 4; q->hov = -6; }
        q->hov = (x1 - 0x1E <= mx && mx <= x1 - 0x12 && y + 2 <= my && my <= y + 0xE) ? -7 : -6;
        break;
    }
}
static void qw_pick(Game *g, int k, const QItem *t, int open_screen)  /* l'objet de la case : outil, ou écran d'achat */
{
    int def = -1;
    if (k == 0) {
        if (t->tool == 14) { g->tool = TOOL_SIGN; g->sign_target = 0; g->cat = CAT_PATHS; return; }   /* panneau */
        def = game_find_def(g, t->tool == 13 ? ITEM_ONEWAY : ITEM_PATH, 0);
    } else
        for (int i = 0; i < g->ndefs && def < 0; i++) {
            const ItemDef *d = &g->defs[i];
            int ok = k == 1 ? (d->kind == ITEM_RIDE || d->kind == ITEM_LOOP) : k == 2 ? d->kind == ITEM_SHOP : k == 4 ? d->kind == ITEM_STAFF
                   : (d->kind == ITEM_TREE || d->kind == ITEM_TOILET || d->kind == ITEM_FENCE || d->kind == ITEM_LAKE);
            if (ok && d->model == t->model) def = i;
        }
    if (def < 0) return;
    if (open_screen) {                                            /* 0x35F21(+0x217), l'objet déjà choisi */
        static const int SEL[5] = { 0, 6, 7, 9, 8 };
        g->lg_scr = t->tool == 9 ? 3 : QW[k].scr; g->legacy_sel = SEL[g->lg_scr]; g->lg_cur = 0;
        LgItem it[64]; int n = lg_items(g, it, 64);
        for (int i = 0; i < n; i++) if (it[i].def == def) g->lg_cur = i;
        return;
    }
    LgItem it = { def, t->cost, t->dear };
    if (k == 0) { if (!t->dear) select_tool(g, TOOL_ITEM, def); return; }
    lg_choose(g, &it, 0);
}
static int qw_input(Game *g)                                      /* 0x6B9CB ; 1 = la souris est sur une fenêtre */
{
    if (Q_cur >= 0) { QW[Q_cur].hov = -6; Q_cur = -1; }
    for (int k = Q_top; k >= 0; k = QW[k].prev) {
        const QWin *q = &QW[k];
        if (q->st != 4) { Q_cur = k; break; }
        if (q->x <= lmx && lmx <= q->x + q->w && q->y <= lmy && lmy <= q->y + q->h) { Q_cur = k; break; }
    }
    if (Q_cur < 0) return 0;
    int k = Q_cur; QWin *q = &QW[k];
    qw_mouse(g, k);
    if (q->hov >= 0 && q->st == 4) {                              /* (une case ; l'original lit aussi les codes < 0) */
        QItem t = q->it[q->hov];
        if (!lmpress) {
            if (lmrpress && q->scr) { qw_pick(g, k, &t, 1); lmrpress = 0; qw_close(k); }
        } else {
            if (!(t.dear & 1)) { qw_pick(g, k, &t, 0); qw_close(k); }   /* 0xB14BF ≠ 0 : la fenêtre se ferme */
            lmpress = 0;
        }
    }
    return 1;
}
static void lf_rect(int x0, int y0, int x1, int y1, int c)       /* 0x3E34E */
{
    lf_hv(x0, y0, x1 + LT, y0, c); lf_hv(x1, y0, x1, y1 + LT, c); lf_hv(x0, y1, x1 + LT, y1, c); lf_hv(x0, y0, x0, y1 + LT, c);
}
static void qw_draw(Game *g)                                      /* 0x6BF89 : de bas en haut, puis 0x6BCDA */
{
    const SpriteSet *M = &g->mreq; char t[96], up[96];
    for (int k = Q_bot; k >= 0; ) {
        QWin *q = &QW[k]; int nx = q->next;
        lf_up_name(g, lang(g, q->title), up, sizeof up);
        if (!q->lvl) {                                            /* rien à acheter : barre seule */
            const char *f = lang(g, 0x3D4 / 4), *ps = strstr(f, "%s");
            if (ps) { int a = (int)(ps - f); if (a > 40) a = 40; snprintf(t, sizeof t, "%.*s%.40s%.12s", a, f, up, ps + 2); } else snprintf(t, sizeof t, "%.60s", f);
            lf_up_name(g, t, up, sizeof up);
            int tw = lf_mfont_w(g, up) + 0x24;
            if (0x280 < tw + q->x) q->x = 0x280 - tw;
            lf_fill(q->x, q->y, tw, 0x10, 0x3C);
            if (q->hov == -3) lf_fill(q->x + tw - 0x10, q->y, 0x10, 0x10, 0x53);
            else if (q->hov == -1) lf_fill(q->x, q->y, 0x10, 0x10, 0x53);
            else if (q->hov == -2) lf_fill(q->x + 0x12, q->y, tw - 0x22, 0x10, 0x53);
            lf_rect(q->x, q->y, q->x + tw, q->y + 0x10, 0);
            lf_mfont(g, q->x + 0x14, q->y + 7, up, 0, 0x50);
            lf_spr(M, 0x1BC / 6, q->x, q->y, 2, -1);
            lf_spr(M, 0x1C8 / 6, q->x + tw - 0x11, q->y, 2, -1);
            q->w = tw; q->h = 0x12;
        } else {
            int x = q->x, y = q->y, w = q->w, h = q->h;
            lf_fill(x, y, w, 0x12, 0x3C);
            lf_fill(x, y + h - 0x10, w, 0x10, 0x3C);
            switch (q->hov) {
            case -7: lf_fill(x + w - 0x20, y, 0x10, 0x10, 0x53); break;
            case -5: lf_fill(x + w - 0x10, y + h - 0x10, 0x10, 0x10, 0x53); break;
            case -4: lf_fill(x, y + h - 0x10, w - 0x10, 0x10, 0x53); break;
            case -3: lf_fill(x + w - 0x10, y, 0x10, 0x10, 0x53); break;
            case -2: lf_fill(x + 0x12, y, w - 0x32, 0x12, 0x53); break;
            case -1: lf_fill(x, y, 0x10, 0x10, 0x53); break;
            }
            lf_fill(x, y + 0x12, w, h - 0x22, 0x40);
            int i = 0, cy = y + 0x14, cw = q->cw, ch = q->ch;
            for (int rr = qb(g, q->lvl, 2); rr; rr--) {
                int cx = x + 4;
                for (int cc = qb(g, q->lvl, 1); cc; cc--) {
                    if (i < 40 && q->it[i].name) {
                        const QItem *it = &q->it[i];
                        if (i == q->hov) lf_fill(cx, cy, cw - 2, ch - 2, 0x53);
                        if (!(it->dear & 1)) lf_fill(cx, cy, cw - 2, 0xE, 0x50);
                        else { lf_fill(cx, cy, cw - 2, ch - 2, lf_rgb(g, 0x3F, 0, 0)); lf_fill(cx, cy, cw - 2, 0xE, lf_rgb(g, 0, 0, 0)); }
                        lf_icon(g, cx + 2, cy + 0xE, cx + cw - 4, cy + ch - 4, it->frame);
                        lf_rect(cx, cy, cx + cw - 2, cy + ch - 2, 0x50);
                        char pr[16]; snprintf(pr, sizeof pr, "%d", it->cost);
                        if (i == q->hov) { lf_up_name(g, lang(g, it->name), up, sizeof up); lf_mfont_c(g, cx, cx + cw, cy + 2, pr, 0, 0x53); }
                        else lf_mfont_c(g, cx, cx + cw, cy + 2, pr, 0, 0x32);
                        if (it->count) { snprintf(pr, sizeof pr, "%d", it->count); lf_tiny(g, cx + 2, cy + 0xE, pr, lf_rgb(g, 0, 0, 0x10)); }
                        i++;
                    }
                    cx += cw - 2;
                }
                cy += ch - 2;
            }
            lf_rect(x, y, x + w, y + h, 0);
            lf_line(x, y + 0x11, x + w, y + 0x11, 0);
            lf_line(x, y + h - 0x11, x + w, y + h - 0x11, 0);
            lf_mfont_c(g, x + 0x10, x + w - 0x10, y + 7, up, 0, 0xA8);   /* titre, ou nom de la case sous la souris */
            lf_spr(M, 0x1BC / 6, x, y, 2, -1);
            lf_spr(M, 0x1C8 / 6, x + w - 0x11, y, 2, -1);
            lf_spr(M, 0x1C2 / 6, x + w - 0x11, y + h - 0x11, 2, -1);
            lf_spr(M, 0x1CE / 6, x + w - 0x22, y, 2, -1);
        }
        qw_fit(g, k);
        if (q->st != 2 && q->x >= 0) ui_block(&g->ui, LFX + (int)(q->x * LFS), LFY + (int)(q->y * LFS), (int)(q->w * LFS) + 1, (int)(q->h * LFS) + 1);
        k = nx;
    }
}

/* ------------------------------------------------------------------ nouveauté (0x15FBD cas 0x12 → 0x35F21(0x12), 0x3A8EF) */
static int lf_newitem(Game *g, int kind, int m)
{
    World *w = &g->w; const Rules *r = &g->rules;
    lf_draw_screen(g, 0x12);
    const uint8_t *e97 = lf_layout(g, 0x97); LfEl box, bar; lf_el(e97, &box); lf_el(e97 + 2 * 11, &bar);
    int col = LC(g, 5), y = 0x114, fr = 0;
    if (kind == 4) {
        w->r_avail[m] &= 0xFD;                                       /* vue : plus nouvelle */
        fr = anim_first(&g->anim, r->ride[m].icon);       /* +0xBF */
        lf_mfont(g, 0x16, y, lang(g, 0x3C4 / 4), 0, col); lf_vfmt(g, 0x98, 1, "%d", (int)w->r_cost[m]);
        lf_mfont(g, 0x16, y += 0x14, lang(g, 0x3BC / 4), 0, col); lf_value(g, 0x98, 2, lgg(g, 23, w->r_excite[m] / 10));
        int dd = w->r_dur[m], rl = w->r_rel[m], v = dd ? (int)(((unsigned)dd * (unsigned)rl) >> 14) : 8;
        lf_mfont(g, 0x16, y += 0x14, lang(g, 0x3C0 / 4), 0, col); lf_value(g, 0x98, 3, lgg(g, 23, !dd ? 8 : v < 10 ? v : 9));
        lf_mfont(g, 0x16, y += 0x14, lang(g, 0x3B8 / 4), 0, col); lf_vfmt(g, 0x98, 4, "%d", w->r_seats[m]);
        lf_mfont_c(g, bar.x0, bar.x1, bar.y0 + 4, mdl_name(g, 0, m), 0, col);
        lf_wrap(g, bar.x0 - 8 + 8, bar.y0 + 0x1C, bar.x1 + 6 - 8, 242 - 8, lgg(g, 5, r->ride[m].desc), col);
    } else {
        w->s_avail[m] &= 0xFD;
        fr = anim_first(&g->anim, r->shop[m].icon);
        lf_mfont(g, 0x16, y, lang(g, 0x3C4 / 4), 0, col); lf_vfmt(g, 0x98, 1, "%d", r->shop[m].cost);
        lf_mfont_c(g, bar.x0, bar.x1, bar.y0 + 4, mdl_name(g, 1, m), 0, col);
        lf_wrap(g, bar.x0 - 8 + 8, bar.y0 + 0x1C, bar.x1 + 6 - 8, 242 - 8, lgg(g, 13, r->shop[m].desc), col);
    }
    lf_icon(g, box.x0, box.y0, box.x1, box.y1, fr);                 /* type 16 : vignette du modèle */
    return lf_buttons(g, NULL);
}

/* ------------------------------------------------------------------ conseiller (0x5E2C5) : portrait MREQ 20 au-dessus du
   panneau, bulle HPANEL 81 / 82 répété / 83 et texte en petite police noire, coupé aux espaces (139 caractères par ligne) */
static int lf_bubble(Game *g, const char *msg)                    /* returns the y of its top */
{
    char up[300]; lf_up_name(g, msg, up, sizeof up);
    enum { X = 0x44, PER = 70 };
    const char *ln[6]; int n[6], nl = 0, wide = 0;
    for (const char *p = up; *p && nl < 6; nl++) {
        int i = 0, sp = 0;
        for (; p[i] && i < PER; i++) if (p[i] == ' ') sp = i;
        if (!p[i]) sp = i; else if (!sp) sp = i;
        ln[nl] = p; n[nl] = sp; if (sp > wide) wide = sp;
        p += sp + (p[sp] == ' ');
    }
    int h = nl * 12 + 8, y = 400 - 0x2C - 4 - h, w = wide * 8 + 10, white = KC(g, K77E), black = KC(g, K773);
    if (h < 30) y = 400 - 0x2C - 34;
    lf_fill(X + 2, y, w - 4, h, white); lf_fill(X, y + 2, w, h - 4, white);
    lf_fill(X + 2, y - 2, w - 4, 2, black); lf_fill(X + 2, y + h, w - 4, 2, black);
    lf_fill(X - 2, y + 2, 2, h - 4, black); lf_fill(X + w, y + 2, 2, h - 4, black);
    lf_px(X, y, black); lf_px(X + w - 2, y, black); lf_px(X, y + h - 2, black); lf_px(X + w - 2, y + h - 2, black);
    for (int k = 1; k < 4; k++) { lf_fill(X - 2 * k, y + h / 2 - 8 + 2 * k, 2, 10 - 2 * k, white); lf_px(X - 2 * k, y + h / 2 - 10 + 2 * k, black); lf_px(X - 2 * k, y + h / 2 + 2, black); }
    for (int k = 0; k < nl; k++) { char line[80]; memcpy(line, ln[k], (size_t)n[k]); line[n[k]] = 0; lf_tiny(g, X + 6, y + 4 + k * 12, line, black); }
    return y;
}
static void lf_advisor(Game *g, const char *msg)
{
    lf_spr(&g->mreq, 20, 0, 400 - 0x2C - lf_sh(&g->mreq, 20, 2) - 2, 2, -1);
    if (msg && *msg) lf_bubble(g, msg);
}

/* ------------------------------------------------------------------ négociation (0x44EA5) : la scène d'origine
   Fond MNEG-0.DAT (320 × 200 doublé), palette MNGPAL-0.DAT, sprites MHAND-0 (× 2). Repère de l'écran 640.
   Mains : 0xB8FDC (la nôtre : image, seuil, x, y ; 9 octets) et 0xB9090 (l'adversaire), indice = le plus grand
   n° (≤ 16) dont le seuil ≤ rapprochement (100 − écart × 100 / (plafond − plancher)) ; échec : elles reculent d'un cran
   toutes les 2 images ; accord : poignée de main 0x11 ↔ 0x12 toutes les 4 images. Gestes (6 images, 5 octets) :
   0xB9144 quand on bouge l'offre, 0xB9162 quand l'adversaire change sa demande ; une image tous les « vitesse »
   tops (2..7 selon le rapprochement). Bougies : minuterie / 62 + 1 images 53 en (0x11E, 0x132 − 4k). Barres :
   pièces 55 (fin 56) depuis la gauche, pièces 58 (fin 59) depuis 0x234 ; chiffres « %d.%d%% » en MFONT blanc.
   Musique : tempo (620 − minuterie) / 8 + 60 (0x80E40). */
static uint8_t *NEGBG; static Palette NEGPAL; static SpriteSet NSPR; static int NEG_ok = -1;
static int NG_on, NG_g44, NG_g4c, NG_h38, NG_h34, NG_n30, NG_spd = 7, NG_t74, NG_dem, NG_idle, NG_lx, NG_mx, NG_my;
static int ng_w(int k) { return lf_sw(&NSPR, k, 2); }
static const uint8_t *ng_t(Game *g, uint32_t a) { return &g->rules.tab[a - 0xB0000]; }
static int ng_load(Game *g)
{
    if (NEG_ok < 0) {
        NEGBG = lf_load_bg(g, "MNEG-0.DAT");
        NEG_ok = NEGBG && !pal_load(&NEGPAL, g->datadir, "MNGPAL-0.DAT") && !ex_load(&NEG_ok, &NSPR, g->datadir, "MHAND-0.TAB", "MHAND-0.DAT") && NSPR.count > 59;
    }
    return NEG_ok;
}
static void ng_reset(void) { NG_on = 1; NG_g44 = NG_g4c = 0; NG_h38 = NG_h34 = 0; NG_n30 = 0; NG_spd = 7; NG_t74 = 0; NG_dem = -9999; NG_idle = 0; NG_mx = NG_my = -1; }
/* une image de la scène ; dir : −1 / +1 si l'on bouge l'offre ; texts : titre, chiffres et messages en MFONT */
static void ng_scene(Game *g, int dir, int texts)
{
    Negot *n = &g->w.neg; char t[200], u2[200];
    if (!NG_on) ng_reset();
    int white = lf_rgbp(&NEGPAL, 63, 63, 63), black = lf_rgbp(&NEGPAL, 0, 0, 0);
    lf_bg(NEGBG);
    int span = n->max - n->floor > 0 ? n->max - n->floor : 500;
    int d780a = 640 - ng_w(57) - ng_w(54) - ng_w(59) - ng_w(56) + 6, d780c = span * 128 / (d780a > 0 ? d780a : 1);
    if (d780c < 1) d780c = 1;
    if (!n->result) {
        if (dir && !NG_g44) NG_g44 = 6;
        if (NG_dem != -9999 && n->demand != NG_dem && !NG_g4c) NG_g4c = 6;
        int n54 = (n->max - n->demand) * 128 / (d780c * (ng_w(58) ? ng_w(58) : 1));
        if (NG_n30 < n54) NG_n30++; else if (NG_n30 > n54) NG_n30--;
    }
    NG_dem = n->demand;
    if (texts) {                                              /* titre (LANG 540 / 541) en MFONT noir, y 0x16 */
        lf_up_name(g, lang(g, n->kind == 2 ? 540 : 541), u2, sizeof u2); lf_mfont_c(g, 0, 640, 0x16, u2, 0, black);
    }
    int tick = n->result ? NG_idle : n->timer;
    if (NG_g44 > 0) {
        const uint8_t *e = ng_t(g, 0xB9144 + 5 * (NG_g44 - 1));
        lf_spr(&NSPR, e[0], e[1] | e[2] << 8, e[3] | e[4] << 8, 2, -1);
        if (tick % NG_spd == 0) NG_g44--;
    }
    if (NG_g4c > 0) {
        const uint8_t *e = ng_t(g, 0xB9162 + 5 * (NG_g4c - 1));
        lf_spr(&NSPR, e[0], e[1] | e[2] << 8, e[3] | e[4] << 8, 2, -1);
        if (tick % NG_spd == 0) NG_g4c--;
    }
    if (!n->result) {
        int close = 100 - (n->demand - n->offer) * 100 / span;
        NG_spd = close < 0x15 ? 7 : close < 0x29 ? 6 : close < 0x38 ? 5 : close < 0x47 ? 4 : close < 0x56 ? 3 : 2;
        for (int k = 0x11; k > 0; k--) {
            const uint8_t *e = ng_t(g, 0xB8FDC + 9 * (k - 1));
            if ((int32_t)(e[1] | e[2] << 8 | e[3] << 16 | (uint32_t)e[4] << 24) <= close) { NG_h38 = NG_h34 = k - 1; break; }
        }
    } else if (n->result == 1) {
        if (!(NG_t74 & 1)) { if (NG_h38 > 0) NG_h38--; if (NG_h34 > 0) NG_h34--; }
    } else if (!(NG_t74 & 3)) {
        if (++NG_h38 > 0x12) NG_h38 = 0x11;
        if (++NG_h34 > 0x12) NG_h34 = 0x11;
    }
    const uint8_t *a = ng_t(g, 0xB9090 + 9 * NG_h38), *b = ng_t(g, 0xB8FDC + 9 * NG_h34);
    lf_spr(&NSPR, a[0], a[5] | a[6] << 8, a[7] | a[8] << 8, 2, -1);
    lf_spr(&NSPR, b[0], b[5] | b[6] << 8, b[7] | b[8] << 8, 2, -1);
    int candles = n->timer > 0 ? n->timer / 62 + 1 : 0;
    for (int k = 0; k < candles; k++) lf_spr(&NSPR, 53, 0x11E, 0x132 - 4 * k, 2, -1);
    int n48 = (n->offer - n->floor) * 128 / (d780c * (ng_w(55) ? ng_w(55) : 1));
    for (int k = 0; k < n48; k++) { int x = ng_w(54) + ng_w(55) * k; lf_spr(&NSPR, 55, x, 0x176, 2, -1); lf_spr(&NSPR, 55, x + 1, 0x176, 2, -1); }
    lf_spr(&NSPR, 56, ng_w(54) + ng_w(55) * n48, 0x16E, 2, -1);
    for (int k = 0; k < NG_n30; k++) { int x = 0x234 - (k + 1) * ng_w(58); lf_spr(&NSPR, 58, x, 0x176, 2, -1); lf_spr(&NSPR, 58, x + 1, 0x176, 2, -1); }
    lf_spr(&NSPR, 59, 0x234 - NG_n30 * ng_w(58) - ng_w(59), 0x16E, 2, -1);
    snprintf(t, sizeof t, "%d.%d%%", n->offer / 10, abs(n->offer % 10)); lf_mfont(g, 8, 0x17E, t, 0, white);
    snprintf(t, sizeof t, "%d.%d%%", n->demand / 10, abs(n->demand % 10)); lf_mfont(g, 0x23C, 0x17E, t, 0, white);
    NG_lx = ng_w(54) + ng_w(55) * n48 + ng_w(56);                 /* bord de notre barre (zones de la souris) */
    if (texts && n->result) {                                     /* 0x44EA5 : messages centrés, MFONT blanc */
        int L[6] = { 0 }, Y[6] = { 0 }, A[6] = { 0 }, B[6] = { 0 }, m = 0, o = n->offer;
        #define NGL(id, y, x1, x2) do { L[m] = (id); Y[m] = (y); A[m] = (x1); B[m] = (x2); m++; } while (0)
        if (n->result == 1) { NGL(n->kind == 2 ? 553 : 555, 100, 0, 0); NGL(n->kind == 2 ? 554 : 556, 0x70, 0, 0); }
        else if (n->kind == 2) {
            if (o < 0) NGL(542, 100, -(o / 10), abs(o % 10)); else if (o == 0) NGL(545, 100, 0, 0);
            else { NGL(543, 100, 0, 0); NGL(544, 0x70, o / 10, o % 10); }
            NGL(546, 0x8C, g->w.park.neg_mec, 0); NGL(547, 0x98, g->w.park.neg_cln, 0); NGL(548, 0xA4, g->w.park.neg_min_art, 0);
        } else {
            if (o < 0) NGL(550, 100, -(o / 10), abs(o % 10)); else if (o == 0) NGL(552, 100, 0, 0); else NGL(551, 100, o / 10, o % 10);
        }
        NGL(549, 200, 0, 0);
        #undef NGL
        for (int k = 0; k < m; k++) { lf_sfmt(t, sizeof t, lang(g, L[k]), A[k], B[k]); lf_up_name(g, t, u2, sizeof u2); lf_mfont_c(g, 0, 640, Y[k], u2, 0, white); }
    }
    if (n->result) NG_t74++;
}
/* Legacy : l'écran plein cadre ; souris tenue à gauche / à droite du bord de notre barre (0x44EA5) → offre ∓ 0,2 %,
   pointeurs MPOINTER 20 / 19 ; après le résultat, un clic (ou 1 000 images sans bouger la souris) ferme. */
static int lf_negot(Game *g)
{
    Negot *n = &g->w.neg; int dir = 0;
    if (!NG_on) ng_reset();
    if (!n->result) {
        int left = lmx < NG_lx - 1, right = lmx > NG_lx + 1;
        g->ptr_force = left ? 20 : right ? 19 : 0;
        if (lmdown && left) dir = -1; else if (lmdown && right) dir = 1;
        if (g->held[K_LEFT]) dir = -1; else if (g->held[K_RIGHT]) dir = 1;   /* ajout : les flèches du clavier */
        int res = negot_frame(&g->sim, dir);
        if (res && g->music) { music_stop(g->music); music_sfx(g->music, res == 1 ? 0x0C : 0x27, 1); }
        lmpress = 0;
    }
    if (g->music) music_tempo(g->music, (0x26C - n->timer) / 8 + 60);
    ng_scene(g, dir, 1);
    if (n->result) {
        if (lmx == NG_mx && lmy == NG_my) { if (++NG_idle > 1000) return 1; } else { NG_mx = lmx; NG_my = lmy; NG_idle = 0; }
        if (lmpress) { lmpress = 0; return 1; }
    }
    return 0;
}

/* ==================================================================== barre de menus d'origine (Legacy)
   0x50651 (dessin), 0x4FD85 (souris), 0x503DA (placement d'un menu), 0x508A3 (dessin d'un menu), 0x4FCC5 / 0x4FD2D.
   Souris en haut de la vue (y < 0xB9531 = 16) : bandeau MREQ n° 181 en mosaïque (0x4E2DB) ; un clic dans la zone 30
   (2, 2)-(636, 16) ouvre la barre (0xB14D2 = 0). Titres : table 0xB53B6 (menu, texte), menus 0xB53C6 + n × 0x354 :
   x0, y0, x1, y1, largeur des libellés, choix ; puis éléments de 0x15 octets (sous-menu, texte LANG groupe 2, drapeaux
   1 coche / 2 trait dessous, +5 coche, +9 condition, +0xD fonction, +0x11 paramètre, +0x13 Maj/Ctrl/Alt, +0x14 touche).
   Métriques du mode 1 (0x50366) : 0xD7793 = 2, 0xD7794 = 8, 0xD6620 = 6 ; couleurs 0x6A barre, 0x72 titres,
   0xB7 fond, 0xB0 texte, 0xB5 grisé / ligne choisie, 0xAD texte choisi. Remake : CHARGER / SAUVER listent les
   emplacements du remake, les commandes sans équivalent sont grisées. */
#define MB_U 2
#define MB_L 6
typedef struct { int sub, k, fl, chk, cond, fn, arg, mod, key; } MbItem;
typedef struct { int x0, y0, x1, y1, lw, sel, n; MbItem it[24]; } MbMenu;
static MbMenu MB[12]; static int MB_ok, MB_bar = -1, MB_open = -1, MB_nm;
static char MB_slot[10][64]; static int MB_slot_ok[10];
static int save_read(const char *path, World *out);
static int save_name(const char *path, char *name);
static int mb16(Game *g, int a) { return (int16_t)(g->rules.tab[a - 0xB0000] | g->rules.tab[a - 0xB0000 + 1] << 8); }
static int mb32(Game *g, int a) { const uint8_t *p = &g->rules.tab[a - 0xB0000]; return (int32_t)((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24); }
static void mb_load(Game *g)
{
    if (MB_ok) return;
    MB_ok = 1; MB_nm = 0;
    for (int m = 0; m < 12; m++) {
        MbMenu *M = &MB[m]; int a = 0xB53C6 + m * 0x354 + 12; M->n = 0;
        while (mb16(g, a + 2) != -1 && M->n < 24) {
            MbItem *I = &M->it[M->n++];
            I->sub = mb16(g, a); I->k = mb16(g, a + 2); I->fl = g->rules.tab[a + 4 - 0xB0000];
            I->chk = mb32(g, a + 5); I->cond = mb32(g, a + 9); I->fn = mb32(g, a + 13); I->arg = mb16(g, a + 17);
            I->mod = g->rules.tab[a + 19 - 0xB0000]; I->key = g->rules.tab[a + 20 - 0xB0000];
            a += 0x15;
        }
        if (M->n) MB_nm = m + 1;
    }
}
static const char *mb_text(Game *g, int k) { return lang_group(&g->lang, 2, k); }
static void mb_close(void) { MB_bar = -1; MB_open = -1; }
static void mb_slots(Game *g)                                     /* 10 emplacements : JEU 00 (rapide) .. JEU 09 */
{
    char tname[sizeof g->w.park.park_name];
    for (int k = 0; k < 10; k++) {
        char p[300]; slot_path(g, k, p, sizeof p);
        MB_slot_ok[k] = !save_name(p, tname);
        char nm[48] = ""; if (MB_slot_ok[k]) snprintf(nm, sizeof nm, " - %s", tname);
        snprintf(MB_slot[k], sizeof MB_slot[k], "%s%s", mb_text(g, 4 + k), nm);
        for (char *c = MB_slot[k]; *c; c++) if (*c >= 'a' && *c <= 'z') *c -= 32;
    }
}
/* liste des éléments affichés d'un menu (CHARGER = menu 3, SAUVER = 4 : emplacements du remake) */
static int mb_count(int m) { return m == 3 || m == 4 ? 10 : MB[m].n; }
static int mb_sub(int m, int i) { return m == 3 || m == 4 ? -1 : MB[m].it[i].sub; }
static int mb_sep(int m, int i) { return m == 3 || m == 4 ? 0 : MB[m].it[i].fl & 2; }
static const char *mb_label(Game *g, int m, int i) { return m == 3 || m == 4 ? MB_slot[i] : mb_text(g, MB[m].it[i].k); }
/* état d'une coche (+5) ou d'une condition (+9), selon l'adresse d'origine */
static int mb_flag(Game *g, int a)
{
    a += 0xB0000;
    switch (a) {
    case 0xBA720: case 0xBA714: return g->music != NULL;
    case 0xBA721: return g->music && music_sfx_enabled(g->music);
    case 0xBA715: return g->music && music_mode(g->music) != MUSIC_OFF;
    case 0xD778D: return !g->lg_adv_off;
    case 0xD7761: return g->w.park.mode == 0;
    case 0xD7759: return g->w.park.mode == 1;
    case 0xD775E: return g->w.park.mode == 2;
    case 0xD775A: case 0xD775B: case 0xD775C: case 0xD775D: return g->spd_flag == (int)(a - 0xD775A);   /* coches du menu, F3 / F4 ne les changent pas */
    }
    return 0;
}
/* commande : 1 faite, 0 sans équivalent dans le remake (grisée) ; run = 0 : seulement savoir si elle existe */
static int mb_do(Game *g, int m, int i, int run)
{
    if (m == 3) { if (run && MB_slot_ok[i]) { char p[300]; slot_path(g, i, p, sizeof p); if (load_from(g, p) == 0) { g->paused = 0; toast(g, "Game loaded"); } else toast(g, "Unreadable save"); } return MB_slot_ok[i]; }   /* 0x2E035 */
    if (m == 4) { if (run) { char p[300]; slot_path(g, i, p, sizeof p); toast(g, save_write(g, p) == 0 ? "Game saved" : "Save failed"); } return 1; }   /* 0x2DF12 */
    const MbItem *I = &MB[m].it[i];
    int fn = I->fn ? I->fn + 0x10000 : 0;
    if (fn == 0x50CCD) {                                          /* options d'origine */
        switch (I->arg) {
        case 1: if (run && g->music) { music_sfx_enable(g->music, !music_sfx_enabled(g->music)); tp_settings_save(g); } return g->music != NULL;
        case 2: if (run && g->music) { music_set_mode(g->music, music_mode(g->music) == MUSIC_OFF ? MUSIC_FM : MUSIC_OFF); g->music_state = 0; tp_settings_save(g); } return g->music != NULL;
        case 6: if (run) g->quit_ask = 2; return 1;                /* RECOMMENCER : 0x78E36(LANG 631), oui → ordre 0x3A */
        case 7: case 8: case 9: if (run) g->w.park.mode = (int16_t)(I->arg - 7); return 1;   /* 0xD66F1 */
        case 10: case 11: case 12: case 13: if (run) { static const int SP[4] = { -2, 0, 1, 20 }; g->paused = 0; g->ospd = SP[I->arg - 10]; g->spd_flag = I->arg - 10; g->speed = g->ospd < 1 ? 1 : g->ospd > 3 ? 4 : g->ospd + 1; } return 1;   /* ordre 0x42 */
        }
        return 0;
    }
    if (fn == 0x35F21) {                                          /* écrans d'origine */
        if (!run) return 1;
        if (I->arg >= 1 && I->arg <= 4) { g->lg_scr = I->arg; g->lg_cur = 0; }
        else if (I->arg == 11) lg_open(g, 0x40, 0);
        else if (I->arg == 19) { lg_open(g, 0x13, 0); lf_visitors_init(g); }
        else lg_open(g, I->arg, 0);
        return 1;
    }
    if (fn == 0x77A55) { if (run) lg_open(g, 0x41, 0); return 1; }   /* relevé de banque */
    if (fn) return 0;
    switch (I->key | I->mod << 8) {                               /* touche simulée (0xD7788 / 0xD7789 → 0x13BF3) */
    case 0x13: if (run) { } return 0;          /* R */
    case 0x18: if (run) { park_toggle_key(g); } return 1;                                   /* O */
    case 0x21: if (run) toggle_fireworks(g); return 1;                                      /* F */
    case 0x401: if (run) g->quit_ask = 1; return 1;                                         /* Alt + Échap : quitter (LANG 593) */
    case 0x35: if (run) g->lg_adv_off = !g->lg_adv_off; return 1;                           /* / : conseiller */
    case 0x3F: if (run) lg_open(g, 0xF, 0); return 1;                                       /* F5 boutiques */
    case 0x40: if (run) lg_open(g, 0xE, 0); return 1;                                       /* F6 attractions */
    case 0x41: if (run) lg_open(g, 0x10, 0); return 1;                                      /* F7 personnel */
    case 0x11F: if (run) { lg_open(g, 0x52, 0); lf_sto_open(g); } return 1;                 /* Maj + S : stocks */
    case 0x31: if (run) { lg_open(g, 0x4E, 0); lf_res_open(g); } return 1;                  /* N : recherche */
    case 0x21F: if (run) { lg_open(g, 0x44, 0); lf_stock_open(g); } return 1;               /* Ctrl + S : bourse */
    }
    return 0;
}
static int mb_enabled(Game *g, int m, int i)
{
    if (m == 3 || m == 4) return mb_do(g, m, i, 0);
    const MbItem *I = &MB[m].it[i];
    if (I->sub >= 0) return 1;
    if (I->cond && !mb_flag(g, I->cond)) return 0;
    return mb_do(g, m, i, 0);
}
static int mb_checked(Game *g, int m, int i)
{
    if (m == 4) return MB_slot_ok[i];
    if (m == 3) return 0;
    const MbItem *I = &MB[m].it[i];
    if (!(I->fl & 1) || !I->chk) return 0;
    if (I->key == 0x18 && !I->fn) return g->w.park.open;          /* PARC OUVERT : 0xD3818 + 0x18 */
    if (I->key == 0x21 && !I->fn) return g->w.park.fw;            /* FEUX D'ARTIFICE */
    return mb_flag(g, I->chk);
}
static void mb_shortcut(Game *g, int m, int i, char *o, size_t n)
{
    o[0] = 0;
    if (m == 3 || m == 4) return;
    const MbItem *I = &MB[m].it[i];
    if (I->sub >= 0 || (!I->key && !I->mod)) return;
    const char *pre = I->mod == 1 ? mb_text(g, 32) : I->mod == 2 ? mb_text(g, 33) : I->mod == 4 ? mb_text(g, 34) : "";
    int pk = mb32(g, 0xB9544 + I->key * 4); pk += pk < 0xB0000 ? 0xB0000 : 0;
    snprintf(o, n, "%s%s%s", pre, *pre ? " " : "", (const char *)&g->rules.tab[pk - 0xB0000]);
}
static void mb_place(Game *g, int m)                                           /* 0x503DA */
{
    MbMenu *M = &MB[m]; int lw = 0, sw = 0, h = MB_U * 2;
    for (int i = 0; i < mb_count(m); i++) {
        int w = lf_mfont_w(g, mb_label(g, m, i)); if (w > lw) lw = w;
        char sc[40]; mb_shortcut(g, m, i, sc, sizeof sc); w = lf_mfont_w(g, sc); if (w > sw) sw = w;
        h += MB_U * MB_L; if (mb_sep(m, i)) h += MB_U * 2;
    }
    M->sel = -1;
    lw += MB_U * 12; M->lw = lw; lw += sw + MB_U * 10;
    if (lw + M->x1 <= 640) { M->x0 = M->x1; M->x1 += lw; }
    else if (640 - M->x1 < M->x0) { M->x1 = M->x0; M->x0 -= lw; if (M->x0 < 0) { M->x0 = 0; M->x1 = lw; } }
    else { M->x1 = 640 - MB_U; M->x0 = M->x1 - lw; }
    if (M->y0 + h > 400) { M->y1 = 400 - MB_U; M->y0 = M->y1 - h; } else M->y1 = M->y0 + h;
}
static void mb_open_title(Game *g, int m, int x)
{
    MB_open = m; MbMenu *M = &MB[m];
    M->x0 = M->x1 = x - MB_U * 2; M->y0 = MB_L * 2 + MB_U;
    mb_place(g, m);
}
/* sous-menu ouvert d'un menu (−1 : aucun) */
static int mb_child(int m) { return MB[m].sel >= 0 && mb_sub(m, MB[m].sel) >= 0 ? mb_sub(m, MB[m].sel) : -1; }
/* souris (0x4FD85) : 1 si la barre a pris la souris */
static int lf_menubar_input(Game *g)
{
    mb_load(g);
    if (!MB_nm || !g->font.count) return 0;
    if (MB_bar < 0) {
        if (lmy >= 0 && lmy < 16 && lmx >= 2 && lmx < 636 && lmy >= 2 && (lmpress || lmrpress)) {   /* zone 30, 0x4FCC5 */
            MB_bar = 0; MB_open = -1; mb_slots(g);
            g->tool = TOOL_NONE; g->w.placing = 0; g->w.place_step = 0;
            lmpress = lmrpress = 0; g->ui.pressed = g->ui.rpressed = 0;
            return 1;
        }
        return 0;
    }
    int ux = 8;                                                    /* titres */
    for (int a = 0xB53B6; mb16(g, a + 2) != -1; a += 4) {
        int m = mb16(g, a), w = lf_mfont_w(g, mb_text(g, mb16(g, a + 2)));
        if (lmy <= MB_U * 2 + MB_L * 2 && lmx >= ux && lmx <= ux + MB_U * 4 + w && m != MB_open && m < MB_nm) mb_open_title(g, m, ux);
        ux += MB_U * 9 + w + MB_U;
    }
    int hit = -1, last = -1;
    for (int m = MB_open, guard = 0; m >= 0 && guard < 8; m = mb_child(m), guard++) {
        last = m;
        if (lmx > MB[m].x0 && lmx < MB[m].x1 && lmy > MB[m].y0 && lmy < MB[m].y1) hit = m;
    }
    int act = lmpress || lmrpress;
    if (hit < 0) {
        if (last >= 0) MB[last].sel = mb_child(last) >= 0 ? MB[last].sel : -1;
        if (act && !(lmy <= MB_U * 2 + MB_L * 2)) mb_close();          /* clic hors des menus : 0x4FD2D */
    } else {
        MbMenu *M = &MB[hit]; int y = M->y0 + MB_U * 3;
        for (int i = 0; i < mb_count(hit); i++) {
            if (lmy >= y && lmy < y + MB_U * MB_L - MB_U) {
                if (mb_enabled(g, hit, i)) {
                    int s = mb_sub(hit, i);
                    if (M->sel != i && s >= 0) { MB[s].x0 = M->x0; MB[s].x1 = M->x1; MB[s].y0 = y - MB_U * 2; mb_place(g, s); }
                    M->sel = i;
                    if (act && s < 0) { mb_close(); mb_do(g, hit, i, 1); }
                } else M->sel = -1;
            }
            y += MB_U * MB_L; if (mb_sep(hit, i)) y += MB_U * 2;
        }
    }
    lmpress = lmrpress = 0; g->ui.pressed = g->ui.rpressed = 0;
    return 1;
}
static void mb_draw_menu(Game *g, int m)                                        /* 0x508A3 */
{
    MbMenu *M = &MB[m];
    lf_fill(M->x0, M->y0, M->x1 - M->x0 + MB_U, M->y1 - M->y0 + MB_U, 0xB7);
    int y = M->y0 + MB_U * 2;
    int fchk = anim_first(&g->anim, 0xD1), farr = anim_first(&g->anim, 0xD2);   /* MSTA + 0x1A2 / 0x1A4 */
    for (int i = 0; i < mb_count(m); i++) {
        int col;
        if (mb_enabled(g, m, i)) {
            if (M->sel == i) { lf_fill(M->x0, y, M->x1 - M->x0, MB_L * MB_U - MB_U, 0xB5); col = 0xAD; } else col = 0xB0;
        } else col = 0xB5;
        if (mb_checked(g, m, i) && fchk > 0 && fchk < g->anim.nfra) {
            int e = g->anim.fra[fchk].elem; if (e > 0 && e < g->anim.nele) lf_spr(&g->spr, g->anim.ele[e].tab_off / 6, M->x0 + MB_U * 2, y, 2, col);
        }
        if (mb_sub(m, i) < 0) {
            char sc[40]; mb_shortcut(g, m, i, sc, sizeof sc);
            if (sc[0]) lf_mfont(g, M->x0 + MB_U * 5 + M->lw, y, sc, 0, col);
        } else if (farr > 0 && farr < g->anim.nfra) {
            int e = g->anim.fra[farr].elem; if (e > 0 && e < g->anim.nele) lf_spr(&g->spr, g->anim.ele[e].tab_off / 6, M->x1 - MB_U * 8, y + MB_U * MB_L / 2 - MB_U * 3, 2, col);
        }
        lf_mfont(g, M->x0 + MB_U * 11, y, mb_label(g, m, i), 0, col);
        y += MB_U * MB_L;
        if (mb_sep(m, i)) { lf_fill(M->x0, y, M->x1 - M->x0, LT, 0); y += MB_U * 2; }
    }
    lf_rect(M->x0, M->y0, M->x1, M->y1, 0);
}
static void lf_menubar_draw(Game *g)                                            /* 0x50651 */
{
    if (!MB_nm || !g->font.count) return;
    if (MB_bar < 0) {
        if (lmy >= 0 && lmy < 16 && lmx >= 0 && lmx < 640 && g->mreq.count > 181) {   /* 0x4E2DB : bandeau */
            int w = lf_sw(&g->mreq, 181, 2); if (w <= 0) return;
            for (int x = 0; x < 640; x += w) lf_spr(&g->mreq, 181, x, 0, 2, -1);
        }
        return;
    }
    lf_fill(0, 0, 640, MB_L * 2 + 2, 0x6A);
    lf_fill(0, MB_L * 2 + 2, 640, LT, 0);
    int ux = 8;
    for (int a = 0xB53B6; mb16(g, a + 2) != -1; a += 4) {
        int m = mb16(g, a); const char *t = mb_text(g, mb16(g, a + 2)); int w = lf_mfont_w(g, t), col = 0x72;
        if (m == MB_open) { lf_fill(ux, 0, MB_U * 3 + w, MB_U + MB_L * 2, 0x72); col = 0x6A; }
        lf_mfont(g, ux + MB_U * 2, 6 - MB_U * MB_U, t, 0, col);
        ux += MB_U * 9 + w + MB_U;
    }
    for (int m = MB_open, guard = 0; m >= 0 && guard < 8; m = mb_child(m), guard++) mb_draw_menu(g, m);
}

/* ==================================================================== scène d'origine dans une fenêtre du remake
   Les lignes 0..399 de l'écran de travail, à la palette donnée, montrées à (x, y, w, h) ; la souris y est ramenée
   dans le repère 640 × 400 de la scène (lmx, lmy, clics seulement dedans). */
static int LSC_img = -1;
/* nom d'un joueur (0x4C50B) : le joueur humain, sinon le nom LANG (groupe 1) de la fiche, en majuscules pour MFONT */
static void lg_pname(Game *g, int i, char *b, size_t n)
{
    if (i == 0) snprintf(b, n, "%s", g->w.park.owner[0] ? g->w.park.owner : g->w.park.park_name);
    else snprintf(b, n, "%s", lang_group(&g->lang, 1, g->w.riv.J[i][1]));
    for (char *c = b; *c; c++) if (*c >= 'a' && *c <= 'z') *c -= 32;
}

/* ==================================================================== fin d'année : 0x7401C (écran 0x77A55 du remake)
   Page 0 : MAWAR0, gabarits 0xBE440 (11 octets : type, x0, y, x1, …, texte) : 1 titre « %s CLASSEMENT '%d » (LANG
   groupe 3), 3 intitulés (groupe 0), 4..9 les six classements (cinq lignes autour du joueur, « %d.%s »).
   Page 0xE : MAWAR1 + MCUP (0x76F03), titre 2, classement général 11 (dix premiers « %d) %s », le joueur en y 0x144
   s'il est plus loin), puis les coupes 0xB79FD + 8k (sprite, note, genre, x, y, texte groupe 8) : genre 1 coupe et
   note (11 / 10, 8, 9 / 12), 2 trophée, 3 montagnes russes (13, 14, 15 selon les records). Un clic sur une coupe
   ouvre le diplôme (genre 1 : cadre 21..25, sceau 20 / 18 / 19, texte « %s %s » groupe 8 + groupe 9, rouge si 5) ou
   le parchemin (16 + 17). Boutons du fond : x 0x238..0x268, y 0x148..0x166 change de page, 0x168..0x186 continue ;
   1 000 images sans bouger la souris = continuer. Palette MAWPAL. */
static uint8_t *AW0, *AW1; static Palette AWPAL; static SpriteSet CUP; static int AW_ok = -1;
static int AW_page, AW_pop, AW_popi, AW_idle, AW_mx = -1, AW_my = -1, AW_year, AW_n, AW_for = -1, AW_shown = -1;
static int AW_l[7][NPLAYERS];
static int DT_ask;
static int aw_load(Game *g)
{
    if (AW_ok < 0) {
        AW0 = lf_load_bg(g, "MAWAR0-0.DAT"); AW1 = lf_load_bg(g, "MAWAR1-0.DAT");
        AW_ok = AW0 && AW1 && !pal_load(&AWPAL, g->datadir, "MAWPAL-0.DAT") && !spr_load(&CUP, g->datadir, "MCUP-0.TAB", "MCUP-0.DAT") && CUP.count > 25;
    }
    return AW_ok;
}
static void aw_open(Game *g)                                  /* une fois par fin d'année */
{
    if (AW_for == g->w.park.aw_year) return;
    AW_for = g->w.park.aw_year; AW_page = 0xE;   /* 0x4ADxx : 0x7401C(0xE), on arrive sur les récompenses */ AW_pop = 0; AW_idle = 0; AW_mx = AW_my = -1;
    AW_year = 0x7CA + (int)(g->w.clock / 12000);
    AW_n = rivals_rank_lists(&g->sim, AW_l);
}
static const char *aw_fmt(Game *g, uint32_t a) { return (const char *)&g->rules.tab[a - 0xB0000]; }
static int aw_human(Game *g, int i) { return i == 0 || g->w.riv.J[i][0] == 1 || g->w.riv.J[i][0] == 6; }
static void aw_spr(int k, int x, int y) { lf_spr(&CUP, k, x, y, 2, -1); }
static int aw_w(int k) { return lf_sw(&CUP, k, 2); }
static int aw_h(int k) { return lf_sh(&CUP, k, 2); }
/* une image de l'écran ; renvoie 1 si l'on continue (bouton, ou 1 000 images immobiles) */
static int aw_scene(Game *g, int input)
{
    Park *p = &g->w.park; char t[256], nm[64];
    int c18 = lf_rgbp(&AWPAL, 0x19, 0x11, 0), c1c = lf_rgbp(&AWPAL, 0x2D, 0x23, 0), c20 = lf_rgbp(&AWPAL, 0x19, 0xF, 0),
        c30 = lf_rgbp(&AWPAL, 0x3F, 0x3F, 0x3F), c28 = lf_rgbp(&AWPAL, 0, 0, 0), c2c = lf_rgbp(&AWPAL, 0x3F, 0, 0),
        c24 = lf_rgbp(&AWPAL, 0x2B, 0x2D, 0x2F), c14 = lf_rgbp(&AWPAL, 0x34, 0x38, 0x3C);
    int ref = lf_sh(&g->font, g->rules.tab[0xB5218 - 0xB0000], 2);
    static const int LIST[10] = { 0, 0, 0, 0, 0, 5, 2, 1, 3, 4 };          /* type 4..9 → classement */
    lf_bg400(AW_page ? AW1 : AW0);
    int rank0 = 0; for (int r = 0; r < AW_n; r++) if (AW_l[6][r] == 0) rank0 = r;
    for (int e = AW_page; ; e++) {
        int a = 0xBE440 + e * 11, ty = g->rules.tab[a - 0xB0000];
        if (!ty) break;
        int x0 = mb16(g, a + 1), y = mb16(g, a + 3), x1 = mb16(g, a + 5), tx = mb16(g, a + 9);
        if (ty == 1) { snprintf(t, sizeof t, lang_group(&g->lang, 3, 0), lang_group(&g->lang, 3, 2), AW_year); lf_mfont_c(g, x0, x1, y, t, 0, c1c); }
        else if (ty == 2) { snprintf(t, sizeof t, lang_group(&g->lang, 3, 0), lang_group(&g->lang, 3, 1), AW_year); lf_mfont_c(g, 0, 640, 0x2E, t, 0, c20); }
        else if (ty == 3) lf_mfont_c(g, x0, x1, y, lang_group(&g->lang, 0, tx), 0, c18);
        else if (ty >= 4 && ty <= 9) {
            const int *L = AW_l[LIST[ty]]; int r0 = 0;
            for (int r = 0; r < AW_n; r++) if (L[r] == 0) r0 = r;
            int s0 = r0 - 2 < 0 ? 0 : r0 - 2, s1 = s0 + 5;
            if (s1 > AW_n) { s1 = AW_n; s0 = AW_n - 5 < 0 ? 0 : AW_n - 5; }
            for (int r = s0; r < s1; r++) {
                lg_pname(g, L[r], nm, sizeof nm); snprintf(t, sizeof t, aw_fmt(g, 0xB06E8), r + 1, nm);
                lf_mfont(g, x0, y, t, 0, aw_human(g, L[r]) ? c1c : c18); y += ref + 8;
            }
        } else if (ty == 11) {
            for (int r = 0; r < AW_n; r++) {
                lg_pname(g, AW_l[6][r], nm, sizeof nm); snprintf(t, sizeof t, aw_fmt(g, 0xB06EE), r + 1, nm);
                if (r < 10) { lf_mfont(g, x0, y, t, 0, aw_human(g, AW_l[6][r]) ? c30 : c1c); y += 0x14; }
                else if (AW_l[6][r] == 0) lf_mfont(g, x0, 0x144, t, 0, c18);
            }
        }
    }
    (void)rank0;
    int ptr = g->rules.tab[0xB52D8 - 0xB0000], go = 0;
    if (AW_page) {                                                 /* les coupes */
        for (int k = 0; k < 9; k++) {
            int a = 0xB79FD + k * 8, sp = g->rules.tab[a - 0xB0000], ty = g->rules.tab[a + 2 - 0xB0000], x = mb16(g, a + 3), y = mb16(g, a + 5);
            int gr = p->aw[k];
            if (!gr) continue;
            aw_spr(sp, x, y);
            if (ty == 1) {
                aw_spr(gr == 5 ? 12 : 11, x + 10, y + 12);
                if (gr <= 3) aw_spr(gr == 1 ? 10 : gr == 2 ? 8 : 9, x + 0x20, y + 0x26);
            } else if (ty == 3) {
                if (gr & 1) aw_spr(13, x + 0x1E, y + 0x32);
                if (gr & 2) aw_spr(14, x + 0xE, y + 0x30);
                if (gr & 4) aw_spr(15, x + 0x2E, y + 0x30);
            }
            if (lmx > x && lmx < x + aw_w(sp) && lmy > y && lmy < y + aw_h(sp)) {
                ptr = g->rules.tab[0xB52D9 - 0xB0000];
                if (input && lmpress && !AW_pop) { AW_pop = ty; AW_popi = k; lmpress = 0; if (g->music) music_sfx(g->music, 0x1A, 0); }
            }
        }
    }
    if (AW_pop) {                                                  /* diplôme ou parchemin */
        int k = AW_popi, a = 0xB79FD + k * 8, tx = g->rules.tab[a + 7 - 0xB0000], gr = p->aw[k];
        if (AW_pop == 1) {
            int x = 0x8A, y = 0x16;
            aw_spr(21, x, y);
            for (int i = 0; i < 5; i++) aw_spr(22, aw_w(22) * i + aw_w(21) + x, y);
            aw_spr(21, x + 0x14C, y);
            for (int i = 0; i < 5; i++) aw_spr(23, x + 0x14C, aw_h(23) * i + aw_h(21) + y);
            aw_spr(21, x + 0x14C, y + 0x14A);
            for (int i = 0; i < 5; i++) aw_spr(24, aw_w(24) * i + aw_w(21) + x, y + 0x14A);
            aw_spr(21, x, y + 0x14A);
            for (int i = 0; i < 5; i++) aw_spr(25, x, aw_h(21) + y + aw_h(25) * i);
            lf_fill(aw_w(21) + x + 2, aw_h(21) + y + 2, 0x14A - aw_w(21), 0x148 - aw_h(21), c14);
            lf_fill(0xB6, 0x3E, 0x114, 4, c24); lf_fill(0xB6, 0x42, 4, 0x10E, c24);
            lf_fill(0x1C6, 0x42, 4, 0x10E, c24); lf_fill(0xB6, 0x150, 0x114, 4, c24);
            lf_fill(aw_w(21) + x, aw_h(21) + y, 0x14C - aw_w(21), 2, c24);
            lf_fill(aw_w(21) + x, aw_h(21) + y, 2, 0x14A - aw_h(21), c24);
            if (gr >= 1 && gr <= 3) aw_spr(gr == 1 ? 20 : gr == 2 ? 18 : 19, x + 0xEE, y + 0xF6);
            snprintf(t, sizeof t, aw_fmt(g, 0xB06F5), lang_group(&g->lang, 8, tx), lang_group(&g->lang, 9, gr));
            lf_wrap(g, 0xCA, 0x52, 0x1B8, 0x100, t, gr == 5 ? c2c : c28);
        } else {
            int x = (0x280 - aw_w(16) - aw_w(17)) / 2, y = 0xFA;
            aw_spr(16, x, y); aw_spr(17, x + aw_w(16), y);
            if (AW_pop == 2) snprintf(t, sizeof t, "%s", lang_group(&g->lang, 8, tx));
            else {
                const char *e[3]; int ne = 0;
                if (gr & 1) e[ne++] = lang_group(&g->lang, 8, 6);
                if (gr & 2) e[ne++] = lang_group(&g->lang, 8, 7);
                if (gr & 4) e[ne++] = lang_group(&g->lang, 8, 9);
                const char *pre = lang_group(&g->lang, 8, tx), *suf = lang_group(&g->lang, 8, tx + 1), *et = lang_group(&g->lang, 8, 8);
                if (ne == 1) snprintf(t, sizeof t, aw_fmt(g, 0xB06FE), pre, e[0], suf);
                else if (ne == 2) snprintf(t, sizeof t, aw_fmt(g, 0xB0707), pre, e[0], et, e[1], suf);
                else snprintf(t, sizeof t, aw_fmt(g, 0xB0716), pre, e[0], e[1], et, e[2], suf);
            }
            lf_wrap(g, x + 0x20, y + (AW_pop == 2 ? 0x20 : 0x18), aw_w(17) + x + aw_w(16) - 0x20, aw_h(16) + y - 0x14, t, c18);
        }
    }
    g->ptr_force = ptr;
    if (!input) return 0;
    if (lmx == AW_mx && lmy == AW_my) { if (++AW_idle > 1000) go = 1; } else { AW_mx = lmx; AW_my = lmy; AW_idle = 0; }
    if (lmpress) {
        lmpress = 0;
        if (AW_pop) AW_pop = 0;
        else if (lmx >= 0x238 && lmx <= 0x268 && lmy >= 0x148 && lmy <= 0x166) { AW_page = AW_page ? 0 : 0xE; if (g->music) music_sfx(g->music, 0x1A, 0); }   /* 0x80C80(0, BUTTON3) */
        else if (lmx >= 0x238 && lmx <= 0x268 && lmy >= 0x168 && lmy <= 0x186) go = 1;
    }
    return go;
}
static void lg_awards(Game *g)                                /* Legacy : plein cadre */
{
    aw_open(g);
    lf_begin(g);
    g->ptr_pal = &AWPAL;
    if (aw_scene(g, 1)) { AW_shown = g->w.park.aw_year; DT_ask = 0; }   /* puis les détails et la vente (0x7C36D) */
    lf_present(g, &AWPAL);
    ui_block(&g->ui, 0, 0, UI_W, UI_H);
}

/* ==================================================================== carte du monde en cours de partie : M → 0x560D2
   Fond MGLOBE-0, palette MGLPAL (0x5606C). Titre « %s %s: %d » (nom 0x4C50B, LANG groupe 6 n° 40 « SOLDE », 0xD6718)
   centré 0x12..0x23C en y 0x17E, blanc. Drapeaux 0x575A7 (MSTA, au milieu de la zone +0x14..+0x19 de chaque pays) :
   pays libre 0x2B4 (déjà eu) / 0x2B3 (trop cher) / 0x29E ; occupé 0x2A9 (le joueur) / 0x29D / 0x2B5 (déjà eu).
   Clic dans un pays : fiche 0x56532 (écran 0x16, lignes 0xB9EE0 : 7 octets libellé groupe 21, x, rang, x2 ; rang ×
   (hauteur + 6) + 0x40), OK en (0x220, 300, +0x30, +0x1E) ; pays occupé : puis fiche 0x57193 (lignes 0xB9F57, rang
   × (hauteur + 4)), un clic la ferme. Bouton du fond (0x237..0x272, 0x16D..0x182) : retour. Sons : BUTTON3 / BUTTON2.
   En partie, J+5 ≠ −1 : pas de prix au survol ni de bouton ACHETER (cas 0xE).
   Bugs d'origine corrigés : prix d'un pays gratuit (« GRATUIT » écrasé par 0) ; propriétaire « VIDE » quand le solde
   est sous le prix ; 0x57193 cas 5 (RÉPUTATION) qui répétait la valeur du cas 4 : laissé vide. */
static uint8_t *WMBG; static Palette WMPAL; static int WM_ok = -1, WM_c = -1, WM_page, WM_pre, WM_buy = -1;   /* WM_pre : avant la partie (J+5 = −1 tant que WM_buy < 0) */
static int wm_load(Game *g)
{
    if (WM_ok < 0) { WMBG = lf_load_bg(g, "MGLOBE-0.DAT"); WM_ok = WMBG && !pal_load(&WMPAL, g->datadir, "MGLPAL-0.DAT"); }
    return WM_ok;
}
static long wm_money(Game *g)                                    /* 0xD6718 : argent de départ moins le terrain */
{
    const Park *p = &g->w.park; const Rules *r = &g->rules;
    if (WM_pre) {                                                /* 0x576FE : 0xB7F7C[niveau], ou le prix de la vente */
        long m = g->carry >= 0 ? g->carry : r->start_money[g->new_diff < 0 || g->new_diff > 2 ? 1 : g->new_diff];
        if (WM_buy >= 0) m -= (long)r->country[WM_buy].land * 100000;
        return m;
    }
    if (g->w.start_bal) return g->w.start_bal;                 /* en partie : 0xD6718 tel quel (v43) */
    long m = r->start_money[p->difficulty < 0 || p->difficulty > 2 ? 1 : p->difficulty];
    if (p->country >= 0 && p->country < r->ncountry) m -= (long)r->country[p->country].land * 100000;
    return m;
}
static void wm_counts(Game *g, int *rides, int *shops, int *staff)
{
    *rides = *shops = *staff = 0;
    for (int i = 1; i < MAX_OBJ; i++) {
        int c = g->w.o[i].cls;
        if (c == CL_RIDE) ++*rides; else if (c == CL_SHOP) ++*shops; else if (c == CL_STAFF) ++*staff;
    }
}
static void wm_bits(Game *g, char *v, size_t n, int bits, int base, int none)
{
    v[0] = 0;
    for (int k = 0; k < 8; k++) if (bits & 1 << k) { size_t l = strlen(v); snprintf(v + l, n - l, "%s , ", lgg(g, 21, base + k)); }
    if (!v[0]) snprintf(v, n, "%s", lgg(g, 21, none));
    else if (strlen(v) >= 3) v[strlen(v) - 3] = 0;
}
static void wm_open(void) { WM_page = 0; WM_c = -1; WM_pre = 0; WM_buy = -1; }
static int wm_owner(Game *g, int c) { return WM_pre ? (c == WM_buy ? 0 : -1) : g->w.riv.owner[c]; }
static int wm_had(Game *g, int c) { return WM_pre ? g->owned[c] : g->w.park.owned[c]; }
/* une image ; renvoie 1 au retour à la partie */
static int wm_scene(Game *g)
{
    World *w = &g->w; const Rules *r = &g->rules; char t[200], v[160], nm[64];
    int press = lmpress, sh = lf_sh(&g->font, g->rules.tab[0xB5218 - 0xB0000], 2);
    lmpress = 0;
    lf_bg400(WMBG);
    v[0] = 0;
    if (WM_page == 0) {
        if (WM_pre) lf_up_name(g, g->np_park, nm, sizeof nm); else lf_pname(g, 0, nm, sizeof nm);
        snprintf(t, sizeof t, "%s %s: %ld", nm, lgg(g, 6, 40), wm_money(g));
        lf_mfont_c(g, 0x12, 0x23C, 0x17E, t, 0, lf_rgbp(&WMPAL, 0x3F, 0x3F, 0x3F));
        for (int c = 0; c < r->ncountry; c++) {
            const Country *k = &r->country[c]; int own = wm_owner(g, c), id;
            if (own < 0) id = wm_had(g, c) ? 0x2B4 : wm_money(g) < (long)k->land * 100000 ? 0x2B3 : 0x29E;
            else id = own == 0 ? 0x2A9 : !wm_had(g, c) ? 0x29D : 0x2B5;
            lf_anim_at(g, anim_first(&g->anim, id), k->mx + k->cw / 2, k->my + k->ch / 2);
            int over = lmx >= k->mx && lmx < k->mx + k->cw && lmy >= k->my && lmy < k->my + k->ch;
            if (over && WM_pre && WM_buy < 0 && !v[0]) {           /* J+5 = −1 : nom et prix au survol */
                char pr[32]; lf_commas(pr, (long)k->land * 100000, 0x12, 2);
                snprintf(v, sizeof v, "%s %s%s", lgg(g, 21, k->name), lgg(g, 0, 17), pr);
            }
            if (press && over) {
                g->click_snd = 0x1A; g->ui.clicks++; WM_c = c; WM_page = 1; press = 0; break;
            }
        }
        if (WM_page == 0 && WM_pre && WM_buy < 0) {
            if (!v[0]) snprintf(v, sizeof v, "%s", lgg(g, 6, 59));    /* « CHOISISSEZ UN PAYS… » */
            lf_mfont_c(g, 0x12, 0x23C, 0x16A, v, 0, lf_rgbp(&WMPAL, 0x3F, 0, 0));
        }
        if (press && lmx > 0x237 && lmx < 0x272 && lmy > 0x16D && lmy < 0x182) { g->click_snd = 0x1A; g->ui.clicks++; return 1; }
        if (WM_page == 0) return 0;
        lf_bg400(WMBG);
    }
    const Country *k = &r->country[WM_c];
    int col = lf_rgbp(&WMPAL, 0x38, 0x20, 0xE), own = wm_owner(g, WM_c);
    lf_draw_screen(g, 0x16);
    { int mp = lmpress; lf_buttons(g, NULL); lmpress = mp; }
    lf_bevel(0x28, 0x1C, 600, 0x154, lf_rgb(g, 0x38, 0x2A, 0x1A), lf_rgb(g, 0x3F, 0x3F, 0x2C));
    if (WM_page == 1) {                                          /* 0x56532 */
        int lh = sh + 6;
        for (int i = 0; ; i++) {
            int e = 0xB9EE0 + i * 7, lab = (int8_t)r->tab[e - 0xB0000];
            if (lab < 0) break;
            int x0 = mb16(g, e + 1), row = mb16(g, e + 3), x1 = mb16(g, e + 5), y = row * lh + 0x40;
            v[0] = 0;
            switch (i) {
            case 0: lf_mfont_c(g, x0, x1, y, lgg(g, 21, k->name), 0, col); continue;
            case 1: if (!k->land) snprintf(v, sizeof v, "%s", lgg(g, 6, 92)); else lf_commas(v, (long)k->land * 100000, 0x12, 1); break;
            case 2: snprintf(v, sizeof v, "%s", lgg(g, 6, 103 + k->diff)); break;
            case 3: case 4: case 5: lf_commas(v, (long)k->pop[i - 3] * 100000, 0x12, 1); break;
            case 6: snprintf(v, sizeof v, "%d.%02d%%", (uint16_t)w->c_infl[WM_c] / 100, (uint16_t)w->c_infl[WM_c] % 100); break;
            case 7: snprintf(v, sizeof v, "%d.%02d%%", (uint16_t)w->c_int[WM_c] / 100, (uint16_t)w->c_int[WM_c] % 100); break;
            case 8: snprintf(v, sizeof v, "%s", lgg(g, 21, k->econ + 0x12)); break;
            case 9: snprintf(v, sizeof v, "%d", k->taxfree); break;
            case 10: snprintf(v, sizeof v, "%d.%02d", (uint16_t)w->c_tax[WM_c] / 100, (uint16_t)w->c_tax[WM_c] % 100); break;
            case 11: wm_bits(g, v, sizeof v, k->climate, 0x18, 0x17); break;
            case 12: wm_bits(g, v, sizeof v, k->terrain, 0x1D, 0x1C); break;
            case 13: if (own < 0) snprintf(v, sizeof v, "%s", lgg(g, 21, 0)); else lf_pname(g, own, v, sizeof v); break;
            case 15:
                if (press && lmx >= x0 && lmx <= x0 + 0x30 && lmy >= row && lmy < row + 0x1E) {
                    g->click_snd = 0x19; g->ui.clicks++; WM_page = own >= 0 ? 2 : 0; press = 0;
                }
                continue;
            case 14:                                              /* ACHETER : avant la partie (J+5 = −1), prix ≤ 0xD6718 */
                if (WM_pre && WM_buy < 0 && (long)k->land * 100000 <= wm_money(g)) {
                    const char *b = lgg(g, 6, 93); int bw = lf_mfont_w(g, b);
                    lf_mfont(g, x0, y, b, 0, col);
                    lf_bevel(x0 - 4, y - 4, x0 + bw, y + sh + 2, lf_rgb(g, 0x3F, 0x3F, 0x26), lf_rgb(g, 0x38, 0x20, 0x0F));
                    if (press && lmx >= x0 - 4 && lmx <= x0 + bw && lmy >= y - 4 && lmy < y + sh + 6) {
                        g->click_snd = 0x19; g->ui.clicks++; WM_buy = WM_c; WM_page = 2; press = 0;   /* puis 0x57193 */
                    }
                }
                continue;
            default: continue;
            }
            if (v[0]) { lf_mfont(g, x0, y, lgg(g, 21, lab), 0, col); lf_mfont(g, x1, y, v, 0, col); }
        }
    } else if (own >= 0 && own < NPLAYERS) {                     /* 0x57193 */
        int lh = sh + 4; const uint8_t *J = w->riv.J[own], *K = w->riv.K[own];
        int nr, ns, nst; wm_counts(g, &nr, &ns, &nst);
        static const uint8_t J0[0x222];
        if (WM_pre) { nr = ns = nst = 0; J = J0; }               /* avant la partie : joueur tout neuf */
        for (int i = 0; ; i++) {
            int e = 0xB9F57 + i * 7, lab = (int8_t)r->tab[e - 0xB0000];
            if (lab < 0) break;
            int x0 = mb16(g, e + 1), row = mb16(g, e + 3), x1 = mb16(g, e + 5), y = row * lh + 0x40;
            v[0] = 0;
            switch (i) {
            case 0: lf_mfont_c(g, x0, x1, y, lgg(g, 21, k->name), 0, col); continue;
            case 1: if (WM_pre) lf_up_name(g, g->np_park, v, sizeof v); else lf_pname(g, own, v, sizeof v); break;
            case 2: lf_commas(v, WM_pre ? wm_money(g) : own == 0 ? (long)w->park.money : (long)lf_r32(J, 10), 10, 1); break;
            case 3: snprintf(v, sizeof v, "%d", J[0x1A] + J[0x1B] * 5); break;
            case 4: if ((int8_t)J[0x32] < 0) snprintf(v, sizeof v, "%s", lgg(g, 21, 0x2C)); else lf_pname(g, J[0x32], v, sizeof v); break;
            case 5: break;
            case 6: snprintf(v, sizeof v, "%d", own == 0 ? nr : K[0x82]); break;
            case 7: snprintf(v, sizeof v, "%d", own == 0 ? ns : K[0xE0]); break;
            case 8: snprintf(v, sizeof v, "%d", own == 0 ? nst : (int)(uint16_t)lf_r16(K, 0xC2)); break;
            case 9: snprintf(v, sizeof v, "%d", WM_pre ? 0 : own == 0 ? (int)w->park.present : (int)(int16_t)lf_r16(K, 0x1F)); break;
            }
            lf_mfont(g, x0, y, lgg(g, 21, lab), 0, col); lf_mfont(g, x1, y, v, 0, col);
        }
        if (press) { WM_page = 0; press = 0; }
    } else WM_page = 0;
    return 0;
}
static void lg_worldmap(Game *g)                                 /* Legacy : plein cadre */
{
    lf_begin(g);
    g->ptr_pal = &WMPAL;
    if (wm_scene(g)) g->wm_on = 0;
    lf_present(g, &WMPAL);
    ui_block(&g->ui, 0, 0, UI_W, UI_H);
}

/* ==================================================================== écrans de démarrage d'origine (Legacy)
   0x1B6A8 (écran 0x66) : MMENU-0 jusqu'à un clic ou une touche. 0x1A836 (écran 0x50) : fond MMENU-1, six lignes
   LANG groupe 16 n° 1..6 en (0xB4, 0xAA + k × (h + 6)), couleur 0xE6, 0xF2 sous la souris, 0xDC pour CONTINUER
   s'il n'y a rien à reprendre ; clic ou F1..F6 : 1 nouveau propriétaire (0x576FE, 0x1A2CA, 0x560D2), 2 charger
   (0x1AF83 : titre groupe 2 n° 68 centré 0x72..0x212 en y 0x86, dix lignes groupe 2 n° 4.. en y 0x9A + 16 k : 0xDE
   si la sauvegarde existe, 0xE6 sinon, 0xF2 sous la souris ; Échap ressort), 3 continuer, 4 intro (INTRO.EXE :
   DATA/INTRO.DAT, voir movie_start), 5 remerciements (0x1B513 : groupe 16 dès n° 7, pages séparées par « + », fin « * », lignes centrées
   0xA4..0x1F0 dès y 0xAC, pas h + 2, blanc 0xD777E, 300 images ou clic droit), 6 retour au DOS. Sans surnom
   (0xD66B0), 0x793B1(groupe 6 n° 99) le demande (8 caractères sans espace). Remake : Échap ouvre ses options. */
static uint8_t *FR0, *FR1; static SpriteSet FRPLAY; static int FR_ok = -1, FR_state, FR_seen, FR_key = -1, FR_page, FR_t;
static int lgf_load(Game *g)
{
    if (FR_ok < 0) {
        FR0 = lf_load_bg(g, "MMENU-0.DAT"); FR1 = lf_load_bg(g, "MMENU-1.DAT");
        FR_ok = FR0 && FR1 && !ex_load(&FR_ok, &FRPLAY, g->datadir, "MPLAY-0.TAB", "MPLAY-0.DAT") && FRPLAY.count > 10 && wm_load(g);
    }
    return FR_ok;
}
static int fr_can_continue(Game *g) { return g->has_save; }
/* 0x110D0 : au menu (écran 0x50), si SAVE/DEMO.GY existe (0xB14AE), 3 000 tours sans clic, touche ni mouvement de
   la souris (0xD6606) → 0x5B55A : démo (0xD7760). 0x5B5D0 à chaque image : compteur 0xD787C ; à 2 le parc DEMO.GY
   (0x2E035(−2)), puis tous les 500 la vue sur une case (0xD667A, 0xD6666) ; à 6 000 ou à la moindre entrée, 0x5B82A
   remet tout à zéro (0x19EEE) et revient au menu. */
static const int8_t DEMO_CAM[11][2] = { { 0x1B, 0x34 }, { 0x28, 0x2C }, { 0x32, 0x18 }, { 0x1B, 0x17 }, { 0x31, 0x00 },
    { 0x1A, 0x25 }, { 0x0C, 0x29 }, { 0x05, 0x2D }, { 0x08, 0x17 }, { 0x1F, 0x18 }, { 0x36, 0x18 } };
static void fr_menu(Game *g)                                       /* 0x1A836 */
{
    int lh = lf_sh(&g->font, g->rules.tab[0xB5218 - 0xB0000], 2), y = 0xAA, hot = -1;
    lf_bg400(FR1);
    for (int k = 1; k < 7; k++, y += lh + 6) {
        if (lmy >= y && lmy < y + lh + 6) hot = k;
        int c = k == hot ? 0xF2 : 0xE6;
        if (k == 3 && !fr_can_continue(g)) c = 0xDC;
        lf_mfont(g, 0xB4, y, lgg(g, 16, k), 0, c);
    }
    int pick = lmpress ? hot : -1;
    if (FR_key >= K_F1 && FR_key <= K_F6) pick = FR_key - K_F1 + 1;
    FR_key = -1;
    if (pick < 1) return;
    if (pick != 4 && pick != 5) { g->click_snd = 1; g->ui.clicks++; }
    switch (pick) {
    case 1:                                                       /* nouveau propriétaire */
        g->carry = -1; memset(g->owned, 0, sizeof g->owned); g->nparks = 0;
        if (!g->form_init) { g->form_init = 1; g->new_mode = 2; g->new_diff = 1; g->new_vis = 0; g->new_rivals = 0; g->new_force = 0; g->new_played = 0; }
        g->screen = SCREEN_SETUP; g->ui.typed[0] = 0; g->ui.backspace = 0; FR_t = 1; break;
    case 2: FR_state = 2; mb_slots(g); break;
    case 3:
        if (g->has_save && game_load(g) == 0) { g->screen = SCREEN_GAME; g->paused = 0; }
        break;
    case 4: movie_start(g, 3, 0, 0); break;                     /* INTRO.EXE : l'intro, retour au menu à la fin */
    case 5: FR_state = 3; FR_page = 7; FR_t = 0; break;
    case 6: g->quit = 1; break;
    }
}
static void fr_load(Game *g)                                       /* 0x1AF83(0) */
{
    lf_bg400(FR1);
    lf_mfont_c(g, 0x72, 0x212, 0x86, lgg(g, 2, 68), 0, 0xF2);
    int hot = -1;
    for (int k = 0; k < 10; k++) {
        int y = k * 16 + 0x9A;
        if (hot < 0 && lmy >= y && lmy < y + 16) hot = k;
        int c = MB_slot_ok[k] ? (hot == k ? 0xF2 : 0xDE) : (hot == k ? 0xF2 : 0xE6);
        lf_mfont_c(g, 0x72, 0x212, y, lgg(g, 2, 4 + k), 0, c);
    }
    if ((lmpress || FR_key == K_ENTER) && hot >= 0 && MB_slot_ok[hot]) {
        char p[300]; slot_path(g, hot, p, sizeof p);
        if (load_from(g, p) == 0) { g->screen = SCREEN_GAME; g->paused = 0; FR_state = 1; }
    }
    if (FR_key == K_ESC) FR_state = 1;
    FR_key = -1;
}
static void fr_credits(Game *g)                                    /* 0x1B513(groupe 16 + 7) */
{
    int lh = lf_sh(&g->font, g->rules.tab[0xB5218 - 0xB0000], 2), y = 0xAC, k = FR_page;
    lf_bg400(FR1);
    for (; lgg(g, 16, k)[0] != '+' && lgg(g, 16, k)[0] != '*'; k++, y += lh + 2) lf_mfont_c(g, 0xA4, 0x1F0, y, lgg(g, 16, k), 0, KC(g, K77E));
    if (++FR_t >= 300 || lmrpress) { FR_t = 0; FR_page = k + 1; if (lgg(g, 16, k)[0] == '*') FR_state = 1; }
    FR_key = -1;
}
/* 0x576FE (avant 0x1A2CA et 0x560D2) : l'écran 0x16 sur le menu, cadre (0x28, 0x1C)-(600, 0x154), puis les lignes
   0xB9FA4 (19 octets : libellé groupe 22, x, x1, rang, x2, écart, n° de champ, genre 1 texte / 2 choix / 4 fin,
   choix, 1er libellé, 1er sprite MPLAY) en y = (h + 4 + écart) × rang + 0x28. Texte : sprites s et s + 1 côte à côte,
   saisie 0x3B496 / 0x3DA5E dans (x1 + 4, y, x2 − 4, y + h + 2) ; choix : sprite s par case, s + 5 pour le choix,
   libellé centré noir. Libellés couleur 0xB14DA[5], noir pour la ligne active. Clavier : Entrée / ↓ suivante, ↑
   précédente, ← → change le choix. Fin : (0x220..0x250, 300..0x14A) → 0xD66F0 = 0xB7F88[concurrents], 0xD6718 =
   0xB7F7C[niveau] si aucun parc n'a été eu. SURNOM : 8 lettres ou chiffres ; ÂGE : chiffres, 1..127. */
static int FM_cur = 1;
static int fm_val(Game *g, int i, int set)
{
    int *v[12] = { 0, 0, 0, 0, &g->np_sex, 0, &g->new_mode, &g->new_vis, &g->new_diff, &g->new_rivals, &g->new_force, &g->new_played };
    if (i < 0 || i > 11 || !v[i]) return -1;
    if (set >= 0) *v[i] = set;
    return *v[i];
}
static char *fm_buf(Game *g, int i, int *cap)
{
    static char age[8];
    switch (i) {
    case 1: *cap = 31; return g->np_name;
    case 2: *cap = 8; return g->np_nick;
    case 3: snprintf(age, sizeof age, "%d", g->np_age); *cap = 3; return age;
    case 5: *cap = 31; return g->np_park;
    }
    return NULL;
}
static int lg_form(Game *g)                                        /* 1 : fin */
{
    const Rules *r = &g->rules; const SpriteSet *P = &FRPLAY;
    int sh = lf_sh(&g->font, g->rules.tab[0xB5218 - 0xB0000], 2), lh = sh + 4, done = 0, n = 0;
    lf_bg400(FR1);
    lf_draw_screen(g, 0x16);
    { int mp = lmpress; lf_buttons(g, NULL); lmpress = mp; }   /* le bouton est dessiné ; la zone de fin est testée plus bas */
    lf_bevel(0x28, 0x1C, 600, 0x154, lf_rgb(g, 0x38, 0x2A, 0x1A), lf_rgb(g, 0x3F, 0x3F, 0x2C));
    if (g->np_age < 1) g->np_age = 1;
    int key = FR_key; FR_key = -1;
    for (int i = 0; ; i++, n++) {
        int e = 0xB9FA4 + i * 0x13, lab = (int8_t)r->tab[e - 0xB0000];
        if (lab < 0) break;
        int x0 = mb16(g, e + 1), x1 = mb16(g, e + 3), row = mb16(g, e + 5), x2 = mb16(g, e + 7), gap = mb16(g, e + 9);
        int fl = mb16(g, e + 0xD), nopt = mb16(g, e + 0xF), ob = r->tab[e + 0x11 - 0xB0000], sp = r->tab[e + 0x12 - 0xB0000];
        int y = (lh + gap) * row + 0x28, y2 = y + lh, act = FM_cur == i;
        if (fl == 0) {                                            /* titre */
            lf_mfont_c(g, 0, 0x280, row + 6, lgg(g, 22, lab), 0, LC(g, 5));
            lf_bevel(x0, row, x2, row + gap, lf_rgb(g, 0x38, 0x2A, 0x1A), lf_rgb(g, 0x3F, 0x3F, 0x2C));
            continue;
        }
        if (fl & 4) {
            if (lmpress && lmx > 0x21F && lmx < 0x251 && lmy > 299 && lmy < 0x14A) { g->click_snd = 0x1A; g->ui.clicks++; done = 1; }
            continue;
        }
        lf_mfont(g, x0, y + 4, lgg(g, 22, lab), 0, act ? KC(g, K773) : LC(g, 5));
        if (fl & 1) {                                             /* champ de saisie */
            int cap = 0; char *b = fm_buf(g, i, &cap);
            lf_spr(P, sp, x1, y, 2, -1); lf_spr(P, sp + 1, x1 + lf_sw(P, sp, 2), y, 2, -1);
            if (lmpress && lmx >= x0 && lmx <= x2 && lmy >= y && lmy < y2) { g->click_snd = 0x1A; g->ui.clicks++; FM_cur = i; act = 1; lmpress = 0; }
            if (act && b) {                                       /* 0x3B496 */
                int len = (int)strlen(b);
                for (int k = 0; k < g->ui.backspace; k++) if (len > 0) b[--len] = 0;
                for (const unsigned char *t = (const unsigned char *)g->ui.typed; *t; t++) {
                    unsigned char c = (unsigned char)toupper(*t);
                    int ok = i == 3 ? (c >= '0' && c <= '9') : i == 2 ? isalnum(c) != 0 : (isalnum(c) || c == ' ' || c == '\'' || c == '-');
                    if (ok && len < cap) { b[len++] = (char)c; b[len] = 0; }
                }
                g->ui.typed[0] = 0; g->ui.backspace = 0;
                if (i == 3) g->np_age = atoi(b);
            }
            char up[48]; lf_up_name(g, b ? b : "", up, sizeof up);
            lf_mfont(g, x1 + 8, y + 4, up, 0, KC(g, K773));
            if (act && (g->frame_count / 8) & 1) lf_fill(x1 + 8 + lf_mfont_w(g, up) + 1, y + 4, 6, sh, 0x33);
        } else if (fl & 2) {                                      /* choix */
            int cw = lf_sw(P, sp, 2), cur = fm_val(g, i, -1);
            for (int k = 0; k < nopt; k++) {
                int cx = x1 + k * (cw + 2);
                lf_spr(P, k == cur ? sp + 5 : sp, cx, y, 2, -1);
                lf_mfont_c(g, cx, cx + cw, y + 4, lgg(g, 22, ob + k), 0, KC(g, K773));
                if (lmpress && lmx >= cx && lmx <= cx + cw && lmy >= y && lmy < y2) { g->click_snd = 0x1A; g->ui.clicks++; fm_val(g, i, k); FM_cur = i; lmpress = 0; }
            }
            if (lmpress && lmx >= x0 && lmx <= x1 && lmy >= y && lmy < y2) { g->click_snd = 0x1A; g->ui.clicks++; FM_cur = i; lmpress = 0; }
            if (act && key == K_LEFT && cur > 0) fm_val(g, i, cur - 1);
            if (act && key == K_RIGHT && cur < nopt - 1) fm_val(g, i, cur + 1);
        }
    }
    if (key == K_UP && FM_cur > 1) FM_cur--;
    if ((key == K_DOWN || key == K_ENTER || key == K_TAB) && FM_cur < n - 2) FM_cur++;
    if (g->np_age > 127) g->np_age = 127;
    if (g->np_age < 1) g->np_age = 1;
    return done;
}
static void lg_front(Game *g)
{
    lf_begin(g);
    g->ptr_pal = NULL;
    const Palette *pal = &g->pal;
    if (g->screen == SCREEN_MENU) {
        if (!FR_seen) { FR_seen = 1; FR_state = 0; }
        if (FR_state == 0) {                                      /* 0x1B6A8 */
            lf_bg400(FR0);
            if (lmpress || FR_key >= 0) {
                FR_state = 1; lmpress = 0; FR_key = -1;
                if (!g->np_nick[0]) { FR_state = 4; RN_buf[0] = 0; RN_cur = -1; RN_key = 0; RN_q = 99; g->ui.typed[0] = 0; g->ui.backspace = 0; }
            }
        } else if (FR_state == 4) {                               /* 0x1A836 : 0x793B1(« QUEL EST VOTRE SURNOM ? ») */
            lf_bg400(FR1);
            int r = lf_rename(g);
            if (r == 1) {                                         /* 8 caractères au plus, sans espace ni tabulation */
                int n = 0; for (const char *c = RN_buf; *c && n < 8; c++) if (*c != ' ' && *c != '\t') g->np_nick[n++] = *c;
                g->np_nick[n] = 0;
            }
            if (r == 1 && g->np_nick[0]) FR_state = 1;
            if (r) { RN_q = 53; RN_buf[0] = 0; RN_cur = -1; if (r == -1) FR_state = 1; }
        } else if (FR_state == 2) fr_load(g);
        else if (FR_state == 3) fr_credits(g);
        else fr_menu(g);
    } else if (g->screen == SCREEN_SETUP) {
        if (FR_t) { FR_t = 0; FM_cur = 1; }
        if (lg_form(g)) { wm_open(); WM_pre = 1; g->screen = SCREEN_WORLD; }
    } else if (g->screen == SCREEN_WORLD) {
        if (!WM_pre) { wm_open(); WM_pre = 1; }
        pal = &WMPAL; g->ptr_pal = &WMPAL;
        if (FR_key == K_ESC) { FR_key = -1; WM_pre = 0; g->screen = SCREEN_MENU; FR_state = 1; }
        else if (wm_scene(g)) {                                   /* bouton du fond : 0x560D2 rend J+5 */
            int c = WM_buy; WM_pre = 0;
            if (c >= 0) { g->sel_country = c; game_new(g); }
            else { if (g->carry >= 0) { g->carry = -1; memset(g->owned, 0, sizeof g->owned); g->nparks = 0; } g->screen = SCREEN_MENU; FR_state = 1; }
        }
        FR_key = -1;
    }
    g->ui.typed[0] = 0; g->ui.backspace = 0;
    lf_present(g, pal);
    ui_block(&g->ui, 0, 0, UI_W, UI_H);
}

/* ==================================================================== vente aux enchères : 0x7B65C / 0x7B73E
   Fond MAUCT (palette du jeu), commissaire MAUSPR : images 0xBEB86 (7 octets : sprite, x, y) ; sans enchérisseur
   9 → 13 (une toutes les 25 images) ; avec : 0..19 pendant 125 images, puis jusqu'à 8 (coup de marteau), repris à
   chaque nouvelle phase ; pancarte (sprite 1) de l'enchérisseur en 0xBEB26 + 4 × fiche. Textes MFONT centrés
   0x76..0x17A dès y 0x44 (+ hauteur + 6) : nom du vendeur, LANG 629, 630 (prix courant) ; petite police : nom du
   parc et prix (0x18 / 0xF0, 0x164), secondes restantes (0x162, 0x16C), enchérisseur et prix payé (y 0x174) ;
   phase (LANG 584, 585, 586) alignée à droite sur 0x22E en y 0x80. Clic : BUTTON6 ; dans (0x22C..0x268,
   0x164..0x182) l'enchère s'arrête ; ensuite 186 images d'attente. */
static uint8_t *AUBG; static SpriteSet AUSPR; static int AU_ok = -1, AU_f18 = 9, AU_f28, AU_c2c, AU_tail = -1, AU_on;
static void auction_step(Game *g);
static void auction_finish(Game *g);
static int au_load(Game *g)
{
    if (AU_ok < 0) { AUBG = lf_load_bg(g, "MAUCT-0.DAT"); AU_ok = AUBG && !ex_load(&AU_ok, &AUSPR, g->datadir, "MAUSPR-0.TAB", "MAUSPR-0.DAT") && AUSPR.count > 16; }
    return AU_ok;
}
static void au_reset(void) { AU_on = 1; AU_f18 = 9; AU_f28 = 0; AU_c2c = 0; AU_tail = -1; }
static void au_frame(Game *g, int x, int y, int f)
{
    (void)x; (void)y;
    if (f < 0 || f > 19) return;
    int a = 0xBEB86 + f * 7;
    lf_spr(&AUSPR, g->rules.tab[a - 0xB0000], mb16(g, a + 1), mb16(g, a + 3), 2, -1);
}
/* une image de la scène ; adv = l'enchère a avancé d'une image */
static void au_scene(Game *g, int adv)
{
    if (!AU_on) au_reset();
    char t[160], nm[64];
    int ref = lf_sh(&g->font, g->rules.tab[0xB5218 - 0xB0000], 2), c6b = KC(g, K76B), c7e = KC(g, K77E);
    lf_bg400(AUBG);
    int y = 0x44;
    lg_pname(g, 0, nm, sizeof nm); y += ref + 6; lf_mfont_c(g, 0x76, 0x17A, y, nm, 0, c6b);
    y += ref + 6; lf_mfont_c(g, 0x76, 0x17A, y, lang(g, 629), 0, c6b);
    snprintf(t, sizeof t, lang(g, 630), (int)g->auc_price); y += ref + 6; lf_mfont_c(g, 0x76, 0x17A, y, t, 0, c6b);
    snprintf(nm, sizeof nm, "%s", g->w.park.park_name); for (char *c = nm; *c; c++) if (*c >= 'a' && *c <= 'z') *c -= 32;
    lf_tiny(g, 0x18, 0x164, nm, c7e);
    snprintf(t, sizeof t, "%d", (int)g->auc_price); lf_tiny(g, 0xF0, 0x164, t, c7e);
    snprintf(t, sizeof t, "%d", g->auc_left / 0x3E); lf_tiny(g, 0x162, 0x16C, t, c7e);
    if (g->auc_bidder < 0) {
        au_frame(g, 0, 0, AU_f18);
        if (adv && g->auc_left % 0x19 == 0 && AU_f18 < 0xD) AU_f18++;
    } else {
        int el = g->auc_last - g->auc_left, ph = el / 0xBA;
        if (adv) {
            if (ph != (el - 1) / 0xBA) { AU_f28 = 0; AU_c2c = 0x7D; }
            AU_c2c++;
            if (AU_c2c < 0x7D) { if (AU_c2c % 0x19 == 0 && ++AU_f28 > 0x13) AU_f28 = 0; }
            else if (AU_c2c % 0x19 != 0 && AU_f28 < 8) AU_f28++;
        }
        au_frame(g, 0, 0, AU_f28);
        lg_pname(g, g->auc_bidder, nm, sizeof nm); lf_tiny(g, 0x18, 0x174, nm, c7e);
        snprintf(t, sizeof t, "%d", (int)g->auc_paid); lf_tiny(g, 0xF0, 0x174, t, c7e);
        {   /* 0x7B73E : place = 0xBEB26 + 4 × fiche (1..24) ; la table n'a que 24 places (0..23) : la place 0 ne sert
               jamais et la fiche 24 tombe hors table (y = −29 182, pancarte invisible). Bug d'origine corrigé : 24 → place 0 */
            int seat = g->auc_bidder >= 24 ? 0 : g->auc_bidder;
            lf_spr(&AUSPR, 1, mb16(g, 0xBEB26 + seat * 4), mb16(g, 0xBEB28 + seat * 4), 2, -1);
        }
        if (g->auc_done || ph >= 2) snprintf(t, sizeof t, lang(g, 586), (int)g->auc_paid);
        else snprintf(t, sizeof t, "%s", lang(g, 584 + ph));
        lf_mfont(g, 0x22E - lf_mfont_w(g, t), 0x80, t, 0, c7e);
    }
}
static void lg_auction(Game *g)                                /* Legacy : plein cadre */
{
    lf_begin(g);
    int adv = 0;
    if (!g->auc_done) { auction_step(g); adv = 1; }
    if (lmpress || lmrpress) {
        if (g->music) music_sfx(g->music, 0x25, 0);   /* 0x80C80(0, BUTTON6) */
        if (!g->auc_done && lmx > 0x22B && lmx < 0x268 && lmy > 0x163 && lmy < 0x182) g->auc_done = 1;
        lmpress = lmrpress = 0;
    }
    au_scene(g, adv);
    if (g->auc_done) {
        if (AU_tail < 0) AU_tail = 0xBA;
        if (--AU_tail <= 0) { AU_on = 0; auction_finish(g); }
    }
    lf_present(g, &g->pal);
    ui_block(&g->ui, 0, 0, UI_W, UI_H);
}

/* ==================================================================== détails de fin d'année et vente : 0x7C36D
   Après 0x7401C. Écran 0x19 (0x35F21) + boutons (0x3D72B), cadre 0x3E149 (0x28, 0x1C)-(600, 0x154). Lignes 0xBEC0B
   (9 octets : texte LANG 529 + k, x0, rangée, x1, x2) en y = rangée × (hauteur + 6) + 0x40 : 0 titre centré, 1 / 2
   en-têtes alignés à droite, 3..12 libellé, cette année (x1) et l'an dernier (x2) en 0x56E7E(10) ; 13 : bouton OK
   (544, 300, 48 × 30, BUTTON2). Vente si mise à prix (2 × valeur / 1000) × 1000 > 50 000, acheteur (0x73EE8) et
   horloge > 60 000 : « %s %d » (LANG 620) en (0x38, 0x130) dans un cadre ; clic → boîte oui / non 0x78E36
   (LANG 627, « MISE A PRIX %d ») → enchère 0x7B65C / 0x7B73E. Valeurs « l'an dernier » : B+0x694..0x6B4, relevées en
   sortie de l'écran (remake : World.ye_last, pris à l'affichage suivant). */
static void ye_values(Game *g, int32_t v[10])
{
    Park *p = &g->w.park; long inc = 0, exp = 0, dg = 0, dp = 0;
    for (int m = 0; m < 12; m++) { inc += p->ghist[1][0][m]; exp += p->ghist[2][0][m]; }
    for (int i = 0; i < p->nledger; i++) { if (p->ledger[i].cat == 21) dg += p->ledger[i].amount; if (p->ledger[i].cat == 22) dp -= p->ledger[i].amount; }
    v[0] = p->value; v[1] = p->share_price; v[2] = p->money; v[3] = p->loan;
    v[4] = (int32_t)((((long)p->share_price * p->shares_total + 50000) / 50000 + 1) * 50000);
    v[5] = (int32_t)inc; v[6] = (int32_t)exp; v[7] = (int32_t)dg; v[8] = (int32_t)dp;
    v[9] = g->w.riv.J[0][0x221] ? 0 : g->w.tax_paid;               /* B+0x68C, 0 si le terrain est racheté */
}
static void ye_snapshot(Game *g)                                  /* une fois par fin d'année */
{
    World *w = &g->w;
    if (w->ye_year == w->park.aw_year) return;
    int32_t keep_tax = w->ye_last[9];
    if (w->ye_year) memcpy(w->ye_last, w->ye_now, sizeof w->ye_last);
    if (w->ye_year && w->riv.J[0][0x221]) w->ye_last[9] = keep_tax;   /* B+0x6B4 n'est relevé que sans rachat */
    w->ye_year = w->park.aw_year;
    ye_values(g, w->ye_now);
    w->ye_last[2] = w->park.ghist[0][0][10];                      /* « solde, l'an dernier » = J+0x16 : le solde du mois d'avant */
}
/* boîte oui / non 0x78F89 (titre, texte) : 1 oui, −1 non, 0 en attente */
static int lf_yesno(Game *g, const char *title, const char *body)
{
    int ok = 0, t0 = 400 / 3, t1 = 400 - 400 / 3, col = lf_rgb(g, 0x21, 0x21, 0x21);
    lf_fill(0xA0 + 2 * LT, t0 + 2 * LT, 0x1E0 - 0xA0 - 2 * LT, t1 - t0 - 2 * LT, LC(g, 0));
    lf_frame(g, 0xA0, t0, 0x1E0, t1, 1, 0xA9);
    lf_wrap(g, 0xB0, t0 + 0x10, 0x1D0, t0 + 0x30, title, col);
    lf_wrap(g, 0xB0, t0 + 0x20, 0x1D0, t1 - 0x40, body, col);   /* 0x78F89 : texte en t0 + 0x20 (0x40BBC), titre éventuel en t0 + 0x10 */
    const SpriteSet *M = &g->mreq;
    int oy = t1 + 0x10 - lf_sh(M, 185, 1) * 2, cxb = 0x1D0 - lf_sw(M, 187, 2), cy = t1 + 0x10 - lf_sh(M, 187, 1) * 2;
    lf_spr(M, 185, 0xB0, oy, 1, -1);
    if (lmpress && 0xB0 < lmx && lmx < 0xB0 + lf_sw(M, 185, 2) && oy < lmy && lmy < oy + lf_sh(M, 185, 1) * 2) ok = 1;
    else {
        lf_spr(M, 187, cxb, cy, 1, -1);
        if (lmpress && cxb < lmx && lmx < cxb + lf_sw(M, 187, 2) && cy < lmy && lmy < cy + lf_sh(M, 187, 1) * 2) ok = -1;
    }
    if (ok) { if (g->music) music_sfx(g->music, 0x1A, 0); lmpress = 0; }
    return ok;
}
static void lg_details(Game *g)                                  /* Legacy : plein cadre ; à la sortie, aw_seen ou l'enchère */
{
    World *w = &g->w; char t[160], a[32], b[32];
    lf_begin(g);
    lf_fill(0, 0, 640, 400, 0);
    lf_draw_screen(g, 0x19);
    int mp = lmpress; if (DT_ask) lmpress = 0;
    g->click_snd = 0x19;                                          /* BUTTON2 */
    int hit = lf_buttons(g, NULL);                                /* 0x3D72B : le bouton OK de l'écran 0x19 */
    lmpress = DT_ask ? mp : lmpress;
    int lh = lf_sh(&g->font, g->rules.tab[0xB5218 - 0xB0000], 2) + 6, c18 = lf_rgb(g, 0x38, 0x20, 0xE);
    lf_bevel(0x28, 0x1C, 600, 0x154, lf_rgb(g, 0x38, 0x2A, 0x1A), lf_rgb(g, 0x3F, 0x3F, 0x2C));
    int press = DT_ask ? 0 : lmpress, done = hit >= 0;
    for (int i = 0; ; i++) {
        int e = 0xBEC0B + i * 9, k = (int8_t)g->rules.tab[e - 0xB0000];
        if (k < 0) break;
        int x0 = mb16(g, e + 1), row = mb16(g, e + 3), x1 = mb16(g, e + 5), x2 = mb16(g, e + 7), y = row * lh + 0x40;
        if (i == 0) lf_mfont_c(g, x0, x1, y, lang(g, 529 + k), 0, c18);
        else if (i <= 2) lf_mfont(g, x1 - lf_mfont_w(g, lang(g, 529 + k)), y, lang(g, 529 + k), 0, c18);
        else if (i <= 12) {
            lf_commas(a, w->ye_now[i - 3], 10, 0); lf_commas(b, w->ye_last[i - 3], 10, 0);
            lf_mfont(g, x0, y, lang(g, 529 + k), 0, c18);
            lf_mfont(g, x1 - lf_mfont_w(g, a), y, a, 0, c18);
            lf_mfont(g, x2 - lf_mfont_w(g, b), y, b, 0, c18);
        } else if (press && lmx >= x0 && lmx <= x0 + 0x30 && lmy >= mb16(g, e + 3) && lmy < mb16(g, e + 3) + 0x1E) {
            g->ui.clicks++; done = 1;                             /* OK : BUTTON2 */
        }
    }
    int32_t pr = rivals_sale_price(&g->sim);
    if (rivals_can_sell(&g->sim)) {
        snprintf(t, sizeof t, "%s %d", lang(g, 620), (int)pr);
        int tw = lf_mfont_w(g, t);
        lf_mfont(g, 0x38, 0x130, t, 0, c18);
        lf_bevel(0x34, 300, tw + 0x38, lh - 6 + 0x132, KC(g, K781), KC(g, K770));
        if (press && lmx > 0x33 && lmx <= tw + 0x38 && lmy > 299 && lmy < lh - 6 + 0x132) DT_ask = 1;
    }
    if (DT_ask) {
        snprintf(t, sizeof t, lang(g, 626), (int)pr);
        int r = lf_yesno(g, lang(g, 627), t);
        if (r) DT_ask = 0;
        if (r == 1) {                                             /* 0x7B65C */
            g->auc_on = 1; AU_on = 0; g->auc_confirm = 0; g->auc_done = 0; g->auc_bidder = -1; g->auc_left = 0x744; g->auc_last = 0;
            g->auc_price = pr; g->auc_paid = 0;
        }
    }
    lmpress = 0;
    if (done) g->aw_seen = w->park.aw_year;
    lf_present(g, &g->pal);
    ui_block(&g->ui, 0, 0, UI_W, UI_H);
}
