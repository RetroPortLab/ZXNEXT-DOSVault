/* Monde : objets, cases, horloge, livre de comptes, recherche de chemin, boucle de jeu.
   Règles : re/findings/economie.md §1-2, visiteurs.md §1 et §4, carte.md. */
#include "sim.h"
#define T(x) (x)
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const int DX[4] = { 0, 1, 0, -1 }, DY[4] = { -1, 0, 1, 0 };

void sfx(Sim *s, int id) { sfx_at(s, id, -1, -1); }
void sfx_at(Sim *s, int id, int tx, int ty)
{
    if (s->sfx_n >= 32) return;
    s->sfx_tx[s->sfx_n] = (int8_t)(in_map(tx, ty) ? tx : -1); s->sfx_ty[s->sfx_n] = (int8_t)(in_map(tx, ty) ? ty : -1);
    s->sfx_q[s->sfx_n++] = (uint8_t)id;
}

/* 0x12B1F (bloc des 64 tops, horloge > 24 000) : au plus 4 épisodes par an (0xB14D1, remis à 0 en fin
   d'année par 0x7401C). Mois m = (horloge % 12000) / 1000 + 1, r = hasard(512) :
   m 1, 2, 12 : r 0-2 neige, 3-4 orage, 5 pluie ; m 3-5 : r 0-1 orage, 2-3 pluie ;
   m 6-8 : r 0 orage, 1 pluie ; m 9-11 : r 0 neige, 1 orage, 2-3 pluie. Vent = 3 − hasard(7).
   Fin : après 1000 tops, ou après 200 avec 1 chance sur 16 à chaque passage. */
void weather_tick(Sim *s)
{
    World *w = s->w;
    if (w->weather == 0 && w->wcount < 4) {
        int m = (int)((w->clock % 12000) / 1000) + 1, r = rnd(s, 0x200), t = 0;
        if (m < 3 || m >= 12) t = r <= 2 ? 2 : r <= 4 ? 4 : r == 5 ? 1 : 0;
        else if (m <= 5) t = r <= 1 ? 4 : r <= 3 ? 1 : 0;
        else if (m <= 8) t = r == 0 ? 4 : r == 1 ? 1 : 0;
        else t = r == 0 ? 2 : r == 1 ? 4 : r <= 3 ? 1 : 0;
        w->weather = (int16_t)t;
        if (t) { w->wcount++; w->wstart = (int32_t)w->clock; w->wind = (int16_t)(3 - rnd(s, 7)); }
    } else if ((int32_t)(w->clock - w->wstart) < 0x3E9) {
        if ((int32_t)(w->clock - w->wstart) > 200 && rnd(s, 16) == 0) w->weather = 0;
    } else w->weather = 0;
}

int rnd(Sim *s, int n)
{
    /* 0x18B92 : graine 32 bits multipliée par 0xBB40E62D, tirage = (graine >> 8) & 0x7FFF */
    if (!s->w->rng) s->w->rng = 0x7FBE5;  /* 0x12452 : graine 0xD3AF4 = 0x7FBE5 au lancement */
    s->w->rng = s->w->rng * 0xBB40E62Du; s->rnd_count++;
    return n > 0 ? (int)(((s->w->rng >> 8) & 0x7FFF) % (uint32_t)n) : 0;
}

int in_map(int x, int y) { return x >= 0 && y >= 0 && x < MAP_W && y < MAP_H; }
Tile *tile_at(Sim *s, int x, int y) { return in_map(x, y) ? &s->w->map[y][x] : NULL; }
int outside_park(Sim *s, int y) { return y > s->w->wall_y; }
int props_at(Sim *s, int x, int y) { return in_map(x, y) ? s->r->props[s->w->map[y][x].type] : 0xFFFF; }

void message(Sim *s, const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt);
    vsnprintf(s->w->msg, sizeof s->w->msg, T(fmt), ap);
    va_end(ap);
    s->w->msg_new = 1;
}

/* ------------------------------------------------------------------ objets */

int obj_tx(const Obj *o) { return o->x >> 8; }
int obj_ty(const Obj *o) { return o->y >> 8; }

