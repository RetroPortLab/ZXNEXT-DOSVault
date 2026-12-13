/* Lecture des sauvegardes du jeu d'origine (comparaison DOS / remake), voir dosimport.h et re/NOTES.md.
   Chaque champ est lu à la largeur trouvée dans le code d'origine (fonction citée) ; ce qui n'a pas d'équivalent
   exact dans le remake est approché et signalé dans le journal. */
#include "dosimport.h"
#include <stdlib.h>
#include <string.h>

#define W (s->w)
#define P (&s->w->park)

static int u8(const uint8_t *b, int o) { return b[o]; }
static int s8(const uint8_t *b, int o) { return (int8_t)b[o]; }
static int u16(const uint8_t *b, int o) { return b[o] | b[o + 1] << 8; }
static int s16(const uint8_t *b, int o) { return (int16_t)u16(b, o); }
static int32_t s32(const uint8_t *b, int o) { return (int32_t)((uint32_t)u16(b, o) | (uint32_t)u16(b, o + 2) << 16); }

int dos_load(DosSave *ds, const char *path)
{
    memset(ds, 0, sizeof *ds);
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END); ds->n = ftell(f); fseek(f, 0, SEEK_SET);
    if (ds->n != DS_SIZE) { fclose(f); return -2; }
    ds->d = malloc((size_t)ds->n);
    if (!ds->d || fread(ds->d, 1, (size_t)ds->n, f) != (size_t)ds->n) { fclose(f); dos_free(ds); return -3; }
    fclose(f);
    return 0;
}
void dos_free(DosSave *ds) { free(ds->d); ds->d = NULL; ds->n = 0; }

static const uint8_t *dobj(const DosSave *ds, int i) { return ds->d + DS_OBJ + i * DS_OBJSZ; }
static const uint8_t *dK(const DosSave *ds) { return ds->d + DS_K; }          /* fiche de parc du joueur humain (0xD3818) */
static const uint8_t *dB(const DosSave *ds) { return ds->d + DS_B; }          /* 0xD3814 */
static const uint8_t *dJ(const DosSave *ds) { return ds->d + DS_J; }          /* 0xD3808 */

/* animation (parmi des candidates) dont le cycle contient l'image ; −1 sinon */
static int anim_of(Sim *s, int frame, const int *cand, int n)
{
    for (int k = 0; k < n; k++) {
        if (cand[k] <= 0) continue;
        int f0 = anim_first(s->anim, cand[k]), f = f0;
        for (int g = 0; g < 256 && f > 0; g++) { if (f == frame) return cand[k]; f = anim_next(s->anim, f); if (f == f0) break; }
    }
    return -1;
}

/* +0x5F (animation à l'arrivée du mécanicien, animation spéciale d'un accident) garde une IMAGE (MSTA[n] déjà lu,
   0x333CB / 0x2FB85) ; le remake garde le n° d'animation : on cherche celle qui commence par cette image */
static int anim_by_first(Sim *s, int frame)
{
    if (frame <= 0) return 0;
    for (int a = 1; a < s->anim->nstart; a++) if (anim_first(s->anim, a) == frame) return a;
    return 0;
}

