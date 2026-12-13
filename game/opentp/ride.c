#include <stdlib.h>
#include <stdio.h>
/* Attractions, boutiques, file d'attente.
   Règles : re/findings/attractions.md §1-7, boutiques.md §2-5. */
#include "sim.h"
#include <string.h>

#define W (s->w)
#define P (&s->w->park)

static int clamp16(int v) { return v < -32000 ? -32000 : v > 32000 ? 32000 : v; }

/* Paiement différé du coût de construction (catégorie 0 attraction, 1 boutique) */
void ride_pay_owed(Sim *s, Obj *r, int cat)
{
    if (!r->owed) return;
    ledger(s, cat, -100 * r->owed);
    P->committed -= 100 * r->owed;
    r->owed = 0;
}

/* Suit la file depuis une case jusqu'à l'entrée ; renvoie l'attraction ou 0 */
int queue_ride_at(Sim *s, int x, int y)
{
    int px = -1, py = -1;
    for (int n = 0; n < 400; n++) {
        if (!(props_at(s, x, y) & TP_QUEUE)) return 0;
        for (int d = 0; d < 4; d++) {
            Tile *t = tile_at(s, x + DX[d], y + DY[d]);
            if (t && t->bld && W->o[t->bld].cls == CL_DOOR && W->o[t->bld].state == 0 && ((W->o[t->bld].dir + 2) & 3) == d)
                return W->o[t->bld].link;
        }
        int sh = s->r->shape[W->map[y][x].type], ex = sh < 18 ? s->r->qexits[sh] : 0, moved = 0;
        for (int d = 0; d < 4 && !moved; d++) {
            int nx = x + DX[d], ny = y + DY[d];
            if (!(ex & (1 << d)) || (nx == px && ny == py) || !(props_at(s, nx, ny) & TP_QUEUE)) continue;
            px = x; py = y; x = nx; y = ny; moved = 1;
        }
        if (!moved) return 0;
    }
    return 0;
}

/* ------------------------------------------------------------ embarquement */

static void ride_depart(Sim *s, int i);
static void coaster_station(Sim *s, int i);
static void ride_destroy(Sim *s, int ri);

/* 0x30B19 */
void peep_board(Sim *s, int ri, int p)
{
    Obj *r = &W->o[ri], *o = &W->o[p];
    const RideModel *m = &s->r->ride[r->model];
    if (o->follower) {                        /* le suivant est prévenu : la file avance */
        Obj *f = &W->o[o->follower];
        if (f->cls == CL_PEEP) { if (f->state == P_PAUSE || f->state == P_FPAUSE) f->resume = P_QADV; else if (f->state == P_QWAIT) f->state = P_QADV; }   /* seulement un visiteur qui attend (garde-fou : maillon périmé) */
        o->follower = 0;
    }
    if (r->head == p) { r->head = 0; r->waiting = 0; }
    ride_pay_owed(s, r, 0);
    o->state = P_RIDE;     /* 0x30B19 ne retire pas le passager de la liste de sa case : il y reste (humeur contagieuse,
                              comptes par case) ; relevé DOS : tous les passagers sauvés sont dans la liste de leur case */
    o->next = r->next; r->next = (int16_t)p;
    o->ridden |= 1u << (m->bit & 31);
    o->link = (int16_t)ri; o->variant += 3;
    r->carried++; r->depart = 8;
    if (m->track != 3) { r->aboard++; if (r->aboard >= r->seats) ride_depart(s, ri); }
}

/* 0x31F95 : un passager descend */
void ride_unload(Sim *s, int ri, int p)
{
    Obj *r = &W->o[ri], *o = &W->o[p];
    int16_t *q = &r->next;
    while (*q && *q != p) q = &W->o[*q].next;
    if (*q == p) *q = o->next;
    o->next = 0;
    if (r->exitdoor) { obj_center(s, p, r->bx, r->by); o->dir = r->bdir; }   /* case de sortie (+0x73) */
    else if (r->door) { Obj *d = &W->o[r->door]; obj_center(s, p, d->ax, d->ay); o->dir = d->dir; }
    else obj_center(s, p, r->ax, r->ay + 1);
    o->state = P_UNLOAD; o->link = (int16_t)ri;
    o->steps = (int16_t)(256 / o->speed);
    if (!r->exitdoor) o->steps = 0;                   /* 0x31F95 : sans sortie (+0x73 = 0), au centre du guichet, +0x14 = 0 */
    peep_set_walk_anim(s, o);
    if (r->aboard > 0) r->aboard--;
}

/* 0x31668 : on vide l'attraction (mécanicien, fermeture) */
void ride_evacuate(Sim *s, int ri)
{
    Obj *r = &W->o[ri];
    while (r->next) ride_unload(s, ri, r->next);
    if (r->head) {
        Obj *h = &W->o[r->head];
        if (h->cls == CL_PEEP && h->state == P_QWAIT) h->state = P_QADV;
        r->head = 0;
    }
    r->waiting = 0; r->phase = 0; r->aboard = 0; r->depart = 8; r->loops = 0;
    obj_set_anim(s, r, s->r->ride[r->model].an_idle ? s->r->ride[r->model].an_idle : s->r->ride[r->model].icon);
}

/* 0x6662D : usure > 2 x fiabilité au départ -> l'attraction est détruite. Selon l'octet +0xC4 du modèle (0xCCF94) :
   3 (avions) : la première fois, état 0x26 sans éjecter personne (0x66AFD : l'image avance 200 tops, puis 0x6662D
   recommence : éjection et explosion) ; 0xE (château mou) : état 0x24 (0x66976 : il s'envole, dérive et retombe) ;
   sinon : passagers éjectés, débris 0x664F1, démolition 0x31748 et cases brûlées. K+0x9F + 1 à chaque appel (les
   avions comptent donc deux fois, comme l'original). */
static void ride_wreck(Sim *s, int ri)
{
    Obj *r = &W->o[ri];
    int fx = obj_new(s, CL_FX);                              /* 0x664F1 : débris (0x496/2), une rangée plus haut pour une attraction */
    if (fx) { W->o[fx].x = r->x; W->o[fx].y = r->y - 256; obj_place(s, fx); obj_set_anim(s, &W->o[fx], 0x496 / 2); }
    int model = r->model, at = obj_ty(r) * 64 + obj_tx(r) - s->r->ride[model].obj_off;   /* B8(+9) × 0x40 + B8(+7) − (+0x2A) */
    message(s, "A ride has exploded: it was too worn");
    demolish(s, ri);
    /* 0x6662D : toujours 22 tirages (RND & 3 = 0 → case 0x28 + interdit), sur les 22 décalages bruts du modèle (+0x34),
       cases inutilisées comprises (décalage 0 : la case d'ancrage) */
    const uint8_t *tb = s->r->tab + (0xB16F8 - 0xB0000) + model * 200 + 0x34;
    for (int k = 0; k < 22; k++) {
        if (rnd(s, 0x8000) & 3) continue;
        int idx = at + (int16_t)(tb[2 * k] | tb[2 * k + 1] << 8);
        if (idx < 0 || idx >= MAP_W * MAP_H) continue;
        Tile *t = &W->map[idx / 64][idx % 64];
        t->type = T_RUBBLE; t->flags |= TF_FORBID;
    }
}
/* 0x6662D, début : station à circuit (état +0x0C = 6) avec une pièce de voie sur une case voisine : monorail (nom 0xDB)
   → la station quitte la ligne (0x44BB8 : les autres continuent) ; voitures de la station retirées (0x41EB4) ; les 5
   pièces de la station retirées (0x2C6B8, cases 0xB7A47 / 0xB7A49 de son orientation). Le reste de la voie RESTE sur la
   carte, sans station : la démolition qui suit (0x31748 → 0x44C91) part de la case devant la station, dont la pièce
   vient d'être retirée, et ne retrouve plus la boucle. Les pièces restantes sont donc détachées de la station ici. */
/* 0x44BB8 : la station quitte la chaîne +0xC0 / +0xC2 (les autres continuent ; l'original ne remet pas à 0 le +0xC2 de
   la dernière restante quand on retire la dernière de la chaîne : corrigé), puis ses 5 pièces (0x2C6B8). Remake : les
   pièces de voie qui pointaient vers elle pointent vers la nouvelle tête de ligne (0 s'il n'en reste pas). */
static void mono_leave(Sim *s, int ri)
{
    Obj *r = &W->o[ri];
    int head = 0;
    if (r->lp_list) {
        int prev = 0;
        head = r->lp_list == ri ? r->lp_next : r->lp_list;
        for (int k = r->lp_list, nk; k; k = nk) {
            nk = W->o[k].lp_next;
            if (W->o[k].cls != CL_RIDE) break;
            if (k == ri) continue;
            W->o[k].lp_list = (int16_t)head;
            if (prev) W->o[prev].lp_next = (int16_t)k;
            prev = k;
        }
        if (prev) W->o[prev].lp_next = 0;
        r->lp_list = r->lp_next = 0;
    }
    int o = r->bdir > 0 ? ((r->bdir - 1) + 2) & 3 : (W->track_orient + 2) & 3;
    for (int k = 0; k < 5; k++) remove_track(s, r->ax + s->r->st_px[o][k], r->ay + s->r->st_py[o][k]);
    for (int k = 1; k < MAX_OBJ; k++)
        if (W->o[k].cls == CL_TRACK && W->o[k].link == ri) W->o[k].link = (int16_t)head;
}
static void close_one(Sim *s, int ri);
/* 0x31748, démolition d'une station de monorail : 0x44BB8 et ses 5 pièces seulement, la ligne continue (le remake
   fermait toute la ligne). L'original ne retire pas ses voitures (elles pointeraient vers une station effacée) :
   le remake rend leurs passagers et les retire (close_one), comme à la fermeture de cette seule station. */
