#include <stdio.h>
/* Visiteurs : de la descente du bus au départ.
   Règles : re/findings/visiteurs.md, attractions.md §5-6 et §8, boutiques.md §3, NOTES.md (0x2789A),
   fonction d'humeur 0x672A5 relue dans le décompilé. */
#include "sim.h"
#include <stdlib.h>
#include <string.h>

/* Bulles de pensée (animations MSTA) */
enum { B_EXIT = 553, B_EXIT2 = 622, B_HOME = 557, B_SICK = 564, B_BROKE = 554, B_ENOUGH = 556,
       B_HUNGRY = 537, B_THIRSTY = 538, B_FED = 540, B_WATERED = 541, B_FULL = 624, B_SODDEN = 625,
       B_TOILET = 631, B_HOME2 = 629, B_BORED_Q = 630, B_ANGRY = 628, B_MEH = 627, B_HAPPY = 626 };
/* Emplacements de la table d'animations 0xB49F4 */
enum { SL_WALK = 0, SL_TIRED = 2, SL_HAPPY = 3, SL_SICK = 4, SL_UNHAPPY = 5, SL_BORED = 6, SL_FURIOUS = 9 };

#define W (s->w)
#define P (&s->w->park)

static int clamp16(int v) { return v < -32000 ? -32000 : v > 32000 ? 32000 : v; }
/* +0x82 (séjour) est un mot de 16 bits signé dans MAIN.EXE (0x672A5) : il déborde. Un visiteur qui a fait toutes les
   attractions reçoit + nombre × 1024 à chaque appel et passe en négatif (vu dans les sauvegardes de test, −22 947) :
   il redevient alors « frais » pour les tests de départ. Gardé tel quel (comportement d'origine). */
static void stay_add(Obj *o, int v) { o->stay = (int16_t)(o->stay + v); }

void peep_set_walk_anim(Sim *s, Obj *o)
{
    obj_set_anim(s, o, s->r->peep_anim[o->type & 7][SL_WALK] + (o->dir & 3));
}

static void set_slot(Sim *s, Obj *o, int slot)
{
    obj_set_anim(s, o, s->r->peep_anim[o->type & 7][slot]);
}

static void face(Sim *s, Obj *o, int d)
{
    if (o->dir != d || o->anim != s->r->peep_anim[o->type & 7][SL_WALK] + d) { o->dir = (int16_t)d; peep_set_walk_anim(s, o); }
}

/* Avance d'un tick ; renvoie 1 quand le visiteur est au centre d'une case (pas épuisés) */
static int walk(Sim *s, int i)
{
    Obj *o = &W->o[i];
    if (o->steps > 0) {
        obj_move(s, i);
        anim_step(s, o, 4);
        if (--o->steps > 0) return 0;
        o->x = (o->x & ~255) | 128; o->y = (o->y & ~255) | 128;
        obj_place(s, i);
    }
    return 1;
}

/* Pas jusqu'au prochain centre de case dans la direction courante */
static int steps_to_center(Obj *o)
{
    int sub = (o->dir & 1) ? (o->x & 255) : (o->y & 255), pos = o->dir == 1 || o->dir == 2, dist;
    if (pos) dist = sub < 128 ? 128 - sub : 384 - sub;
    else dist = sub > 128 ? sub - 128 : sub + 128;
    return (dist + o->speed - 1) / o->speed;
}

int peep_create(Sim *s, int x, int y)
{
    int i = obj_new(s, CL_PEEP);
    if (!i) return 0;
    Obj *o = &W->o[i];
    econ_world_init(s);
    /* 0x2845A, dans l'ordre des tirages : argent (+0x6F, 16 bits) = B+0x3E − hasard(128), sans borne : il déborde si
       B+0x3E < 128 (parc de démonstration : B+0x3E = 0, visiteurs à ~65 400) ; vitesse 8 ou 16 ; type 0..7 ; pour le
       type 0, un tirage de plus pour le drapeau +5 & 4 (image 0x544 / 2 au retour de boutique, 0x2641F ; non gardé
       dans le remake). Le remake bornait l'argent (200..10 000, ≥ 0) et tirait le type en premier. */
    o->money = (uint16_t)(W->peep_base - rnd(s, 128));
    o->speed = (int16_t)(rnd(s, 2) * 8 + 8);
    o->type = (int16_t)rnd(s, 8);
    if (o->type == 0) {
        int c = P->destroyed + (((uint16_t)P->entry_price) >> 7) - P->rep / 2;
        if (c > 0x20) c = 0x20;
        (void)(rnd(s, 0x100) < c);
    }
    o->happy = (int16_t)((2 - P->visitors) * 50);       /* 0x11062 : 0xD66F2 (visiteurs) */
    o->born = o->last = W->clock;
    o->last_bubble = 18;
    o->dir = 3;
    obj_center(s, i, x, y);
    peep_set_walk_anim(s, o);
    return i;
}

int peeps_wants_leave(Sim *s, Obj *o, int limit)
{
    return o->stay >= P->nrides * 2000 || o->stay > limit || W->clock - o->last > 4000 || !P->open;
}

/* Bilan de départ (0x28752) */
void peep_leave_park(Sim *s, int i)
{
    Obj *o = &W->o[i];
    if (!o->in_park) return;
    if (P->present > 0) P->present--;
    P->happy_out += o->happy;
    P->leaver_rides += o->rides;
    P->leavers++;
    o->in_park = 0;
}

static void vanish(Sim *s, int i) { peep_leave_park(s, i); obj_free(s, i); }


/* 0x66189 : un passager éjecté. type 0/5 attraction détruite ou carambolage, 1 depuis une pièce de voie,
   2 déraillement, 3 bateau. État 0x32 (pirouette, 0 à 4 rebonds), 0x44 ou 0x46 (vol). */
void peep_eject(Sim *s, int p, int type, int from, int speed)
{
    Obj *o = &W->o[p], *f = &W->o[from];
    const Rules *R = s->r;
    if (o->cls != CL_PEEP) return;
    /* Remake : un éjecté qui était dans une file (carambolage de karts sur une case voisine) en sort proprement,
       sinon la tête de file de l'attraction ou le suiveur de son prédécesseur pointeraient sur lui en vol */
    if (o->state == P_QWALK || o->state == P_QWAIT || o->state == P_QADV || o->state == P_PAUSE || o->state == P_FPAUSE) {
        for (int k = 1; k < MAX_OBJ; k++) if (W->o[k].cls == CL_PEEP && W->o[k].follower == p) W->o[k].follower = o->follower;
        Obj *r = o->link > 0 ? &W->o[o->link] : NULL;
        if (r && r->cls == CL_RIDE && r->head == p) {
            r->head = 0; r->waiting = 0;
            Obj *f = o->follower > 0 ? &W->o[o->follower] : NULL;
            if (f && f->cls == CL_PEEP) { if (f->state == P_PAUSE || f->state == P_FPAUSE) f->resume = P_QADV; else if (f->state == P_QWAIT) f->state = P_QADV; }
        }
    }
    o->follower = 0;                               /* (passager : c'était sa voiture) */
    P->ejected++;
    /* il quitte la liste des passagers (+0x47) où il se trouve : sinon le maillon d'avant pointerait encore sur lui
       et, quand il remonte dans une attraction, la liste bouclerait sur elle-même */
    for (int k = 1; k < MAX_OBJ; k++) {
        Obj *r = &W->o[k];
        if (r->cls != CL_RIDE && r->cls != CL_CAR) continue;
        if (r->cls == CL_CAR && r->head == p) { r->head = o->next; continue; }
        if (r->cls != CL_RIDE) continue;
        if (r->next == p) { r->next = o->next; continue; }
        for (int q = r->next, n = 0; q && n < MAX_OBJ; q = W->o[q].next, n++)
            if (W->o[q].next == p) { W->o[q].next = o->next; break; }
    }
    o->next = 0;                                   /* +0x47 */
    int k = rnd(s, 3);
    if (k == 0 && (type == 3 || type == 5)) k = 2;
    int t = o->type & 7;
    if (k == 0) { o->state = P_FLY; obj_set_anim(s, o, R->peep_anim[t][17]); o->fly_b = (int16_t)rnd(s, 5); }
    else { o->state = k == 1 ? P_FLY2 : P_FLY3; o->fly_s1 = o->fly_s2 = 0; obj_set_anim(s, o, R->peep_anim[t][15]); o->fly_b = 0; }
    o->speed = (int16_t)((speed & 255) * 2 + 16) & 255;
    int x = f->x, y = f->y;
    switch (type) {
    case 0: case 5: o->fly_z = 0x48; y += 0x200; break;
    case 1: { int pc = track_at(s, f->x >> 8, f->y >> 8); o->fly_z = (int16_t)(pc ? W->o[pc].height * 0x18 + 0x30 : 0x48); } break;
    case 2: { int b = (f->dir + 2) & 3, pc = track_at(s, (f->x >> 8) + DX[b], (f->y >> 8) + DY[b]);
              o->fly_z = (int16_t)(pc ? W->o[pc].height * 0x18 + 0x30 : 0x48); } break;
    case 3: obj_set_anim(s, o, R->peep_anim[t][1]); o->fly_z = 0x48; break;
    }
    o->fly_vz = (int16_t)(rnd(s, 10) + 10); o->fly_hold = 0; o->fly_g = -1;
    o->x = x; o->y = y;
    obj_place(s, p);
}