/* --------------------------------------------------------------------- étape 1 : globales */
static void import_globals(Sim *s, const DosSave *ds, FILE *log)
{
    const uint8_t *d = ds->d, *K = dK(ds), *B = dB(ds), *J = dJ(ds), *N = d + DS_NAMES;
    const Rules *R = s->r;
    Park *p = P;
    memcpy(W->riv.J, d + DS_J, sizeof W->riv.J);
    memcpy(W->riv.K, d + DS_K, sizeof W->riv.K);
    /* 0xD77A2 (parcs créés) n'est pas sauvé : recompté sur les fiches J actives (+0 ≠ 0) ; B+0x637 / +0x63C / +0x67C */
    W->riv.created = 0;
    for (int k = 0; k < NPLAYERS; k++) if (d[DS_J + k * DS_JSZ]) W->riv.created++;
    W->riv.buyer = (int16_t)u8(dB(ds), 0x637); W->riv.buyer_pct = (int16_t)u8(dB(ds), 0x63C); W->riv.last_buy = s32(dB(ds), 0x67C);
    W->clock = s32(d, DS_CLOCK); W->ticks = s32(d, DS_TICKS); W->rng = (uint32_t)s32(d, DS_RNG);
    /* 0xD6690.. : formulaire de la partie (0xD66F1 mode, 0xD66F2 visiteurs, 0xD66F5 niveau, 0xD66F6 / 0xD66F7
       concurrents), pays déjà eus 0xD66F8, argent de départ 0xD6718 */
    p->mode = (int16_t)u8(N, 0x61); p->visitors = (int16_t)u8(N, 0x62); p->difficulty = (int16_t)u8(N, 0x65);
    p->rivals = (int16_t)u8(N, 0x66); p->rival_force = (int16_t)u8(N, 0x67);
    memcpy(p->owned, N + 0x68, sizeof p->owned); W->start_bal = s32(N, 0x88); p->nparks = (int16_t)u8(N, 0x8C);
    /* J : argent +0x0A, prêt +0x12, engagé +0x0E (paiements différés, 0x21681), pays +5 (0x1A2CA) */
    p->money = s32(J, 0x0A); p->loan = s32(J, 0x12); p->committed = s32(J, 0x0E); p->country = (int16_t)s8(J, 5);
    for (int k = 0; k < 10; k++) p->build_spend[k] = s32(J, 0x37 + 4 * k);
    /* K (P+ dans le remake) : largeurs d'après les accès DAT_000d3818 du décompilé */
    p->happy_hi = (int16_t)s16(K, 0); p->happy_lo = (int16_t)s16(K, 2); p->size_s = (int16_t)s16(K, 4);
    p->tolerance = (int16_t)s16(K, 6); p->factor = (int16_t)s16(K, 8); p->hunger = (int16_t)u8(K, 0x0A);
    p->dirtiness = (int16_t)u8(K, 0x0B); p->contagion = (int16_t)u8(K, 0x0D);
    p->open = (int16_t)u8(K, 0x18); p->value = s32(K, 0x19); p->entry_price = (int16_t)u16(K, 0x1D);
    p->present = s16(K, 0x1F); p->rep = (int16_t)s8(K, 0x21); p->rep_prev = (int16_t)s8(K, 0x22);
    p->year_visitors = u16(K, 0x33); p->happy_out = s32(K, 0x43);
    p->last_bus = (int16_t)u8(K, 0x47); p->bus_cap = (int16_t)u8(K, 0x48); p->bus_level = (int16_t)u8(K, 0x49);
    p->up_level = (int16_t)u8(K, 0x4A); p->warehouse_cap = u16(K, 0x4B); p->bus_avg = (int16_t)u8(K, 0x51);
    p->intruders = (int16_t)s16(K, 0x52);
    p->shares_avail = (int16_t)s16(K, 0x60); p->shares_total = (int16_t)s16(K, 0x62);
    p->share_price = s32(K, 0x66); p->share_prev = s32(K, 0x6A);
    p->fw = (int16_t)u8(K, 0x77); p->fw_start = s32(K, 0x78);
    p->ndecor = (int16_t)s16(K, 0x7C); p->lakes = (int16_t)s16(K, 0x7E); p->dirt = s16(K, 0x80);
    p->nrides = (int16_t)u8(K, 0x82); p->ntoilets = (int16_t)u8(K, 0x83); p->toilet_use = s32(K, 0x84);
    p->excite_sum = s32(K, 0x8A); p->seats_sum = s16(K, 0x8E); p->destroyed = (int16_t)s16(K, 0x9F);
    p->fired = (int16_t)s16(K, 0xC4); p->t_wage = s32(K, 0xC6); p->wage_idx = (int16_t)s16(K, 0xCA);
    p->t_supply = s32(K, 0xE1); p->supply_idx = (int16_t)s16(K, 0xE5); p->games_sum = s32(K, 0x105);
    p->res_done_pts = s32(K, 0x12C);
    /* recherche (0x53F13) : budget K+0x114 et points K+0x120 (6 × i16), dépensé B+0x64C et coût B+0x664 (6 × i32) */
    for (int k = 0; k < 6; k++) {
        p->res_budget[k] = (int16_t)s16(K, 0x114 + 2 * k); p->res_points[k] = s16(K, 0x120 + 2 * k);
        p->res_spent[k] = s32(B, 0x64C + 4 * k); p->res_cost[k] = s32(B, 0x664 + 4 * k);
        p->res_done[k] = p->res_spent[k] >= p->res_cost[k];
    }
    /* B */
    W->peep_base = (int16_t)s16(B, 0x3E); p->led_open = s32(B, 0x42);
    /* livre de comptes (0x78943) : B+0x46 nombre de lignes, puis 7 octets par ligne en B+0x47 (catégorie, jour, mois, montant) */
    p->nledger = (int16_t)u8(B, 0x46); if (p->nledger > LEDGER_LINES) p->nledger = LEDGER_LINES;
    for (int k = 0; k < p->nledger; k++) {
        const uint8_t *l = B + 0x47 + 7 * k;
        p->ledger[k].cat = l[0]; p->ledger[k].day = l[1]; p->ledger[k].month = l[2]; p->ledger[k].amount = s32(l, 3);
    }
    p->price_pct = (int16_t)s16(B, 0x2C0);
    W->track_orient = (int16_t)u8(B, 0x680);
    p->strike = (uint8_t)u8(B, 0x681); p->fail_w = (uint8_t)u8(B, 0x682); p->fail_s = (uint8_t)u8(B, 0x683);
    p->cst_h = (uint8_t)u8(B, 0x641); p->cst_n = (uint16_t)u16(B, 0x642); p->cst_v = s32(B, 0x644);
    p->riv_len = (uint16_t)u16(B, 0x648); p->kart_len = (uint16_t)u16(B, 0x64A);
    W->tax_paid = s32(B, 0x68C); p->last_intruders = s32(B, 0x690);
    for (int k = 0; k < 9; k++) W->ye_last[k] = s32(B, 0x694 + 4 * k);
    p->leaver_rides = s32(B, 0x6B8); p->leavers = s32(B, 0x6BC); p->penalty = (int16_t)s16(B, 0x6C0);
    /* modèles vivants (mêmes fiches que les modèles de MAIN.EXE, voir rules.c) */
    for (int m = 0; m < R->nride; m++) {
        const uint8_t *a = d + DS_RIDES + m * 200;
        W->r_cost[m] = s32(a, 0xA2); W->r_seats[m] = (int16_t)u16(a, 0xA6); W->r_rel[m] = (int16_t)u8(a, 0xA8);
        W->r_excite[m] = (int16_t)u8(a, 0xA9); W->r_dur[m] = (int16_t)u16(a, 0xAC);
        W->r_avail[m] = (uint8_t)(u8(a, 0xC5) & 3); W->r_version[m] = (uint8_t)u8(a, 0xC6);   /* 0x53F13 : +0xC5 & 1 dispo., |= 4 amélioré */
    }
    for (int m = 0; m < R->nshop; m++) {
        const uint8_t *a = d + DS_SHOPS + m * 0x6B;
        W->s_price[m] = (int16_t)u16(a, 0x4F); W->s_value[m] = (int16_t)u16(a, 0x4D); W->s_chance[m] = (int16_t)u8(a, 0x5D);
        W->s_seas[m] = (int16_t)u8(a, 0x5F); W->s_avail[m] = (uint8_t)(u8(a, 0x66) & 3); W->s_cost[m] = s32(a, 0x49);
    }
    for (int m = 0; m < R->ndecor; m++) {
        const uint8_t *a = d + DS_DECOR + m * 56;
        W->d_avail[m] = (uint8_t)(u8(a, 0x35) & 3); W->d_count[m] = (uint8_t)u8(a, 0x37);
    }
    for (int t = 0; t < R->nstaff; t++) {
        const uint8_t *a = d + DS_STAFF + t * 54;
        p->wage[t] = (int16_t)u16(a, 0x24); W->st_level[t] = (int16_t)u8(a, 0x31);
    }
    /* stocks 0xD3C00 (14 octets : +2 prix, +4 quantité, +6 commandé, +0xA délai, +0xC écoulé ; 0x12B1F) */
    for (int k = 0; k < NSTOCK; k++) {
        const uint8_t *a = d + DS_STOCK + 14 * k;
        Stock *st = &p->stock[k];
        st->cost = (int16_t)u16(a, 2); st->qty = (int16_t)u16(a, 4); st->ordered = (int16_t)u16(a, 6);
        st->delay = (int16_t)u16(a, 0xA); st->elapsed = (int16_t)u16(a, 0xC);
    }
    /* pays 0xB7B38 (28 octets, modifiés par 0x51111) */
    for (int c = 0; c < 25 && c < 32; c++) {
        const uint8_t *a = d + DS_COUNTRY + 28 * c;
        W->c_infl[c] = (int16_t)u16(a, 9); W->c_int[c] = (int16_t)u16(a, 0xB); W->c_tax[c] = (int16_t)u16(a, 0xF);
    }
    W->econ_init = 1;
    W->weather = 0; W->wind = 0; W->wcount = 0; W->wstart = 0;
    if (log) fprintf(log, "  globales : horloge %ld, compteur %ld, graine %08lx, argent %ld, prêt %ld, présents %ld\n"
                          "    non repris : météo 0xB14CC.. (hors sauvegarde), séries des graphiques, conseiller\n",
                     (long)W->clock, (long)W->ticks, (unsigned long)W->rng, (long)p->money, (long)p->loan, (long)p->present);
}

