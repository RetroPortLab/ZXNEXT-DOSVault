/* Pose et démolition : allées, files, attractions (entrée et sortie posées par le joueur),
   boutiques, toilettes, petit décor, personnel.
   Règles : re/findings/carte.md §3-7, attractions.md §1, boutiques.md §6, personnel.md §9. */
#include "sim.h"
#include <stdlib.h>
#include <string.h>

#define W (s->w)
#define P (&s->w->park)

/* Case libre pour construire : sol nu (propriétés nulles), hors zone interdite, rien de bâti */
static int free_tile(Sim *s, int x, int y)
{
    Tile *t = tile_at(s, x, y);
    return t && s->r->props[t->type] == 0 && !(t->flags & TF_FORBID) && !t->bld && t->type != T_PARKEXIT && t->type != T_BUSSTOP;
}

static void clear_tile(Sim *s, int x, int y, int type)
{
    Tile *t = tile_at(s, x, y);
    if (!t) return;
    if (t->flags & TF_SIGN) { int sg = sign_at(s, x, y); if (sg) obj_free(s, sg); }
    t->type = (uint8_t)type; t->decor = 0; t->dmodel = 0; t->bld = 0; t->flags &= (uint8_t)~(TF_DIRT | TF_SIGN | TF_ONEWAY);
}

/* Une porte (entrée ou sortie) sur (x,y) est-elle tournée vers (tx,ty) ? */
static int door_faces(Sim *s, int x, int y, int tx, int ty)
{
    Tile *t = tile_at(s, x, y);
    if (!t || !t->bld || W->o[t->bld].cls != CL_DOOR) return 0;
    int d = W->o[t->bld].dir;
    return x + DX[d] == tx && y + DY[d] == ty;
}

/* ------------------------------------------------------------- allées */

/* Recalcule la forme d'une case d'allée d'après ses 8 voisins (table 0xB4D5A) */
void refresh_path(Sim *s, int x, int y)
{
    Tile *t = tile_at(s, x, y);
    if (!t || !(s->r->props[t->type] & TP_PATH) || (s->r->props[t->type] & TP_RAIL)) return;   /* 0x28D5A : pas les ponts */
    static const int8_t NX[8] = { -1, 0, 1, -1, 1, -1, 0, 1 }, NY[8] = { -1, -1, -1, 0, 0, 1, 1, 1 };
    int mask = 0;
    for (int k = 0; k < 8; k++) {
        int nx = x + NX[k], ny = y + NY[k];
        if ((props_at(s, nx, ny) & TP_PATH) && in_map(nx, ny)) mask |= 1 << k;
        /* le guichet se raccorde à la file, pas à l'allée */
    }
    t->type = s->r->path_type[mask];
}

static void refresh_around(Sim *s, int x, int y)
{
    for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) refresh_path(s, x + dx, y + dy);
}

/* 0x28943 : aucun prélèvement trouvé pour les allées (le coût de 50 n'est qu'affiché) */
int place_path(Sim *s, int x, int y)
{
    Tile *t = tile_at(s, x, y);
    if (!t || t->bld || (t->flags & TF_FORBID)) return 0;
    int pr = s->r->props[t->type];
    if (pr & TP_PATH) return 0;
    if (t->type > 0x8A && t->type < 0x96 && (pr & TP_RAIL)) {   /* 0x28943 : rivière droite (0xB49C1 = 5 ou 10) → pont */
        int sh = s->r->shape[t->type], ex = sh < 18 ? s->r->qexits[sh] : 0;
        if (ex != 5 && ex != 10) return 0;
        t->type = (uint8_t)(ex == 5 ? 0x65 : 0x66);
        refresh_around(s, x, y);
        return 1;
    }
    if (pr != 0 && pr != 0x400) return 0;
    t->type = s->r->path_type[0]; t->decor = 0; t->dmodel = 0;
    refresh_around(s, x, y);
    return 1;
}


/* ------------------------------------------------- rivière et circuit auto */

static int rail_shape(Sim *s, int x, int y) { Tile *t = tile_at(s, x, y); return t ? s->r->shape[t->type] : 0; }

/* Raccorde la case voisine (sens d) : nouvelle forme = bout libre + bit tourné vers nous (0x29340) */
static void rail_link(Sim *s, int nx, int ny, int open, int d)
{
    Tile *n = tile_at(s, nx, ny);
    int sh = s->r->shape[n->type];
    n->type = (uint8_t)(n->type + s->r->tr_shape[(open | (1 << ((d + 2) & 3))) & 15] - sh);
}

/* 0x29340 : case de rivière (types 139-149 = 139 + forme) ; sur une allée ou une file droite, un pont */
int place_water(Sim *s, int x, int y)
{
    Tile *t = tile_at(s, x, y);
    if (!t || !in_map(x, y)) return 0;
    const Rules *R = s->r;
    int pr = R->props[t->type], ex = 0;
    if (!((pr == 0 || (pr & (TP_PATH | TP_QUEUE))) && pr != 0x42 && pr != 0x48 && !(t->flags & TF_FORBID))) return 0;
    if (pr == 0 && (t->bld || t->type == T_PARKEXIT || t->type == T_BUSSTOP)) return 0;
    if (pr & (TP_PATH | TP_QUEUE)) {
        ex = R->exits[R->shape[t->type] & 63];
        if (ex != 5 && ex != 10) return 0;            /* seulement une allée droite */
    }
    int mask = 0, n = 0;
    for (int d = 0; d < 4 && n < 2; d++) {
        int nx = x + DX[d], ny = y + DY[d];
        Tile *nt = tile_at(s, nx, ny);
        if (!nt) continue;
        int np = R->props[nt->type];
        if (!(np & TP_RAIL) || !(nt->type < 0xCD || t->type > 0xD7)) continue;
        if (!(np & (TP_PATH | TP_QUEUE)) || (pr & (TP_PATH | TP_QUEUE))) {
            int sh = rail_shape(s, nx, ny), open = sh < 24 ? R->tr_open[sh] : 0;
            if (!open && sh != 0) continue;
            n++; mask |= 1 << d;
            if (!(np & (TP_PATH | TP_QUEUE))) rail_link(s, nx, ny, open, d);
        } else { n++; mask |= 1 << d; }              /* pont voisin : compté, pas retouché */
    }
    int sh = R->shape[t->type];
    if (pr & TP_PATH) t->type = (uint8_t)(t->type + R->path_bridge[ex == 5 ? 17 : 16] - sh);
    else if (pr & TP_QUEUE) t->type = (uint8_t)(t->type + R->queue_bridge[ex == 5 ? 16 : 17] - sh);
    else { t->type = (uint8_t)(0x8B + R->tr_shape[mask]); t->decor = 0; t->dmodel = 0; }
    sfx(s, SFX_DIG);                                   /* 0x2D351 : 0x80FE0(0, 6) */
    return 1;
}

/* 0x29686 : piste du circuit auto (types 205-215), sur l'herbe seulement */
int place_kart(Sim *s, int x, int y)
{
    Tile *t = tile_at(s, x, y);
    if (!t || !in_map(x, y) || s->r->props[t->type] != 0 || (t->flags & TF_FORBID) || t->bld
        || t->type == T_PARKEXIT || t->type == T_BUSSTOP) return 0;
    int mask = 0, n = 0;
    for (int d = 0; d < 4 && n < 2; d++) {
        int nx = x + DX[d], ny = y + DY[d];
        Tile *nt = tile_at(s, nx, ny);
        if (!nt || !(s->r->props[nt->type] & TP_RAIL) || nt->type <= 0xCC) continue;
        int sh = rail_shape(s, nx, ny), open = sh < 24 ? s->r->tr_open[sh] : 0;
        if (!open && sh != 0) continue;
        n++; mask |= 1 << d;
        rail_link(s, nx, ny, open, d);
    }
    t->type = (uint8_t)(0xCD + s->r->tr_shape[mask]); t->decor = 0; t->dmodel = 0;
    sfx(s, SFX_TRACK);                                 /* 0x2D91E : piste du circuit auto → 0x80FE0(0, 9) */
    return 1;
}

/* 0x2C2EC : on retire une case de circuit ; ses deux voisins raccordés perdent ce raccord */
static void remove_rail(Sim *s, int x, int y)
{
    Tile *t = tile_at(s, x, y);
    const Rules *R = s->r;
    int sh = R->shape[t->type];
    for (int k = 0; k < 2; k++) {
        int bit = sh < 12 ? R->tr_conn[sh * 2 + k] : 0, d = bit == 1 ? 0 : bit == 2 ? 1 : bit == 4 ? 2 : bit == 8 ? 3 : -1;
        if (d < 0) continue;
        Tile *n = tile_at(s, x + DX[d], y + DY[d]);
        if (!n || !(R->props[n->type] & TP_RAIL)) continue;
        int ns = R->shape[n->type], opp = 1 << ((d + 2) & 3);
        n->type = (uint8_t)(n->type + R->tr_shape[(ns < 18 ? R->qexits[ns] : 0) & ~opp & 15]   /* 0xB49C1 lue pour toutes les formes, ponts 16/17 compris */ - ns);
    }
    t->type = 0;
}



/* ---------------------------------------------- équipements : haies / murs / barrières, lac */

/* 0x287D8 : case d'herbe libre ; raccords aux voisins de même famille (propriétés communes) ;
   type = base (+0x26) + 0xB8BA0[raccords], les voisins prennent le bit tourné vers nous (0xB4980) */