/* 0x65A20 : en vol ; 0x253BD : au sol, puis il s'en va très mécontent ; 0x28752 s'il retombe ailleurs que sur l'herbe */
static void fly_state(Sim *s, int i)
{
    Obj *o = &W->o[i];
    const Rules *R = s->r;
    if (!o->fly_s2) { if (o->fly_s1++ > 0xE && o->state == P_FLY2) o->fly_s2 = 1; }
    else if (o->fly_s1) o->fly_s1--;
    int nx, ny;
    if (o->state == P_FLY3) { nx = o->x + o->speed + 0x14; ny = o->y + o->speed + 5; }
    else { nx = o->x + DX[o->dir & 3] * o->speed; ny = o->y + DY[o->dir & 3] * o->speed; }
    if (W->clock & 3) o->frame = (int16_t)anim_next(s->anim, o->frame);
    if (!o->fly_hold) {
        o->x = nx; o->y = ny; obj_place(s, i);
        o->fly_vz = (int16_t)(o->fly_vz + o->fly_g);
        o->fly_z = (int16_t)(o->fly_z + o->fly_vz);
    } else if (frame_is_last(s, o->frame)) {
        if (o->state == P_FLY) obj_set_anim(s, o, R->peep_anim[o->type & 7][17]);
        o->fly_hold = 0;
    }
    int tx = o->x >> 8, ty = o->y >> 8;
    if (tx == 1 || tx == 0x3E || ty == 1 || ty == 0x37) o->speed = 0;
    if (o->fly_z < 0) {
        o->fly_z = 0;
        if (o->fly_b < 1) {
            Tile *t = tile_at(s, tx, ty);
            if (o->state == P_FLY3 || !t || R->props[t->type] != 0) { vanish(s, i); return; }
            obj_set_anim(s, o, R->peep_anim[o->type & 7][SL_FURIOUS]);   /* 0x65C64 : 0xB4A06 = emplacement 9, puis deux images plus loin */
            o->frame = (int16_t)anim_next(s->anim, anim_next(s->anim, o->frame));
            o->state = P_FLOOR;
        } else {
            obj_set_anim(s, o, R->peep_anim[o->type & 7][16]);
            o->fly_vz = (int16_t)-o->fly_vz; o->fly_hold = 1; o->fly_g = (int16_t)(o->fly_g * 2);
            o->fly_b--; o->steps++;
        }
    }
}

static void floor_state(Sim *s, int i)
{
    Obj *o = &W->o[i];
    if (W->ticks % 0x15) o->frame = (int16_t)anim_next(s->anim, o->frame);   /* 0x253BD : compteur 0xD3AF8 */
    if (!frame_is_last(s, o->frame)) return;
    /* 0x2540F : état 0x40, cible = arrêt (+0x2CA) trois rangées plus haut, colonne − 1 s'il est dans la même
       colonne, sinon + 1 (tel quel) ; vitesse 0x10, bonheur −1000, recentré */
    o->state = P_LEAVE; o->gx = W->stop_x; o->gy = (int16_t)(W->stop_y - 3); o->detour = 0;
    o->speed = 0x10; o->steps = 0; o->happy = -1000;
    o->x = (o->x & ~255) | 0x80; o->y = (o->y & ~255) | 0x80; obj_place(s, i);
    o->gx = (int16_t)(obj_tx(o) == o->gx ? o->gx - 1 : o->gx + 1);
    peep_set_walk_anim(s, o);
}

/* 0x22834 : nouvelle cible au hasard, ou départ */
/* 0x22834 : nouvelle cible au hasard (±3 cases) ; s'il est temps de partir → état 0x40 vers l'arrêt du bus */
static void retarget(Sim *s, int i)
{
    Obj *o = &W->o[i];
    if (o->stay < P->nrides * 2000 && o->stay < 0x2EE1 && (uint32_t)(W->clock - o->last) < 0xFA1 && P->open) {
        int x = rnd(s, 0x8000) % 7 + obj_tx(o) - 3, y = rnd(s, 0x8000) % 7 + obj_ty(o) - 3;
        x &= 255; y &= 255;                                 /* octets non signés, comme le jeu */
        o->gx = (int16_t)(x > 0x3D ? 0x3D : x); o->gy = (int16_t)(y > 0x37 ? 0x37 : y);
    } else {
        o->state = P_LEAVE; o->gx = W->stop_x; o->gy = W->stop_y;
    }
}

static void go_lost(Sim *s, int i)
{
    Obj *o = &W->o[i];
    retarget(s, i);                       /* 0x22834 puis état 6 dans tous les cas (la cible peut être l'arrêt) */
    o->state = P_LOST; o->steps = 0;
}

/* -------------------------------------------------------- humeur 0x672A5 */

int peep_mood(Sim *s, int i)
{
    Obj *o = &W->o[i];
    o->calls++;
    int idle = W->clock - o->last;
    int x = obj_tx(o), y = obj_ty(o);
    if (o->state == P_GATE) {
        o->happy = (int16_t)clamp16(o->happy - (P->entry_price >> 4) + 8 - rnd(s, 16));
        o->last = W->clock; o->stay = 0;
        return 0;
    }
    /* 0x672A5 : « état 14 ET appel multiple de 8 » est une seule condition ; les 7 autres appels d'un passager (0x24F41,
       tous les 8 tops pendant la phase 1) prennent la branche générale (voisins, saleté, faim, séjour). Le remake
       sortait à chaque appel : passagers sans pénalité, bonheur trop haut (relevé DOS du parc de démo) */
    if (o->state == P_RIDE && o->calls % 8 == 0) {
        if (o->link && W->o[o->link].cls == CL_RIDE && W->o[o->link].phase != 0) {
            Obj *r = &W->o[o->link];
            o->happy = (int16_t)clamp16(o->happy + ((P->factor * W->r_excite[r->model]) >> 8) + (6 - r->delay) * 2);
        }
        return 0;
    }
    if (o->state == P_UNLOAD) {
        Obj *r = &W->o[o->link];
        int m = r->cls == CL_RIDE ? r->model : 0, ex = W->r_excite[m];
        o->happy = (int16_t)clamp16(o->happy + rnd(s, 32) + ex / 2);
        rnd(s, 2); rnd(s, 2);                              /* 0x672A5 tire deux fois au hasard sans s'en servir */
        int v = ((6 - s->r->ride[m].delay) * 16 + ex) / 64;
        o->drink -= (int16_t)v; o->food -= (int16_t)v;
        o->last = W->clock;
        return 0;
    }
    int pen = 0;
    Tile *t = tile_at(s, x, y);
    if (o->state != P_QWAIT && t) {        /* humeur contagieuse des visiteurs de la même case */
        for (int k = t->occ; k; k = W->o[k].tnext) {
            Obj *q = &W->o[k];
            if (q->cls != CL_PEEP || k == i) continue;
            int c = -(P->contagion * q->happy);
            if (q->happy > P->happy_hi + 250 && o->mood != 1) { pen += c / 512 - 2; o->mood = 1; }
            else if (q->happy < P->happy_lo - 150 && o->mood != 2) { pen += c / 512 + 6; o->mood = 2; }
            else if (q->happy > P->happy_hi && o->mood != 1) { pen += c / 1024 - 1; o->mood = 1; }
            else if (q->happy < P->happy_lo && o->mood != 2) { pen += c / 1024 + 3; o->mood = 2; }
        }
    }
    int s3 = idle >> 9;
    if (t && (t->flags & TF_DIRT)) { pen += s3 + (P->dirtiness >> 5); o->nausea++; }
    if (o->state == P_TOILET && t && t->bld && W->o[t->bld].cls == CL_TOILET && W->o[t->bld].state == 2) {
        Obj *T = &W->o[t->bld];
        const DecorModel *d = &s->r->decor[T->model];
        int f = o->food, b = o->drink;
        pen += f >= 15 ? 160 : f >= 12 ? 120 : f >= 9 ? 80 : f > 4 ? 40 : 0;
        pen += b >= 15 ? 100 : b >= 12 ? 75 : b >= 9 ? 50 : b > 4 ? 25 : 0;
        pen += T->served * 2 - d->qmax + d->dur;    /* retiré du bonheur, tel quel (signe à vérifier) */
        o->food = o->drink = -1;
        stay_add(o, d->dur * 8);
    }
    if (o->state == P_VOMIT) { pen += 300; o->food -= 8; o->drink -= 4; stay_add(o, 3000); }
    int16_t *needs[2] = { &o->food, &o->drink };
    for (int k = 0; k < 2; k++) {
        int v = *needs[k];
        if ((v < -6 || v > 13) && o->calls % 2 == 0) pen += P->hunger >> 2;
        else if ((v < -3 || v > 11) && o->calls % 4 == 0) pen += P->hunger >> 2;
        else if ((v < 1 || v > 8) && o->calls % 8 == 0) pen += P->hunger >> 2;
        else if ((v < 5 || v > 7) && o->calls % 16 == 0) pen += P->hunger >> 2;
    }
    if (o->state == P_QWAIT && o->calls % 4 == 0 && o->link && W->o[o->link].cls == CL_RIDE) {
        Obj *r = &W->o[o->link];
        pen += s3 + (r->wear >> 5);
        if (W->r_excite[r->model] > 49) pen -= r->wear >> 5;
    }
    if (o->state == P_WALK) {
        stay_add(o, 32 - o->happy / 128 - (4 - rnd(s, 8)));
        if (o->calls % 4 == 0) pen += s3;
    }
    if (o->state == P_LOST) {
        stay_add(o, 128 - o->happy / 128 - (8 - rnd(s, 16)));
        pen += s3 + 2;
    }
    if (o->stay > 8000 && o->calls % 4 == 0) pen += (o->stay - 8000) / 256;
    o->happy = (int16_t)clamp16(o->happy - pen);
    if (o->rides == P->nrides) stay_add(o, P->nrides * 1024);
    return 0;
}