void mono_demolish(Sim *s, int ri)
{
    close_one(s, ri);
    mono_leave(s, ri);
}
static void ride_destroy_track(Sim *s, int ri)
{
    Obj *r = &W->o[ri];
    const RideModel *m = &s->r->ride[r->model];
    if (m->mode != 6) return;
    int x = obj_tx(r), y = obj_ty(r), d;
    for (d = 0; d < 4; d++) if (track_at(s, x + DX[d], y + DY[d])) break;
    if (d == 4) return;
    for (int k = 1; k < MAX_OBJ; k++)                        /* 0x41EB4 : son train ; voiture dans un looping (état 12) :
                                                                la tête qu'elle occupe (+0x7E) n'a plus de voitures (+0x7A = 0) */
        if (W->o[k].cls == CL_CAR && W->o[k].link == ri) {
            Obj *c = &W->o[k];
            if (c->state == 12 && c->lp_head > 0 && c->lp_head < MAX_OBJ && W->o[c->lp_head].cls == CL_TRACK) W->o[c->lp_head].lp_list = 0;
            obj_free(s, k);
        }
    if (m->lang == 0xDB) { mono_leave(s, ri); return; }
    int o = r->bdir > 0 ? ((r->bdir - 1) + 2) & 3 : (W->track_orient + 2) & 3;
    for (int k = 0; k < 5; k++) remove_track(s, r->ax + s->r->st_px[o][k], r->ay + s->r->st_py[o][k]);
    for (int k = 1; k < MAX_OBJ; k++)
        if (W->o[k].cls == CL_TRACK && W->o[k].link == ri) W->o[k].link = 0;
}

static void ride_destroy(Sim *s, int ri)
{
    P->destroyed++;                                          /* P+0x9F (fin de 0x6662D) */
    sfx_at(s, SFX_EXPLODE, obj_tx(&W->o[ri]), obj_ty(&W->o[ri]));   /* 0x6662D : 0x80FE0(0, 0x23) */
    ride_destroy_track(s, ri);
    Obj *r = &W->o[ri];
    int kind = s->r->ride[r->model].destroy;
    if (kind != 3 || r->state == 0x26) {
        while (r->next) {      /* 0x6662D : chaque passager est éjecté (0x66189(0, passager, attraction, 5)) */
            int p = r->next;
            r->next = W->o[p].next; W->o[p].next = 0;
            if (r->aboard > 0) r->aboard--;                  /* +0x30 − 1 */
            W->o[p].dir = (int16_t)(rnd(s, 3) + 1);          /* 0x6662D : sens = hasard % 3 + 1 */
            peep_eject(s, p, 0, ri, 5);
        }
    }
    if (kind == 3 && r->state != 0x26) { r->state = 0x26; r->fly_s1 = 2; return; }
    if (kind == 0xE) {                                       /* +0x0E / +0x10 = position, +0x65 = 10..19, +0x34 = −1, +0x13 = 0x14 */
        r->state = 0x24; r->dx = (int16_t)r->x; r->dy = (int16_t)r->y; r->fly_s1 = 0;
        r->fly_vz = (int16_t)(rnd(s, 10) + 10); r->fly_g = -1; r->fly_z = 0; r->speed = 0x14;
        return;
    }
    ride_wreck(s, ri);
}
/* 0x66976 (état 0x24) : +0xB1 + 1 (dessin agrandi), position + (+0x13 + 0x14, +0x13 + 5), vitesse +0x65 += +0x34,
   hauteur +0x5F += +0x65 ; au bord de la carte (case x 1 ou 62, y 1 ou 55) +0x13 = 0 ; hauteur > 65 000 (retombé) :
   retour à la position de départ, démolition et cases brûlées. */
static void ride_fly(Sim *s, int ri)
{
    Obj *r = &W->o[ri];
    r->fly_s1 = (int16_t)((r->fly_s1 + 1) & 255);
    r->x += r->speed + 0x14; r->y += r->speed + 5; obj_place(s, ri);
    r->fly_vz = (int16_t)(int8_t)(r->fly_vz + r->fly_g);
    r->fly_z = (int16_t)(uint16_t)((uint16_t)r->fly_z + r->fly_vz);
    int tx = obj_tx(r), ty = obj_ty(r);
    if (tx == 1 || tx == 62 || ty == 1 || ty == 55) r->speed = 0;
    if ((uint16_t)r->fly_z > 65000) {
        r->x = (uint16_t)r->dx; r->y = (uint16_t)r->dy; obj_place(s, ri);
        ride_wreck(s, ri);
    }
}
/* 0x66AFD (état 0x26) : +0xB1 = 0 → 0x6662D de nouveau ; sinon + 1 et, jusqu'à 200, image suivante toutes les
   2 × +0x13 tops ; à 201, +0xB1 = 0. */
static void ride_spin(Sim *s, int ri)
{
    Obj *r = &W->o[ri];
    if (!r->fly_s1) { ride_destroy(s, ri); return; }
    r->fly_s1 = (int16_t)((r->fly_s1 + 1) & 255);
    if (r->fly_s1 < 0xC9) {
        if (r->steps-- < 1) { r->frame = (int16_t)anim_next(s->anim, r->frame); r->steps = (int16_t)(r->speed * 2); }
    } else r->fly_s1 = 0;
}

/* 0x65F71 : accident d'une attraction classique usée (usure > 0x11, une fois sur 64, vitesse +0x13 > 6, passagers).
   Selon le nom (+0x22) : au départ (phase 0), 0x18 → animation 0x4C8/2 et 0x1E → 0x4CE/2, l'attraction s'arrête
   aussitôt (phase 3) ; en marche, 0x62 / 0x65 / 0xAE → animation spéciale 0x4C4/2, 0x4CA/2, 0x4C6/2 jouée au bout
   du cycle (phase 6), les autres → le premier passager est éjecté (0x66189(0, passager, attraction, 5)). */
static int ride_accident(Sim *s, int ri)
{
    Obj *r = &W->o[ri];
    if (!(r->wear > 0x11 && (rnd(s, 0x8000) & 0x3F) == 0x3F && r->delay > 6 && r->next)) return 0;
    int lg = s->r->ride[r->model].lang;
    if (r->phase == 0) {
        if (lg == 0x18) { obj_set_anim(s, r, 0x4C8 / 2); r->phase = 3; return 1; }
        if (lg == 0x1E) { obj_set_anim(s, r, 0x4CE / 2); r->phase = 3; return 1; }
        return 0;
    }
    int special = lg == 0x62 ? 0x4C4 / 2 : lg == 0x65 ? 0x4CA / 2 : lg == 0xAE ? 0x4C6 / 2 : 0;
    if (lg == 0x18 || lg == 0x1E) return 0;
    if (special) { if (r->phase != 3) { r->saved_anim = (int16_t)special; r->phase = 6; } return 0; }
    int p = r->next;
    if (r->aboard > 0) r->aboard--;
    W->o[p].dir = (int16_t)(rnd(s, 0x8000) % 3 + 1);
    peep_eject(s, p, 0, ri, 5);                  /* le retire aussi de la liste des passagers */
    return 1;
}

static void ride_depart(Sim *s, int i)
{
    Obj *r = &W->o[i];
    r->nrides++;
    r->wear += (7 - r->delay) + r->ride_time / 256 + (uint16_t)r->nrides / 6;   /* tours lus en non signé (ushort / 6) */
    if (r->wear > 2 * W->r_rel[r->model]) { ride_destroy(s, i); return; }
    r->ftick = (int16_t)(s->r->ride[r->model].mode == 30 ? 0 : r->delay);   /* 0x31ED3 : +0x14 = délai (1re image après délai + 1 tops) */
    r->timer = r->ride_time; r->loops = 0; r->show_idx = 0;
    if (!ride_accident(s, i)) r->phase = 1;     /* 0x31ED3 : 0x65F71, sinon phase 1 */
    const RideModel *m = &s->r->ride[r->model];
    if (m->mode == 30) {        /* spectacle : suite d'animations 0xB8C60[R+0x59 × 8 + R+0x36] jouée en R+0x89 ;
                                   l'image principale (gradins) reste en place (0x30803, 0x1D87A) */
        int show = m->show_no < 4 ? m->show_no : 3;
        r->saved_anim = (int16_t)show;
        int a = s->r->show[show][0];
        r->show_frame = a > 0 ? (int16_t)anim_first(s->anim, a) : 0;
    }
}


/* ------------------------------------------------ rivière (0x3006A) et circuit auto (0x30480) */

/* 0x31F95 pour les états 4 / 0x1C : le passager reparaît sur la case de sortie (+0x73), sinon devant
   l'entrée (+0x49), tourné comme l'entrée ; la liste des passagers et +0x30 ne sont pas touchés. */
void track_unload(Sim *s, int ri, int p)
{
    Obj *r = &W->o[ri], *o = &W->o[p];
    int dir = r->door ? W->o[r->door].dir : o->dir;
    if (o->spd_saved) o->speed = o->spd_saved;
    if (r->exitdoor) { obj_center(s, p, r->bx, r->by); o->steps = (int16_t)(256 / (o->speed ? o->speed : 16)); }
    else if (r->door) { Obj *d = &W->o[r->door]; obj_center(s, p, d->ax, d->ay); o->steps = 0; }
    else { obj_center(s, p, r->ax, r->ay); o->steps = 0; }
    o->dir = (int16_t)dir;
    o->state = P_UNLOAD; o->link = (int16_t)ri;
    peep_set_walk_anim(s, o);
}

/* La tête de file quitte la file (0x32142) */
static void queue_pop(Sim *s, Obj *r, Obj *o, int p)
{
    if (o->follower) {
        Obj *f = &W->o[o->follower];
        if (f->cls == CL_PEEP) { if (f->state == P_PAUSE || f->state == P_FPAUSE) f->resume = P_QADV; else if (f->state == P_QWAIT) f->state = P_QADV; }   /* seulement un visiteur qui attend (garde-fou : maillon périmé) */
        o->follower = 0;
    }
    if (r->head == p) { r->head = 0; r->waiting = 0; }
}