int obj_new(Sim *s, int cls)
{
    for (int i = 1; i < MAX_OBJ; i++) {   /* l'objet 0 sert de « aucun », comme dans MAIN.EXE */
        Obj *o = &s->w->o[i];
        if (o->cls != CL_FREE) continue;
        memset(o, 0, sizeof *o);
        o->cls = (uint8_t)cls; o->tile = -1; o->speed = 16;
        return i;
    }
    return 0;
}

void obj_unplace(Sim *s, int i)
{
    Obj *o = &s->w->o[i];
    if (o->tile < 0) return;
    Tile *t = &s->w->map[o->tile >> 6][o->tile & 63];
    int16_t *p = &t->occ;
    while (*p && *p != i) p = &s->w->o[*p].tnext;
    if (*p == i) *p = o->tnext;
    o->tnext = 0; o->tile = -1;
}

/* Rattache l'objet à la liste de sa case, EN TÊTE comme 0x185C1 (lien de la case = nouvel objet, +2 = l'ancienne
   tête) : l'ordre compte (premier visiteur diverti par un artiste, contagion de l'humeur, premier servi). Le remake
   ajoutait en queue ; relevé DOS du parc de démo (visiteurs du bus divertis à l'entrée) */
void obj_place(Sim *s, int i)
{
    Obj *o = &s->w->o[i];
    int tx = obj_tx(o), ty = obj_ty(o);
    if (!in_map(tx, ty)) { obj_unplace(s, i); return; }
    int t = ty * 64 + tx;
    if (o->tile == t) return;
    obj_unplace(s, i);
    int16_t *p = &s->w->map[ty][tx].occ;
    o->tnext = *p; *p = (int16_t)i; o->tile = (int16_t)t;
}

void obj_free(Sim *s, int i)
{
    if (i <= 0) return;
    obj_unplace(s, i);
    memset(&s->w->o[i], 0, sizeof s->w->o[i]);
}

void obj_center(Sim *s, int i, int tx, int ty)
{
    Obj *o = &s->w->o[i];
    o->x = tx * 256 + 128; o->y = ty * 256 + 128;
    obj_place(s, i);
}

void obj_move(Sim *s, int i)
{
    Obj *o = &s->w->o[i];
    o->x += DX[o->dir & 3] * o->speed; o->y += DY[o->dir & 3] * o->speed;
    obj_place(s, i);
}

void obj_set_anim(Sim *s, Obj *o, int anim)
{
    o->anim = (int16_t)anim; o->frame = (int16_t)anim_first(s->anim, anim); o->ftick = 0;
}

/* Drapeau de frame MFRA (octet +5, bit 0) = fin d'animation */
int frame_is_last(Sim *s, int f)
{
    return f >= 0 && f < s->anim->nfra && (s->anim->fra[f].flags & 0x100);
}

int anim_step(Sim *s, Obj *o, int every)
{
    if (every > 1 && ++o->ftick < every) return 0;
    o->ftick = 0;
    /* comme le jeu (0x638EF, 0x25339…) : on avance d'une image, l'animation est finie quand on retombe sur
       l'image marquée +5 & 1 (la première du cycle). Avant, on testait l'image quittée : une animation qu'on
       venait de poser (donc sur sa 1re image) se terminait dès le premier pas, sans se jouer. */
    o->frame = (int16_t)anim_next(s->anim, o->frame);
    return frame_is_last(s, o->frame);
}

int count_on_tile(Sim *s, int x, int y, int cls, int state)
{
    if (!in_map(x, y)) return 0;
    int n = 0;
    for (int k = s->w->map[y][x].occ; k; k = s->w->o[k].tnext)
        if (s->w->o[k].cls == cls && (state < 0 || s->w->o[k].state == state)) n++;
    return n;
}

int dir_to(int fx, int fy, int tx, int ty)
{
    int dx = tx - fx, dy = ty - fy;
    if (abs(dx) > abs(dy)) return dx > 0 ? 1 : 3;
    return dy > 0 ? 2 : 0;
}

/* ---------------------------------------------------- livre de comptes 0x78943 */

void day_month_year(const Sim *s, int *day, int *month, int *year)
{
    int c = s->w->clock, m = (c % YEAR) / MONTH, per = s->r->days[m] ? s->r->days[m] : 32;
    if (day) *day = (c % MONTH) / per + 1;
    if (month) *month = m;
    if (year) *year = c / YEAR + 1;
}

