/* Personnel (classe 8) et intrus (classe 0x1A).
   Règles : re/findings/personnel.md. Simplifications signalées par « simplifié ». */
#include "sim.h"
#include <stdlib.h>

#define W (s->w)
#define P (&s->w->park)

static int clamp16(int v) { return v < -32000 ? -32000 : v > 32000 ? 32000 : v; }

static const StaffType *stype(Sim *s, Obj *o) { return &s->r->staff[o->type]; }

static void walk_anim(Sim *s, Obj *o, int d)
{
    int base = o->cls == CL_INTRUDER ? s->r->intruder_anim[o->type][0] : stype(s, o)->walk;
    o->dir = (int16_t)d;
    obj_set_anim(s, o, base + d);
}

/* Marche vers (gx,gy) : 0 en route, 1 arrivé, -1 impossible */
static int staff_walk(Sim *s, int i, int limit, int mask)
{
    Obj *o = &W->o[i];
    if (o->steps > 0) {
        obj_move(s, i); anim_step(s, o, 4);
        if (--o->steps > 0) return 0;
        o->x = (o->x & ~255) | 128; o->y = (o->y & ~255) | 128; obj_place(s, i);
    }
    int d = pathfind(s, i, limit, mask);
    if (d == 4) return 1;
    if (d < 0) return -1;
    if (d != o->dir || o->anim == 0) walk_anim(s, o, d);
    o->steps = (int16_t)(256 / o->speed);
    return 0;
}

static void go_to(Obj *o, int x, int y, int state, int then)
{
    o->gx = (int16_t)(x < 0 ? 0 : x > 63 ? 63 : x); o->gy = (int16_t)(y < 0 ? 0 : y > 63 ? 63 : y);
    o->detour = 0; o->state = (uint8_t)state; o->saved = (uint8_t)then; o->steps = 0;
}


/* ------------------------------------------------------------- artistes */

/* 0x32E81 : un visiteur à divertir sur sa case ou une voisine. Renvoie 4 si le spectacle commence (état 6, case visée
   +0x4D, animation +0x2A), sinon le sens vers le dernier visiteur vu qui n'en a pas besoin (case même : 2), sinon −1.
   Condition telle que dans le code : visiteur en état 8 (le test « état 10 / 12 » porte sur l'artiste, jamais vrai)
   et +0x8B de l'ARTISTE < 1 (jamais posé : toujours vrai). */
static int artist_spot(Sim *s, int i)
{
    Obj *o = &W->o[i];
    int x = obj_tx(o), y = obj_ty(o), seen = -1;
    static const int8_t OX[5] = { 0, 0, 1, 0, -1 }, OY[5] = { 0, -1, 0, 1, 0 };   /* 0xB4928 */
    for (int k = 0; k < 5; k++) {
        int nx = x + OX[k], ny = y + OY[k];
        if (!in_map(nx, ny)) continue;
        for (int q = W->map[ny][nx].occ; q; q = W->o[q].tnext) {
            Obj *v = &W->o[q];
            if (v->cls != CL_PEEP || v->state != P_WALK) continue;
            if (v->happy <= P->happy_hi || (W->weather & 7)) {   /* 0x32E81 : par mauvais temps, n'importe qui */
                o->state = S_ART_SHOW; o->bx = (int16_t)nx; o->by = (int16_t)ny; o->steps = 0;   /* +0x14 = 0 */
                obj_set_anim(s, o, stype(s, o)->act);
                return 4;
            }
            seen = k ? k - 1 : 2;
        }
    }
    return seen;
}

/* animation de repos tournée (MSTA[+0x28 du type + sens], 0x326DA) */
static void artist_idle_anim(Sim *s, Obj *o) { obj_set_anim(s, o, stype(s, o)->idle + (o->dir & 3)); }

static void artist(Sim *s, int i)
{
    Obj *o = &W->o[i];
    switch (o->state) {
    case S_ART_IDLE:                                   /* 0x326DA, dans l'ordre du code */
        if (W->ticks % 6 == 0) o->frame = (int16_t)anim_next(s->anim, o->frame);
        if (--o->timer < 1) {                          /* +0x14 */
            o->timer = 0;
            int x = obj_tx(o) + DX[o->dir & 3], y = obj_ty(o) + DY[o->dir & 3], n = rnd(s, 5) + 1;
            while (n && in_map(x, y) && !(props_at(s, x, y) & MASK_ARTIST)) {   /* un visiteur droit devant, 1 à 5 cases */
                if (count_on_tile(s, x, y, CL_PEEP, -1)) { go_to(o, x, y, S_ART_WALK, S_ART_IDLE); walk_anim(s, o, o->dir & 3); return; }
                n--; x += DX[o->dir & 3]; y += DY[o->dir & 3];
            }
            o->since = (int32_t)((uint32_t)o->since >> 1);   /* +0x20 */
            if ((uint32_t)o->since < 26) {             /* vers l'arrêt du bus (B+0x2CA) : x − (hasard(10) − 5), y − hasard(5) */
                int gx = W->meet_x - (rnd(s, 10) - 5), gy = W->meet_y - rnd(s, 5);
                go_to(o, gx, gy, S_ART_WALK, S_ART_IDLE); walk_anim(s, o, o->dir & 3);
                return;
            }
            o->timer = (int16_t)o->since;
        }
        if (o->since >> 2 && (uint32_t)(uint16_t)o->timer % ((uint32_t)o->since >> 2) == 0) {   /* tourne d'un quart, un tirage */
            o->dir = (int16_t)((o->dir + (rnd(s, 2) ? 1 : -1)) & 3); artist_idle_anim(s, o);
        }
        {
            int r = artist_spot(s, i);
            if (r >= 0 && r != 4) { o->dir = (int16_t)r; artist_idle_anim(s, o); }
        }
        return;
    case S_ART_WALK: {                                 /* 0x32A06 */
        if (o->steps > 0) {
            obj_move(s, i); anim_step(s, o, 4);
            if (--o->steps > 0) return;
            o->x = (o->x & ~255) | 128; o->y = (o->y & ~255) | 128; obj_place(s, i);
        }
        if (artist_spot(s, i) != -1) return;           /* un visiteur à côté : spectacle, ou il s'arrête là ce top */
        int d = pathfind(s, i, 50, MASK_ARTIST);
        if (d < 0 || d == 4) { o->state = S_ART_IDLE; o->timer = 400; o->since = 400; artist_idle_anim(s, o); return; }
        if (d != o->dir || o->anim == 0) walk_anim(s, o, d);
        o->steps = (int16_t)(256 / (o->speed ? o->speed : 16));
        return;
    }
    case S_ART_SHOW: {                                 /* 0x32BCF */
        o->count_a++;                                  /* temps passé à divertir (+0x34) */
        if (!(W->ticks & 3)) o->frame = (int16_t)anim_next(s->anim, o->frame);
        if (--o->steps >= 1) return;
        int e = o->salary;
        if (in_map(o->bx, o->by))                      /* le premier visiteur de la case pas encore « content » : un seul par passage */
            for (int q = W->map[o->by][o->bx].occ; q; q = W->o[q].tnext) {
                Obj *v = &W->o[q];
                if (v->cls != CL_PEEP) continue;
                if (v->happy <= P->happy_hi) {
                    if (v->state != P_PAUSE && peep_force_pause(s, q)) {
                        if (obj_ty(o) < obj_ty(v)) v->dir = 0; else if (obj_ty(v) < obj_ty(o)) v->dir = 2;
                        if (obj_tx(o) != obj_tx(v)) {
                            v->dir = obj_tx(o) < obj_tx(v) ? 3 : 1;
                            o->count_b++;              /* visiteurs divertis (+0x5A) */
                        }
                        peep_set_walk_anim(s, v);
                    }
                    v->happy = (int16_t)clamp16(v->happy + e / 2 + 16);
                    v->stay -= e / 8 + 8;
                    v->last += e + 32; if ((uint32_t)v->last > (uint32_t)W->clock) v->last = W->clock;
                    o->steps = 16;
                    if (W->weather & 7) v->umbrella = 1;      /* +5 |= 0x80 */
                    return;
                }
                if (W->weather & 7) v->umbrella = 1;
            }
        o->state = S_ART_IDLE; o->dir = 2; o->timer = o->since = 400; o->steps = 400; artist_idle_anim(s, o);
        return;
    }
    case S_ART_HURT:
        anim_step(s, o, 4);
        if (--o->timer <= 0) { message(s, "An attacked entertainer has quit"); fire_staff(s, i); }
        return;
    }
}

/* ------------------------------------------------------------- mécanicien */

/* Mécanicien : transcription de 0x33133 (8), 0x333CB (18), 0x33482 (10), 0x33742 (12), 0x33AF3 (14), 0x33BF1 (16),
   0x33F14 (20) et 0x33E3F. Correspondances : +0x16 (guichet visé) = guichet de l'attraction o->link ; +0x4D du guichet
   (réservation) = R->flags ; +0x20 (point du tour) = rt_i ; +0x58 (état d'ouverture gardé) = rt_j ; +5 & 2 (en route
   pour réparer) = rt_x ; +0x5F (animation à l'arrivée) = saved_anim ; +0x0D (état à l'arrivée) = saved. */