/* --------------------------------------------------------------------- étape 2 : carte */
static void import_map(Sim *s, const DosSave *ds, FILE *log)
{
    int n = 0, nd = 0;
    for (int y = 0; y < MAP_H; y++)
        for (int x = 0; x < MAP_W; x++) {
            const uint8_t *t = ds->d + DS_MAP + (y * 64 + x) * 4;
            Tile *T = &W->map[y][x];
            T->type = t[2]; T->flags = t[3]; T->decor = 0; T->dmodel = 0; T->occ = 0; T->bld = 0;
            n += (t[3] & TF_DIRT) != 0;
            /* lien de case < 0 : petit décor posé (arbre, buisson…) = son n° (+0x26 du modèle, négatif), pas un objet
               (0x22E22 cherche le modèle dont +0x26 vaut le lien) ; le remake le garde dans dmodel (modèle + 1) */
            int lk = s16(t, 0);
            if (lk < 0) { for (int k = 0; k < s->r->ndecor; k++) if (s->r->decor[k].id == lk) { T->dmodel = (uint8_t)(k + 1); nd++; break; } }
        }
    if (log) fprintf(log, "  carte : 4 096 cases (type, drapeaux), %d cases sales, %d petits décors ; listes d'objets refaites à l'étape des objets\n", n, nd);
}

/* --------------------------------------------------------------------- objets */
static int is_gate_frame(Sim *s, int frame)
{
    for (int k = 0; k < s->r->nent; k++) if (s->r->ent_obj[k] && s->r->ent_obj[k] == frame) return 1;
    return 0;
}

/* champs communs à toutes les fiches : position, état, sens, vitesse, pas, image, cible */
static void common(Obj *o, const uint8_t *q)
{
    o->x = u16(q, 6); o->y = u16(q, 8); o->frame = (int16_t)u16(q, 0x0A);
    o->state = (uint8_t)u8(q, 0x0C); o->saved = (uint8_t)u8(q, 0x0D);
    o->dir = (int16_t)u8(q, 0x12); o->speed = (int16_t)u8(q, 0x13); o->steps = (int16_t)s16(q, 0x14);
    o->tile = -1; o->tnext = 0;
    /* recherche de chemin 0x349EB : +5 & 0x10 / 0x20 = on longe un obstacle (main gauche / droite), +0x71 = n° de la
       case où le contournement s'arrête */
    o->detour = (int16_t)((q[5] >> 4) & 3);
    if (o->detour) { int t = u16(q, 0x71); o->dx = (int16_t)(t % 64); o->dy = (int16_t)(t / 64); }
}