static void track_tick(Sim *s, int i)
{
    Obj *r = &W->o[i];
    const RideModel *m = &s->r->ride[r->model];
    int boat = m->mode == 4;
    if (r->phase && --r->timer < 1) {                 /* la station s'anime tant que +0x32 ≠ 0 */
        r->frame = (int16_t)anim_next(s->anim, r->frame);
        r->timer = r->delay;
    }
    int p = r->head;
    if (!p || W->o[p].cls != CL_PEEP || W->o[p].state != P_QWAIT || W->o[p].link != i) {
        if (r->owed && W->clock - r->built > 999) ride_pay_owed(s, r, 0);
        return;
    }
    ride_pay_owed(s, r, 0);
    Obj *o = &W->o[p];
    int busy = 0, lx = -1, ly = -1, ld = -1;
    for (int d = 0; d < 4; d++) {
        int nx = r->ax + DX[d], ny = r->ay + DY[d];
        Tile *t = tile_at(s, nx, ny);
        if (!t || !(s->r->props[t->type] & TP_RAIL)) continue;
        int sh = s->r->shape[t->type], ld0 = sh < 11 ? s->r->tr_launch[sh] : -1;
        if (ld0 < 0) continue;
        if (boat && t->occ) { busy = 1; continue; }   /* rivière : la case doit être libre */
        lx = nx; ly = ny; ld = ld0; break;
    }
    if (ld < 0 && busy) return;
    queue_pop(s, r, o, p);
    o->ridden |= 1u << (m->bit & 31);
    o->link = (int16_t)i;
    if (ld < 0) {                                       /* aucune case de départ : il ressort aussitôt */
        if (boat) track_unload(s, i, p);
        else { o->state = P_UNLOAD; if (r->exitdoor) obj_center(s, p, r->bx, r->by); peep_set_walk_anim(s, o); r->wear++; }
        return;
    }
    o->spd_saved = o->speed;
    r->carried++;
    int rel = W->r_rel[r->model];
    if (boat) {
        o->state = P_BOAT;
        if (r->wear < rel * 2) r->wear++;
        /* +0x5F (variant ici) n'est remis à 0 que si usure < fiab. ; il vaut 0 chez un visiteur ordinaire, alors que
           notre variant a reçu 1..3 en entrant dans la file (+0x5A) : on le remet à 0 dans les deux cas */
        o->variant = 0;
        if (r->wear < rel) obj_set_anim(s, o, s->r->peep_anim[o->type & 7][1]);
        else {
            int k = rel * 2 - r->wear + 1;
            if (k < 2 || rnd(s, k) == 0) obj_set_anim(s, o, s->r->peep_anim[o->type & 7][14]);
        }
    } else {
        o->state = P_KART; r->wear++;
        o->variant = 0;
    }
    o->dir = (int16_t)ld;
    if (!boat) obj_set_anim(s, o, s->r->peep_anim[o->type & 7][12] + ld);
    o->speed = s->r->tr_speed[r->delay & 7];
    if (!o->speed) o->speed = 16;
    o->steps = (int16_t)(256 / o->speed);
    if (r->aboard++ >= r->seats) r->phase = 0;
    obj_center(s, p, lx, ly);
}

/* 0x254D2 (bateau, état 0x12) / 0x258D9 (voiture, état 0x36) ; accidents 0x65E3D / 0x664F1. */
void peep_track(Sim *s, int p)
{
    Obj *o = &W->o[p];
    const Rules *R = s->r;
    int boat = o->state == P_BOAT;
    if ((W->ticks & 3) == 0) o->frame = (int16_t)anim_next(s->anim, o->frame);
    int t0 = o->tile;
    if (!boat && o->variant == 2) {                    /* tête-à-queue : on avance dans le sens d'avant (+0xC5) */
        int sd = o->dir; o->dir = o->kdir; obj_move(s, p); o->dir = (int16_t)sd;
    } else obj_move(s, p);
    int moved = o->tile != t0;
    if (--o->steps >= 1) return;
    {   /* 0x65E3D : attraction usée (> 0x47), au hasard 1 / (256 − (6 − vitesse) × 20) */
        Obj *rr = o->link > 0 ? &W->o[o->link] : NULL;
        if (rr && rr->cls == CL_RIDE && rr->wear > 0x47 && rnd(s, (6 - rr->delay) * -20 + 256 > 0 ? (6 - rr->delay) * -20 + 256 : 1) == 0) {
            /* 0x65E3D : le même tirage sert au modulo (toujours pair) puis au « & 1 » : il vaut donc toujours 0 ;
               la branche « le bateau coule » (+0x5F = 2) n'est jamais prise dans le jeu d'origine. */
            if (boat) { if (rr->aboard > 0) rr->aboard--; peep_eject(s, p, 3, p, 0x10); return; }
            else if (o->variant != 2) { o->kdir = o->dir; o->variant = 2; }   /* la voiture part en tête-à-queue */
        }
    }
    o->steps = (int16_t)(256 / (o->speed ? o->speed : 16));
    int x = obj_tx(o), y = obj_ty(o), back = (o->dir + 2) & 3;
    for (int d = 0; d < 4; d++) {                      /* station voisine (hors arrière) : fin du tour */
        if (d == back) continue;
        int sid = station_at(s, x + DX[d], y + DY[d]);
        if (!sid) continue;
        Obj *st = &W->o[sid];
        if (R->ride[st->model].mode == (boat ? 4 : 28)) { track_unload(s, sid, p); return; }
    }
    Tile *t = tile_at(s, x, y);
    if (!boat && o->variant != 2 && (!t || !(R->props[t->type] & TP_RAIL))) { o->variant = 2; o->kdir = o->dir; }   /* 0x258D9 : hors piste → tête-à-queue */
    if (!boat && o->variant == 2) {                    /* 0x258D9 : tête-à-queue : on tourne (0xB48F4) en filant tout droit */
        o->dir = R->kspin[o->dir & 3];
        obj_set_anim(s, o, R->peep_anim[o->type & 7][12] + o->dir);
        if (!t || !(R->props[t->type] & TP_RAIL)) {
            /* il percute : propriétés de la case ≠ 0, ou un autre objet sur sa case (+2 = suivant dans la liste de la case) */
            if (!t || R->props[t->type] != 0 || o->tnext) {
                int fx = obj_new(s, CL_FX);                 /* 0x664F1 : débris (animation 0x496/2) */
                if (fx) { W->o[fx].x = o->x; W->o[fx].y = o->y; obj_place(s, fx); obj_set_anim(s, &W->o[fx], 0x496 / 2); }
                int nx = o->tnext;
                for (int d = 0; d < 4; d++) {              /* 0xB4928[1..4] : 1er visiteur de chaque case voisine (0x204B9) */
                    Tile *nt = tile_at(s, x + DX[d], y + DY[d]);
                    for (int k = nt ? nt->occ : 0; k; k = W->o[k].tnext)
                        if (W->o[k].cls == CL_PEEP) { peep_eject(s, k, 5, k, o->speed); break; }
                }
                if (nx > 0 && nx != p) peep_eject(s, nx, 5, nx, o->speed);   /* l'objet qui le suit sur sa case */
                o->dir = o->kdir;                          /* +0x12 = +0xC5 avant 0x664F1 */
                peep_eject(s, p, 5, p, o->speed);
            }
            return;
        }
        o->happy = (int16_t)(o->happy + o->speed / 10 + R->tr_turn[R->shape[t->type] < 11 ? R->shape[t->type] : 0]);
        return;
    }
    if (!t || !(R->props[t->type] & TP_RAIL)) {        /* plus d'eau / de piste : retour à sa station */
        if (o->link > 0 && W->o[o->link].cls == CL_RIDE) track_unload(s, o->link, p);
        else { if (o->spd_saved) o->speed = o->spd_saved; o->state = P_WALK; o->steps = 0; peep_set_walk_anim(s, o); }
        return;
    }
    int sh = R->shape[t->type], all = sh < 18 ? R->qexits[sh] : 0, ex = all & ~(1 << back);
    if (!ex) ex = all;
    else { int k = ex & rnd(s, 16); if (k) ex = k; }
    o->dir = R->tr_pick[ex & 15];
    if (boat) {
        obj_set_anim(s, o, R->peep_anim[o->type & 7][o->variant == 2 ? 14 : 1]);
        if (moved)                                     /* un bateau plus lent sur la case : on prend sa vitesse */
            for (int k = t->occ; k; k = W->o[k].tnext) {
                Obj *q = &W->o[k];
                if (k != p && q->cls == CL_PEEP && q->state == P_BOAT && q->speed < o->speed) {
                    o->speed = q->speed; o->steps = (int16_t)(256 / (o->speed ? o->speed : 16)); break;
                }
            }
        o->happy = (int16_t)(o->happy + o->speed / 16 + 4);
    } else {
        obj_set_anim(s, o, R->peep_anim[o->type & 7][12] + o->dir);
        o->happy = (int16_t)(o->happy + o->speed / 10 + (sh < 11 ? R->tr_turn[sh] : 0));
    }
}

/* ------------------------------------------------------------- cycle */