/* ------------------------------------------------ bulles et pauses 0x2789A */

static void bubble_set(Sim *s, Obj *o, int b, int dur)
{
    o->bubble = (int16_t)b; o->bubble_timer = (int16_t)dur; o->bubble_frame = (int16_t)anim_first(s->anim, b);
}

static int needs_ex(Sim *s, int i, int allow_pause, int forced)
{
    Obj *o = &W->o[i];
    /* 0x2789A : une bulle n'est choisie que pour un visiteur visible (+5 & 0x40) ou suivi dans la fiche */
    if ((o->bubble_timer < 50 && (o->seen || forced)) || (W->watch == i && o->bubble_timer < 0x25)) {
        for (int n = 0, k = o->last_bubble; n < 19; n++) {
            k = (k + 1) % 19;
            int b = 0, dur = 200, nr = P->nrides;
            switch (k) {
            case 0:  if (o->stay > 12000) b = B_EXIT; break;
            case 1:  if (o->stay > 8000) b = B_EXIT2; break;
            case 2:  if (o->stay > 7000) b = B_HOME; break;
            case 3:  if (o->nausea > 8) { o->nausea = 0; b = B_SICK; dur = 50; } break;
            case 4:  if (o->money < 400) b = B_BROKE; break;
            case 5:  if (nr && o->rides >= nr) b = B_ENOUGH; break;
            case 6:  if (nr > 3 && o->rides >= nr * 3 / 4) b = B_ENOUGH; break;
            case 7:  if (o->food < 1) b = B_HUNGRY; break;
            case 8:  if (o->drink < 1) b = B_THIRSTY; break;
            case 9:  if (o->food >= 4 && o->food <= 8) b = B_FED; break;
            case 10: if (o->drink >= 4 && o->drink <= 8) b = B_WATERED; break;
            case 11: if (o->food > 8) b = B_FULL; break;
            case 12: if (o->drink > 8) b = B_SODDEN; break;
            case 13: if (o->food > 5 || o->drink > 5) b = B_TOILET; break;
            case 14: if ((uint32_t)o->last > 3000) b = B_HOME2; break;   /* tel quel : +0x75 (date absolue) > 3000 */
            case 15: if (o->state == P_QWAIT && W->clock - o->since > 3000) b = B_BORED_Q; break;
            case 16: if (o->happy < P->happy_lo) b = B_ANGRY; break;
            case 17: if (o->happy > P->happy_lo && o->happy < P->happy_hi) b = B_MEH; break;   /* strictement entre */
            case 18: if (o->happy > P->happy_hi) b = B_HAPPY; break;
            }
            if (b) { bubble_set(s, o, b, dur); o->last_bubble = (int16_t)k; break; }
        }
    }
    if (o->pause_cd > 0) o->pause_cd--;
    if (!allow_pause) return 0;
    /* Pause : visiteur visible, ou une fois tous les 256 tops (octet bas de l'horloge = +0x5B), délai +0x8B écoulé */
    if (o->pause_cd > 0 || (!o->seen && !forced && (W->clock & 255) != (o->born & 255))) return 0;
    o->seen = 0;
    if (forced) {                        /* 0x2789A(visiteur, 1) : état 0x3C, sans changer d'image */
        if (o->state != P_FPAUSE && o->state != P_PAUSE) o->resume = o->state;
        o->pause_cd = 32; o->state = P_FPAUSE;
        return 1;
    }
    int slot = -1;                       /* −1 : la pause a lieu avec l'animation courante (0x2789A) */
    if (o->variant) {                    /* +0x5A : variantes 0xB4B3C */
        if (o->variant > 3) o->variant = 0;
        slot = s->r->pause_var[o->variant];
    } else if (o->stay >= P->nrides * 2000 || o->stay > 12000) slot = SL_TIRED;
    else if (o->happy < P->happy_lo - 150) slot = SL_FURIOUS;
    else if (o->happy > P->happy_hi) slot = SL_HAPPY;
    else if (W->clock - o->last < 3001) { if (o->happy < P->happy_lo) slot = SL_UNHAPPY; }
    else slot = SL_BORED;
    o->pause_cd = 32;
    o->resume = o->state; o->state = P_PAUSE; o->timer = 32;
    if (slot >= 0) set_slot(s, o, slot);
    return 1;
}
static int needs(Sim *s, int i, int allow_pause) { return needs_ex(s, i, allow_pause, 0); }
/* 0x32BCF → 0x2789A(visiteur, 1) : bulle même hors souris, pause forcée (état 0x3C) si le délai +0x8B est écoulé */
int peep_force_pause(Sim *s, int i) { return needs_ex(s, i, 1, 1); }

/* -------------------------------------------------- se promener (0x22E22) */

static int tile_is_path(Sim *s, int x, int y) { return (props_at(s, x, y) & TP_PATH) && in_map(x, y); }



/* sortie de file (case de propriété 0x10) : conditions 0x280E4 */
static int try_queue(Sim *s, int i, int nx, int ny)
{
    Obj *o = &W->o[i];
    if (count_on_tile(s, nx, ny, CL_PEEP, P_QWAIT) || count_on_tile(s, nx, ny, CL_PEEP, P_QADV)) return 0;
    if (!P->open) return 0;
    int r = queue_ride_at(s, nx, ny);
    if (!r || W->o[r].open != 1) return 0;
    if (o->ridden & (1u << (s->r->ride[W->o[r].model].bit & 31))) return 0;
    if (!(o->stay <= P->nrides * 2000 || o->stay > 12000 || W->clock - o->last > 4000)) return 0;
    o->state = P_QWALK; o->variant = (int16_t)(1 + rnd(s, 3)); o->link = (int16_t)r;
    return 1;
}

static int try_toilet(Sim *s, int i, int d, int nx, int ny, int t)
{
    Obj *o = &W->o[i], *T = &W->o[t];
    const DecorModel *dm = &s->r->decor[T->model];
    if (count_on_tile(s, nx, ny, CL_PEEP, -1) < dm->places && (o->food > 4 || o->drink > 4) && T->served < dm->qmax) {
        o->bx = (int16_t)obj_tx(o); o->by = (int16_t)obj_ty(o); o->bdir = o->dir;
        o->state = P_TOILGO; o->since = 0; o->link = (int16_t)t;
        face(s, o, d); o->steps = (int16_t)(256 / o->speed);
        return 1;
    }
    /* toilettes pleines ou sales (0x22E22) : chaque cas termine le choix du pas (le visiteur continue tout droit) */
    if (!o->carry) {
        if (T->served > dm->qmax * 7 / 8) { o->carry |= 4; o->drop = (int16_t)(rnd(s, 0x8000) % 8 + 1); peep_mood(s, i); return 1; }
        if (T->served > dm->qmax * 3 / 4) { o->carry |= 4; o->drop = (int16_t)(rnd(s, 0x8000) % 8 + 1); o->happy = (int16_t)clamp16(o->happy - (T->served >> 2) - dm->dur / 2); return 1; }
    } else {
        if (T->served > dm->qmax * 3 / 4) { o->carry |= 4; o->drop = (int16_t)(rnd(s, 0x8000) % 8 + 1); peep_mood(s, i); return 1; }
        if (T->served > dm->qmax / 2) { o->happy = (int16_t)clamp16(o->happy - (dm->dur + T->served / 2)); return 1; }
    }
    return 0;
}

/* 0x277E1 : un visiteur passe près d'un décor. Arbres, buissons… (outil 7) : bonheur + prix / 16 (une fois par
   tranche de 128 tops) ; fontaine centrale (outil 0xF, n° 0x143) : +200, une seule fois. */
static void admire(Sim *s, Obj *o, const DecorModel *d)
{
    if (d->tool == 7) {
        o->happy = (int16_t)clamp16(o->happy + (d->cost >> 4));
        rivals_player_set_k32(s, 0x37, rivals_player_k32(s, 0x37) + (d->cost >> 4));   /* 0x277E1 : K+0x37 += prix / 16 (score « décor » des classements) */
        o->decor_t = (int16_t)(W->clock >> 7);
    } else if (d->tool == 0xF && !o->fount && d->id == 0x143) {
        o->happy = (int16_t)clamp16(o->happy + 200);
        o->last = (int32_t)((uint32_t)o->last >> 1);
        o->stay = (int16_t)(o->stay - 1000);
        o->fount = 1;
    }
}

static int pick_exit(Sim *s, Obj *o, int x, int y, int ex, int back);

static int leave_time(Sim *s, Obj *o, int lim)       /* séjour ≥ réglage·2000, séjour > lim, inactif > 4000, parc fermé */
{
    return o->stay >= P->nrides * 2000 || o->stay > lim || W->clock - o->last > 4000 || !P->open;
}