static void import_building(Sim *s, const DosSave *ds, int i, FILE *log)
{
    const uint8_t *q = dobj(ds, i);
    const Rules *R = s->r;
    Obj *o = &W->o[i];
    int cls = q[4];
    memset(o, 0, sizeof *o);
    common(o, q);
    switch (cls) {
    case 4: {                                  /* attraction (0x2FB85, 0x31ED3, 0x30B19, 0x31F95) */
        o->cls = CL_RIDE;
        o->model = (int16_t)(u16(q, 0x16) / 200);    /* +0x16 = n° × 200 (décalage dans 0xCCED0) */
        const RideModel *m = &R->ride[o->model];
        int off = m->obj_off, oy = (off + 32) >= 0 ? (off + 32) / 64 : -((-(off + 32) + 63) / 64), ox = off - oy * 64;
        o->ax = (int16_t)((o->x >> 8) - ox); o->ay = (int16_t)((o->y >> 8) - oy);
        o->delay = (int16_t)u8(q, 0x13); o->speed = 16;
        {   /* +0x14 compte à rebours (image quand il passe sous 1) ; le remake compte en montant jusqu'à « every » */
            int every = m->mode == 30 ? o->delay + 1 : o->delay * 2 + 1;
            o->ftick = (int16_t)(every - 1 - s16(q, 0x14)); if (o->ftick < 0) o->ftick = 0;
        }
        o->steps = 0;
        o->depart = (int16_t)s16(q, 0x1C); o->head = (int16_t)u16(q, 0x1E); o->loops = (int16_t)s32(q, 0x20);
        o->seats = (int16_t)u16(q, 0x26); o->waiting = s16(q, 0x2A); o->wear = u16(q, 0x2E);
        o->aboard = (int16_t)s16(q, 0x30); o->phase = (int16_t)s16(q, 0x32); o->ride_time = (int16_t)s16(q, 0x34);
        o->timer = (int16_t)(s16(q, 0x36) < 0 ? 0 : s16(q, 0x36));   /* 0x2FB85 la laisse passer sous 0, le remake s'arrête à 0 */
        o->owed = s16(q, 0x38); o->nrides = (int16_t)u16(q, 0x3A);
        o->carried = u16(q, 0x3C); o->built = s32(q, 0x3E); o->next = (int16_t)u16(q, 0x47);
        o->door = (int16_t)u16(q, 0x49); o->open = (int16_t)u8(q, 0x4B); o->saved_anim = (int16_t)anim_by_first(s, u16(q, 0x5F));
        o->cost = s32(q, 0x5B); o->mech = (int16_t)u16(q, 0x61); o->prizes = u8(q, 0xBF);
        {   /* sortie +0x73 (n° de case) ; le sens du passager vient de la case (0x31F95 : propriété 0x20 → +3) */
            int t = u16(q, 0x73);
            if (t) {
                o->exitdoor = 1; o->bx = (int16_t)(t % 64); o->by = (int16_t)(t / 64);
                int ty = W->map[o->by][o->bx].type;
                o->bdir = (int16_t)((R->props[ty] & 0x20) ? (R->shape[ty] & 3) : 0);
            }
        }
        int cand[4] = { m->an_idle, m->an_run, m->an_stop, m->icon }, a = anim_of(s, o->frame, cand, 4);
        o->anim = (int16_t)(a > 0 ? a : m->an_idle ? m->an_idle : m->icon);
        for (int k = 0; k < m->ntiles; k++) { int x = o->ax + m->tdx[k], y = o->ay + m->tdy[k]; if (in_map(x, y)) W->map[y][x].bld = (int16_t)i; }
        W->r_count[o->model]++;
        if (m->mode == 4 || m->mode == 6 || m->mode == 28) {
            /* station à circuit : +0x12 = côté des pièces (0xB48EC), +0x45 = 1re voiture, entrée +0x49 (objet 6 sur la station) ;
               monorail : +0xC0 1re station de la boucle, +0xC2 suivante, +0xC4 virages */
            o->bdir = (int16_t)(u8(q, 0x12) + 1); o->follower = (int16_t)u16(q, 0x45);   /* +0x12 = 0..3, le remake garde côté + 1 */
            o->lp_list = (int16_t)u16(q, 0xC0); o->lp_next = (int16_t)u16(q, 0xC2); o->lp_frame = (int16_t)u8(q, 0xC4);
        }
        if (m->mode == 30) {   /* spectacle (0x30803) : +0x59 n° du spectacle, +0x36 rang dans la suite 0xB8C60, +0x89 image du numéro,
                                  +0x87 image du décor ; +0x36 n'est pas une minuterie ici */
            o->saved_anim = (int16_t)u8(q, 0x59); o->show_idx = (int16_t)s16(q, 0x36); o->timer = 0;
            o->show_frame = (int16_t)u16(q, 0x89); o->stage_frame = (int16_t)u16(q, 0x87);
        }
        break;
    }
    case 6: {                                  /* entrée d'attraction : +0x16 attraction, +0x4D réservation du mécanicien */
        o->cls = CL_DOOR; o->link = (int16_t)u16(q, 0x16); o->ax = (int16_t)(o->x >> 8); o->ay = (int16_t)(o->y >> 8);
        o->state = 0;                          /* remake : 0 = entrée (état 2 dans MAIN.EXE) */
        o->speed = 16; o->steps = 0;
        if (in_map(o->ax, o->ay)) W->map[o->ay][o->ax].bld = (int16_t)i;
        break;
    }
    case 10: {                                 /* boutique (0x21681 classe 10, 0x68616) */
        o->cls = CL_SHOP; o->model = (int16_t)(u16(q, 0x16) / 0x6B);   /* n° × 107 (0xD3C62) */
        const ShopModel *m = &R->shop[o->model];
        o->ax = (int16_t)(o->x >> 8); o->ay = (int16_t)(o->y >> 8);
        o->served = u16(q, 0x14); o->owed = s16(q, 0x38); o->built = s32(q, 0x3E); o->cost = s32(q, 0x5B);
        o->serv_frame = 0; o->prizes = u16(q, 0x94); o->state = 2; o->speed = 16; o->steps = 0;
        o->anim = (int16_t)m->icon;
        for (int k = 0; k < m->ntiles; k++) { int x = o->ax + m->tdx[k], y = o->ay + m->tdy[k]; if (in_map(x, y)) W->map[y][x].bld = (int16_t)i; }
        W->s_count[o->model]++;
        break;
    }
    case 18: {                                 /* pièce de voie : +0x0C forme, +0x16 type de voie, +0x44 forme dessinée, +0x79 hauteur,
                                                  +0x85 station, +5 & 4 pièce fixe de la station ; tête de looping : +0x90 animation,
                                                  +0x80 images, +0x7A voitures dedans ; pièces du looping : +0x61 tête ;
                                                  +0xBE / +0xBD hauteur + 1 et forme déjà payées */
        o->cls = CL_TRACK; o->type = (int16_t)u16(q, 0x16); o->link = (int16_t)u16(q, 0x85);
        o->shape2 = (int16_t)u8(q, 0x44); o->height = (int16_t)u8(q, 0x79); o->variant = (int16_t)(q[5] & 0xFC);
        o->lp_anim = (int16_t)u16(q, 0x90); o->lp_frames = (int16_t)u16(q, 0x80); o->lp_list = (int16_t)u16(q, 0x7A);
        o->lp_head = (int16_t)u16(q, 0x61); o->bx = (int16_t)u8(q, 0xBE); o->by = (int16_t)u8(q, 0xBD);
        o->speed = 16; o->steps = 0;
        break;
    }
    case 14: {                                 /* voiture (classe 0x0E, comme le bus) : +0x0E vitesse, +0x13 accélération, +0x16 station,
                                                  +0x45 voiture de tête, +0x61 suivante, +0x47 passager, +0x7A / +0x7C / +0x7E looping,
                                                  +0x98 chute, +0xC5 sens d'avant */
        o->cls = CL_CAR; o->speed = (int16_t)s16(q, 0x0E); o->resume = (int16_t)u8(q, 0x13); o->link = (int16_t)u16(q, 0x16);
        o->follower = (int16_t)u16(q, 0x45); o->next = (int16_t)u16(q, 0x61); o->head = (int16_t)u16(q, 0x47);
        o->lp_next = (int16_t)u16(q, 0x7A); o->lp_frame = (int16_t)s16(q, 0x7C); o->lp_head = (int16_t)u16(q, 0x7E);
        o->fall = (int16_t)s16(q, 0x98); o->kdir = (int16_t)u8(q, 0xC5); o->steps = 0;
        break;
    }
    case 24: {                                 /* toilettes, fontaine (0x40E92) : +0x16 n° de décor, +0x3C utilisations (0x26xxx :
                                                  visiteur en état 0x4E, K+0x84 + 1) ; +0x14 n'est pas un compteur */
        o->cls = CL_TOILET; o->model = (int16_t)u16(q, 0x16); o->served = u16(q, 0x3C);
        o->ax = (int16_t)(o->x >> 8); o->ay = (int16_t)(o->y >> 8); o->speed = 16; o->steps = 0;
        if (in_map(o->ax, o->ay)) W->map[o->ay][o->ax].bld = (int16_t)i;
        break;
    }
    case 20: {                                 /* objets 0x14 : portail (abords), barrière de réparation (état 2), panneau (8) */
        if (is_gate_frame(s, o->frame) && (o->y >> 8) >= 56) { o->cls = CL_GATE; o->ax = (int16_t)(o->x >> 8); o->ay = (int16_t)(o->y >> 8); }
        else if (o->state == 2) { o->cls = CL_BARRIER; }
        else { o->cls = CL_FX; if (log) fprintf(log, "    objet %d : 0x14 état %d importé comme effet\n", i, o->state); }
        o->speed = 16; o->steps = 0;
        break;
    }
    }
}