void ride_tick(Sim *s, int i)
{
    Obj *r = &W->o[i];
    const RideModel *m = &s->r->ride[r->model];
    if (r->state == 0x24) { ride_fly(s, i); return; }          /* 0x21681 → 0x66976 */
    if (r->state == 0x26) { ride_spin(s, i); return; }         /* 0x21681 → 0x66AFD */
    if (r->open == 0) return;
    if (r->open == 0xFF) {
        if (!r->mech || W->o[r->mech].cls != CL_STAFF) { r->open = 1; r->mech = 0; }
        return;
    }
    if (m->mode == 4 || m->mode == 28) { track_tick(s, i); return; }
    if (m->mode == 6) { coaster_station(s, i); return; }
    if (r->phase == 0) {                        /* embarquement : l'animation ne tourne pas */
        if (W->ticks % 8) return;
        if (r->head && W->o[r->head].cls == CL_PEEP && W->o[r->head].state == P_QWAIT && W->o[r->head].link == i) {
            if (r->aboard < r->seats) peep_board(s, i, r->head);
        } else if (r->head) {
            /* 0x30B19 refuse une tête de file qui n'attend plus (état ≠ 0x0C / 0x4A ou autre attraction) : +0x1E = 0.
               Le remake ne libérait jamais la place : les suivants faisaient demi-tour sur l'attraction et s'y coinçaient. */
            Obj *h = &W->o[r->head];
            if (!(h->cls == CL_PEEP && h->link == i && (h->state == P_QWAIT || h->state == P_DIRECT))) { r->head = 0; r->waiting = 0; }
        } else if (m->mode == 30) {            /* 0x30803 : un spectacle ne paie sa construction qu'avec du public (à bord), */
            if (r->next) {                     /* pas vide comme une attraction classique (0x2FB85) ; relevé DOS du parc de démo */
                if (r->owed && W->clock - r->built >= 1000) ride_pay_owed(s, r, 0);
                if (--r->depart <= 0) ride_depart(s, i);
            }
        } else if (r->aboard == 0) {
            if (r->owed && W->clock - r->built >= 1000) ride_pay_owed(s, r, 0);
        } else if (--r->depart <= 0) ride_depart(s, i);
        return;
    }
    if (m->mode == 30) {                       /* spectacle */
        if (r->phase == 4) {
            if (W->ticks % 16 == 0) {
                if (r->next) ride_unload(s, i, r->next);
                else { r->phase = 0; r->aboard = 0; r->depart = 8; r->show_frame = 0; }
            }
            return;
        }
        int16_t keep = r->frame;                /* le numéro avance en R+0x89 ; les gradins (R+10) ne bougent pas */
        r->frame = r->show_frame;
        int end = r->show_frame && anim_step(s, r, r->delay + 1);   /* 0x30803 : +0x14 rechargé à +0x13 (pas × 2), image quand il passe sous 1 */
        r->show_frame = r->frame; r->frame = keep;
        if (end || !r->show_frame) {
            int a = 0;
            while (++r->show_idx < 8 && (a = s->r->show[r->saved_anim][r->show_idx]) < 0) { }
            if (r->show_idx >= 8 || a == 0) { r->phase = 4; r->show_frame = 0; }
            else r->show_frame = (int16_t)anim_first(s->anim, a);
        }
        return;
    }
    if (r->phase == 3 && r->timer == 0) {      /* débarquement : un passager toutes les 16 ticks */
        if (W->ticks % 16) return;
        if (r->next) { ride_unload(s, i, r->next); return; }
        obj_set_anim(s, r, m->an_idle ? m->an_idle : m->icon);
        r->phase = 0; r->aboard = 0; r->depart = 8; r->loops = 0;
        return;
    }
    if (r->timer > 0) r->timer--;
    int every = r->delay * 2 + 1;              /* 0x2FB85 : +0x14 rechargé à 2 × délai, image quand l'ancienne valeur est < 1 : 2 × délai + 1 tops */
    int end = anim_step(s, r, every);
    if (r->ftick == 0 && r->timer > 0) ride_accident(s, i);   /* 0x2FB85 : à chaque image tant que la durée court */
    if (end && (r->phase == 6 || r->phase == 7)) {   /* animation spéciale de l'accident (+0x5F), puis la marche / l'arrêt */
        obj_set_anim(s, r, r->saved_anim); r->phase = r->phase == 6 ? 2 : 3; r->loops++;
        return;
    }
    if (end) {
        r->loops++;
        if (r->phase == 1) { if (m->an_run) obj_set_anim(s, r, m->an_run); r->phase = 2; }
        else if (r->phase == 3) r->timer = 0;
        else if (r->phase == 2 && r->timer == 0) { if (m->an_stop) obj_set_anim(s, r, m->an_stop); r->phase = 3; r->timer = 999; }
    }
    if (r->timer == 0 && r->phase == 1) r->phase = 2;
}

/* ---------------------------------------------------------- boutiques */

void shop_tick(Sim *s, int i)
{
    Obj *b = &W->o[i];
    if (!b->player) anim_step(s, b, 4);
    else if (W->ticks % 4 == 0 && !frame_is_last(s, b->frame)) b->frame = (int16_t)anim_next(s->anim, b->frame);
    if (b->owed && W->clock - b->built > 999) ride_pay_owed(s, b, 1);
}

static void bubble(Sim *s, Obj *o, int b)
{
    o->bubble = (int16_t)b; o->bubble_timer = 50; o->bubble_frame = (int16_t)anim_first(s->anim, b);
}

/* 0x68149 : le visiteur veut-il acheter ? */
int shop_decide(Sim *s, int p, int shop, int bubbles)
{
    (void)bubbles;
    Obj *o = &W->o[p], *b = &W->o[shop];
    const ShopModel *m = &s->r->shop[b->model];
    int Pr = W->s_price[b->model], V = W->s_value[b->model] > 0 ? W->s_value[b->model] : 1;
    int A = o->money, H = o->happy, N = o->food, B = o->drink, C = b->served, T = P->tolerance;
    int M = Pr * 100 / V - 100;
    if (A <= Pr) { bubble(s, o, 554); return 0; }
    if ((m->gives & 4) && m->mask) {
        if (o->owned & m->mask) { bubble(s, o, 552); return 0; }
        if (A / 8 + H / 16 + 50 - 2 * (M - T) - Pr / 2 > 0) return 1;
        bubble(s, o, H < P->happy_lo ? 628 : M <= 100 ? (A < 500 ? 554 : 562) : 563);
        return 0;
    }
    if (m->gives & 8) {
        if (o->owned & m->mask) { bubble(s, o, 552); return 0; }
        int ch = W->s_chance[b->model];
        if (A / 16 + H / 8 - 2 * Pr + 32 * ch - 320 + V / 8 + 2 * m->appeal > 0) return 1;
        bubble(s, o, ch < 5 ? 561 : V < 2000 ? 560 : A < 400 ? 554 : H < P->happy_lo ? 628 : 562);
        return 0;
    }
    if (!((N < 9 && (m->gives & 1)) || (B < 9 && (m->gives & 2)))) return 0;
    if (m->stock >= 0 && m->stock < NSTOCK && P->stock[m->stock].qty <= 0) return 0;
    int note = 32 * (m->qfood + m->qdrink) + H / 16 + C / 256 - 32 * (N + B) + A / 8 - Pr - 2 * (M - T);
    if (note > 0) return 1;
    {   /* 0x68149 pose toujours la bulle du refus, quel que soit l'appelant */
        int bb;
        if (N >= 4 && (m->gives & 1)) bb = 540;
        else if (B >= 4 && (m->gives & 2)) bb = 541;
        else if (M > 100) bb = 563;
        else if (m->qfood < 2 && (m->gives & 1)) bb = 559;
        else if (m->qdrink < 2 && (m->gives & 2)) bb = 558;
        else if (A < 400) bb = 554;
        else if (H < P->happy_lo) bb = 628;
        else bb = 562;
        bubble(s, o, bb);
    }
    return 0;
}

static void earn(Sim *s, int amount) { P->money += amount; P->m_shops += amount; }

/* 0x68616 : la vente ; renvoie 1 si le visiteur a gagné (jeux) */
int shop_transaction(Sim *s, int p)
{
    Obj *o = &W->o[p], *b = &W->o[o->link];
    const ShopModel *m = &s->r->shop[b->model];
    int Pr = W->s_price[b->model], V = W->s_value[b->model] > 0 ? W->s_value[b->model] : 1;
    o->last = W->clock;
    if (!(m->gives & 4) && !(m->gives & 8)) {
        if (!shop_decide(s, p, o->link, 0)) return 0;
        int ref = V;
        if (m->stock >= 0 && m->stock < NSTOCK) {
            Stock *st = &P->stock[m->stock];
            if (st->qty <= 0) return 0;
            if (P->mode == 2) st->qty--;
            ref = st->cost > 0 ? st->cost : 1;
        } else if (m->lang == 275 && W->s_seas[b->model] > 3 && o->speed < 33) o->speed *= 2;   /* café fort */
        int n = W->s_seas[b->model], r = rnd(s, 16), k = (2 - n) * 32 + 8 - r;
        switch (m->seas_type) {
        case 0: o->happy += k; o->drink -= n / 2; break;
        case 1: o->happy -= k; o->drink += n / 2; break;
        case 2: o->happy += k; o->food -= n / 2; break;
        case 3: o->happy += (1 - n) * 32 + 8 - r; o->drink -= n / 2; break;
        case 4: o->happy += k; o->food -= n / 2; break;
        default: break;
        }
        b->served++;
        earn(s, m->stock >= 0 ? Pr : Pr - V);
        o->happy = (int16_t)clamp16(o->happy - (Pr * 100 / ref - 125) / 4);
        o->money -= Pr;
        o->carry |= m->litter; o->drop = (int16_t)(2 + rnd(s, 10));
        o->food += m->qfood; o->drink += m->qdrink;
        o->happy = (int16_t)clamp16(o->happy + m->qfood + m->qdrink);
        o->cash = 1;                                       /* +5 |= 1 */
        return 0;
    }
    if (m->gives & 4) {
        if (!m->mask || (o->owned & m->mask) || !shop_decide(s, p, o->link, 0)) return 0;
        b->served++;
        earn(s, Pr - V);
        o->money -= Pr;
        o->carry = (int16_t)m->litter;
        o->food += m->qfood; o->drink += m->qdrink;
        o->happy = (int16_t)clamp16(o->happy + m->qfood + m->qdrink - (Pr * 100 / V - 125) / 16);
        o->owned |= (uint16_t)m->mask;
        o->carry_anim = (int16_t)m->carry_anim;
        o->cash = 1;
        return 0;
    }
    if (!m->mask || (o->owned & m->mask)) return 0;
    int th = (W->s_chance[b->model] * 128 / 100) & 255, won = rnd(s, 128) < th;
    if (!won) o->happy = (int16_t)clamp16(o->happy - m->appeal - Pr);
    else {
        ledger(s, 19, -V);               /* « PRIX GAGNE » : le lot coûte sa valeur au parc */
        b->prizes++;
        o->happy = (int16_t)clamp16(o->happy + V / 4);
    }
    b->served++;
    earn(s, Pr);
    o->money -= Pr;
    o->carry = (int16_t)m->litter;
    o->food += m->qfood; o->drink += m->qdrink;
    o->owned |= (uint16_t)m->mask;
    o->carry_anim = (int16_t)m->carry_anim;
    o->cash = 1;
    return won;
}

/* =================================== montagnes russes, train de l'ouest (mode 6, voie type 1-2) =====
   Station = objet attraction : +0x32 phase, +0x30 aboard, +0x26 seats, +0x47 liste des passagers (next).
   Voitures (classe 0x0E dans MAIN.EXE) : speed = vitesse +0x0E, resume = accélération +0x13,
   follower = voiture de tête +0x45, next = voiture suivante +0x61, head = passager +0x47, link = station. */

static int sgn8(int v) { return (int8_t)v; }

