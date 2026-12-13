/* Lecture des tables de règles dans MAIN.EXE (copie du joueur ; rien d'EA n'est recopié ici). */
#include "sim.h"
#include <string.h>

#define U8(a)  exe_u8(exe, (uint32_t)(a))
#define U16(a) exe_u16(exe, (uint32_t)(a))
#define I16(a) ((int16_t)exe_u16(exe, (uint32_t)(a)))
#define U32(a) exe_u32(exe, (uint32_t)(a))
#define I8(a)  ((int8_t)exe_u8(exe, (uint32_t)(a)))

/* décalage d'indice de carte (64 de large) -> (dx, dy) */
static void split_off(int off, int8_t *dx, int8_t *dy)
{
    int y = (off + 32) >= 0 ? (off + 32) / 64 : -((-(off + 32) + 63) / 64);
    *dy = (int8_t)y; *dx = (int8_t)(off - y * 64);
}

int rules_load(Rules *r, const ExeObject *exe)
{
    memset(r, 0, sizeof *r);
    for (uint32_t a = 0; a < 0x10000; a++) r->tab[a] = U8(0xB0000 + a);   /* tables lues à l'exécution, jamais copiées dans le projet */
    for (int t = 0; t < 256; t++) {
        r->props[t] = U16(0xB44D9 + 4 * t);
        r->shape[t] = U8(0xB44D9 + 4 * t + 3);
        r->path_type[t] = U8(0xB4D5A + t);
    }
    for (int i = 0; i < 64; i++) { r->exits[i] = U8(0xB4990 + i); r->forced[i] = I8(0xB533A + i); }
    for (int i = 0; i < 16; i++) r->queue_shape[i] = U8(0xB8BEF + i);
    for (int i = 0; i < 5; i++) r->border[i] = U8(0xB7E12 + i);
    for (int i = 0; i < 18; i++) r->qexits[i] = U8(0xB49C1 + i);
    for (int i = 0; i < 32; i++) r->qx[i] = U8(0xB49D3 + i);
    for (int i = 0; i < 16; i++) r->qdir[i] = U8(0xB4B14 + i);
    for (int i = 0; i < 11; i++) { r->tr_launch[i] = I8(0xB493A + i); r->tr_turn[i] = U8(0xB4965 + i); }
    for (int i = 0; i < 8; i++) r->tr_speed[i] = U8(0xB49E5 + i);
    for (int i = 0; i < 16; i++) { r->tr_pick[i] = U8(0xB4970 + i); r->tr_shape[i] = U8(0xB8C01 + i); }
    for (int i = 0; i < 24; i++) { r->tr_open[i] = U8(0xB8BD8 + i); r->tr_conn[i] = U8(0xB8BB0 + i); }
    for (int i = 0; i < 4; i++) r->trk_base[i] = I16(0xB4397 + 10 * i);
    for (int i = 0; i < 16; i++) r->trk_shape[i] = U8(0xB8C11 + i);
    for (int i = 0; i < 24; i++) r->trk_exits[i] = U8(0xB7B21 + i);
    for (int i = 0; i < 48; i++) r->trk_in[i] = U8(0xB7AEA + i);
    for (int t = 1; t < 4; t++) {
        uint32_t p = U32(0xB4397 + 10 * t + 2);
        if (p < exe->base) p += exe->base;          /* pointeur non relogé (relocation LE vers l'objet de données) */
        for (int k = 0; k < 24; k++) for (int b = 0; b < 25; b++) r->trk_rec[t][k][b] = U8(p + 25 * k + b);
    }
    for (int i = 0; i < 256; i++) r->loop_grav[i] = I16(0xB4E90 + 2 * i);
    for (int i = 0; i < 15; i++) { r->trk_cost[i] = I16(0xB5302 + 2 * i); r->trk_fun[i] = I16(0xB531E + 2 * i); }
    for (int i = 0; i < 4; i++) { r->pause_var[i] = I16(0xB4B3C + 2 * i); r->kspin[i] = (int16_t)(uint8_t)I16(0xB48F4 + 2 * i); }
    for (int i = 0; i < 9; i++) r->own_anim[i] = U16(0xB53A2 + 2 * i);
    for (r->nadv = 0; r->nadv < 48 && U16(0xBA144 + 12 * r->nadv); r->nadv++) {   /* 12 octets : n°, ?, A, B, compteur, date */
        r->adv_rule[r->nadv] = (int16_t)U16(0xBA144 + 12 * r->nadv);
        r->adv_wait[r->nadv] = (int16_t)U16(0xBA144 + 12 * r->nadv + 3);
        r->adv_hold[r->nadv] = (int16_t)U16(0xBA144 + 12 * r->nadv + 5);
    }   /* bits 0..8 seulement (au-delà : autres données) */
    for (int i = 0; i < 4; i++) r->car_dir[i] = I8(0xB8FCC + i);
    for (int i = 0; i < 16; i++) { r->fence_shape[i] = U8(0xB8BA0 + i); r->fence_mask[i] = U8(0xB4980 + i);
                                   r->lake_sh[0][i] = U8(0xB8F9E + i); r->lake_sh[1][i] = U8(0xB8FAE + i); }
    for (int k = 0; k < 9; k++) {
        int o3[3]; for (int j = 0; j < 3; j++) o3[j] = I16(0xB8F44 + 10 * k + 2 * j);
        int8_t *dst[3][2] = { { &r->lake[k].dx, &r->lake[k].dy }, { &r->lake[k].ax, &r->lake[k].ay }, { &r->lake[k].bx, &r->lake[k].by } };
        for (int j = 0; j < 3; j++) { int dy = (o3[j] + 64 * 4 + 32) / 64 - 4; *dst[j][1] = (int8_t)dy; *dst[j][0] = (int8_t)(o3[j] - dy * 64); }
        r->lake[k].ma = U8(0xB8F44 + 10 * k + 6); r->lake[k].mb = U8(0xB8F44 + 10 * k + 7); r->lake[k].sel = U8(0xB8F44 + 10 * k + 8);
    }
    for (int k = 0; k < 6; k++) { int o = I16(0xB8FBE + 2 * k), dy = (o + 64 * 4 + 32) / 64 - 4; r->fount_dy[k] = (int8_t)dy; r->fount_dx[k] = (int8_t)(o - dy * 64); }
    for (int o = 0; o < 4; o++) {
        r->st_exit[o] = I16(0xB7A45 + 0x1D * o);
        for (int k = 0; k < 5; k++) { r->st_px[o][k] = (int8_t)I16(0xB7A47 + 0x1D * o + 4 * k); r->st_py[o][k] = (int8_t)I16(0xB7A49 + 0x1D * o + 4 * k); }
        r->st_door[o] = I16(0xB7AE2 + 2 * o); r->door_dir_anim[o] = I16(0xB7ADA + 2 * o);
    }
    for (int k = 0; k < 5; k++) { r->slope_ns[k] = I8(0xB8C25 + 2 * (k - 2)); r->slope_ew[k] = I8(0xB8C2F + 2 * (k - 2)); }
    for (int i = 0; i < 18; i++) { r->path_bridge[i] = U8(0xB8BC6 + i); r->queue_bridge[i] = U8(0xB8BEF + i); }
    for (int i = 0; i < 12; i++) r->days[i] = U8(0xB7E06 + i);
    for (int i = 0; i < 20; i++) { r->bus_cap[i] = U8(0xB78CC + i); r->bus_price[i] = (int32_t)U32(0xB787C + 4 * i); }
    for (int i = 0; i < 3; i++) r->start_money[i] = (int32_t)U32(0xB7F7C + 4 * i);
    for (int i = 0; i < 10; i++) r->depreciation[i] = I16(0xB52DA + 2 * i);
    for (int i = 0; i < 20; i++) { r->ware_cap[i] = I16(0xB7930 + 2 * i); r->ware_price[i] = (int32_t)U32(0xB78E0 + 4 * i); }
    for (int t = 0; t < 8; t++) for (int a = 0; a < 18; a++) r->peep_anim[t][a] = I16(0xB49F4 + t * 36 + a * 2);
    for (int t = 0; t < 5; t++) for (int a = 0; a < 5; a++) r->intruder_anim[t][a] = I16(0xB537A + t * 10 + a * 2);
    for (int t = 0; t < 4; t++) for (int a = 0; a < 8; a++) r->show[t][a] = I16(0xB8C60 + t * 16 + a * 2);

    /* modèles d'attraction : 200 octets à 0xB16F8, fin quand +0x22 = 0 */
    for (int i = 0; i < MAX_RIDE_MODELS; i++) {
        uint32_t a = 0xB16F8 + (uint32_t)i * 200;
        if (!U16(a + 0x22)) break;
        RideModel *m = &r->ride[r->nride++];
        m->lang = U16(a + 0x22); m->cost = (int)U32(a + 0xA2); m->seats = U16(a + 0xA6);
        m->rel = U8(a + 0xA8); m->excite = U8(a + 0xA9); m->research = U16(a + 0xAA); m->dur = U16(a + 0xAC);
        m->desc = U8(a + 0xC4); m->mode = U16(a + 0xB0); m->naus = U8(a + 0xB3); m->track = U8(a + 0xB4); m->delay = U16(a + 0xB8);
        m->music = U8(a + 0xB7); m->piece_cost = I16(a + 0xBA); m->door_kind = U16(a + 0x2E); m->loop_frames = U8(a + 0xB2);
        m->stage_anim = U16(a + 0xBC); m->show_no = U8(a + 0xBE);
        m->bit = U8(a + 0xC1); m->destroy = U8(a + 0xC4); m->avail = U8(a + 0xC5) & 1;
        m->an_idle = U16(a + 0x24); m->an_run = U16(a + 0x26); m->an_stop = U16(a + 0x28); m->icon = U16(a + 0xBF);
        m->obj_off = I16(a + 0x2A); m->subx = U8(a + 0x2C); m->suby = U8(a + 0x2D); m->ent_off = I16(a + 0x30); m->exit_off = I16(a + 0x32);
        for (int k = 0; k < 22; k++) {           /* 0x2EBB7 : les 22 emplacements dont le type (+0x60) n'est pas nul ; le simulateur
                                                    de vol (3 × 3) a des emplacements vides (3 et 7) au milieu de sa liste */
            uint16_t t = U16(a + 0x60 + 2 * k);
            if (!t) continue;
            int n = m->ntiles++;
            m->toff[n] = I16(a + 0x34 + 2 * k); m->ttype[n] = t; m->side[n] = U8(a + 0x8C + k);
            split_off(m->toff[n], &m->tdx[n], &m->tdy[n]);
        }
    }
    /* pensées : tables lues par 0x36BFC / 0x398DF (fin quand la bulle vaut 0) */
    for (int k = 0; k < 2; k++) {
        uint32_t a = k ? 0xB79AD : 0xB7958;
        r->nthought[k] = 0;
        for (; U16(a) && r->nthought[k] < 32; a += 5) {
            int n = r->nthought[k]++;
            r->thought[k][n].anim = (int16_t)U16(a); r->thought[k][n].text = U8(a + 2); r->thought[k][n].cat = U8(a + 4);
        }
    }
    /* modèles de boutique : 107 octets à 0xB2FF8 */
    for (int i = 0; i < MAX_SHOP_MODELS; i++) {
        uint32_t a = 0xB2FF8 + (uint32_t)i * 0x6B;
        if (!U16(a + 0x22)) break;
        ShopModel *m = &r->shop[r->nshop++];
        m->lang = U16(a + 0x22); m->cat = U8(a + 0x24); m->gives = U8(a + 0x25); m->icon = U16(a + 0x26);
        m->serv = U16(a + 0x28); m->ntiles = U8(a + 0x2A);
        if (m->ntiles > 9) m->ntiles = 9;
        for (int k = 0; k < m->ntiles; k++) { m->toff[k] = I16(a + 0x37 + 2 * k); split_off(m->toff[k], &m->tdx[k], &m->tdy[k]); }
        m->cost = (int)U32(a + 0x49); m->value = U16(a + 0x4D); m->price = U16(a + 0x4F);
        m->qfood = I8(a + 0x56); m->qdrink = I8(a + 0x57); m->mask = U16(a + 0x58); m->carry_anim = U16(a + 0x5A);
        m->litter = U8(a + 0x5C); m->chance = U8(a + 0x5D); m->seas_type = U8(a + 0x5E); m->seas = U8(a + 0x5F);
        m->win = U16(a + 0x60); m->lose = U16(a + 0x62); m->research = U16(a + 0x64); m->avail = U8(a + 0x66) & 1;
        m->stock = I8(a + 0x67); m->appeal = U8(a + 0x69); m->desc = U8(a + 0x6A); m->goods = U16(a + 0x53);
    }
    /* personnel : 54 octets à 0xB3C18 */
    for (int i = 0; i < MAX_STAFF_TYPES; i++) {
        uint32_t a = 0xB3C18 + (uint32_t)i * 54;
        if (!U16(a + 0x22)) break;
        StaffType *t = &r->staff[r->nstaff++];
        t->lang = U16(a + 0x22); t->salary = U16(a + 0x24); t->walk = U16(a + 0x26); t->idle = U16(a + 0x28);
        t->act = U16(a + 0x2A); t->init = U16(a + 0x2C); t->cat = U16(a + 0x32); t->desc = U8(a + 0x32); t->hurt = U16(a + 0x34);
    }
    /* décors et équipements : 56 octets à 0xB377E */
    for (int i = 0; i < MAX_DECOR; i++) {
        uint32_t a = 0xB377E + (uint32_t)i * 56;
        if (!U16(a + 0x22)) break;
        DecorModel *d = &r->decor[r->ndecor++];
        d->lang = U16(a + 0x22); d->anim = U16(a + 0x24); d->id = I16(a + 0x26); d->cost = U16(a + 0x28);
        d->tool = U16(a + 0x2A); d->research = U16(a + 0x2C); d->kind = U16(a + 0x2E); d->under = U8(a + 0x30);
        d->dur = U8(a + 0x31); d->qmax = U8(a + 0x32); d->places = U8(a + 0x33); d->avail = U8(a + 0x35) & 1; d->desc = U8(a + 0x36);
    }
    /* stocks : 7 x 14 octets à 0xB43C5 (copiés en 0xD3C00) */
    for (int i = 0; i < NSTOCK; i++) {
        uint32_t a = 0xB43C5 + (uint32_t)i * 14;
        r->stock_lang[i] = I16(a); r->stock_cost[i] = I16(a + 2); r->stock_init[i] = I16(a + 4);
    }
    /* pays : 28 octets à 0xB7B38 */
    for (int i = 0; i < 32; i++) {
        uint32_t a = 0xB7B38 + (uint32_t)i * 28;
        if (!U8(a)) break;
        Country *c = &r->country[r->ncountry++];
        c->name = U8(a); c->land = U16(a + 1);
        for (int k = 0; k < 3; k++) c->pop[k] = U16(a + 3 + 2 * k);
        c->inflation = U16(a + 9); c->interest = U16(a + 0xB); c->econ = U8(a + 0xD); c->taxfree = U8(a + 0xE);
        c->tax = U16(a + 0xF);
        c->climate = U8(a + 0x11); c->terrain = U8(a + 0x12); c->special = U8(a + 0x13); c->mx = U16(a + 0x14); c->my = U16(a + 0x16); c->cw = U8(a + 0x18); c->ch = U8(a + 0x19); c->diff = U8(a + 0x1B);
    }
    for (int t = 0; t < 8; t++) for (int k = 0; k < 47; k++) r->rider_spr[t][k] = U16(0xB9A78 + t * 0x5E + k * 2);
    for (int k = 0; k < 9; k++) for (int j = 0; j < 3; j++) r->maze_fx[k][j] = (int16_t)U16(0xB4E5A + 6 * k + 2 * j);
    for (int t = 0; t < 8; t++) r->maze_walk[t] = (int16_t)U16(0xB4A0E + 0x24 * t);
    for (int k = 0; k < 16; k++) { r->mec_idle[k] = (int16_t)U16(0xB8CA0 + 2 * k); if (!r->mec_idle[k]) break; }
    for (int k = 0; k < 2; k++) for (int j = 0; j < 3; j++) r->bus_anim[k][j] = I16(0xB7870 + k * 6 + j * 2);
    /* 0xB4CCA : (décalage depuis 0x1000 + x de l'entrée, animation d'objet, type de case), fin = −99 */
    for (r->nent = 0; r->nent < 32 && I16(0xB4CCE + 6 * r->nent) != -99; r->nent++) {
        r->ent_off[r->nent] = I16(0xB4CCA + 6 * r->nent);
        r->ent_obj[r->nent] = I16(0xB4CCC + 6 * r->nent);
        r->ent_tile[r->nent] = I16(0xB4CCE + 6 * r->nent);
    }
    return r->nride > 0 && r->nshop > 0 && r->nstaff > 0 ? 0 : -1;
}