/* État 8 (0x22E22) : au centre d'une case. Transcription dans l'ordre du jeu. */
static void walk_decide(Sim *s, int i)
{
    Obj *o = &W->o[i];
    int x = obj_tx(o), y = obj_ty(o);
    Tile *here = tile_at(s, x, y);
    /* déchet (+0x63) tenu, compteur +0xC7 : à 0, il tombe sur l'allée ; le vomi passe en état 0x3E */
    if (o->drop > 0 && --o->drop == 0 && o->carry) {
        if (here && !(here->flags & o->carry & 7) && (s->r->props[here->type] & TP_PATH)) { P->dirt++; here->flags |= (uint8_t)(o->carry & 7); }
        if (o->carry & 4) {
            o->state = P_VOMIT; set_slot(s, o, SL_SICK); o->frame = (int16_t)anim_next(s->anim, o->frame);
            sfx_at(s, SFX_SICK, obj_tx(o), obj_ty(o));        /* 0x80C80(0, 0x0D) */
        }
        o->carry = 0;
        if (o->state == P_VOMIT) return;
    }
    if (needs(s, i, 1)) return;
    peep_mood(s, i);
    o->steps = (int16_t)(256 / (o->speed ? o->speed : 16));
    if (leave_time(s, o, 11999)) { o->state = P_LEAVE; o->gx = W->stop_x; o->gy = W->stop_y; return; }
    int dir = o->dir, forbid = 0;
    if (!here || !(s->r->props[here->type] & TP_PATH)) { go_lost(s, i); return; }
    if (here->flags & TF_ONEWAY) { face(s, o, here->flags >> 6); return; }   /* sens unique : on le suit, sans rien d'autre */
    for (int d = 0; d < 4; d++) {
        int nx = x + DX[d], ny = y + DY[d];
        Tile *t = tile_at(s, nx, ny);
        if (!t) continue;
        if (t->type == T_PARKEXIT) {
            if (leave_time(s, o, 8000)) { o->state = P_EXIT; o->sub = 0; face(s, o, d); return; }
            continue;
        }
        if (d == ((dir + 2) & 3)) continue;               /* jamais vers l'arrière */
        int pr = s->r->props[t->type];
        Obj *b = t->bld ? &W->o[t->bld] : NULL;
        if (pr & TP_GATE) {                                /* portail : seulement pour qui est encore dehors */
            if (!o->in_park) {
                if (P->open) {
                    int sx = o->x & 255, sy = o->y & 255, sp = o->speed ? o->speed : 16;
                    o->steps = (int16_t)((d == 0 ? sy : d == 1 ? sx : d == 2 ? 255 - sy : 255 - sx) / sp);
                    o->saved = o->state; o->bdir = o->dir;
                    face(s, o, d); o->since = 0; o->state = P_GATE; o->sub = 0;
                    return;
                }
                forbid = 1 << o->dir;
            }
            continue;
        }
        if (pr & TP_SHOP) {                                /* boutique */
            if (!b || b->cls != CL_SHOP || !P->open || b->ax != nx || b->ay != ny) continue;   /* on entre par la case de la boutique */
            const ShopModel *m = &s->r->shop[b->model];
            if (!(o->carry & m->litter)) {
                int n = count_on_tile(s, nx, ny, CL_PEEP, -1);
                if (((m->cat == 8 && n == 0) || (m->cat != 8 && n < 4)) && shop_decide(s, i, (int)(b - W->o), 1)) {
                    o->steps = (int16_t)((o->speed ? 0x80 / o->speed : 8) + 1);
                    o->bx = (int16_t)x; o->by = (int16_t)y; o->link = (int16_t)(b - W->o);
                    o->bdir = (int16_t)dir; o->state = P_SHOPGO; face(s, o, d);
                    return;
                }
            } else if (!o->nobub) {                        /* il en a déjà : « j'ai déjà à boire / à manger » */
                if (!(o->carry & 1)) { if (o->carry & 2) bubble_set(s, o, 0x21E, 0x32); }
                else bubble_set(s, o, 0x227, 0x32);
            } else o->nobub = 0;
            continue;
        }
        if (pr & TP_DOOR) {                                /* entrée d'attraction sans file : accès direct */
            if (b && b->cls == CL_DOOR && b->state == 0 && d == ((b->dir + 2) & 3)) {
                Obj *r = &W->o[b->link];
                if (r->cls == CL_RIDE && r->open == 1 && P->open && r->phase == 0
                    && !(o->ridden & (1u << (s->r->ride[r->model].bit & 31)))) {
                    o->link = b->link; o->state = P_DIRECT; face(s, o, d);
                    return;
                }
            }
            continue;
        }
        if (pr & TP_QEND) {                                /* bout de file (0x280E4) */
            if ((o->stay <= P->nrides * 2000 || o->stay > 12000 || W->clock - o->last > 4000 || !P->open) && try_queue(s, i, nx, ny)) {
                o->nobub = 1; face(s, o, d);
                o->x = (o->x & ~255) | 128; o->y = (o->y & ~255) | 128; obj_place(s, i);
                return;
            }
            continue;
        }
        if (pr & TP_BUILDING) {                            /* toilettes (classe 0x18) ou fontaine */
            if (b && b->cls == CL_TOILET && s->r->decor[b->model].kind == 4) { admire(s, o, &s->r->decor[b->model]); continue; }
            if (b && b->cls == CL_TOILET && b->state == 2 && try_toilet(s, i, d, nx, ny, t->bld)) return;
            continue;
        }
        /* case ordinaire : décor posé (lien négatif) ; sens unique qui revient vers nous = sortie interdite */
        if (!(t->flags & TF_ONEWAY)) {
            if (t->dmodel && (W->clock >> 7) != o->decor_t) admire(s, o, &s->r->decor[t->dmodel - 1]);
        } else if (((d + 2) & 3) == (t->flags >> 6)) forbid |= 1 << d;
    }
    /* sorties de la case (0xB4990[forme]), moins les interdites si possible ; suite imposée 0xB533A ou tirage */
    int all = s->r->exits[s->r->shape[here->type] & 63];
    if (!all) { go_lost(s, i); return; }
    int ex = (all & ~forbid) ? (all & ~forbid) : all;
    int d = pick_exit(s, o, x, y, ex, (dir + 2) & 3);
    /* panneau (case drapeau 0x10, objet 0x14 état 8) */
    if (here->flags & TF_SIGN) {
        int sg = sign_at(s, x, y);
        Obj *sn = sg ? &W->o[sg] : NULL;
        if (sn) {
            int t2 = sn->sign_tgt[2], t1 = sn->sign_tgt[1], t0 = sn->sign_tgt[0];
            if (t2 && W->o[t2].cls == CL_GATE && leave_time(s, o, 8000) && (all & (1 << sn->sign_dir[2]))) { face(s, o, sn->sign_dir[2]); return; }
            if (t1 && W->o[t1].cls == CL_SHOP && shop_decide(s, i, t1, 0) && (int)(rnd(s, 0x8000) % 16) > 8 && (all & (1 << sn->sign_dir[1]))) { face(s, o, sn->sign_dir[1]); return; }
            if (t0 && W->o[t0].cls == CL_RIDE) {
                Obj *r = &W->o[t0];
                const RideModel *m = &s->r->ride[r->model];
                if (!(o->ridden & (1u << (m->bit & 31))) &&
                    (int)(rnd(s, 0x8000) % 256) + m->delay * 4 + W->r_excite[r->model] + W->r_seats[r->model] * 4 > 200 &&
                    (all & (1 << sn->sign_dir[0]))) { face(s, o, sn->sign_dir[0]); return; }
            }
        }
    }
    face(s, o, d);
}

/* choix d'une sortie (0x22E22) */
static int pick_exit(Sim *s, Obj *o, int x, int y, int ex, int back)
{
    int f = s->r->forced[(ex & 15) * 4 + o->dir];
    if (f >= 0) return f;
    int opts = ex & ~(1 << back), cand[4], nc = 0;
    for (int d = 0; d < 4; d++) if (opts & (1 << d)) cand[nc++] = d;
    if (!nc) return back;
    int k = (int)(rnd(s, 0x10000) & (unsigned)nc);
    if (k > nc - 1) k = nc / 2;
    int d = cand[k];
    if (d != o->dir) {
        /* 0x22E22 lit les sorties de la case voisine en 0xB4990[PROPRIÉTÉS] (mot +0 de 0xB44D9) et non 0xB4990[forme]
           (+3) comme pour la case courante : bug d'origine gardé, vérifié dans le code machine en 0x23F1A / 0x23F7C / 0x23FC7 (movzwl 0xB44D9 puis
           movzbl 0xB4990) : pour une allée, propriété 2 → sorties de la forme 2 */
        int np = props_at(s, x + DX[d], y + DY[d]);
        int nex = (uint32_t)np < 0x10000 - 0x4990 ? s->r->tab[0x4990 + np] : 0;
        if (!(opts & (1 << o->dir))) {
            if ((nex & (1 << back)) && !(nex & (1 << d)) && (rnd(s, 0x10000) & 4)) d = (d + 2) & 3;
        } else if ((nex & (1 << back)) && (rnd(s, 0x10000) & 4)) d = o->dir;
    }
    return d;
}

/* ------------------------------------------------------- file d'attente */