int place_fence(Sim *s, int model, int x, int y)
{
    const Rules *R = s->r;
    const DecorModel *d = &R->decor[model];
    Tile *t = tile_at(s, x, y);
    if (!t || !in_map(x, y) || R->props[t->type] != 0 || (t->flags & TF_FORBID) || t->occ || t->bld) return 0;
    int base = d->id, bp = R->props[base & 255], mask = 0;
    for (int k = 0; k < 4; k++) {
        Tile *n = tile_at(s, x + DX[k], y + DY[k]);
        if (!n || !(R->props[n->type] & bp) || (n->flags & TF_FORBID)) continue;
        mask |= 1 << k;
        int sh = R->shape[n->type];
        n->type = (uint8_t)(n->type + R->fence_shape[(R->fence_mask[sh & 15] | (1 << ((k + 2) & 3))) & 15] - sh);
    }
    clear_tile(s, x, y, (uint8_t)(base + R->fence_shape[mask]));
    /* gratuits : ni 0x287D8, ni la commande 2 qui l'appelle (0x1767C → 0x2CE0F), ni 0x47268 ne prélèvent ou ne
       vérifient l'argent (seuls arbres 0x40DA6 et lacs 0x412E0 sont payés, catégorie 2) */
    return 1;
}

/* 0x2B955 : retrait ; les voisins de la famille perdent le raccord */
static void remove_fence(Sim *s, int x, int y)
{
    const Rules *R = s->r;
    for (int k = 0; k < 4; k++) {
        Tile *n = tile_at(s, x + DX[k], y + DY[k]);
        if (!n || !(R->props[n->type] & 1)) continue;
        int sh = R->shape[n->type];
        n->type = (uint8_t)(n->type + R->fence_shape[R->fence_mask[sh & 15] & ~(1 << ((k + 2) & 3)) & 15] - sh);
    }
    W->map[y][x].type = 0;
}

/* 0x412E0 : lac 3 × 3 (centre = 0xB8, bords selon 0xB8F44) ; remove = 1 pour le combler (type 0) */
int place_lake(Sim *s, int model, int x, int y, int remove)
{
    const Rules *R = s->r;
    int base = remove ? 0 : 0xB8, before = P->lakes;
    #define LAKEP(t) (R->props[(t)] & 0x800)
    if (!remove) {
        for (int k = 0; k < 9; k++) {
            Tile *t = tile_at(s, x + R->lake[k].dx, y + R->lake[k].dy);
            if (!t || !in_map(x + R->lake[k].dx, y + R->lake[k].dy) || t->occ || t->bld) return 0;
            if ((R->props[t->type] != 0 && !LAKEP(t->type)) || (t->flags & TF_FORBID)) return 0;
        }
        if (P->money - P->committed < R->decor[model].cost) return 0;
    }
    Tile *c = tile_at(s, x, y);
    if (!c) return 0;
    if ((R->props[c->type] == 0 || LAKEP(c->type)) && !(c->flags & TF_FORBID)) { c->type = (uint8_t)base; c->decor = 0; c->dmodel = 0; }
    for (int k = 0; k < 8; k++) {
        Tile *t = tile_at(s, x + R->lake[k].dx, y + R->lake[k].dy);
        if (!t || !(R->props[t->type] == 0 || LAKEP(t->type)) || (t->flags & TF_FORBID)) continue;
        Tile *a = tile_at(s, x + R->lake[k].ax, y + R->lake[k].ay), *b = tile_at(s, x + R->lake[k].bx, y + R->lake[k].by);
        int sa = a && LAKEP(a->type) ? R->shape[a->type] : 15, sb = b && LAKEP(b->type) ? R->shape[b->type] : 15;
        int sh = R->lake_sh[R->lake[k].sel ? 1 : 0][((sa & R->lake[k].ma) | (sb & R->lake[k].mb)) & 15];
        int was = LAKEP(t->type) != 0;
        if (sh == 15) { if (remove && was) P->lakes--; t->type = 0; }
        else {
            if (!remove && !was) P->lakes++;
            t->type = (uint8_t)(0xB8 + sh);                   /* (forme − 0x48 au comblement : même valeur) */
            t->decor = 0; t->dmodel = 0;
        }
    }
    #undef LAKEP
    if (P->lakes > before) ledger(s, 2, -R->decor[model].cost);   /* 0x78943(2, −prix du lac) */
    return 1;
}

/* ------------------------------------------- voies (montagnes russes, train, monorail) */

/* attraction posée sur (x, y) : la case de station porte l'objet « entrée » (classe 6) qui y renvoie */
int station_at(Sim *s, int x, int y)
{
    Tile *t = tile_at(s, x, y);
    if (!t || !t->bld) return 0;
    Obj *o = &W->o[t->bld];
    if (o->cls == CL_DOOR && o->link > 0 && W->o[o->link].cls == CL_RIDE) return o->link;
    return o->cls == CL_RIDE ? t->bld : 0;
}

int track_at(Sim *s, int x, int y)
{
    Tile *t = tile_at(s, x, y);
    if (!t) return 0;
    for (int k = t->occ; k; k = W->o[k].tnext) if (W->o[k].cls == CL_TRACK) return k;
    return 0;
}

static void track_anim(Sim *s, Obj *o)
{
    o->shape2 = o->state;
    if (o->shape2 < 22) obj_set_anim(s, o, s->r->trk_base[o->type & 3] + o->shape2);
}

/* 0x29835 (pose) : raccord à ≤ 2 pièces du même type de voie ayant un bout libre, sinon à une station */
int place_track(Sim *s, int ri, int x, int y) { return place_track_ex(s, ri, x, y, 0); }

/* 0x29835(case, 1, modèle) depuis l'outil voie (10) : seul compte le type de voie du modèle (+0xB4) ; la pièce
   se raccorde à une voisine du même type qui a un bout libre, et appartient à la même attraction (+0x85) */
int place_track_model(Sim *s, int model, int x, int y)
{
    if (model < 0 || model >= MAX_RIDE_MODELS || !in_map(x, y)) return 0;
    int ttype = s->r->ride[model].track & 3;
    for (int d = 0; d < 4; d++) {
        int k = track_at(s, x + DX[d], y + DY[d]);
        if (!k || W->o[k].type != ttype) continue;
        int sh = W->o[k].state;
        if (!(sh < 24 && s->r->tr_open[sh]) && sh != 0) continue;
        int ri = W->o[k].link;
        if (ri > 0 && W->o[ri].cls == CL_RIDE) return place_track_ex(s, ri, x, y, 0);
    }
    return 0;
}

int place_track_ex(Sim *s, int ri, int x, int y, int fixed)
{
    Tile *t = tile_at(s, x, y);
    if (!t || !in_map(x, y) || ri <= 0 || W->o[ri].cls != CL_RIDE) return 0;
    const Rules *R = s->r;
    int ttype = R->ride[W->o[ri].model].track & 3, pr = R->props[t->type];
    if (track_at(s, x, y) || (t->flags & TF_FORBID) || pr == TP_RAIL || pr == TP_RIDE || pr == TP_SHOP) return 0;
    int mask = 0, n = 0, link = 0, height = 0;
    for (int d = 0; d < 4 && n < 2; d++) {
        int k = track_at(s, x + DX[d], y + DY[d]);
        if (!k || W->o[k].type != ttype) continue;
        int sh = W->o[k].state;
        if (!(sh < 24 && R->tr_open[sh]) && sh != 0) continue;
        n++; mask |= 1 << d; link = W->o[k].link;
    }
    if (!mask) {                                       /* première pièce : à côté d'une station, seulement en mode 5 (& 4 : pose de la station) */
        if (!fixed) return 0;
        for (int d = 0; d < 4 && !link; d++) {
            int st = station_at(s, x + DX[d], y + DY[d]);
            if (st && R->ride[W->o[st].model].mode == 6) link = st;
        }
        if (!link) return 0;
    }
    int i = obj_new(s, CL_TRACK);
    if (!i) return 0;
    for (int d = 0; d < 4; d++) {                      /* les voisins raccordés pointent vers la nouvelle pièce */
        if (!(mask & (1 << d))) continue;
        Obj *nb = &W->o[track_at(s, x + DX[d], y + DY[d])];
        int sh = nb->state, open = sh < 24 ? R->tr_open[sh] : 0;
        nb->state = R->trk_shape[((1 << ((d + 2) & 3)) | open) & 15];
        track_anim(s, nb);
        height = nb->height;
    }
    Obj *o = &W->o[i];
    o->type = (int16_t)ttype; o->link = (int16_t)link; o->height = (int16_t)height;
    o->state = R->trk_shape[mask & 15];
    if (fixed) o->variant = 4;                         /* +5 |= mode & 0xFC : les 5 pièces de la station (mode 5) */
    o->x = x * 256 + 128; o->y = y * 256 + 128;        /* centre de la case (la sous-position est sans effet sur le dessin, 0x1F205) */
    obj_place(s, i);
    track_anim(s, o);
    if (pr == 0) t->type = 0x68;
    sfx(s, SFX_TRACK);                                 /* 0x2A2F1 : 0x80FE0(0, 9) */
    return i;
}


/* ------------------------------------------------ hauteurs de la voie (0x2A2F1) */