static void import_staff(Sim *s, const DosSave *ds, int i, FILE *log)
{
    const uint8_t *q = dobj(ds, i);
    Obj *o = &W->o[i];
    memset(o, 0, sizeof *o);
    common(o, q);
    o->cls = CL_STAFF; o->type = (int16_t)u8(q, 0x59);
    o->timer = o->steps;                       /* +0x14 sert de compte (repos du mécanicien, période du garde) */
    o->since = s32(q, 0x20); o->salary = (int16_t)s16(q, 0x9A); o->built = s32(q, 0x3E);
    o->count_a = (int16_t)u16(q, 0x34); o->count_b = (int16_t)u8(q, 0x5A);
    o->gx = (int16_t)u8(q, 0x56); o->gy = (int16_t)u8(q, 0x57); o->bdir = (int16_t)u8(q, 0x58);
    o->saved_anim = (int16_t)anim_by_first(s, u16(q, 0x5F));
    o->post_x = (int16_t)(o->x >> 8); o->post_y = (int16_t)(o->y >> 8);
    {   /* +0x4D = n° de case : retour après une grève (negot.c), case de retour du garde, case visée par l'artiste */
        int t4 = u16(q, 0x4D), sc = o->type < s->r->nstaff ? s->r->staff[o->type].cat : 0;
        if (t4) {
            o->post_x = (int16_t)(t4 % 64); o->post_y = (int16_t)(t4 / 64);
            if (sc == SC_ARTIST || sc == SC_GUARD) { o->bx = o->post_x; o->by = o->post_y; }
        }
    }
    for (int k = 0; k < 8; k++) o->route[k] = (int16_t)s16(q, 0x9C + 2 * k);
    o->rt_i = (int16_t)u8(q, 0xAC); o->rt_j = (int16_t)u8(q, 0xAD); o->rt_x = (int16_t)u8(q, 0xAE); o->rt_y = (int16_t)u8(q, 0xAF);
    o->rt_shown = (int16_t)u8(q, 0xB0); o->rt_pick = (q[5] & 4) != 0;
    o->mow_x = (int16_t)u8(q, 0x64); o->mow_y = (int16_t)u8(q, 0x65); o->mow_d = (int16_t)u8(q, 0x61);
    int link = u16(q, 0x16);
    int cat = o->type < s->r->nstaff ? s->r->staff[o->type].cat : 0;
    if (cat == SC_MECHANIC) {
        /* +0x16 = guichet visé, +0x20 = point du tour, +0x58 = état d'ouverture gardé, +5 & 2 = en route (staff.c) */
        o->link = (int16_t)(link > 0 && link < DS_NOBJ && dobj(ds, link)[4] == 6 ? u16(dobj(ds, link), 0x16) : 0);
        o->rt_i = (int16_t)s32(q, 0x20); o->rt_j = (int16_t)u8(q, 0x58); o->rt_x = (q[5] & 2) != 0;
        o->since = 0;
    } else o->link = (int16_t)link;
    int cand[2] = { s->r->staff[o->type].walk + (o->dir & 3), s->r->staff[o->type].idle }, a = anim_of(s, o->frame, cand, 2);
    o->anim = (int16_t)(a > 0 ? a : cand[1]);
    W->st_count[o->type]++;
    if (cat == SC_GUARD) P->guards++;
    if (log && cat != SC_MECHANIC) fprintf(log, "    employé %d (type %d, état %d) : champs propres à sa catégorie approchés\n", i, o->type, o->state);
}

