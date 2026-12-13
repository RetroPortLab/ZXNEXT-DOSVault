/* Négociations salariales et commerciales (modes Sim. et Globale) et grève du personnel.
   0x12B1F : déclenchement ; 0x44EA5 : écran de négociation ; 0x46F27 : tour de l'adversaire ;
   0x3502B / 0x35208 / 0x3542D : états 58, 60, 62 du personnel en grève.
   Montants en dixièmes de pour cent : l'accord multiplie par (1000 + offre) / 1000. */
#include "sim.h"
#include <string.h>

#define W (s->w)
#define P (&s->w->park)

static int shops_cat(Sim *s, int cat)          /* P+0xEC (catégorie 1) et P+0xF8 (catégorie 2) */
{
    int n = 0;
    for (int i = 1; i < MAX_OBJ; i++)
        if (W->o[i].cls == CL_SHOP && s->r->shop[W->o[i].model].cat == cat) n++;
    return n;
}

static int staff_total(Sim *s)                 /* P+0xC2 */
{
    int n = 0;
    for (int i = 1; i < MAX_OBJ; i++) if (W->o[i].cls == CL_STAFF) n++;
    return n;
}

/* 0x12B1F, dans le bloc « toutes les 64 ticks après 24 000 » ; rien en Simple */
void negot_check(Sim *s)
{
    int c = W->clock;
    if (P->mode == 0 || W->neg_req || W->neg.kind) return;
    if (P->fail_w) { if (c - P->retry_w > 999) W->neg_req = 2; return; }
    if (P->fail_s) { if (c - P->retry_s > 999) W->neg_req = 4; return; }
    int food = shops_cat(s, 1), drink = shops_cat(s, 2), staff = staff_total(s);
    if (c < 36001 || c - P->t_wage < 24001 || c - P->t_supply < 12001 || staff == 0) {
        if (c > 36000 && c - P->t_supply > 24000 && c - P->t_wage > 12000 && food + drink != 0 &&
            rnd(s, 0x800) <= (food + drink) * 8 + P->rep * 8 + P->econ_idx * 2 + (P->warehouse_cap >> 5))
            W->neg_req = 4;
    } else if (rnd(s, 0x800) <= P->fired * 8 + staff + P->rep * 8 + P->econ_idx * 2 + ((P->bus_cap & 0xFF) >> 3))
        W->neg_req = 2;
}

void negot_start(Sim *s, int kind)
{
    Negot *n = &W->neg;
    int fails = kind == 2 ? P->fail_w : P->fail_s;
    memset(n, 0, sizeof *n);
    n->kind = kind;
    n->floor = fails ? fails * 25 - 75 : -150;
    if (n->floor > 0) n->floor = 0;
    n->max = n->floor + 500; n->mid = n->floor + 400; n->span = 500;
    n->demand = n->max; n->offer = n->floor; n->last_offer = n->floor;
    n->timer = 0x26C; n->round = 11;
    W->neg_req = 0;
}

/* 0x46F27 : l'adversaire baisse sa demande ; t = minuterie / 62 (9 … 0) */
static void opponent(Sim *s, int t)
{
    Negot *n = &W->neg;
    int k = t < 5 ? (6 - t) / 2 : 0;
    int d = n->offer - n->last_offer;
    if (d < 0 && P->neg_mood < 8) P->neg_mood++;
    if (d == 0 && P->neg_mood < 8) P->neg_mood++;
    else if (d > 0 && P->neg_mood > 0) P->neg_mood--;
    if (d < 0) d = -d;
    int a = (d << 7) / n->span;
    if (a > 5) a = 5; else if (a < -2) a = -2;
    int gap = (n->demand - n->offer) * 0x80 / n->span;
    k += rnd(s, 8) + 10 + (a * 2 - 14) - P->neg_mood / 2 + gap / 32;
    int idx = n->kind == 2 ? P->wage_idx : P->supply_idx, fails = n->kind == 2 ? P->fail_w : P->fail_s;
    if (idx < 100) k -= (100 - idx) / 16 + 1;
    else if (idx > 100) { int e = (idx - 100) / 64; k += e > 4 ? 4 : e; }
    k -= 2 - fails / 2;
    if (n->offer > n->mid) k += 4;
    n->demand -= k * n->span / 128;
    if (n->demand > n->max) n->demand = n->max;
    if (n->demand < n->offer) n->demand = n->offer;
    n->last_offer = n->offer;
    P->neg_last = d;
}

static int scale(int v, int offer) { return (int)((long)v * (offer + 1000) / 1000); }