/* Ordre de visite des deux marcheurs (depuis la pièce de départ, dans les deux sens) */
static int track_seq(Sim *s, int start, int16_t *seq, int max)
{
    const Rules *R = s->r;
    static const uint8_t OPP[9] = { 0, 4, 8, 0, 1, 0, 0, 0, 2 };
    int px[2], py[2], b[2], n = 0, started = 0;
    px[0] = px[1] = W->o[start].x >> 8; py[0] = py[1] = W->o[start].y >> 8;
    int sh = W->o[start].state < 24 ? W->o[start].state : 0;
    b[0] = R->trk_in[sh * 2]; b[1] = R->trk_in[sh * 2 + 1];
    while (b[0] + b[1] && n < max)
        for (int k = 0; k < 2 && n < max; k++) {
            if (!b[k]) continue;
            int t = track_at(s, px[k], py[k]);
            if (!t) { b[k] = 0; continue; }
            if (px[0] == px[1] && py[0] == py[1] && started) return n;
            seq[n++] = (int16_t)t;
            b[k] = ~OPP[b[k] < 9 ? b[k] : 0] & (W->o[t].state < 24 ? R->trk_exits[W->o[t].state] : 0) & 15;
            int d = b[k] == 1 ? 0 : b[k] == 2 ? 1 : b[k] == 4 ? 2 : b[k] == 8 ? 3 : -1;
            if (d < 0) b[k] = 0; else { px[k] += DX[d]; py[k] += DY[d]; }
            started = 1;
        }
    return n;
}

static int nb_piece(Sim *s, const Obj *o, int d) { return track_at(s, (o->x >> 8) + DX[d], (o->y >> 8) + DY[d]); }

/* 0x2A2B1 : une pièce bloquée (+5 & 4) ne change pas de hauteur */
static int set_h(Obj *n, int h) { if (n->variant & 4 && n->height != h) return 1; n->height = (int16_t)h; return 0; }

/* voisin en ligne droite : écart ≤ 2 permis, sinon ramené à ±2 ; autre voisin : même hauteur */
static int fit_nb(Sim *s, Obj *o, int d, int straight_only)
{
    int k = nb_piece(s, o, d);
    if (!k) return 0;
    Obj *n = &W->o[k];
    if (!straight_only || n->state == 5 || n->state == 6) {
        int diff = n->height - o->height;
        if (diff >= -2 && diff <= 2) return 0;
        return set_h(n, o->height + (diff < 1 ? -2 : 2));
    }
    return set_h(n, o->height);
}
static int same_nb(Sim *s, Obj *o, int d) { int k = nb_piece(s, o, d); return k ? set_h(&W->o[k], o->height) : 0; }

static void slope_of(Sim *s, Obj *o)
{
    const Rules *R = s->r;
    int k = nb_piece(s, o, o->state == 5 ? 0 : 3);
    int diff = k ? W->o[k].height - o->height : 0;
    if (diff < -2) diff = -2;
    if (diff > 2) diff = 2;
    o->shape2 = o->state == 5 ? R->slope_ns[diff + 2] : R->slope_ew[diff + 2];
    if (o->shape2 >= 0 && o->shape2 < 22) obj_set_anim(s, o, R->trk_base[o->type & 3] + o->shape2);
}

int track_height(Sim *s, int x, int y, int delta)
{
    int start = track_at(s, x, y);
    if (!start) return 0;
    static int16_t seq[4096], save[4096];
    int n = track_seq(s, start, seq, 4096);
    for (int k = 0; k < n; k++) save[k] = W->o[seq[k]].height;
    Obj *st = &W->o[start];
    int h = st->height + delta;
    if (h > 14 || h < 0) return -1;
    st->height = (int16_t)h;
    int fail = 0;
    for (int k = 0; k < n && !fail; k++) {
        Obj *o = &W->o[seq[k]];
        switch (o->state) {                              /* N = 0, E = 1, S = 2, O = 3 */
        case 1: fail = same_nb(s, o, 0) || fit_nb(s, o, 1, 1); break;
        case 2: fail = fit_nb(s, o, 1, 1) || fit_nb(s, o, 2, 1); break;
        case 3: fail = same_nb(s, o, 3) || fit_nb(s, o, 2, 1); break;
        case 4: fail = same_nb(s, o, 3) || same_nb(s, o, 0); break;
        case 5: fail = fit_nb(s, o, 2, 1) || fit_nb(s, o, 0, 0); if (!fail) slope_of(s, o); break;
        case 6: fail = fit_nb(s, o, 1, 1) || fit_nb(s, o, 3, 0); if (!fail) slope_of(s, o); break;
        case 7: fail = same_nb(s, o, 3); break;
        case 8: fail = fit_nb(s, o, 1, 1); break;
        case 9: fail = fit_nb(s, o, 2, 1); break;
        case 10: fail = same_nb(s, o, 0); break;
        case 0x13: case 0x14: fail = fit_nb(s, o, 1, 1) || same_nb(s, o, 3); break;
        case 0x15: case 0x16: fail = fit_nb(s, o, 2, 1) || same_nb(s, o, 0); break;
        }
    }
    if (fail) {                                          /* on remet tout et on recalcule les pentes */
        for (int k = 0; k < n; k++) W->o[seq[k]].height = save[k];
        for (int k = 0; k < n; k++) { Obj *o = &W->o[seq[k]]; if (o->state == 5 || o->state == 6) slope_of(s, o); }
        return -2;
    }
    sfx(s, SFX_TRACK);
    return 1;
}


/* 0x29E03 : looping / plongeon (texte 0xAF ou 0x108) = 3 pièces droites E-O à la suite vers l'est ;
   sinon (tire-bouchon) 4 pièces droites N-S vers le nord. Même type de voie, même hauteur, pas bloquées.
   Pièce de tête : forme 0x13 / 0x15, animation +0x24, +0x90 = +0x26, +0x80 = +0xB2 ; les autres 0x14 / 0x16
   sans image. Prix du modèle (prélèvement 0). */
int place_loop(Sim *s, int model, int x, int y)
{
    const RideModel *m = &s->r->ride[model];
    Tile *t0 = tile_at(s, x, y);
    if (!t0 || (t0->flags & TF_FORBID)) return 0;
    int ew = m->lang == 0xAF || m->lang == 0x108, n = ew ? 3 : 4, h = -1, k[4];
    for (int i = 0; i < n; i++) {
        int px = x + (ew ? i : 0), py = y - (ew ? 0 : i);
        k[i] = track_at(s, px, py);
        if (!k[i]) return 0;
        Obj *o = &W->o[k[i]];
        if ((o->variant & 4) || o->type != (m->track & 3) || o->state != (ew ? 6 : 5)) return 0;
        if (h < 0) h = o->height;
        if (h != o->height) return 0;
    }
    if (P->money - W->r_cost[model] - P->committed < 0) return -2;
    for (int i = 0; i < n; i++) {
        Obj *o = &W->o[k[i]];
        if (i == 0) {
            o->state = ew ? 0x13 : 0x15;
            obj_set_anim(s, o, m->an_idle);
            o->lp_anim = (int16_t)m->an_run; o->lp_list = 0;
        } else { o->state = ew ? 0x14 : 0x16; o->frame = 0; }
        o->lp_frames = (int16_t)m->loop_frames;
        o->lp_head = (int16_t)k[0];
        o->shape2 = o->state;
    }
    W->o[k[0]].model = (int16_t)model;                  /* l'original retrouve le modèle par son texte (0x2C913) */
    W->r_count[model]++;
    P->build_spend[0] += W->r_cost[model];              /* 0x29E03 : J+0x37 += prix (le J+99[modèle] du joueur n'est pas repris) */
    ledger(s, 0, -W->r_cost[model]);
    return k[0];
}

/* 0x2C913 : on défait le looping (case interdite : rien). Pièces redevenues droites (E-O 6 / N-S 5, forme dessinée
   idem), compteur du modèle −1, J+0x37 −= prix, aucun remboursement. L'original retrouve la tête en reculant sur
   les pièces 0x14 (vers l'ouest) ou 0x16 (vers le sud) ; le remake la tient dans +lp_head. */
static int unloop(Sim *s, int i)
{
    if (W->map[obj_ty(&W->o[i])][obj_tx(&W->o[i])].flags & TF_FORBID) return 0;
    int hd = W->o[i].lp_head;
    int lm = hd ? W->o[hd].model : 0;
    if (lm > 0 && lm < MAX_RIDE_MODELS) {
        if (W->r_count[lm] > 0) W->r_count[lm]--;
        P->build_spend[0] -= W->r_cost[lm];
    }
    for (int k = 1; k < MAX_OBJ; k++) {
        Obj *q = &W->o[k];
        if (q->cls != CL_TRACK || q->lp_head != hd || q->state <= 0x12) continue;
        q->state = (q->state == 0x13 || q->state == 0x14) ? 6 : 5; q->lp_head = 0; q->lp_list = 0;
        track_anim(s, q);
    }
    return 1;
}
/* 0x2C6B8 : retrait d'une pièce (case interdite +3 & 8 : rien). Pièce de looping (forme > 10) → 0x2C913 seulement.
   Sinon, pour chacun de ses deux raccords : un voisin en looping est d'abord défait (0x2C913), puis il perd ce raccord
   (forme et forme dessinée) ; les hauteurs sont recalculées depuis chaque voisin (0x2A2F1(voisin, 0)), puis la pièce
   est effacée. */