#define MEC_PT rt_i
#define MEC_OPEN rt_j
#define MEC_GOING rt_x
static int mec_anim4(Sim *s, Obj *o)               /* image suivante une fois sur 4 ; fin = image marquée +5 & 1 */
{
    if (!(W->ticks & 3)) o->frame = (int16_t)anim_next(s->anim, o->frame);
    return frame_is_last(s, o->frame);
}
static int mec_steps(Obj *o) { return o->speed ? 256 / o->speed : 16; }
static void mec_to(Obj *o, int x, int y, int steps, int then)   /* état 10 vers (x, y), puis `then` */
{
    o->gx = (int16_t)(x & 63); o->gy = (int16_t)(y & 63); o->detour = 0;
    o->steps = (int16_t)steps; o->state = S_MEC_WALK; o->saved = (uint8_t)then;
}
/* 0x33E3F : il s'en va au hasard (état 0x14), réparations + 1 ; en grève : état 0x3A */
static void mec_leave(Sim *s, Obj *o)
{
    o->gx = (int16_t)((obj_tx(o) + (int)(rnd(s, 0x8000) & 15) - 8) & 63);
    o->gy = (int16_t)((obj_ty(o) + (int)(rnd(s, 0x8000) & 15) - 8) & 63);
    o->detour = 0;
    o->count_b++;
    o->state = S_MEC_HOME; o->saved = S_MEC_HOME;
    walk_anim(s, o, o->dir & 3);
    if (P->strike) { o->post_x = (int16_t)obj_tx(o); o->post_y = (int16_t)obj_ty(o); o->state = S_STRIKE_GO; o->steps = 0; o->detour = 0; }
    o->link = 0;
}
/* points du tour (+0x8C du modèle ≠ 0) à partir de rt_i : le suivant, ou −1 */
static int mec_next_point(Sim *s, Obj *o, Obj *r)
{
    const RideModel *m = &s->r->ride[r->model];
    while (o->MEC_PT < 22) {
        int k = o->MEC_PT++;
        if (k < m->ntiles && m->side[k]) {
            mec_to(o, r->ax + m->tdx[k], r->ay + m->tdy[k], mec_steps(o), o->saved);
            walk_anim(s, o, o->dir & 3);
            return k;
        }
    }
    return -1;
}

static void mechanic(Sim *s, int i)
{
    Obj *o = &W->o[i];
    Obj *r = o->link > 0 && W->o[o->link].cls == CL_RIDE ? &W->o[o->link] : NULL;
    Obj *door = r && r->door ? &W->o[r->door] : NULL;
    switch (o->state) {
    case S_MEC_IDLE:                                   /* 0x33133 */
        o->count_a++;
        if (anim_step(s, o, 4))                        /* 0x33133 : en fin d'animation, la suivante de 0xB8CA0 (la dernière boucle) */
            for (int k = 0; k < 15 && s->r->mec_idle[k]; k++)
                if (o->frame == anim_first(s->anim, s->r->mec_idle[k])) {
                    if (s->r->mec_idle[k + 1]) obj_set_anim(s, o, s->r->mec_idle[k + 1]);
                    break;
                }
        if (--o->timer >= 0) return;
        o->timer = 200;
        {   /* attraction usée (+0x2E > 39), guichet libre, pas fermée pour réparation ; la plus proche (case de l'objet) */
            int best = 9999, bi = 0, x = obj_tx(o), y = obj_ty(o);
            for (int k = 1; k < MAX_OBJ; k++) {
                Obj *q = &W->o[k];
                if (q->cls != CL_RIDE || !q->door || q->wear <= 39 || q->flags || q->open == 0xFF) continue;
                int dist = abs((q->x >> 8) - x) + abs((q->y >> 8) - y);
                if (dist < best) { best = dist; bi = k; }
            }
            if (!bi) return;
            W->o[bi].flags = (int16_t)i;
            o->link = (int16_t)bi; o->state = S_MEC_GO; obj_set_anim(s, o, 0x17C / 2); o->MEC_GOING = 1;
        }
        return;
    case S_MEC_GO:                                     /* 0x333CB : fin de l'animation, puis vers le guichet */
        if (mec_anim4(s, o)) {
            if (!door) { mec_leave(s, o); return; }
            mec_to(o, door->ax, door->ay, 0, S_MEC_ARRIVE);
            o->saved_anim = 0x19A / 2; o->MEC_PT = 0;
        }
        return;
    case S_MEC_WALK: {                                 /* 0x33482 */
        if (o->steps > 0) { if (!(W->ticks & 3)) o->frame = (int16_t)anim_next(s->anim, o->frame); obj_move(s, i); }
        if (--o->steps >= 1) return;
        o->steps = (int16_t)mec_steps(o);
        o->x = (o->x & ~255) | 128; o->y = (o->y & ~255) | 128; obj_place(s, i);
        int d = pathfind(s, i, 0x96, MASK_MECH);
        if (d < 0) {
            if (o->saved == S_MEC_ARRIVE && r && r->flags == i) r->flags = 0;
            obj_set_anim(s, o, 0x18E / 2); o->state = S_MEC_IDLE; o->steps = 0; o->link = 0;
            return;
        }
        if (d > 3) {
            o->state = o->saved; obj_set_anim(s, o, o->saved_anim);
            if (o->state == S_MEC_ARRIVE && r && r->open != 0xFF) o->MEC_OPEN = r->open;
            return;
        }
        if (r && r->open == 0xFF && r->mech != i && o->MEC_GOING) {   /* fermée par un autre mécanicien */
            obj_set_anim(s, o, 0x18E / 2); o->state = S_MEC_IDLE; o->steps = 0; o->link = 0;
            return;
        }
        walk_anim(s, o, d);
        return;
    }
    case S_MEC_ARRIVE:                                 /* 0x33742 : fermeture, barrières autour de l'emprise */
        if (!r || !door) { mec_leave(s, o); return; }
        if (r->flags == i) r->flags = 0;
        if (r->open != 0xFF) ride_evacuate(s, o->link);    /* 0x31668 (le monorail 0xDB a son propre cas) */
        r->open = 0xFF; r->mech = (int16_t)i;
        o->frame = (int16_t)anim_next(s->anim, o->frame);
        if (!frame_is_last(s, o->frame)) return;
        o->MEC_GOING = 0;
        if (o->MEC_PT) {                               /* barrières du point atteint : bits de +0x8B + point */
            const RideModel *m = &s->r->ride[r->model];
            int k = o->MEC_PT - 1, bits = k < m->ntiles ? m->side[k] : 0;
            static const uint8_t SX[4] = { 128, 255, 128, 0 }, SY[4] = { 0, 128, 255, 128 };   /* 0xB8CAE / 0xB8CAF */
            for (int d = 0; d < 4; d++) {
                if (!(bits & (1 << d))) continue;
                int b = obj_new(s, CL_BARRIER);
                if (!b) break;
                Obj *q = &W->o[b];
                q->state = 2; q->x = (o->x & ~255) | SX[d]; q->y = (o->y & ~255) | SY[d];
                obj_set_anim(s, q, d & 1 ? 207 : 206);     /* 0xB8CB0 : MSTA 206 / 207 */
                obj_place(s, b);
            }
        }
        o->saved = S_MEC_ARRIVE;
        if (mec_next_point(s, o, r) >= 0) return;
        mec_to(o, door->ax, door->ay, 1, S_MEC_REPAIR);
        o->saved_anim = 0x19A / 2; o->MEC_PT = 0;
        return;
    case S_MEC_REPAIR:                                 /* 0x33AF3 : −5 d'usure par fin d'animation */
        o->since++;
        if (!mec_anim4(s, o)) return;
        if (!r || !door) { mec_leave(s, o); return; }
        if (r->wear - 5 < 1) {
            r->wear = 0;
            mec_to(o, door->ax, door->ay, 1, S_MEC_DONE);
            o->saved_anim = 0x19A / 2; o->MEC_PT = 0;
        } else r->wear -= 5;
        return;
    case S_MEC_DONE:                                   /* 0x33BF1 : on retire les barrières, point par point */
        if (!mec_anim4(s, o)) return;
        if (!r || !door) { mec_leave(s, o); return; }
        {
            int x = obj_tx(o), y = obj_ty(o);
            for (int q = W->map[y][x].occ, nq; q; q = nq) {
                nq = W->o[q].tnext;
                if (W->o[q].cls == CL_BARRIER && W->o[q].state == 2) obj_free(s, q);
            }
        }
        o->saved = S_MEC_DONE;
        if (mec_next_point(s, o, r) >= 0) return;
        {
            int lg = s->r->ride[r->model].lang;
            r->open = (uint8_t)((lg == 0xDB || lg == 0x17 || lg == 0x16) ? o->MEC_OPEN : 1);
            r->mech = 0;
        }
        mec_leave(s, o);
        return;
    case S_MEC_HOME: {                                 /* 0x33F14 : flâne jusqu'à une case d'herbe sans autre employé */
        o->count_a++;
        if (!(W->ticks & 3)) o->frame = (int16_t)anim_next(s->anim, o->frame);
        if (o->steps > 0) { obj_move(s, i); if (--o->steps > 0) return; }
        int x = obj_tx(o), y = obj_ty(o);
        o->x = (o->x & ~255) | 128; o->y = (o->y & ~255) | 128; obj_place(s, i);
        if (props_at(s, x, y) == 0) {
            int other = 0;
            for (int q = W->map[y][x].occ; q && !other; q = W->o[q].tnext) other = q != i && W->o[q].cls == CL_STAFF;
            if (!other) { obj_set_anim(s, o, 0x18E / 2); o->state = S_MEC_IDLE; o->timer = 200; return; }
        }
        int d = -1;
        for (int n = 0; n < 64; n++) {                 /* l'original boucle sans limite (bug corrigé : 64 essais) */
            d = pathfind(s, i, 0x96, MASK_MECH);
            if (d >= 0 && d <= 3) break;
            o->gx = (int16_t)((x + (int)(rnd(s, 0x8000) & 15) - 8) & 63);
            o->gy = (int16_t)((y + (int)(rnd(s, 0x8000) & 15) - 8) & 63);
            d = -1;
        }
        if (d < 0) { obj_set_anim(s, o, 0x18E / 2); o->state = S_MEC_IDLE; o->timer = 200; return; }
        walk_anim(s, o, d); o->steps = (int16_t)mec_steps(o);
        return;
    }
    default: o->state = S_MEC_IDLE; return;
    }
}