/* 0x43689 : parcours de la boucle depuis la pièce devant la station (+0x12) ; coût ou −(coût + 1) */
static long coaster_walk(Sim *s, int ri, int pay)
{
    Obj *r = &W->o[ri];
    const Rules *R = s->r;
    int d0 = r->bdir - 1;
    if (d0 < 0) return -1000000000L;
    int px[2], py[2], b[2], started = 0;
    px[0] = px[1] = r->ax + DX[d0]; py[0] = py[1] = r->ay + DY[d0];
    int k0 = track_at(s, px[0], py[0]);
    if (!k0) return -1000000000L;
    int sh = W->o[k0].state < 24 ? W->o[k0].state : 0;
    b[0] = R->trk_in[sh * 2]; b[1] = R->trk_in[sh * 2 + 1];
    long cost = 0;
    for (int guard = 0; guard < 20000 && b[0] + b[1]; guard++)
        for (int k = 0; k < 2; k++) {
            if (!b[k]) continue;
            int t = track_at(s, px[k], py[k]);
            if (!t) { b[k] = 0; continue; }
            if (px[0] == px[1] && py[0] == py[1] && started) return cost;
            started = 1;
            Obj *o = &W->o[t];
            static const uint8_t OPP[9] = { 0, 4, 8, 0, 1, 0, 0, 0, 2 };   /* 0xB7B18 */
            b[k] = ~OPP[b[k] < 9 ? b[k] : 0] & (o->state < 24 ? R->trk_exits[o->state] : 0) & 15;
            if (!b[k]) continue;
            int d = b[k] == 1 ? 0 : b[k] == 2 ? 1 : b[k] == 4 ? 2 : b[k] == 8 ? 3 : -1;
            if (d < 0) { b[k] = 0; continue; }
            px[k] += DX[d]; py[k] += DY[d];
            if (o->bx != o->height + 1 || o->by != o->shape2) {        /* +0xBE / +0xBD : déjà payée ? */
                if (!pay) { o->bx = (int16_t)(o->height + 1); o->by = o->shape2; }
                cost += R->trk_cost[o->height < 15 ? o->height : 14] + R->ride[r->model].piece_cost;
            }
        }
    return -(cost + 1);
}

/* 0x43689(attraction, 1) : records de la boucle fermée (B+0x641 hauteur max, +0x642 nombre de pièces, +0x644 valeur).
   Bug d'origine corrigé : la valeur enregistrée était le coût des seules pièces non payées (souvent 0) au lieu du total. */
void coaster_records(Sim *s, int ri)
{
    Obj *r = &W->o[ri];
    const Rules *R = s->r;
    int d0 = r->bdir - 1;
    if (d0 < 0) return;
    int px[2], py[2], b[2], started = 0, hmax = 0, n = 0;
    long total = 0;
    px[0] = px[1] = r->ax + DX[d0]; py[0] = py[1] = r->ay + DY[d0];
    int k0 = track_at(s, px[0], py[0]);
    if (!k0) return;
    int sh = W->o[k0].state < 24 ? W->o[k0].state : 0;
    b[0] = R->trk_in[sh * 2]; b[1] = R->trk_in[sh * 2 + 1];
    for (int guard = 0; guard < 20000 && b[0] + b[1]; guard++)
        for (int k = 0; k < 2; k++) {
            if (!b[k]) continue;
            int t = track_at(s, px[k], py[k]);
            if (!t) { b[k] = 0; continue; }
            if (px[0] == px[1] && py[0] == py[1] && started) {
                if (P->cst_v < total) P->cst_v = (int32_t)total;
                if (P->cst_n < n) P->cst_n = (uint16_t)n;
                if (P->cst_h < hmax) P->cst_h = (uint8_t)hmax;
                return;
            }
            started = 1;
            Obj *o = &W->o[t];
            static const uint8_t OPP[9] = { 0, 4, 8, 0, 1, 0, 0, 0, 2 };
            b[k] = ~OPP[b[k] < 9 ? b[k] : 0] & (o->state < 24 ? R->trk_exits[o->state] : 0) & 15;
            if (!b[k]) continue;
            int d = b[k] == 1 ? 0 : b[k] == 2 ? 1 : b[k] == 4 ? 2 : b[k] == 8 ? 3 : -1;
            if (d < 0) { b[k] = 0; continue; }
            px[k] += DX[d]; py[k] += DY[d];
            total += R->trk_cost[o->height < 15 ? o->height : 14] + R->ride[r->model].piece_cost;
            if (hmax < o->height) hmax = o->height;
            n++;
        }
}

static int track_dir_bit(int bit) { return bit == 1 ? 0 : bit == 2 ? 1 : bit == 4 ? 2 : bit == 8 ? 3 : -1; }

/* 0x41936 : la 1re voiture sur la 1re pièce (non terminale) voisine de la station, les suivantes derrière */
static int coaster_cars(Sim *s, int ri, int n)
{
    Obj *r = &W->o[ri];
    const Rules *R = s->r;
    int x = -1, y = -1, dir = -1;
    for (int d = 0; d < 4 && dir < 0; d++) {
        int t = track_at(s, r->ax + DX[d], r->ay + DY[d]);
        if (t && (W->o[t].state < 7 || W->o[t].state > 10) && W->o[t].state < 0x14) { dir = R->car_dir[d]; x = r->ax + DX[d]; y = r->ay + DY[d]; r->bdir = (int16_t)(d + 1); }
    }
    if (dir < 0) return 0;
    int cx[64], cy[64], cd[64];
    if (n > 64) n = 64;
    for (int k = 0; k < n; k++) {                    /* 1re passe : vérifier qu'il y a la place */
        if (k) {
            int back = (dir + 2) & 3;
            x += DX[back]; y += DY[back];
            int t = track_at(s, x, y);
            if (!t) return 0;
            int sh = W->o[t].state;
            if ((sh > 6 && sh < 11) || sh > 0x13) return 0;
            int e = R->trk_exits[sh] & ~(1 << dir) & 15, d = track_dir_bit(e);   /* sortie arrière = sorties − côté de la voiture de devant */
            if (d < 0) return 0;
            dir = (d + 2) & 3;
        }
        cx[k] = x; cy[k] = y; cd[k] = dir;
    }
    int head = 0, prev = 0;
    for (int k = 0; k < n; k++) {
        int c = obj_new(s, CL_CAR);
        if (!c) break;
        Obj *o = &W->o[c];
        o->state = 8; o->dir = (int16_t)cd[k]; o->link = (int16_t)ri; o->loops = (int16_t)k;
        o->x = cx[k] * 256 + 128; o->y = cy[k] * 256 + 128;
        o->follower = (int16_t)head;
        if (prev) W->o[prev].next = (int16_t)c;
        if (!head) { head = c; r->follower = (int16_t)c; }
        prev = c;
        obj_place(s, c);
    }
    r->seats = (int16_t)n;
    r->aboard = 0;
    return head != 0;
}

static void close_one(Sim *s, int ri)
{
    Obj *r = &W->o[ri];
    while (r->next) { int p = r->next; r->next = W->o[p].next; W->o[p].next = 0; track_unload(s, ri, p); }
    for (int i = 1; i < MAX_OBJ; i++) {
        Obj *c = &W->o[i];
        if (c->cls != CL_CAR || c->link != ri) continue;
        if (s->r->ride[r->model].track == 3)            /* monorail : les passagers sont chaînés sur la voiture (+0x47) */
            while (c->head > 0 && W->o[c->head].cls == CL_PEEP) {
                int p = c->head; c->head = W->o[p].next; W->o[p].next = 0; W->o[p].follower = 0; track_unload(s, ri, p);
            }
        obj_free(s, i);
    }
    for (int i = 1; i < MAX_OBJ; i++)                  /* têtes de looping : plus de voitures dedans (+0x7A) */
        if (W->o[i].cls == CL_TRACK && W->o[i].link == ri) W->o[i].lp_list = 0;
    r->follower = 0; r->phase = 0; r->aboard = 0; r->open = 0;
}

/* Fermeture (ou démolition) : passagers rendus à la station, voitures retirées. Monorail (0x448BA) : toute la
   ligne est fermée, station par station (+0xC0 puis +0xC2) : passagers déposés (0x449FF), voitures retirées,
   tête de file libérée (0x32142), file et passagers remis à 0, attraction fermée. */
void coaster_close(Sim *s, int ri)
{
    Obj *r = &W->o[ri];
    if (s->r->ride[r->model].track == 3 && r->lp_list) {
        for (int k = r->lp_list, nk; k; k = nk) {
            nk = W->o[k].lp_next;
            if (W->o[k].cls != CL_RIDE) break;
            if (k != ri) close_one(s, k);
            W->o[k].lp_list = W->o[k].lp_next = 0;
        }
        r->lp_list = r->lp_next = 0;
    }
    close_one(s, ri);
}

/* Bouton « ouvrir » (0x15FBD, cas 0x10) : boucle fermée ? argent ? puis les voitures. 0 ok, −1 boucle, −2 argent, −3 place */
static int mono_open(Sim *s, int ri);
int coaster_open(Sim *s, int ri)
{
    Obj *r = &W->o[ri];
    if (s->r->ride[r->model].track == 3) return mono_open(s, ri);
    if (r->bdir <= 0) {                                /* secours seulement : +0x12 est toujours posé par 0x2EBB7 */
        for (int d = 0; d < 4 && r->bdir <= 0; d++) if (track_at(s, r->ax + DX[d], r->ay + DY[d])) r->bdir = (int16_t)(d + 1);
    }
    long c = coaster_walk(s, ri, 1);
    if (c < 0) return -1;
    if (P->money - c - P->committed < 0 && !r->prizes) return -2;
    if (!coaster_cars(s, ri, W->r_seats[r->model])) return -3;
    coaster_walk(s, ri, 0);
    r->open = 1;
    if (!r->prizes) { ledger(s, 0x17, -(int32_t)c); r->prizes = 1; }   /* +0xBF : la voie n'est payée qu'une fois */
    return 0;
}


/* ====================================================== monorail (voie type 3, texte 0xDB) =====
   Plusieurs stations sur une même boucle. Station : lp_list = 1re station de la boucle (+0xC0),
   lp_next = suivante (+0xC2), lp_frame = virages comptés (+0xC4). Chaque voiture roule seule
   (état 0x22, vitesse 8), prend 2 passagers et les dépose à la station suivante. */

static int is_mono(Sim *s, const Obj *r) { return r->cls == CL_RIDE && s->r->ride[r->model].track == 3 && s->r->ride[r->model].mode == 6; }