int remove_track(Sim *s, int x, int y)
{
    int i = track_at(s, x, y);
    if (!i) return 0;
    if (W->map[y][x].flags & TF_FORBID) return 0;
    const Rules *R = s->r;
    int sh = W->o[i].state;
    if (sh > 10) return unloop(s, i);
    int nx[2], ny[2], nn = 0;
    for (int k = 0; k < 2; k++) {
        int bit = R->tr_conn[sh * 2 + k], d = bit == 1 ? 0 : bit == 2 ? 1 : bit == 4 ? 2 : bit == 8 ? 3 : -1;
        if (d < 0) continue;
        int j = track_at(s, x + DX[d], y + DY[d]);
        if (!j) continue;
        Obj *nb = &W->o[j];
        if (nb->state > 10) unloop(s, j);
        int ns = nb->state;
        nb->state = R->trk_shape[(ns < 24 ? R->trk_exits[ns] : 0) & ~(1 << ((d + 2) & 3)) & 15];
        track_anim(s, nb);
        nx[nn] = x + DX[d]; ny[nn] = y + DY[d]; nn++;
    }
    for (int k = 0; k < nn; k++) track_height(s, nx[k], ny[k], 0);
    obj_free(s, i);
    sfx(s, SFX_DIG);
    return 1;
}

/* ------------------------------------------------------------ files 0x28E5A */

static int queue_mask(Sim *s, int x, int y)
{
    Tile *t = tile_at(s, x, y);
    if (!t || !(s->r->props[t->type] & TP_QUEUE)) return 0;
    int sh = s->r->shape[t->type];
    return sh < 11 ? s->r->qexits[sh] : 0;
}

static void set_queue(Sim *s, int x, int y, int mask)
{
    Tile *t = tile_at(s, x, y);
    if (t) t->type = (uint8_t)(T_QUEUE + s->r->queue_shape[mask & 15]);
}

static void door_anim_for_queue(Sim *s, int door);

int place_queue(Sim *s, int x, int y)
{
    if (!free_tile(s, x, y)) return 0;
    /* 0x28E5A passe 0 : une entrée voisine (objet 6). Si son état (= mode du modèle, +0xB0) vaut
       4, 6 ou 0x1C (circuits), elle doit déjà regarder la case, sinon refus. Elle se raccorde si la
       case devant elle n'est pas une file, ou si cette file ne la relie pas ; une seule entrée. */
    int mask = 0, n = 0, door = 0, ddir = 0;
    for (int d = 0; d < 4; d++) {
        int nx = x + DX[d], ny = y + DY[d];
        Tile *t = tile_at(s, nx, ny);
        if (!t || !t->bld || W->o[t->bld].cls != CL_DOOR || W->o[t->bld].state != 0) continue;
        Obj *e = &W->o[t->bld];
        int mode = W->o[e->link].cls == CL_RIDE ? s->r->ride[W->o[e->link].model].mode : 2;
        if ((mode == 4 || mode == 6 || mode == 0x1C) && e->dir != ((d + 2) & 3)) return 0;
        int fx = nx + DX[e->dir], fy = ny + DY[e->dir];
        int linked = (props_at(s, fx, fy) & TP_QUEUE) && in_map(fx, fy) && (queue_mask(s, fx, fy) & (1 << ((e->dir + 2) & 3)));
        if (fx == x && fy == y) linked = 0;
        if (linked) continue;
        mask = 1 << d; n = 1; door = t->bld; ddir = (d + 2) & 3;
        break;
    }
    for (int d = 0; d < 4 && n < 2; d++) {          /* 2 : bouts de file voisins */
        int nx = x + DX[d], ny = y + DY[d];
        if (!(props_at(s, nx, ny) & TP_QUEUE) || !in_map(nx, ny)) continue;
        int nm = queue_mask(s, nx, ny), c = (nm & 1) + (nm >> 1 & 1) + (nm >> 2 & 1) + (nm >> 3 & 1);
        if (c >= 2) continue;
        set_queue(s, nx, ny, nm | 1 << ((d + 2) & 3));
        mask |= 1 << d; n++;
    }
    Tile *t = tile_at(s, x, y);
    t->decor = 0; t->dmodel = 0;
    set_queue(s, x, y, mask);
    /* fin de 0x28E5A : le guichet se tourne vers la case posée (MSTA +0xDA/+0xD4/+0x1AA/+0xD2) */
    if (door) { W->o[door].dir = (int16_t)ddir; door_anim_for_queue(s, door); }
    return 1;
}

static void remove_queue(Sim *s, int x, int y)
{
    clear_tile(s, x, y, 1);
    for (int d = 0; d < 4; d++) {
        int nx = x + DX[d], ny = y + DY[d];
        if (!(props_at(s, nx, ny) & TP_QUEUE) || !in_map(nx, ny)) continue;
        int nm = queue_mask(s, nx, ny);
        set_queue(s, nx, ny, nm & ~(1 << ((d + 2) & 3)));
    }
}

/* ------------------------------------------------------------ attractions */

int ride_fits(Sim *s, int model, int ax, int ay)
{
    const RideModel *m = &s->r->ride[model];
    if (m->mode != 2 && m->mode != 30 && m->mode != 4 && m->mode != 28 && m->mode != 6) return 0;
    for (int k = 0; k < m->ntiles; k++) if (!free_tile(s, ax + m->tdx[k], ay + m->tdy[k])) return 0;
    if (m->lang == 100) {                               /* 0x2EBB7 : labyrinthe, ses deux cases d'entrée / sortie (ancrage + 62, + 63) */
        for (int k = 62; k <= 63; k++) { const Tile *t = tile_at(s, ax + k - 64, ay + 1); if (!t || (t->flags & TF_FORBID)) return 0; }
    }
    return m->ntiles > 0;
}

static int auto_doors(Sim *s, int ri);
static void fixed_exit(Sim *s, int ri);

/* 0x2EBB7, stations à circuit : rivière / circuit auto -> une boucle déjà creusée doit toucher la station
   (parcours depuis une case voisine jusqu'à y revenir ; chaque case coûte +0xBA) ; montagnes russes -> les 5
   cases des pièces de la station doivent être de l'herbe libre. Renvoie le coût de voie, ou −1. */
static int track_station_ok(Sim *s, int model, int ax, int ay, int o, int *len)
{
    *len = 0;                                         /* 0x2EBB7 : pièces parcourues (rivière local_1c, circuit auto local_24) ; jamais remis
                                                         à zéro entre deux voisines essayées : les essais ratés comptent aussi */
    const Rules *R = s->r;
    const RideModel *m = &R->ride[model];
    int ex = R->st_exit[o] == -1 ? -1 : R->st_exit[o] == 1 ? 1 : 0, ey = R->st_exit[o] == 64 ? 1 : R->st_exit[o] == -64 ? -1 : 0;
    if (props_at(s, ax + ex, ay + ey) != 0 || !in_map(ax + ex, ay + ey)) return -1;
    if (m->mode == 6) {
        for (int k = 0; k < 5; k++) {
            int x = ax + R->st_px[o][k], y = ay + R->st_py[o][k];
            Tile *t = tile_at(s, x, y);
            if (!t || !in_map(x, y) || (t->flags & TF_FORBID) || track_at(s, x, y) || R->props[t->type] != 0 || t->bld) return -1;
        }
        return 0;
    }
    for (int d = 0; d < 4; d++) {                     /* boucle de rivière / piste qui revient à la case voisine */
        int nx = ax + DX[d], ny = ay + DY[d];
        Tile *t = tile_at(s, nx, ny);
        if (!t || !(R->props[t->type] & TP_RAIL)) continue;
        int sh = R->shape[t->type], l = sh < 11 ? R->tr_launch[sh] : -1;
        if (l < 0) continue;
        int x = nx + DX[l], y = ny + DY[l], cost = 0;
        for (int guard = 0; guard < 4096; guard++) {
            Tile *c = tile_at(s, x, y);
            if (!c || !(R->props[c->type] & TP_RAIL)) break;
            int cs = R->shape[c->type], e = (cs < 18 ? R->qexits[cs] : 0)   /* ponts 16/17 compris (0xB49C1) */ & ~(1 << ((l + 2) & 3));
            if (!e) break;
            if (x == nx && y == ny) return cost;
            cost += m->piece_cost; ++*len;
            l = R->tr_pick[e & 15];
            x += DX[l]; y += DY[l];
        }
    }
    return -2;
}