/* -------------------------------------------------------------- nettoyeur */

/* propriétés d'une case par son index y × 64 + x (l'original ne borne pas : hors carte → 0) */
static int props_i(Sim *s, int p) { return p >= 0 && p < MAP_W * MAP_H ? s->r->props[W->map[p >> 6][p & 63].type] : 0; }
static const int OFF4[4] = { -64, 1, 64, -1 };   /* 0xB4920 */
/* 0x62F72 : voisines (bits N1 E2 S4 O8) dont les propriétés ont un bit de m */
static int nb_props(Sim *s, int p, int m)
{
    int r = 0;
    for (int d = 0; d < 4; d++) if (props_i(s, p + OFF4[d]) & m) r |= 1 << d;
    return r;
}
static int first_on(Sim *s, int x, int y, int cls);

/* 0x62FEA, fin : sens suivant d'un nettoyeur sur une case d'allée, de file ou d'entrée (propriétés & 0x1A).
   Sorties : allée 0xB4990[forme] + voisines d'entrée (0x10) ; entrée 0xB49D3[forme] + voisines d'allée ;
   file : 0xB49D3[forme] sans le retour, et retour si la case visée a un guichet (classe 6) ou n'est ni file ni
   entrée. Puis sans le retour : aucune → demi-tour ; une → celle-là ; plusieurs → celle qui a le plus de
   cases sales d'affilée (≤ 5), sinon au hasard (RND % masque). −1 : pas de sortie (état 26).
   Le drapeau « interdit » (+3 & 8) n'est pas regardé : l'original nettoie aussi l'entrée sous l'arche. */
static int cleaner_dir(Sim *s, Obj *o, int x, int y)
{
    const Rules *R = s->r;
    int p = y * 64 + x, pr = props_i(s, p), sh = R->shape[W->map[y][x].type], back = (o->dir + 2) & 3, m;
    if (!(pr & 0x1A)) return -1;
    if (pr & 2) m = R->exits[sh & 63] | nb_props(s, p, 0x10);
    else if (pr & 0x10) m = R->qx[sh & 31] | nb_props(s, p, 2);
    else if (pr & 8) {
        m = R->qx[sh & 31] & ~(1 << back);
        int d = R->tr_pick[m & 15], q = p + OFF4[d & 3];
        if (first_on(s, q & 63, q >> 6, CL_DOOR) || !(props_i(s, q) & 0x18)) m = 1 << back;
    } else m = 0;
    if (!m) return -1;
    m &= ~(1 << back);
    if (!m) return back;
    if (m == 1 || m == 2 || m == 4 || m == 8) return R->tr_pick[m];
    int best = 0, pick = -1;
    for (int b = 1; b != 0x10; b <<= 1) {
        if (!(m & b)) continue;
        int d = R->tr_pick[b] & 3, q = p + OFF4[d], n = 0;
        for (int k = 5; k; k--)
            if (q >= 0 && q < MAP_W * MAP_H && (W->map[q >> 6][q & 63].flags & 7)) {
                n++; q += OFF4[d];
                if (!(props_i(s, q) & 0x1A)) break;
            }
        if (best < n) { best = n; pick = b; }
    }
    if (pick < 0) { int r = rnd(s, m); if (m & r) m &= r; return R->tr_pick[m & 15]; }
    return R->tr_pick[pick];
}

static void route_target(Obj *o, int k)          /* 0x648D3 */
{
    o->gx = (int16_t)(o->route[k] % 64); o->gy = (int16_t)(o->route[k] / 64); o->detour = 0; o->steps = 0;
}

/* 0x645AD : il passe en aperçu (état 44) ; son état, son sens et sa case sont mémorisés pour le retour */
static void route_show(Sim *s, int i)
{
    Obj *o = &W->o[i];
    o->rt_pick = 0; W->route_edit = 0;
    o->saved = o->state; o->bdir = o->dir; o->state = S_CLN_SHOW;
    o->rt_j = o->rt_i;
    o->gx = o->rt_x = (int16_t)obj_tx(o); o->gy = o->rt_y = (int16_t)obj_ty(o); o->detour = 0;
}

/* ------------------------------------------------------------- tonte (0x617E0 / 0x619BF / 0x6284C) */

static int grass_at(Sim *s, int x, int y) { return in_map(x, y) && s->r->props[W->map[y][x].type] == 0; }
static int uncut_at(Sim *s, int x, int y) { return grass_at(s, x, y) && W->map[y][x].type < 3; }
static void mow_anim(Sim *s, Obj *o, int d) { o->dir = (int16_t)d; obj_set_anim(s, o, stype(s, o)->act + d); }   /* 0x186 / 2 = 195 + sens */

/* 0x6284C : sur l'herbe, saleté effacée (sans toucher au total du parc) et herbe + 1 jusqu'à 3 (rase) */
static void mow_tile(Sim *s, Obj *o)
{
    int x = obj_tx(o), y = obj_ty(o);
    if (!grass_at(s, x, y)) return;
    Tile *t = &W->map[y][x];
    t->flags &= (uint8_t)~TF_DIRT;
    if (t->type < 3) { t->type++; o->count_c++; }
}

/* 0x62913 : position dans le carré, dans le repère du sens de départ : c le long du sens, d sur le côté */
static void mow_pos(const Obj *o, int *c, int *d)
{
    int x = obj_tx(o), y = obj_ty(o);
    switch (o->mow_d & 3) {
    case 0: *c = o->mow_y - y; *d = x - o->mow_x; break;
    case 1: *c = x - o->mow_x; *d = y - o->mow_y; break;
    case 2: *c = y - o->mow_y; *d = o->mow_x - x; break;
    default: *c = o->mow_x - x; *d = o->mow_y - y; break;
    }
}

static void mow_start(Sim *s, int i);

/* le chercheur de chemin (portée 50, masque 0x39C5) vers (x, y) : 0-3 → on y marche (état 34, puis 30) */
static int mow_goto(Sim *s, int i, int x, int y)
{
    Obj *o = &W->o[i];
    o->gx = (int16_t)x; o->gy = (int16_t)y; o->detour = 0;
    int k = pathfind(s, i, 50, MASK_ARTIST);
    if (k == 4) { o->state = S_CLN_MOW; o->steps = 0; return 1; }
    if (k < 0 || k > 3) return 0;
    go_to(o, x, y, S_CLN_GOTO, S_CLN_MOW); mow_anim(s, o, k);
    return 1;
}

/* 0x61F81 : les rangées suivantes du carré, chacune balayée dans son sens, bornées aux bords de la carte */
static void mow_rows(Sim *s, int i, int d0)
{
    Obj *o = &W->o[i];
    int f = o->mow_d & 3, p = (f + 1) & 3;
    for (int r = d0 + 1; r <= 5; r++) {
        int ax = o->mow_x + DX[p] * r, ay = o->mow_y + DY[p] * r, bx = ax + DX[f] * 5, by = ay + DY[f] * 5;
        if (f == 0 && o->mow_y < 6) by = 1;
        if (f == 1 && 64 - obj_tx(o) < 6) bx = 63;
        if (f == 2 && 0x3C - obj_ty(o) < 6) by = 59;
        if (f == 3 && o->mow_x < 6) bx = 1;
        int sx = DX[f], sy = DY[f];
        if (r & 1) { int tx = ax, ty = ay; ax = bx; ay = by; bx = tx; by = ty; sx = -sx; sy = -sy; }
        for (int x = ax, y = ay, n = 0; n < 8 && in_map(x, y) && x != 0 && x != 63; n++, x += sx, y += sy) {
            if (uncut_at(s, x, y)) {
                if (y > 0x3C) { mow_start(s, i); return; }
                if (mow_goto(s, i, x, y)) return;
            }
            if (x == bx && y == by) break;
        }
    }
    mow_start(s, i);
}

/* 0x61DE9 : plus loin dans la rangée (5 − c cases sur une rangée paire, c sur une impaire) */
static void mow_skip(Sim *s, int i, int c, int d)
{
    Obj *o = &W->o[i];
    int n = (d & 1) ? c : 5 - c, x = obj_tx(o), y = obj_ty(o), dir = o->dir & 3;
    if (dir == (o->mow_d & 3)) {                            /* 0x61CF1 : bord de la carte */
        if (dir == 0 && o->mow_y < 6) n = y;
        if (dir == 1 && 0x40 - x < 6) n = 0x40 - x;
        if (dir == 2 && 0x3D - y < 6) n = 0x3D - y;
        if (dir == 3 && o->mow_x < 6) n = x;
    }
    for (; n > 0; n--) {
        x += DX[dir]; y += DY[dir];
        if (uncut_at(s, x, y) && y < 0x3C && mow_goto(s, i, x, y)) return;
    }
    if (d == 5) mow_start(s, i); else mow_rows(s, i, d);
}