static void import_peep(Sim *s, const DosSave *ds, int i)
{
    const uint8_t *q = dobj(ds, i);
    Obj *o = &W->o[i];
    memset(o, 0, sizeof *o);
    common(o, q);
    o->cls = CL_PEEP;
    o->link = (int16_t)u16(q, 0x16); o->ridden = (uint32_t)s32(q, 0x18); o->follower = (int16_t)u16(q, 0x1E);
    o->since = s32(q, 0x20); o->qslot = (int16_t)s16(q, 0x28);
    o->next = (int16_t)u16(q, 0x47);           /* passagers (+0x47) ; dans le bus, chaîne refaite plus bas */
    o->qflag = (int16_t)u8(q, 0x4C);
    o->in_park = u8(q, 0x4F) != 0xFF;          /* +0x4F : n° du joueur une fois le portail passé, −1 avant et après (0x22E22, 0x28752) */
    o->food = (int16_t)s8(q, 0x50); o->drink = (int16_t)s8(q, 0x51); o->owned = (uint16_t)u16(q, 0x52);
    o->happy = (int16_t)s16(q, 0x54);
    o->gx = (int16_t)u8(q, 0x56); o->gy = (int16_t)u8(q, 0x57);
    o->bx = o->gx; o->by = o->gy; o->bdir = (int16_t)u8(q, 0x58);   /* 0x2641F : case et sens d'avant la boutique */
    o->spd_saved = (o->state == P_BOAT || o->state == P_KART) ? (int16_t)u8(q, 0x58) : o->speed;   /* +0x58 : vitesse à pied pendant un tour */
    o->type = (int16_t)u8(q, 0x59); o->variant = (int16_t)u8(q, 0x5A); o->born = s32(q, 0x5B);
    o->carry = (int16_t)u8(q, 0x63); o->money = u16(q, 0x6F); o->last = s32(q, 0x75);
    o->rides = (int16_t)u8(q, 0x81); o->stay = s16(q, 0x82); o->mood = (int16_t)u8(q, 0x84);
    o->pause_cd = (int16_t)u8(q, 0x8B); o->timer = o->pause_cd; o->carry_anim = (int16_t)u16(q, 0x8C);
    o->decor_t = (int16_t)s16(q, 0x96); o->calls = (int16_t)u16(q, 0xB3);
    o->bubble = (int16_t)u16(q, 0xB7); o->bubble_timer = (int16_t)u8(q, 0xB9);   /* bulle (n° MSTA) et durée (0x22E22) */
    o->bubble_frame = (int16_t)(o->bubble > 0 ? anim_first(s->anim, o->bubble) : 0);
    o->resume = (int16_t)u8(q, 0xBC); o->kdir = (int16_t)u8(q, 0xC5); o->nausea = (int16_t)u8(q, 0xC6); o->drop = (int16_t)u8(q, 0xC7);
    o->cash = (q[5] & 1) != 0; o->nobub = (q[5] & 2) != 0; o->fount = (q[5] & 8) != 0;
    o->seen = (q[5] & 0x40) != 0; o->umbrella = (q[5] & 0x80) != 0;
    o->last_bubble = 18;
    if (o->state == P_GATE || o->state == P_EXIT || o->resume == P_GATE || o->resume == P_EXIT) o->sub = (uint8_t)s32(q, 0x20);   /* aussi en pause (+0xBC = état repris) */
    if (o->state >= P_FLY && o->state <= P_FLY3) {   /* vol d'un éjecté (0x65A20) */
        o->fly_z = (int16_t)s16(q, 0x5F); o->fly_vz = (int16_t)s8(q, 0x65); o->fly_g = (int16_t)s16(q, 0x34);
        o->fly_b = (int16_t)u8(q, 0xC4); o->fly_s1 = (int16_t)u8(q, 0xB1); o->fly_s2 = (int16_t)u8(q, 0xB2); o->fly_hold = (int16_t)u8(q, 0x64);
    }
    int t = o->type & 7, cand[24], n = 0;
    for (int d = 0; d < 4; d++) cand[n++] = s->r->peep_anim[t][0] + d;
    for (int k = 1; k < 18; k++) cand[n++] = s->r->peep_anim[t][k];
    int a = anim_of(s, o->frame, cand, n);
    o->anim = (int16_t)(a > 0 ? a : s->r->peep_anim[t][0] + (o->dir & 3));
}

static void import_bus(Sim *s, const DosSave *ds, int i)
{
    const uint8_t *q = dobj(ds, i);
    Obj *o = &W->o[i];
    memset(o, 0, sizeof *o);
    common(o, q);
    o->cls = CL_BUS; o->speed = 16;                /* B+0x5CF (vitesse du bus) : 16 dans le remake */
    o->follower = (int16_t)u16(q, 0x45);           /* partants (chaînés par +0x45) */
    o->next = (int16_t)u16(q, 0x47);               /* arrivants (chaînés par +0x47) */
    int t = u16(q, 0x49); o->gx = (int16_t)(t % 64); o->gy = (int16_t)(t / 64);
    o->bdir = (int16_t)u8(q, 0x58); o->flags = q[5] & 1; o->timer = o->steps;
    W->bus = (int16_t)i;
}