int place_ride(Sim *s, int model, int ax, int ay)
{
    const RideModel *m = &s->r->ride[model];
    int track = m->mode == 4 || m->mode == 6 || m->mode == 28, o = (W->track_orient + 2) & 3, tcost = 0, len = 0;   /* 2 au départ */
    if (!ride_fits(s, model, ax, ay)) return -1;
    if (track) { tcost = track_station_ok(s, model, ax, ay, o, &len); if (tcost == -2) return -4; if (tcost < 0) return -1; }
    int cost = W->r_cost[model] + tcost;
    if (P->money - cost - P->committed < 0) return -2;     /* pas de découvert pour une attraction */
    int i = obj_new(s, CL_RIDE);
    if (!i) return -3;
    Obj *r = &W->o[i];
    r->model = (int16_t)model; r->ax = (int16_t)ax; r->ay = (int16_t)ay;
    {   /* 0x2EBB7 : l'objet est sur la case ancrage + (+0x2A), à la sous-position (+0x2C, +0x2D) */
        /* 0x193FD : ancrage = case de l'objet − (+0x2A) */
        int off = m->obj_off, oy = (off + 32) >= 0 ? (off + 32) / 64 : -((-(off + 32) + 63) / 64), ox = off - oy * 64;
        r->x = (ax + ox) * 256 + m->subx; r->y = (ay + oy) * 256 + m->suby;
    }
    r->delay = (int16_t)m->delay; r->ride_time = W->r_dur[model]; r->seats = W->r_seats[model];
    r->wear = 0; r->open = 1; r->depart = 8; r->built = W->clock; r->cost = cost;
    if (m->mode == 4 || m->mode == 28) { r->phase = 1; r->timer = r->delay; }   /* +0x32 : la station s'anime */
    if (m->mode == 6) r->open = 0;                       /* ouverte seulement quand la boucle est fermée (0x43689) */
    r->owed = cost / 100; P->committed += r->owed * 100;
    obj_set_anim(s, r, m->an_idle ? m->an_idle : m->icon);
    for (int k = 0; k < m->ntiles; k++) {
        int x = ax + m->tdx[k], y = ay + m->tdy[k];
        clear_tile(s, x, y, m->ttype[k]);
        W->map[y][x].bld = (int16_t)i;
    }
    if (m->mode == 4 && P->riv_len < len) P->riv_len = (uint16_t)len;          /* 0x2EBB7 : B+0x648, record gardé (jamais remis à zéro) */
    if (m->mode == 0x1C && P->kart_len < len) P->kart_len = (uint16_t)len;      /* B+0x64A */
    P->nrides++;
    P->excite_sum += W->r_count[model] ? W->r_excite[model] / W->r_count[model] : W->r_excite[model];
    P->seats_sum += W->r_seats[model];
    W->r_count[model]++;
    P->build_spend[0] += cost;
    if (m->mode == 30 && m->stage_anim) r->stage_frame = (int16_t)anim_first(s->anim, m->stage_anim);   /* 0x2EBB7 : R+0x87 */
    if (track) {                                       /* entrée = objet 6 sur la station (+0x30), sortie = case 0xB7A45 */
        const Rules *R = s->r;
        int d = obj_new(s, CL_DOOR);
        if (d) {
            Obj *e = &W->o[d];
            e->state = 0; e->link = (int16_t)i; e->ax = (int16_t)ax; e->ay = (int16_t)ay; e->dir = (int16_t)o;
            e->x = ax * 256 + 128; e->y = ay * 256 + 255;
            obj_set_anim(s, e, m->door_kind == 0x26A ? R->st_door[o] : m->door_kind ? R->door_dir_anim[o] : 0);
            if (!m->door_kind) e->frame = 0;
            W->map[ay][ax].bld = (int16_t)d;
            r->door = (int16_t)d;
        }
        int ex = R->st_exit[o] == -1 ? -1 : R->st_exit[o] == 1 ? 1 : 0, ey = R->st_exit[o] == 64 ? 1 : R->st_exit[o] == -64 ? -1 : 0;
        clear_tile(s, ax + ex, ay + ey, 0xAB);
        r->exitdoor = 1; r->bx = (int16_t)(ax + ex); r->by = (int16_t)(ay + ey);
        r->frame = 0;                                    /* la station elle-même n'a pas d'image : c'est l'entrée qui la dessine */
        r->bdir = (int16_t)(((o + 2) & 3) + 1);          /* +0x12 = 0xB48EC[orientation] (côté des pièces) */
        if (m->mode == 6)
            for (int k = 0; k < 5; k++) place_track_ex(s, i, ax + R->st_px[o][k], ay + R->st_py[o][k], 1);
    } else if (m->mode == 30) {                          /* spectacle : sortie fixe 0xA2, l'entrée seule se place (outil 0xB) */
        fixed_exit(s, i);
        W->placing = (int16_t)i; W->place_step = 1; W->pl_ptype = W->pl_etype = W->pl_xtype = 0; W->pl_qx = -1;
    } else if (!auto_doors(s, i)) { W->placing = (int16_t)i; W->place_step = 1; W->pl_ptype = W->pl_etype = W->pl_xtype = 0; W->pl_qx = -1; }
    sfx(s, SFX_HURRAY2);                                   /* 0x2EBB7 : 0x80FE0(0, 0x28) */
    return i;
}

/* Sortie fixe (0x2EBB7, fin) : +0x73 = ancrage + (+0x32) ; la case elle-même devient l'escalier :
   labyrinthe (nom 100) 0xA1 (vers le sud), spectacle (mode 0x1E) 0xA2 (vers l'ouest). */
static void fixed_exit(Sim *s, int ri)
{
    Obj *r = &W->o[ri];
    const RideModel *m = &s->r->ride[r->model];
    int xo = m->exit_off, xy = (xo + 32) >= 0 ? (xo + 32) / 64 : -((-(xo + 32) + 63) / 64), xx = xo - xy * 64;
    int x = r->ax + xx, y = r->ay + xy, t = m->lang == 100 ? 0xA1 : 0xA2;
    if (!in_map(x, y)) return;
    W->map[y][x].type = (uint8_t)t;
    r->exitdoor = 1; r->bx = (int16_t)x; r->by = (int16_t)y; r->bdir = (int16_t)(t - 159);
}

/* Labyrinthe : entrée et sortie fixes (+0x30 / +0x32), sans côté d'accroche */
static int door_new(Sim *s, int ri, int x, int y, int dir, int exitdoor);
static int auto_doors(Sim *s, int ri)
{
    Obj *r = &W->o[ri];
    const RideModel *m = &s->r->ride[r->model];
    for (int k = 0; k < m->ntiles; k++) if (m->side[k]) return 0;
    int8_t ex, ey, xx, xy;
    int eo = m->ent_off, xo = m->exit_off;
    ey = (int8_t)((eo + 32) >= 0 ? (eo + 32) / 64 : -((-(eo + 32) + 63) / 64)); ex = (int8_t)(eo - ey * 64);
    xy = (int8_t)((xo + 32) >= 0 ? (xo + 32) / 64 : -((-(xo + 32) + 63) / 64)); xx = (int8_t)(xo - xy * 64);
    door_new(s, ri, r->ax + ex, r->ay + ey, 2, 0);
    (void)xx; (void)xy;
    fixed_exit(s, ri);                                   /* 0x2EBB7 : nom 100 → la case +0x73 prend 0xA1 */
    return 1;
}

/* Curseur d'entrée (0x193FD) : les 4 voisines de chaque case d'accroche (+0x8C ≠ 0), libres (propriétés 0)
   ou portant déjà cette entrée ; la plus proche du curseur (distance de Manhattan).
   Curseur de sortie (0x19A9E) : la case d'accroche elle-même ; son côté sort de l'octet +0x8C :
   1/2/4/8 -> table 0xB4B14, coin (3, 6, 9, 12) -> l'axe où le curseur est le plus loin. */
static int exit_dir(int side, int dx, int dy)
{
    int horiz = abs(dy) < abs(dx);
    switch (side) {
    case 1: return 0; case 2: return 1; case 4: return 2; case 8: return 3;
    case 3: return horiz ? 1 : 0; case 6: return horiz ? 1 : 2;
    case 9: return horiz ? 3 : 0; case 12: return horiz ? 3 : 2;
    }
    return -1;
}

static int door_candidate2(Sim *s, int ri, int hx, int hy, int exitstep, int *ox, int *oy, int *odir, int *opx, int *opy)
{
    Obj *r = &W->o[ri];
    if (r->cls != CL_RIDE) return 0;
    const RideModel *m = &s->r->ride[r->model];
    int best = 9999;
    for (int k = 0; k < m->ntiles; k++) {
        if (!m->side[k]) continue;
        int px = r->ax + m->tdx[k], py = r->ay + m->tdy[k];
        if (exitstep) {
            int dist = abs(hx - px) + abs(hy - py);
            int d = exit_dir(m->side[k], hx - px, hy - py);
            if (d >= 0 && dist < best) { best = dist; *ox = px; *oy = py; *odir = d; *opx = px; *opy = py; }
            continue;
        }
        for (int d = 0; d < 4; d++) {
            int x = px + DX[d], y = py + DY[d];
            Tile *t = tile_at(s, x, y);
            if (!t) continue;
            int ok = free_tile(s, x, y) || (r->door && t->bld == r->door);
            if (!ok) continue;
            int dist = abs(hx - x) + abs(hy - y);
            if (dist < best) { best = dist; *ox = x; *oy = y; *odir = d; *opx = px; *opy = py; }
        }
    }
    return best != 9999;
}

int door_candidate(Sim *s, int ri, int hx, int hy, int *ox, int *oy, int *odir)
{
    int px, py;
    return door_candidate2(s, ri, hx, hy, W->place_step == 2, ox, oy, odir, &px, &py);
}

/* La plateforme devant l'entrée perd son muret de ce côté (0x193FD : 0xA3 -> 0xA9/0xA8, 0xA4 -> 0xA9/0xAA,
   0xA5 -> 0xA7/0xAA, 0xA6 -> 0xA7/0xA8, sinon 0xAB). Labyrinthe : la sortie est une case hors de
   l'emprise et la plateforme voisine prend l'escalier 159 + direction. */