/* 0x617E0 (état 22) : sur une allée → balayer ; sur l'herbe → nouveau carré, vers la voisine la moins
   tondue ; ailleurs → marcher vers (32, 16) */
static void mow_start(Sim *s, int i)
{
    Obj *o = &W->o[i];
    int x = obj_tx(o), y = obj_ty(o), pr = in_map(x, y) ? s->r->props[W->map[y][x].type] : 1;
    if (pr & 0x1A) { o->state = S_CLN_WALK; o->steps = 0; walk_anim(s, o, o->dir & 3); return; }
    if (pr) { go_to(o, 32, 16, S_CLN_GOTO, S_CLN_START); walk_anim(s, o, (o->dir + 2) & 3); return; }   /* 0x617E0 : l'original reprend ensuite en 30 (tonte) sans
                                                                                                       choisir de carré (+0x64/+0x65 périmés) ; bug corrigé : on recommence en 22 */
    int best = 3, d = o->dir & 3;
    for (int k = 3; k >= 0; k--)
        if (grass_at(s, x + DX[k], y + DY[k]) && W->map[y + DY[k]][x + DX[k]].type < best) { d = k; best = W->map[y + DY[k]][x + DX[k]].type; }
    o->mow_x = (int16_t)x; o->mow_y = (int16_t)y; o->mow_d = (int16_t)d;
    o->state = S_CLN_MOW; o->steps = 0; mow_anim(s, o, d);
}

/* 0x619BF (état 30) : une image tous les 4 tops ; au centre de chaque case : sens du serpentin (0x61BEC),
   case suivante déjà rase ou pas de l'herbe → plus loin dans la rangée ou rangée suivante, puis on tond la case ;
   fin du carré (d = 5, c = 0) → un nouveau carré */
static void mow_state(Sim *s, int i)
{
    Obj *o = &W->o[i];
    if (!(W->ticks & 3)) o->frame = (int16_t)anim_next(s->anim, o->frame);
    if (o->steps > 0) {
        obj_move(s, i);
        if (--o->steps > 0) return;
        o->x = (o->x & ~255) | 128; o->y = (o->y & ~255) | 128; obj_place(s, i);
    }
    int c, d; mow_pos(o, &c, &d);
    int f = o->mow_d & 3, nd = c == 0 ? ((d & 1) ? (f + 1) & 3 : f) : c == 5 ? ((d & 1) ? (f + 2) & 3 : (f + 1) & 3) : ((d & 1) ? (f + 2) & 3 : f);
    if (nd != o->dir || o->anim != stype(s, o)->act + nd) mow_anim(s, o, nd);
    int x = obj_tx(o), y = obj_ty(o);
    /* Simplifié (même parcours à l'écran) : l'original prend aussi ce détour quand la case suivante n'a pas le bit +3 & 8 (presque
       toujours), puis y marche par l'état 34 : même parcours à l'écran */
    if (!uncut_at(s, x + DX[nd], y + DY[nd])) {
        if (!(d & 1)) { if (c == 5 || c == 4) mow_rows(s, i, d); else mow_skip(s, i, c, d); }
        else { if (c == 0 || c == 1) mow_rows(s, i, d); else mow_skip(s, i, c, d); }
    }
    mow_tile(s, o);
    if (o->state != S_CLN_MOW) return;
    if (d == 5 && c == 0) { mow_start(s, i); return; }
    o->steps = (int16_t)(256 / (o->speed ? o->speed : 16));
}

static void cleaner(Sim *s, int i)
{
    Obj *o = &W->o[i];
    switch (o->state) {
    case S_CLN_WALK: {
        o->count_a++;
        if (o->steps > 0) {
            obj_move(s, i); anim_step(s, o, 4);
            if (--o->steps > 0) return;
            o->x = (o->x & ~255) | 128; o->y = (o->y & ~255) | 128; obj_place(s, i);
        }
        int x = obj_tx(o), y = obj_ty(o);
        o->steps = (int16_t)(256 / o->speed);                /* 0x62FEA : posé avant le choix */
        if (o->rt_pick) { route_show(s, i); return; }   /* désigné : aperçu de sa tournée */
        if (o->route[0] != -1) {             /* 0x62FEA : une tournée est fixée → état 48, premier point */
            o->state = S_CLN_ROUTE; o->rt_i = 0; route_target(o, o->rt_i);
            return;
        }
        for (int d = 0; d < 4; d++) {        /* toilettes sales voisines */
            Tile *t = tile_at(s, x + DX[d], y + DY[d]);
            if (!t || !t->bld || W->o[t->bld].cls != CL_TOILET || W->o[t->bld].state != 2) continue;
            Obj *T = &W->o[t->bld];
            if (T->served > s->r->decor[T->model].qmax / 2) {
                o->bx = (int16_t)x; o->by = (int16_t)y; o->link = t->bld; o->rt_ret = S_CLN_WALK; o->bdir = o->dir;   /* +0x56/+0x57, +0x0D, +0x58 */
                walk_anim(s, o, d); o->state = S_CLN_TOILGO;
                return;
            }
        }
        int d = cleaner_dir(s, o, x, y);
        if (d < 0) { o->state = S_CLN_OFF; o->steps = 0; return; }
        walk_anim(s, o, d);                  /* MSTA[0x17E / 2 + sens] : l'animation repart du début */
        if (W->map[y][x].flags & TF_DIRT) {   /* 0x6386F : état 28, image = la suivante de la 1re de l'anim 300 ; le pas est déjà choisi */
            o->saved = S_CLN_WALK; o->state = S_CLN_SWEEP; obj_set_anim(s, o, 300); o->frame = (int16_t)anim_next(s->anim, o->frame);
        }
        return;
    }
    case S_CLN_START: mow_start(s, i); return;
    case S_CLN_MOW: mow_state(s, i); return;
    case S_CLN_SWEEP:                    /* 0x638EF : une image par top ; fini quand on retombe sur l'image de début (+5 & 1) */
        o->frame = (int16_t)anim_next(s->anim, o->frame);
        if (frame_is_last(s, o->frame)) {
            Tile *t = tile_at(s, obj_tx(o), obj_ty(o));
            static const int8_t BITS[8] = { 0, 1, 1, 2, 1, 2, 2, 3 };
            if (t) { P->dirt -= BITS[t->flags & 7]; if (P->dirt < 0) P->dirt = 0; t->flags &= (uint8_t)~TF_DIRT; }
            o->count_b++;
            o->state = o->saved; walk_anim(s, o, o->dir);
            if (o->rt_pick) { route_show(s, i); o->steps = 0; }   /* 0x638EF : désigné pendant le ramassage */
        }
        return;
    case S_CLN_OFF: {                  /* 0x62CBB : la case d'allée, de file ou d'entrée (& 0x1A) la plus proche, en
                                          losange (pas en diagonale, 2 côtés par tour, ≤ 40 tours), index 0x42..0xE7F
                                          (lignes 1 à 57) ; rien → (32, 56) puis on recommence */
        static const int8_t PAIR[8] = { 1, 0, 1, 2, 3, 2, 3, 0 };   /* 0x62CB3 */
        int x = obj_tx(o), y = obj_ty(o), c = o->dir & 3, p = y * 64 + x + OFF4[(c - 1) & 3];
        for (int r = 1; r <= 40; r++) {
            for (int leg = 2; leg; leg--) {
                for (int k = r; k; k--) {
                    if (p > 0x41 && p < 0xE80 && (props_i(s, p) & 0x1A)) {
                        go_to(o, p & 63, p >> 6, S_CLN_GOTO, S_CLN_WALK); walk_anim(s, o, o->dir & 3); return;
                    }
                    p += OFF4[PAIR[c * 2]] + OFF4[PAIR[c * 2 + 1]];
                }
                c = (c + 1) & 3;
            }
        }
        go_to(o, 32, 56, S_CLN_GOTO, S_CLN_OFF);
        return;
    }
    case S_CLN_GOTO: {
        o->count_a++;
        int k = staff_walk(s, i, 50, MASK_ARTIST);
        if (k > 0) { o->state = o->saved; o->steps = 0; if (o->state == S_CLN_MOW) mow_anim(s, o, o->dir & 3); }
        else if (k < 0) mow_start(s, i);       /* 0x629DB / 0x62B9C : chemin impossible → 0x617E0 */
        return;
    }
    case S_CLN_TOILGO:                   /* 0x6369E (état 0x26) : un pas vers la case des toilettes, image suivante tous les
                                            4 tops ; au bout : état 0x28, au centre de la case (0x80, 0x80) ; si c'est bien
                                            une toilette (état 2) : attente = utilisations × 8 + +0x31 du modèle × 2,
                                            K+0x84 −= utilisations, compteur remis à 0 tout de suite */
        if (o->steps > 0) { obj_move(s, i); anim_step(s, o, 4); if (--o->steps > 0) return; }
        o->state = S_CLN_TOILET; o->timer = 0;
        o->x = (o->x & ~255) | 128; o->y = (o->y & ~255) | 128; obj_place(s, i);
        {
            Tile *t = tile_at(s, obj_tx(o), obj_ty(o));
            Obj *T = t && t->bld ? &W->o[t->bld] : NULL;
            if (T && T->cls == CL_TOILET && T->state == 2) {
                o->timer = (int16_t)(T->served * 8 + 2 * s->r->decor[T->model].dur);
                P->toilet_use -= T->served; if (P->toilet_use < 0) P->toilet_use = 0; T->served = 0;
            }
        }
        return;
    case S_CLN_TOILET:                   /* 0x63803 (état 0x28) : il est dans les toilettes, pas dessiné (0x1E9A7 ne connaît pas
                                            l'état 0x28) ; au bout : sens d'avant (+0x58), état 0x22 vers la case de départ */
        if (--o->timer > 0) return;
        o->timer = 0; o->link = 0;
        walk_anim(s, o, o->bdir & 3);
        go_to(o, o->bx, o->by, S_CLN_GOTO, o->rt_ret == S_CLN_ROUTE ? S_CLN_ROUTE : S_CLN_WALK);
        return;
    case S_CLN_ROUTE: {                  /* 0x63A85 : il suit sa tournée, point après point, en ramassant au passage */
        o->count_a++;
        if (o->steps > 0) { obj_move(s, i); anim_step(s, o, 4); }
        if (--o->steps >= 1) return;
        int x = obj_tx(o), y = obj_ty(o);
        for (int d = 0; d < 4; d++) {        /* toilettes sales voisines : il y entre, puis reprend la tournée */
            Tile *t = tile_at(s, x + DX[d], y + DY[d]);
            if (!t || !t->bld || W->o[t->bld].cls != CL_TOILET || W->o[t->bld].state != 2) continue;
            Obj *T = &W->o[t->bld];
            if (T->served > s->r->decor[T->model].qmax / 2) {
                o->bx = (int16_t)x; o->by = (int16_t)y; o->link = t->bld; o->rt_ret = S_CLN_ROUTE; o->bdir = o->dir;
                walk_anim(s, o, d); o->steps = (int16_t)(256 / o->speed); o->state = S_CLN_TOILGO;
                return;
            }
        }
        if (o->rt_pick) { route_show(s, i); o->steps = (int16_t)(256 / o->speed); return; }
        int d = pathfind(s, i, 0x32, MASK_PATHS);
        if (d < 0 || d > 3) {                /* point atteint (ou inaccessible) : le suivant */
            o->rt_i++;
            if (o->rt_i >= 8 || o->route[o->rt_i] == -1) {
                o->rt_i = 0;
                if (o->route[0] == -1) { o->state = S_CLN_WALK; o->steps = (int16_t)(256 / o->speed); }
                else route_target(o, o->rt_i);
            } else route_target(o, o->rt_i);
        } else {
            o->steps = (int16_t)(256 / o->speed);
            walk_anim(s, o, d);
        }
        Tile *t = tile_at(s, x, y);
        if (t && (t->flags & TF_DIRT) && o->state == S_CLN_ROUTE) {   /* 0x6386F */
            o->saved = S_CLN_ROUTE; o->state = S_CLN_SWEEP; obj_set_anim(s, o, 300); o->frame = (int16_t)anim_next(s->anim, o->frame);
        }
        return;
    }
    case S_CLN_SHOW: case S_CLN_EDIT: case S_CLN_BACK: {   /* 0x64641 : désigné, il parcourt sa tournée en courant (vitesse 0x80)
                                                              pour la montrer ; lâché, il revient à sa place (état 50) */
        o->frame = (int16_t)anim_next(s->anim, o->frame);
        if (o->steps > 0) obj_move(s, i);
        if (--o->steps >= 1) return;
        o->x = (o->x & ~255) | 128; o->y = (o->y & ~255) | 128; obj_place(s, i);
        if (!W->route_edit && o->state == S_CLN_EDIT) o->state = S_CLN_SHOW;
        if (W->sel_obj != i) { o->gx = o->rt_x; o->gy = o->rt_y; o->detour = 0; o->state = S_CLN_BACK; }
        if (o->state == S_CLN_BACK && obj_tx(o) == o->gx && obj_ty(o) == o->gy) {
            o->state = o->saved; o->speed = 0x10; o->steps = 0;
            walk_anim(s, o, o->bdir);
            return;
        }
        o->speed = 0x80;
        int d = pathfind(s, i, 0x32, MASK_PATHS);
        if (d < 0 || d > 3) {
            if (d == 4) o->rt_shown = o->rt_j;
            o->rt_j++;
            if (o->rt_j >= 8 || o->route[o->rt_j] == -1) {
                o->rt_j = 0;
                if (o->route[0] == -1) { o->speed = 0; o->steps = 0x10; }
                else route_target(o, o->rt_j);
            } else route_target(o, o->rt_j);
        } else {
            o->steps = (int16_t)(256 / o->speed);
            walk_anim(s, o, d);
        }
        return;
    }
    default: o->state = S_CLN_WALK; return;
    }
}