int dos_import(Sim *s, const DosSave *ds, int stage, FILE *log)
{
    const uint8_t *B = dB(ds);
    world_new(s, -1, u8(ds->d + DS_NAMES, 0x65), u8(ds->d + DS_NAMES, 0x61));
    if (stage >= 1) import_globals(s, ds, log);
    if (stage >= 2) import_map(s, ds, log);
    if (stage < 3) return 0;
    /* objets : mêmes numéros que MAIN.EXE (0 = aucun) ; ceux du remake (portail, bus) sont remplacés */
    for (int i = 1; i < MAX_OBJ; i++) memset(&W->o[i], 0, sizeof W->o[i]);
    for (int k = 0; k < MAX_RIDE_MODELS; k++) W->r_count[k] = 0;
    for (int k = 0; k < MAX_SHOP_MODELS; k++) W->s_count[k] = 0;
    for (int k = 0; k < MAX_STAFF_TYPES; k++) W->st_count[k] = 0;
    P->guards = 0;
    W->bus = 0;
    int n = 0;
    for (int i = 1; i < DS_NOBJ; i++) {
        int cls = dobj(ds, i)[4];
        if (cls == 4 || cls == 6 || cls == 10 || cls == 24 || cls == 20 || cls == 18) { import_building(s, ds, i, log); n++; }
        else if (cls == 8) { import_staff(s, ds, i, log); n++; }
        else if (cls == 14 && i == u16(B, 0x2BE)) { if (stage >= 4) { import_bus(s, ds, i); n++; } }   /* n° du bus : B+0x2BE */
        else if (cls == 14) { import_building(s, ds, i, log); n++; }
        else if (cls == 2 && stage >= 4) { import_peep(s, ds, i); n++; }
        else if (cls == 28 && log && u16(dobj(ds, u16(dobj(ds, i), 0x16)), 0x49) != i) fprintf(log, "    objet %d : 0x1C (dessin de la station %d, sans équivalent dans le remake) ignoré\n", i, u16(dobj(ds, i), 0x16));
        else if (cls && cls != 2 && log) fprintf(log, "    objet %d : classe %d non importée\n", i, cls);
    }
    for (int r = 1; r < DS_NOBJ; r++) {            /* entrée-station (objet 0x1C, rivière, karts…) quand c'est le +0x49 de la station */
        if (W->o[r].cls != CL_RIDE) continue;
        int d = W->o[r].door;
        if (d > 0 && d < DS_NOBJ && dobj(ds, d)[4] == 28) {
            const uint8_t *q = dobj(ds, d);
            Obj *o = &W->o[d];
            memset(o, 0, sizeof *o); common(o, q);
            o->cls = CL_DOOR; o->link = (int16_t)r; o->ax = (int16_t)(o->x >> 8); o->ay = (int16_t)(o->y >> 8);
            o->state = 0; o->speed = 16; o->steps = 0; n++;
        }
    }
    for (int i = 1; i < MAX_OBJ; i++)              /* l'entrée d'une station est sur une case de son emprise : elle passe devant */
        if (W->o[i].cls == CL_DOOR && in_map(W->o[i].ax, W->o[i].ay)) W->map[W->o[i].ay][W->o[i].ax].bld = (int16_t)i;
    /* réservations des mécaniciens : +0x4D du guichet → R->flags */
    for (int i = 1; i < DS_NOBJ; i++)
        if (dobj(ds, i)[4] == 6) { int r = u16(dobj(ds, i), 0x16), m = u16(dobj(ds, i), 0x4D); if (r > 0 && r < MAX_OBJ && W->o[r].cls == CL_RIDE) W->o[r].flags = (int16_t)m; }
    if (W->bus) {                                  /* chaînes du bus : arrivants par +0x47, partants par +0x45 (0x283A6, 0x22BA6) */
        for (int k = u16(dobj(ds, W->bus), 0x47), g = 0; k > 0 && k < DS_NOBJ && g < DS_NOBJ; k = u16(dobj(ds, k), 0x47), g++) W->o[k].next = (int16_t)u16(dobj(ds, k), 0x47);
        for (int k = u16(dobj(ds, W->bus), 0x45), g = 0; k > 0 && k < DS_NOBJ && g < DS_NOBJ; k = u16(dobj(ds, k), 0x45), g++) W->o[k].next = (int16_t)u16(dobj(ds, k), 0x45);
    }
    if (!W->bus) {                                 /* pas de bus dans la sauvegarde : celui du remake, absent */
        W->bus = (int16_t)obj_new(s, CL_BUS); W->o[W->bus].state = BUS_ABSENT;
    }
    /* listes d'objets par case : dans l'ordre d'origine (lien de la case puis +2, 0x185C1) ; obj_place ajoute en tête,
       on les pose donc à rebours ;
       les passagers (attraction, bus) n'y sont pas dans le remake */
    for (int y = 0; y < MAP_H; y++)
        for (int x = 0; x < MAP_W; x++)
        {
            int16_t chain[DS_NOBJ]; int nc = 0;
            for (int k = s16(ds->d + DS_MAP + (y * 64 + x) * 4, 0), g = 0; k > 0 && k < DS_NOBJ && g < DS_NOBJ; k = s16(dobj(ds, k), 2), g++) chain[nc++] = (int16_t)k;
            while (nc--) {
                int k = chain[nc];
                Obj *o = &W->o[k];
                if (o->cls == CL_FREE || o->cls == CL_RIDE || o->cls == CL_SHOP || o->cls == CL_DOOR || o->cls == CL_TOILET) continue;
                if (o->cls == CL_PEEP && o->state == P_BUS) continue;
                if ((o->x >> 8) == x && (o->y >> 8) == y) obj_place(s, k);
            }
        }
    for (int k = 1; k < MAX_OBJ; k++) {            /* reste (objet hors des listes) */
        Obj *o = &W->o[k];
        if (o->tile >= 0 || o->cls == CL_FREE || o->cls == CL_RIDE || o->cls == CL_SHOP || o->cls == CL_DOOR || o->cls == CL_TOILET) continue;
        if (o->cls == CL_PEEP && o->state == P_BUS) continue;
        if (o->cls == CL_BUS && o->state == BUS_ABSENT) continue;
        obj_place(s, k);
    }
    if (log) fprintf(log, "  objets : %d importés (numéros d'origine)\n", n);
    return n;
}