static void open_platform(Sim *s, int x, int y, int dir, int exitdoor)
{
    Tile *t = tile_at(s, x - DX[dir], y - DY[dir]);
    if (!t) return;
    if (exitdoor) { if (s->r->props[t->type] & TP_RIDE) t->type = (uint8_t)(159 + (dir & 3)); return; }
    static const uint8_t WALLS[9] = { 12, 9, 3, 6, 2, 4, 8, 1, 0 };
    if (t->type < 163 || t->type > 171) { t->type = 171; return; }
    int m = WALLS[t->type - 163] & ~(1 << (dir & 3));
    if (t->type <= 166) { for (int k = 0; k < 9; k++) if (WALLS[k] == m) { t->type = (uint8_t)(163 + k); break; } }
    else t->type = 171;
}

static void door_anim_for_queue(Sim *s, int door)
{
    static const int A[4] = { 106, 105, 109, 213 };   /* selon le côté N, E, S, O */
    Obj *d = &W->o[door];
    if (d->link > 0 && W->o[d->link].cls == CL_RIDE) {   /* entrée d'une station à circuit (état 4/6/0x1C) : pas retournée */
        int md = s->r->ride[W->o[d->link].model].mode;
        if (md == 4 || md == 6 || md == 28) return;
    }
    obj_set_anim(s, d, A[d->dir & 3]);
}

static int door_new(Sim *s, int ri, int x, int y, int dir, int exitdoor)
{
    if (!in_map(x, y)) return 0;
    Obj *r = &W->o[ri];
    if (exitdoor) {                        /* sortie : une case, pas d'objet */
        r->exitdoor = 1; r->bx = (int16_t)x; r->by = (int16_t)y; r->bdir = (int16_t)dir;
        open_platform(s, x, y, dir, 1);
        return 1;
    }
    int i = obj_new(s, CL_DOOR);
    if (!i) return 0;
    Obj *d = &W->o[i];
    d->state = 0; d->link = (int16_t)ri; d->ax = (int16_t)x; d->ay = (int16_t)y; d->dir = (int16_t)dir;
    d->x = x * 256 + 128; d->y = y * 256 + 255;          /* sous-position relevée dans SAVE/DEMO.GY */
    clear_tile(s, x, y, T_DOORTILE);
    W->map[y][x].bld = (int16_t)i;
    door_anim_for_queue(s, i);
    r->door = (int16_t)i;
    open_platform(s, x, y, dir, 0);
    refresh_around(s, x, y);
    return i;
}

/* Type d'origine d'une case de l'emprise (+0x60[k], 0x2BA) ; −1 hors emprise */
static int foot_type(Sim *s, const Obj *r, int x, int y)
{
    const RideModel *m = &s->r->ride[r->model];
    for (int k = 0; k < m->ntiles; k++)
        if (r->ax + m->tdx[k] == x && r->ay + m->tdy[k] == y) return m->ttype[k];
    return -1;
}

/* Guichet tourné vers un côté donné (parc de démonstration : sens +0x12 relu dans SAVE/DEMO.GY) */
void door_face(Sim *s, int door, int dir) { W->o[door].dir = (int16_t)(dir & 3); door_anim_for_queue(s, door); }

/* Re-pose d'une case de file (0x2BCEE puis 0x28E5A(0x79, case, 1)) : ses liaisons d'après ses voisines */
static void relay_queue(Sim *s, int x, int y)
{
    if (!(props_at(s, x, y) & TP_QUEUE)) return;
    int mask = 0, n = 0;
    for (int d = 0; d < 4 && n < 2; d++)
        if (door_faces(s, x + DX[d], y + DY[d], x, y) && W->o[tile_at(s, x + DX[d], y + DY[d])->bld].state == 0) { mask |= 1 << d; n++; break; }
    for (int d = 0; d < 4 && n < 2; d++) {
        int nx = x + DX[d], ny = y + DY[d];
        if (!in_map(nx, ny) || !(props_at(s, nx, ny) & TP_QUEUE)) continue;
        if (queue_mask(s, nx, ny) & (1 << ((d + 2) & 3))) { mask |= 1 << d; n++; }
    }
    set_queue(s, x, y, mask);
}

/* L'entrée suit le curseur (0x193FD) : on rend à l'ancienne case et à l'ancienne plateforme leur type,
   la nouvelle case devient 0x86 ; une fin de file (propriété 0x10) voisine est raccordée et le guichet
   se tourne vers elle (MSTA +0xDA/+0xD4/+0x1AA/+0xD2), sinon il regarde à l'opposé de la plateforme
   (table 0xB7ADA). */
static int entrance_follow(Sim *s, int ri, int hx, int hy)
{
    Obj *r = &W->o[ri];
    int x, y, d, px, py;
    if (!door_candidate2(s, ri, hx, hy, 0, &x, &y, &d, &px, &py)) return 0;
    if (r->door && W->o[r->door].ax == x && W->o[r->door].ay == y) return 1;
    if (W->pl_ptype) { Tile *t = tile_at(s, W->pl_px, W->pl_py); if (t) t->type = W->pl_ptype; W->pl_ptype = 0; }
    else if (r->door) {                                  /* reprise d'une entrée déjà posée */
        Obj *o = &W->o[r->door];
        for (int k = 0; k < 4; k++) {
            int qx = o->ax + DX[k], qy = o->ay + DY[k], ft = foot_type(s, r, qx, qy);
            if (ft < 0 || (r->exitdoor && r->bx == qx && r->by == qy)) continue;
            Tile *t = tile_at(s, qx, qy); if (t) t->type = (uint8_t)ft;
        }
    }
    int qx = -1, qy = -1;
    if (r->door) {
        Obj *o = &W->o[r->door];
        Tile *t = tile_at(s, o->ax, o->ay);
        if (t) { t->type = W->pl_etype ? W->pl_etype : 1; t->bld = 0; }
        int ox = o->ax, oy = o->ay;
        if (W->pl_qx >= 0) { qx = W->pl_qx; qy = W->pl_qy; }
        o->ax = (int16_t)x; o->ay = (int16_t)y;
        refresh_around(s, ox, oy);
    } else {
        int i = obj_new(s, CL_DOOR);
        if (!i) return 0;
        W->o[i].state = 0; W->o[i].link = (int16_t)ri;
        W->o[i].ax = (int16_t)x; W->o[i].ay = (int16_t)y;
        r->door = (int16_t)i;
    }
    Obj *o = &W->o[r->door];
    o->x = x * 256 + 128; o->y = y * 256 + 255;          /* sous-position relevée dans SAVE/DEMO.GY */
    o->dir = (int16_t)d;
    Tile *t = tile_at(s, x, y);
    W->pl_etype = t->type; t->type = T_DOORTILE; t->bld = r->door; t->decor = 0; t->dmodel = 0;
    Tile *pt = tile_at(s, px, py);
    W->pl_px = (int16_t)px; W->pl_py = (int16_t)py; W->pl_ptype = pt->type;
    open_platform(s, x, y, d, 0);
    door_anim_for_queue(s, r->door);
    W->pl_qx = -1;
    if (qx >= 0) relay_queue(s, qx, qy);                 /* l'ancienne file perd sa liaison */
    for (int k = 0; k < 4; k++) {
        int nx = x + DX[k], ny = y + DY[k];
        if (!in_map(nx, ny) || !(props_at(s, nx, ny) & TP_QEND)) continue;
        if (nx == px && ny == py) continue;
        o->dir = (int16_t)k; door_anim_for_queue(s, r->door);
        W->pl_qx = (int16_t)nx; W->pl_qy = (int16_t)ny;
        relay_queue(s, nx, ny);
        break;
    }
    refresh_around(s, x, y);
    return 1;
}

/* La sortie suit le curseur (0x19A9E) : la case d'accroche choisie prend l'escalier 0x9F + côté (+0x73),
   l'ancienne reprend son type */
static int exit_follow(Sim *s, int ri, int hx, int hy)
{
    Obj *r = &W->o[ri];
    int x, y, d, px, py;
    if (!door_candidate2(s, ri, hx, hy, 1, &x, &y, &d, &px, &py)) return 0;
    if (r->exitdoor && r->bx == x && r->by == y && r->bdir == d) return 1;
    if (r->exitdoor) {                                   /* l'ancienne case reprend son type d'origine */
        Tile *t = tile_at(s, r->bx, r->by);
        int ft = foot_type(s, r, r->bx, r->by);
        if (t && ft >= 0) {
            t->type = (uint8_t)ft;
            if (r->door) {                               /* et son muret reste ouvert devant l'entrée */
                Obj *o = &W->o[r->door];
                for (int k = 0; k < 4; k++)
                    if (o->ax - DX[k] == r->bx && o->ay - DY[k] == r->by) open_platform(s, o->ax, o->ay, k, 0);
            }
        }
    }
    Tile *t = tile_at(s, x, y);
    W->pl_xtype = t->type;
    t->type = (uint8_t)(159 + d);
    r->exitdoor = 1; r->bx = (int16_t)x; r->by = (int16_t)y; r->bdir = (int16_t)d;
    return 1;
}

/* Survol pendant la pose : l'entrée puis la sortie suivent le curseur */
int door_hover(Sim *s, int ri, int hx, int hy)
{
    if (!ri || W->placing != ri) return 0;
    return W->place_step == 2 ? exit_follow(s, ri, hx, hy) : entrance_follow(s, ri, hx, hy);
}