/* Abords du parc d'origine : la sauvegarde SAVE/DEMO.GY contient une carte de 64 x 64 cases de
   4 octets (lien i16, type, drapeaux). On la repère par ses trois rangées de route (types 238-242,
   y 61 à 63 : le bus est créé en (63, 61), 0x6128F) et on n'en garde que le mur et ses abords. */
#include <stdio.h>
#include <stdlib.h>
/* 0x6A658 : au démarrage, les rangées 1 à 7 de 0xB9A78 (et 0xB9D68, 0xB9A58) reçoivent + 6 × début
   de la banque de sprites du type de visiteur ; début = MSPR-0.INF[idx[type]] (u32), idx = 8 × u16
   lus dans le code en 0x6A648 (0, 0, 1, 2, 19, 20, 21, 22). Sans ça, les passagers des types 1 à 7
   prennent les sprites du type 0 (boîtes rouges, mauvais personnages). */
void rules_relocate_riders(Rules *r, const char *exepath, const char *datadir)
{
    ExeObject c;
    if (exe_load_part(&c, exepath, 0x6A648, 0x5BF00, 0x6A700)) return;
    /* 0x5C04F : scripts des films, entrées de 7 octets (n° d'image, ordre, argument) : 0x5BF14 partie gagnée,
       0x5BF37 attraction (morceau), 0x5BF45 (n° 6), 0x5BF99 (n° 8), 0x5BFDF (n° 9 et 16) */
    static const uint32_t MVS[5] = { 0x5BF14, 0x5BF37, 0x5BF45, 0x5BF99, 0x5BFDF };
    for (int k = 0; k < 5; k++)
        for (int e = 0; e < 16; e++) {
            uint32_t a = MVS[k] + 7 * (uint32_t)e;
            r->mv_frame[k][e] = (int16_t)exe_u16(&c, a); r->mv_op[k][e] = exe_u8(&c, a + 2); r->mv_arg[k][e] = exe_u16(&c, a + 3);
            if (r->mv_frame[k][e] == -1) break;
        }
    char p[256];
    snprintf(p, sizeof p, "%s/MSPR-0.INF", datadir);
    FILE *f = fopen(p, "rb");
    if (!f) { exe_free(&c); return; }
    uint8_t inf[4 * 64]; size_t n = fread(inf, 1, sizeof inf, f); fclose(f);
    for (int t = 1; t < 8; t++) {
        unsigned idx = exe_u16(&c, 0x6A648 + 2 * t);
        if ((idx + 1) * 4 > n) continue;
        int base = (int16_t)(inf[idx * 4] | inf[idx * 4 + 1] << 8);
        for (int k = 0; k < 47; k++) r->rider_spr[t][k] = (uint16_t)(r->rider_spr[t][k] + base * 6);
    }
    exe_free(&c);
}