/* 0x64387, bouton 0x10 : le joueur désigne l'employé. En marche (24), ramassage (28) ou tournée (48) : il passera en
   aperçu au prochain pas (+5 |= 2) ; déjà en aperçu ou en tracé : il retourne à sa place (état 50). */
void staff_select(Sim *s, int i)
{
    Obj *o = &W->o[i];
    if (o->cls != CL_STAFF || stype(s, o)->cat != SC_CLEANER) return;
    if (o->state == S_CLN_WALK || o->state == S_CLN_SWEEP || o->state == S_CLN_ROUTE) o->rt_pick = 1;
}

/* 0x64387(0x10) en entier : en marche, ramassage ou tournée → aperçu au prochain pas (staff_select) ; en aperçu ou en
   tracé → retour au travail : outil d'avant (0xD6626), cible = case de retour (+0xAE / +0xAF), +5 &= 0xCF, état 0x32,
   et une tournée d'un seul point est effacée */
void staff_designate(Sim *s, int i)
{
    Obj *o = &W->o[i];
    if (o->cls != CL_STAFF) return;
    if (o->state == S_CLN_SHOW || o->state == S_CLN_EDIT) {
        W->route_edit = 0;
        o->gx = o->rt_x; o->gy = o->rt_y; o->detour = 0; o->state = S_CLN_BACK;
        if (o->route[1] == -1) o->route[0] = -1;
    } else staff_select(s, i);
}

/* 0x348ED (ordre 0x22) : l'employé tenu par la pince est reposé au centre de la case et repart comme à l'embauche
   (sens 0, animation de repos du type +0x28, état et état suivant = état initial +0x2C, +0x20 = 400, pas = 0).
   L'original remet aussi la vitesse +0x13 à 0x10, ce qui perd les gains de la recherche (domaine 3) : on garde
   la vitesse de son type (bug d'origine corrigé). +0xE = 2 n'a pas d'équivalent dans le remake. */
void staff_drop(Sim *s, int i, int x, int y)
{
    Obj *o = &W->o[i];
    if (o->cls != CL_STAFF || !in_map(x, y)) return;
    const StaffType *st = stype(s, o);
    o->dir = 0; obj_set_anim(s, o, st->idle);
    o->state = o->saved = (uint8_t)st->init;
    o->speed = W->st_level[o->type] ? W->st_level[o->type] : 16;
    o->since = 400; o->steps = 0; o->detour = 0;
    obj_center(s, i, x, y);
}

/* 0x20FF5, outil 0x15 : clic sur une attraction, le mécanicien choisi (classe 8, état 8) y part (+0x16 = attraction,
   état 0x12, animation 0x17C / 2). Contrairement à 0x3302A, l'attraction n'est pas réservée. */
int staff_send(Sim *s, int i, int ri)
{
    Obj *o = &W->o[i];
    if (o->cls != CL_STAFF || o->state != S_MEC_IDLE || ri <= 0 || W->o[ri].cls != CL_RIDE) return 0;
    o->link = (int16_t)ri; o->state = S_MEC_GO; obj_set_anim(s, o, 190);
    return 1;
}

void staff_route_edit(Sim *s, int i)       /* bouton 0x15 */
{
    Obj *o = &W->o[i];
    if (o->cls != CL_STAFF) return;
    if (o->state == S_CLN_SHOW) { o->state = S_CLN_EDIT; W->route_edit = 1; }
    else if (o->state == S_CLN_EDIT) { o->state = S_CLN_SHOW; W->route_edit = 0; }
}

void staff_route_clear(Sim *s, int i)      /* bouton 0x11 */
{
    Obj *o = &W->o[i];
    if (o->cls != CL_STAFF || (o->state != S_CLN_SHOW && o->state != S_CLN_EDIT)) return;
    o->state = S_CLN_SHOW; W->route_edit = 0;
    for (int k = 0; k < 8; k++) o->route[k] = -1;
    o->rt_i = 0; o->gx = o->rt_x; o->gy = o->rt_y;
}

/* 0x64CF5 : un clic en mode tracé. Case d'allée, de file ou d'entrée (propriétés & 0x1A) → premier emplacement
   libre ; au huitième point le tracé s'arrête tout seul. */
int staff_route_add(Sim *s, int i, int x, int y)
{
    Obj *o = &W->o[i];
    if (o->cls != CL_STAFF || o->state != S_CLN_EDIT || !in_map(x, y) || !(props_at(s, x, y) & 0x1A)) return 0;
    int k;
    for (k = 0; k < 8; k++) if (o->route[k] == -1) { o->route[k] = (int16_t)(x + y * 64); break; }
    if (k > 6) { o->state = S_CLN_SHOW; W->route_edit = 0; }
    return k < 8;
}

/* 0x64940 / 0x64AC7 : les cases de la tournée, de point en point, en faisant marcher le chercheur de chemin de
   l'employé lui-même (position et cible prêtées puis rendues). Renvoie le nombre de cases. */