static void become_head_or_follow(Sim *s, int i)
{
    Obj *o = &W->o[i];
    /* 0x243DD se range derrière n'importe quel visiteur en attente (état 12, +0x1E nul) de la case, sans regarder si
       l'attraction est ouverte ni à quelle attraction il attend (il en prend le +0x16). Le remake refusait de se ranger
       devant une attraction fermée : 4 visiteurs de moins dans la file de l'attraction 112 (fermée) du parc de démo */
    /* en marchant, il se range derrière un visiteur qui attend sans suiveur sur sa case ; s'ils ont tous un
       suiveur, il prend le sens du plus avancé (somme des sous-positions la plus petite) pour les longer */
    Tile *t = tile_at(s, obj_tx(o), obj_ty(o));
    int sdir = -1, best = 1000;
    for (int k = t ? t->occ : 0; k; k = W->o[k].tnext) {
        Obj *q = &W->o[k];
        if (k == i || q->cls != CL_PEEP || q->state != P_QWAIT) continue;
        if (q->follower) {
            int sum = (q->x & 255) + (q->y & 255);
            if (sdir < 0 || sum < best) { sdir = q->dir; best = sum; }
            continue;
        }
        {   /* jamais derrière quelqu'un qui me suit déjà (sinon la file boucle sur elle-même) */
            int cyc = 0;
            for (int f = o->follower, n = 0; f && n < 400; f = W->o[f].follower, n++) if (f == k) { cyc = 1; break; }
            if (cyc) continue;
        }
        q->follower = (int16_t)i;
        /* 0x243DD : il part de la place de celui qui attend, sens inverse, et recule de 0x60 en suivant
           la file (virages compris) ; puis il se retourne vers l'avant */
        o->x = q->x; o->y = q->y;
        int d = (q->dir + 2) & 3, sp = o->speed ? o->speed : 16;
        for (int rem = 0x60; rem > 0; rem -= sp) {
            if ((o->x & 255) == 128 && (o->y & 255) == 128) {
                int tx = o->x >> 8, ty = o->y >> 8;
                int sh = in_map(tx, ty) ? s->r->shape[W->map[ty][tx].type] : 0;
                int all = sh < 32 ? s->r->qx[sh] & 15 : 0, m = all & ~(1 << ((d + 2) & 3));   /* 0xB49D3[forme] */
                if (m == all) { if (m & (1 << d)) m = 1 << d; }
                else if (!m) {             /* bout de file : 0x243DD s'arrête là (renvoie 0) ; il reste en état 10, tourné vers l'arrière */
                    obj_place(s, i); o->dir = (int16_t)d; peep_set_walk_anim(s, o);
                    return;
                }
                d = s->r->tr_pick[m & 15] & 3;   /* 0xB4970 */
            }
            o->x += DX[d] * sp; o->y += DY[d] * sp;   /* 0x18A44 : pas de +0x13 (vitesse) */
        }
        obj_place(s, i);
        o->dir = (int16_t)((d + 2) & 3); o->since = W->clock; o->state = P_QWAIT; o->steps = 0;
        o->link = q->link;                                 /* +0x16 = celui du visiteur qu'il suit */
        set_slot(s, o, SL_TIRED);
        if (W->o[o->link].cls == CL_RIDE) W->o[o->link].waiting++;
        return;
    }
    if (sdir >= 0 && t) {                                  /* 0x243DD, fin */
        int sh = s->r->shape[t->type], ex = sh < 32 ? s->r->qx[sh] & 15 : 0, m;
        if (!(ex & (1 << sdir))) { m = 1 << ((sdir + 2) & 3); if (!m) m = 1 << o->dir; }
        else m = (ex & ~(1 << sdir)) ? ex & ~(1 << sdir) : ex;
        int nd = s->r->tr_pick[m & 15] & 3;
        if (nd != o->dir) face(s, o, nd);
        if (nd == 1 || nd == 3) o->y = (o->y & ~255) | 0x80; else o->x = (o->x & ~255) | 0x80;
    }
}

static int door_obj_at(Sim *s, int x, int y)
{
    Tile *t = tile_at(s, x, y);
    return t && t->bld && W->o[t->bld].cls == CL_DOOR && W->o[t->bld].state == 0 ? t->bld : 0;
}

/* État 10 (0x243DD) : dans la file. Décision au centre exact d'une case (sous-position 0x80, 0x80) ;
   sorties = 0xB49D3[forme] moins l'arrière (0xB491C) ; entrée de l'attraction devant (0xB4B14[masque]) :
   tête de file si la place est libre et l'attraction ouverte ; sinon demi-tour. Puis un pas ; hors de la
   file → égaré ; sur la nouvelle case, il se range derrière un visiteur qui attend (état 12) sans suiveur. */
static void queue_walk(Sim *s, int i)
{
    Obj *o = &W->o[i];
    const Rules *R = s->r;
    if ((o->x & 255) == 128 && (o->y & 255) == 128) {
        if (o->nobub) { o->nobub = 0; goto step; }        /* +5 & 2 : un pas sans décider (entrée dans la file) */
        int x = obj_tx(o), y = obj_ty(o), dir = o->dir;
        if (!(props_at(s, x, y) & TP_QUEUE)) { go_lost(s, i); set_slot(s, o, SL_WALK + o->dir); return; }
        int sh = R->shape[W->map[y][x].type], ex = sh < 32 ? R->qx[sh] & 15 : 0;
        int m = ex & ~(1 << ((dir + 2) & 3)), nd = dir, dd = R->qdir[m & 15] & 3, door = 0;
        if (m == ex) {
            door = door_obj_at(s, x + DX[dd], y + DY[dd]);
            if (!door) {
                int nm;
                if (!((1 << dir) & m)) { nm = m & (int)rnd(s, 0x8000); if (!nm) nm = m; }
                else nm = 1 << dir;
                nd = R->tr_pick[nm & 15];
            }
        } else if (m == 0) {                              /* bout de file : une allée voisine → on repart marcher */
            for (int k = dir, c = 0; c < 4; c++, k = (k + 1) & 3)
                if (tile_is_path(s, x + DX[k], y + DY[k])) {
                    if (!o->qflag) { o->variant = 0; o->state = P_WALK; o->steps = (int16_t)(256 / (o->speed ? o->speed : 16)); face(s, o, k); return; }
                    o->qflag = 0; break;
                }
            nd = R->tr_pick[ex & 15];
        } else {
            if (!(props_at(s, x + DX[dd], y + DY[dd]) & TP_QUEUE)) {
                door = door_obj_at(s, x + DX[dd], y + DY[dd]);
                if (!door) nd = R->tr_pick[(ex & ~m) & 15];
            } else nd = R->tr_pick[m & 15];
        }
        if (door) {
            Obj *r = &W->o[W->o[door].link];
            if (r->cls == CL_RIDE && !r->head && r->open == 1 && P->open) {
                r->head = (int16_t)i; o->link = W->o[door].link; o->since = W->clock;
                face(s, o, dd); set_slot(s, o, SL_TIRED);
                o->qflag = 0; o->follower = 0; o->state = P_QWAIT; r->waiting++;
                return;
            }
            nd = R->tr_pick[(ex & ~m) & 15];                /* place prise ou attraction fermée : demi-tour */
        }
        face(s, o, nd);
    }
step:
    anim_step(s, o, 4);
    {
        int t0 = o->tile;
        obj_move(s, i);
        if (o->tile != t0 && !(props_at(s, obj_tx(o), obj_ty(o)) & TP_QUEUE)) { go_lost(s, i); return; }
    }
    become_head_or_follow(s, i);
}

static void queue_wait(Sim *s, int i)
{
    Obj *o = &W->o[i];
    /* 0x24DFE : tous les 4 ticks ; sur une image marquée +5 & 1 (1re du cycle) le visiteur reste figé et ne
       rejoue son geste d'attente que quand (horloge - arrivée) % 500 == 0 ; sinon l'image suivante */
    if (!(W->ticks & 3) && (!frame_is_last(s, o->frame) || (uint32_t)(W->clock - o->since) % 500 == 0))
        o->frame = (int16_t)anim_next(s->anim, o->frame);
    if (W->ticks % 24) return;
    Obj *r = &W->o[o->link];
    if (r->cls != CL_RIDE || r->open != 1 || W->clock - o->since > 6000) {
        if (r->cls == CL_RIDE && r->head == i) { r->head = 0; r->waiting = 0; }
        o->state = P_QADV;
        return;
    }
    if (r->head != i) {                  /* garde-fou du remake : personne devant moi (maillon perdu) → j'avance */
        int found = 0, x = obj_tx(o), y = obj_ty(o);
        for (int d = -1; d < 4 && !found; d++) {
            Tile *t = tile_at(s, d < 0 ? x : x + DX[d], d < 0 ? y : y + DY[d]);
            for (int k = t ? t->occ : 0; k && !found; k = W->o[k].tnext) found = W->o[k].follower == i && W->o[k].cls == CL_PEEP;
        }
        if (!found) { o->state = P_QADV; return; }
    }
    peep_mood(s, i);
    needs(s, i, 1);                      /* 0x24DFE : 0x2789A(visiteur, 0) — la pause est permise en file aussi */
}