void ledger(Sim *s, int cat, int32_t amount)
{
    Park *p = &s->w->park;
    int day, month; day_month_year(s, &day, &month, NULL);
    LedgerLine *last = p->nledger ? &p->ledger[p->nledger - 1] : NULL;
    if (last && last->cat == cat && last->day == day && last->month == month) last->amount += amount;
    else {
        /* 0x78943 : plein (49 lignes), l'original décale puis écrit une ligne de trop après le tableau ; corrigé :
           la plus ancienne sort et passe dans le solde de départ */
        if (p->nledger >= LEDGER_LINES) { p->led_open += p->ledger[0].amount; memmove(p->ledger, p->ledger + 1, sizeof p->ledger[0] * (LEDGER_LINES - 1)); p->nledger--; }
        LedgerLine *l = &p->ledger[p->nledger++];
        l->cat = (uint8_t)cat; l->day = (uint8_t)day; l->month = (uint8_t)month; l->amount = amount;
    }
    if (cat == 4 || cat == 5) { p->m_income += amount; return; }   /* pour mémoire : déjà encaissé */
    p->money += amount;
    if (cat == 6 || cat == 13) { p->m_wages -= amount; p->m_expense -= amount; return; }
    if (amount > 0) p->m_income += amount; else p->m_expense -= amount;
}

/* ------------------------------------------- recherche de chemin 0x349EB */

static int passable(Sim *s, int x, int y, int mask)
{
    if (!in_map(x, y)) return 0;
    int p = s->r->props[s->w->map[y][x].type];
    return !(p & mask) || (p & TP_PATH);
}

static int pf_free(Sim *s, int x, int y, int mask)
{
    if (mask == MASK_PATHS) return in_map(x, y) && (s->r->props[s->w->map[y][x].type] & 0x1A) != 0;   /* 0x63E5D */
    return passable(s, x, y, mask);
}
static int pf_inmask(Sim *s, int x, int y, int mask)   /* (propriétés & masque) ≠ 0 (hors carte : oui) */
{
    if (!in_map(x, y)) return 1;
    return (s->r->props[s->w->map[y][x].type] & mask) != 0;
}

/* 0x349EB, transcrit pas à pas. +0x56/+0x57 = cible (gx, gy) ; +5 bits 0x10 / 0x20 = on longe un obstacle
   (detour 1 / 2) ; +0x71 = case de sortie du contournement (dx, dy). Renvoie 0-3 (sens), 4 (arrivé),
   -1 (enfermé), -2 (cible inaccessible). « Libre » = hors du masque, ou allée (propriété 2). */