/* Clic : fige la position courante (0xD662A remis à 0) et passe à l'étape suivante */
int place_door(Sim *s, int ri, int hx, int hy)
{
    if (!door_hover(s, ri, hx, hy)) return 0;
    if (W->place_step == 2 || s->r->ride[W->o[ri].model].mode == 30) { W->placing = 0; W->place_step = 0; W->pl_xtype = 0; W->pl_qx = -1; }
    else { W->place_step = 2; W->pl_ptype = 0; W->pl_xtype = 0; }
    return 1;
}

/* -------------------------------------------------------------- boutiques */

int shop_fits(Sim *s, int model, int ax, int ay)
{
    const ShopModel *m = &s->r->shop[model];
    for (int k = 0; k < m->ntiles; k++) if (!free_tile(s, ax + m->tdx[k], ay + m->tdy[k])) return 0;
    return m->ntiles > 0;
}

int place_shop(Sim *s, int model, int ax, int ay)
{
    const ShopModel *m = &s->r->shop[model];
    if (!shop_fits(s, model, ax, ay)) return -1;
    /* découvert permis : −(fiche +0x1AD) × 50 / 100 ; +0x1AD n'est écrit nulle part dans le jeu : 0 */
    econ_world_init(s);
    int32_t mcost = W->s_cost[model];                 /* prix courant (gonflé par 0x51111) */
    if (P->money - mcost - P->committed < 0) return -2;
    int i = obj_new(s, CL_SHOP);
    if (!i) return -3;
    Obj *b = &W->o[i];
    b->model = (int16_t)model; b->ax = (int16_t)ax; b->ay = (int16_t)ay; b->state = 2;
    b->x = ax * 256 + 128; b->y = ay * 256 + 128;
    b->owed = mcost / 100; P->committed += b->owed * 100;
    b->built = W->clock; b->cost = mcost;
    obj_set_anim(s, b, m->icon);
    for (int k = 0; k < m->ntiles; k++) {
        int x = ax + m->tdx[k], y = ay + m->tdy[k];
        clear_tile(s, x, y, T_SHOP);
        W->map[y][x].bld = (int16_t)i;
    }
    W->s_count[model]++;
    if (m->gives & 8) P->games_sum += m->appeal / W->s_count[model];
    P->build_spend[0] += mcost;
    return i;
}

/* ------------------------------------------- toilettes (0x40E92) et petit décor */

int place_toilet(Sim *s, int model, int x, int y)
{
    const DecorModel *d = &s->r->decor[model];
    const Rules *R = s->r;
    if ((d->kind != 2 && d->kind != 4) || !free_tile(s, x, y)) return 0;
    if (d->kind == 4)                                  /* 0x40E92 : fontaine, 6 cases libres (0xB8FBE) */
        for (int k = 0; k < 6; k++) if (props_at(s, x + R->fount_dx[k], y + R->fount_dy[k]) != 0 || !in_map(x + R->fount_dx[k], y + R->fount_dy[k])) return 0;
    /* 0x40E92 (commande 0x1C, posée en 0x17441, jouée en 0x2D8BB) : ni prélèvement ni vérification de l'argent */
    int i = obj_new(s, CL_TOILET);
    if (!i) return 0;
    Obj *o = &W->o[i];
    o->model = (int16_t)model; o->state = (uint8_t)d->kind; o->ax = (int16_t)x; o->ay = (int16_t)y; o->x = x * 256; o->y = y * 256;   /* sous-position (0,0) relevée */
    o->dir = 0;
    int on_path = 0;                                   /* 0x40E92 : K+0x83 + 1 seulement si une allée touche les toilettes */
    if (d->kind == 2) for (int k = 0; k < 4; k++) if (props_at(s, x + DX[k], y + DY[k]) & TP_PATH) { o->dir = (int16_t)k; on_path = 1; break; }
    obj_set_anim(s, o, d->id + o->dir);
    clear_tile(s, x, y, d->under ? d->under : W->map[y][x].type);
    W->map[y][x].bld = (int16_t)i;
    if (d->kind == 4)
        for (int k = 0; k < 6; k++) {
            int fx = x + R->fount_dx[k], fy = y + R->fount_dy[k];
            if (fx == x && fy == y) continue;
            clear_tile(s, fx, fy, 0x67); W->map[fy][fx].bld = (int16_t)i;
        }
    if (d->kind == 2 && on_path) P->ntoilets++;
    W->d_count[model]++;                               /* 0x40E92 : +0x37 du modèle */
    return i;
}

int place_tree(Sim *s, int x, int y, int model)
{
    const DecorModel *d = &s->r->decor[model];
    Tile *t = tile_at(s, x, y);
    if (!free_tile(s, x, y) || t->dmodel) return 0;
    if (P->money - P->committed < d->cost) return 0;
    ledger(s, 2, -d->cost);                         /* catégorie 2 : achat d'ornement */
    t->decor = 0; t->dmodel = (uint8_t)(model + 1);
    P->ndecor++; W->d_count[model]++;                 /* 0x40DA6 : K+0x7C, +0x37 du modèle */
    return 1;
}

/* -------------------------------------------------------- personnel 0x32232 */

int hire_staff(Sim *s, int type, int x, int y)
{
    const StaffType *st = &s->r->staff[type];
    int pr = props_at(s, x, y);
    if (!in_map(x, y) || (pr != 0 && !(pr & 0x21A)) || (W->map[y][x].flags & TF_FORBID)) return 0;
    if (P->money - P->committed < P->wage[type]) return 0;
    int i = obj_new(s, CL_STAFF);
    if (!i) return 0;
    Obj *o = &W->o[i];
    for (int k = 0; k < 8; k++) o->route[k] = -1;      /* tournée vide (+0x9C..+0xAB = 0xFF, +0xAC = 0) */
    o->rt_i = 0;
    o->type = (int16_t)type; o->speed = W->st_level[type] ? W->st_level[type] : 16; o->dir = 0;
    o->state = (uint8_t)st->init; o->timer = 400; o->since = 400; o->built = W->clock;
    o->post_x = (int16_t)x; o->post_y = (int16_t)y; o->salary = P->wage[type];
    if (st->cat == SC_GUARD) o->steps = 400;          /* 0x32232 : +0x14 = +0x20 = 400 (période du garde posté) */
    obj_center(s, i, x, y);
    obj_set_anim(s, o, st->idle);
    ledger(s, 6, -P->wage[type]);                    /* catégorie 6 : embauche */
    if (P->strike) {                                 /* 0x32232 : embauché pendant une grève → état 58 d'emblée */
        o->state = S_STRIKE_GO; o->steps = 0;
    }
    W->st_count[type]++;
    if (st->cat == SC_GUARD) P->guards++;
    return i;
}

void fire_staff(Sim *s, int i)
{
    Obj *o = &W->o[i];
    if (o->cls != CL_STAFF) return;
    const StaffType *st = &s->r->staff[o->type];
    ledger(s, 3, -P->wage[o->type]);                 /* un mois de salaire (catégorie 3) */
    P->fired++;                                      /* P+0xC4 */
    W->st_count[o->type]--;
    if (st->cat == SC_GUARD && P->guards > 0) P->guards--;
    for (int k = 1; k < MAX_OBJ; k++) if (W->o[k].cls == CL_RIDE && W->o[k].mech == i) W->o[k].mech = 0;
    obj_free(s, i);
}

/* ------------------------------------------------------------- démolition */