/* État 52 : la file avance d'une place, un maillon par tick */
static void queue_advance(Sim *s, int i)
{
    Obj *o = &W->o[i];
    if (o->follower) {
        Obj *f = &W->o[o->follower];
        if (f->cls == CL_PEEP) { if (f->state == P_PAUSE || f->state == P_FPAUSE) f->resume = P_QADV; else if (f->state == P_QWAIT) f->state = P_QADV; }   /* seulement un visiteur qui attend (garde-fou : maillon périmé) */
    }
    o->follower = 0;
    o->state = P_QWALK;
    peep_set_walk_anim(s, o);
    o->steps = (int16_t)steps_to_center(o);
}

/* ------------------------------------------------------------- arrivée */

static void arrive(Sim *s, int i)
{
    Obj *o = &W->o[i];
    obj_move(s, i); anim_step(s, o, 4);
    o->steps--;
    int x = obj_tx(o), y = obj_ty(o);
    if (!in_map(x, y) || x == 0 || x == 63) { obj_free(s, i); return; }
    if (o->steps != 0) return;
    for (int d = 0; d < 4; d++)
        if (tile_is_path(s, x + DX[d], y + DY[d])) {
            /* 0x2223B → 0x282E7 : tourné vers l'allée, +0x14 = 256 / vitesse : il fait le pas jusqu'au centre de l'allée
               avant de décider (le remake décidait sur place, hors allée, et passait égaré) */
            o->state = P_WALK; face(s, o, d); o->steps = (int16_t)(256 / (o->speed ? o->speed : 16));
            return;
        }
}

/* État 4 (0x223C1) : +0x20 = 0 avancer jusqu'au bord ; contrôle d'affluence (0x6804A contre +0x47
   de la fiche) : refoulé -> −250 de bonheur, état 0x40 vers l'arrêt ; sinon 10 ticks d'arrêt.
   +0x20 = 1 : payer, demi-tour (0xB48EC), revenir au centre (|0x80 − sous-pos| / vitesse).
   +0x20 = 2 : centré, sens (+0x58) et état (+0x0D) d'avant. */
static void gate(Sim *s, int i)
{
    Obj *o = &W->o[i];
    anim_step(s, o, 4);
    if (o->sub != 1) obj_move(s, i);
    if (--o->steps > 0) return;
    if (o->sub == 0) {
        int a = econ_bus_passengers(s, 0), c = P->last_bus;
        if (a >= c || c == 0 || rnd(s, c) < a) { o->sub = 1; o->steps = 10; o->last = W->clock; return; }
        o->happy = (int16_t)clamp16(o->happy - 250);           /* refoulé */
        o->state = P_LEAVE; o->gx = W->stop_x; o->gy = W->stop_y; o->detour = 0; o->steps = 0;
        return;
    }
    if (o->sub == 1) {
        int axis = (o->dir & 1) ? (o->x & 255) : (o->y & 255);
        int back = abs(0x80 - axis);
        face(s, o, (o->dir + 2) & 3);
        o->steps = (int16_t)(back / (o->speed ? o->speed : 1)); if (o->steps < 1) o->steps = 1;
        P->present++; P->year_visitors++; P->total_visitors++;
        o->in_park = 1; o->last = W->clock; o->stay = 0;
        int pay = P->entry_price;
        if (o->money < pay) o->money = 0; else o->money -= pay;
        P->money += pay; P->m_entries += pay; P->year_entries += pay;
        peep_mood(s, i);
        o->sub = 2;
        return;
    }
    o->x = (o->x & ~255) | 128; o->y = (o->y & ~255) | 128; obj_place(s, i);
    o->steps = 0; face(s, o, o->bdir);
    o->state = o->saved ? o->saved : P_WALK;
    peep_mood(s, i);
}

/* ------------------------------------------------------------ départ */

/* État 6 (0x2293A) : égaré. Au bout du pas : humeur, chemin vers la cible ; arrivé ou impossible → nouvelle
   cible (0x22834) ; sur une allée qui a des sorties → il se remet à marcher (état 8) ; puis il avance. */
static void lost_state(Sim *s, int i)
{
    Obj *o = &W->o[i];
    anim_step(s, o, 4);
    if (--o->steps < 1) {
        peep_mood(s, i);
        o->steps = (int16_t)(256 / (o->speed ? o->speed : 16));
        int d = pathfind(s, i, 0x96, MASK_PEEP);
        if (d == 4 || d < 0) { retarget(s, i); o->steps = 1; return; }
        int x = obj_tx(o), y = obj_ty(o);
        int ex = in_map(x, y) && (s->r->props[W->map[y][x].type] & TP_PATH) ? s->r->exits[s->r->shape[W->map[y][x].type] & 63] : 0;
        if (ex) {
            o->steps = 0; o->state = P_WALK;
            /* bug d'origine corrigé : 0x2293A teste le n° de sens (0..3) contre le masque des sorties (bits 1/2/4/8), si
               bien que le sens du chemin était presque toujours remplacé par la 1re sortie de la case ; à côté d'un bout de
               file refusé, le visiteur y retournait sans fin (égaré ↔ marche). Ici : bit du sens. */
            if (!((1 << d) & ex)) d = s->r->tr_pick[ex & 15];
            face(s, o, d); o->detour = 0;
            return;
        }
        face(s, o, d);
    }
    obj_move(s, i);
}

/* État 0x40 (0x22BA6) : vers l'arrêt du bus (+0x56/+0x57). Arrivé : une voisine 0xED au hasard, état 0x1E.
   Enfermé : état 0x20. Devant le portail (x 31-33, y 58-59) en plein contournement : on le lâche une fois. */
static void leave_state(Sim *s, int i)
{
    Obj *o = &W->o[i];
    anim_step(s, o, 4);
    if (--o->steps < 1) {
        peep_mood(s, i);
        o->steps = (int16_t)(256 / (o->speed ? o->speed : 16));
        int retried = 0, d;
        for (;;) {
            d = pathfind(s, i, 0x96, MASK_PEEP);
            if (d == 4) break;
            if (d < 0) { o->state = P_STUCK; o->timer = o->steps; return; }
            int x = obj_tx(o), y = obj_ty(o);
            if (x < 0x1F || x > 0x21 || y < 0x3A || y > 0x3B || !o->detour || retried) { face(s, o, d); obj_move(s, i); return; }
            o->detour = 0; retried = 1;
        }
        int x = obj_tx(o), y = obj_ty(o), r = (int)(rnd(s, 0x8000) & 3);
        for (int k = 0; k < 4; k++, r = (r + 1) & 3)
            if (in_map(x + DX[r], y + DY[r]) && W->map[y + DY[r]][x + DX[r]].type == T_PARKEXIT) face(s, o, r);
        o->state = P_EXIT; o->sub = 0;
        return;
    }
    obj_move(s, i);
}

/* État 0x20 (0x2276C) : coincé. Toutes les 50 tops : bonheur = seuil « mécontent », chemin (masque 0x29C1) ;
   s'il y en a un → état 6. */
static void stuck(Sim *s, int i)
{
    Obj *o = &W->o[i];
    W->stuck_count++;                                    /* +0x634 */
    if (--o->timer > 0) return;
    o->timer = 50;
    o->happy = P->happy_lo;
    {   /* remake : coincé sur une case d'attraction, de boutique ou de bâtiment (où 0x2293A ne trouve jamais de chemin,
           boucle sans fin de l'original) → reposé au centre de l'allée la plus proche (rayon 3) */
        int x = obj_tx(o), y = obj_ty(o);
        if (props_at(s, x, y) & (TP_RIDE | TP_SHOP | TP_BUILDING | TP_DOOR)) {
            for (int r = 1; r <= 3; r++)
                for (int dy = -r; dy <= r; dy++) for (int dx = -r; dx <= r; dx++) {
                    if (abs(dx) != r && abs(dy) != r) continue;
                    if (!(props_at(s, x + dx, y + dy) & TP_PATH) || (props_at(s, x + dx, y + dy) & TP_QUEUE)) continue;
                    obj_center(s, i, x + dx, y + dy);
                    o->state = P_WALK; o->steps = 0; o->link = 0; peep_set_walk_anim(s, o);
                    return;
                }
        }
    }
    int d = pathfind(s, i, 0x96, MASK_STUCK);
    if (d >= 0 && d <= 4) { o->state = P_LOST; o->steps = 0; peep_set_walk_anim(s, o); }
}

/* File du bus : 0xB8B9C = 128, soit deux places par case. */
#define BUSQ_STEP 128

static int sub_along(const Obj *q, int d) { return (d & 1) ? (q->x & 255) : (q->y & 255); }
static void set_sub(Obj *o, int d, int v)
{
    if (d & 1) o->x = (o->x & ~255) | (v & 255); else o->y = (o->y & ~255) | (v & 255);
}

/* 0x26BDE(visiteur, 0x22, 0x88, 128) : se ranger dans la file du bus.
   Sur sa case : le dernier de la file (en état 0x22) — place la plus haute pour les sens N/O, la plus
   basse pour E/S. Juste derrière lui : on se cale au milieu de sa place (n × 128 + 64), même sens,
   +0x28 = 128, 1. Plus loin derrière : on avance dans son sens, −1. Devant lui : demi-tour, −1.
   Personne sur la case : si une voisine est l'arrêt 0x88 et qu'on est dans la moitié qui y touche,
   on se cale et on devient la tête ; si une voisine a un visiteur en file qui va dans ce sens et qui
   est dans la moitié du bord commun, on se range derrière ; sinon 0. */