/* voiture de monorail (de ce modèle) sur une case */
static int mono_car_at(Sim *s, int x, int y, int model)
{
    Tile *t = tile_at(s, x, y);
    if (!t) return 0;
    for (int k = t->occ; k; k = W->o[k].tnext)
        if (W->o[k].cls == CL_CAR && W->o[W->o[k].link].cls == CL_RIDE && W->o[W->o[k].link].model == model) return k;
    return 0;
}

/* 0x44439 : parcours de la boucle ; relie les stations rencontrées ; coût ou −(coût + 1) */
static long mono_walk(Sim *s, int ri, int pay)
{
    Obj *r = &W->o[ri];
    const Rules *R = s->r;
    static const uint8_t OPP[9] = { 0, 4, 8, 0, 1, 0, 0, 0, 2 };
    int d0 = r->bdir - 1;
    if (d0 < 0) return -1000000000L;
    int px[2], py[2], b[2], turn[2] = { 0, 0 }, started = 0, head = 0, prev = 0, pieces = 0;
    px[0] = px[1] = r->ax + DX[d0]; py[0] = py[1] = r->ay + DY[d0];
    int k0 = track_at(s, px[0], py[0]);
    if (!k0) return -1000000000L;
    int sh = W->o[k0].state < 24 ? W->o[k0].state : 0;
    b[0] = R->trk_in[sh * 2]; b[1] = R->trk_in[sh * 2 + 1];
    long cost = 0;
    for (int guard = 0; guard < 20000 && b[0] + b[1]; guard++)
        for (int k = 0; k < 2; k++) {
            if (!b[k]) continue;
            int t = track_at(s, px[k], py[k]);
            if (!t) { b[k] = 0; continue; }
            Obj *o = &W->o[t];
            static const int TURN[5] = { 0, -1, 0, 1, 0 };   /* 0xB8FD0 */
            if (o->state < 5) turn[k] += TURN[o->state];
            for (int d = 0; d < 4; d++) {                  /* station voisine : on l'ajoute à la chaîne */
                int st = station_at(s, px[k] + DX[d], py[k] + DY[d]);
                if (!st || !is_mono(s, &W->o[st]) || st == head) continue;
                if (!head) head = st; else if (prev && prev != st) W->o[prev].lp_next = (int16_t)st;
                W->o[st].lp_frame = (int16_t)turn[k]; W->o[st].lp_list = (int16_t)head; W->o[st].lp_next = 0;
                prev = st;
                break;
            }
            if (px[0] == px[1] && py[0] == py[1] && started) {
                if (pay && head) W->o[head].seats = (int16_t)(pieces / 20);
                return cost;
            }
            started = 1;
            b[k] = ~OPP[b[k] < 9 ? b[k] : 0] & (o->state < 24 ? R->trk_exits[o->state] : 0) & 15;
            if (!b[k]) continue;
            int d = b[k] == 1 ? 0 : b[k] == 2 ? 1 : b[k] == 4 ? 2 : b[k] == 8 ? 3 : -1;
            if (d < 0) { b[k] = 0; continue; }
            px[k] += DX[d]; py[k] += DY[d];
            if (o->bx != o->height + 1 || o->by != o->shape2) {
                if (!pay) { o->bx = (int16_t)(o->height + 1); o->by = o->shape2; }
                cost += R->trk_cost[o->height < 15 ? o->height : 14] + R->ride[r->model].piece_cost;
            }
            pieces++;
        }
    return -(cost + 1);
}

/* 0x41936 (texte 0xDB) : les voitures d'une station ; la 1re attend (état 8), les autres roulent (0x22) */
static int mono_cars(Sim *s, int ri, int n)
{
    Obj *r = &W->o[ri];
    const Rules *R = s->r;
    int x = -1, y = -1, dir = -1;
    for (int d = 0; d < 4 && dir < 0; d++) {
        int t = track_at(s, r->ax + DX[d], r->ay + DY[d]);
        if (t && (W->o[t].state < 7 || W->o[t].state > 10) && W->o[t].state < 0x14) {
            dir = R->car_dir[d]; x = r->ax + DX[d]; y = r->ay + DY[d];
            if (r->lp_frame) dir = (dir + 2) & 3;          /* +0xC4 ≠ 0 : on part dans l'autre sens */
        }
    }
    if (dir < 0) return 0;
    int head = 0;
    for (int k = 0; k < n && k < 32; k++) {
        if (k) {
            int back = (dir + 2) & 3;
            x += DX[back]; y += DY[back];
            int t = track_at(s, x, y);
            if (!t) break;
            int sh = W->o[t].state;
            if ((sh > 6 && sh < 11) || sh > 0x13) break;
            int e = R->trk_exits[sh] & ~(1 << dir) & 15, d = track_dir_bit(e);
            if (d < 0) break;
            dir = (d + 2) & 3;
        }
        int c = obj_new(s, CL_CAR);
        if (!c) break;
        Obj *o = &W->o[c];
        o->dir = (int16_t)dir; o->link = (int16_t)ri; o->loops = (int16_t)k;
        o->x = x * 256 + 128; o->y = y * 256 + 128;
        if (!head) { head = c; o->state = 8; r->follower = (int16_t)c; }
        else { o->state = 0x22; o->speed = 8; o->follower = (int16_t)head; }
        obj_place(s, c);
    }
    return head != 0;
}

/* Bouton « ouvrir » d'une station de monorail (0x15FBD → 0x44439 + 0x447E3) */
static int mono_open(Sim *s, int ri)
{
    Obj *r = &W->o[ri];
    long c = mono_walk(s, ri, 1);
    if (c < 0) return -1;
    if (P->money - c - P->committed < 0 && !r->prizes) return -2;
    int head = r->lp_list ? r->lp_list : ri, n = 0;
    for (int k = head; k; k = W->o[k].lp_next) n++;
    if (!n) n = 1;
    if (!r->prizes) ledger(s, 0x17, -(int32_t)c);
    int per = W->o[head].seats / n + 2, total = 0;
    for (int k = head; k; k = W->o[k].lp_next) {
        Obj *st = &W->o[k];
        for (int q = 1; q < MAX_OBJ; q++) if (W->o[q].cls == CL_CAR && W->o[q].link == k) obj_free(s, q);
        mono_cars(s, k, per);
        st->open = 1; st->prizes = 1; st->phase = 0; st->aboard = 0;
        total += per * 2;
    }
    for (int k = head; k; k = W->o[k].lp_next) W->o[k].seats = (int16_t)total;   /* +0x26 = places de toute la boucle */
    mono_walk(s, ri, 0);
    return 0;
}

/* 0x449FF : un passager descend de la voiture à cette station */
static void mono_unload(Sim *s, int p, int ri, int car)
{
    Obj *c = &W->o[car];
    c->head = W->o[p].next; W->o[p].next = 0; W->o[p].follower = 0;
    track_unload(s, ri, p);
    for (int k = W->o[ri].lp_list ? W->o[ri].lp_list : ri; k; k = W->o[k].lp_next) if (W->o[k].aboard > 0) W->o[k].aboard--;
    if (c->carried > 0) c->carried--;
}

/* 0x44208 : station de monorail */
static void mono_station(Sim *s, int i)
{
    Obj *r = &W->o[i];
    if (!r->follower) return;                              /* pas encore ouverte */
    int car = 0;
    for (int d = 0; d < 4 && !car; d++) car = mono_car_at(s, r->ax + DX[d], r->ay + DY[d], r->model);
    if (r->phase == 4) {
        if ((W->ticks & 7) == 0 && car) {
            if (W->o[car].head) { mono_unload(s, W->o[car].head, i, car); if (!W->o[car].head) { r->phase = 0; W->o[car].carried = 0; } }
            else { r->phase = 0; W->o[car].carried = 0; }
        }
    } else if (r->phase == 0) {
        int p = r->head;
        if (p && car && W->o[car].state == 8 && W->o[p].cls == CL_PEEP && W->o[p].state == P_QWAIT && W->o[p].link == i) {
            Obj *o = &W->o[p], *c = &W->o[car];             /* 0x30C65 */
            queue_pop(s, r, o, p);
            o->state = P_RIDE;
            o->ridden |= 1u << (s->r->ride[r->model].bit & 31);
            o->link = (int16_t)i; o->variant += 3;
            o->next = c->head; c->head = (int16_t)p; o->follower = (int16_t)car;
            obj_set_anim(s, o, s->r->peep_anim[o->type & 7][11]);
            for (int k = r->lp_list ? r->lp_list : i; k; k = W->o[k].lp_next) { W->o[k].carried++; W->o[k].aboard++; }
            if (++c->carried > 1) {                          /* 2 passagers : départ (0x31ED3) */
                r->nrides++;
                r->wear += (7 - r->delay) + r->ride_time / 256 + (uint16_t)r->nrides / 6;   /* tours lus en non signé (ushort / 6) */
                if (r->wear > 2 * W->r_rel[r->model]) { ride_destroy(s, i); return; }
                r->phase = 1;
            }
        }
        if (r->owed && W->clock - r->built > 999) ride_pay_owed(s, r, 0);
    }
    if (r->phase == 1) r->phase = 2;
}