void demolish(Sim *s, int i)
{
    Obj *o = &W->o[i];
    if (o->cls == CL_DOOR) { demolish(s, o->link); return; }
    int age = (W->clock - o->built) / MONTH;
    if (o->cls == CL_RIDE) {
        const RideModel *m = &s->r->ride[o->model];
        ride_evacuate(s, i);
        for (int k = 1; k < MAX_OBJ; k++) {
            Obj *q = &W->o[k];
            if (q->cls == CL_PEEP && q->link == i && (q->state == P_QWAIT || q->state == P_QWALK || q->state == P_QADV || q->state == P_DIRECT)) {
                q->state = P_LOST; q->follower = 0; q->link = 0; q->gx = (int16_t)obj_tx(q); q->gy = (int16_t)obj_ty(q); q->steps = 0;
            }
            if (q->cls == CL_STAFF && q->link && (q->link == o->door || q->link == i)) q->link = 0;
            if (q->cls == CL_PEEP && q->link == i && (q->state == P_BOAT || q->state == P_KART)) q->link = 0;   /* plus de station à rejoindre */
        }
        if (W->r_count[o->model]) W->r_count[o->model]--;
        P->nrides--;
        P->excite_sum -= W->r_count[o->model] ? W->r_excite[o->model] / W->r_count[o->model] : W->r_excite[o->model];
        if (P->excite_sum < 0) P->excite_sum = 0;
        P->seats_sum -= W->r_seats[o->model];
        for (int k = 0; k < m->ntiles; k++) {
            int x = o->ax + m->tdx[k], y = o->ay + m->tdy[k];
            for (int q = in_map(x, y) ? W->map[y][x].occ : 0, nq; q; q = nq) {   /* 0x31748 : objets 0x14 (barrières) de l'emprise */
                nq = W->o[q].tnext;
                if (W->o[q].cls == CL_BARRIER) obj_free(s, q);
            }
            clear_tile(s, x, y, 1);
        }
        if (o->exitdoor && in_map(o->bx, o->by) && W->map[o->by][o->bx].type >= 159 && W->map[o->by][o->bx].type <= 162)
            W->map[o->by][o->bx].type = 0;                  /* 0x31748 : case +0x73 qui est un escalier (forme & 0x20) → 0 */
        if (m->mode == 4 || m->mode == 6 || m->mode == 28) {
            if (o->exitdoor) clear_tile(s, o->bx, o->by, 1);
            if (m->mode == 6 && m->lang == 0xDB) mono_demolish(s, i);   /* 0x31748 → 0x44BB8 : seule cette station quitte la ligne */
            else if (m->mode == 6) coaster_close(s, i);    /* passagers rendus, voitures retirées */
            for (int k = 1; k < MAX_OBJ; k++)
                if ((W->o[k].cls == CL_CAR || W->o[k].cls == CL_TRACK) && W->o[k].link == i) obj_free(s, k);
            if (o->door) { obj_free(s, o->door); o->door = 0; }
        }
        if (o->door) {
            Obj *d = &W->o[o->door];
            int x = d->ax, y = d->ay;
            clear_tile(s, x, y, 1);
            obj_free(s, o->door);
            refresh_around(s, x, y);
        }
        if (W->placing == i) { W->placing = 0; W->place_step = 0; }
    } else if (o->cls == CL_SHOP) {
        const ShopModel *m = &s->r->shop[o->model];
        if (m->gives & 8) P->games_sum -= m->appeal / (W->s_count[o->model] ? W->s_count[o->model] : 1);
        if (W->s_count[o->model]) W->s_count[o->model]--;
        for (int k = 0; k < m->ntiles; k++) clear_tile(s, o->ax + m->tdx[k], o->ay + m->tdy[k], 1);
    } else if (o->cls == CL_TOILET) {
        clear_tile(s, o->ax, o->ay, 1);
        if (o->state == 4)
            for (int k = 0; k < 6; k++) clear_tile(s, o->ax + s->r->fount_dx[k], o->ay + s->r->fount_dy[k], 1);
        else if (P->ntoilets > 0) P->ntoilets--;
        obj_free(s, i);
        return;
    } else return;
    /* coût encore dû : simplement retiré de l'engagé (remboursement total avant la fin du chantier) */
    if (o->owed) { P->committed -= o->owed * 100; o->owed = 0; }
    else if (age < 10) P->build_spend[0] -= o->cost * s->r->depreciation[age] / 100;
    obj_free(s, i);
}

/* Panneau (0x2B62F) : sur une allée (propriété 2) ; un objet 0x14 en état 8 et le drapeau 0x10
   de la case. Case = 0 attraction (classe 4), 1 boutique (classe 10), 2 sortie du parc (0x14).
   Premier pointage : le côté de l'axe le plus long vers la cible ; ensuite chaque clic tourne
   la flèche d'un quart (+1 & 3). */
int sign_at(Sim *s, int x, int y)
{
    Tile *t = tile_at(s, x, y);
    if (!t || !(t->flags & TF_SIGN)) return 0;
    for (int i = 1; i < MAX_OBJ; i++)
        if (W->o[i].cls == CL_SIGN && W->o[i].ax == x && W->o[i].ay == y) return i;
    return 0;
}

int place_sign(Sim *s, int x, int y, int target)
{
    Tile *t = tile_at(s, x, y);
    if (!t || (t->flags & TF_FORBID) || !(s->r->props[t->type] & TP_PATH) || !target) return 0;
    Obj *g = &W->o[target];
    int slot = g->cls == CL_RIDE ? 0 : g->cls == CL_SHOP ? 1 : g->cls == CL_GATE ? 2 : -1;
    if (slot < 0) return 0;
    int i = sign_at(s, x, y);
    if (!i) {
        i = obj_new(s, CL_SIGN);
        if (!i) return 0;
        Obj *o = &W->o[i];
        o->state = 8; o->ax = (int16_t)x; o->ay = (int16_t)y;
        o->x = x * 256; o->y = y * 256;
        for (int k = 0; k < 3; k++) { o->sign_tgt[k] = 0; o->sign_dir[k] = 0; }
        t->flags |= TF_SIGN;
    }
    Obj *o = &W->o[i];
    int gx = g->cls == CL_RIDE || g->cls == CL_SHOP ? obj_tx(g) : g->ax, gy = g->cls == CL_RIDE || g->cls == CL_SHOP ? obj_ty(g) : g->ay;
    if (g->cls == CL_GATE) { gx = obj_tx(g); gy = obj_ty(g); }
    int dx = x - gx, dy = y - gy, d;
    if (abs(dy) < abs(dx)) d = dx < 1 ? 1 : 3; else d = dy < 1 ? 2 : 0;
    if (!o->sign_tgt[slot]) o->sign_dir[slot] = (int16_t)d;
    else o->sign_dir[slot] = (int16_t)((o->sign_dir[slot] + 1) & 3);
    o->sign_tgt[slot] = (int16_t)target;
    return 1;
}

int bulldoze(Sim *s, int x, int y)
{
    Tile *t = tile_at(s, x, y);
    if (!t || (t->flags & TF_FORBID)) return 0;
    if (t->bld || t->dmodel || t->decor || (s->r->props[t->type] & (TP_QUEUE | TP_PATH))) sfx(s, SFX_DIG);   /* 0x205D7 */
    if (t->bld) { demolish(s, t->bld); return 1; }
    if (t->dmodel) { t->dmodel = 0; if (P->ndecor > 0) P->ndecor--; return 1; }
    if (t->decor) { t->decor = 0; return 1; }
    int pr = s->r->props[t->type];
    if (track_at(s, x, y)) {                                  /* (dans le jeu : clic droit en mode voie) */
        Obj *pc = &W->o[track_at(s, x, y)];
        /* Remake : pas de retrait d'une pièce de station (+5 & 4, que 0x2A2B1 protège aussi) ni d'une voie ouverte
           (le jeu ne retire les pièces qu'en mode voie, attraction fermée) */
        if ((pc->variant & 4) || (pc->link > 0 && W->o[pc->link].cls == CL_RIDE && W->o[pc->link].open)) return 0;
        return remove_track(s, x, y);
    }
    if (pr & 1) { remove_fence(s, x, y); sfx(s, SFX_DIG); return 1; }               /* 0x205D7 → 0x2B955 */
    if (pr & 0x800) {                                                                /* 0x205D7 → 0x412E0(…, 0, 1) */
        int lm = 0; for (int k = 0; k < s->r->ndecor; k++) if (s->r->decor[k].tool == 12) lm = k;
        place_lake(s, lm, x, y, 1); sfx(s, SFX_DIG); return 1;
    }
    if (pr == TP_RAIL) { remove_rail(s, x, y); sfx(s, SFX_DIG); return 1; }   /* 0x205D7 → 0x2C2EC */
    if (t->type >= 159 && t->type <= 162 && !t->bld) {        /* remake : escalier orphelin (sorties fixes posées avant le 19/11) */
        int own = 0;
        for (int k = 1; k < MAX_OBJ && !own; k++) own = W->o[k].cls == CL_RIDE && W->o[k].exitdoor && W->o[k].bx == x && W->o[k].by == y;
        if (!own) { t->type = 0; sfx(s, SFX_DIG); return 1; }
    }
    if (pr & TP_QUEUE) { remove_queue(s, x, y); return 1; }
    if (pr & TP_PATH) {
        int sg = sign_at(s, x, y);
        if (sg) { obj_free(s, sg); t->flags &= (uint8_t)~TF_SIGN; return 1; }   /* le panneau part d'abord */
        if (pr & TP_RAIL) {                                    /* 0x2BA40 : un pont redevient rivière droite */
            int sh = s->r->shape[t->type], ex = sh < 18 ? s->r->qexits[sh] : 0;
            if (ex == 5 || ex == 10) { t->type = (uint8_t)(ex == 5 ? 0x90 : 0x91); refresh_around(s, x, y); sfx(s, SFX_DIG); return 1; }
        }
        clear_tile(s, x, y, 1); refresh_around(s, x, y); return 1;
    }
    return 0;
}

/* 0x2B576 : sens unique. Seulement sur une allée simple (propriété 2, case non interdite). 1er clic : la case devient
   à sens unique (drapeau 0x20) avec le sens déjà noté en bits 6-7 ; clics suivants : sens + 1 & 3 (la flèche tourne).
   Aucun prélèvement. Retrait (remove) : clic droit dans la vue, ordre 0x24 (0x2DAF7) : seul le drapeau 0x20 est effacé,
   le sens reste dans les bits 6-7 et ressert à la pose suivante. Démolir ou repaver l'allée efface tout. */
int place_oneway(Sim *s, int x, int y, int remove)
{
    Tile *t = tile_at(s, x, y);
    if (!t || (t->flags & TF_FORBID) || s->r->props[t->type] != 2) return 0;
    if (remove) { if (!(t->flags & TF_ONEWAY)) return 0; t->flags &= (uint8_t)~TF_ONEWAY; return 1; }   /* 0x2DBCF : & 0xDF, le sens (bits 6-7) reste noté */
    if (!(t->flags & TF_ONEWAY)) t->flags |= TF_ONEWAY;
    else t->flags = (uint8_t)((t->flags & 0x3F) | ((((t->flags >> 6) + 1) & 3) << 6));
    return 1;
}