static int busq_join(Sim *s, int i)
{
    Obj *o = &W->o[i];
    int x = obj_tx(o), y = obj_ty(o), sp = BUSQ_STEP;
    int hi = -1, lo = 0x7F;
    Obj *ref = NULL;
    for (int k = W->map[y][x].occ; k; k = W->o[k].tnext) {
        Obj *q = &W->o[k];
        if (k == i || q->cls != CL_PEEP || q->state != P_BUSQ) continue;
        int v = sub_along(q, q->dir) / sp;
        if ((q->dir == 0 || q->dir == 3) && v > hi) { hi = v; ref = q; }
        if ((q->dir == 1 || q->dir == 2) && v < lo) { lo = v; ref = q; }
    }
    if (hi == -1 && lo == 0x7F) {
        for (int d = 0; d < 4; d++) {
            int nx = x + DX[d], ny = y + DY[d];
            if (!in_map(nx, ny)) continue;
            int mine = sub_along(o, d);
            int near = (d == 0 || d == 3) ? mine <= sp : mine >= 256 - sp;
            if (W->map[ny][nx].type == T_BUSSTOP) {
                if (near) { set_sub(o, d, (d == 0 || d == 3) ? sp / 2 : 256 - sp / 2); face(s, o, d); o->qslot = sp; obj_place(s, i); return 1; }
                continue;
            }
            for (int k = W->map[ny][nx].occ; k; k = W->o[k].tnext) {
                Obj *q = &W->o[k];
                if (q->cls != CL_PEEP || q->state != P_BUSQ || q->dir != d) continue;
                int qs = sub_along(q, d);
                int qnear = (d == 0 || d == 3) ? qs >= 256 - sp : qs <= sp;
                if (qnear && near) {
                    set_sub(o, d, (d == 0 || d == 3) ? sp / 2 : 255 - sp / 2);
                    face(s, o, q->dir); o->qslot = sp; obj_place(s, i); return 1;
                }
            }
        }
        return 0;
    }
    int rs = sub_along(ref, ref->dir) / sp, ms = sub_along(o, ref->dir) / sp;
    int behind = hi != -1 ? rs < ms : ms < rs;
    int adjacent = hi != -1 ? rs + 1 == ms : rs - 1 == ms;
    if (behind) {
        if (adjacent) { set_sub(o, ref->dir, ms * sp + sp / 2); face(s, o, ref->dir); o->qslot = sp; obj_place(s, i); return 1; }
        face(s, o, ref->dir);
    } else face(s, o, (ref->dir + 2) & 3);
    return -1;
}

/* État 0x1E (0x266D7) : vers l'arrêt du bus par pas de 128 ; à chaque pas, 0x26BDE ; sans file,
   le sens va vers l'arrêt (+0x2CA) par l'axe le plus long ; hors carte (> 62) : disparaît. */
static void exit_state(Sim *s, int i)
{
    Obj *o = &W->o[i];
    anim_step(s, o, 4);
    if (o->steps != 0) obj_move(s, i);
    if (--o->steps >= 1) return;
    needs(s, i, 1);                      /* 0x266D7 : 0x2789A(visiteur, 0), pause comprise */
    if (o->state != P_EXIT) return;
    if (o->sub == 1) {
        /* sur l'arrêt (0x22BA6) : une voisine 0xED (trottoir) au hasard, puis une case entière dans ce sens */
        int x = obj_tx(o), y = obj_ty(o), r = (int)rnd(s, 4);
        for (int k = 0; k < 4; k++, r = (r + 1) & 3)
            if (in_map(x + DX[r], y + DY[r]) && W->map[y + DY[r]][x + DX[r]].type == T_PARKEXIT) face(s, o, r);
        o->sub = 0; o->steps = (int16_t)(256 / (o->speed ? o->speed : 1));
        return;
    }
    o->steps = (int16_t)(BUSQ_STEP / (o->speed ? o->speed : 1));
    int r = busq_join(s, i);
    if (r == 1) { o->state = P_BUSQ; o->steps = 0; return; }
    int x = obj_tx(o), y = obj_ty(o);
    if (r == 0) {
        int dx = W->stop_x - x, dy = W->stop_y - y;
        if (abs(dy) < abs(dx)) face(s, o, dx < 1 ? 3 : 1); else face(s, o, dy < 1 ? 0 : 2);
    }
    int nx = x + DX[o->dir], ny = y + DY[o->dir];
    if (nx < 0 || ny < 0 || nx > 62 || ny > 62) vanish(s, i);
}

/* État 0x22 (0x2698E) : rangé (+0x28 = 128) et la case devant est l'arrêt -> monte dans un bus voisin
   en état 0x18 ou 0x16 (sort du parc, état 0x1C) ou attend ; sinon, un visiteur en file sur la
   case devant -> attend ; sinon on repart (état 0x1E). */
static void bus_queue(Sim *s, int i)
{
    Obj *o = &W->o[i];
    int x = obj_tx(o), y = obj_ty(o), nx = x + DX[o->dir], ny = y + DY[o->dir];
    if (o->qslot == BUSQ_STEP && in_map(nx, ny)) {
        if (W->map[ny][nx].type == T_BUSSTOP) {
            Obj *b = &W->o[W->bus];
            if (b->cls == CL_BUS && (b->state == BUS_UNLOAD || b->state == BUS_WAIT)
                && abs(obj_tx(b) - nx) + abs(obj_ty(b) - ny) == 1) {
                peep_leave_park(s, i);
                o->state = P_BUS; obj_unplace(s, i);
                o->next = b->follower; b->follower = (int16_t)i;
            }
            return;
        }
        if (count_on_tile(s, nx, ny, CL_PEEP, P_BUSQ)) return;
    }
    o->state = P_EXIT; o->steps = 0; o->qslot = 0;
    peep_set_walk_anim(s, o);
}

/* ------------------------------------------------ attraction, boutique, toilettes */

static void after_ride(Sim *s, int i)
{
    Obj *o = &W->o[i];
    if (!walk(s, i)) return;
    Obj *r = &W->o[o->link];
    int m = r->cls == CL_RIDE ? r->model : 0;
    peep_mood(s, i);
    o->last = W->clock; o->rides++;
    int x = obj_tx(o), y = obj_ty(o), d = -1;
    if (tile_is_path(s, x + DX[o->dir], y + DY[o->dir])) d = o->dir;
    for (int k = 0; k < 4 && d < 0; k++) if (tile_is_path(s, x + DX[k], y + DY[k])) d = k;
    if (d < 0 && tile_is_path(s, x, y)) d = o->dir;
    if (d < 0) { face(s, o, (o->dir + 2) & 3); go_lost(s, i); return; }
    face(s, o, d);
    /* nausée : seuils selon la catégorie +0xB3 du modèle */
    static const int8_t A[10] = { 12, 15, 16, 15, 14, 16, 16, 17, 18, 15 }, B[10] = { 14, 15, 16, 15, 15, 16, 16, 18, 20, 10 };
    const RideModel *rm = &s->r->ride[m];
    int c = rm->naus, a = c < 10 ? A[c] : 16, b = c < 10 ? B[c] : 16;
    int sub = W->r_excite[m] / 16 + rm->delay;
    a -= sub; b -= sub; if (a < 4) a = 4; if (b < 4) b = 4;
    if (o->food > a || o->drink > b) {
        o->carry |= 4; o->drop = (int16_t)(1 + rnd(s, 8));
        o->state = P_UNLOAD; peep_mood(s, i);          /* gains d'après-tour appliqués une 2e fois */
    }
    o->state = P_WALK; o->steps = 0; o->link = 0;
}

static void direct(Sim *s, int i)
{
    Obj *o = &W->o[i];
    if (!walk(s, i)) return;
    Obj *r = &W->o[o->link];
    if (r->cls == CL_RIDE && r->phase == 0 && r->open == 1 && r->aboard < r->seats) { peep_board(s, o->link, i); return; }
    o->state = P_WALK; face(s, o, (o->dir + 2) & 3); o->steps = (int16_t)(256 / o->speed);
}