int pathfind(Sim *s, int i, int limit, int mask)
{
    Obj *o = &s->w->o[i];
    int x = obj_tx(o), y = obj_ty(o), gx = o->gx, gy = o->gy;
    if (x == gx && y == gy) { o->detour = 0; return 4; }
    int d = 0, first = 1, steps = 0, guard = 0;
    int ax, ay;
    if (!o->detour) goto greedy;
    if (o->dx == x && o->dy == y) { o->detour = 0; goto greedy; }
    d = (o->dir + (o->detour == 1 ? -1 : 1)) & 3;
    first = 0;
wall:
    if (++guard > 16) return d;                 /* garde-fou du remake (boucle contournement ↔ ligne droite) */
    {
        int cnt = 4;
        while (cnt) {
            if (pf_free(s, x + DX[d], y + DY[d], mask)) break;
            cnt--;
            d = (d + (o->detour == 1 ? 1 : -1)) & 3;
        }
        if (!cnt) { o->detour = 0; return -1; }
        if (cnt != 4 || first || mask == MASK_PATHS) return d;   /* 0x63E5D longe le bord jusqu'à la case de sortie */
        int d2 = (d + (o->detour == 1 ? -1 : 1)) & 3;
        if (pf_inmask(s, x + DX[d] + DX[d2], y + DY[d] + DY[d2], mask)) return d;
        o->detour = 0;                          /* l'obstacle est contourné : on reprend la ligne droite */
    }
greedy:
    {
        int ddx = x - gx, ddy = y - gy;
        if (abs(ddy) < abs(ddx)) d = ddx < 1 ? 1 : 3;
        else if (ddy) d = ddy < 1 ? 2 : 0;
        if (pf_free(s, x + DX[d], y + DY[d], mask)) return d;
        if (!ddx && !ddy) return -2;
        int tx = x + DX[d], ty = y + DY[d];
        for (;;) {                              /* on prolonge la droite jusqu'à une case libre */
            ddx = tx - gx; ddy = ty - gy;
            if (abs(ddy) < abs(ddx)) { int k = ddx < 1 ? 1 : 3; tx += DX[k]; ty += DY[k]; }
            else if (ddy) { int k = ddy < 1 ? 2 : 0; tx += DX[k]; ty += DY[k]; }
            if (++steps > 0x96) return -1;
            if (pf_free(s, tx, ty, mask)) {
                /* deux palpeurs partent de la case, l'un main gauche, l'autre main droite */
                int bx = x, by = y, da = (d + 1) & 3, db = (d - 1) & 3, fa = 0, fb = 0;
                ax = x; ay = y;
                for (int k = 0;; k++) {
                    if (k >= limit) return -2;
                    da = (da - 1) & 3; db = (db + 1) & 3;
                    for (int c = 4; c; c--) {
                        if (!pf_free(s, ax + DX[da], ay + DY[da], mask)) da = (da + 1) & 3;
                        if (!pf_free(s, bx + DX[db], by + DY[db], mask)) db = (db - 1) & 3;
                    }
                    if (k == 0) { fa = da; fb = db; }
                    ax += DX[da]; ay += DY[da]; bx += DX[db]; by += DY[db];
                    if (ax == tx && ay == ty) { d = fa; o->detour = 1; o->dx = (int16_t)ax; o->dy = (int16_t)ay; goto wall; }
                    if (bx == tx && by == ty) { d = fb; o->detour = 2; o->dx = (int16_t)bx; o->dy = (int16_t)by; goto wall; }
                    if ((ax == x && ay == y && da == fa) || (bx == x && by == y && db == fb)) break;
                }
                if (!ddx && !ddy) return -2;
            } else if (!ddx && !ddy) return -2;
        }
    }
}

/* ---------------------------------------------------------- nouveau parc */


/* 0x18BC0 : abords du parc pour une entrée en x (paramètre 0x1000 + x). Table 0xB4CCA : 0x55 = allée
   posée (0x28943) ; 0x88 = arrêt de bus (+0x2CA) ; autre type non nul posé tel quel ; toutes ces
   cases sont interdites (drapeau 8). Objets : 319 et 544 (barrières, classe 0x14 état 6), 543 (guichet,
   classe 0x14). Puis : rangée 0 et rangée 56 (sauf x 30-34) en mur 0xCB, rangée 55 interdite sauf
   x 31-33, colonnes 0 et 63 en mur 0xCC (y 1-55), coins 200/0xC9/199/0xCA, trottoir 0xED (y 60),
   marquage 0xEE toutes les 6 à 11 cases sinon 0xEF (y 61), route 0xF1 (y 62-63). */