int staff_route_path(Sim *s, int i, int16_t *tiles, int max)
{
    Obj *o = &W->o[i];
    int n = 0;
    if (o->cls != CL_STAFF || o->route[0] == -1) return 0;
    Obj keep = *o;
    int k = o->rt_shown < 8 && o->route[o->rt_shown] != -1 ? o->rt_shown : 0, start = k;
    int from = o->route[k];
    do {
        k++;
        if (k >= 8 || o->route[k] == -1) k = 0;
        int to = o->route[k];
        if (from == to) { if (n < max) tiles[n++] = (int16_t)from; }
        else {
            int cx = from % 64, cy = from / 64;
            o->x = (cx << 8) | 128; o->y = (cy << 8) | 128; o->gx = (int16_t)(to % 64); o->gy = (int16_t)(to / 64); o->detour = 0;
            for (int guard = 0; guard < 400; guard++) {
                int d = pathfind(s, i, 0x32, MASK_PATHS);
                if (d < 0 || d > 3) break;
                if (n < max) tiles[n++] = (int16_t)(cx + cy * 64);
                o->dir = (int16_t)d;
                cx += DX[d]; cy += DY[d];
                o->x = (cx << 8) | 128; o->y = (cy << 8) | 128;
            }
            if (n < max) tiles[n++] = (int16_t)(cx + cy * 64);
        }
        from = to;
    } while (k != start);
    *o = keep;
    return n;
}

/* ------------------------------------------------------------------ garde */

/* 0x3436C : sa case et les 4 voisines (0xB4928) ; un intrus (classe 0x1A) qui a fait un mauvais coup (+5 & 2,
   ici flags & 4), sauf aux états 1 (arrivée), 7 (expulsé) et 8 (déjà emmené) : il est arrêté et suit le garde
   (état 8, +0x61 = garde, chaîné par +0x1E) ; le garde l'emmène à l'arrêt de bus (B+0x2CA) : état 54, reprise 56.
   Case de retour (+0x4D) : celle de la première arrestation. Un seul par appel ; renvoie 1. */
static int guard_arrest(Sim *s, int i)
{
    Obj *o = &W->o[i];
    int x = obj_tx(o), y = obj_ty(o);
    static const int8_t OX[5] = { 0, 0, 1, 0, -1 }, OY[5] = { 0, -1, 0, 1, 0 };
    for (int k = 0; k < 5; k++) {
        if (!in_map(x + OX[k], y + OY[k])) continue;
        for (int q = W->map[y + OY[k]][x + OX[k]].occ; q; q = W->o[q].tnext) {
            Obj *v = &W->o[q];
            if (v->cls != CL_INTRUDER || v->state == 7 || v->state == 1 || v->state == 8 || !(v->flags & 4)) continue;
            o->gx = W->stop_x; o->gy = W->stop_y; o->detour = 0;      /* B+0x2CA = la case de l'arrêt (0x18BC0) */
            o->state = S_GRD_WALK; o->saved = S_GRD_EXPEL; o->steps = 0;
            walk_anim(s, o, o->dir & 3);
            v->next = o->follower; v->state = 8; v->link = (int16_t)i; o->follower = (int16_t)q;
            if (o->rt_x == 0) o->rt_x = (int16_t)(y * 64 + x);
            return 1;
        }
    }
    return 0;
}

static void guard_idle_anim(Sim *s, Obj *o) { obj_set_anim(s, o, stype(s, o)->idle + (o->dir & 3)); }

static void guard(Sim *s, int i)
{
    Obj *o = &W->o[i];
    switch (o->state) {
    case S_GRD_IDLE:                     /* 0x34149 : posté ; image tous les 6 tops */
        if (W->ticks % 6 == 0) o->frame = (int16_t)anim_next(s->anim, o->frame);
        if (--o->steps < 1) {            /* fin de la période (+0x20) : il regarde devant lui, 1 à 5 cases, jusqu'au premier obstacle */
            o->steps = 0;
            int d = o->dir & 3, x = obj_tx(o) + DX[d], y = obj_ty(o) + DY[d], n = (int)(rnd(s, 0x8000) % 5) + 1;
            while (n && in_map(x, y) && !(s->r->props[W->map[y][x].type] & 0x39C5)) {
                if (first_on(s, x, y, CL_INTRUDER)) {
                    o->gx = (int16_t)x; o->gy = (int16_t)y; o->detour = 0;
                    o->state = S_GRD_WALK; o->saved = S_GRD_IDLE; o->steps = 0;
                    walk_anim(s, o, d);
                    return;
                }
                n--; x += DX[d]; y += DY[d];
            }
            o->steps = o->timer;
        }
        {   /* quatre fois par période, il se tourne d'un quart (au hasard à gauche ou à droite) */
            int q = o->timer >> 2;
            if (q > 0 && (unsigned)(int)o->steps % (unsigned)q == 0) {
                o->dir = (int16_t)((o->dir + ((rnd(s, 0x8000) & 1) ? 1 : -1)) & 3);
                guard_idle_anim(s, o);
            }
        }
        guard_arrest(s, i);
        return;
    case S_GRD_WALK: {                   /* 0x3455A : vers la cible ; à chaque case, l'arrestation d'abord (même en emmenant) */
        if (o->steps > 0) { if (!(W->ticks & 3)) o->frame = (int16_t)anim_next(s->anim, o->frame); obj_move(s, i); }
        if (--o->steps >= 1) return;
        if (guard_arrest(s, i)) return;
        int d = pathfind(s, i, 0x32, MASK_ARTIST);
        if (d < 0 || d == 4) {
            o->state = o->saved; guard_idle_anim(s, o);
            o->timer = 400; o->steps = 400;
            return;
        }
        o->steps = (int16_t)(256 / (o->speed ? o->speed : 16));
        walk_anim(s, o, d);
        return;
    }
    case S_GRD_EXPEL: {                  /* 0x34728 : chaque intrus emmené → état 7, posé au centre de la première voisine
                                            bloquée (& 0x39C5 : la route) ; le garde retourne à sa case de retour (+0x4D) */
        int x = obj_tx(o), y = obj_ty(o);
        for (int q = o->follower; q; ) {
            Obj *v = &W->o[q]; int nx = v->next;
            v->state = 7; v->next = 0; v->link = 0;
            /* l'original prend l'animation 0xB537C de la ligne du GARDE (+0x59 du garde) : moto d'un autre intrus.
               Bug d'origine corrigé : celle de l'intrus */
            obj_set_anim(s, v, s->r->intruder_anim[v->type & 3][1]);
            for (int d = 0; d < 4; d++)
                if (in_map(x + DX[d], y + DY[d]) && (s->r->props[W->map[y + DY[d]][x + DX[d]].type] & 0x39C5)) {
                    obj_center(s, q, x + DX[d], y + DY[d]);
                    break;
                }
            q = nx;
        }
        o->follower = 0;
        o->gx = (int16_t)(o->rt_x % 64); o->gy = (int16_t)(o->rt_x / 64); o->detour = 0;
        o->state = S_GRD_WALK; o->saved = S_GRD_IDLE; o->steps = 0; o->rt_x = 0;
        return;
    }
    default: o->state = S_GRD_IDLE; return;
    }
}

void staff_tick(Sim *s, int i)
{
    Obj *o = &W->o[i];
    if (o->state == S_HELD) return;                   /* 0x21681 : l'état 0x2A saute directement à la fin */
    if (o->state == S_STRIKE_GO || o->state == S_STRIKE || o->state == S_STRIKE_BACK) { strike_tick(s, i); return; }
    switch (stype(s, o)->cat) {
    case SC_ARTIST: artist(s, i); break;
    case SC_MECHANIC: mechanic(s, i); break;
    case SC_CLEANER: cleaner(s, i); break;
    case SC_GUARD: guard(s, i); break;
    }
}

/* ------------------------------------------------------------------ intrus */

/* 0x4C592 : un intrus en (63, 61) au centre, vitesse 0x10, sens 3 (ouest), état 1, type donné, animation 0xB537C */
static int intruder_new(Sim *s, int type)
{
    int i = obj_new(s, CL_INTRUDER);
    if (!i) return 0;
    Obj *o = &W->o[i];
    o->type = (int16_t)type; o->state = 1; o->speed = 16; o->dir = 3; o->steps = 16; o->flags = 0;
    obj_center(s, i, 63, 61);
    obj_set_anim(s, o, s->r->intruder_anim[type & 3][1]);
    P->intruders++;                                   /* K+0x52 */
    return i;
}

/* 0x12B1F (toutes les 64 tops après 24 000) : si horloge − B+0x690 > 12 000, horloge > 48 000 et K+0x52 < 4 :
   R = réputation − gardes − intrus − décors / 8 − lacs + (K+0x97) / 8 + prix d'entrée / 32, borné 32..256 ;
   hasard(512) ≤ R → un intrus, puis jusqu'à 16 tirages hasard(1024) ≤ R tant qu'il y en a moins de 4 ce coup-ci.
   K+0x97 = usure moyenne des attractions (0x68E34 : Σ +0x2E / P+0x82), calculée ici au moment du tirage. */