/* 0x420C7 (type 3) et 0x43BAA : voiture de monorail */
static void mono_car(Sim *s, int i)
{
    Obj *c = &W->o[i];
    const Rules *R = s->r;
    if (c->state == 8) {
        for (int d = 0; d < 4; d++) {
            int st = station_at(s, (c->x >> 8) + DX[d], (c->y >> 8) + DY[d]);
            if (!st || !is_mono(s, &W->o[st])) continue;
            Obj *r = &W->o[st];
            if (r->phase == 2) {
                c->state = 0x22; c->speed = 8;
                if (r->aboard < r->seats) r->phase = 0;
            }
            break;
        }
        return;
    }
    if (c->state != 0x22) return;
    int v = c->speed;
    int nx = c->x + DX[c->dir] * v, ny = c->y + DY[c->dir] * v;
    int tx = nx >> 8, ty = ny >> 8, xl = nx & 255, yl = ny & 255;
    if (!(tx == (c->x >> 8) && ty == (c->y >> 8))) {
        int other = mono_car_at(s, tx, ty, W->o[c->link].model);
        if (other && other != i) {                          /* une voiture devant : on attend, et on la pousse si elle est arrêtée */
            if (W->o[other].state == 8) { W->o[other].state = 0x22; W->o[other].speed = 8; }
            return;
        }
    }
    int t = track_at(s, tx, ty);
    if (!t) {
        /* 0x43BAA : plus de voie → état 0x20, vitesse + (0xBECAC & 3) + (horloge & 3) ; une pièce derrière : hauteur
           de chute = hauteur × 0x18 + 0x11 et le premier passager (+0x47) est éjecté (type 2), station : à bord − 1,
           places − 1. Sans pièce derrière : chute nulle, personne n'est éjecté (tel quel). */
        c->x = nx; c->y = ny; obj_place(s, i); c->state = 0x20; c->timer = 0;
        c->speed = (int16_t)(c->speed + (W->mouse_x & 3) + (W->clock & 3));   /* 0xBECAC = abscisse de la souris */
        int bd = (c->dir + 2) & 3, bt = track_at(s, tx + DX[bd], ty + DY[bd]);
        if (bt) {
            c->fall = (int16_t)(W->o[bt].height * 0x18 + 0x11);
            if (c->head > 0 && W->o[c->head].cls == CL_PEEP) {
                int p = c->head; c->head = W->o[p].next; W->o[p].next = 0; W->o[p].dir = c->dir;
                peep_eject(s, p, 2, i, c->speed);
                Obj *st = &W->o[c->link];
                if (st->cls == CL_RIDE) { st->aboard--; st->seats--; }
            }
        } else c->fall = 0;
        return;
    }
    Obj *pc = &W->o[t];
    if (pc->state < 5) {
        int d = c->dir, L = d * 4 + pc->state - 1;
        switch (L) {
        case 1: if (yl < 0x80 || yl - v < 0) { d = 1; xl = 0xFF - yl; yl = 0x80; } break;
        case 2: if (yl < 0x80 || yl - v < 0) { d = 3; xl = yl; yl = 0x80; } break;
        case 6: if (xl > 0x80 || v + xl > 0xFF) { d = 2; yl = xl; xl = 0x80; } break;
        case 7: if (xl > 0x80 || v + xl > 0xFF) { d = 0; yl = 0xFF - xl; xl = 0x80; } break;
        case 8: if (yl > 0x80 || v + yl > 0xFF) { d = 1; xl = yl; yl = 0x80; } break;
        case 11: if (yl > 0x80 || v + yl > 0xFF) { d = 3; xl = 0xFF - yl; yl = 0x80; } break;
        case 12: if (xl < 0x80 || xl - v < 0) { d = 0; yl = xl; xl = 0x80; } break;
        case 13: if (xl < 0x80 || xl - v < 0) { d = 2; yl = 0xFF - xl; xl = 0x80; } break;
        }
        c->dir = (int16_t)d;
    }
    int old = c->tile;
    c->x = tx * 256 + xl; c->y = ty * 256 + yl;
    obj_place(s, i);
    if (c->tile == old) return;
    for (int d = 0; d < 4; d++) {                           /* station voisine : arrêt, on décharge */
        int st = station_at(s, tx + DX[d], ty + DY[d]);
        if (!st || !is_mono(s, &W->o[st])) continue;
        c->state = 8; c->x = tx * 256 + 128; c->y = ty * 256 + 128; obj_place(s, i);
        c->timer = 200; W->o[st].phase = 4;
        sfx_at(s, 0x13, tx, ty);
        return;
    }
    (void)R;
}

/* 0x41F3D : station */
static void coaster_station(Sim *s, int i)
{
    Obj *r = &W->o[i];
    if (s->r->ride[r->model].track == 3) { mono_station(s, i); return; }
    if (r->phase == 4) {
        if ((W->ticks & 7) == 0) {
            if (r->next) { int p = r->next; r->next = W->o[p].next; W->o[p].next = 0; track_unload(s, i, p); if (r->aboard > 0) r->aboard--; }
            else { r->phase = 0; r->aboard = 0; }
        }
    } else if (r->phase == 0) {
        int p = r->head;
        if (p && W->o[p].cls == CL_PEEP && W->o[p].state == P_QWAIT && W->o[p].link == i) {
            Obj *o = &W->o[p];
            queue_pop(s, r, o, p);
            ride_pay_owed(s, r, 0);
            o->state = P_RIDE;
            o->next = r->next; r->next = (int16_t)p;
            o->ridden |= 1u << (s->r->ride[r->model].bit & 31);
            o->link = (int16_t)i; o->variant += 3; o->follower = 0;
            r->carried++; r->depart = 64;
            if (++r->aboard >= r->seats) {               /* 0x31ED3 */
                r->nrides++;
                r->wear += (7 - r->delay) + r->ride_time / 256 + (uint16_t)r->nrides / 6;   /* tours lus en non signé (ushort / 6) */
                if (r->wear > 2 * W->r_rel[r->model]) { ride_destroy(s, i); return; }
                r->phase = 1;
            }
        } else {
            if (r->owed && W->clock - r->built > 999) ride_pay_owed(s, r, 0);
            /* amélioration du remake (désactivée par défaut) : plus personne en tête de file pendant ~512 tops →
               le train part avec ceux qui sont montés ; l'original attend qu'il soit plein */
            if (s->train_go && r->aboard > 0 && !p && !(W->ticks & 7) && --r->depart <= 0) {
                r->nrides++;
                r->wear += (7 - r->delay) + r->ride_time / 256 + (uint16_t)r->nrides / 6;
                if (r->wear > 2 * W->r_rel[r->model]) { ride_destroy(s, i); return; }
                r->phase = 1;
            }
        }
    }
    if (r->phase == 1) r->phase = 2;
}


/* 0x43A33 : voiture déraillée ; elle file tout droit, tombe, et laisse un cratère (type de case 0x28) */
static void car_fall(Sim *s, int i)
{
    Obj *c = &W->o[i];
    c->x += DX[c->dir] * c->speed; c->y += DY[c->dir] * c->speed;
    int tx = c->x >> 8, ty = c->y >> 8;
    if (tx < 2 || tx > 0x3D || ty < 2 || ty > 0x36) c->fall = 0;
    else obj_place(s, i);
    c->fall = (int16_t)(c->fall - c->timer);
    if (c->fall < 1) {
        Tile *t = tile_at(s, tx, ty);
        if (t && in_map(tx, ty)) t->type = 0x28;
        obj_free(s, i);
        return;
    }
    if ((W->ticks & 3) == 0) c->timer += 3;
}

/* 0x42E06 : voiture dans un looping (état 12) */
static void car_loop(Sim *s, int i)
{
    Obj *c = &W->o[i];
    const Rules *R = s->r;
    Obj *hp = &W->o[c->lp_head];
    Obj *h = c->follower ? &W->o[c->follower] : c;
    if (!c->follower) {
        if (c->speed < 8 && c->speed > -8) { if (c->speed >= 1) c->speed = 8; else { if (c->speed == 0) c->timer = 0; c->speed = -8; } }
        else if (c->speed > 0xE0) c->speed = 0xE0;
        else if (c->speed < -0xE0) c->speed = -0xE0;
    }
    int nf = hp->lp_frames > 0 ? hp->lp_frames : 1;
    c->timer = (int16_t)(c->timer - h->speed);
    if (h->speed < 1) {
        if (c->timer < 0x40) return;
        if (h == c && hp->type == 2) {
            int g = R->loop_grav[(c->lp_frame * 256 / nf) & 255];
            c->speed = (int16_t)(c->speed - (g * 13 >> 8));
            if (c->speed > 0) return;
        }
        c->timer = 0;
        if (--c->lp_frame > 0) return;
    } else {
        if (c->timer > 0) return;
        if (h == c && hp->type == 2) {
            int g = R->loop_grav[(c->lp_frame * 256 / nf) & 255];
            c->speed = (int16_t)(c->speed - (g * 13 >> 8));
            if (c->speed < 0) return;
        }
        c->timer = 0x40;
        if (++c->lp_frame < nf) return;
    }
    /* sortie de la boucle */
    if (hp->lp_list == i) hp->lp_list = c->lp_next;
    else for (int k = hp->lp_list; k; k = W->o[k].lp_next) if (W->o[k].lp_next == i) { W->o[k].lp_next = c->lp_next; break; }
    int hx = hp->x >> 8, hy = hp->y >> 8, back = h->speed < 1;
    switch (c->dir & 3) {
    case 0: c->x = (c->x & ~255) | 0x80; c->y = back ? (hy + 1) * 256 : (hy - 4) * 256 + 0xFF; break;
    case 1: c->y = (c->y & ~255) | 0x80; c->x = back ? (hx - 1) * 256 + 0xFF : (hx + 3) * 256; break;
    case 2: c->x = (c->x & ~255) | 0x80; c->y = back ? (hy - 4) * 256 + 0xFF : (hy + 1) * 256; break;
    case 3: c->y = (c->y & ~255) | 0x80; c->x = back ? (hx + 3) * 256 : (hx - 1) * 256 + 0xFF; break;
    }
    c->lp_next = 0; c->resume = 0; c->state = 10;
    obj_place(s, i);
    int last = !c->next;
    if (!((h->speed < 0 && h == c) || (h->speed > 0 && last && h->state == 10))) return;
    for (int k = h->next; k; k = W->o[k].next) if (W->o[k].state != 10) return;
    if (h->speed > 0) {
        static const int SX[4] = { 0x80, 0, 0x80, 0xFF }, SY[4] = { 0xFF, 0x80, 0, 0x80 };
        h->x = (h->x & ~255) | SX[h->dir & 3]; h->y = (h->y & ~255) | SY[h->dir & 3];
        obj_place(s, (int)(h - W->o));
    }
    Obj *prev = h;                                         /* les suivantes se recollent derrière la tête */
    for (int k = h->next; k; k = W->o[k].next) {
        Obj *cur = &W->o[k];
        int px = prev->x >> 8, py = prev->y >> 8;
        int pt = track_at(s, px, py);
        if (!pt) break;
        Obj *pp = &W->o[pt];
        int ex = R->trk_rec[pp->type & 3][pp->state < 24 ? pp->state : 0][0x11], bit;
        if (!(ex & (1 << prev->dir))) bit = 1 << ((prev->dir + 2) & 3);
        else bit = ex & ~(1 << prev->dir);
        int bd = bit == 1 ? 0 : bit == 2 ? 1 : bit == 4 ? 2 : bit == 8 ? 3 : -1;
        if (bd < 0) break;
        int qx = px + DX[bd], qy = py + DY[bd];
        int qt = track_at(s, qx, qy);
        if (!qt) break;
        Obj *qp = &W->o[qt];
        int qe = R->trk_rec[qp->type & 3][qp->state < 24 ? qp->state : 0][0x11] & ~(1 << ((bd + 2) & 3)) & 15;
        int nd = qe == 1 ? 0 : qe == 2 ? 1 : qe == 4 ? 2 : qe == 8 ? 3 : -1;
        if (nd >= 0) cur->dir = (int16_t)((nd + 2) & 3);
        int sd = h->speed < 0 ? (cur->dir + 2) & 3 : cur->dir;
        static const int SX[4] = { 0x80, 0, 0x80, 0xFF }, SY[4] = { 0xFF, 0x80, 0, 0x80 };
        cur->x = qx * 256 + SX[sd]; cur->y = qy * 256 + SY[sd];
        obj_place(s, k);
        prev = cur;
    }
    if (h->speed < 0)
        for (int k = h->next; k; k = W->o[k].next) {
            Obj *cur = &W->o[k];
            cur->x -= DX[cur->dir] * h->speed; cur->y -= DY[cur->dir] * h->speed;
            obj_place(s, k);
        }
}