static void park_layout(Sim *s, int ex)
{
    World *w = s->w;
    const Rules *r = s->r;
    int base = 0x1000 + ex;
    for (int k = 0; k < r->nent; k++) {
        int pos = base + r->ent_off[k], x = pos % 64, y = pos / 64;
        if (!in_map(x, y)) continue;
        Tile *t = &w->map[y][x];
        if (r->ent_tile[k] == 0x55) {
            t->type = 1; t->flags = 0; t->decor = 0;
            place_path(s, x, y);
            t->flags |= TF_FORBID;
        } else if (r->ent_tile[k] != 0) {
            if (r->ent_tile[k] == 0x88) { w->stop_x = (int16_t)x; w->stop_y = (int16_t)y; }
            t->type = (uint8_t)r->ent_tile[k]; t->decor = 0;
            t->flags |= TF_FORBID;
        }
        if (r->ent_obj[k]) {
            int g = obj_new(s, CL_GATE);
            if (!g) continue;
            Obj *o = &w->o[g];
            o->ax = (int16_t)x; o->ay = (int16_t)y; o->x = x * 256 + 0x80; o->y = y * 256 + 0x80;
            o->frame = r->ent_obj[k];                          /* +0x0A : n° d'animation */
            o->state = (r->ent_obj[k] == 0x13F || r->ent_obj[k] == 0x220) ? 6 : 0;
            obj_place(s, g);
        }
    }
    int mk = 1;
    for (int x = 0; x < 64; x++) {
        Tile *t0 = &w->map[0][x], *t56 = &w->map[56][x];
        if (t0->type < 4 && !t0->bld) { t0->type = 0xCB; t0->flags |= TF_FORBID; t0->decor = 0; }
        if ((x < 30 || x > 34) && t56->type < 4) { t56->type = 0xCB; t56->flags |= TF_FORBID; t56->decor = 0; }
        if (x < 31 || x > 33) w->map[55][x].flags |= TF_FORBID;
        int was = mk--;
        if (was == 0) mk = rnd(s, 0x8000) % 6 + 6;
        if (w->map[63][x].type < 4) w->map[63][x].type = 0xF1;
        if (w->map[62][x].type < 4) w->map[62][x].type = 0xF1;
        w->map[61][x].type = mk == 0 ? 0xEE : 0xEF;
        if (w->map[60][x].type < 4) w->map[60][x].type = 0xED;
        for (int y = 60; y < 64; y++) { w->map[y][x].flags |= TF_FORBID; w->map[y][x].decor = 0; }
    }
    w->map[58][32].flags |= TF_FORBID;                     /* 0x3A83 */
    for (int y = 1; y < 0x38; y++) {
        if (w->map[y][0].type < 4) { w->map[y][0].type = 0xCC; w->map[y][0].flags |= TF_FORBID; w->map[y][0].decor = 0; }
        if (w->map[y][63].type < 4) { w->map[y][63].type = 0xCC; w->map[y][63].flags |= TF_FORBID; w->map[y][63].decor = 0; }
    }
    w->map[0][0].type = 200; w->map[0][63].type = 0xC9; w->map[56][0].type = 199; w->map[56][63].type = 0xCA;
    /* 0x18F88..0x19302 : sous le mur (rangée 56, drapeau 8), les rangées 57 à 59 restent constructibles comme dans
       l'original (seule la case (32, 58) est interdite, 0x3A83) ; on dégage seulement le décor devant l'entrée */
    for (int y = 57; y < 60; y++) for (int x = 0; x < 64; x++) if (abs(x - ex) < 3) w->map[y][x].decor = 0;
    /* on paie en se tournant vers une case barrière (type 5, propriété 0x80) depuis une voie (0x22E22) ;
       on repart vers l'arrêt de bus (+0x2CA) */
    w->wall_y = 58; w->gate_x = (int16_t)(ex - 1); w->gate_y = 56;
    w->meet_x = (int16_t)ex; w->meet_y = 59;
    w->exit_x = w->stop_x; w->exit_y = w->stop_y;
}