void intruders_spawn(Sim *s)
{
    if (W->clock <= 48000 || W->clock - P->last_intruders <= 12000 || P->intruders >= 4) return;
    int32_t wear = 0; int nr = 0;
    for (int i = 1; i < MAX_OBJ; i++) if (W->o[i].cls == CL_RIDE) { wear += W->o[i].wear; nr++; }
    int R = P->rep - P->guards - P->intruders - (P->ndecor >> 3) - P->lakes + (nr ? wear / nr : 0) / 8 + P->entry_price / 32;
    if (R > 256) R = 256;
    if (R < 32) R = 32;
    if ((int)(rnd(s, 0x8000) % 0x200) <= R && P->mode != 0) {
        intruder_new(s, (int)(rnd(s, 0x8000) % 4));
        for (int k = 0, n = 1; k < 16 && n < 4; k++)
            if ((int)(rnd(s, 0x8000) % 0x400) <= R) { intruder_new(s, (int)(rnd(s, 0x8000) % 4)); n++; }
    }
    P->last_intruders = W->clock;                    /* B+0x690 */
}

static void intruder_gone(Sim *s, int i) { if (P->intruders > 0) P->intruders--; obj_free(s, i); }

/* +5 & 2 de l'original (« a fait un mauvais coup », que le garde repère) = flags & 4 ici */
#define I_CRIME 4
static int i_steps(const Obj *o) { return o->speed ? 256 / o->speed : 16; }
static void i_walk_anim(Sim *s, Obj *o) { obj_set_anim(s, o, s->r->intruder_anim[o->type & 3][0] + (o->dir & 3)); }
static void i_move(Sim *s, int i) { Obj *o = &W->o[i]; o->x += DX[o->dir & 3] * o->speed; o->y += DY[o->dir & 3] * o->speed; obj_place(s, i); }
static void i_anim4(Sim *s, Obj *o) { if (!(W->clock & 3)) o->frame = (int16_t)anim_next(s->anim, o->frame); }
static int first_on(Sim *s, int x, int y, int cls)       /* 0x204B9 : premier objet de la classe sur la case */
{
    if (!in_map(x, y)) return 0;
    for (int q = W->map[y][x].occ; q; q = W->o[q].tnext) if (W->o[q].cls == cls) return q;
    return 0;
}
static int i_props(Sim *s, int x, int y) { return in_map(x, y) ? s->r->props[W->map[y][x].type] : 0; }
static void i_lost(Sim *s, Obj *o)                         /* état 6, but au hasard à ±3 */
{
    o->gx = (int16_t)(obj_tx(o) + (int)(rnd(s, 0x8000) % 7) - 3);
    o->gy = (int16_t)(obj_ty(o) + (int)(rnd(s, 0x8000) % 7) - 3);
    o->detour = 0; o->state = 6; o->steps = 0; i_walk_anim(s, o);
}

void intruder_tick(Sim *s, int i)
{
    Obj *o = &W->o[i];
    const int16_t *A = s->r->intruder_anim[o->type & 3];
    switch (o->state) {
    case 1: {                                   /* 0x4C696 : longe la route vers l'ouest ; à chaque case le bruit 0x2D */
        o->frame = (int16_t)anim_next(s->anim, o->frame);
        i_move(s, i);
        if (--o->steps >= 1) return;
        sfx_at(s, SFX_THUG, obj_tx(o), obj_ty(o));
        int x = obj_tx(o), y = obj_ty(o);
        if (x <= 0) { intruder_gone(s, i); return; }
        o->steps = (int16_t)i_steps(o);
        for (int d = 0; d < 4; d++)
            if (in_map(x + DX[d], y + DY[d]) && W->map[y + DY[d]][x + DX[d]].type == T_BUSSTOP) {
                o->state = 2; o->bx = (int16_t)(x + DX[d]); o->by = (int16_t)(y + DY[d]);   /* +0x4D */
                obj_set_anim(s, o, A[2]);
                return;
            }
        return;
    }
    case 2:                                     /* 0x4C864 : escalade de l'arrêt (3 tops sur 4), puis une allée voisine */
        if (!(W->clock & 3)) return;
        o->frame = (int16_t)anim_next(s->anim, o->frame);
        if (!frame_is_last(s, o->frame)) return;
        obj_center(s, i, o->bx, o->by);
        for (int d = 0; d < 4; d++)
            if (i_props(s, o->bx + DX[d], o->by + DY[d]) & TP_PATH) {
                o->state = 3; o->steps = (int16_t)i_steps(o); o->dir = (int16_t)d; i_walk_anim(s, o);
                return;
            }
        return;
    case 3: {                                   /* 0x4C9DD : erre dans les allées */
        if (o->steps > 0) { i_anim4(s, o); i_move(s, i); }
        if (--o->steps >= 1) return;
        int dir = o->dir & 3, back = (dir + 2) & 3, x = obj_tx(o), y = obj_ty(o);
        o->steps = (int16_t)i_steps(o);
        if (!(i_props(s, x, y) & TP_PATH)) { i_lost(s, o); return; }
        {   /* un artiste sur la case (et pas déjà blessé, état 0x3F) : il est agressé */
            int a = first_on(s, x, y, CL_STAFF);
            if (a && s->r->staff[W->o[a].type].hurt && W->o[a].state != S_ART_HURT) {
                Obj *v = &W->o[a];
                o->saved = o->state;
                v->state = S_ART_HURT; v->timer = 2000; obj_set_anim(s, v, s->r->staff[v->type].hurt);
                o->link = (int16_t)a; o->state = 10; o->steps = 200; obj_set_anim(s, o, A[4]); o->flags |= I_CRIME;
            }
        }
        for (int d = 0; d < 4; d++) {
            if (d == back) continue;
            int nx = x + DX[d], ny = y + DY[d], pr = i_props(s, nx, ny);
            if (!(pr & TP_SHOP) || P->mode != 2) {
                if (pr & TP_QEND) {                     /* bout de file d'une attraction peu usée : sabotage (état 4) */
                    int r = queue_ride_at(s, nx, ny);
                    if (r && W->o[r].wear < 0x28) {
                        o->state = 4; o->flags |= I_CRIME;
                        if (d != dir) { o->dir = (int16_t)d; i_walk_anim(s, o); }
                        o->x = (o->x & ~255) | 128; o->y = (o->y & ~255) | 128; obj_place(s, i);
                        return;
                    }
                }
            } else {                                    /* boutique avec un stock non vide (mode Business) : vol (état 9) */
                int b = first_on(s, nx, ny, CL_SHOP);
                int st = b ? s->r->shop[W->o[b].model].stock : -1;
                if (b && st >= 0 && st < NSTOCK && P->stock[st].qty != 0) {
                    o->bx = W->o[b].ax; o->by = W->o[b].ay;  /* +0x49 */
                    o->state = 9; o->saved = 9; o->gx = (int16_t)x; o->gy = (int16_t)y; o->bdir = (int16_t)dir;
                    o->flags |= I_CRIME;
                    if (d != dir) { o->dir = (int16_t)d; i_walk_anim(s, o); }
                    return;
                }
            }
        }
        if (o->state == 10) return;                 /* bagarre : l'original repassait ici l'image de marche (bug corrigé) */
        int sh = s->r->shape[W->map[y][x].type] & 63, ex = s->r->exits[sh] & 15;
        if (!ex) { i_lost(s, o); return; }
        int nd = s->r->forced[ex * 4 + dir];
        if (nd < 0) {                               /* tirage parmi les sorties sauf l'arrière (0xB533A = −1) */
            int opts = ex & ~(1 << back), cand[4], n = 0;
            for (int d = 0; d < 4; d++) if (opts & (1 << d)) cand[n++] = d;
            if (!n) nd = back;
            else {
                int k = n & (int)rnd(s, 0x8000);
                if (k > n - 1) k = n / 2;
                int c = cand[k]; nd = c;
                if (dir != c) {                         /* tel quel : la table des sorties est lue avec les PROPRIÉTÉS de la voisine */
                    int pc = i_props(s, x + DX[c], y + DY[c]), ec = pc < 64 ? s->r->exits[pc] : 0;
                    if (!(opts & (1 << dir))) {
                        if ((ec & (1 << back)) && !(ec & (1 << c)) && (rnd(s, 0x8000) & 4)) nd = (c + 2) & 3;
                    } else if ((ec & (1 << back)) && (rnd(s, 0x8000) & 4)) nd = dir;
                }
            }
        }
        o->dir = (int16_t)(nd & 3); i_walk_anim(s, o);
        {   /* vol à la tire : le premier visiteur de la case perd un quart de son argent ; s'il avait des objets, il les perd */
            int q = first_on(s, x, y, CL_PEEP);
            if (q) {
                Obj *v = &W->o[q];
                v->money -= v->money >> 2;
                if (v->owned) {
                    sfx_at(s, SFX_CRY, x, y);            /* 0x80FE0(0, 0x2F) */
                    v->seen = 0;
                    if (v->state != P_PAUSE && v->state != P_FPAUSE) v->resume = v->state;
                    v->dir = v->dir; v->pause_cd = 32; v->state = P_PAUSE; v->timer = 32;
                    obj_set_anim(s, v, s->r->peep_anim[v->type & 7][9]);
                    v->owned = 0; v->carry_anim = 0;
                    v->happy = (int16_t)clamp16(v->happy - ((int)(rnd(s, 0x8000) % 0x40) + 100));
                    o->flags |= I_CRIME;
                }
            }
        }
        return;
    }
    case 4: {                                   /* 0x4D1CA : remonte la file jusqu'au guichet, puis redescend */
        if ((o->x & 255) == 128 && (o->y & 255) == 128) {
            if (o->flags & I_CRIME) o->flags &= ~I_CRIME;
            else {
                int x = obj_tx(o), y = obj_ty(o), dir = o->dir & 3;
                if (!(i_props(s, x, y) & TP_QUEUE)) { i_lost(s, o); return; }
                int sh = s->r->shape[W->map[y][x].type], ex = sh < 32 ? s->r->qx[sh] & 15 : 0;
                int m = ex & ~(1 << ((dir + 2) & 3)), nd;
                if (m == ex) {
                    if (m & (1 << dir)) nd = 1 << dir;
                    else { nd = m & (int)rnd(s, 0x8000); if (!nd) nd = m; }
                } else if (m == 0) {                    /* bout de file : une allée voisine, en tournant depuis le sens actuel */
                    for (int k = 0, d = dir; k < 4; k++, d = (d + 1) & 3)
                        if (i_props(s, x + DX[d], y + DY[d]) & TP_PATH) {
                            o->state = 3; o->steps = (int16_t)i_steps(o); o->dir = (int16_t)d; i_walk_anim(s, o);
                            return;
                        }
                    nd = ex;
                } else {
                    int qd = s->r->qdir[m & 15] & 3;
                    if (!(i_props(s, x + DX[qd], y + DY[qd]) & TP_QUEUE)) {
                        nd = ex & ~m;
                        int dr = first_on(s, x + DX[qd], y + DY[qd], CL_DOOR);
                        if (dr && W->o[dr].link > 0 && W->o[W->o[dr].link].cls == CL_RIDE && W->o[W->o[dr].link].wear < 0x28) {
                            o->dir = (int16_t)(s->r->tr_pick[nd & 15] & 3); i_walk_anim(s, o);
                            o->state = 5; o->link = W->o[dr].link;
                            return;
                        }
                    } else nd = m;
                }
                o->dir = (int16_t)(s->r->tr_pick[nd & 15] & 3); i_walk_anim(s, o);
            }
        }
        i_anim4(s, o); i_move(s, i);
        return;
    }
    case 5: {                                   /* 0x4D644 : usure + 1 par top jusqu'à 40, puis l'état 4 */
        Obj *r = &W->o[o->link];
        o->flags |= I_CRIME;
        if (r->cls != CL_RIDE || r->wear > 0x27) o->state = 4;
        else r->wear++;
        return;
    }
    case 6: {                                   /* 0x4D69C : perdu, chemin (portée 0x32, masque 0x39CD) vers un but proche */
        o->frame = (int16_t)anim_next(s->anim, o->frame);
        if (--o->steps < 1) {
            o->steps = (int16_t)i_steps(o);
            o->x = (o->x & ~255) | 128; o->y = (o->y & ~255) | 128; obj_place(s, i);
            int d = pathfind(s, i, 0x32, MASK_PEEP);
            if (d == 4 || d < 0) {
                o->gx = (int16_t)(obj_tx(o) + (int)(rnd(s, 0x8000) % 7) - 3);
                o->gy = (int16_t)(obj_ty(o) + (int)(rnd(s, 0x8000) % 7) - 3);
                o->detour = 0; o->steps = 1;
                return;
            }
            if (i_props(s, obj_tx(o), obj_ty(o)) & TP_PATH) { o->steps = 0; o->state = 3; return; }
            o->dir = (int16_t)d; i_walk_anim(s, o);
        }
        i_move(s, i);
        return;
    }
    case 7:                                     /* 0x4DA0C : expulsé, fin de l'animation → état 1 vers l'ouest */
        if (!(W->clock & 3)) return;
        o->frame = (int16_t)anim_next(s->anim, o->frame);
        if (!frame_is_last(s, o->frame)) return;
        o->steps = (int16_t)i_steps(o); o->dir = 3; obj_set_anim(s, o, A[1]); o->state = 1;
        return;
    case 8: {                                   /* 0x4D88D : suit le garde (+0x61) à sa vitesse */
        Obj *g = &W->o[o->link];
        if (g->cls != CL_STAFF) { o->state = 3; o->steps = 0; return; }
        i_anim4(s, o); i_move(s, i);
        if (--o->steps < 1) {
            o->x = (o->x & ~255) | 128; o->y = (o->y & ~255) | 128; obj_place(s, i);
            o->gx = (int16_t)obj_tx(g); o->gy = (int16_t)obj_ty(g); o->detour = 0;
            o->speed = g->speed ? g->speed : 16;
            o->steps = (int16_t)i_steps(o);
            int d = pathfind(s, i, 0x32, MASK_ARTIST);
            if (d >= 0 && d < 4) { o->dir = (int16_t)d; i_walk_anim(s, o); }
        }
        return;
    }
    case 9: {                                   /* 0x4DAD1 : va à la boutique (+0x49) par l'axe le plus long, vole, revient */
        i_anim4(s, o); i_move(s, i);
        if (--o->steps >= 1) return;
        o->steps = (int16_t)i_steps(o);
        int dx = o->bx - obj_tx(o), dy = o->by - obj_ty(o);
        if (abs(dy) < abs(dx)) o->dir = dx < 1 ? 3 : 1;
        else if (dy == 0) {
            if (o->bx == o->gx && o->by == o->gy) { o->state = 3; o->dir = o->bdir; i_walk_anim(s, o); }
            else {
                int b = first_on(s, obj_tx(o), obj_ty(o), CL_SHOP);
                o->bx = o->gx; o->by = o->gy;
                if (b) { int st = s->r->shop[W->o[b].model].stock; if (st >= 0 && st < NSTOCK) P->stock[st].qty >>= 2; }
            }
            return;
        } else o->dir = dy < 1 ? 0 : 2;
        i_walk_anim(s, o);
        return;
    }
    case 10:                                    /* 0x4DD81 : bagarre, puis l'état d'avant */
        i_anim4(s, o);
        if (--o->steps < 1) { o->state = o->saved; o->steps = 0; i_walk_anim(s, o); }
        return;
    default: o->state = 3; return;
    }
}