/* 0x420C7 (état 8, en gare) et 0x42392 (état 10, roule) */
static void car_loop(Sim *s, int i);
static void car_fall(Sim *s, int i);
void car_tick(Sim *s, int i)
{
    Obj *c = &W->o[i];
    const Rules *R = s->r;
    Obj *st = &W->o[c->link];
    if (st->cls != CL_RIDE) { obj_free(s, i); return; }
    if (s->r->ride[st->model].track == 3 && c->state != 0x20) { mono_car(s, i); return; }
    if (c->state == 8) {
        if (c->follower) { if (W->o[c->follower].state != c->state) c->state = W->o[c->follower].state; }
        else if (st->phase == 2) { c->state = 10; c->resume = 4; c->speed = st->delay; }
        if (c->state == 10) {                            /* un passager pour cette voiture */
            c->head = 0;
            for (int p = st->next; p; p = W->o[p].next)
                if (!W->o[p].follower) {
                    W->o[p].follower = (int16_t)i; c->head = (int16_t)p;
                    obj_set_anim(s, &W->o[p], R->peep_anim[W->o[p].type & 7][11]);
                    break;
                }
        }
        return;
    }
    if (c->state == 12) { car_loop(s, i); return; }
    if (c->state == 0x20) { car_fall(s, i); return; }
    if (c->state != 10) return;
    Obj *h = c->follower ? &W->o[c->follower] : c;
    if (!c->follower) {
        c->speed = (int16_t)(c->speed + sgn8(c->resume));
        if (c->speed < 8 && c->speed > 0) c->speed = 8;
        else if (c->speed > 0xE0) c->speed = 0xE0;
    }
    int v = h->speed, sv = v < 0 ? -v : v, acc = (uint8_t)h->resume;
    int d = v < 0 ? (c->dir + 2) & 3 : c->dir;
    int nx = c->x + DX[c->dir] * v, ny = c->y + DY[c->dir] * v;
    int tx = nx >> 8, ty = ny >> 8, xl = nx & 255, yl = ny & 255;
    int t = track_at(s, tx, ty);
    if (!t) {                                            /* 0x42392 : plus de voie -> déraillement (état 0x20) */
        if (getenv("OTP_DBG")) fprintf(stderr, "déraille voiture %d tête %d de (%d,%d)s(%d,%d) vers (%d,%d) sens %d v %d\n", i, c->follower, c->x >> 8, c->y >> 8, c->x & 255, c->y & 255, nx >> 8, ny >> 8, c->dir, v);
        c->x = nx; c->y = ny; obj_place(s, i); c->state = 0x20;
        if (!c->follower) {                              /* 0x42392 : la voiture de derrière (+0x61) devient la tête */
            int nh = c->next;
            if (nh) {
                W->o[nh].speed = c->speed; W->o[nh].follower = 0;
                for (int k = W->o[nh].next; k; k = W->o[k].next) W->o[k].follower = (int16_t)nh;
            }
            if (st->follower == i) st->follower = (int16_t)nh;
        } else {                                         /* sinon elle sort de la chaîne du train */
            c->speed = h->speed;
            for (int k = c->follower; k; k = W->o[k].next) if (W->o[k].next == i) { W->o[k].next = c->next; break; }
        }
        c->next = 0; c->follower = 0;
        c->speed = (int16_t)(c->speed + (W->clock & 3) + (rnd(s, 4)));
        int bt = track_at(s, (c->x >> 8) + DX[(c->dir + 2) & 3], (c->y >> 8) + DY[(c->dir + 2) & 3]);
        c->fall = bt ? (int16_t)(W->o[bt].height * 0x18 + 0x11) : 0;
        c->timer = 0;
        if (bt && c->head && W->o[c->head].cls == CL_PEEP && W->o[c->head].link) {   /* 0x66189(2, passager, voiture, vitesse), seulement s'il tombe d'une pièce */
            Obj *p = &W->o[c->head];
            Obj *rr = &W->o[c->link];
            int prev = 0;
            for (int k = rr->next; k; prev = k, k = W->o[k].next)
                if (k == c->head) { if (prev) W->o[prev].next = p->next; else rr->next = p->next; break; }
            p->next = 0; p->follower = 0; p->dir = c->dir;
            peep_eject(s, c->head, 2, i, c->speed);
            if (rr->aboard > 0) rr->aboard--;
            if (rr->seats > 0) rr->seats--;
            c->head = 0;
        }
        return;
    }
    Obj *pc = &W->o[t];
    if (pc->state < 5) {                                 /* virages : on tourne à mi-case */
        int L = d * 4 + pc->state - 1;
        switch (L) {
        case 1: if (yl < 0x80 || yl - sv - acc < 0) { d = 1; xl = 0xFF - yl; yl = 0x80; } break;
        case 2: if (yl < 0x80 || yl - sv - acc < 0) { d = 3; xl = yl; yl = 0x80; } break;
        case 6: if (xl > 0x80 || acc + xl + sv > 0xFF) { d = 2; yl = xl; xl = 0x80; } break;
        case 7: if (xl > 0x80 || acc + xl + sv > 0xFF) { d = 0; yl = 0xFF - xl; xl = 0x80; } break;
        case 8: if (yl > 0x80 || acc + yl + sv > 0xFF) { d = 1; xl = yl; yl = 0x80; } break;
        case 11: if (yl > 0x80 || acc + yl + sv > 0xFF) { d = 3; xl = 0xFF - yl; yl = 0x80; } break;
        case 12: if (xl < 0x80 || xl - sv - acc < 0) { d = 0; yl = xl; xl = 0x80; } break;
        case 13: if (xl < 0x80 || xl - sv - acc < 0) { d = 2; yl = 0xFF - xl; xl = 0x80; } break;
        }
    }
    c->dir = (int16_t)(v < 0 ? (d + 2) & 3 : d);
    int old = c->tile;
    c->x = tx * 256 + xl; c->y = ty * 256 + yl;
    obj_place(s, i);
    if (c->head && W->o[c->head].cls == CL_PEEP && W->o[c->head].link && pc->shape2 >= 1 && pc->shape2 <= 4
        && st->wear > 17 && (rnd(s, 0x8000) & 63) == 63 && (h->speed > 0x23 || h->speed < -0x23)) {
        /* 0x65D25 : virage pris trop vite sur une attraction usée → le passager est éjecté (0x66189 type 1) */
        Obj *p = &W->o[c->head];
        int prev = 0;
        for (int k = st->next; k; prev = k, k = W->o[k].next)
            if (k == c->head) { if (prev) W->o[prev].next = p->next; else st->next = p->next; break; }
        p->next = 0; p->follower = 0; p->dir = c->dir;
        peep_eject(s, c->head, 1, i, h->speed);
        if (st->aboard > 0) st->aboard--;               /* 0x65D25 : seulement +0x30 (à bord), pas les places +0x26 */
        c->head = 0;
    }
    if (c->tile == old) return;
    if (pc->state > 0x12 && pc->lp_head) {               /* 0x42392 : entrée dans un looping -> état 12 */
        Obj *hp = &W->o[pc->lp_head];
        c->state = 12; c->lp_next = hp->lp_list; hp->lp_list = (int16_t)i; c->lp_head = pc->lp_head;
        if (h->speed < 1) { c->lp_frame = (int16_t)(hp->lp_frames - 1); c->timer = 0; }
        else { c->lp_frame = 0; c->timer = 0x40; }
        int hx = hp->x >> 8, hy = hp->y >> 8;
        if (c->dir == 0) c->y = (hy - 3) * 256 + (c->y & 255);
        else if (c->dir == 1) c->x = (hx + 2) * 256 + (c->x & 255);
        else { c->x = hx * 256 + (c->x & 255); c->y = hy * 256 + (c->y & 255); }
        obj_place(s, i);
        return;
    }
    if (c->head && W->o[c->head].cls == CL_PEEP)
        W->o[c->head].happy = (int16_t)(W->o[c->head].happy + R->trk_fun[pc->height < 15 ? pc->height : 14] + (((uint8_t)c->resume) >> 4) + 4);   /* octet +0x13 lu non signé (0x42392) */
    int ty3 = pc->type & 3;
    c->resume = (int16_t)sgn8(R->trk_rec[ty3][pc->shape2 >= 0 && pc->shape2 < 24 ? pc->shape2 : 0][0x0D + (c->dir & 3)]);   /* fiche de la forme dessinée +0x44 */
    if (!c->follower) {                                  /* tête : une station voisine arrête le train */
        for (int k = 0; k < 4; k++) {
            if (station_at(s, tx + DX[k], ty + DY[k]) != c->link) continue;
            c->state = 8; c->x = tx * 256 + 128; c->y = ty * 256 + 128; obj_place(s, i);
            c->timer = 200; c->head = 0; st->phase = 4;
            sfx_at(s, 0x13, tx, ty);                     /* +5 |= 1 : 0x1DD27 joue 0x13 à l'arrêt */
            return;
        }
    } else if (c->state != h->state && h->state != 12) {
        c->state = 8; c->x = tx * 256 + 128; c->y = ty * 256 + 128; obj_place(s, i); c->head = 0;
    }
}