void world_new(Sim *s, int seed, int difficulty, int mode)
{
    World *w = s->w;
    const Rules *r = s->r;
    uint32_t keep = w->rng;
    memset(w, 0, sizeof *w);
    w->rng = seed == -1 ? keep : (uint32_t)seed;   /* −1 : le hasard continue (le jeu ne le réinitialise qu'au lancement) */
    for (int y = 0; y < MAP_H; y++)
        for (int x = 0; x < MAP_W; x++) {
            Tile *t = &w->map[y][x];
            t->type = 0;     /* 0x1A0E0 : la carte est mise à zéro = herbe haute (type 0) */
        }
    /* Abords du parc : 0x18BC0, voir park_layout() plus bas (objets du portail compris) */
    w->wall_y = 58; w->stop_x = 32; w->stop_y = 60;
    for (int y = 0; y < MAP_H; y++) for (int x = 0; x < MAP_W; x++) if (abs(x - 32) < 9 && y > w->wall_y - 9) w->map[y][x].decor = 0;
    w->park = (Park){ 0 };
    Park *p = &w->park;
    p->difficulty = (int16_t)difficulty; p->mode = (int16_t)mode;
    for (int t = 0; t < s->r->nstaff && t < MAX_STAFF_TYPES; t++) p->wage[t] = (int16_t)s->r->staff[t].salary;
    p->wage_idx = 100; p->supply_idx = 100;            /* P+0xCA, P+0xE5 (0x6E7E6) */
    p->econ_idx = 7;                                   /* 0xD668C (0x1A2CA) */
    p->country = 0;
    p->money = p->prev_money = r->start_money[difficulty < 0 || difficulty > 2 ? 1 : difficulty];   /* 0xB7F7C[0xD66F5] */
    if (mode == 2) p->loan = p->money / 2 - (p->money / 2) % 50000;   /* Business, premier parc */
    p->entry_price = 50; p->happy_hi = 200; p->happy_lo = -100;     /* 0x1A2CA */
    p->open = 0;                  /* le joueur ouvre le parc en cliquant sur l'entrée */
    p->bus_level = 0; p->bus_cap = r->bus_cap[0];
    /* 0x6E7E6 (création du parc du joueur) : +4 = (2 − d)·40 + 100, +6 = (2 − d)·15 + 25, +0xA = 16, +0xB = 128,
       +0xD = 10, d = 0xD66F5 (niveau de départ) ; ce qui dépend des visiteurs (d2 = 0xD66F2) est posé par
       world_setup (par défaut : d2 = d) */
    {
        int d = difficulty < 0 || difficulty > 2 ? 1 : difficulty;
        p->size_s = (int16_t)((2 - d) * 40 + 100); p->tolerance = (int16_t)((2 - d) * 15 + 25);
        p->hunger = 16; p->dirtiness = 128; p->contagion = 10;
    }
    world_setup(s, difficulty < 0 || difficulty > 2 ? 1 : difficulty, -1);
    p->up_level = 0;
    p->shares_total = 10; p->shares_avail = 10; p->share_price = p->share_prev = 10000;
    p->warehouse_level = 0; p->warehouse_cap = r->ware_cap[0];
    for (int i = 0; i < NSTOCK; i++) { p->stock[i].qty = r->stock_init[i]; p->stock[i].cost = r->stock_cost[i]; }
    p->res_total = 1;
    p->res_cost[0] = 500000; p->res_cost[3] = 350000; p->res_cost[5] = 204800;
    for (int i = 0; i < r->nride; i++) p->res_cost[1] += r->ride[i].research * 512;
    for (int i = 0; i < r->nshop; i++) p->res_cost[2] += r->shop[i].research * 512;
    for (int i = 0; i < r->ndecor; i++) p->res_cost[4] += r->decor[i].research * 128;
    for (int i = 0; i < r->nride; i++) {
        w->r_excite[i] = (int16_t)r->ride[i].excite; w->r_seats[i] = (int16_t)r->ride[i].seats;
        w->r_dur[i] = (int16_t)r->ride[i].dur; w->r_rel[i] = (int16_t)r->ride[i].rel;
        w->r_cost[i] = r->ride[i].cost; w->r_avail[i] = (uint8_t)r->ride[i].avail;
    }
    for (int i = 0; i < r->nshop; i++) {
        w->s_price[i] = (int16_t)r->shop[i].price; w->s_value[i] = (int16_t)r->shop[i].value;
        w->s_seas[i] = (int16_t)r->shop[i].seas; w->s_chance[i] = (int16_t)r->shop[i].chance;
        w->s_avail[i] = (uint8_t)r->shop[i].avail;
    }
    for (int i = 0; i < r->ndecor; i++) w->d_avail[i] = (uint8_t)r->decor[i].avail;
    for (int i = 0; i < r->nstaff; i++) w->st_level[i] = 16;   /* vitesse +0x31 du type */

    park_layout(s, 32);       /* 0x18BC0(0x1020) */
    p->money = p->prev_money;     /* la pose de départ est gratuite */
    for (int i = 0; i < 7; i++) for (int k = 0; k < 3; k++) for (int m = 0; m < 12; m++) p->hist[i][k][m] = 0;
    memset(p->ghist, 0, sizeof p->ghist);
    p->nledger = 0; p->led_open = p->money; p->m_expense = p->m_income = 0;
    /* le bus est absent : il partira au premier tick */
    w->bus = (int16_t)obj_new(s, CL_BUS);
    w->o[w->bus].state = BUS_ABSENT;
    w->clock = 1; w->ticks = 1;
    w->camx = (int16_t)(w->stop_x * 24 + w->wall_y * 8 - 160); w->camy = (int16_t)(w->wall_y * 16 - 120);
}