static void shop_states(Sim *s, int i)
{
    Obj *o = &W->o[i];
    Obj *b = &W->o[o->link];
    int alive = b->cls == CL_SHOP;
    switch (o->state) {
    case P_SHOPGO: {                    /* 0x25E1B (état 0x14) : un pas, image suivante tous les 4 tops ; au bout du compte
                                           (0x80 / vitesse + 1 au départ : il passe juste le bord de la case de la boutique),
                                           nouveau compte de 256 / vitesse et sens vers la case de la boutique (+0x49), un axe
                                           à la fois ; arrivé → état 0x38. PAS de recentrage sur la case : il reste au bord,
                                           devant le comptoir (le remake le remettait au centre, dans la boutique). */
        obj_move(s, i); anim_step(s, o, 4);
        if (--o->steps > 0) return;
        o->steps = (int16_t)(256 / (o->speed ? o->speed : 16));
        /* +0x49 = case de l'objet principal de la boutique ; le remake n'a qu'un objet et ne laisse entrer que par sa case
           d'ancrage (ax, ay) : c'est elle qui sert de but (la position de l'objet chargé de DEMO.GY peut être ailleurs) */
        int dx = (alive ? b->ax : obj_tx(o)) - obj_tx(o), dy = (alive ? b->ay : obj_ty(o)) - obj_ty(o);
        if (abs(dy) < abs(dx)) face(s, o, dx < 1 ? 3 : 1);
        else if (dy == 0) { o->state = P_SHOPWAIT; return; }
        else face(s, o, dy < 1 ? 0 : 2);
        return;
    }
    case P_SHOPWAIT: {
        if (!alive) { o->state = P_BACK; o->steps = 0; return; }
        anim_step(s, o, 4);
        int first = 0;
        for (int k = W->map[obj_ty(o)][obj_tx(o)].occ; k; k = W->o[k].tnext) {
            Obj *q = &W->o[k];
            if (q->cls == CL_PEEP && (q->state == P_SHOPWAIT || q->state == P_SERVED || q->state == P_GAME)) { first = k; break; }
        }
        if (first == i) {
            o->state = P_SERVED;
            const ShopModel *m = &s->r->shop[b->model];
            if (m->serv) { b->serv_frame = (int16_t)anim_next(s->anim, anim_first(s->anim, m->serv)); }
        }
        return;
    }
    case P_SERVED: {
        if (!alive) { o->state = P_BACK; o->steps = 0; return; }
        const ShopModel *m = &s->r->shop[b->model];
        if (m->cat == 8) {
            ride_pay_owed(s, b, 1);
            b->player = (int16_t)i;
            int won = shop_transaction(s, i);
            obj_set_anim(s, b, won ? m->win : m->lose);
            o->state = P_GAME;
            return;
        }
        /* 0x260F4 : image de service +0x5F nulle (pas d'animation, ou déjà finie pour un autre client servi en même
           temps) → la vente se fait aussitôt. Le remake avançait l'image 0, qui ne revient jamais à la première : les
           clients servis ensemble à un comptoir restaient plantés (parc de démo, boutique 106) */
        if (!m->serv || !b->serv_frame) { shop_transaction(s, i); ride_pay_owed(s, b, 1); o->state = P_BACK; o->steps = 0; return; }
        if (W->ticks % 3) return;
        b->serv_frame = (int16_t)anim_next(s->anim, b->serv_frame);
        if (b->serv_frame == anim_first(s->anim, m->serv)) { b->serv_frame = 0; shop_transaction(s, i); o->state = P_BACK; o->steps = 0; }
        return;
    }
    case P_GAME:
        if (!alive) { o->state = P_BACK; o->steps = 0; return; }
        if (W->ticks % 4) return;
        if (frame_is_last(s, b->frame)) {
            b->player = 0; obj_set_anim(s, b, s->r->shop[b->model].icon);
            o->state = P_BACK; o->steps = 0;
        }
        return;
    }
}

/* État 24 : ressortir vers la case sauvegardée */
/* État 24 (0x2641F) : retour vers la case d'où il est parti (+0x56/+0x57), un axe à la fois. Arrivé : nouvelle
   cible (0x22834), sens d'avant (+0x58) sauf s'il fait demi-tour, état 8 sur une allée (+5 |= 2) sinon 6. */
static void back_state(Sim *s, int i)
{
    Obj *o = &W->o[i];
    anim_step(s, o, 4);
    if (o->steps != 0) {
        obj_move(s, i);
        o->cash = 0;
        if (--o->steps > 0) return;
    }
    int sp = o->speed ? o->speed : 16;
    o->steps = (int16_t)((0x180 - (o->y & 255)) / sp);    /* tel quel : la sous-position en y, quel que soit le sens */
    int x = obj_tx(o), y = obj_ty(o), ddx = x - o->bx, ddy = y - o->by;
    if (abs(ddy) < abs(ddx)) { face(s, o, ddx < 1 ? 1 : 3); return; }
    if (ddy) { face(s, o, ddy < 1 ? 2 : 0); return; }
    retarget(s, i);
    int nd = o->dir;
    if (o->bdir != ((nd + 2) & 3)) nd = o->bdir;
    o->link = 0;
    if (tile_is_path(s, x, y)) { o->state = P_WALK; o->nobub = 1; } else o->state = P_LOST;
    o->steps = 0;
    face(s, o, nd);
}

static void toilet_states(Sim *s, int i)
{
    Obj *o = &W->o[i];
    if (o->state == P_TOILGO) {
        if (!walk(s, i)) return;
        Obj *T = &W->o[o->link];
        if (T->cls != CL_TOILET) { o->state = P_BACK; o->steps = 0; return; }
        o->timer = (int16_t)(s->r->decor[T->model].dur + (o->food + o->drink) * 4);
        if (o->timer < 1) o->timer = 1;
        T->served++; P->toilet_use++;
        o->state = P_TOILET;
        return;
    }
    if (--o->timer > 0) return;
    peep_mood(s, i);
    o->dir = o->bdir;
    o->state = P_BACK; o->steps = 0;
    peep_set_walk_anim(s, o);
}

/* -------------------------------------------------------------- aiguillage */

void peep_epilogue_reset(Sim *s) { P->n_unhappy = P->n_meh = P->n_happy = 0; W->stuck_count = W->lost_count = W->leave_count = 0; }   /* 0x21681 */

void peep_tick(Sim *s, int i)
{
    Obj *o = &W->o[i];
    switch (o->state) {
    case P_ARRIVE: arrive(s, i); break;
    case P_GATE: gate(s, i); break;
    case P_WALK:
        if (walk(s, i)) walk_decide(s, i);
        break;
    case P_LOST: lost_state(s, i); W->lost_count++; break;
    case P_LEAVE: leave_state(s, i); W->leave_count++; break;
    case P_STUCK: stuck(s, i); break;
    case P_EXIT: exit_state(s, i); break;
    case P_BUSQ: bus_queue(s, i); break;
    case P_QWALK: queue_walk(s, i); break;
    case P_QWAIT: queue_wait(s, i); break;
    case P_QADV: queue_advance(s, i); break;
    case P_RIDE:
        if (W->ticks % 8 == 0 && W->o[o->link].cls == CL_RIDE && W->o[o->link].phase == 1) peep_mood(s, i);
        break;
    case P_UNLOAD: after_ride(s, i); break;
    case P_BOAT: case P_KART: peep_track(s, i); break;
    case P_FLY: case P_FLY2: case P_FLY3: fly_state(s, i); break;
    case P_FLOOR: floor_state(s, i); break;
    case P_DIRECT: direct(s, i); break;
    case P_SHOPGO: case P_SHOPWAIT: case P_SERVED: case P_GAME: shop_states(s, i); break;
    case P_BACK: back_state(s, i); break;
    case P_TOILGO: case P_TOILET: toilet_states(s, i); break;
    case P_PAUSE:
        anim_step(s, o, 4);
        if (--o->timer <= 0) { o->state = (uint8_t)o->resume; o->pause_cd = 48; if (o->state == P_QWAIT) set_slot(s, o, SL_TIRED); else peep_set_walk_anim(s, o); }
        break;
    case P_FPAUSE:
        anim_step(s, o, 4);
        if (--o->pause_cd <= 0) {
            set_slot(s, o, o->happy < P->happy_lo ? SL_BORED : o->happy < P->happy_hi ? SL_UNHAPPY : SL_HAPPY);
            o->state = P_PAUSE; o->timer = 32; o->pause_cd = 32;
        }
        break;
    case P_VOMIT:                        /* 0x25339 : image suivante 3 tops sur 4 ; fini sur l'image marquée */
        if (W->ticks & 3) o->frame = (int16_t)anim_next(s->anim, o->frame);
        if (frame_is_last(s, o->frame)) { o->state = P_WALK; peep_set_walk_anim(s, o); }
        break;
    case P_BUS: break;
    default: o->state = P_WALK; o->steps = 0; break;
    }
    if (W->o[i].cls != CL_PEEP) return;
    if (o->bubble_timer > 0) { o->bubble_timer--; if ((W->ticks & 3) == 0) o->bubble_frame = (int16_t)anim_next(s->anim, o->bubble_frame); }
    if (o->in_park) {
        if (o->happy <= P->happy_lo) P->n_unhappy++;
        else if (o->happy <= P->happy_hi) P->n_meh++;
        else P->n_happy++;
    }
    /* 0x21B07 : feux d'artifice (P+0x77 = 1), tous les 16 tops : bonheur += min(10, (horloge − P+0x78) / 128 + 1) */
    if (P->fw == 1 && !(W->ticks & 15)) {
        unsigned b = (unsigned)((uint32_t)(W->clock - (uint32_t)P->fw_start) >> 7) + 1;
        o->happy = (int16_t)(o->happy + (int)((uint16_t)b > 10 ? 10 : (uint16_t)b));
    }
    /* 0x21B4A : tous les 16 tops pendant un épisode (w = 0xB14CC), sauf les visiteurs protégés (+5 & 0x80) ;
       le cas w & 8 (beau temps) n'est jamais tiré par 0x12B1F */
    int wt = W->weather;
    if ((wt & 0xF) && !(W->ticks & 15)) {
        if (wt & 8) { o->happy = (int16_t)(o->happy + wt / 4 + 1); stay_add(o, -(wt + 8)); o->last -= wt / 2 + 8; }
        else if (!o->umbrella) { o->happy = (int16_t)(o->happy - (wt / 2 + 1)); stay_add(o, 2 * wt + 8); o->last += wt + 8; }
    }
}