static void agree(Sim *s)
{
    Negot *n = &W->neg;
    const Rules *r = s->r;
    if (n->kind == 2) {
        int art = 30000;
        for (int t = 0; t < r->nstaff; t++) {
            P->wage[t] = (int16_t)scale((uint16_t)P->wage[t], n->offer);
            int init = r->staff[t].init;
            if (init < 8) { if (init == 2 && P->wage[t] < art) art = P->wage[t]; }
            else if (init < 9) P->neg_mec = P->wage[t];
            else if (init == 0x16) P->neg_cln = P->wage[t];
        }
        P->neg_min_art = (int16_t)art;
        P->t_wage = W->clock;
        P->wage_idx = (int16_t)scale(P->wage_idx, n->offer);
        P->strike = 0;
        for (int i = 1; i < MAX_OBJ; i++) {
            Obj *o = &W->o[i];
            if (o->cls == CL_STAFF && (o->state == S_STRIKE_GO || o->state == S_STRIKE)) { o->state = S_STRIKE_BACK; o->steps = 0; o->detour = 0; }
        }
        P->fail_w = 0;
    } else {
        P->t_supply = W->clock;
        P->supply_idx = (int16_t)scale(P->supply_idx, n->offer);
        for (int m = 0; m < r->nshop; m++) {
            int st = r->shop[m].stock;
            if (st == -1) {
                if (r->shop[m].gives != 8) {
                    W->s_value[m] = (int16_t)scale((uint16_t)W->s_value[m], n->offer);
                    W->s_price[m] = (int16_t)scale((uint16_t)W->s_price[m], n->offer);
                }
            } else if (st >= 0 && st < NSTOCK) {
                P->stock[st].cost = (int16_t)scale((uint16_t)P->stock[st].cost, n->offer);
                W->s_value[m] = P->stock[st].cost;
                W->s_price[m] = (int16_t)scale((uint16_t)W->s_price[m], n->offer);
            }
        }
        P->fail_s = 0;
    }
}

static void disagree(Sim *s)
{
    Negot *n = &W->neg;
    if (n->kind == 2) {
        P->t_wage = W->clock;
        P->strike = 1;
        for (int i = 1; i < MAX_OBJ; i++) {
            Obj *o = &W->o[i];
            if (o->cls != CL_STAFF || o->state == S_STRIKE || (o->flags & 8)) continue;
            o->post_x = (int16_t)(o->x >> 8); o->post_y = (int16_t)(o->y >> 8);   /* +0x4D = case actuelle */
            o->state = S_STRIKE_GO; o->steps = 0; o->detour = 0;
        }
        if (P->fail_w < 255) P->fail_w++;
        P->retry_w = W->clock;
        message(s, "Your staff are on strike!");
    } else {
        P->t_supply = W->clock;
        if (P->fail_s < 255) P->fail_s++;
        P->retry_s = W->clock;
        message(s, "Your stock orders have been cancelled!");
    }
}

int negot_frame(Sim *s, int dir)
{
    Negot *n = &W->neg;
    if (!n->kind || n->result) return n->result;
    if (dir < 0) n->offer = n->floor < n->offer - 2 ? n->offer - 2 : n->floor;
    if (dir > 0) n->offer = n->offer + 2 < n->max ? n->offer + 2 : n->max;
    if (n->timer / 62 + 1 != n->round) { opponent(s, n->timer / 62); n->round = n->timer / 62 + 1; }
    if (n->demand < n->offer) n->offer = n->demand;
    n->needle_to = (n->max - n->demand) * 128 / n->span;      /* échelle de l'aiguille : 128 = toute la barre */
    if (n->needle < n->needle_to) n->needle++; else if (n->needle > n->needle_to) n->needle--;
    if (n->timer < 1) { disagree(s); n->result = 1; }
    else if (n->demand <= n->offer && n->needle_to <= n->needle) { agree(s); n->result = 2; }
    else n->timer--;
    return n->result;
}

void negot_close(Sim *s) { W->neg.kind = 0; W->neg.result = 0; }

/* ----------------------------------------------------------- grève : 58, 60, 62 */
static void strike_anim(Sim *s, Obj *o, int d)
{
    o->dir = (int16_t)d;
    obj_set_anim(s, o, s->r->staff[o->type].walk + d);
}

void strike_tick(Sim *s, int i)
{
    Obj *o = &W->o[i];
    const StaffType *st = &s->r->staff[o->type];
    if (o->steps > 0) {
        obj_move(s, i); anim_step(s, o, 4);
        if (--o->steps > 0) return;
        o->x = (o->x & ~255) | 128; o->y = (o->y & ~255) | 128; obj_place(s, i);
    }
    if (o->state == S_STRIKE_GO) { o->gx = W->meet_x; o->gy = W->meet_y; }
    if (o->state == S_STRIKE_BACK) { o->gx = o->post_x; o->gy = o->post_y; }
    int d = pathfind(s, i, 0x32, MASK_ARTIST);
    if (d < 0 || d == 4) {
        if (o->state == S_STRIKE_GO) {                 /* 0x3502B : arrivé au rassemblement */
            o->state = S_STRIKE; strike_anim(s, o, o->dir);
            return;
        }
        if (o->state == S_STRIKE_BACK) {               /* 0x3542D : de retour au poste */
            o->state = (uint8_t)st->init; o->since = 400; o->timer = 400;
            obj_set_anim(s, o, st->init == 8 ? st->idle : st->walk + o->dir);
            return;
        }
        /* 0x35208 : piétine autour de l'arrêt */
        if (o->gx == W->meet_x && o->gy == W->meet_y) o->gx = (int16_t)(W->meet_x + rnd(s, 16) - 8);
        else { o->gx = W->meet_x; o->gy = W->meet_y; }
        if (o->gx < 0) o->gx = 0; else if (o->gx > 63) o->gx = 63;
        o->detour = 0;
        d = pathfind(s, i, 0x32, MASK_ARTIST);
        if (d < 0 || d == 4) return;
    }
    o->steps = (int16_t)(o->speed ? 256 / o->speed : 16);
    strike_anim(s, o, d);
}