/* ------------------------------------------------------------- boucle de jeu */

/* 0x6128F : le bus repart de (63, 61) vers l'ouest */
static void bus_spawn(Sim *s)
{
    World *w = s->w;
    int n = econ_bus_passengers(s, 1);
    Obj *b = &w->o[w->bus];
    int keep = w->bus;
    memset(b, 0, sizeof *b);
    b->cls = CL_BUS; b->tile = -1; b->state = BUS_DRIVE; b->dir = 3; b->speed = 16; b->steps = 256 / 16;
    obj_center(s, keep, 63, 61);
    for (int k = 0; k < n; k++) {
        int p = peep_create(s, 63, 61);
        if (!p) break;
        w->o[p].state = P_BUS;
        obj_unplace(s, p);
        w->o[p].next = b->next; b->next = (int16_t)p;
    }
}

static void bus_tick(Sim *s)
{
    World *w = s->w;
    int i = w->bus;
    Obj *b = &w->o[i];
    switch (b->state) {
    case BUS_ABSENT:                                         /* nouvelle partie : le premier bus */
        bus_spawn(s);
        break;
    case BUS_DRIVE:
        obj_move(s, i);
        if (--b->steps > 0) break;
        b->steps = 256 / b->speed;
        {
            int x = obj_tx(b), y = obj_ty(b);
            if (x <= 0 || y <= 0 || x >= 63 || y >= 63) {      /* bord de carte : les partants disparaissent */
                for (int p = b->follower; p; ) { int nx = w->o[p].next; obj_free(s, p); p = nx; }
                for (int p = b->next; p; ) { int nx = w->o[p].next; obj_free(s, p); p = nx; }
                b->follower = b->next = 0;
                obj_unplace(s, i);
                b->state = BUS_ABSENT;
                /* 0x283A6 suit le passage des objets dans la même image (0x11E93) : le bus repart du bord est au même
                   top, pas au suivant (relevé G0 → G1 de la comparaison DOS : 1 top de retard par tour) */
                bus_spawn(s);
                break;
            }
            /* 0x613CA : arrêt 0x88 sur l'une des 4 voisines (l'arrêt est en rangée 60, le bus roule en rangée 61) */
            for (int k = 1; k <= 1; k++) for (int d = 0; d < 4; d++)
                if (b->state == BUS_DRIVE && !(b->flags & 1) && in_map(x + DX[d] * k, y + DY[d] * k) && w->map[y + DY[d] * k][x + DX[d] * k].type == T_BUSSTOP) {
                    b->gx = (int16_t)(x + DX[d] * k); b->gy = (int16_t)(y + DY[d] * k); b->bdir = (int16_t)d;
                    b->saved = b->state; b->state = BUS_UNLOAD; b->timer = 2;
                    break;
                }
        }
        break;
    case BUS_UNLOAD:                                         /* 0x6160D : un passager toutes les 4 ticks */
        if (--b->timer > 0) break;
        b->timer = 4;
        if (b->next) {
            int p = b->next; Obj *o = &w->o[p];
            b->next = o->next; o->next = 0;
            obj_center(s, p, b->gx, b->gy);
            o->dir = rnd(s, 2) ? 1 : 3;
            o->state = P_ARRIVE; o->steps = (int16_t)(256 / o->speed);
            peep_set_walk_anim(s, o);
        } else { b->state = BUS_WAIT; b->timer = 100; }
        break;
    case BUS_WAIT:
        if (--b->timer <= 0) { b->state = b->saved; b->steps = 1; b->flags |= 1; }   /* arrêt servi : il repart */
        break;
    }
}

/* 0x12B1F (fin) : à chaque tick, une case au hasard (hasard % 0x1000). Si c'est une allée, une file
   ou un rail (propriétés & 0x4A) : la première voisine en herbe (type < 4) sans objet devient la
   bordure 0xB7E12[y % 5] (108) ; si aucune, la première voisine sans propriété ni objet de type 108
   ou 109 gagne 1 (la bordure fleurie pousse jusqu'à 110). Aucune repousse de l'herbe tondue n'a été
   trouvée dans le code. */