/* --------------------------------------------------------------------- relevés */
void dos_stats_save(const DosSave *ds, DosStats *st)
{
    memset(st, 0, sizeof *st);
    const uint8_t *d = ds->d, *K = dK(ds), *B = dB(ds), *J = dJ(ds);
    st->clock = s32(d, DS_CLOCK); st->ticks = s32(d, DS_TICKS);
    st->money = s32(J, 0x0A); st->loan = s32(J, 0x12); st->k_happy = s32(K, 0xAE); st->present = s16(K, 0x1F);
    st->year_visitors = u16(K, 0x33); st->happy_out = s32(K, 0x43); st->leavers = s32(B, 0x6BC); st->rides_out = s32(B, 0x6B8);
    st->last_bus = u8(K, 0x47); st->penalty = s16(B, 0x6C0); st->rep = s8(K, 0x21); st->k_decor = s32(K, 0x37);
    for (int k = 0; k < u8(B, 0x46) && k < LEDGER_LINES; k++) { int c = B[0x47 + 7 * k]; if (c < 32) st->led[c] += s32(B, 0x47 + 7 * k + 3); }
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) st->dirt_tiles += (d[DS_MAP + (y * 64 + x) * 4 + 3] & TF_DIRT) != 0;
    for (int i = 1; i < DS_NOBJ; i++) {
        const uint8_t *q = dobj(ds, i);
        switch (q[4]) {
        case 2:
            st->peeps++; st->pst[q[0x0C] < 96 ? q[0x0C] : 95]++;
            st->peep_happy += s16(q, 0x54); st->peep_money += u16(q, 0x6F); st->peep_food += s8(q, 0x50);
            st->peep_drink += s8(q, 0x51); st->peep_stay += s16(q, 0x82); st->peep_calls += u16(q, 0xB3); st->flung += s16(q, 0x54) <= -900;
            break;
        case 4:
            if (st->nride < 32) { st->ride_obj[st->nride] = i; st->ride_carried[st->nride] = u16(q, 0x3C); st->ride_wear[st->nride] = u16(q, 0x2E); st->ride_nrides[st->nride] = u16(q, 0x3A); st->nride++; }
            st->rides++; st->carried += u16(q, 0x3C); st->wear += u16(q, 0x2E); break;
        case 10:
            if (st->nshop < 32) st->shop_served[st->nshop++] = u16(q, 0x14);
            st->shops++; st->served += u16(q, 0x14); break;
        case 8: st->staff++; break;
        case 14: if (i == u16(B, 0x2BE)) { st->bus_x = u16(q, 6); st->bus_state = q[0x0C]; } break;
        }
    }
    for (int k = 0; k < NSTOCK; k++) st->stock[k] = u16(d + DS_STOCK + 14 * k, 4);
}

void dos_stats_world(Sim *s, DosStats *st)
{
    memset(st, 0, sizeof *st);
    st->clock = W->clock; st->ticks = W->ticks; st->money = P->money; st->loan = P->loan;
    st->k_happy = rivals_player_k32(s, 0xAE); st->present = P->present; st->year_visitors = P->year_visitors;
    st->happy_out = P->happy_out; st->leavers = P->leavers; st->rides_out = P->leaver_rides;
    st->last_bus = P->last_bus & 0xFF; st->penalty = P->penalty; st->rep = P->rep; st->k_decor = rivals_player_k32(s, 0x37);
    for (int k = 0; k < P->nledger; k++) if (P->ledger[k].cat < 32) st->led[P->ledger[k].cat] += P->ledger[k].amount;
    if (W->bus > 0) { st->bus_x = W->o[W->bus].x & 0xFFFF; st->bus_state = W->o[W->bus].state; }
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) st->dirt_tiles += (W->map[y][x].flags & TF_DIRT) != 0;
    for (int i = 1; i < MAX_OBJ; i++) {
        const Obj *o = &W->o[i];
        switch (o->cls) {
        case CL_PEEP:
            st->peeps++; st->pst[o->state < 96 ? o->state : 95]++;
            st->peep_happy += o->happy; st->peep_money += o->money; st->peep_food += o->food; st->peep_drink += o->drink; st->peep_stay += o->stay; st->peep_calls += o->calls & 0xFFFF; st->flung += o->happy <= -900;
            break;
        case CL_RIDE:
            if (st->nride < 32) { st->ride_obj[st->nride] = i; st->ride_carried[st->nride] = o->carried & 0xFFFF; st->ride_wear[st->nride] = o->wear & 0xFFFF; st->ride_nrides[st->nride] = o->nrides & 0xFFFF; st->nride++; }
            st->rides++; st->carried += o->carried & 0xFFFF; st->wear += o->wear & 0xFFFF; break;
        case CL_SHOP:
            if (st->nshop < 32) st->shop_served[st->nshop++] = o->served & 0xFFFF;
            st->shops++; st->served += o->served & 0xFFFF; break;
        case CL_STAFF: st->staff++; break;
        }
    }
    for (int k = 0; k < NSTOCK; k++) st->stock[k] = P->stock[k].qty;
}