void rules_load_template(Rules *r, const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *d = malloc((size_t)n);
    if (!d || fread(d, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(d); return; }
    fclose(f);
    for (long s = 0; s + 256 * 3 < n; s++) {
        int ok = 1;
        for (int row = 0; row < 3 && ok; row++)
            for (int k = 0; k < 64 && ok; k++) { int t = d[s + row * 256 + 4 * k]; ok = t >= 238 && t <= 242; }
        if (!ok) continue;
        long base = s - 2 - 256L * 61;
        if (base < 0 || base + 16384 > n) break;
        for (int y = 0; y < MAP_H; y++)
            for (int x = 0; x < MAP_W; x++) {
                r->tmpl_type[y][x] = d[base + (y * 64 + x) * 4 + 2];
                r->tmpl_flags[y][x] = d[base + (y * 64 + x) * 4 + 3];
            }
        r->have_tmpl = 1;
        /* tableau des objets (fiches de 200 octets) : 13 984 octets après le début de la carte */
        for (long o = base + 13984; o + 200 <= n && r->ngate < 8; o += 200) {
            const uint8_t *q = d + o;
            if (q[4] != 0x14 || q[9] < 56 || q[9] > 60 || !(q[10] | q[11] << 8)) continue;
            r->gate[r->ngate].x = q[7]; r->gate[r->ngate].y = q[9];
            r->gate[r->ngate].subx = q[6]; r->gate[r->ngate].suby = q[8];
            r->gate[r->ngate].frame = (int16_t)(q[10] | q[11] << 8); r->gate[r->ngate].state = q[12];
            r->ngate++;
            if (o > base + 13984 + 200 * 40) break;
        }
        break;
    }
    free(d);
}