/* 0x3302A (bouton « réparer » de la fiche, 0x0F) : le mécanicien inactif (état 8) le plus proche de l'attraction
   (distance de Manhattan à sa case) part la réparer : état 0x12, animation MSTA +0x17C */
int ride_call_mechanic(Sim *s, int ri)
{
    Obj *r = &W->o[ri];
    if (r->cls != CL_RIDE || !r->door || r->flags) return 0;
    int best = 10000, bi = 0;
    for (int k = 1; k < MAX_OBJ; k++) {
        Obj *q = &W->o[k];
        if (q->cls != CL_STAFF || q->state != S_MEC_IDLE) continue;
        int dist = abs(obj_tx(q) - r->ax) + abs(obj_ty(q) - r->ay);
        if (dist < best) { best = dist; bi = k; }
    }
    if (!bi) return 0;
    r->flags = (int16_t)bi;
    W->o[bi].link = (int16_t)ri; W->o[bi].state = S_MEC_GO; obj_set_anim(s, &W->o[bi], 190); W->o[bi].rt_x = 1;
    return 1;
}

/* Remake (bug corrigé) : une réparation peut être abandonnée en route — chemin introuvable entre deux points du tour,
   grève, employé déplacé ou congédié… L'attraction restait alors fermée pour réparation (+0x4B = 0xFF) avec ses
   barrières, ou réservée (+0x4D) par un mécanicien qui ne venait plus, et plus aucun mécanicien ne la prenait.
   Toutes les 64 tops : si le mécanicien noté n'est plus en train de s'en occuper, l'attraction est rouverte et ses
   barrières retirées ; une réservation orpheline est effacée ; une barrière hors d'une attraction en réparation part. */
void mech_sanity(Sim *s)
{
    for (int k = 1; k < MAX_OBJ; k++) {
        Obj *r = &W->o[k];
        if (r->cls != CL_RIDE) continue;
        if (r->flags > 0) {                              /* réservation : le mécanicien va vers elle (états 18 / 10 / 12) */
            Obj *m = r->flags < MAX_OBJ ? &W->o[r->flags] : NULL;
            if (!m || m->cls != CL_STAFF || m->link != k || (m->state != S_MEC_GO && m->state != S_MEC_WALK && m->state != S_MEC_ARRIVE))
                r->flags = 0;
        }
        if (r->open == 0xFF) {
            Obj *m = r->mech > 0 && r->mech < MAX_OBJ ? &W->o[r->mech] : NULL;
            int busy = m && m->cls == CL_STAFF && m->link == k &&
                       (m->state == S_MEC_WALK || m->state == S_MEC_ARRIVE || m->state == S_MEC_REPAIR || m->state == S_MEC_DONE);
            if (!busy) {
                int lg = s->r->ride[r->model].lang;
                r->open = (uint8_t)((lg == 0xDB || lg == 0x17 || lg == 0x16) ? 0 : 1);
                r->mech = 0;
            }
        }
    }
    for (int q = 1; q < MAX_OBJ; q++) {                  /* barrières : seulement autour d'une attraction en réparation */
        Obj *b = &W->o[q];
        if (b->cls != CL_BARRIER) continue;
        int x = b->x >> 8, y = b->y >> 8, keep = 0;
        for (int k = 1; k < MAX_OBJ && !keep; k++) {
            const Obj *r = &W->o[k];
            if (r->cls != CL_RIDE || r->open != 0xFF) continue;
            const RideModel *md = &s->r->ride[r->model];
            for (int t = 0; t < md->ntiles && !keep; t++) keep = r->ax + md->tdx[t] == x && r->ay + md->tdy[t] == y;
        }
        if (!keep) obj_free(s, q);
    }
}