static void grow_grass(Sim *s)
{
    int pos = rnd(s, 0x8000) % 0x1000, x = pos % 64, y = pos / 64;
    if (!(s->r->props[s->w->map[y][x].type] & 0x4A)) return;
    for (int d = 0; d < 4; d++) {
        int nx = x + DX[d], ny = y + DY[d];
        if (!in_map(nx, ny)) continue;
        Tile *t = &s->w->map[ny][nx];
        if (t->type < 4 && !t->occ && !t->bld) { t->type = s->r->border[ny % 5]; t->decor = 0; return; }
    }
    for (int d = 0; d < 4; d++) {
        int nx = x + DX[d], ny = y + DY[d];
        if (!in_map(nx, ny)) continue;
        Tile *t = &s->w->map[ny][nx];
        if (s->r->props[t->type] == 0 && !t->occ && !t->bld && (t->type == 108 || t->type == 109)) { t->type++; return; }
    }
}

void world_tick(Sim *s)
{
    World *w = s->w;
    w->clock++;
    w->ticks++;
    econ_stock_tick(s);
    rivals_tick(s);                      /* 0x12B1F : 0x6EE22 puis 0x49B5B */
    if (w->park.fw == 1) ledger(s, 0x18, -5);   /* 0x12BA0 : feux d'artifice, 5 par top (catégorie 24) */
    if (w->clock % 64 == 0 && w->clock > 24000) { intruders_spawn(s); negot_check(s); weather_tick(s); }
    if (w->clock % 64 == 32) mech_sanity(s);
    advisor_tick(s);                     /* 0x5CBDB : appelé à chaque image de jeu (0x11E93 / 0x14225) */
    if (w->clock % MONTH == 0) econ_month(s);
    if (w->clock % YEAR == 0) econ_year(s);
    grow_grass(s);
    peep_epilogue_reset(s);
    for (int i = 1; i < MAX_OBJ; i++) {
        switch (w->o[i].cls) {
        case CL_PEEP: peep_tick(s, i); break;
        case CL_RIDE: ride_tick(s, i); break;
        case CL_CAR: car_tick(s, i); break;
        case CL_TOILET:                                  /* 0x1C22A : objets 0x18 animés toutes les 16 ticks (fontaine) */
            if (w->o[i].state == 4 && (w->clock & 15) == 0) w->o[i].frame = (int16_t)anim_next(s->anim, w->o[i].frame);
            break;
        case CL_SHOP: shop_tick(s, i); break;
        case CL_STAFF: staff_tick(s, i); break;
        case CL_INTRUDER: intruder_tick(s, i); break;
        case CL_FX: if (anim_step(s, &w->o[i], 3)) obj_free(s, i); break;
        case CL_BARRIER: w->o[i].frame = (int16_t)anim_next(s->anim, w->o[i].frame); break;   /* 0x1F8F8 : image suivante à chaque dessin */
        default: break;
        }
    }
    bus_tick(s);
}

void world_setup(Sim *s, int visitors, int country)
{
    Park *p = &s->w->park;
    const Rules *r = s->r;
    int d2 = visitors < 0 || visitors > 2 ? 1 : visitors;
    p->visitors = (int16_t)d2;
    p->happy_hi = (int16_t)(d2 * 50 + 200);          /* 0x6E7E6 : seuils « content » / « mécontent » (+0 / +2) */
    p->happy_lo = (int16_t)(d2 * 50 - 200);
    p->factor = (int16_t)((2 - d2) * 20 + 104);       /* +8 */
    if (country >= 0 && country < r->ncountry) {      /* 0x32186 : le terrain est payé sur l'argent de départ */
        long price = (long)r->country[country].land * 100000;
        p->country = (int16_t)country;
        p->money -= (int32_t)price; p->prev_money = p->money;
    }
    rivals_init(s, p->rivals, p->rival_force);         /* 0x19EEE / 0x6E7E6 : fiches des 25 joueurs */
    s->w->econ_init = 0; econ_world_init(s);
}
