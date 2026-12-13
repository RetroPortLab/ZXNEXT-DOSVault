#include <stddef.h>
/* OpenTP - interface, outils de construction, rendu, sauvegarde.
   La simulation est dans world.c, peep.c, ride.c, build.c, staff.c, economy.c (règles de MAIN.EXE,
   voir re/NOTES.md et re/findings/). */
#include "game.h"
#include "music.h"
#include "movie.h"
#include "dosimport.h"
#include <stdio.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <ctype.h>

#define SAVE_MAGIC   0x4F54504Bu   /* "OTPK" */
#define SAVE_VERSION 43u   /* 43 : World.start_bal ; 39 : noms des modèles (World.mname) ; 40 : World.d_count ; 41 : World.ye_* ; 42 : inflation (World.s_cost…) ; les 38 à 41 se chargent encore */

int world_w = 320, world_h = (400 - 0x2C) / 2;
int world_zoom = 2;                     /* thème OpenTP : agrandissement de la vue (molette, 1 à 4) ; Legacy : toujours 2 */
#define ANY_ADDR     0xB16F8u      /* une adresse de l'objet de données de MAIN.EXE */

/* --------------------------------------------------------------- outils */

static int movie_start(Game *g, int kind, int idx, int ride);
static void tut_bubble(Game *g);
static void tut_marks(Game *g);
static int box_ask(Game *g, const char *title, const char *text);
static void bk_box(Game *g);
static int save_head(FILE *f);
/* a file of the folder that DATA is in (300 characters at p) */
static void up_path(char *p, const char *datadir, const char *name)
{
    const char *s = strrchr(datadir, '/');
    snprintf(p, 300, "%.*s/%s", s ? (int)(s - datadir) : 0, datadir, name);
}
static int intro_script(Game *g);
/* retour d'une action : en partie, le conseiller le dit (plus de bulle jaune) ; ailleurs (menu, carte du monde, écrans
   de démarrage : pas de conseiller) une bulle en bas de l'écran */
static void adv_push(Game *g, const char *text);
static void toast(Game *g, const char *msg)
{
    if (!msg[0]) return;
    if (g->screen == SCREEN_GAME) { adv_push(g, T(msg)); return; }
    snprintf(g->toast, sizeof g->toast, "%s", T(msg)); g->toast_timer = 150;
}

/* 0x1403B (touche O, code 0x18) : ouvre / ferme le parc (K+0x18) ; à l'ouverture, la musique en cours s'arrête (0x80990)
   et le morceau 0x13 (la fanfare d'ouverture) est joué (0x80A20), puis la foule (0x80568, voir ride_music). Le clic sur
   l'entrée (0x20FF5) n'ouvre que la foule, sans fanfare. Les boutons « Ouvrir le parc » du remake suivent la touche O. */
static void park_toggle_key(Game *g)
{
    g->w.park.open = !g->w.park.open;
    if (g->w.park.open && g->music) { music_stop(g->music); music_play(g->music, 0x13); g->music_state = 0; }
}

static void nice_name(char *dst, size_t n, const char *src)
{
    snprintf(dst, n, "%s", src && src[0] ? src : "?");
    for (char *p = dst + 1; *p; p++) if (*p >= 'A' && *p <= 'Z' && p[-1] != ' ' && p[-1] != '-' && p[-1] != '\'') *p += 32;
}

static const char *lang(Game *g, int i) { return lang_get(&g->lang, i); }
static void slot_path(const Game *g, int k, char *p, size_t n);
static int save_write(Game *g, const char *path);
static int load_from(Game *g, const char *path);
/* nom d'un modèle : celui que le joueur lui a donné (0x793B1) ou le texte LANG d'origine ; kind 0 attraction,
   1 boutique ou stand, 2 personnel, 3 décor */
static const char *mdl_name(Game *g, int kind, int m)
{
    if (kind < 0 || kind > 3 || m < 0) return "";
    if (m < 32 && g->w.mname[kind][m][0]) return g->w.mname[kind][m];
    const Rules *r = &g->rules;
    int l = kind == 0 ? (m < r->nride ? r->ride[m].lang : 0) : kind == 1 ? (m < r->nshop ? r->shop[m].lang : 0)
          : kind == 2 ? (m < r->nstaff ? r->staff[m].lang : 0) : (m < r->ndecor ? r->decor[m].lang : 0);
    return lang(g, l);
}
static const char *lang_nice(Game *g, int group, int k);

/* Texte des messages d'origine (majuscules du DOS) mis en phrases : minuscules, majuscule en début de phrase */
static void sentence_case(char *t)
{
    int start = 1, keep = 0;
    for (char *p = t; *p; p++) {
        unsigned char c = (unsigned char)*p;
        if (c == 1) { keep = !keep; continue; }        /* \x01…\x01 : nom propre, casse conservée */
        if (keep) { start = 0; continue; }
        if (c >= 'A' && c <= 'Z') { if (!start) *p = (char)(c + 32); start = 0; }
        else if (c >= 'a' && c <= 'z') start = 0;
        else if (c == '.' || c == '!' || c == '?') start = 1;
        else if (c >= '0' && c <= '9') start = 0;
    }
}

/* Historique du conseiller (et des annonces du jeu) */
static void adv_push(Game *g, const char *text)
{
    if (g->adv_hn > 0 && !strcmp(g->adv_hist[0], text)) { g->adv_bubble = 900; g->ticker = 0; return; }   /* même texte : on le redit */
    memmove(g->adv_hist[1], g->adv_hist[0], sizeof g->adv_hist[0] * 11);
    memmove(g->adv_hday + 1, g->adv_hday, sizeof g->adv_hday[0] * 11);
    memmove(g->adv_hmon + 1, g->adv_hmon, sizeof g->adv_hmon[0] * 11);
    snprintf(g->adv_hist[0], sizeof g->adv_hist[0], "%s", text);
    int d, m; day_month_year(&g->sim, &d, &m, NULL); g->adv_hday[0] = d; g->adv_hmon[0] = m;
    if (g->adv_hn < 12) g->adv_hn++;
    g->adv_unread = 1; g->ticker = 0; g->adv_bubble = 900;
}

static const char *rival_name(Game *g, int k, char *buf, size_t n);

/* Message du conseiller : texte du groupe LANG 7, %s / %S = nom, %d / %D = arguments dans l'ordre ;
   adv_name < 0 : nom du concurrent −adv_name − 1 (règle 2) */
static void adv_format(Game *g, char *out, size_t n)
{
    const char *f = g->w.adv_id == 12 ? lang_group(&g->lang, 4, g->w.adv_a[1]) : lang_group(&g->lang, 7, g->w.adv_id);   /* règle 12 : aide (groupe 4) */
    char name[96] = "";
    if (g->w.adv_name < 0) rival_name(g, -g->w.adv_name - 1, name, sizeof name);
    else if (g->w.adv_name) nice_name(name, sizeof name, lang(g, g->w.adv_name));
    size_t o = 0; int ai = 0;
    for (const char *p = f ? f : ""; *p && o + 1 < n; p++) {
        if (p[0] == '%' && (p[1] == 's' || p[1] == 'S')) { o += (size_t)snprintf(out + o, n - o, "\x01%s\x01", name); p++; }
        else if (p[0] == '%' && (p[1] == 'd' || p[1] == 'D')) { o += (size_t)snprintf(out + o, n - o, "%ld", (long)g->w.adv_a[ai < 2 ? ai : 1]); ai++; p++; }
        else out[o++] = *p;
        if (o >= n) o = n - 1;
    }
    out[o] = 0;
    sentence_case(out);
    /* les noms gardent leur casse : on les a protégés par \x01 */
    char *w = out;
    for (char *r = out; *r; r++) if (*r != '\x01') *w++ = *r;
    *w = 0;
}

static int add_def(Game *g, int kind, int model, int cat, int cost, int anim, int name_lang, const char *name)
{
    if (g->ndefs >= MAX_DEFS) return -1;
    ItemDef *d = &g->defs[g->ndefs];
    memset(d, 0, sizeof *d);
    d->kind = kind; d->model = model; d->cat = cat; d->cost = cost; d->anim = anim;
    d->name_lang = name ? -1 : name_lang;
    if (name) snprintf(d->name, sizeof d->name, "%s", name); else nice_name(d->name, sizeof d->name, lang(g, name_lang));
    return g->ndefs++;
}

static void build_defs(Game *g)
{
    const Rules *r = &g->rules;
    g->ndefs = 0;
    for (int i = 0; i < r->nride; i++) {
        const RideModel *m = &r->ride[i];
        if (m->mode == 6 && !m->ntiles && m->an_idle) { add_def(g, ITEM_LOOP, i, CAT_RIDES, m->cost, m->icon, m->lang, NULL); continue; }
        if ((m->mode != 2 && m->mode != 30 && m->mode != 4 && m->mode != 28 && m->mode != 6) || !m->ntiles) continue;
        add_def(g, ITEM_RIDE, i, CAT_RIDES, m->cost, m->icon, m->lang, NULL);
    }
    for (int i = 0; i < r->nshop; i++) add_def(g, ITEM_SHOP, i, CAT_SHOPS, r->shop[i].cost, r->shop[i].icon, r->shop[i].lang, NULL);
    add_def(g, ITEM_PATH, 0, CAT_PATHS, 50, 0, 0, "Path");
    add_def(g, ITEM_QUEUE, 0, CAT_PATHS, 50, 0, 0, "Queue");
    add_def(g, ITEM_ONEWAY, 0, CAT_PATHS, 0, 0x4AE / 2 + 1, 0, "One-way");
    for (int i = 0; i < r->ndecor; i++) {
        const DecorModel *m = &r->decor[i];
        if (m->tool == 7) add_def(g, ITEM_TREE, i, CAT_PATHS, m->cost, m->anim, m->lang, NULL);
        else if (m->tool == 15 && (m->kind == 2 || m->kind == 4)) add_def(g, ITEM_TOILET, i, CAT_PATHS, m->cost, m->anim, m->lang, NULL);
        else if (m->tool == 1) add_def(g, ITEM_FENCE, i, CAT_PATHS, m->cost, m->anim, m->lang, NULL);
        else if (m->tool == 12) add_def(g, ITEM_LAKE, i, CAT_PATHS, m->cost, m->anim, m->lang, NULL);
    }
    for (int i = 0; i < r->nstaff; i++) add_def(g, ITEM_STAFF, i, CAT_STAFF, r->staff[i].salary, r->staff[i].act, r->staff[i].lang, NULL);
}

static int def_available(Game *g, const ItemDef *d)
{
    switch (d->kind) {
    case ITEM_RIDE: case ITEM_LOOP: return g->w.r_avail[d->model];
    case ITEM_SHOP: return g->w.s_avail[d->model];
    case ITEM_TREE: case ITEM_TOILET: case ITEM_FENCE: case ITEM_LAKE: return g->w.d_avail[d->model];
    default: return 1;
    }
}

static int def_cost(Game *g, const ItemDef *d)
{
    if (d->kind == ITEM_RIDE || d->kind == ITEM_LOOP) return g->w.r_cost[d->model];
    if (d->kind == ITEM_SHOP) { econ_world_init(&g->sim); return g->w.s_cost[d->model]; }   /* 0x51111 : prix gonflés */
    if (d->kind == ITEM_STAFF) return g->w.park.wage[d->model];       /* salaires modifiés par les négociations */
    return d->cost;
}

int game_find_def(Game *g, int kind, int model)
{
    for (int i = 0; i < g->ndefs; i++) if (g->defs[i].kind == kind && g->defs[i].model == model) return i;
    return -1;
}

/* Ancre d'une attraction : la case sous la souris, comme l'original (ordre 0x0A = 0xD6676, 0x2EBB7 pose les cases
   ancrage + décalages +0x34, qui vont de −3 à 0) : l'empreinte s'étend vers le haut et la gauche du curseur.
   Le remake centrait l'empreinte sous le curseur (une case plus bas et plus à droite) : retiré. */
static void ride_anchor(Game *g, int model, int tx, int ty, int *ax, int *ay)
{
    (void)g; (void)model;
    *ax = tx; *ay = ty;
}

int game_place(Game *g, int def, int tx, int ty)
{
    Sim *s = &g->sim;
    if (def < 0 || def >= g->ndefs || !in_map(tx, ty)) return 0;
    const ItemDef *d = &g->defs[def];
    int ok = 0;
    switch (d->kind) {
    case ITEM_PATH: ok = place_path(s, tx, ty); break;
    case ITEM_QUEUE: ok = place_queue(s, tx, ty); break;
    case ITEM_ONEWAY: ok = place_oneway(s, tx, ty, 0); if (!ok) toast(g, "An arrow goes on a path"); break;
    case ITEM_TREE: ok = place_tree(s, tx, ty, d->model); break;
    case ITEM_TOILET: ok = place_toilet(s, d->model, tx, ty); break;
    case ITEM_STAFF: ok = hire_staff(s, d->model, tx, ty); if (!ok) toast(g, "Drop the staff member on grass or a path"); break;
    case ITEM_RIDE: {
        int ax, ay; ride_anchor(g, d->model, tx, ty, &ax, &ay);
        int md = g->rules.ride[d->model].mode;
        int r = place_ride(s, d->model, ax, ay);
        if (r == -2) toast(g, "Not enough money");
        else if (r == -4) {                              /* 0x2EBB7 : LANG 213 (0x354 / 4) ; l'outil reste celui de la station */
            char m2[200]; snprintf(m2, sizeof m2, "%s (card's 'Track' button)", lang_nice(g, 0, 213)); toast(g, m2);
        }
        else if (r < 0) toast(g, "Can't build here");
        else {
            ok = r;
            if (md == 6) { g->tool = TOOL_TRACK; g->track_ride = r; g->track_model = d->model; toast(g, "Entrance and exit are in the station: queue on the green tile. Close the loop, then open"); }
            else if (md == 4 || md == 28) toast(g, "Entrance and exit are in the station: link the green tile to a path with a queue");
            else if (g->w.placing == r) { g->tool = TOOL_DOOR; toast(g, "Place the ride's entrance"); }
        }
        break;
    }
    case ITEM_FENCE: ok = place_fence(s, d->model, tx, ty); break;
    case ITEM_LAKE:
        ok = place_lake(s, d->model, tx, ty, 0);
        if (!ok) toast(g, "Needs 3 x 3 free grass tiles");
        break;
    case ITEM_LOOP: {
        int r = place_loop(s, d->model, tx, ty);
        const RideModel *m = &g->rules.ride[d->model];
        if (r == -2) toast(g, "Not enough money");
        else if (r <= 0) toast(g, (m->lang == 0xAF || m->lang == 0x108)
            ? "Click the 1st of 3 straight east-west pieces at the same height"
            : "Click the 1st of 4 straight north-south pieces (northward) at the same height");
        else ok = r;
        if (g->music) music_sfx(g->music, SFX_TRACK, 1);   /* 0x2DAB3 : après 0x29E03, ROLBLD que la pose réussisse ou non */
        break;
    }
    case ITEM_SHOP: {
        int r = place_shop(s, d->model, tx, ty);
        if (r == -2) toast(g, "Not enough money");
        else if (r < 0) toast(g, "Can't build here");
        else ok = r;
        break;
    }
    }
    /* exécuteur 0x2CCF8 (ordres du joueur) : haie 0x287D8, allée 0x28943, file 0x28E5A, lac 0x412E0 réussis → DIG */
    if (ok > 0 && g->music && (d->kind == ITEM_FENCE || d->kind == ITEM_PATH || d->kind == ITEM_QUEUE || d->kind == ITEM_LAKE))
        music_sfx(g->music, SFX_DIG, 1);
    return ok;
}

/* ------------------------------------------------------------- simulation */
static void mouse_world(Game *g, int *wx, int *wy);
static void orig_keys(Game *g, int key);
static int lg_vs(const Game *g);

void game_tick(Game *g)
{
    { int wx, wy; mouse_world(g, &wx, &wy); g->w.mouse_x = (int16_t)wx; }
    g->w.sel_obj = (int16_t)(LEGACY ? g->lg_selobj : g->selected);   /* 0xD6678 */
    world_tick(&g->sim);
    if (g->w.msg_new) { g->w.msg_new = 0; adv_push(g, g->w.msg); }
    if (g->w.adv_new) { g->w.adv_new = 0; char t[240]; adv_format(g, t, sizeof t); adv_push(g, t); }
}

/* -------------------------------------------------------------- rendu */

static void tile_origin(const Game *g, int tx, int ty, int *sx, int *sy)
{
    *sx = tx * 24 + ty * 8 - g->w.camx;
    *sy = ty * 16 - g->w.camy;
}

static void outline(Game *g, int tx, int ty, uint8_t c)
{
    int sx, sy; tile_origin(g, tx, ty, &sx, &sy);
    for (int i = 0; i < 24; i++) { surf_pset(&g->fb, sx + i, sy, c); surf_pset(&g->fb, sx + i + 8, sy + 15, c); }
    for (int j = 0; j < 16; j++) { surf_pset(&g->fb, sx + j / 2, sy + j, c); surf_pset(&g->fb, sx + 23 + j / 2, sy + j, c); }
}

/* 0x1C90B / 0x1D87A : origine de la case + (largeur × sous-x / 256 + sous-y / 32, sous-y / 16) */
static void obj_screen(const Game *g, const Obj *o, int *px, int *py)
{
    int tx = o->x >> 8, ty = o->y >> 8, sx = o->x & 255, sy = o->y & 255;
    /* 0x1B837 : sol et listes d'objets partagent l'origine (x, 16 × rangée) ; mode 320×200 (0xDE5F6 = 8) */
    *px = tx * 24 + ty * 8 + 24 * sx / 256 + sy / 32 - g->w.camx;
    *py = ty * 16 + sy / 16 - g->w.camy;
}

/* Le sprite MBLK d'une case vaut son type + 1 (l'entrée 0 de MBLK est vide) : vérifié en
   redessinant la carte de SAVE/DEMO.GY */
static int ground_sprite(Game *g, int type)
{
    int id = type + 1;
    if (id >= g->blk.count || !g->blk.e[id].w) return 2;
    return id;
}

/* ----------------------------------------------------------- pince (outil 0x13) et outil 0x15, communs aux deux thèmes */
static int cur_sel(Game *g) { return LEGACY ? g->lg_selobj : g->selected; }
static int PINCE_WX = -1000, PINCE_WY = -1000;                   /* souris en points du monde (thème Legacy, posé par lg_main_view) */   /* 0xD6678 : objet choisi */
static int pince_ok(Game *g, int x, int y) { return in_map(x, y) && !(props_at(&g->sim, x, y) & MASK_ARTIST); }   /* 0x15FBD : & 0x39C5 */
static int pince_take(Game *g, int i)                             /* 0x15FBD cas 0x10 : pas pendant une réparation (10..16) */
{
    Obj *o = &g->w.o[i];
    if (i <= 0 || o->cls != CL_STAFF || (o->state >= 10 && o->state <= 16) || o->state == S_HELD) return 0;
    if (g->w.route_edit) g->w.route_edit = 0;
    g->tool = TOOL_NONE; g->w.placing = 0;                       /* 0xD6670 = 0x13 remplace l'outil courant */
    g->pince = i; g->pince_state = o->state; g->pince_clk = -1; o->state = S_HELD;
    return 1;
}
static void pince_release(Game *g, int put_back)                   /* annulation : il reprend ce qu'il faisait (ajout) */
{
    if (g->pince > 0) { Obj *o = &g->w.o[g->pince]; if (put_back && o->cls == CL_STAFF && o->state == S_HELD) o->state = (uint8_t)g->pince_state; }
    g->pince = 0; if (g->lg_tool == 0x13) g->lg_tool = 0;
}
static int pince_drop(Game *g, int x, int y)                      /* ordre 0x22 → 0x348ED */
{
    if (g->pince <= 0 || !pince_ok(g, x, y)) return 0;
    staff_drop(&g->sim, g->pince, x, y);
    g->pince = 0; if (g->lg_tool == 0x13) g->lg_tool = 0;
    return 1;
}
static void pince_check(Game *g)                                  /* l'outil a changé, l'employé est parti… */
{
    if (g->pince > 0) {
        const Obj *o = &g->w.o[g->pince];
        if (o->cls != CL_STAFF || o->state != S_HELD) { g->pince = 0; if (g->lg_tool == 0x13) g->lg_tool = 0; }
        else if (g->tool != TOOL_NONE || (LEGACY && g->lg_tool != 0x13)) pince_release(g, 1);
        else if (g->w.clock != g->pince_clk) {                   /* 0x149A4 : image suivante tous les 4 tops */
            g->pince_clk = g->w.clock;
            Obj *m = &g->w.o[g->pince];
            if (!(g->w.clock & 3) && m->frame > 0 && m->frame < g->anim.nfra) m->frame = (int16_t)g->anim.fra[m->frame].next;
        }
    } else if (g->lg_tool == 0x13) g->lg_tool = 0;
    if (g->lg_tool == 0x15) { int sl = g->send_staff; if (sl <= 0 || g->w.o[sl].cls != CL_STAFF || (LEGACY && sl != g->lg_selobj)) g->lg_tool = 0; }
}

static void draw_anim_tile(Game *g, int frame, int tx, int ty)
{
    int sx, sy; tile_origin(g, tx, ty, &sx, &sy);
    anim_draw(&g->fb, &g->spr, &g->anim, frame, sx + 16, sy + 8);
}

/* 0x69840 : les éléments MELE au drapeau 0x80 sont des places de passager. Sans passager, on ne
   les dessine pas ; sinon chaque place reçoit un passager de la liste (rotation selon les boucles
   d'animation pour les catégories 0 et 1), et le sprite est remplacé selon le type du visiteur
   (table 0xB9A78), recalé par le milieu en x et par le bas en y. */
/* 0x1DD27 (voiture sur la voie) : éléments ordinaires dessinés (sauf le sprite 0xBA) ; chaque élément « passager »
   (drapeau 0x80) prend le passager suivant de la voiture (+0x47, puis +0x47 de chacun), avec son sprite selon le
   type de visiteur (0xB9A78, recalé par le milieu et le bas) ; voiture vide : rien. Monorail (voie de type 3) hors
   état 0x22 : la place est sautée sans être dessinée. */
static void draw_car_frame(Game *g, int frame, int x, int y, int head, int skip_riders)
{
    if (frame <= 0 || frame >= g->anim.nfra) return;
    if (anim_tiny_dx) { anim_draw(&g->fb, &g->spr, &g->anim, frame, x, y); return; }   /* tout petit : 0x67182, sans passagers */
    int e = g->anim.fra[frame].elem, guard = 0, p = head;
    while (e > 0 && e < g->anim.nele && guard++ < 256) {
        const AnimElem *el = &g->anim.ele[e];
        e = el->next;
        if (!(el->flags & 0x80)) { if (el->tab_off != 0xBA) spr_draw_ex(&g->fb, &g->spr, el->tab_off / 6, x + el->x, y + el->y, el->flags & 1); continue; }
        if (p <= 0 || p >= MAX_OBJ) continue;
        const Obj *r = &g->w.o[p];
        p = r->next;
        if (skip_riders) continue;
        int spr = el->tab_off / 6, dx = 0, dy = 0;
        for (int j = 0; j < 47; j++)
            if (g->rules.rider_spr[0][j] == el->tab_off) {
                int ns = g->rules.rider_spr[r->type & 7][j] / 6;
                if (ns > 0 && ns < g->spr.count && spr < g->spr.count) {
                    dx = g->spr.e[spr].w / 2 - g->spr.e[ns].w / 2;
                    dy = g->spr.e[spr].h - g->spr.e[ns].h;
                    spr = ns;
                }
                break;
            }
        spr_draw_ex(&g->fb, &g->spr, spr, x + el->x + dx, y + el->y + dy, el->flags & 1);
    }
}

static void draw_ride_frame(Game *g, const Obj *o, int frame, int x, int y)
{
    if (frame <= 0 || frame >= g->anim.nfra) return;
    if (anim_tiny_dx) { anim_draw(&g->fb, &g->spr, &g->anim, frame, x, y); return; }   /* 0x69840 : 0xD667C & 8 → 0x67182 seul */
    const RideModel *m = &g->rules.ride[o->model];
    int riders[40], n = 0;
    for (int p = o->next; p && n < 36; p = g->w.o[p].next) riders[n++] = p;   /* 0x69840 : 36 au plus */
    int seats = g->w.r_seats[o->model] > 0 ? g->w.r_seats[o->model] : 1;
    if (seats > 40) seats = 40;
    int cat = m->naus, mode = (cat < 2 || cat == 5 || cat == 7 || (cat == 9 && o->phase) || cat == 8) ? 0 : 2;
    if (!n) mode = 2;
    /* 0x69840 (catégories ≠ 8) : tableau de 40 places = la liste des passagers ; s'il y en a plus que de places,
       les premiers de la liste sont retirés (0) ; s'il en manque, places vides (−1). Chaque élément « passager »
       prend, en reculant depuis l'indice de départ (nombre de passagers ; catégories 0 et 1 : décalé de +0x20 %
       places pour la rotation), la première case non nulle, puis la vide. Comme les nouveaux arrivent en tête de
       liste, chacun garde sa place quand l'attraction se remplit. */
    int arr[40] = { 0 }, start = n;
    for (int k = 0; k < n; k++) arr[k] = riders[k];
    if (cat < 2) { int rot = o->loops % seats; start = n < seats ? (n + rot) % seats : rot + (n - seats); }
    if (seats < n) for (int k = n - seats - 1; k >= 0; k--) arr[k] = 0;
    else for (int k = n; k < seats; k++) arr[k] = -1;
    if (cat == 8 && n) {   /* 0x69840 (catégorie 8, le labyrinthe) : le décor seul (1er élément), puis UN visiteur montré */
        int ri = (int)(o - g->w.o);
        static int16_t cur[64], prev[64], fr[64], dx[64], dy[64]; static int32_t lastclk[64]; const int mz = ri & 63;   /* (few mazes) */
        int e0 = g->anim.fra[frame].elem;
        if (e0 > 0 && e0 < g->anim.nele) { const AnimElem *el = &g->anim.ele[e0]; spr_draw_ex(&g->fb, &g->spr, el->tab_off / 6, x + el->x, y + el->y, el->flags & 1); }
        if (ri <= 0 || ri >= MAX_OBJ) return;
        int pid = cur[mz] < 0 ? -cur[mz] : cur[mz], inside = 0;
        for (int k = 0; k < n; k++) inside |= riders[k] == pid;
        if (cur[mz] && !inside) cur[mz] = 0;                /* (remake) le visiteur montré est sorti */
        if (!cur[mz]) {
            /* tirage parmi la liste (+0x47) et 3 fois −(dernier de la liste), différent du précédent (+0x85) ;
               remake : tirage hors du générateur de la simulation (le dessin ne doit pas la changer) */
            int arr[40], N = 0;
            for (int k = 0; k < n && N < 36; k++) arr[N++] = riders[k];
            for (int k = 0; k < 3; k++) arr[N++] = -riders[n - 1];
            int v = arr[0];
            for (int t = 0; t < N; t++) { v = arr[rand() % N]; if (v != prev[mz]) break; }
            cur[mz] = prev[mz] = (int16_t)v;
            const Obj *p = &g->w.o[v < 0 ? -v : v];
            /* 0xB4E5A : décalages de l'écran 640 (SVGA agrandi : les tables de sprites sont doublées au chargement, pas
               celle-ci) ; ici, à l'échelle des sprites d'origine, ÷ 2 — sans quoi l'animation sort du labyrinthe */
            if (v < 1) { int k = rand() % 9; fr[mz] = (int16_t)anim_first(&g->anim, g->rules.maze_fx[k][0]); dx[mz] = g->rules.maze_fx[k][1] / 2; dy[mz] = g->rules.maze_fx[k][2] / 2; }
            else { fr[mz] = (int16_t)anim_first(&g->anim, g->rules.maze_walk[p->type & 7]); dx[mz] = dy[mz] = 0; }
        }
        for (int st = (int)(g->w.clock / 4 - lastclk[mz] / 4); st > 0 && st < 64; st--) {   /* image suivante tous les 4 tops */
            fr[mz] = (int16_t)anim_next(&g->anim, fr[mz]);
            if (fr[mz] <= 0 || fr[mz] >= g->anim.nfra || (g->anim.fra[fr[mz]].flags & 0x100)) { cur[mz] = 0; lastclk[mz] = g->w.clock; return; }
        }
        lastclk[mz] = g->w.clock;
        if (fr[mz] > 0 && fr[mz] < g->anim.nfra) anim_draw(&g->fb, &g->spr, &g->anim, fr[mz], x + dx[mz], y + dy[mz]);
        return;
    }
    int e = g->anim.fra[frame].elem, guard = 0;
    while (e > 0 && e < g->anim.nele && guard++ < 256) {
        const AnimElem *el = &g->anim.ele[e];
        e = el->next;
        if (!(el->flags & 0x80)) { spr_draw_ex(&g->fb, &g->spr, el->tab_off / 6, x + el->x, y + el->y, el->flags & 1); continue; }
        if (mode != 0) continue;
        const Obj *p;
        {
            int v = 0, guard2 = 0;
            do { if (start <= 0) start = 40; start--; v = arr[start]; } while (v == 0 && ++guard2 < 41);
            if (v == 0) continue;
            arr[start] = 0;
            if (v < 0) continue;                           /* place vide */
            p = &g->w.o[v];
        }
        int spr = el->tab_off / 6, dx = 0, dy = 0;
        if (p->type) {
            for (int j = 0; j < 47; j++)
                if (g->rules.rider_spr[0][j] == el->tab_off && g->rules.rider_spr[p->type & 7][j]) {
                    int ns = g->rules.rider_spr[p->type & 7][j] / 6;
                    if (ns > 0 && ns < g->spr.count && spr < g->spr.count) {
                        dx = g->spr.e[spr].w / 2 - g->spr.e[ns].w / 2;
                        dy = g->spr.e[spr].h - g->spr.e[ns].h;
                        spr = ns;
                    }
                    break;
                }
        }
        spr_draw_ex(&g->fb, &g->spr, spr, x + el->x + dx, y + el->y + dy, el->flags & 1);
    }
}

/* Bus (0x1DD27, états 0x14 / 0x16 / 0x18) : avant, milieu répété +0x26 fois, arrière (table 0xB7870), chaque
   morceau décalé de la largeur de sa frame ; origine de la case + sous-position, comme les autres objets (relu). */
/* 0x1F205 : pièce de voie au centre de la case (+12, +8) ; pied (fiche +0) sur l'herbe, sinon poteau
   (fiche +2) 12 px plus bas ; un poteau par niveau (un de moins sur les formes 12 et 15) ; voie à
   −(hauteur + 1) × 12. Monorail : animations 0x562/2 et 0x3AA/2. */
static void draw_track(Game *g, const Obj *o)
{
    Surface8 *fb = &g->fb;
    int ox, oy; tile_origin(g, o->x >> 8, o->y >> 8, &ox, &oy);
    int cx = ox + 12, cy = oy + 8;
    int tt = g->w.map[o->y >> 8][o->x >> 8].type, pr = g->rules.props[tt];
    if (o->type == 3) {
        if (o->shape2 == 0) { anim_draw(fb, &g->spr, &g->anim, anim_first(&g->anim, 0x562 / 2), cx, cy); return; }
        if (pr == 0 || (pr & 0x400)) anim_draw(fb, &g->spr, &g->anim, anim_first(&g->anim, 0x3AA / 2), cx, cy);
        anim_draw(fb, &g->spr, &g->anim, o->frame, cx, cy - 24);
        return;
    }
    if (o->shape2 == 0) { anim_draw(fb, &g->spr, &g->anim, o->frame, cx, cy); return; }
    const uint8_t *rec = g->rules.trk_rec[o->type & 3][o->shape2 >= 0 && o->shape2 < 24 ? o->shape2 : 0];
    int foot = rec[0] | rec[1] << 8, pole = rec[2] | rec[3] << 8;
    if (pr == 0 || (pr & 0x400)) anim_draw(fb, &g->spr, &g->anim, anim_first(&g->anim, foot), cx, cy);
    else anim_draw(fb, &g->spr, &g->anim, anim_first(&g->anim, pole), cx, cy + 12);
    int n = (o->shape2 == 12 || o->shape2 == 15) ? o->height - 1 : o->height;   /* un poteau de moins pour 12 et 15… */
    for (int k = 0; k < n; k++) anim_draw(fb, &g->spr, &g->anim, anim_first(&g->anim, pole), cx, cy - 12 * k);
    int ty = cy - (o->height + 1) * 12;                    /* …mais la voie reste à −(h + 1) × 12 (0x1F205) */
    if (o->state == 0x13 || o->state == 0x15) {           /* 0x1FEB5 : le looping, puis chaque voiture = image n° +0x7C */
        int ly = cy - (n + 1) * 12;                       /* 0x1F205 : ici −(poteaux dessinés + 1) × 12 (12 et 15 : un de moins) */
        /* 0x1FEB5 : de l'image de la pièce, seul le 1er élément (la boucle) ; puis pour chaque voiture (+0x7A), l'image
           n° +0x7C de l'animation (+0x90 si la 1re voiture va dans l'autre sens), SANS son 1er élément, et ses éléments
           « passager » (0x80) avec le visiteur de la voiture (+0x47), sprite selon son type (0xB9A78) */
        if (o->frame > 0 && o->frame < g->anim.nfra) {
            int e0 = g->anim.fra[o->frame].elem;
            if (e0 > 0 && e0 < g->anim.nele) { const AnimElem *el = &g->anim.ele[e0]; spr_draw_ex(fb, &g->spr, el->tab_off / 6, cx + el->x, ly + el->y, el->flags & 1); }
        }
        int base = o->anim;
        if (o->lp_list && g->w.o[o->lp_list].dir > 1) base = o->lp_anim;
        for (int k = o->lp_list; k; k = g->w.o[k].lp_next) {
            int f = anim_first(&g->anim, base);
            for (int j = g->w.o[k].lp_frame; j > 0 && f > 0; j--) { int nf = anim_next(&g->anim, f); if (nf == f || nf <= 0) break; f = nf; }
            if (f <= 0 || f >= g->anim.nfra) continue;
            int e = g->anim.fra[f].elem;
            if (e > 0 && e < g->anim.nele) e = g->anim.ele[e].next;   /* sans le 1er élément */
            int rider = g->w.o[k].head;
            for (int guard = 0; e > 0 && e < g->anim.nele && guard < 256; guard++) {
                const AnimElem *el = &g->anim.ele[e];
                e = el->next;
                if (!(el->flags & 0x80)) { spr_draw_ex(fb, &g->spr, el->tab_off / 6, cx + el->x, ly + el->y, el->flags & 1); continue; }
                if (rider <= 0 || rider >= MAX_OBJ || g->w.o[rider].cls != CL_PEEP) continue;
                int spr = el->tab_off / 6, dx = 0, dy = 0, t = g->w.o[rider].type & 7;
                if (t) for (int j = 0; j < 47; j++)
                    if (g->rules.rider_spr[0][j] == el->tab_off) {
                        int ns = g->rules.rider_spr[t][j] / 6;
                        if (ns > 0 && ns < g->spr.count && spr < g->spr.count) { dx = g->spr.e[spr].w / 2 - g->spr.e[ns].w / 2; dy = g->spr.e[spr].h - g->spr.e[ns].h; spr = ns; }
                        break;
                    }
                spr_draw_ex(fb, &g->spr, spr, cx + el->x + dx, ly + el->y + dy, el->flags & 1);
            }
        }
        if (o->type == 1) anim_draw(fb, &g->spr, &g->anim, anim_first(&g->anim, 0x2DC / 2), cx, ly);
    } else if (o->frame > 0) anim_draw(fb, &g->spr, &g->anim, o->frame, cx, ty);
}

static void draw_bus(Game *g, const Obj *b)
{
    int px, py; obj_screen(g, b, &px, &py);
    /* 0x1DD27 : les bruits du bus partent du DESSIN, donc seulement quand il est à l'écran */
    /* Chaque son une seule fois par passage du bus (drapeaux 2 et 4, remis à 0 à sa création) : BUSCOME quand il
       apparaît à l'écran en arrivant (l'original le joue en x = 36, sous-x 0x80, s'il est visible), BUSAWAY quand il
       repart de l'arrêt (fin de l'attente, +0x14 = 1) */
    Obj *bm = &g->w.o[g->w.bus];
    int on = px > -200 && px < WORLD_W - 8 && py > -40 && py < WORLD_H + 40;   /* vraiment visible */
    if (g->music && on) {
        if (!(bm->flags & 2) && !(b->flags & 1) && (b->state == BUS_DRIVE || b->state == BUS_UNLOAD)) {   /* il entre dans l'écran en arrivant */
            music_sfx(g->music, SFX_BUSCOME, 1); bm->flags |= 2;
        }
        if (!(bm->flags & 4) && ((b->state == BUS_WAIT && b->timer <= 1) || (b->state == BUS_DRIVE && (b->flags & 1)))) { music_sfx(g->music, SFX_BUSAWAY, 1); bm->flags |= 4; }
    }
    int set = g->w.park.bus_level >= 9 ? 1 : 0, mid = g->w.park.bus_level - (set ? 9 : 0);
    const int16_t *A = g->rules.bus_anim[set];
    int x = px, y = py;
    int f = anim_first(&g->anim, A[0]);
    anim_draw(&g->fb, &g->spr, &g->anim, f, x, y);
    for (int k = 0; k < mid; k++) {
        f = anim_first(&g->anim, A[1]);
        anim_draw(&g->fb, &g->spr, &g->anim, f, x, y);
        if (f > 0 && f < g->anim.nfra) x += g->anim.fra[f].w;
    }
    f = anim_first(&g->anim, A[2]);
    anim_draw(&g->fb, &g->spr, &g->anim, f, x, y);
}
static void snd_fb(Game *g, int id, int once, int px, int py) { (void)px; (void)py; if (g->music) music_sfx(g->music, id, once); }
static void snd_at_tile(Game *g, int id, int once, int tx, int ty) { (void)tx; (void)ty; if (g->music) music_sfx(g->music, id, once); }

/* Après le dessin (0x1B837) : rien trouvé -> arrêt ; sinon le morceau de l'attraction (+0xB7),
   tempo 0x70 − 2 × (+0x13), et vibrato de hauteur si l'usure dépasse la fiabilité (+0xA8) */
static void ride_music(Game *g)
{
    if (!g->music) return;
    /* bruitages demandés par la simulation et clics de boutons (0x80C80(0, 1)) */
    for (int k = 0; k < g->sim.sfx_n; k++) snd_at_tile(g, g->sim.sfx_q[k], g->sim.sfx_q[k] != SFX_SICK, g->sim.sfx_tx[k], g->sim.sfx_ty[k]);
    g->sim.sfx_n = 0;
    {   /* 0x7401C / 0x7B65C → 0x40D3E : musique et bruitages coupés pendant la fin d'année et l'enchère ; ensuite la foule
           reprend si le parc est ouvert (0x80568) */
        int ye = g->screen == SCREEN_GAME && (g->auc_on || (g->w.park.aw_year > 0 && g->aw_seen != g->w.park.aw_year));
        if (ye && !g->ye_mute) { g->ye_mute = 1; music_sfx_stop_all(g->music); music_stop(g->music); g->music_state = 0; g->atmos_vol = 0; }
        if (ye) {
            g->sim.sfx_n = 0;
            if (g->ui.clicks) { music_sfx_cat(g->music, g->click_snd > 0 ? g->click_snd : SFX_BUTTON, 0, MUSIC_CAT_UI); g->ui.clicks = 0; }
            g->click_snd = SFX_BUTTON;
            music_update(g->music, 1000 / 30);
            return;
        }
        if (g->ye_mute) { g->ye_mute = 0; if (g->w.park.open && g->screen == SCREEN_GAME) music_sfx_loop_open(g->music, SFX_ATMOS, 0); }
    }
    if (g->ui.clicks) { music_sfx_cat(g->music, g->click_snd > 0 ? g->click_snd : SFX_BUTTON, 0, MUSIC_CAT_UI); g->ui.clicks = 0; }
    g->click_snd = SFX_BUTTON;
    {   /* 0x20FF5 : ouverture du parc (K+0x18 = 1) → 0x80568(0, ATMOS2, 3, volume de foule 0xB14B4) : la foule à mi-volume */
        static int was_open = -1, was_game = 0;
        int in_game = g->screen == SCREEN_GAME;
        if (in_game && was_game && was_open == 0 && g->w.park.open) music_sfx_loop_open(g->music, SFX_ATMOS, g->atmos_vol);
        if (!in_game && was_game) { g->atmos_vol = 0; music_sfx_loop(g->music, SFX_ATMOS, 0); }   /* on quitte le parc : la foule se tait */
        was_open = g->w.park.open; was_game = in_game;
    }
    /* 0x12B1F : ambiance de foule toutes les 32 horloges, volume = visiteurs / 4 + 20 (max 70), 0 = arrêt */
    if (g->screen == SCREEN_GAME && (g->w.clock & 0x1F) == 0 && g->lg_scr != 0x144 && g->lg_scr != 0x14E && !g->w.neg.kind) {   /* pas de foule dans la bourse (0x81984) */
        int n = g->w.park.present, vol = n <= 0 ? 0 : n / 4 + 20;
        if (vol > 0x46) vol = 0x46;
        if (vol != g->atmos_vol) { g->atmos_vol = vol; music_sfx_loop(g->music, SFX_ATMOS, vol); }
    } else if (g->screen != SCREEN_GAME && g->atmos_vol) { g->atmos_vol = 0; music_sfx_loop(g->music, SFX_ATMOS, 0); }
    music_update(g->music, 1000 / 30);                     /* le jeu tourne à 30 images/s */
    if (g->screen != SCREEN_GAME) {                               /* formulaire Legacy : pas de musique d'attraction du parc de fond */
        if (g->music_state) { music_stop(g->music); g->music_state = 0; }
        return;
    }
    if (g->music_state == -1) { music_stop(g->music); g->music_state = 0; return; }
    if (g->music_state != 1) return;
    const Obj *r = &g->w.o[g->music_ride];
    if (r->cls != CL_RIDE) { music_stop(g->music); g->music_state = 0; return; }
    music_play_cat(g->music, g->rules.ride[r->model].music, MUSIC_CAT_RIDE);
    music_tempo(g->music, 0x70 - 2 * r->delay);
    music_worn(g->music, r->wear > g->w.r_rel[r->model]);
}

/* ============================================================== météo (dessin) */
static int wr(Game *g, int n) { g->wrng = g->wrng * 1103515245u + 12345u; return n > 0 ? (int)((g->wrng >> 16) % (unsigned)n) : 0; }
static void wplot(Surface8 *fb, int x, int y, int c) { if (x >= 0 && x < fb->w && y >= 0 && y < fb->h) fb->px[y * 320 + x] = (uint8_t)c; }

static void wline(Surface8 *fb, int x0, int y0, int x1, int y1, int c)
{
    int dx = abs(x1 - x0), dy = -abs(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, e = dx + dy;
    for (int n = 0; n < 4000; n++) {
        wplot(fb, x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * e;
        if (e2 >= dy) { e += dy; x0 += sx; }
        if (e2 <= dx) { e += dx; y0 += sy; }
    }
}

/* 0x47E39 : un éclair blanc (0xF2) depuis le haut, n segments de 0..19 px vers le bas, écart ± 0..14,
   embranchements (4 chances sur 10, n / 2 segments) */
static void bolt(Game *g, int n)
{
    Surface8 *fb = &g->fb;
    int x = wr(g, fb->w), y = wr(g, 0x32), br = 3;          /* 3e argument : l'appel ne le pousse pas (valeur au hasard de la pile) ; 3 ici */
    wline(fb, x, 0, x, y, 0xF2);
    for (int k = 0; k < n; k++) {
        int ny = y + wr(g, 0x14), d = wr(g, 0xF); if (wr(g, 0x14) < 9) d = -d;
        int nx = x + d, left = nx < x;
        wline(fb, x, y, nx, ny, 0xF2);
        x = nx; y = ny;
        if (wr(g, 10) < 4 && br > 1) {
            br--;
            int bx = x, by = y;
            for (int j = 0; j < n / 2; j++) {
                int cy = by + wr(g, 0x14), cx = left ? bx - wr(g, 0x14) : bx + wr(g, 0x14);
                wline(fb, bx, by, cx, cy, 0xF2); bx = cx; by = cy;
            }
        }
    }
}

/* 0x11F44 : pluie 0x47606(180, 6, vent), orage 0x47606(180, 6, vent, 50, 1, 2, 150), neige 0x47A27(360, vent).
   Remake : densités rapportées de l'écran 640 × 480 de l'original à la taille de la vue (qui change avec la fenêtre). */
static void render_weather(Game *g)
{
    Surface8 *fb = &g->fb;
    int wt = g->w.weather, wind = g->w.wind;
    memcpy(&g->vpal, &g->pal, sizeof g->vpal);
    if (wt != g->last_weather) { g->last_weather = wt; g->fl_count = g->fl_target = g->fl_phase = 0; }
    if (!(wt & 7) || g->screen != SCREEN_GAME) return;
    const int area = fb->w * fb->h;
    if (wt & 2) {                                           /* 0x4790C puis 0x47A27 */
        int n = 360 * area / (640 * 480); if (n > 400) n = 400;
        if (g->nsnow != n) {
            g->nsnow = n;
            for (int i = 0; i < n; i++) {
                int16_t *f = g->snow[i]; int sp = (uint8_t)wr(g, 300);
                f[0] = (int16_t)wr(g, fb->w); f[1] = (int16_t)wr(g, fb->h); f[2] = (int16_t)(sp < 100 ? 3 : sp < 200 ? 2 : 1); f[3] = 0;
            }
        }
        static const uint8_t col[4] = { 0, 0x9D, 0x9C, 0xF2 };   /* 0x47A23 */
        for (int i = 0; i < n; i++) {
            int16_t *f = g->snow[i];
            if (!g->paused && f[3] > 1) {                   /* délai +5 = 1 : un pas toutes les 3 images */
                if (f[1] < fb->h * 401 / 480) f[1] = (int16_t)(f[1] + f[2]);
                else { f[1] = (int16_t)wr(g, 5); f[0] = (int16_t)wr(g, fb->w); }
                f[3] = 0;
            } else if (!g->paused) f[3]++;
            int a = (f[1] & 15) - 8; if (a < 0) a = -a;
            int x = f[0] + a + wind;
            if (x > fb->w) { f[0] = (int16_t)wr(g, fb->w); f[1] = (int16_t)wr(g, 5); }
            wplot(fb, x, f[1], col[f[2] & 3]);
        }
        return;
    }
    int n = 180 * area / (640 * 480);                              /* pluie / orage : traits de 6 points, 2 px plus bas chacun */
    for (int i = 0; i < n; i++) {
        int x = wr(g, fb->w), y = wr(g, fb->h);
        wplot(fb, x, y, 0xC0);
        for (int k = 1; k < 6; k++) { x += wind * 2; wplot(fb, x, y + k * 2, 0xC0 + k); }
    }
    if (!(wt & 4)) return;
    if (g->fl_phase == 0) {                                 /* éclairs : 0xB9188 compteur, 0xB918A cible, 0xB918C phase */
        if (g->fl_target < g->fl_count) {
            for (int k = 0; k < 2; k++) bolt(g, wr(g, 0x1B));
            g->fl_count = 0; g->fl_target = wr(g, 0x10000) % 50; g->fl_phase = 1;
        } else if (!g->paused) g->fl_count++;
    } else {
        if (g->music && !g->paused) music_sfx(g->music, SFX_THUNDER, 1);   /* 0x80FE0(0, 0xF) */
        for (int k = 0; k < 2; k++) bolt(g, wr(g, 0x1B));
        if (++g->fl_phase > 2) g->fl_phase = 0;
    }
    for (int i = 0; i < 768; i++) g->vpal.rgb[i] = (uint8_t)(g->pal.rgb[i] * (0x100 - 150) >> 8);   /* 0x47D38 */
}

/* 0x1F8F8 / 0x3F49E : sur l'arche gauche, 12 caractères du nom du parc (orange, couleur la plus proche de
   (63, 48, 23)), ou « PARC FERME » (LANG 103, rouge (63, 23, 23)) parc fermé ; le texte avance d'un caractère
   tous les 16 tops (0xD6656) et reboucle sans espace. Police MFONT-0 (table 0xB51C1), espace = 4,
   avance = largeur + 1 ; ',' '.' calés en bas (hauteur de 0x25), '-' à mi-hauteur, '+' ':' à +2. */
static void gate_marquee(Game *g, int x, int y)
{
    if (!g->font_ok) return;
    static const char MAP[] = "%'-0123456789:ABCDEFGHIJKLMNOPQRSTUVWXYZ.,()/";   /* glyphes 1.. de 0xB51C1 */
    char src[64]; int n = 0;
    const char *t = g->w.park.open ? (g->w.park.park_name[0] ? g->w.park.park_name : "PARK") : lang(g, 103);
    for (const unsigned char *p = (const unsigned char *)t; *p && n < 60; p++) {   /* UTF-8 → majuscules sans accent */
        unsigned c = *p;
        if (c == 0xC3 && p[1]) { c = p[1]; p++;
            c = (c >= 0x80 && c <= 0x86) || (c >= 0xA0 && c <= 0xA6) ? 'A' : (c == 0x87 || c == 0xA7) ? 'C' :
                (c >= 0x88 && c <= 0x8B) || (c >= 0xA8 && c <= 0xAB) ? 'E' : (c >= 0x8C && c <= 0x8F) || (c >= 0xAC && c <= 0xAF) ? 'I' :
                (c >= 0x92 && c <= 0x96) || (c >= 0xB2 && c <= 0xB6) ? 'O' : (c >= 0x99 && c <= 0x9C) || (c >= 0xB9 && c <= 0xBC) ? 'U' : ' ';
        } else if (c >= 0x80) continue;
        src[n++] = (char)toupper((int)c);
    }
    if (!n) return;
    /* 0x1F8F8 : le texte tel qu'il est rangé (B+0x20, longueur 0x7E822), rebouclé sans séparateur. Parc ouvert : le nom
       est rangé suivi de 3 espaces (0x19xxx : sprintf(B+0x20, « %s   », nom saisi)) ; fermé : LANG 103, « PARC FERME »
       suivi de 4 espaces (que lang.c rogne : on les remet) */
    for (int k = 0, pad = g->w.park.open ? 3 : 4; k < pad && n < 63; k++) src[n++] = ' ';
    char s[13]; int k = (int)((g->w.clock >> 4) % (unsigned)n);
    for (int i = 0; i < 12; i++, k = (k + 1) % n) s[i] = src[k];
    uint8_t col = (uint8_t)pal_nearest(&g->pal, g->w.park.open ? 63 * 4 : 63 * 4, g->w.park.open ? 48 * 4 : 23 * 4, 23 * 4);
    int H = 0x25 < g->font.count ? g->font.e[0x25].h : 8;
    for (int i = 0; i < 12; i++) {
        char c = s[i];
        if (c == ' ') { x += 4; continue; }
        const char *m = strchr(MAP, c);
        int idx = m && c ? (int)(m - MAP) + 1 : 0;
        if (c == '`') idx = 2;
        int dy = 0;
        if (idx && idx < g->font.count) {
            if (c == ',' || c == '.') dy = H - g->font.e[idx].h; else if (c == '-') dy = H / 2; else if (c == '+' || c == ':') dy = 2;
            spr_draw_color(&g->fb, &g->font, idx, x, y + dy, col);
        }
        x += (idx < g->font.count ? g->font.e[idx].w : 0) + 1;
    }
}

/* petite police 0xBA2FC (0x80F34) dans la vue : 6 octets par caractère depuis 0x20, 3 points par rangée, avance 4 */
static void world_tiny(Game *g, int x, int y, const char *t, uint8_t c)
{
    Surface8 *fb = &g->fb;
    for (const unsigned char *p = (const unsigned char *)t; *p; p++, x += 4) {
        unsigned ch = *p; if (ch < 0x20 || ch > 0x7F) ch = '?';
        const uint8_t *gl = &g->rules.tab[0xBA2FC - 0xB0000 + (ch - 0x20) * 6];
        for (int r = 0; r < 6; r++) {
            int pat = (gl[r] / 2 + 1) & 7, yy = y + r;               /* table de sauts 0x80F86 */
            if (yy < 0 || yy >= fb->h) continue;
            for (int b = 0; b < 3; b++) if ((pat >> (2 - b)) & 1 && x + b >= 0 && x + b < fb->w) fb->px[yy * fb->w + x + b] = c;
        }
    }
}

/* 0x1C5E9 : sur le guichet d'une attraction, « NOM V.v  » (0xB00F0 : « %s %d.%d  ») défile par 6 caractères, un cran
   tous les 8 tops (compteur R+0xBB de l'attraction) ; place selon le côté du guichet (+0x12) : table 0xB16C8, ou 0xB16D0
   si le guichet du modèle (+0x2E) est 0x26A ; coordonnées de l'écran 640, divisées par 2 en VGA comme ici */
static void door_sign(Game *g, const Obj *door, int px, int py)
{
    const World *w = &g->w;
    if (door->link <= 0 || w->o[door->link].cls != CL_RIDE) return;
    const Obj *r = &w->o[door->link];
    char nm[64], src[80]; int n = 0;
    snprintf(nm, sizeof nm, "%s %d.%d  ", mdl_name(g, 0, r->model), w->r_version[r->model] / 10, w->r_version[r->model] % 10);
    for (const unsigned char *p = (const unsigned char *)nm; *p && n < 78; p++) {   /* UTF-8 → ASCII (la police s'arrête à 0x7F) */
        unsigned c = *p;
        if (c == 0xC3 && p[1]) { c = p[1]; p++;
            c = (c >= 0x80 && c <= 0x86) ? 'A' : (c >= 0xA0 && c <= 0xA6) ? 'a' : c == 0x87 ? 'C' : c == 0xA7 ? 'c' :
                (c >= 0x88 && c <= 0x8B) ? 'E' : (c >= 0xA8 && c <= 0xAB) ? 'e' : (c >= 0x8C && c <= 0x8F) ? 'I' : (c >= 0xAC && c <= 0xAF) ? 'i' :
                (c >= 0x92 && c <= 0x96) ? 'O' : (c >= 0xB2 && c <= 0xB6) ? 'o' : (c >= 0x99 && c <= 0x9C) ? 'U' : (c >= 0xB9 && c <= 0xBC) ? 'u' :
                c == 0x91 ? 'N' : c == 0xB1 ? 'n' : c == 0x9F ? 's' : '?';
        } else if (c >= 0x80) continue;
        src[n++] = (char)c;
    }
    if (!n) return;
    char s6[7]; int k = (int)((w->clock >> 3) % (unsigned)n);   /* R+0xBB : +1 quand l'horloge passe un multiple de 8 */
    for (int i = 0; i < 6; i++, k = (k + 1) % n) s6[i] = src[k];
    s6[6] = 0;
    int alt = g->rules.ride[r->model].door_kind == 0x26A, d = door->dir & 3;
    const uint8_t *tb = &g->rules.tab[(alt ? 0xB16D0 : 0xB16C8) - 0xB0000 + d * 2];
    world_tiny(g, px + (int8_t)tb[0] / 2, py + (int8_t)tb[1] / 2, s6, g->c_black);
}

/* ============================================================== feux d'artifice (0x6D4B7 .. 0x6E7B2)
   Particules en coordonnées 16.16 de l'écran 640 de l'original, centre de perspective (320, 200) ;
   types (fl & 7) : 1 étincelle, 2 comète (éclate en 120 étincelles), 3 bombe (éclate en 8 comètes) ;
   fl & 8 : 2 × 2 points ; & 0x10 : scintille en fin de vie ; (fl & 0x1E0) >> 5 : rampe de 16 couleurs. */
static unsigned fw_rnd(Game *g, unsigned n)          /* 0x6E7B2 : hasard 16 bits à part */
{
    g->fw.seed = (uint16_t)(g->fw.seed * 0x24A1 + 0x24DF);
    return n ? g->fw.seed % (uint16_t)n : 0;
}

static void fw_sfx(Game *g, int id, int once) { if (g->music && !g->paused) music_sfx(g->music, id, once); }

static void fw_compact(Game *g)                       /* 0x6E673 (la boucle va jusqu'à n inclus) */
{
    int k = 0;
    for (int i = 0; i <= g->fw.n && i < 1001; i++) {
        if (!g->fw.fl[i]) continue;
        g->fw.x[k] = g->fw.x[i]; g->fw.y[k] = g->fw.y[i]; g->fw.z[k] = g->fw.z[i];
        g->fw.vx[k] = g->fw.vx[i]; g->fw.vy[k] = g->fw.vy[i]; g->fw.vz[k] = g->fw.vz[i];
        uint16_t f = g->fw.fl[i]; g->fw.fl[i] = 0; g->fw.fl[k] = f;
        g->fw.life[k] = g->fw.life[i];
        k++;
    }
    g->fw.n = k;
}

static int fw_add(Game *g, int32_t x, int32_t y, int32_t z, int p, uint16_t fl)   /* 0x6E4BA */
{
    if (g->fw.n >= 999) return 0;
    int n = g->fw.n, a, b, c;
    g->fw.x[n] = x; g->fw.y[n] = y; g->fw.z[n] = z;
    do { a = (int)fw_rnd(g, (unsigned)(p * 2) & 0xFFFF) - p; b = (int)fw_rnd(g, (unsigned)(p * 2) & 0xFFFF) - p; c = (int)fw_rnd(g, (unsigned)(p * 2) & 0xFFFF); }
    while (p * p < a * a + b * b);
    g->fw.vx[n] = (int16_t)a; g->fw.vy[n] = b; g->fw.vz[n] = (int16_t)(c - p);
    g->fw.life[n] = (int32_t)fw_rnd(g, 7) + 0x19;
    g->fw.n++; g->fw.fl[n] = fl; g->fw.active++;
    return 1;
}

static void fw_explode(Game *g, int32_t x, int32_t y, int count, int p)   /* 0x6E5FD */
{
    int col = (int)fw_rnd(g, 0x40) * 8 + 1;
    fw_sfx(g, 0x1B + (int)fw_rnd(g, 3), 0);
    for (int k = 0; k < count; k++) fw_add(g, x, y, 0, p, (uint16_t)col);
}

static void fw_burst(Game *g, int32_t x, int32_t y, int p, int count)     /* 0x6D55D : 8 comètes */
{
    if (g->fw.n >= 0x3E3 - count) return;
    for (int k = 0; k < count; k++) {
        int n = g->fw.n;
        g->fw.x[n] = x; g->fw.y[n] = y; g->fw.z[n] = 0;
        g->fw.vx[n] = (int16_t)(((int)fw_rnd(g, (unsigned)(p * 2) & 0xFFFF) - p) * 4);
        g->fw.vy[n] = ((int)fw_rnd(g, (unsigned)(p * 2) & 0xFFFF) - p) * 4;
        g->fw.vz[n] = (int16_t)(((int)fw_rnd(g, (unsigned)(p * 2) & 0xFFFF) - p) * 4);
        g->fw.life[n] = (int32_t)fw_rnd(g, 10) + 0x1E;
        g->fw.n++; g->fw.fl[n] = 2; g->fw.active++;
    }
    fw_sfx(g, 0x1B, 0);
}

static void fw_launch(Game *g)                        /* 0x6D6A8 : bombe (1 fois sur 4) ou comète, du bas de l'écran */
{
    int r = (int)fw_rnd(g, 1000), n = g->fw.n;
    if (fw_rnd(g, 4) == 0 || n > 0x3E4) {
        if (n >= 800) return;
        int a = (int)fw_rnd(g, (unsigned)(r + 1000) * 4);
        int32_t vy = -((int32_t)fw_rnd(g, 10000) + 45000);
        int c = (int)fw_rnd(g, (unsigned)(r + 1000) * 2);
        g->fw.x[n] = ((int32_t)fw_rnd(g, 4) + 0x13E) << 16;
        g->fw.y[n] = ((int32_t)fw_rnd(g, 4) + 0x18E) << 16;
        g->fw.z[n] = 0; g->fw.vx[n] = (int16_t)((a - (r + 1000)) * 2); g->fw.vy[n] = vy; g->fw.vz[n] = (int16_t)(c - r);
        g->fw.life[n] = (int32_t)fw_rnd(g, 10) + 0xF;
        g->fw.n++; g->fw.fl[n] = 3;
    } else {
        g->fw.x[n] = 0x140 << 16;
        g->fw.y[n] = (400 - (int32_t)fw_rnd(g, 100)) << 16;
        g->fw.z[n] = 0;
        g->fw.vx[n] = (int16_t)(((int)fw_rnd(g, (unsigned)(r + 1000) * 4) - (r + 1000)) * 2);
        g->fw.vy[n] = -((int32_t)fw_rnd(g, 10000) + 45000);
        g->fw.vz[n] = (int16_t)((int)fw_rnd(g, (unsigned)(r + 1000) * 2) - r);
        g->fw.life[n] = (int32_t)fw_rnd(g, 10) + 0xF;
        g->fw.n++; g->fw.fl[n] = 2;
    }
    g->fw.active++;
    fw_sfx(g, 0x20, 1);
}

static int fw_move(Game *g)                           /* 0x6DEF3 : vitesse ×16, pesanteur 0x80 ; renvoie 1 si une comète a éclaté */
{
    int exploded = 0;
    for (int i = 0; i < g->fw.n; i++) {
        if (g->fw.fl[i]) {
            g->fw.x[i] += g->fw.vx[i] * 16; g->fw.y[i] += g->fw.vy[i] * 16;
            g->fw.vy[i] += 0x80; g->fw.z[i] += g->fw.vz[i] * 16;
        }
        int t = g->fw.fl[i] & 7;
        if (t == 1) { if (--g->fw.life[i] < 1) { g->fw.fl[i] = 0; g->fw.active--; } }
        else if (t == 2) {
            if (--g->fw.life[i] < 1) {
                g->fw.fl[i] = 0; g->fw.active--;
                int32_t ex = g->fw.x[i], ey = g->fw.y[i];
                fw_compact(g);                         /* tel quel : tassé en pleine boucle */
                fw_explode(g, ex, ey, 0x78, 0x2000);
                exploded = 1;
            } else {
                int32_t x = g->fw.x[i], y = g->fw.y[i], z = g->fw.z[i];
                if (fw_rnd(g, 2) == 0 && fw_add(g, x, y + ((int32_t)fw_rnd(g, 6) << 16), z, 1000, 0x21)) g->fw.life[g->fw.n - 1] = 10;
                if (fw_add(g, x, y + ((int32_t)fw_rnd(g, 6) << 16), z, 1000, 0x21)) g->fw.life[g->fw.n - 1] = 10;
            }
        } else if (t == 3) {
            if (--g->fw.life[i] < 1) { g->fw.fl[i] = 0; g->fw.active--; fw_burst(g, g->fw.x[i], g->fw.y[i], 2000, 8); }
            else {
                int32_t x = g->fw.x[i], y = g->fw.y[i], z = g->fw.z[i];
                for (int k = 0; k < 6; k++)
                    if (fw_add(g, x, y + ((int32_t)fw_rnd(g, 6) << 16), z, 1000, 0x31)) g->fw.life[g->fw.n - 1] = (int32_t)fw_rnd(g, 8) + 10;
            }
        }
    }
    return exploded;
}

/* 0x6D9D8 : perspective (0x400 − z >> 15) autour de (320, 200) dans l'écran 640 × 401 de l'original, puis rapporté à la vue
   du remake (dont la taille suit la fenêtre) */
static void fw_draw(Game *g)
{
    Surface8 *fb = &g->fb;
    for (int i = 0; i < g->fw.n; i++) {
        uint16_t f = g->fw.fl[i];
        if (!f) continue;
        int s = 0x400 - (g->fw.z[i] >> 15); if (s < 1) s = 1;
        int dx = (int16_t)((s * ((int16_t)(g->fw.x[i] >> 16) - 0x140)) >> 10), dy = (int16_t)((s * ((int16_t)(g->fw.y[i] >> 16) - 200)) >> 10);
        int sx = (dx + 0x140) * fb->w / 640, sy = (dy + 200) * fb->h / 401, life = g->fw.life[i];
        if (!(f & 0x10) || life > 6) {
            int lv = f == 2 ? 13 : ((0x20 - life) >> 1) + 3;
            if (lv > 15) lv = 15;
            if (lv < 0) lv = 0;
            int c = ((f & 0x1E0) >> 5) * 16 + lv + 1;
            if (!(f & 8)) wplot(fb, sx, sy, c);
            else {
                if ((life & 3) != 3) wplot(fb, sx, sy, c);
                if ((life & 3) != 2) wplot(fb, sx + 2, sy, c);
                if ((life & 3) != 1) wplot(fb, sx + 2, sy + 2, c);
                if ((life & 3) != 0) wplot(fb, sx, sy + 2, c);
            }
        } else if (life & 1) wplot(fb, sx, sy, 0xF1);
    }
}

/* 0x6D508 : à chaque image tant que P+0x77 = 1 */
static void render_fireworks(Game *g)
{
    if (g->w.park.fw != 1 || g->screen != SCREEN_GAME) return;
    if (!g->fw.on) {                                  /* 0x6D4B7 */
        if (!g->fw.seed) g->fw.seed = 0x30F5;
        g->fw.n = g->fw.active = 0; memset(g->fw.fl, 0, sizeof g->fw.fl);
        fw_launch(g); g->fw.on = 1;
    }
    if (!g->paused) {
        int launched = 0;                              /* 0x6D985 */
        if (fw_rnd(g, 1000) > 0x3CA) { fw_launch(g); launched = 1; }
        if (g->fw.n - g->fw.active > 400) fw_compact(g);
        if (launched) fw_sfx(g, 0x1B, 1);
        if (fw_move(g) && !launched) fw_sfx(g, 0x20, 1);
    }
    fw_draw(g);
}

/* touche F (0x14521) : bascule P+0x77 ; allumage → P+0x78 = horloge et 0x6D4B7, extinction → −1 */
static void toggle_fireworks(Game *g)
{
    Park *p = &g->w.park;
    p->fw = !p->fw;
    if (p->fw) { p->fw_start = (int32_t)g->w.clock; g->fw.on = 0; toast(g, "Fireworks! (5 per tick, visitors love them)"); }
    else { p->fw_start = -1; g->fw.on = 0; toast(g, "Fireworks stopped"); }
}

static void tut_draw_world(Game *g);
static int vues_x = -1, vues_w;                     /* titre « Vues » de la barre des menus (amélioration) */
/* Amélioration « Vues » : une statistique par case, de 0 (mauvais) à 100 (bon), −1 = rien à montrer.
   Dessinée dans l'image du jeu (palette d'origine, trame d'un point sur deux) : aucune commande de dessin en plus. */
enum { HV_NONE, HV_HAPPY, HV_FOOD, HV_DRINK, HV_CROWD, HV_DIRT, HV_QUEUE, HV_WEAR, HV__N };
static const char *const HV_NAME[HV__N] = { "None", "Visitor happiness", "Hunger", "Thirst", "Crowding",
                                            "Path litter", "Queue waits", "Ride wear" };
static int8_t heat_val[MAP_H][MAP_W];
static uint8_t heat_pal[5];

/* the last tile of a row whose left edge is not past x */
static int row_right(const World *w, int ty, int x)
{
    int tx = (x + w->camx - ty * 8) / 24;
    return tx > MAP_W - 1 ? MAP_W - 1 : tx;
}

static void render_world(Game *g)
{
    Surface8 *fb = &g->fb;
    World *w = &g->w;
    if (g->music_state != 0) g->music_state = -1;          /* 0x1B837 */
    int mood_done = 0;                                     /* 0xD6630, remis à 0 à chaque image (0x1B86C) */
    surf_fill(fb, g->c_black);
    int ty0 = w->camy / 16 - 2, ty1 = (w->camy + WORLD_H) / 16 + 8;
    if (ty0 < 0) ty0 = 0;
    if (ty1 > MAP_H) ty1 = MAP_H;
    /* 0x1B837 : chaque rangée se dessine de droite à gauche (x décroissant), sol puis objets */
    for (int ty = ty0; ty < ty1; ty++)
        for (int tx = row_right(w, ty, WORLD_W + 8); tx >= 0; tx--) {
            int sx, sy; tile_origin(g, tx, ty, &sx, &sy);
            if (sx < -40) break;
            const Tile *t = &w->map[ty][tx];
            int id = ground_sprite(g, t->type);
            spr_draw(fb, &g->blk, id, sx, sy + 16 - g->blk.e[id].h);
            if (t->flags & TF_ONEWAY)             /* 0x1BB7A : bit 5 → flèche, anim 0x4AE/2 + sens, à (+16, +8) */
                draw_anim_tile(g, anim_first(&g->anim, 0x4AE / 2 + (t->flags >> 6)), tx, ty);
            if (t->flags & TF_DIRT) {             /* 0x1BB8A : déchet n° k (bits 0-2) = anim 0x252/2 + k, posé à un endroit
                                                    propre à la case : x + (case + type + 16k) % 24, y + (case + 16k) % 16 */
                int idx = ty * MAP_W + tx;
                for (int k = 0; k < 3; k++)
                    if (t->flags & (1 << k))
                        anim_draw(fb, &g->spr, &g->anim, anim_first(&g->anim, 0x252 / 2 + k),
                                  sx + (idx + t->type + k * 16) % 24, sy + (idx + k * 16) % 16);
            }
        }

    /* aperçu de construction */
    if (g->hover_tx >= 0 && g->screen == SCREEN_GAME) {
        Sim *s = &g->sim;
        if (g->tool == TOOL_ITEM && g->tool_def >= 0) {
            const ItemDef *d = &g->defs[g->tool_def];
            if (d->kind == ITEM_RIDE) {
                int ax, ay; ride_anchor(g, d->model, g->hover_tx, g->hover_ty, &ax, &ay);
                const RideModel *m = &g->rules.ride[d->model];
                int ok = ride_fits(s, d->model, ax, ay) && w->park.money - w->park.committed >= def_cost(g, d);
                int trk = m->mode == 4 || m->mode == 6 || m->mode == 28;
                /* l'attraction elle-même est dessinée sous le curseur (fin du rendu) ; cases en rouge si la pose est impossible */
                (void)ok; (void)trk;                     /* butte et image : fin du rendu */
                if (m->mode == 4 || m->mode == 6 || m->mode == 28) {   /* station à circuit : entrée et sortie font partie de la station */
                    int o = (w->track_orient + 2) & 3, se = g->rules.st_exit[o];
                    outline(g, ax + DX[o], ay + DY[o], (g->frame_count & 8) ? g->c_green : g->c_white);
                    outline(g, ax + (se == -1 ? -1 : se == 1 ? 1 : 0), ay + (se == 64 ? 1 : se == -64 ? -1 : 0), g->c_yellow);
                }
            } else if (d->kind == ITEM_SHOP) {
                const ShopModel *m = &g->rules.shop[d->model];
                (void)m;                                 /* butte et image : fin du rendu */
            } else outline(g, g->hover_tx, g->hover_ty, g->c_white);
        } else if (g->tool == TOOL_DOOR && w->placing) {
            /* 0x193FD / 0x19A9E : l'entrée puis la sortie suivent le curseur, le clic les fige */
            int x, y, d;
            door_hover(s, w->placing, g->hover_tx, g->hover_ty);
            if (door_candidate(s, w->placing, g->hover_tx, g->hover_ty, &x, &y, &d)) outline(g, x, y, w->place_step == 1 ? g->c_green : g->c_yellow);
        } else if (g->tool == TOOL_BULLDOZE) outline(g, g->hover_tx, g->hover_ty, g->c_red);
        else if (g->tool == TOOL_TRACK) outline(g, g->hover_tx, g->hover_ty, g->c_yellow);
    }
    int track_mode(Game *g, int r);
    {   /* station à circuit choisie (ou en cours de voie) : case devant l'entrée (vert, à relier par une file) et sortie (jaune) */
        int r = g->selected;
        if (g->tool == TOOL_TRACK && g->track_ride > 0) r = g->track_ride;
        if (r > 0 && r < MAX_OBJ && w->o[r].cls == CL_RIDE && track_mode(g, r) && w->o[r].door > 0) {
            const Obj *dr = &w->o[w->o[r].door];
            outline(g, dr->ax + DX[dr->dir & 3], dr->ay + DY[dr->dir & 3], (g->frame_count & 8) ? g->c_green : g->c_white);
            if (w->o[r].exitdoor) outline(g, w->o[r].bx, w->o[r].by, g->c_yellow);
        }
    }
    if (g->pince > 0 && w->o[g->pince].cls == CL_STAFF) {      /* pince : l'employé suit la souris, à la taille du monde */
        if (!LEGACY && g->hover_tx >= 0) outline(g, g->hover_tx, g->hover_ty, pince_ok(g, g->hover_tx, g->hover_ty) ? g->c_green : g->c_red);
        const Obj *o = &w->o[g->pince];
        int mx = PINCE_WX, my = PINCE_WY;
        if (o->frame > 0 && o->frame < g->anim.nfra) anim_draw(&g->fb, &g->spr, &g->anim, o->frame, mx, my + g->anim.fra[o->frame].h);
    }
    if (cur_sel(g) > 0 && w->o[cur_sel(g)].cls == CL_STAFF
        && (w->o[cur_sel(g)].state == S_CLN_SHOW || w->o[cur_sel(g)].state == S_CLN_EDIT)) {
        /* 0x64940 : la tournée du nettoyeur désigné, case par case ; le point visé clignote ; en tracé, la case
           sous le curseur est marquée (rouge si on ne peut pas y poser de point) */
        const Obj *o = &w->o[cur_sel(g)];
        static int16_t rt[512];
        int n = staff_route_path(&g->sim, cur_sel(g), rt, 512);
        for (int k = 0; k < n; k++) outline(g, rt[k] % 64, rt[k] / 64, g->c_white);
        for (int k = 0; k < 8 && o->route[k] != -1; k++)
            outline(g, o->route[k] % 64, o->route[k] / 64, k == o->rt_j && (g->frame_count & 8) ? g->c_white : g->c_yellow);
        if (o->state == S_CLN_EDIT && g->hover_tx >= 0)
            outline(g, g->hover_tx, g->hover_ty, (props_at(&g->sim, g->hover_tx, g->hover_ty) & 0x1A) ? g->c_green : g->c_red);
    }
    if (g->selected > 0) {
        const Obj *o = &w->o[g->selected];
        if (o->cls == CL_RIDE) {
            const RideModel *m = &g->rules.ride[o->model];
            for (int k = 0; k < m->ntiles; k++) outline(g, o->ax + m->tdx[k], o->ay + m->tdy[k], g->c_white);
        } else if (o->cls == CL_SHOP) {
            const ShopModel *m = &g->rules.shop[o->model];
            for (int k = 0; k < m->ntiles; k++) outline(g, o->ax + m->tdx[k], o->ay + m->tdy[k], g->c_white);
        }
    }

    /* the objects of every row, in one pass: a list a row, in the order of their numbers */
    static int16_t rowobj[MAX_OBJ], rowfirst[MAP_H + 1], rownext[MAX_OBJ];
    memset(rowfirst, 0, sizeof rowfirst);
    for (int i = MAX_OBJ - 1; i > 0; i--) {
        if (w->o[i].cls == CL_FREE) continue;
        int r = w->o[i].y >> 8;
        if (r >= ty0 && r < ty1) { rownext[i] = rowfirst[r]; rowfirst[r] = (int16_t)i; }
    }
    if (g->tiny) { anim_tiny_dx = 3; anim_tiny_dy = 4; }      /* Maj + T : 0xD6640 = 3, 0xD6642 = 4, 0xD667C = 8 */
    for (int ty = ty0; ty < ty1; ty++) {
        for (int tx = row_right(w, ty, WORLD_W + 30); tx >= 0; tx--) {
            const Tile *t = &w->map[ty][tx];
            int sx, sy; tile_origin(g, tx, ty, &sx, &sy);
            if (sx < -60) break;
            if (t->decor) spr_draw(fb, &g->blk, t->decor, sx, sy + 16 - g->blk.e[t->decor].h);
            if (t->dmodel) draw_anim_tile(g, anim_first(&g->anim, g->rules.decor[t->dmodel - 1].anim), tx, ty);
        }
        /* objets de la rangée : règle de 0x1C22A / 0x1C90B (origine de la case + sous-position),
           case par case de droite à gauche comme le sol */
        int nro = 0;
        /* 0x1B837 : chaque case de la rangée, de droite à gauche, dessine la chaîne de ses objets (0x1C22A) ; les pièces
           de voie sont des objets de la case comme les autres (posées avant les voitures, donc dessinées avant elles) */
        for (int i = rowfirst[ty]; i; i = rownext[i]) rowobj[nro++] = (int16_t)i;
        for (int a = 1; a < nro; a++) {          /* tri stable par x de case décroissant */
            int16_t v = rowobj[a]; int b = a - 1, kx = w->o[v].x >> 8;
            while (b >= 0 && (w->o[rowobj[b]].x >> 8) < kx) { rowobj[b + 1] = rowobj[b]; b--; }
            rowobj[b + 1] = v;
        }
        for (int ri = 0; ri < nro; ri++) {
            int i = rowobj[ri];
            const Obj *o = &w->o[i];
            int px, py; obj_screen(g, o, &px, &py);
            switch (o->cls) {
            case CL_GATE: {
                /* 0x1F8F8 : +0x0A du portail = n° d'animation. État 6 (barrières) : origine + (12 + 4, 8),
                   parc fermé : 319 si +0x0A = 319, sinon 544 ; ouvert : 317 si +0x0A = 319, sinon 318.
                   Autres états : MSTA[+0x0A] à (12 + 7, 15). */
                int ox, oy; tile_origin(g, o->x >> 8, o->y >> 8, &ox, &oy);
                int a = o->frame;
                if (o->state == 6) {
                    a = w->park.open ? (o->frame == 319 ? 317 : 318) : (o->frame == 319 ? 319 : 544);
                    ox += 16; oy += 8;
                } else { ox += 19; oy += 15; }
                if (a > 0) anim_draw(fb, &g->spr, &g->anim, anim_first(&g->anim, a), ox, oy);
                if (o->state == 6 && o->frame == 319 && g->screen == SCREEN_GAME) gate_marquee(g, ox + 14, oy - 50);
                break;
            }
            case CL_RIDE: {
                /* 0x1D87A : la première attraction en marche dessinée (ou la sélectionnée) qui a un morceau */
                if (o->phase != 0 && g->rules.ride[o->model].music && !g->w.neg.kind &&   /* négociation : écran à part, sans la vue */
                    (g->music_state != 1 || g->selected == i)) { g->music_ride = i; g->music_state = 1; }
                /* secousses quand l'usure atteint la fiabilité (0x1D87A : y += (horloge & 3) − 1) */
                int shake = o->wear >= w->r_rel[o->model] ? (w->clock & 3) - 1 : 0;
                /* 0x1D87A : origine de la case + (24 × sous-x / 256 + sous-y / 32, sous-y / 16), comme les autres objets
                   (obj_screen) ; relu le 20/11 */
                if (o->state == 0x24) {               /* 0x1D87A : château qui s'envole (0x66976) : 1er élément agrandi de
                                                         (taille + 10 × +0xB1) / taille (repère VGA, 5 ici), y − hauteur +0x5F / 4 */
                    if (o->frame > 0 && o->frame < g->anim.nfra) {
                        int fw = g->anim.fra[o->frame].w, fh = g->anim.fra[o->frame].h, gr = 5 * (o->fly_s1 & 255);
                        if (fw && fh) anim_draw_scaled1(fb, &g->spr, &g->anim, o->frame, px, py - ((uint16_t)o->fly_z >> 2), fw + gr, fh + gr);
                    }
                    break;
                }
                draw_ride_frame(g, o, o->frame, px, py + shake);
                if (o->wear >= w->r_rel[o->model]) {   /* 0x1D87A : fumée R+0x8E (animation 0x2CE / 2 posée à la construction),
                                                          image suivante sauf une fois sur (2 × fiabilité − usure) */
                    Obj *wo = &w->o[i];
                    if (wo->lp_anim <= 0) wo->lp_anim = (int16_t)anim_first(&g->anim, 0x2CE / 2);
                    int n = 2 * w->r_rel[o->model] - o->wear;
                    if (n < 2 || w->clock % (uint32_t)n != 0) wo->lp_anim = (int16_t)anim_next(&g->anim, wo->lp_anim);
                    if (wo->lp_anim > 0) anim_draw(fb, &g->spr, &g->anim, wo->lp_anim, px, py + shake);
                }
                if (g->rules.ride[o->model].mode == 30) {   /* 0x1D87A : spectacle, décor R+0x87 puis numéro R+0x89 */
                    if (o->stage_frame > 0) anim_draw(fb, &g->spr, &g->anim, o->stage_frame, px, py + shake);
                    if (o->phase && o->phase != 4 && o->show_frame > 0) anim_draw(fb, &g->spr, &g->anim, o->show_frame, px, py + shake);
                }
                break;
            }
            case CL_BARRIER:                      /* 0x1F8F8 état 2 : à la sous-position, comme les autres objets */
                anim_draw(fb, &g->spr, &g->anim, o->frame, px, py);
                break;
            case CL_SHOP: case CL_TOILET: case CL_DOOR:
                if (o->cls != CL_SHOP) {          /* 0x1C5E9 / 0x1C22A : origine de la case + (12 + 7, 15) */
                    int ox, oy; tile_origin(g, o->x >> 8, o->y >> 8, &ox, &oy);
                    px = ox + 19; py = oy + 15;
                }
                anim_draw(fb, &g->spr, &g->anim, o->frame, px, py);
                if (o->cls == CL_DOOR) door_sign(g, o, px, py);
                if (o->cls == CL_SHOP) {
                    const ShopModel *sm = &g->rules.shop[o->model];
                    /* 0x35xxx : à la pose, +0x5F = 1re image de l'animation de service (+0x28) : le vendeur est
                       toujours dessiné (0x1ECD6), et s'anime pendant un service */
                    int sf = o->serv_frame ? o->serv_frame : sm->serv ? anim_first(&g->anim, sm->serv) : 0;
                    if (sf) anim_draw(fb, &g->spr, &g->anim, sf, px, py);
                    /* 0x1ECD6 : marchandise du modèle (+0x67 ≠ −1) épuisée → panneau (animation 0x49C / 2) */
                    if (sm->stock >= 0 && sm->stock < NSTOCK && w->park.stock[sm->stock].qty == 0)
                        anim_draw(fb, &g->spr, &g->anim, anim_first(&g->anim, 0x49C / 2), px, py);
                }
                break;
            case CL_PEEP: case CL_STAFF: case CL_INTRUDER: case CL_FX:
                if (o->tile < 0) break;
                if (o->cls == CL_STAFF && o->state == S_HELD) break;   /* tenu par la pince : il n'est plus à sa place */
                if (o->cls == CL_STAFF && (o->state == S_CLN_TOILET || o->state == 0x20)) break;   /* 0x1E9A7 : états absents de sa table
                   (0x1E9B3 : 0x20, 0x28, 0x2A…) → pas dessiné ; 0x28 = nettoyeur dans les toilettes */
                /* 0x1E9A7 : mécanicien aux états 12, 14, 16 (arrivée, réparation, fin), +0x20 nul ou multiple de 5
                   → HAMMER (0x80FE0(0, 0x16), pas s'il joue déjà) */
                if (o->cls == CL_STAFF && (o->state == S_MEC_ARRIVE || o->state == S_MEC_REPAIR || o->state == S_MEC_DONE)
                    && o->since % 5 == 0 && g->music && !g->paused) snd_fb(g, 0x16, 1, px, py);
                if (o->cls == CL_PEEP && o->state == P_GAME) break;   /* 0x1C9EE : l'état 0x16 (il joue au stand) n'est pas dans la
                   table du dessin des visiteurs → pas dessiné, comme en attraction (0x0E) ou dans le bus (0x1C) */
                if (o->cls == CL_PEEP && o->state == P_TOILET) {   /* 0x1CE36 : état 78, +0x14 = 1 → FLUSH (pas s'il joue déjà) */
                    if (o->timer == 1 && g->music && !g->paused) snd_fb(g, SFX_FLUSH, 1, px, py);
                    break;
                }
                if (o->cls == CL_PEEP && (o->state == P_FLY || o->state == P_FLY2 || o->state == P_FLY3)) py -= o->state == P_FLY ? o->fly_z / 2 : o->fly_z / 4;   /* 0x1D4C6 : z/2 ; 0x1D5C5 : z/4, puis agrandi (plus bas) */
                if (o->cls == CL_PEEP && o->umbrella && (w->weather & 7))   /* 0x1D037 : parapluie (animation 0x46C / 2) avant le visiteur */
                    anim_draw(fb, &g->spr, &g->anim, anim_first(&g->anim, 0x46C / 2), px, py);
                if (o->cls == CL_PEEP && (o->state == P_FLY2 || o->state == P_FLY3) && o->fly_s1 > 0
                    && o->frame > 0 && o->frame < g->anim.nfra) {   /* 0x1D5C5 → 0x67182 : agrandi de 10 × +0xB1 points */
                    const AnimFrame *fr = &g->anim.fra[o->frame];
                    anim_draw_scaled(fb, &g->spr, &g->anim, o->frame, px, py, fr->w + 10 * o->fly_s1, fr->h + 10 * o->fly_s1);
                } else {
                    int df = o->frame;
                    /* Correction (thème OpenTP seulement) : la recherche « personnel » fait monter la vitesse
                       +0x13 des employés jusqu'à 0x80 (0x53F13, sans plafond) ; 0x62FEA et les autres marches remettent
                       la marche à sa 1re image à chaque case, donc à 4 tops ou moins par case les jambes ne bougent
                       plus (glissade). On dessine alors le cycle de marche selon l'horloge (une image tous les 4 tops) ;
                       la simulation n'est pas touchée, le mode Legacy reste celui de 1994. */
                    if (!LEGACY && o->cls == CL_STAFF && o->speed > 16 && o->type >= 0 && o->type < MAX_STAFF_TYPES
                        && g->rules.staff[o->type].walk > 0 && o->anim == g->rules.staff[o->type].walk + (o->dir & 3)) {
                        int f0 = anim_first(&g->anim, o->anim), n = 1;
                        for (int f = anim_next(&g->anim, f0); f > 0 && f != f0 && n < 32; f = anim_next(&g->anim, f)) n++;
                        df = f0;
                        for (int k = (int)((w->clock >> 2) + (uint32_t)i) % n; k > 0; k--) df = anim_next(&g->anim, df);
                    }
                    anim_draw(fb, &g->spr, &g->anim, df, px, py);
                }
                if (o->cls == CL_PEEP && o->owned) {   /* 0x1D087 : objets possédés (+0x52), un par bit, animation 0xB53A2[bit]
                                                          avancée de (+0x8C % 4) images ; +0x8C monte tous les 8 tops */
                    int ph = (o->carry_anim + (int)(w->clock >> 3)) & 3;
                    for (int k = 0; k < 16; k++) {
                        if (!(o->owned & (1u << k)) || !g->rules.own_anim[k]) continue;
                        int f = anim_first(&g->anim, g->rules.own_anim[k]);
                        for (int j = ph; j > 0 && f > 0; j--) { int nf = anim_next(&g->anim, f); if (nf <= 0) break; f = nf; }
                        if (f > 0) anim_draw(fb, &g->spr, &g->anim, f, px, py);
                    }
                }
                if (o->cls == CL_PEEP && o->state == P_BACK && o->cash && g->music && !g->paused)
                    snd_fb(g, SFX_CASH, 1, px, py);   /* 0x1CE56 : état 24 et +5 & 1 → CASH (pas s'il joue déjà) */
                /* 0x1CE75 : état 26 (pause, bulle), visiteur choisi (0xD6678), un seul par image (0xD6630, remis à 0 par
                   0x1B837) → son d'humeur 0x80FE0 : bonheur < 0 → 0xB4C9A[type] (11 GRPBOO1), < seuil « content » (K+0)
                   → 0xB4CAA (10 GRPBOO), sinon 0xB4CBA (2 GIGGLE / 5 LAUGH selon le type) */
                if (o->cls == CL_PEEP && o->state == P_PAUSE && i == cur_sel(g) && g->music && !g->paused && !mood_done) {
                    int t = o->type & 7;
                    uint32_t a = o->happy < 0 ? 0xB4C9A : o->happy < w->park.happy_hi ? 0xB4CAA : 0xB4CBA;
                    snd_fb(g, (int16_t)(g->rules.tab[a - 0xB0000 + 2 * t] | g->rules.tab[a - 0xB0000 + 2 * t + 1] << 8), 1, px, py);
                    mood_done = 1;
                }
                /* 0x1CF1B : états 8 et 26, premier pas (+0x14 = 1) sur une case sale (déchets ≥ 4 : +3 & 4) → 0x26 (HURRAY) */
                if (o->cls == CL_PEEP && (o->state == P_WALK || o->state == P_PAUSE) && o->steps == 1 && g->music && !g->paused
                    && in_map(o->x >> 8, o->y >> 8) && (w->map[o->y >> 8][o->x >> 8].flags & 4))
                    snd_fb(g, 0x26, 1, px, py);
                if (o->cls == CL_PEEP && o->bubble_timer > 0) anim_draw(fb, &g->spr, &g->anim, o->bubble_frame, px, py);
                /* 0x1D1BA..0x1D270 : avec l'outil 8 (désigner), souris SUR le visiteur (x ± largeur / 2 de l'image, y entre
                   y − hauteur et y) et délai +0x8B écoulé → +5 |= 0x40 (bulle et pause au prochain choix). Le remake prenait
                   « visiteur dans la vue » : des bulles partout. */
                if (o->cls == CL_PEEP && o->pause_cd <= 0 && g->tool == TOOL_NONE && (g->lg_tool == 8 || (!LEGACY && g->lg_tool == 0)) && !g->pince
                    && o->frame >= 0 && o->frame < g->anim.nfra) {
                    int mx, my; mouse_world(g, &mx, &my);
                    const AnimFrame *fr = &g->anim.fra[o->frame];
                    int hw = fr->w / 2;
                    if (mx >= px - hw && mx < px + hw && my >= py - fr->h && my < py) w->o[i].seen = 1;
                }
                break;
            case CL_CAR: {                    /* 0x1DD27 : animation = fiche de la pièce [+5 + 2 × sens] ; calage relu (origine de la case + sous-position, comme obj_screen) */
                if (o->state == 12) break;        /* dans un looping : dessinée par la pièce (0x1FEB5) */
                if (o->state == 0x20) {           /* 0x1DD27 état 0x20 (déraillée) : image fixe MSTA[0x3C2 / 2] si l'attraction
                                                     est le modèle de nom 0xDB, sinon MSTA[0x146 / 2], sans passagers,
                                                     remontée de la hauteur de chute +0x98 */
                    int rm = o->link > 0 && w->o[o->link].cls == CL_RIDE ? w->o[o->link].model : -1;
                    int a = rm >= 0 && g->rules.ride[rm].lang == 0xDB ? 0x3C2 / 2 : 0x146 / 2;
                    draw_car_frame(g, anim_first(&g->anim, a), px, py - o->fall / 2, 0, 1);
                    break;
                }
                int t = track_at(&g->sim, o->x >> 8, o->y >> 8);
                if (!t) break;
                const Obj *pc = &w->o[t];
                /* 0x1DD27 : y − sous-x × fiche[+0x12] / 256 − sous-y × fiche[+0x13] / 256 + fiche[+0x14] − hauteur × 24
                   (coordonnées SVGA ; divisées par 2 ici) */
                const uint8_t *rec = g->rules.trk_rec[pc->type & 3][pc->shape2 >= 0 && pc->shape2 < 24 ? pc->shape2 : 0];
                int a = rec[5 + 2 * (o->dir & 3)] | rec[6 + 2 * (o->dir & 3)] << 8;
                int dy = -((o->x & 255) * (int8_t)rec[0x12] >> 8) - ((o->y & 255) * (int8_t)rec[0x13] >> 8) + (int8_t)rec[0x14];
                dy = pc->type == 3 ? dy / 2 - 12 : dy / 2 - pc->height * 12;   /* monorail : −0x18 au lieu de la hauteur */
                if (o->link > 0 && w->o[o->link].wear > w->r_rel[w->o[o->link].model]) dy -= (rand() & 3) >> 1;   /* 0x1DD27 : tremblement 0..3 px SVGA si usure > fiabilité */
                if (a > 0 && a < g->anim.nstart) draw_car_frame(g, anim_first(&g->anim, a), px, py + dy, o->head, pc->type == 3 && o->state != 0x22);
                /* 0x1DD27 : bruit de la pièce (+0x15 + sens) tant que la voiture roule, une fois à la fois */
                {   /* 0x1DD27 : une fois par pièce (+0x20 de la voiture) : on retient la case où le son a été joué,
                       sinon le bruit, relancé à chaque image dès qu'il se termine, tourne en boucle */
                    static int16_t snd_tile[MAX_OBJ];   /* (2 bytes an object) */
                    int id = rec[0x15 + (o->dir & 3)];
                    if (o->state == 10 && id && snd_tile[i] != o->tile && g->music && !g->paused && px > -32 && px < g->fb.w + 32 && py > -32 && py < g->fb.h + 32) {
                        snd_fb(g, id, 1, px, py); snd_tile[i] = (int16_t)o->tile;
                    }
                }
                break;
            }
            case CL_TRACK:                    /* 0x1F205 */
                draw_track(g, o);
                break;
            case CL_BUS:
                if (o->state != BUS_ABSENT) draw_bus(g, o);
                break;
            case CL_SIGN: {
                /* 0x1F8F8 état 8 : poteau MSTA[0x158/2] à (+15, +31) de la case, puis pour chaque cible
                   l'élément (case * 4 + sens) de MSTA[0x15A/2] (0x20BEB) */
                /* origine de la case + (15, 31) d'après le code ; vérifié sur les 7 panneaux de SAVE/DEMO.GY
                   (le poteau tombe sur sa case sans le décalage (+8, +48) des autres objets) */
                int bx = px + 19, by = py + 15;
                anim_draw(fb, &g->spr, &g->anim, anim_first(&g->anim, 0x158 / 2), bx, by);
                int f = anim_first(&g->anim, 0x15A / 2);
                for (int k = 0; k < 3; k++) {
                    if (!o->sign_tgt[k] || f <= 0 || f >= g->anim.nfra) continue;
                    int e = g->anim.fra[f].elem;
                    for (int n = k * 4 + o->sign_dir[k]; n > 0 && e > 0 && e < g->anim.nele; n--) e = g->anim.ele[e].next;
                    if (e > 0 && e < g->anim.nele) {
                        const AnimElem *el = &g->anim.ele[e];
                        spr_draw_ex(fb, &g->spr, el->tab_off / 6, bx + el->x, by + el->y, el->flags & 1);
                    }
                }
                break;
            }
            }
        }
    }
    {   /* attraction / boutique à poser : son image suit le curseur, au-dessus du parc */
        if (g->hover_tx >= 0 && g->screen == SCREEN_GAME && g->tool == TOOL_ITEM && g->tool_def >= 0) {
            const ItemDef *d = &g->defs[g->tool_def];
            Obj o; memset(&o, 0, sizeof o);
            /* sol de l'emprise (la petite butte posée à la construction), rangée par rangée, x décroissant */
            if (d->kind == ITEM_RIDE) {
                const RideModel *m = &g->rules.ride[d->model];
                int ax, ay; ride_anchor(g, d->model, g->hover_tx, g->hover_ty, &ax, &ay);
                int trk = m->mode == 4 || m->mode == 6 || m->mode == 28;
                {
                    int ok = ride_fits(&g->sim, d->model, ax, ay) && w->park.money - w->park.committed >= def_cost(g, d);
                    for (int r = -8; r <= 8; r++) for (int c = 8; c >= -8; c--) for (int k = 0; k < m->ntiles; k++) {
                        if (m->tdy[k] != r || m->tdx[k] != c) continue;
                        int tx = ax + c, ty = ay + r, sx, sy; if (!in_map(tx, ty)) continue;
                        tile_origin(g, tx, ty, &sx, &sy); int id = ground_sprite(g, m->ttype[k]);
                        spr_draw(fb, &g->blk, id, sx, sy + 16 - g->blk.e[id].h);
                        if (!ok) outline(g, tx, ty, g->c_red);
                    }
                    int off = m->obj_off, oy = (off + 32) >= 0 ? (off + 32) / 64 : -((-(off + 32) + 63) / 64), ox = off - oy * 64;
                    if (trk) {                             /* station : sortie (case 0xAB) et entrée qui dessine la station */
                        const Rules *R = &g->rules;
                        int orr = (w->track_orient + 2) & 3, se = R->st_exit[orr], sx, sy;
                        int ex = ax + (se == -1 ? -1 : se == 1 ? 1 : 0), ey = ay + (se == 64 ? 1 : se == -64 ? -1 : 0);
                        if (in_map(ex, ey)) { tile_origin(g, ex, ey, &sx, &sy); int id = ground_sprite(g, 0xAB); spr_draw(fb, &g->blk, id, sx, sy + 16 - g->blk.e[id].h); }
                        int an = m->door_kind == 0x26A ? R->st_door[orr] : m->door_kind ? R->door_dir_anim[orr] : 0;
                        if (an) { tile_origin(g, ax, ay, &sx, &sy); anim_draw(fb, &g->spr, &g->anim, anim_first(&g->anim, an), sx + 19, sy + 15); }
                    } else {
                    o.cls = CL_RIDE; o.model = (int16_t)d->model;
                    o.x = (ax + ox) * 256 + m->subx; o.y = (ay + oy) * 256 + m->suby;
                    int px, py; obj_screen(g, &o, &px, &py);
                    draw_ride_frame(g, &o, anim_first(&g->anim, m->an_idle ? m->an_idle : m->icon), px, py);
                    }
                }
            } else if (d->kind == ITEM_SHOP) {
                const ShopModel *m = &g->rules.shop[d->model];
                int ok = shop_fits(&g->sim, d->model, g->hover_tx, g->hover_ty) && w->park.money - w->park.committed >= d->cost;
                for (int r = -8; r <= 8; r++) for (int c = 8; c >= -8; c--) for (int k = 0; k < m->ntiles; k++) {
                    if (m->tdy[k] != r || m->tdx[k] != c) continue;
                    int tx = g->hover_tx + c, ty = g->hover_ty + r, sx, sy; if (!in_map(tx, ty)) continue;
                    tile_origin(g, tx, ty, &sx, &sy); int id = ground_sprite(g, T_SHOP);
                    spr_draw(fb, &g->blk, id, sx, sy + 16 - g->blk.e[id].h);
                    if (!ok) outline(g, tx, ty, g->c_red);
                }
                o.x = g->hover_tx * 256 + 128; o.y = g->hover_ty * 256 + 128;
                int px, py; obj_screen(g, &o, &px, &py);
                anim_draw(fb, &g->spr, &g->anim, anim_first(&g->anim, m->icon), px, py);
            }
        }
    }
    anim_tiny_dx = anim_tiny_dy = 0;
    tut_draw_world(g);
    render_weather(g);
    render_fireworks(g);
}

/* ---------------------------------------------------------- interface */

static void screen_to_tile(const Game *g, int wx, int wy, int *tx, int *ty)
{
    wx += g->w.camx; wy += g->w.camy;
    int y = wy >= 0 ? wy / 16 : (wy - 15) / 16;
    int r = wy - y * 16, lx = wx - 8 * y - r / 2;
    *ty = y; *tx = lx >= 0 ? lx / 24 : (lx - 23) / 24;
}

static const char *lang_nice(Game *g, int group, int k);

/* ============================================================== didacticiel (0x59C85, état 0xBA0F8)
   « Déjà joué ? NON » → étape 0. Chaque étape affiche le texte LANG 25 du même numéro (0x5E2C5, sauf 26) et
   attend une action ; l'original fait clignoter ses icônes et les cases à toucher, le remake fait clignoter
   l'onglet / la vignette / le bouton équivalents et les mêmes cases du parc. Pendant tout le didacticiel,
   l'argent reste celui du départ (J+10 = J+6 à chaque image) et seuls le château mou (attraction 0x14) et le
   stand de glaces (boutique 0x21) sont disponibles ; 600 tops après la fin, tout est rendu. */
enum { TUT_RIDE = 14, TUT_SHOP = 0, TUT_SHARK = 0, TUT_MECH = 1, TUT_CLEANER = 2 };

static int tut_has(Game *g, int x, int y, int bit) { return in_map(x, y) && (g->rules.props[g->w.map[y][x].type] & bit); }

static int tut_obj_at(Game *g, int cls, int x, int y, int type)
{
    for (int i = 1; i < MAX_OBJ; i++) {
        const Obj *o = &g->w.o[i];
        if (o->cls != cls || obj_tx(o) != x || obj_ty(o) != y) continue;
        if (cls == CL_RIDE && o->model != type) continue;
        if (cls == CL_SHOP && o->model != type) continue;
        if (cls == CL_STAFF && o->type != type) continue;
        return i;
    }
    return 0;
}

static int tut_selected(Game *g, int kind, int model)
{
    return g->tool == TOOL_ITEM && g->tool_def >= 0 && g->defs[g->tool_def].kind == kind && g->defs[g->tool_def].model == model;
}

static void tut_tiles(Game *g, int x0, int y0, int x1, int y1) { g->tut_nt = 2; g->tut_tx[0] = x0; g->tut_ty[0] = y0; g->tut_tx[1] = x1; g->tut_ty[1] = y1; }

/* à chaque image de jeu, avant l'interface : surlignages, verrous et passage à l'étape suivante */
static void tut_update(Game *g)
{
    g->tut_tab = g->tut_card = -1; g->tut_gate = 0; g->tut_nt = 0;
    if (g->tut < 0) return;
    World *w = &g->w; Park *p = &w->park; Sim *s = &g->sim;
    if (g->tut == 0) {                                 /* 0x59C06 : vue sur le bas du parc */
        memcpy(g->tut_ravail, w->r_avail, sizeof g->tut_ravail); memcpy(g->tut_savail, w->s_avail, sizeof g->tut_savail);
        g->tut_money = p->money;
        w->camx = (int16_t)(34 * 24 + 51 * 8 - WORLD_W / 2); w->camy = (int16_t)(51 * 16 - WORLD_H / 2);
        g->tut = 1; g->tut_t = 0;
        return;
    }
    if (g->tut < 27) {                                 /* verrous et argent tenus à chaque image */
        for (int m = 0; m < MAX_RIDE_MODELS; m++) if (m != TUT_RIDE) w->r_avail[m] = 0;
        for (int m = 0; m < MAX_SHOP_MODELS; m++) if (m != TUT_SHOP) w->s_avail[m] = 0;
        p->money = g->tut_money;
    }
    int blink = (w->clock & 15) > 7, step = g->tut;
    switch (step) {
    case 1: if (w->clock > 400 || (g->ui.pressed && w->clock > 50)) g->tut++; break;
    case 2: case 11:                                   /* icône des chemins (mode 2) */
        g->tut_tab = CAT_PATHS; g->tut_card = game_find_def(g, ITEM_PATH, 0);
        if (tut_selected(g, ITEM_PATH, 0)) g->tut++;
        break;
    case 3: tut_tiles(g, 38, 53, 28, 53); if (tut_has(g, 28, 53, 2) && tut_has(g, 38, 53, 2)) g->tut++; break;
    case 4: g->tut_tab = CAT_RIDES; if (g->cat == CAT_RIDES || tut_selected(g, ITEM_RIDE, TUT_RIDE)) g->tut++; break;
    case 5: g->tut_tab = CAT_RIDES; g->tut_card = game_find_def(g, ITEM_RIDE, TUT_RIDE); if (tut_selected(g, ITEM_RIDE, TUT_RIDE)) g->tut++; break;
    case 6: {                                          /* château sur la case 0xC61 (33, 49) ; ailleurs, il est détruit */
        const RideModel *m = &g->rules.ride[TUT_RIDE];
        int off = m->obj_off, oy = (off + 32) >= 0 ? (off + 32) / 64 : -((-(off + 32) + 63) / 64), ox = off - oy * 64;
        g->tut_nt = 0;
        for (int k = 0; k < m->ntiles && g->tut_nt < 2; k++) if (k == 0 || k == m->ntiles - 1) { g->tut_tx[g->tut_nt] = 33 - ox + m->tdx[k]; g->tut_ty[g->tut_nt++] = 49 - oy + m->tdy[k]; }
        for (int i = 1; i < MAX_OBJ; i++) {
            Obj *o = &w->o[i];
            if (o->cls != CL_RIDE) continue;
            if (obj_tx(o) == 33 && obj_ty(o) == 49) { g->tut++; g->tut_t = i; break; }
            demolish(s, i); toast(g, "Place the castle on the flashing tiles");
        }
        break;
    }
    case 7: {                                          /* entrée en ('$', '2') = (36, 50) */
        int r = (int)g->tut_t; tut_tiles(g, 36, 50, 36, 50);
        if (r > 0 && w->o[r].door && obj_tx(&w->o[w->o[r].door]) == 36 && obj_ty(&w->o[w->o[r].door]) == 50) g->tut++;
        else if (r > 0 && !w->placing && !w->o[r].door) { w->placing = (int16_t)r; w->place_step = 1; g->tool = TOOL_DOOR; }
        break;
    }
    case 8: {                                          /* sortie : la case 0x3282 (32, 50) porte le drapeau 0x20 */
        int r = (int)g->tut_t; tut_tiles(g, 32, 50, 32, 50);
        if (tut_has(g, 32, 50, 0x20) || (r > 0 && w->o[r].exitdoor && obj_tx(&w->o[w->o[r].exitdoor]) == 32 && obj_ty(&w->o[w->o[r].exitdoor]) == 50)) g->tut++;
        else if (r > 0 && !w->placing && !w->o[r].exitdoor) { w->placing = (int16_t)r; w->place_step = 2; g->tool = TOOL_DOOR; }
        break;
    }
    case 9: g->tut_tab = CAT_PATHS; g->tut_card = game_find_def(g, ITEM_QUEUE, 0); if (tut_selected(g, ITEM_QUEUE, 0)) g->tut++; break;
    case 10: tut_tiles(g, 36, 51, 36, 52); if (tut_has(g, 36, 51, 8) && tut_has(g, 36, 52, 8)) g->tut++; break;
    case 12: tut_tiles(g, 32, 52, 32, 51); if (tut_has(g, 32, 52, 2) && tut_has(g, 32, 51, 2)) g->tut++; break;
    case 13: g->tut_tab = CAT_SHOPS; if (g->cat == CAT_SHOPS) g->tut++; break;
    case 14: g->tut_tab = CAT_SHOPS; g->tut_card = game_find_def(g, ITEM_SHOP, TUT_SHOP); if (tut_selected(g, ITEM_SHOP, TUT_SHOP)) g->tut++; break;
    case 15:                                           /* stand sur la case 0xD1D (29, 52) ; ailleurs, détruit */
        tut_tiles(g, 29, 52, 29, 52);
        for (int i = 1; i < MAX_OBJ; i++) {
            Obj *o = &w->o[i];
            if (o->cls != CL_SHOP) continue;
            if (obj_tx(o) == 29 && obj_ty(o) == 52) { g->tut++; break; }
            demolish(s, i); toast(g, "Place the shop on the flashing tile");
        }
        break;
    case 16: g->tut_gate = 1; if (p->open) g->tut++; break;
    case 17: case 20: case 23: {                       /* icône du personnel (mode 9) */
        int t = step == 17 ? TUT_SHARK : step == 20 ? TUT_CLEANER : TUT_MECH;
        g->tut_tab = CAT_STAFF; if (g->cat == CAT_STAFF || tut_selected(g, ITEM_STAFF, t)) g->tut++;
        break;
    }
    case 18: case 21: case 24: {
        int t = step == 18 ? TUT_SHARK : step == 21 ? TUT_CLEANER : TUT_MECH;
        g->tut_tab = CAT_STAFF; g->tut_card = game_find_def(g, ITEM_STAFF, t); if (tut_selected(g, ITEM_STAFF, t)) g->tut++;
        break;
    }
    case 19: tut_tiles(g, 32, 54, 32, 54); if (tut_obj_at(g, CL_STAFF, 32, 54, TUT_SHARK)) g->tut++; break;   /* 0x3680 */
    case 22: tut_tiles(g, 30, 53, 30, 53); if (tut_obj_at(g, CL_STAFF, 30, 53, TUT_CLEANER)) g->tut++; break; /* 0x3578 */
    case 25: tut_tiles(g, 34, 52, 34, 52); if (tut_obj_at(g, CL_STAFF, 34, 52, TUT_MECH)) g->tut++; break;    /* 0x3488 */
    case 26: g->tut = 27; g->tut_t = (long)w->clock + 600; break;
    case 27:
        if ((long)w->clock >= g->tut_t) {              /* tables d'origine rendues (0x80958) */
            memcpy(w->r_avail, g->tut_ravail, sizeof g->tut_ravail); memcpy(w->s_avail, g->tut_savail, sizeof g->tut_savail);
            g->tut = -1;
        }
        break;
    }
    (void)blink;
}

/* les cases à toucher clignotent dans la vue (0x55BD4 avec le bloc 0xD3B90 + 0x204, une image sur deux) */
static void tut_draw_world(Game *g)
{
    if (g->tut < 0 || !g->tut_nt) return;
    int k = (g->w.clock & 15) > 7 ? 0 : 1;
    if (g->tut_nt == 2 && (g->tut_tx[0] != g->tut_tx[1] || g->tut_ty[0] != g->tut_ty[1])) outline(g, g->tut_tx[k], g->tut_ty[k], g->c_yellow);
    else if (k) outline(g, g->tut_tx[0], g->tut_ty[0], g->c_yellow);
    if (g->tut == 6) for (int i = 0; i < 2; i++) outline(g, g->tut_tx[i], g->tut_ty[i], g->c_green);
}

/* « ? » : outil 8 d'origine (désigner un objet), sans outil de construction */
/* Gomme « Effacer » (outil Démolir) dessinée à la manière des icônes de 1994 (HPANEL-0) : contour noir, gomme
   rose en relief, fourreau bleu ciel rayé, miettes ; créée une fois, une seule commande de dessin */
static void select_tool(Game *g, int tool, int def);

static void select_tool(Game *g, int tool, int def)
{
    if (g->tool == tool && (tool != TOOL_ITEM || g->tool_def == def)) g->tool = TOOL_NONE;
    else { g->tool = tool; g->tool_def = def; }
}

/* ============================================================== interface Legacy (jeu de 1994)
   Panneau du bas d'origine (0x4DE1A / 0x4DFAC / 0x4E359) : table 0xB93C3, 12 octets par zone (x0, y0, x1, y1, sprite
   normal, sprite choisi, drapeaux d'action) ; entrées 4..13 = les 10 icônes (48 × 44) à y 436 de l'écran 640 × 480,
   14 / 15 = fonds des petits boutons, 16.. = petits boutons (deux rangées). Ici tout est agrandi × 2. */
#define LG_S 2
#define LG_Y (UI_H - 44 * LG_S)
static int lg16(const Game *g, int a) { return g->rules.tab[a - 0xB0000] | g->rules.tab[a - 0xB0000 + 1] << 8; }
static int lg8(const Game *g, int a) { return g->rules.tab[a - 0xB0000]; }

/* icônes 4..13 du panneau Legacy : allée, file, écrans d'achat d'origine (0x35F21), carte, outil 8, visiteurs, banque */
static void lg_open(Game *g, int n, int obj);
static void lf_visitors_init(Game *g);
static void lg_click(Game *g, int e)
{
    int was = g->legacy_sel;
    g->legacy_sel = was == e ? -1 : e;
    switch (e) {
    case 4: g->cat = CAT_PATHS; if (g->legacy_sel == e) select_tool(g, TOOL_ITEM, game_find_def(g, ITEM_PATH, 0)); else g->tool = TOOL_NONE; break;
    case 5: g->cat = CAT_PATHS; if (g->legacy_sel == e) select_tool(g, TOOL_ITEM, game_find_def(g, ITEM_QUEUE, 0)); else g->tool = TOOL_NONE; break;
    case 6: g->lg_scr = 1; g->lg_cur = 0; break;        /* 0x35F21(1) : écran 0x36 */
    case 7: g->lg_scr = 2; g->lg_cur = 0; break;        /* 0x3A */
    case 8: g->lg_scr = 4; g->lg_cur = 0; break;        /* 0x3E : décor */
    case 9: g->lg_scr = 3; g->lg_cur = 0; break;        /* 0x3C : personnel */
    case 10: lg_open(g, 0x40, 0); break;                    /* 0x40641 : carte d'origine (état 0x12) */
    case 11: g->tool = TOOL_NONE; g->w.placing = 0; g->w.place_step = 0; pince_release(g, 1); g->lg_tool = 8; break;   /* 0x1629D : outil 8, désigner */
    case 12: lg_open(g, 0x13, 0); lf_visitors_init(g); g->legacy_sel = -1; break;   /* visage : 0x35F21(0x13), état des visiteurs */
    case 13: lg_open(g, 0, 0); g->legacy_sel = -1; break;                    /* $ : 0x35F21(0), banque */
    }
    g->scroll = 0;
}

/* type 7 (paramètre 179) : cache la rangée de valeurs (champs 292..562) sous le fond — rangée inutilisée */

typedef struct { int def; long price; int dear; } LgItem;

static int lg_items(Game *g, LgItem *it, int max)
{
    int n = 0;
    for (int i = 0; i < g->ndefs && n < max; i++) {
        const ItemDef *d = &g->defs[i];
        int ok = g->lg_scr == 1 ? d->cat == CAT_RIDES : g->lg_scr == 2 ? d->cat == CAT_SHOPS : g->lg_scr == 3 ? d->kind == ITEM_STAFF
               : (d->kind == ITEM_TREE || d->kind == ITEM_TOILET || d->kind == ITEM_FENCE || d->kind == ITEM_LAKE);
        if (!ok || !def_available(g, d)) continue;
        it[n].def = i; it[n].price = def_cost(g, d);
        it[n].dear = g->w.park.money - g->w.park.committed < it[n].price;   /* 0x360C5 : J+10 − J+0x0E < prix */
        n++;
    }
    return n;
}

static void lg_close(Game *g) { g->lg_scr = 0; g->legacy_sel = -1; }

static void lg_choose(Game *g, const LgItem *it, int track)
{
    const ItemDef *d = &g->defs[it->def];
    if (it->dear) return;                                /* 0xCE9E3 & 1 : trop cher, rien ne se passe */
    int md = d->kind == ITEM_RIDE ? g->rules.ride[d->model].mode : 0;
    if (track && (md == 4 || md == 6 || md == 28)) { g->tool = TOOL_TRACK; g->track_model = d->model; g->track_ride = 0; }   /* bouton 2 (rails) */
    else { g->tool = TOOL_ITEM; g->tool_def = it->def; }
    g->cat = d->cat;
    lg_close(g);
}

/* ------------------------------------------------ autres écrans d'origine (Legacy) : 0x35F21(n) avec n ≠ 1..4
   Fiche 0xB762D + n × 0x15 : liste des gabarits (fin 0xFD), relue ici. 0 banque (0x82), 6 visiteur (0x9A 0xA1 0x89),
   7..10 employé (0x8A + 0x8C nettoyeur / 0x8E artiste / 0x8D mécanicien / 0x8F garde), 0xC boutique (0x90),
   0xD attraction (0x91), 0xE / 0xF / 0x10 listes (0x92 + 0x93 / 0x94 / 0x95), 0x11 stand de jeu (0x96),
   0x13 état des visiteurs (0x99), 0x15 toilettes (0x9C). Le gabarit 0x9A laisse un trou (22..560 × 72..240)
   où le jeu montre le parc autour de l'objet : ici la vue du parc elle-même, centrée sur l'objet. */
typedef struct { int lay, t, x0, y0, x1, y1, pa; } LgEl;

static void lg_center(Game *g, int i)
{
    const Obj *o = &g->w.o[i];
    int tx = o->x >> 8, ty = o->y >> 8;
    if (o->cls == CL_RIDE || o->cls == CL_SHOP || o->cls == CL_TOILET) { tx = o->ax; ty = o->ay; }
    int hx = (22 + 560) / 4, hy = (72 + 240) / 4;   /* centre du trou, en pixels du parc (× 2 à l'écran, × 1 en SVGA) */
    if (!g->lg_obj || !(g->lg_scr & 0x100)) { hx = world_w / 2; hy = world_h / 2; }
    g->w.camx = (int16_t)(tx * 24 + ty * 8 + 12 - hx);
    g->w.camy = (int16_t)(ty * 16 + 8 - hy);
}

static void lg_open(Game *g, int n, int obj)
{
    if (obj && !(g->lg_scr & 0x100 && g->lg_obj)) { g->lg_camx = g->w.camx; g->lg_camy = g->w.camy; }
    if (!obj && g->lg_scr & 0x100 && g->lg_obj) { g->w.camx = (int16_t)g->lg_camx; g->w.camy = (int16_t)g->lg_camy; }
    if (n >= 0xE && n <= 0x10 && (g->lg_scr & 0xFF) != n) { g->lg_row = 0; g->lg_top = 0; if (!g->lg_sort) g->lg_sort = 1; }
    g->lg_scr = 0x100 | n; g->lg_obj = obj;
    if (obj && g->w.o[obj].cls == CL_STAFF) g->lg_save = g->w.o[obj].salary;
}

static void lg_shut(Game *g, int keep_cam)
{
    if (g->lg_scr & 0x100 && g->lg_obj && !keep_cam) { g->w.camx = (int16_t)g->lg_camx; g->w.camy = (int16_t)g->lg_camy; }
    g->lg_scr = 0; g->lg_obj = 0; g->legacy_sel = -1;
}

/* écran de l'objet cliqué (0x15FBD cas 0x0C… / 0x1E43A) */
static void lg_open_obj(Game *g, int i)
{
    const Obj *o = &g->w.o[i];
    int n = -1;
    switch (o->cls) {
    case CL_RIDE: n = 0xD; break;
    case CL_SHOP: n = g->rules.shop[o->model].cat == 8 ? 0x11 : 0xC; break;
    case CL_TOILET: n = 0x15; break;
    case CL_PEEP: n = 6; break;
    case CL_STAFF: { int c = g->rules.staff[o->type].cat; n = c == SC_CLEANER ? 7 : c == SC_ARTIST ? 8 : c == SC_MECHANIC ? 9 : 10; break; }
    }
    if (n >= 0) lg_open(g, n, i);
}
#include "legacy_fb.inc"

static void lg_shut(Game *g, int keep_cam);
static void lg_open(Game *g, int n, int obj);
static int lg_screen_fb(Game *g, int n)                 /* écrans déjà dessinés comme l'original ; 0 = pas encore porté */
{
    World *w = &g->w; Park *p = &w->park; int code;
    int info = n == 6 || (n >= 7 && n <= 10) || n == 0xC || n == 0xD || n == 0x11 || n == 0x15;
    int list = n >= 0xE && n <= 0x10;
    if (n != 0 && n != 0x12 && n != 0x13 && n != 0x40 && n != 0x41 && n != 0x44 && n != 0x4E && n != 0x52 && !info && !list) return 0;
    lf_begin(g);
    if (n == 0x52) {                                    /* entrepôt (0x79A04) ; retour à l'écran d'avant (0xB9ED8) : les visiteurs */
        LBn = 0; if (STO_ok < 0) lf_sto_open(g);
        if (lf_stock_room(g)) lg_open(g, 0x13, 0);
        lf_present(g, &STPAL);
        ui_block(&g->ui, 0, 0, UI_W, UI_H);
        return 1;
    }
    if (n == 0x4E) {                                    /* recherche (0x51780) ; retour à l'écran d'avant (0xD660E) : les visiteurs */
        LBn = 0; if (RES_ok < 0) lf_res_open(g);
        if (lf_research(g)) lg_open(g, 0x13, 0);
        lf_present(g, &RESPAL);
        ui_block(&g->ui, 0, 0, UI_W, UI_H);
        return 1;
    }
    if (n == 0x44) {                                    /* bourse (0x4B56C) ; on revient à l'écran d'avant (0xB9EDB) : la banque */
        LBn = 0;
        if (lf_stock(g)) { lf_stock_close(g); lg_open(g, 0, 0); }
        lf_present(g, &g->pal);
        ui_block(&g->ui, 0, 0, UI_W, UI_H);
        return 1;
    }
    if (n == 0x12) {                                    /* nouveauté (0x3A8EF) */
        code = lf_newitem(g, g->lg_newk, g->lg_newm);
        lf_panel(g, 0);
        if (code == 3 || code == 4) lg_shut(g, 0);
        lf_present(g, &g->pal);
        ui_block(&g->ui, 0, 0, UI_W, UI_H);
        return 1;
    }
    if (n == 0x41) {                                    /* livre de comptes (écran 0x40 d'origine) */
        LBn = 0; Palette *pal = &g->pal;
        if (lf_ledger(g, &pal)) lg_open(g, 0, 0);       /* retour à l'écran d'avant (0xD660E) : la banque */
        lf_present(g, pal);
        ui_block(&g->ui, 0, 0, UI_W, UI_H);
        return 1;
    }
    if (n == 0x40) {                                    /* carte (0x3F975) */
        LBn = 0;
        if (lf_map(g)) { g->lg_scr = 0; g->legacy_sel = -1; }
        lf_panel(g, 0);
        lf_present(g, &g->pal);
        ui_block(&g->ui, 0, 0, UI_W, UI_H);
        return 1;
    }
    if (n == 0x13) {
        code = lf_visitors(g);
        lf_panel(g, 0);
        if (code == 3 || code == 4) lg_shut(g, 0);
        else if (code == 36) { lg_open(g, 0x4E, 0); lf_res_open(g); }   /* '$' : 0xD3828 = 0x515A0 */
        else if (code == 35) { lg_open(g, 0x52, 0); lf_sto_open(g); }   /* '#' : 0xD3828 = 0x798D7 */
        lf_present(g, &g->pal);
        ui_block(&g->ui, 0, 0, UI_W, UI_H);
        return 1;
    }
    if (list) {
        code = lf_list(g, n);
        lf_panel(g, 0);
        int oi = g->lg_row >= 0 && g->lg_row < LRn ? LR[g->lg_row].obj : 0;
        switch (code) {
        case 11: if (oi) { LRscr = -1; lg_shut(g, 0); g->lg_back = n; lg_open_obj(g, oi); } break;   /* fiche de la ligne */
        case 14: if (oi) { LRscr = -1; lg_shut(g, 1); g->lg_selobj = oi; lg_center(g, oi); } break;
        case 25: case 26: case 27: lg_open(g, 0xE + code - 25, 0); break;
        case 3: case 4: LRscr = -1; lg_shut(g, 0); break;
        }
        lf_present(g, &g->pal);
        ui_block(&g->ui, 0, 0, UI_W, UI_H);
        return 1;
    }
    if (info) {
        int oi = g->lg_obj; Obj *o = &w->o[oi];
        if (!oi || o->cls == CL_FREE || (n == 6 && (o->cls != CL_PEEP || o->state == 0x1C))) { lg_shut(g, 0); return 1; }   /* 0x3854C : parti → fermé */
        int tx = o->x >> 8, ty = o->y >> 8;
        if (o->cls == CL_RIDE || o->cls == CL_SHOP || o->cls == CL_TOILET) { tx = o->ax; ty = o->ay; }
        w->camx = (int16_t)(tx * 24 + ty * 8 + 12 - (22 + 560) / 4); w->camy = (int16_t)(ty * 16 + 8 - (72 + 240) / 4);
        int rn = RN_on;
        if (rn) lmpress = 0;                             /* 0x793B1 est modal : la fiche ne répond plus */
        code = lf_info(g, n, oi);
        lf_panel(g, 0);
        if (rn) {
            code = 0;
            int k = lf_rename(g);
            if (k == 1) lf_rn_store(g);
            if (k) RN_on = 0;
        } else if (n != 6 && lf_title_hit(g)) {          /* 0x3854C : clic sur le titre (pas pour un visiteur, écran 0x42) */
            int kind = n == 0xD ? 0 : (n == 0xC || n == 0x11) ? 1 : n == 0x15 ? 3 : 2, m = kind == 2 ? o->type : o->model;
            lf_rn_start(g, kind, m);
        }
        int md = o->model, ty2 = o->type;
        switch (code) {                                  /* 0x3B76E */
        case 19:
            if (n == 0xD && o->seats > 1) o->seats--;
            else if ((n == 0xC || n == 0x11) && w->s_price[md] > 0) w->s_price[md]--;
            else if (n >= 7 && n <= 10 && g->rules.staff[ty2].salary + 1 < o->salary) o->salary -= 2;
            break;
        case 20:
            if (n == 0xD && o->seats < w->r_seats[md]) o->seats++;
            else if ((n == 0xC || n == 0x11) && w->s_price[md] < 0x3E6) w->s_price[md]++;
            else if (n >= 7 && n <= 10) o->salary = (int16_t)(o->salary < 5999 ? o->salary + 2 : 6000);
            break;
        case 28: if (w->s_chance[md] > 1) w->s_chance[md]--; break;
        case 29: if (w->s_chance[md] < 100) w->s_chance[md]++; break;
        case 30: if (w->s_value[md] > 400) w->s_value[md] -= 400; else w->s_value[md] = 0; break;
        case 31: if (w->s_value[md] < 4000) w->s_value[md] += 400; break;
        case 33: if (w->s_seas[md] > 0) w->s_seas[md]--; break;
        case 34: if (w->s_seas[md] < 4) w->s_seas[md]++; break;
        case 10: fire_staff(&g->sim, oi); lg_shut(g, 0); break;
        case 14:                                                     /* 0x3C086 : fiche d'attraction (écran 0x14) → son film */
            lg_shut(g, 1); lg_center(g, oi);
            if (oi > 0 && g->w.o[oi].cls == CL_RIDE) movie_start(g, 2, g->w.o[oi].model, oi);
            break;
        case 25: case 26: case 27: lg_shut(g, 0); lg_open(g, 0xE + code - 25, 0); break;
        case 32: lg_shut(g, 0); g->cat = CAT_PATHS; select_tool(g, TOOL_ITEM, game_find_def(g, ITEM_QUEUE, 0)); break;   /* outil 0x0B : file depuis l'entrée */
        case 4: if (n >= 7 && n <= 10) o->salary = (int16_t)g->lg_save; lg_shut(g, 0); break;   /* annuler : +0x9A ← +0x1C */
        case 3: lg_shut(g, 0); break;
        }
        lf_present(g, &g->pal);
        ui_block(&g->ui, 0, 0, UI_W, UI_H);
        return 1;
    }
    code = lf_bank(g);
    lf_panel(g, 0);
    switch (code) {                                     /* 0x3B76E */
    case 21: econ_repay(&g->sim); break;
    case 22: econ_borrow(&g->sim); break;
    case 19: p->entry_price = (int16_t)(p->entry_price < 3 ? 0 : p->entry_price - 2); break;
    case 20: p->entry_price = (int16_t)(p->entry_price < 0x7CE ? p->entry_price + 2 : 2000); break;
    case 8: lg_open(g, 0x44, 0); lf_stock_open(g); break;   /* 0x4B11E : bourse */
    case 9: lg_open(g, 0x41, 0); break;                /* 0x77A55 : livre de comptes */
    case 3: case 4: lg_shut(g, 0); break;
    }
    lf_present(g, &g->pal);
    ui_block(&g->ui, 0, 0, UI_W, UI_H);
    return 1;
}

/* écrans d'achat d'origine (0x35F21(1..4), mise à jour 0x370EC, boutons 0x3B76E) */
static void lg_buy_fb(Game *g)
{
    LgItem it[64]; int n = lg_items(g, it, 64);
    if (g->lg_cur >= n) g->lg_cur = n - 1;
    if (g->lg_cur < 0) g->lg_cur = 0;
    lf_begin(g);
    int code = lf_buy(g, g->lg_scr, it, n);
    lf_panel(g, 0);
    if (code == 23 && n) {                                /* case du carrousel : celle sous la souris */
        const uint8_t *e = lf_layout(g, 0x83);
        for (int s = 0; s < 5 && e; s++) { LfEl b; lf_el(e + s * 11, &b); int k = g->lg_cur - 2 + s;
            if (lmx >= b.x0 && lmx < b.x1 && lmy >= b.y0 && lmy < b.y1 && k >= 0 && k < n) { lg_choose(g, &it[k], 0); break; } }
    }
    switch (code) {
    case 15: g->lg_cur = 0; break;
    case 16: if (g->lg_cur > 0) g->lg_cur--; break;
    case 17: if (g->lg_cur < n - 1) g->lg_cur++; break;
    case 18: g->lg_cur = n - 1; break;
    case 3: if (n) lg_choose(g, &it[g->lg_cur], 0); else lg_close(g); break;
    case 2: if (n) lg_choose(g, &it[g->lg_cur], 1); break;
    case 4: lg_close(g); g->tool = TOOL_NONE; break;
    case 25: case 26: case 27: lg_close(g); lg_open(g, 0xE + code - 25, 0); break;
    }
    lf_present(g, &g->pal);
    ui_block(&g->ui, 0, 0, UI_W, UI_H);
}

/* écran ouvert (achat, banque, carte, visiteurs, listes, fiches…) : un clic gauche sur une icône 4..13 du panneau
   ferme l'écran et fait ce que fait l'icône ; l'icône de l'écran ouvert le ferme seulement. Pas pour les écrans
   sans panneau (livre de comptes, bourse, recherche, entrepôt). */
static int lg_bar_switch(Game *g)
{
    int scr = g->lg_scr, n = scr & 0xFF;
    if (!g->ui.pressed || RN_on) return 0;
    if ((scr & 0x100) && (n == 0x41 || n == 0x44 || n == 0x4E || n == 0x52)) return 0;
    lf_geom(g);
    int mx = (int)((g->ui.mx - LFX) / LFS), my = (int)((g->ui.my - LFY) / LFS);
    for (int e = 4; e <= 13; e++) {
        LfPE q = lf_pe(g, e);
        if (!(mx >= q.x0 && mx < q.x1 && my >= q.y0 - 4 && my < q.y1)) continue;
        g->ui.pressed = 0; g->ui.clicks++;
        int same = (!(scr & 0x100) && ((e == 6 && n == 1) || (e == 7 && n == 2) || (e == 8 && n == 4) || (e == 9 && n == 3)))
                || ((scr & 0x100) && ((e == 10 && n == 0x40) || (e == 12 && n == 0x13) || (e == 13 && n == 0)));
        lf_leave(g);
        if (scr & 0x100) lg_shut(g, 0); else lg_close(g);
        if (!same) { g->legacy_sel = -1; lg_click(g, e); }
        return 1;
    }
    return 0;
}

/* clics du panneau : gauche 0x15FBD, droit 0x1788D (entrée e) */
static void lg_panel_input(Game *g)
{
    World *w = &g->w; Sim *s = &g->sim;
    if (!lmpress && !lmrpress) return;
    for (int e = 4; e <= 28; e++) {
        LfPE q = lf_pe(g, e);
        int y0 = e <= 15 ? q.y0 - 4 : q.y0;
        if (!(lmx >= q.x0 && lmx < q.x1 && lmy >= y0 && lmy < q.y1)) continue;
        if (e == 14 || e == 15) continue;
        int L = lmpress, sel = g->lg_selobj > 0 && w->o[g->lg_selobj].cls != CL_FREE ? g->lg_selobj : 0;
        Obj *o = sel ? &w->o[sel] : NULL;
        int ride = o && o->cls == CL_RIDE, m = o ? o->model : 0;
        g->ui.pressed = 0; g->ui.rpressed = 0; lmpress = lmrpress = 0; g->ui.clicks++;
        if (e <= 13) {
            if (L) { lg_click(g, e); return; }
            if (e == 4 || (e >= 6 && e <= 9)) {                 /* 0x1788D : liste rapide (fenêtre 0, 1, 2, 3, 4) */
                int k = e == 4 ? 0 : e - 5;
                if (QW[k].st == 2) qw_open(g, k); else qw_front(g, k);
                if (e == 6) g->w.track_orient = 2;                 /* B+0x680 = 2 */
                return;
            }
            if (e == 10) lg_open(g, 0x40, 0);                  /* écran 0x0B : la carte */
            else if (e == 11) { g->tool = TOOL_NONE; g->w.placing = 0; g->w.place_step = 0; pince_release(g, 1); g->lg_tool = 8; }   /* 0x17BA7 : outil 8 */
            else if (e == 12) { lg_open(g, 0x13, 0); lf_visitors_init(g); }
            else if (e == 13) lg_open(g, 0x41, 0);             /* 0x77A55 : livre de comptes */
            return;
        }
        if (e >= 16 && e <= 21 && !o) return;
        if (o && o->cls == CL_STAFF && e >= 16 && e <= 21) {   /* employé choisi (0x15FBD cas 0x0C..0x11 ; clic droit : rien) */
            int cln = g->rules.staff[o->type].init == 0x16;
            if (!L) return;
            switch (e) {
            case 16: if (cln) staff_designate(s, sel); break;                         /* 0x64387(0x10) */
            case 17: if (cln) staff_route_clear(s, sel); break;                       /* 0x64387(0x11) */
            case 21: if (cln) staff_route_edit(s, sel); break;                        /* 0x64387(0x15) : outil 0x14 */
            case 19: if (o->state == S_MEC_IDLE) { g->lg_tool = 0x15; g->send_staff = sel; } break;   /* outil 0x15 : envoyer */
            case 20: if (pince_take(g, sel)) g->lg_tool = 0x13; break;                /* outil 0x13 : la pince */
            }
            return;
        }
        switch (e) {
        case 16:                                               /* places : ± max / 10 (1 si max < 10) */
            if (ride) { int mx = w->r_seats[m], st = mx < 10 ? 1 : mx / 10;
                if (L) { if (o->seats < mx) o->seats += (int16_t)st; if (o->seats > mx) o->seats = (int16_t)mx; }
                else if (o->seats) o->seats -= (int16_t)st; }
            break;
        case 17:                                               /* durée : ± durée max / 8 */
            if (ride) { int st = w->r_dur[m] >> 3;
                if (L) { if (o->ride_time < w->r_dur[m]) o->ride_time += (int16_t)st; }
                else if (o->ride_time > 0) o->ride_time -= (int16_t)st; }
            break;
        case 18:
            if (L) { g->lg_back = 0; lg_open_obj(g, sel); }   /* cas 0x0E : l'écran de l'objet */
            else lg_center(g, sel);                            /* 0x1788D(0x12) : la vue sur l'objet */
            break;
        case 19: if (L && ride) ride_call_mechanic(s, sel); break;   /* cas 0x0F : 0x3302A */
        case 20:                                               /* cas 0x10 : ouvrir / fermer */
            if (L && ride) {
                if (g->rules.ride[m].mode == 6) { if (o->open == 1) coaster_close(s, sel); else coaster_open(s, sel); }
                else if (o->open == 1) { ride_evacuate(s, sel); o->open = 0; } else if (o->open == 0) o->open = 1;
            }
            break;
        case 21:                                               /* vitesse +0x13 de 0 à 6 */
            if (ride) { if (L) { if (o->delay > 0) o->delay--; } else if (o->delay < 6) o->delay++; }
            break;
        case 22: {                                             /* cas 0x12 : nouveautés de la recherche */
            int n = 0;
            for (int k = 0; k < g->rules.nride; k++) if (w->r_avail[k] & 2 && ++n == 1) { g->lg_newk = 4; g->lg_newm = k; lg_open(g, 0x12, 0); }
            for (int k = 0; k < g->rules.nshop; k++) if (w->s_avail[k] & 2 && ++n == 1) { g->lg_newk = 10; g->lg_newm = k; lg_open(g, 0x12, 0); }
            if (n < 2) w->new_item = 0;
            break;
        }
        case 23: case 24: case 25: case 26: {                 /* employé suivant de ce genre (+0x63D), vue sur lui */
            static const int INIT[4] = { 2, 8, 0x34, 0x16 };
            for (int k = 1; k <= MAX_OBJ; k++) {
                int i = (g->lg_staffcyc + k) % MAX_OBJ;
                if (i > 0 && w->o[i].cls == CL_STAFF && g->rules.staff[w->o[i].type].init == INIT[e - 23]) {
                    g->lg_staffcyc = i; g->lg_selobj = i; lg_center(g, i); break;
                }
            }
            break;
        }
        }
        return;
    }
}

/* vue du parc d'origine : le parc au-dessus, le panneau 0x4DE1A / 0x4E359 en bas */
/* 0x205D7 : sur une case non interdite, une attraction (classe 4), son guichet (6) ou une boutique (10) ne se démolit
   pas tout de suite : écran 0x4A, boîte de confirmation 0x78B7E. Renvoie l'objet à confirmer, ou 0. */
static int dem_target(Game *g, int x, int y)
{
    if (!in_map(x, y) || (g->w.map[y][x].flags & TF_FORBID)) return 0;
    int b = g->w.map[y][x].bld;
    if (b <= 0) return 0;
    if (g->w.o[b].cls == CL_DOOR) b = g->w.o[b].link;
    return b > 0 && (g->w.o[b].cls == CL_RIDE || g->w.o[b].cls == CL_SHOP) ? b : 0;
}
static int bulldoze_ask(Game *g, int x, int y)                   /* 1 : boîte ouverte ou déjà ouverte */
{
    int b = dem_target(g, x, y);
    if (!b) return 0;
    if (!g->dem_obj) { g->dem_obj = b; g->painting = 0; }
    return 1;
}
/* 0x78B7E : titre = nom du modèle ; texte LANG 283 « … QUI VOUS A COUTE %d » (prix du modèle, fiche vivante +0xA2 /
   boutique 0xD3CAB), remplacé par LANG 284 (« moins d'un mois, ne coûtera rien ») si le chantier n'est pas payé (+0x38) */
static void dem_texts(Game *g, int o, char *title, size_t tn, char *body, size_t bn)
{
    const Obj *b = &g->w.o[o];
    int shop = b->cls == CL_SHOP, cost = shop ? g->w.s_cost[b->model] : g->w.r_cost[b->model];
    snprintf(title, tn, "%s", mdl_name(g, shop ? 1 : 0, b->model));
    if (b->owed) snprintf(body, bn, "%s", lang(g, 284));
    else { char f[160]; snprintf(f, sizeof f, "%s", lang(g, 283)); char *p = strstr(f, "%d");
           if (p) { *p = 0; snprintf(body, bn, "%s%d%s", f, cost, p + 2); } else snprintf(body, bn, "%s", f); }
}
static void dem_apply(Game *g, int yes)
{
    int o = g->dem_obj; g->dem_obj = 0;
    if (yes && o > 0 && (g->w.o[o].cls == CL_RIDE || g->w.o[o].cls == CL_SHOP)) {
        if (g->selected == o) g->selected = 0;
        if (g->lg_selobj == o) g->lg_selobj = 0;
        demolish(&g->sim, o);                                    /* 0x31748 attraction / 0x35C4A boutique */
    }
}

/* OpenTP tries the tool on a copy of the world (half a megabyte) to choose the adviser's hint: not here */
static int lg_try(Game *g, int tool, int x, int y) { (void)g; (void)tool; (void)x; (void)y; return 0; }
static void lg_main_view(Game *g)
{
    lf_begin(g);
    if (!LF_skip) lf_world(0, 0, 640, 400 - 0x2C);
    if (g->pince > 0) mouse_world(g, &PINCE_WX, &PINCE_WY);      /* l'employé tenu est dessiné avec le parc, sous la souris */
    lf_panel(g, 1);
    if (MB_bar < 0 && !g->dem_obj) {                              /* 0x149A4 : aide de la souris → 0xD661E (règle 12) */
        static const uint8_t ZH[22] = { [4] = 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 0, 0, 0x11, 0x12, 0x13, 0x17, 0x19, 0x1B };
        int help = 0, inpanel = 0;
        for (int e = 4; e <= 21; e++) {                           /* 0x14685 : toutes les zones 4..21 de 0xB93C3 sont vues, la
                                                                     dernière touchée l'emporte (14 et 15, drapeau 0 : pas d'appel) */
            LfPE q = lf_pe(g, e);
            int y0 = e <= 15 ? q.y0 - 4 : q.y0;
            if (lmx >= q.x0 && lmx < q.x1 && lmy >= y0 && lmy < q.y1) { inpanel = 1; if (ZH[e]) help = ZH[e]; }
        }
        if (!inpanel && lmy >= 0 && lmy < 400 - 0x2C && in_map(g->hover_tx, g->hover_ty)) {   /* zone 0x1D : la vue, selon l'outil 0xD6670 */
            int x = g->hover_tx, y = g->hover_ty, pr = g->rules.props[tile_at(&g->sim, x, y)->type];
            if (g->tool == TOOL_ITEM && g->tool_def >= 0) {
                int k = g->defs[g->tool_def].kind;
                if (k == ITEM_FENCE) help = lg_try(g, 1, x, y) ? 5 : !(pr & 1) ? 6 : 0;          /* outil 1 : 0x287D8 */
                else if (k == ITEM_PATH) help = lg_try(g, 2, x, y) ? 1 : !(pr & 2) ? 2 : 0;      /* outil 2 : 0x28943 */
                else if (k == ITEM_QUEUE) help = lg_try(g, 3, x, y) ? 3 : !(pr & 8) ? 4 : 0;     /* outil 3 : 0x28E5A */
            } else if (g->tool == TOOL_TRACK && g->track_model >= 0) {
                int md = g->rules.ride[g->track_model].mode;
                if (md == 4) help = lg_try(g, 4, x, y) ? 0x20 : !(pr & 0x40) ? 0x21 : 0;      /* outil 4 : 0x29340 */
                else if (md == 6) help = track_at(&g->sim, x, y) ? 0x1D : 0x1C;             /* outil 9 : 0x439DC (pièce de voie sur la case) */
            }
        }
        if (help) g->sim.adv_help = help;
    }
    if (g->adv_bubble > 0 && !g->paused) g->adv_bubble--;
    if (g->tut >= 1) tut_bubble(g);
    else if (!g->lg_adv_off) lf_advisor(g, g->adv_bubble > 0 && g->adv_hn ? g->adv_hist[0] : NULL);   /* 0x5E2C5 */
    if (g->dem_obj) {                                             /* écran 0x4A : la boîte 0x78F89 prend tous les clics */
        int k = lf_demolish(g);
        if (k) dem_apply(g, k == 1);
        g->ui.pressed = g->ui.rpressed = 0; lmrpress = 0;
    } else if (lf_menubar_input(g)) { }                           /* 0x4FD85 : barre de menus */
    else if (qw_input(g)) { lmpress = lmrpress = 0; g->ui.pressed = g->ui.rpressed = 0; }   /* 0x6B9CB : une fenêtre prend le clic */
    else lg_panel_input(g);
    if (g->tut >= 1) tut_marks(g);
    qw_draw(g);                                                   /* 0x6BF89, après la météo */
    lf_menubar_draw(g);                                           /* 0x50651 */
    lf_present(g, &g->pal);
    ui_block(&g->ui, 0, LFY + (int)((400 - 0x2C) * LFS), UI_W, UI_H);   /* le panneau ne laisse pas passer les clics */
}

static void ui_legacy_screen(Game *g)
{
    if (lg_screen_fb(g, g->lg_scr & 0xFF)) return;
    lg_shut(g, 0);                                     /* tous les écrans d'origine passent par lg_screen_fb */
}
/* Station de rivière (mode 4) ou de circuit auto (mode 0x1C) encore en place ? */
int track_mode(Game *g, int r)
{
    if (r <= 0 || r >= MAX_OBJ || g->w.o[r].cls != CL_RIDE) return 0;
    int md = g->rules.ride[g->w.o[r].model].mode;
    return md == 4 || md == 28 || md == 6;
}

enum { IC_OPEN, IC_SEATS, IC_TIME, IC_SPEED, IC_INFO, IC_REPAIR, IC_SIGN, IC_DEMOLISH, IC_VIDEO, IC_REBUILD };

/* Texte d'une bulle : légende 0xB7958 / 0xB79AD, chaînes du groupe 19 (0xD7B88) */
#define LG_THOUGHTS 19

/* Nom d'un parc (0x4C50B) : le parc du joueur, sinon le nom LANG (groupe 1, J+1) de la fiche */
static const char *rival_name(Game *g, int k, char *buf, size_t n)
{
    if (k == 0) { snprintf(buf, n, "%s", g->w.park.park_name[0] ? g->w.park.park_name : "Your park"); return buf; }
    if (k > 0 && k < NPLAYERS) nice_name(buf, n, lang_group(&g->lang, 1, g->w.riv.J[k][1]));
    else snprintf(buf, n, "Park %d", k);
    return buf;
}

/* Bourse : l'écran 0x4B56C, données et règles 1 pour 1, présentation du thème OpenTP.
   - Ligne du joueur (0x4BDD6) : rang « %02d » (J+0x95), nom (0x4C50B), solde J+10 − J+0xE, actions disponibles de
     son parc (K+0x60, « %03d »), cours « %5d » (K+0x66). Valeur globale (LANG 6:71) = Σ J0+0xA3+2k × cours de la
     fiche k (K de J+2).
   - Liste de droite (0x4C167, LANG 6:66) : chaque fiche active (K de même numéro), cours, icônes de tendance (675 / 677
     hausse / baisse contre K+0x6A quand K+0x72 < capitalisation < K+0x6E, 678 si K+0x72 ≥ capitalisation, 676 si
     capitalisation ≥ K+0x6E ; capitalisation = K+0x62 / 10 × cours) et d'actions (682 : il en reste à vendre,
     679 : il a des actions du joueur, 680 : le joueur a des siennes). Choix d'une fiche seulement en simulation
     globale (0xD66F1 = 2) ; le choix 0xB93B9 est gardé d'une ouverture à l'autre (STK_sel).
   - Fiche choisie : ses actionnaires (J+0xA3 + 2 × fiche, au-dessus, LANG 6:69), sa ligne (actions disponibles
     K+0x60), ce qu'elle possède (LANG 6:70, en dessous).
   - Acheter : K+0x60 = 0 → LANG 6:76 ; cours < solde → son 0x1E et ordre 0x2E (0x4A571) ; sinon LANG 6:75.
     Vendre : aucune action → LANG 6:74 ; sinon son 0x1A et ordre 0x30 (0x4AAF1). Refus : son 0x1F, message
     pendant 200 images (0x7C16C). Hors simulation globale : LANG 6:58 en permanence. Sortie : son 0x19. */
static int STK_img[8] = { -2, -2, -2, -2, -2, -2, -2, -2 };

/* Enchère 0x7B73E : 1 860 images ; premier joueur assez riche (0x73EE8) qui enchérit : prix payé = prix courant,
   prix courant + 10 % (0x7C128) ; 186 images sans offre → « une fois », un autre peut surenchérir ; 372 → adjugé. */
static void auction_step(Game *g)
{
    Sim *s = &g->sim;
    if (g->auc_done || !g->auc_left) { g->auc_done = 1; return; }
    if (g->auc_bidder < 0) {
        int b = rivals_next_bidder(s, (int32_t)g->auc_price, g->auc_bidder);
        if (b >= 0) { g->auc_bidder = b; g->auc_paid = g->auc_price; g->auc_last = g->auc_left; g->auc_price += g->auc_price / 10; }
    } else {
        int ph = (g->auc_last - g->auc_left) / 0xBA;
        if (ph == 1) {
            int b = rivals_next_bidder(s, (int32_t)g->auc_price, g->auc_bidder);
            if (b >= 0 && 8 < g->auc_left) { g->auc_bidder = b; g->auc_paid = g->auc_price; g->auc_last = g->auc_left; g->auc_price += g->auc_price / 10; }
        } else if (ph >= 2) { g->auc_done = 1; return; }
    }
    if (--g->auc_left == 0) g->auc_done = 1;
}

/* 0x7401C, au début : après 12 ans (horloge > 0x2327F), si le terrain n'est pas racheté (J+0x221), « VOULEZ-VOUS
   RACHETER VOTRE TERRAIN POUR %d » (LANG 601), prix = impôt du pays (0xB7B47, gonflé par 0x51111) × 4 096 / 50 ; oui :
   J+0x221 = 1, payé en catégorie 0x19, puis « %s ACHETE SON TERRAIN AU PAYS SUIVANT: %s » (LANG 602). Plus d'impôts
   locaux ensuite (0x51111). Le remake pose la question juste avant le tic de fin d'année, la simulation arrêtée. */
static int land_price(Game *g)
{
    econ_world_init(&g->sim);
    int c = g->w.park.country; if (c < 0 || c >= 32) c = 0;
    return (int)((uint32_t)(uint16_t)g->w.c_tax[c] * 0x1000 / 0x32);
}
static int land_due(Game *g)
{
    uint32_t nc = g->w.clock + 1;
    return g->screen == SCREEN_GAME && nc % YEAR == 0 && nc > 0x2327F && !g->w.riv.J[0][0x221] && g->land_asked != (int)(nc / YEAR);
}
static void land_answer(Game *g, int yes)
{
    g->land_ask = 0; g->land_asked = (int)((g->w.clock + 1) / YEAR);
    if (!yes) return;
    int pr = land_price(g);
    g->w.riv.J[0][0x221] = 1;
    ledger(&g->sim, 0x19, -pr);
    char nm[64], cn[64] = "", t[200];
    lg_pname(g, 0, nm, sizeof nm);
    if (g->w.park.country >= 0 && g->w.park.country < g->rules.ncountry) snprintf(cn, sizeof cn, "%s", lang_group(&g->lang, 21, g->rules.country[g->w.park.country].name));
    snprintf(t, sizeof t, lang(g, 602), nm, cn); sentence_case(t);
    toast(g, t);
}
/* 0x1803C (vue, état 0) : double-clic sur une case → l'outil de ce qui y est. Base du modèle = type − forme (0xB44DC).
   Arrêt de bus (case 0x88) → écran 0x54 ; haie (0xB44D9 & 1) : décor d'outil 1 de même base ; lac (& 0x800) : outil
   0xC ; puis, sans sens unique sur la case (ou outil sens unique déjà pris) : allée (& 2, sauf outil sens unique),
   file (& 8), petit décor posé sur la case (outil 7) ; case à sens unique : l'outil sens unique. */
static void dbl_click(Game *g, int x, int y)
{
    const Rules *R = &g->rules; Tile *t = tile_at(&g->sim, x, y);
    if (!t) return;
    int type = t->type, pr = R->props[type], base = type - R->shape[type], def = -1;
    int cur_ow = g->tool == TOOL_ITEM && g->tool_def >= 0 && g->defs[g->tool_def].kind == ITEM_ONEWAY;
    if (type == 0x88) g->bus_ask = 1;
    if (pr & 1) for (int m = 0; m < R->ndecor; m++) if (R->decor[m].tool == 1 && (R->decor[m].id & 255) == base) def = game_find_def(g, ITEM_FENCE, m);
    if (pr & 0x800) for (int m = 0; m < R->ndecor; m++) if (R->decor[m].tool == 0xC && (R->decor[m].id & 255) == base) def = game_find_def(g, ITEM_LAKE, m);
    if (!(t->flags & TF_ONEWAY) || cur_ow) {
        if ((pr & 2) && !cur_ow) def = game_find_def(g, ITEM_PATH, 0);
        if (pr & 8) def = game_find_def(g, ITEM_QUEUE, 0);
        if (t->dmodel) { int d = game_find_def(g, ITEM_TREE, t->dmodel - 1); if (d >= 0) def = d; }
    } else def = game_find_def(g, ITEM_ONEWAY, 0);
    if (def >= 0) { pince_release(g, 1); g->lg_tool = 0; select_tool(g, TOOL_ITEM, def); g->cat = g->defs[def].cat; }
}
static void bus_box(Game *g)
{
    Park *p = &g->w.park; int l = p->bus_level + 1;
    if (!(l < p->up_level) || l > 19) { g->bus_ask = 0; return; }
    char t[200]; snprintf(t, sizeof t, lang(g, 301), g->rules.bus_cap[l], (int)g->rules.bus_price[l]);
    int r = box_ask(g, "", t);
    if (!r) return;
    g->bus_ask = 0;
    if (r == 1) { p->bus_level = (int16_t)l; p->bus_cap = g->rules.bus_cap[l]; ledger(&g->sim, 0x14, -g->rules.bus_price[l]); }
}
/* ordre 0x3A (0x50CCD cas 6, « RECOMMENCER ») : le menu met la graine du moment dans l'ordre (0xD4420 / 0xD4422), l'exécuteur
   (0x2DD42) la remet dans 0xD3AF4 puis appelle 0x19EEE : monde à zéro, le joueur garde son pays (0xB7B52) ; argent = 0xD6718
   (0x1A2CA : solde au départ du parc, terrain déjà payé), prêt de la moitié en Globale si aucun parc vendu (0xD671C) ;
   B+0x3E = 0x468 + (2 − éco) × 500 (pas la formule de l'achat 0x32186). Ici l'ordre s'exécute aussitôt : le hasard
   continue donc de la même valeur. Bug d'origine corrigé : 0x19EEE remet aussi Globale (0xD66F1 = 2), 25 concurrents
   (0xD66F0 = 0xB7F8B) et le niveau Moyen (0xD66F5 = 1) ; on garde les réglages du parc en cours. */
static long restart_bal(Game *g)                                /* 0xD6718 recalculé (sauvegardes d'avant la v43) */
{
    const Park *p = &g->w.park; const Rules *r = &g->rules;
    long m = r->start_money[p->difficulty < 0 || p->difficulty > 2 ? 1 : p->difficulty];
    if (p->country >= 0 && p->country < r->ncountry) m -= (long)r->country[p->country].land * 100000;
    return m;
}
/* réglages et noms du formulaire (0xD66F0.., 0xD6690, 0xD66D0) repris du parc en cours : après un chargement, les champs
   new_* / np_* de Game ne sont pas ceux de la partie */
static void keep_settings(Game *g)
{
    const Park *p = &g->w.park;
    g->new_mode = p->mode; g->new_diff = p->difficulty; g->new_vis = p->visitors; g->new_rivals = p->rivals; g->new_force = p->rival_force;
    g->form_init = 1;
    snprintf(g->np_park, sizeof g->np_park, "%s", p->park_name); snprintf(g->np_name, sizeof g->np_name, "%s", p->owner);
    snprintf(g->np_nick, sizeof g->np_nick, "%s", p->nick);
}
static void restart_park(Game *g)
{
    const Park *p = &g->w.park;
    keep_settings(g);
    g->sel_country = p->country; g->carry = -1;
    memcpy(g->owned, p->owned, sizeof g->owned); g->nparks = p->nparks;
    g->restart = 1;
    game_new(g);
}
static void quit_box(Game *g)
{
    int rs = g->quit_ask == 2, r = box_ask(g, "", lang(g, rs ? 631 : 593));
    if (r) g->quit_ask = 0;
    if (r == 1 && rs) restart_park(g);
    else if (r == 1) { g->screen = SCREEN_MENU; FR_state = 1; g->ui.focus = 0; }
}
static void mbox_box(Game *g) { if (box_ask(g, g->mbox, "")) g->mbox[0] = 0; }
static void lg_land(Game *g)
{
    char t[160]; snprintf(t, sizeof t, lang(g, 601), land_price(g));
    int r = box_ask(g, "", t);
    if (r) land_answer(g, r == 1);
}

/* fin de l'enchère (0x7B73E → 0x7C36D) : règlement, puis parc suivant ou victoire */
static void auction_finish(Game *g)
{
    g->auc_on = 0; AU_on = 0;
    if (g->auc_bidder < 0) return;
    Park *p = &g->w.park;
    keep_settings(g);                                     /* le parc suivant garde noms et réglages (0x1A2CA : 0xD6690 / 0xD66D0) */
    g->carry = rivals_settle_sale(&g->sim, g->auc_bidder, (int32_t)g->auc_paid);
    memcpy(g->owned, p->owned, sizeof g->owned); g->nparks = p->nparks;
    int c = p->country;
    if (c >= 0 && c < 32) { if (!g->owned[c]) g->nparks++; if (g->owned[c] < 255) g->owned[c]++; }
    g->aw_seen = p->aw_year;
    int all = 1; for (int i = 0; i < g->rules.ncountry; i++) if (!g->owned[i]) all = 0;
    if (all) {                                            /* 0x5C04F(1) : tous les pays possédés */
        if (!movie_start(g, 1, 0, 0)) {
            g->carry = -1; FR_state = 1; memset(g->owned, 0, sizeof g->owned); g->nparks = 0;
            g->screen = SCREEN_MENU; toast(g, "Victory: you've had a park in every country in the world!");
        }
        return;
    }
    g->sel_country = -1;
    for (int i = 0; i < g->rules.ncountry; i++) if (!g->owned[i] && (long)g->rules.country[i].land * 100000 <= g->carry) { g->sel_country = i; break; }
    if (g->sel_country < 0) for (int i = 0; i < g->rules.ncountry; i++) if (!g->owned[i]) { g->sel_country = i; break; }
    g->screen = SCREEN_WORLD;
}
typedef struct { int obj; char name[48]; long v[4]; char s[4][24]; } ListRow;
static int LS_tab, LS_col = 1, LS_desc = 1;

/* Texte d'origine (majuscules du DOS) en phrase : « NOM DU PARC » → « Nom du parc » */
static const char *lang_nice(Game *g, int group, int k)
{
    static char buf[8][320]; static int n;
    char *b = buf[n++ & 7];
    snprintf(b, 320, "%s", lang_group(&g->lang, group, k));
    sentence_case(b);
    return b;
}

/* Objet cliqué sur une case : construction, sinon un visiteur ou un employé */
static int pick(Game *g, int tx, int ty)
{
    if (!in_map(tx, ty)) return 0;
    const Tile *t = &g->w.map[ty][tx];
    if (t->bld && g->w.o[t->bld].cls != CL_GATE) return t->bld;
    for (int k = t->occ; k; k = g->w.o[k].tnext)
        if (g->w.o[k].cls == CL_STAFF || g->w.o[k].cls == CL_INTRUDER) return k;
    return t->occ;
}
static int lg_vs(const Game *g) { (void)g; return 2; }

/* outil d'origine (0xD6670) correspondant à l'état du remake */
static int orig_tool(const Game *g)
{
    if (g->pince > 0 || g->lg_tool == 0x13) return 0x13;          /* la pince */
    if (g->w.route_edit) return 0x14;                             /* tracé de tournée */
    switch (g->tool) {
    case TOOL_NONE: return g->lg_tool == 0x15 ? 0x15 : g->lg_tool == 8 ? 8 : 0;
    case TOOL_ITEM: {
        int k = g->defs[g->tool_def].kind;
        return k == ITEM_FENCE ? 1 : k == ITEM_PATH ? 2 : k == ITEM_QUEUE ? 3 : k == ITEM_LAKE ? 4 : k == ITEM_TREE ? 9 : k == ITEM_ONEWAY ? 0xD : 5;
    }
    case TOOL_TRACK: { int md = g->rules.ride[g->track_model].mode; return md == 4 ? 4 : md == 28 ? 0x10 : 10; }
    case TOOL_DOOR: return 0x11;
    case TOOL_SIGN: return 0xE;
    default: return -1;                                           /* bulldozer : outil propre au remake */
    }
}

/* Pointeur de la souris (0x116E4, 0x7DDD7) : image MPOINTER 0xB52C1[outil 0xD6670] dans le parc, 0xB52C1[0] sur les
   écrans d'origine ; il est posé coin haut-gauche sur la souris (0x7D000), à la résolution de l'écran 640 × 480 */
int game_pointer(const Game *g)
{
    if (!g->pointer.count) return 0;
    if (g->ptr_force > 0 && g->ptr_force < g->pointer.count) return g->ptr_force;
    int t = g->screen == SCREEN_GAME && !g->lg_scr ? orig_tool(g) : 0;
    int i = t < 0 ? 4 : g->rules.tab[0x52C1 + t];                 /* bulldozer (remake) : image 4, inutilisée à l'origine */
    return i > 0 && i < g->pointer.count ? i : 0;
}

/* ===================================================== fin de partie (0x5C7D1) et alerte de faillite (état 100) */
#define CUT_EVERY 2   /* l'original enchaîne les images sans attente (vitesse du PC de l'époque) ; ici ≈ 15 images/s */

static void cut_start(Game *g, int kind)
{
    static const char *F[2][3] = { { "BUSTED.DAT", "BUSPAL.DAT", "BUSTED.ANM" }, { "TAKOVER.DAT", "TAKPAL.DAT", "TAKOVER.ANM" } };
    cutscene_free(&g->cut);
    g->cut_kind = kind; g->cut_wait = 0; g->cut_t = g->frame_count;
    g->music_state = 0;
    cutscene_load(&g->cut, g->datadir, F[kind - 1][0], F[kind - 1][1], F[kind - 1][2]);
    music_play(g->music, kind == 1 ? 0x16 : 0x14);
}

/* ============================================================== films FLC (0x5C04F → 0x60C44 / 0x5FC16)
   kind 1 : DATA/WINGAME.DAT (tous les pays possédés, 0x7C36D), script 0x5BF14 ;
   kind 2 : DATA/RIDEANI.nnn (code 14 de la fiche d'une attraction, 0x3C1CD), nnn = n° du modèle (16 → 9) :
   script 0x5BF45 (n° 6), 0x5BF99 (8), 0x5BFDF (9), sinon 0x5BF37 ; morceau 0xBA0FF[2n] (1re entrée du script,
   0x5BF37 / 0x5BF45), et le film se rejoue jusqu'à un clic si 0xBA100[2n] ≠ 0. Ordres : 'M' (0x4D) morceau
   (0x80A20), 'S' (0x53) bruitage 0x80C80 (0 : tous coupés). Avant : musique et bruitages coupés (0x80990,
   0x80DC0) ; après aussi, puis la foule si le parc est ouvert (0x80568). Cadence : 0x6123D attend
   0xBA7E8 = 2 centièmes de l'horloge DOS (pas de 5,5 centièmes) entre deux images → ~18 images/s.
   kind 3 : DATA/INTRO.DAT, l'intro (F4 du menu, qui lançait INTRO.EXE). Son lecteur (0x1064C) est le même que celui
   de MAIN.EXE ; script en 0x40710 de INTRO.EXE (7 octets : image, ordre, argument, fin à −1), lu au lancement.
   Ordres (0x10310) : 'B' musique data/music<n>-<v> (0x13A60), 'E' bruitages data/snds<n>-<q> (0x13B80), 'A' délai
   entre images (0x40A4C, 21 au départ), 'M' morceau (0x14100), 'S' bruitage (0x14480, 0 : tous coupés), 'R' bruitage
   en boucle (0x142D0, −1), 'T' arrêt d'un bruitage (0x14620, 0 : tous). Les ordres de l'image n passent avant son
   affichage, ceux de l'image 0 à l'ouverture. Cadence : minuteur 120 Hz (0x10078, diviseur 0x26AF), l'image reste
   affichée délai + 1 tops (0x10C2B). Une touche ou un clic arrête (0x4C5CE / 0x4C560). */
static int movie_file(int kind, int idx, char *nm, size_t n)
{
    if (kind == 3) snprintf(nm, n, "INTRO.DAT");
    else if (kind == 1) snprintf(nm, n, "WINGAME.DAT"); else snprintf(nm, n, "RIDEANI.%03d", idx);
    return 0;
}
static int intro_script(Game *g)                              /* INTRO.EXE, 0x40710 */
{
    if (g->in_n) return g->in_n > 0;
    char p[300]; up_path(p, g->datadir, "INTRO.EXE");
    ExeObject o; g->in_n = -1;
    if (exe_load_part(&o, p, 0x40710, 0x40710, 0x40710 + 7 * 257)) return 0;
    int n = 0;
    for (uint32_t a = 0x40710; n < 256 && a + 7 <= o.base + o.size; a += 7) {
        int16_t fr = (int16_t)exe_u16(&o, a);
        if (fr == -1) break;
        g->in_fr[n] = fr; g->in_op[n] = exe_u8(&o, a + 2); g->in_arg[n] = (int32_t)exe_u32(&o, a + 3); n++;
    }
    exe_free(&o);
    if (n) g->in_n = n;
    return n > 0;
}
static void intro_orders(Game *g, int frame)                  /* 0x10310 */
{
    while (g->mv_si < g->in_n && g->in_fr[g->mv_si] == frame) {
        int op = g->in_op[g->mv_si], arg = g->in_arg[g->mv_si];
        Music *mu = g->music;
        switch (op) {
        case 'A': case 'a': g->in_wait = arg; break;
        case 'B': case 'b': case 'E': case 'e': if (mu) music_set_bank(mu, arg); break;   /* même n° pour les deux */
        case 'M': case 'm': case 'L': case 'l': if (mu) music_play(mu, (int16_t)arg); break;
        case 'S': case 's': if (mu) { if (arg) music_sfx(mu, (int16_t)arg, 0); else music_sfx_stop_all(mu); } break;
        case 'R': case 'r': if (mu) music_sfx_loop(mu, (int16_t)arg, 127); break;
        case 'T': case 't': if (mu) { if (arg) music_sfx_stop(mu, (int16_t)arg); else music_sfx_stop_all(mu); } break;
        }
        g->mv_si++;
    }
}
static int movie_start(Game *g, int kind, int idx, int ride)
{
    if (kind == 3 && !intro_script(g)) return 0;
    if (kind == 2 && idx == 0x10) idx = 9;
    char nm[32]; movie_file(kind, idx, nm, sizeof nm);
    if (!g->mv) g->mv = calloc(1, sizeof *g->mv);
    if (!g->mv || movie_open(g->mv, g->datadir, nm)) { free(g->mv); g->mv = NULL; return 0; }
    g->mv_kind = kind; g->mv_ride = ride; g->mv_si = 0; g->mv_acc = 0;
    const uint8_t *T8 = g->rules.tab;
    int song = kind == 2 ? T8[0xA0FF + 2 * idx] : 0;
    g->mv_loop = kind == 2 ? T8[0xA100 + 2 * idx] : 0;
    g->mv_scr = kind == 1 ? 0 : idx == 6 ? 2 : idx == 8 ? 3 : idx == 9 ? 4 : 1;
    g->mv_arg0 = (g->mv_scr == 1 || (g->mv_scr == 2 && !g->mv_loop)) ? song : g->rules.mv_arg[g->mv_scr][0];
    if (g->music) { music_stop(g->music); music_sfx_stop_all(g->music); }
    g->atmos_vol = -1; g->music_state = 0;
    if (kind == 3) { g->mv_loop = 0; g->in_wait = 21; intro_orders(g, 0); g->mv_acc = g->in_wait + 1; }
    return 1;
}
static void movie_end(Game *g)
{
    int kind = g->mv_kind, ride = g->mv_ride;
    g->mv_kind = 0;
    if (g->mv) { movie_close(g->mv); free(g->mv); g->mv = NULL; }
    if (g->music) {
        music_sfx_stop_all(g->music); music_stop(g->music); music_set_bank(g->music, 0);
        if (kind != 3 && g->w.park.open) music_sfx_loop_open(g->music, SFX_ATMOS, 0);
    }
    g->atmos_vol = -1;
    if (kind == 2 && ride > 0) lg_center(g, ride);           /* 0x3C223 : la vue se centre sur l'attraction */
    if (kind == 1) {
        g->carry = -1; memset(g->owned, 0, sizeof g->owned); g->nparks = 0;
        g->screen = SCREEN_MENU; FR_state = 1; toast(g, "Victory: you've had a park in every country in the world!");
    }
}
static void movie_frame(Game *g)
{
    Ui *u = &g->ui; Movie *m = g->mv;
    if (u->pressed || u->rpressed) { u->pressed = u->rpressed = 0; movie_end(g); return; }
    if (g->mv_kind == 3) {                                       /* the intro: 1/120 s, four a step */
        for (g->mv_acc += 4; g->mv_acc > g->in_wait; ) {
            g->mv_acc -= g->in_wait + 1;
            if (!movie_next(m)) { movie_end(g); return; }
            intro_orders(g, m->frame);
        }
        lf_film(m->px, m->pal);
        return;
    }
    for (g->mv_acc += 1000 / 30; g->mv_acc >= 55; g->mv_acc -= 55) {
        if (!movie_next(m)) {
            if (!g->mv_loop) { movie_end(g); return; }
            movie_rewind(m); g->mv_si = 0;
            if (!movie_next(m)) { movie_end(g); return; }
        }
        int k = g->mv_scr;
        while (g->mv_si < 16 && g->rules.mv_frame[k][g->mv_si] == m->frame) {
            int op = g->rules.mv_op[k][g->mv_si], arg = g->mv_si == 0 ? g->mv_arg0 : g->rules.mv_arg[k][g->mv_si];
            if (op == 'M' || op == 'm') { if (arg) music_play(g->music, arg); }
            else if (op == 'S' || op == 's') { if (arg) music_sfx(g->music, arg, 0); else music_sfx_stop_all(g->music); }
            g->mv_si++;
        }
    }
    lf_film(m->px, m->pal);
}

static void cut_end(Game *g)
{
    int kind = g->cut_kind;
    cutscene_free(&g->cut); g->cut_kind = 0;
    music_stop(g->music);
    if (kind == 1) {                                       /* 0xD6652 = 0x50 : menu principal */
        g->paused = 0; FR_state = 1;
        g->carry = -1; memset(g->owned, 0, sizeof g->owned); g->nparks = 0;
        g->screen = SCREEN_MENU;
    }
}
static void cut_frame(Game *g)
{
    Ui *u = &g->ui;
    lf_film(g->cut.anm ? g->cut.px : NULL, g->cut.pal);
    if (u->pressed) { u->pressed = 0; cut_end(g); return; }
    if (!g->cut.anm) { if (g->frame_count - g->cut_t > 90) cut_end(g); return; }
    if (!g->cut_wait) {
        if ((g->frame_count - g->cut_t) % 2 == 0 && !(cutscene_next(&g->cut) && g->cut.cur <= g->cut.nframes)) { g->cut_wait = 1; g->cut_t = g->frame_count; }
    } else if (music_laps(g->music) > 0 || music_mode(g->music) == MUSIC_OFF || g->frame_count - g->cut_t > 30 * 30) cut_end(g);
}

/* état 100 (0x11E4E) : après la fin d'année, si le drapeau B+0x636 vaut 1 ; texte 6/0x5E si le cours dépasse 100
   (le parc est dans le rouge), sinon 6/0x5F */
static int bk_pending(Game *g)
{
    const Park *p = &g->w.park;
    return p->bankrupt_years == 1 && g->bk_shown != (int)(g->w.clock / YEAR) && !(p->aw_year > 0 && g->aw_seen != p->aw_year);
}

/* écrans hors du parc (menu, formulaire, carte du monde) : les clics sonnent aussi (0x576FE / 0x560D2 : BUTTON3) */
static void menu_clicks(Game *g)
{
    if (g->music && g->ui.clicks) music_sfx(g->music, g->click_snd > 0 ? g->click_snd : SFX_BUTTON, 0);
    g->ui.clicks = 0; g->click_snd = SFX_BUTTON;
}

void game_frame(Game *g)
{
    Ui *u = &g->ui;
    Sim *s = &g->sim;
    g->frame_count++;
    g->ptr_force = 0; g->ptr_pal = NULL;
    LFg = g;
    if (g->cut_kind) { cut_frame(g); music_update(g->music, 1000 / 30); return; }
    if (g->mv_kind) { movie_frame(g); music_update(g->music, 1000 / 30); return; }
    /* the boxes over the park take the clicks */
    g->land_press = 0;
    int bk = g->screen == SCREEN_GAME && bk_pending(g);
    if (g->land_ask || g->quit_ask || g->bus_ask || g->mbox[0] || bk) { g->land_press = u->pressed; u->pressed = u->rpressed = 0; }
    if (g->tool != TOOL_NONE && g->lg_tool == 8) g->lg_tool = 0;
    if (g->toast_timer > 0) g->toast_timer--;
    ui_begin(u);
    if (g->screen != SCREEN_GAME) {
        if (lgf_load(g)) lg_front(g);
        menu_clicks(g);
        if (g->toast_timer > 0) { lf_fill(0, 400 - 22, 640, 22, g->c_black); lf_mfont(g, 8, 400 - 18, g->toast, 0, g->c_white); }
    } else {
        int sp = 6, ex = 0, ey = 0;
        if (!u->focus && !RN_on) {
            if (g->held[K_LEFT])  g->w.camx -= sp;
            if (g->held[K_RIGHT]) g->w.camx += sp;
            if (g->held[K_UP])    g->w.camy -= sp;
            if (g->held[K_DOWN])  g->w.camy += sp;
        }
        if (!g->lg_scr && MB_bar < 0) {                          /* the mouse at the edge of the screen: after 0.8 s */
            if (u->my <= 1) ey = -1; else if (u->my >= 398) ey = 1;
            if (u->mx <= 1) ex = -1; else if (u->mx >= 638) ex = 1;
        }
        if (!ex && !ey) g->edge_t = -1;
        else {
            if (g->edge_t < 0) g->edge_t = (int)g->frame_count;
            if ((int)g->frame_count - g->edge_t >= 24) { g->w.camx += ex * sp; g->w.camy += ey * sp; }
        }
        tut_update(g);
        if (g->lg_scr && u->rpressed && !RN_on && g->lg_scr != 0x14E) {   /* the right button closes a screen */
            u->rpressed = 0; lf_leave(g);
            if (g->lg_scr & 0x100) lg_shut(g, 0); else lg_close(g);
        }
        if (g->w.neg_req && !g->w.neg.kind) {
            negot_start(s, g->w.neg_req);
            if (g->music && g->w.neg.kind) { music_sfx_stop_all(g->music); g->atmos_vol = -1; music_play(g->music, 0x12); g->music_state = 0; }
        }
        int awards = g->w.park.aw_year > 0 && g->aw_seen != g->w.park.aw_year;
        /* what takes the whole screen is drawn alone */
        if (g->w.neg.kind && ng_load(g)) {
            lf_begin(g);
            g->ptr_pal = &NEGPAL;
            if (lf_negot(g)) { negot_close(s); NG_on = 0; music_tempo(g->music, 100); }
            lf_present(g, &NEGPAL); u->hot_blocked = 1;
        } else if (g->wm_on && !g->quit_ask) { lg_worldmap(g); u->hot_blocked = 1; }
        else if (g->auc_on && au_load(g)) { lg_auction(g); u->hot_blocked = 1; }
        else if (awards) {
            ye_snapshot(g);
            if (aw_load(g) && AW_shown != g->w.park.aw_year) lg_awards(g); else lg_details(g);
            u->hot_blocked = 1;
        } else {
            if (g->lg_scr) lg_bar_switch(g);
            if (g->lg_scr & 0x100) ui_legacy_screen(g); else if (g->lg_scr) lg_buy_fb(g); else lg_main_view(g);
            if (g->quit_ask) quit_box(g);
            else if (g->bus_ask) bus_box(g);
            else if (g->mbox[0]) mbox_box(g);
            else if (g->land_ask) lg_land(g);
            else if (bk) bk_box(g);
        }
        g->w.watch = (int16_t)(g->selected > 0 && g->w.o[g->selected].cls == CL_PEEP ? g->selected : 0);
        if (g->screen != SCREEN_GAME) goto done;
        int over_world = !u->hot_blocked;
        if (over_world) { int wx, wy; mouse_world(g, &wx, &wy); screen_to_tile(g, wx, wy, &g->hover_tx, &g->hover_ty); }
        else g->hover_tx = g->hover_ty = -1;
        if (over_world && u->pressed && in_map(g->hover_tx, g->hover_ty) && !g->lg_scr) {   /* 0x145FB : double-clic (0xDE5A0) */
            if ((long)g->frame_count - g->dbl_frame <= 12 && g->dbl_tx == g->hover_tx && g->dbl_ty == g->hover_ty) { g->dbl_frame = -1000; dbl_click(g, g->hover_tx, g->hover_ty); }
            else { g->dbl_frame = (long)g->frame_count; g->dbl_tx = g->hover_tx; g->dbl_ty = g->hover_ty; }
        }
        int on_piece = over_world && g->tool == TOOL_TRACK && g->rules.ride[g->track_model].mode == 6 && track_at(s, g->hover_tx, g->hover_ty);
        int st_md = g->tool == TOOL_ITEM && g->tool_def >= 0 && g->defs[g->tool_def].kind == ITEM_RIDE ? g->rules.ride[g->defs[g->tool_def].model].mode : 0;
        if (u->rpressed && over_world && (st_md == 4 || st_md == 6 || st_md == 28)) {   /* 0x15FBD : orientation de la station (+0x680) + 1 & 3, toutes les stations */
            g->w.track_orient = (int16_t)((g->w.track_orient + 1) & 3); u->rpressed = 0;
        }
        if (u->rpressed && on_piece) {                   /* 0x29835 mode 2 : descendre, à 0 on retire la pièce */
            int r = g->rules.ride[g->w.o[g->track_ride].model].track == 3 ? -1 : track_height(s, g->hover_tx, g->hover_ty, -1);
            if (r == -1) remove_track(s, g->hover_tx, g->hover_ty);
            else if (r == -2) toast(g, "The track can't go down here (piece next to the station)");
            u->rpressed = 0;
        }
        if (u->rpressed && over_world && g->tool == TOOL_ITEM && g->defs[g->tool_def].kind == ITEM_ONEWAY
            && place_oneway(s, g->hover_tx, g->hover_ty, 1)) u->rpressed = 0;   /* clic droit sur une flèche : on la retire */
        pince_check(g);
        if (u->rpressed && (g->pince > 0 || (g->lg_tool && g->lg_tool != 8))) { pince_release(g, 1); g->lg_tool = 0; u->rpressed = 0; }   /* clic droit : on lâche l'outil (ajout) */
        if (u->rpressed && g->w.route_edit && cur_sel(g) > 0) { staff_route_edit(s, cur_sel(g)); u->rpressed = 0; }   /* clic droit : fin du tracé */
        if (u->rpressed && g->lg_tool == 8 && g->tool == TOOL_NONE && !g->pince) {   /* « ? » : le clic droit quitte l'outil, sans démolir */
            g->lg_tool = 0; if (g->legacy_sel == 11) g->legacy_sel = -1; u->rpressed = 0;
        }
        if (u->rpressed && over_world && (LEGACY || g->rclick_destroy) && g->tool != TOOL_DOOR && in_map(g->hover_tx, g->hover_ty)) {
            /* 0x1788D, zone 0x1D (la vue) → ordre 0x24 (0x2DAF7) sur la case visée : sens unique (drapeau 0x20) retiré,
               sinon démolition 0x205D7 (allée, file, décor, attraction, boutique…), quel que soit l'outil. Non repris : le jeu
               démolit aussi après avoir tourné une station (outil 5). */
            if (g->w.map[g->hover_ty][g->hover_tx].flags & TF_ONEWAY) place_oneway(s, g->hover_tx, g->hover_ty, 1);
            else if (!bulldoze_ask(g, g->hover_tx, g->hover_ty)) bulldoze(s, g->hover_tx, g->hover_ty);
            u->rpressed = 0;
        }
        if (u->rpressed) {
            if (g->tool != TOOL_NONE) {
                if (g->tool == TOOL_DOOR) toast(g, "Place the entrance/exit later from the ride's panel");
                g->tool = TOOL_NONE; g->w.placing = 0; g->w.place_step = 0;
                if (g->cat == CAT_BULLDOZE) g->cat = CAT_RIDES;
            } else { g->drag = 1; g->dragx = u->mx; g->dragy = u->my; }
        }
        if (g->drag) {
            if (!u->rpressed && !(u->down & 2)) g->drag = 0;
            else { const int z = 2; g->w.camx -= (u->mx - g->dragx) / z; g->w.camy -= (u->my - g->dragy) / z; g->dragx = u->mx; g->dragy = u->my; }
        }
        if (over_world && u->pressed && on_piece) {      /* 0x29835 mode 1 : monter la pièce (pas le monorail) */
            if (g->rules.ride[g->w.o[g->track_ride].model].track != 3) {
                int r = track_height(s, g->hover_tx, g->hover_ty, +1);
                if (r == -1) toast(g, "Maximum height reached");
                else if (r == -2) toast(g, "The track can't go up here (piece next to the station)");
            }
            u->pressed = 0;
        }
        if (over_world && u->pressed) {
            g->painting = 1; g->lastx = g->lasty = -1;
            const Tile *ht = in_map(g->hover_tx, g->hover_ty) ? &g->w.map[g->hover_ty][g->hover_tx] : NULL;
            if (g->tool == TOOL_NONE && g->pince > 0) {                  /* pince : poser l'employé (ordre 0x22) */
                if (!pince_drop(g, g->hover_tx, g->hover_ty)) { if (!LEGACY) { } }
                else if (!LEGACY) { }
                g->painting = 0;
            } else if (g->tool == TOOL_NONE && g->lg_tool == 0x15) {                 /* outil 0x15 : clic sur une attraction */
                int rk = pick(g, g->hover_tx, g->hover_ty);
                if (staff_send(s, g->send_staff, rk)) { if (!LEGACY) { { } g->lg_tool = 0; } }
                else if (!LEGACY) { }
            } else if (g->tool == TOOL_NONE && ht && ht->bld && g->w.o[ht->bld].cls == CL_GATE) {
                g->w.park.open = !g->w.park.open;
                toast(g, g->w.park.open ? "The park is open" : "The park is closed");
            } else if (g->tool == TOOL_NONE && g->w.route_edit && cur_sel(g) > 0 && g->w.o[cur_sel(g)].state == S_CLN_EDIT) {
                /* ordre 0x2C → 0x64CF5 : en tracé, chaque clic ajoute un point à la tournée */
                if (!staff_route_add(s, cur_sel(g), g->hover_tx, g->hover_ty)) { if (!LEGACY) { } }
                else if (!g->w.route_edit && !LEGACY) { }
            } else if (g->tool == TOOL_NONE) {
                g->selected = pick(g, g->hover_tx, g->hover_ty);
                if (LEGACY && g->lg_tool != 8 && g->selected > 0) {   /* 0x20FF5 : visiteurs, employés, intrus (2, 8, 0x18) : outil 8 seulement */
                    int c = g->w.o[g->selected].cls;
                    if (c == CL_PEEP || c == CL_STAFF || c == CL_INTRUDER) g->selected = 0;
                }
                if (g->selected && !LEGACY) staff_select(s, g->selected);   /* Legacy : 0x20FF5 ne fait que choisir (0x64387 = bouton 16) */
                if (LEGACY) {                              /* 0x1E43A : clic = choisir (jauges du panneau), double clic = écran de l'objet */
                    int o = g->selected; g->selected = 0;
                    if (o > 0 && o == g->lg_click_o && (int)(g->frame_count - g->lg_click_t) < 12) { g->lg_back = 0; lg_open_obj(g, o); }
                    if (o > 0) g->lg_selobj = o;
                    g->lg_click_o = o; g->lg_click_t = (int)g->frame_count;
                }
            } else if (g->tool == TOOL_DOOR) {
                int rr = g->w.placing, dx0, dy0, dd;
                if ((g->tut == 7 || g->tut == 8) && (!door_candidate(s, rr, g->hover_tx, g->hover_ty, &dx0, &dy0, &dd) || dx0 != g->tut_tx[0] || dy0 != g->tut_ty[0]))
                    toast(g, g->tut == 7 ? "Place the entrance on the flashing tile" : "Place the exit on the flashing tile");
                else if (!place_door(s, g->w.placing, g->hover_tx, g->hover_ty)) toast(g, "No room here for an entrance or exit");
                else if (!g->w.placing && track_mode(g, rr)) {
                    g->tool = TOOL_TRACK; g->track_ride = rr;
                    toast(g, g->rules.ride[g->w.o[rr].model].mode == 6 ? "Lay the track from the station back round to it, then link the entrance with a queue"
                           : g->rules.ride[g->w.o[rr].model].mode == 4 ? "Dig the river from the station (drag), then link the entrance with a queue"
                                                                        : "Lay the circuit from the station (drag), then link the entrance with a queue");
                }
                else if (!g->w.placing) { g->tool = TOOL_NONE; toast(g, "Link the entrance to a path with a queue"); }
                else toast(g, "Now place the exit");
            } else if (g->tool == TOOL_SIGN) {
                /* 0x20FF5 (outil 0x0E) : un clic sur une attraction, une boutique ou le portail en fait la cible (B+0x2C8) ;
                   0x2B62F : sinon premier clic = pose, clics suivants = la flèche tourne d'un quart */
                int pk = pick(g, g->hover_tx, g->hover_ty), pc = pk > 0 ? g->w.o[pk].cls : 0;
                if (pc == CL_RIDE || pc == CL_SHOP || pc == CL_GATE) { g->sign_target = pk; if (!LEGACY) { } }
                else if (!place_sign(s, g->hover_tx, g->hover_ty, g->sign_target)) toast(g, "A sign goes on a path");
            } else if (g->tool == TOOL_ITEM) {
                int k = g->defs[g->tool_def].kind;
                if (k != ITEM_PATH && k != ITEM_QUEUE) game_place(g, g->tool_def, g->hover_tx, g->hover_ty);
            }
        }
        if (!(u->down & 1)) g->painting = 0;
        if (g->painting && over_world && (g->hover_tx != g->lastx || g->hover_ty != g->lasty)) {
            g->lastx = g->hover_tx; g->lasty = g->hover_ty;
            if (g->tool == TOOL_BULLDOZE) { if (!bulldoze_ask(g, g->hover_tx, g->hover_ty)) bulldoze(s, g->hover_tx, g->hover_ty); }
            else if (g->tool == TOOL_TRACK) {
                int md = g->rules.ride[g->track_model].mode;
                if (md == 4) place_water(s, g->hover_tx, g->hover_ty);
                else if (md == 28) place_kart(s, g->hover_tx, g->hover_ty);
                else if (md == 6) place_track_model(s, g->track_model, g->hover_tx, g->hover_ty);   /* commande 0x12 : 0x29835(case, 1, modèle) */
            }
            else if (g->tool == TOOL_ITEM && (g->defs[g->tool_def].kind == ITEM_PATH || g->defs[g->tool_def].kind == ITEM_QUEUE || g->defs[g->tool_def].kind == ITEM_FENCE))
                game_place(g, g->tool_def, g->hover_tx, g->hover_ty);
        }

        if (!g->paused && !g->dem_obj && !g->lg_scr && !g->w.neg.kind && !(g->w.park.aw_year > 0 && g->aw_seen != g->w.park.aw_year) && !bk_pending(g) && g->w.park.bankrupt_years != 2 && !g->land_ask && !g->quit_ask && !g->bus_ask && !g->wm_on && !(g->mbox[0] && LEGACY))
        {   /* 0x11CB5 : vitesse 0xD6634 ; négative : un tic toutes les −n images (compteur 0xD7766), sinon n + 1 tics */
            int n;
            g->sim.autobus_off = g->bus_manual;                 /* réglage (Maj+B ou Recherche → Améliorations) */
        if (g->ospd < 0) { if (++g->spd_acc + g->ospd == 0) { g->spd_acc = 0; n = 1; } else n = 0; }
            else n = g->ospd + 1;
            for (int i = 0; i < n; i++) { if (land_due(g)) { g->land_ask = 1; break; } game_tick(g); }
        }

        if (g->w.riv.buy_note) {                               /* message 641 */
            char nm[64], wn[70], f[200], t2[110]; int o = 0; g->w.riv.buy_note = 0;
            rival_name(g, g->w.riv.buyer, nm, sizeof nm); snprintf(wn, sizeof wn, "\x01%s\x01", nm);
            snprintf(f, sizeof f, lang(g, 641), wn, g->w.riv.buyer_pct); sentence_case(f);
            for (char *c = f; *c && o < (int)sizeof t2 - 1; c++) if (*c != 1) t2[o++] = *c;
            t2[o] = 0;
            message(s, "%s", t2); toast(g, t2);
        }
        if (g->w.riv.won == 1) { g->w.riv.won = 2; message(s, "Takeover complete: you own all of a rival's shares!"); cut_start(g, 2); return; }   /* 0x5C7D1(2) */
        if (g->w.park.bankrupt_years == 2) { cut_start(g, 1); return; }                                  /* 0x5C7D1(1) */

        if (g->w.park.bankrupt_years == 2) { cut_start(g, 1); return; }
    done: ;
    }
    int maxx = MAP_W * 24 + MAP_H * 8 - world_w, maxy = MAP_H * 16 - world_h;
    if (g->w.camx < -40) g->w.camx = -40;
    if (g->w.camy < 0) g->w.camy = 0;
    if (g->w.camx > maxx) g->w.camx = (int16_t)maxx;
    if (g->w.camy > maxy) g->w.camy = (int16_t)maxy;
    lf_finish(g);
    ride_music(g);
}

void game_key(Game *g, int key, int down)
{
    if (key < 0 || key >= K__COUNT) return;
    g->held[key] = down;
    if (!down) return;
    if (g->cut_kind) { cut_end(g); return; }
    if (g->mv_kind) { movie_end(g); return; }
    int rn = key == K_ENTER || key == K_DOWN ? 1 : key == K_ESC ? 2 : key == K_LEFT ? 3 : key == K_RIGHT ? 4 : 0;
    if (g->screen != SCREEN_GAME) {
        if (key == K_ESC && g->screen == SCREEN_SETUP) { g->screen = SCREEN_MENU; FR_state = 1; return; }
        if (FR_state == 4 && g->screen == SCREEN_MENU) { if (rn) RN_key = rn; return; }
        FR_key = key; return;
    }
    if (key == K_ESC && (g->kmod & 4)) { g->quit_ask = 1; return; }
    if (key == K_ESC && g->wm_on) { g->wm_on = 0; return; }
    if (key == K_ESC && (g->pince > 0 || (g->lg_tool && g->lg_tool != 8)) && !g->lg_scr) { pince_release(g, 1); g->lg_tool = 8; return; }
    if (key == K_ESC && !g->lg_scr && g->tool != TOOL_NONE) { g->tool = TOOL_NONE; g->w.placing = 0; g->w.place_step = 0; g->lg_tool = 8; return; }
    if (key == K_ESC && MB_bar >= 0) { mb_close(); return; }
    if (RN_on && (g->lg_scr & 0x100)) { if (rn) RN_key = rn; return; }
    if ((key == K_ENTER || key == K_SPACE) && g->lg_scr == 0x14E) { RES_key = 1; return; }
    if ((key == K_ENTER || key == K_ESC) && g->lg_scr == 0x152) { STO_key = 1; return; }
    if (key == K_ESC && g->lg_scr) { lf_leave(g); lg_shut(g, 0); return; }
    if (key == K_ESC && Q_top >= 0) { qw_close(Q_top); return; }
    if (key == K_ESC) {
        if (g->selected && g->w.route_edit) staff_route_edit(&g->sim, g->selected);
        else g->quit_ask = !g->quit_ask;
        return;
    }
    if (g->ui.focus) return;
    if (key == K_SPACE || key == K_P) g->paused = !g->paused;
    if (key == K_F) { toggle_fireworks(g); return; }
    if (key == K_O) {
        park_toggle_key(g);
        toast(g, g->w.park.open ? "The park is open" : "The park is closed: visitors can no longer get in");
        return;
    }
    if (key == K_PLUS && g->speed < 4) { g->speed++; g->ospd = g->speed - 1; }
    if (key == K_MINUS && g->speed > 1) { g->speed--; g->ospd = g->speed - 1; }
    orig_keys(g, key);
}

static int cheat_mode(Game *g)                                    /* 0x2EA62 */
{
    const uint8_t *code = &g->rules.tab[0xB8C58 - 0xB0000];
    char nm[40]; snprintf(nm, sizeof nm, "%s", g->w.park.owner);
    for (char *c = nm; *c; c++) if (*c >= 'a' && *c <= 'z') *c -= 32;
    int i = 0;
    for (; code[i] && (uint8_t)((uint8_t)nm[i] << (i & 31)) == code[i]; i++) {}
    return !code[i] && !nm[i];
}
static void orig_keys(Game *g, int key)
{
    Sim *s = &g->sim; Park *p = &g->w.park; int m = g->kmod;
    if (g->ui.focus || RN_on) return;                             /* on tape un nom */
    switch (key) {
    case K_F3: if (LEGACY) { g->ospd--; g->paused = 0; } break;     /* ordre 0x42 : 0xD6634 − 1 */
    case K_F4: if (LEGACY) { g->ospd++; g->paused = 0; } break;
    case K_F5: if (LEGACY) { lf_leave(g); lg_shut(g, 0); lg_open(g, 0xF, 0); } break;   /* 0x35F21(0xF) boutiques */
    case K_F6: if (LEGACY) { lf_leave(g); lg_shut(g, 0); lg_open(g, 0xE, 0); } break;   /* attractions */
    case K_F7: if (LEGACY) { lf_leave(g); lg_shut(g, 0); lg_open(g, 0x10, 0); } break;  /* personnel */
    case K_SLASH: g->lg_adv_off = !g->lg_adv_off; break;            /* 0xD778D */
    case K_N: if (LEGACY) { lg_shut(g, 0); lg_open(g, 0x4E, 0); lf_res_open(g); } break;
    case K_S:
        if (m & 1) { if (LEGACY) { lg_shut(g, 0); lg_open(g, 0x52, 0); lf_sto_open(g); } }
        else if (m & 4) { char pth[300]; slot_path(g, 0, pth, sizeof pth); toast(g, save_write(g, pth) == 0 ? "Game saved" : "Save failed"); }
        else if (m & 2) { if (LEGACY) { lg_shut(g, 0); lg_open(g, 0x44, 0); lf_stock_open(g); } }
        else if (g->music) {                                       /* 0xBA721 / 0xBA715 basculés */
            music_sfx_enable(g->music, !music_sfx_enabled(g->music));
            music_set_mode(g->music, music_mode(g->music) == MUSIC_OFF ? MUSIC_FM : MUSIC_OFF); g->music_state = 0;
            tp_settings_save(g);
        }
        break;
    case K_L: if (m & 4) { char pth[300]; slot_path(g, 0, pth, sizeof pth); if (load_from(g, pth) == 0) toast(g, "Game loaded"); else toast(g, "Unreadable save"); } break;
    case K_LBR: if (g->music) music_set_volume(g->music, music_volume(g->music) - 4 < 0 ? 0 : music_volume(g->music) - 4); break;
    case K_RBR: if (g->music) music_set_volume(g->music, music_volume(g->music) + 4 > 0x7F ? 0x7F : music_volume(g->music) + 4); break;
    case K_T: if (m & 1) g->tiny = !g->tiny; break;            /* 0x13F56 : Maj + T, « rendre tout petit » (0xD7762) */
    case K_M: if (wm_load(g)) { g->wm_on = 1; wm_open(); } break;   /* 0x13BF3 → 0x560D2 */
   /* amélioration : vue suivante */
    case K_B: if (m & 1) { g->bus_manual = s->autobus_off = !s->autobus_off; tp_settings_save(g); toast(g, s->autobus_off ? "Automatic bus purchase: off" : "Automatic bus purchase: on"); } break;
    case K_C:
        if (cheat_mode(g)) {                                       /* ordre 0x38 */
            p->money += (m & 1) ? 0x3CB0 : 50000;   /* 0x13BF3 : Maj (bit 1) → 15 536 */
            char nm[64]; snprintf(nm, sizeof nm, "%s", p->owner); snprintf(g->mbox, sizeof g->mbox, lang(g, 531), nm);
            if (!LEGACY) { char t[200]; snprintf(t, sizeof t, "%s", g->mbox); sentence_case(t); toast(g, t); g->mbox[0] = 0; }
        }
        break;
    case K_Z:
        if (cheat_mode(g)) {
            if (m & 4) for (int k = 0; k < g->rules.nride && k < MAX_RIDE_MODELS; k++) g->w.r_avail[k] = 1;
            else if (m & 2) for (int k = 0; k < g->rules.nshop && k < MAX_SHOP_MODELS; k++) g->w.s_avail[k] = 1;
            else if (m & 1) for (int k = 0; k < g->rules.ndecor && k < MAX_DECOR; k++) g->w.d_avail[k] = 1;
        }
        break;
    case K_F8: if (cheat_mode(g) && !g->w.neg.kind) negot_start(s, 2); break;   /* 0x44EA5(2) */
    case K_8:  if (cheat_mode(g) && !g->w.neg.kind) negot_start(s, 4); break;   /* 0x44EA5(4) */
    }
}

/* ---------------------------------------------------------- partie */

void game_new(Game *g)
{
    int32_t sb = g->w.start_bal;                        /* RECOMMENCER : solde au départ du parc (0xD6718) */
    if (g->restart && !sb) sb = (int32_t)restart_bal(g);
    world_new(&g->sim, -1, g->new_diff, g->new_mode);   /* le hasard continue depuis le lancement (comme le jeu) */
    if (g->carry >= 0) {                                /* parc suivant après une vente (0x7C36D → 0x19EEE / 0x1A2CA) */
        g->w.park.money = (int32_t)g->carry; g->w.park.prev_money = g->w.park.money; g->w.park.loan = 0;
    }
    world_setup(&g->sim, g->form_init ? g->new_vis : g->new_diff, g->sel_country);
    Park *p = &g->w.park;
    memcpy(p->owned, g->owned, sizeof p->owned); p->nparks = (int16_t)g->nparks;
    g->carry = -1;
    if (g->restart) {                                   /* ordre 0x3A : 0x1A2CA, B+0x3E (0x2DD9B) */
        const Rules *r = &g->rules;
        p->money = p->prev_money = sb;
        p->loan = p->mode == 2 && !g->nparks ? sb / 2 - (sb / 2) % 50000 : 0;
        int e = p->country >= 0 && p->country < r->ncountry ? r->country[p->country].econ : 0;
        g->w.peep_base = (int16_t)(0x468 + (2 - e) * 500);
        g->restart = 0;
    }
    g->w.start_bal = p->money;                          /* 0xD6718 */
    p->rivals = (int16_t)g->new_rivals; p->rival_force = (int16_t)g->new_force;
    snprintf(p->park_name, sizeof p->park_name, "%s", g->np_park[0] ? g->np_park : "My park");
    snprintf(p->owner, sizeof p->owner, "%s", g->np_name);
    snprintf(p->nick, sizeof p->nick, "%s", g->np_nick);
    g->aw_seen = 0; g->bk_shown = -1;
    g->screen = SCREEN_GAME; g->paused = 0; g->speed = 1; g->ospd = 0; g->spd_acc = 0; g->spd_flag = 1;
    g->tool = TOOL_NONE; g->cat = CAT_RIDES; g->selected = 0; g->lg_scr = 0; g->lg_selobj = 0; g->legacy_sel = -1; g->lg_tool = 0; g->pince = 0;
    g->adv_hn = 0; g->adv_bubble = 0; g->adv_unread = 0; g->ui.focus = 0;
    g->tut = g->new_played ? 0 : -1;                     /* « Déjà joué ? NON » → 0xBA0F8 = 0 */
    if (g->tut < 0) toast(g, "Build a ride, then click the park entrance to open it");
}

void game_set_save_path(Game *g, const char *path)
{
    snprintf(g->save_path, sizeof g->save_path, "%s", path);
    FILE *f = fopen(g->save_path, "rb");
    g->has_save = f != NULL;
    if (f) fclose(f);
}

static int save_write(Game *g, const char *path)
{
    if (!path[0]) return -1;
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    g->w.magic = SAVE_MAGIC; g->w.version = SAVE_VERSION;
    int ok = fwrite(&g->w, sizeof g->w, 1, f) == 1;
    fclose(f);
    if (ok) g->has_save = 1;
    return ok ? 0 : -1;
}
int game_save(Game *g) { return save_write(g, g->save_path); }
static int save_read(const char *path, World *out)
{
    FILE *f = path[0] ? fopen(path, "rb") : NULL;
    if (!f) return -1;
    int ok = !save_head(f) && !fseek(f, 0, SEEK_SET) && fread(out, sizeof *out, 1, f) == 1;
    fclose(f);
    return ok ? 0 : -1;
}

static int load_from(Game *g, const char *path)
{
    if (save_read(path, &g->w)) return -1;
    econ_world_init(&g->sim);                                        /* sauvegarde d'avant la v42 : copies des pays et des prix */
    g->pince = 0; g->lg_tool = 0;
    for (int i = 1; i < MAX_OBJ; i++)                                /* sauvé pendant la pince : reposé là où il était */
        if (g->w.o[i].cls == CL_STAFF && g->w.o[i].state == S_HELD) staff_drop(&g->sim, i, g->w.o[i].x >> 8, g->w.o[i].y >> 8);
    g->aw_seen = g->w.park.aw_year; g->tut = -1;
    memcpy(g->owned, g->w.park.owned, sizeof g->owned); g->nparks = g->w.park.nparks; g->carry = -1;
    g->selected = 0; g->tool = TOOL_NONE; g->lg_scr = 0; g->lg_selobj = 0; g->legacy_sel = -1;
    g->screen = SCREEN_GAME;
    return 0;
}
int game_load(Game *g) { return load_from(g, g->save_path); }

/* emplacements : 10 comme l'original (0x1AF83, « JEU 00 » .. « JEU 09 », LANG groupe 2 n° 4..13) ;
   0 = sauvegarde rapide (partie.sav), 1..9 = partie1.sav… à côté */
#define NSLOT 10
static void slot_path(const Game *g, int k, char *p, size_t n)
{
    if (k == 0) { snprintf(p, n, "%s", g->save_path); return; }
    snprintf(p, n, "%s", g->save_path);
    char *dot = strrchr(p, '.'), *sl = strrchr(p, '/');
    if (dot && (!sl || dot > sl)) *dot = 0;
    size_t l = strlen(p); snprintf(p + l, n - l, "%d.sav", k);
}
typedef struct { int ok; char name[40]; int day, month, year; long money; int visitors; } SlotInfo;
static SlotInfo SLOTS[NSLOT]; static long slots_frame = -1000;

int game_init(Game *g, const char *datadir)
{
    char path[300];
    memset(g, 0, sizeof *g);
    g->carry = -1; g->spd_flag = 1; g->rclick_destroy = 1;
    g->datadir = datadir; g->bk_shown = -1; g->tut = -1; g->edge_t = -1;
    g->legacy_sel = -1; g->lg_gsel = 1; g->lg_gscale = 0;
    up_path(path, datadir, "MAIN.EXE");
    if (exe_load_object(&g->exe, path, ANY_ADDR)) return -2;
    if (rules_load(&g->rules, &g->exe)) return -3;
    exe_free(&g->exe);
    rules_relocate_riders(&g->rules, path, datadir);
    up_path(path, datadir, "SAVE/DEMO.GY");
    rules_load_template(&g->rules, path);
    if (pal_load(&g->pal, datadir, "MPALETTE.DAT")) return -1;
    memcpy(&g->vpal, &g->pal, sizeof g->vpal);
    if (spr_load(&g->blk, datadir, "MBLK-0.TAB", "MBLK-0.DAT")) return -1;
    if (spr_load(&g->spr, datadir, "MSPR-0.TAB", "MSPR-0.DAT")) return -1;
    if (spr_load(&g->pointer, datadir, "MPOINTER.TAB", "MPOINTER.DAT")) return -1;
    if (spr_load(&g->mreq, datadir, "MREQ-0.TAB", "MREQ-0.DAT")) return -1;
    if (spr_load(&g->hpanel, datadir, "MPANEL-0.TAB", "MPANEL-0.DAT")) return -1;
    if (spr_load(&g->font, datadir, "MFONT-0.TAB", "MFONT-0.DAT")) return -1;
    g->font_ok = 1;
    if (anim_load(&g->anim, datadir, "MSTA-0.ANI", "MFRA-0.ANI", "MELE-0.ANI")) return -1;
    snprintf(path, sizeof path, "%s/LANG0-0.DAT", datadir);
    if (lang_load(&g->lang, path)) return -1;
    g->music = music_new(datadir);
    g->sim.w = &g->w; g->sim.r = &g->rules; g->sim.anim = &g->anim;
    g->fb = LF; g->fb.h = world_h;
    g->c_white = (uint8_t)pal_nearest(&g->pal, 255, 255, 255);
    g->c_black = (uint8_t)pal_nearest(&g->pal, 0, 0, 0);
    g->c_red   = (uint8_t)pal_nearest(&g->pal, 230, 30, 30);
    g->c_green = (uint8_t)pal_nearest(&g->pal, 40, 220, 40);
    g->c_yellow = (uint8_t)pal_nearest(&g->pal, 250, 200, 40);
    g->c_brown = (uint8_t)pal_nearest(&g->pal, 140, 90, 40);
    g->c_vomit = (uint8_t)pal_nearest(&g->pal, 150, 190, 60);
    build_defs(g);
    g->speed = 1; g->new_diff = 0; g->new_mode = 1;
    for (int i = 0; i < g->rules.ncountry; i++) if (g->rules.country[i].land == 0) { g->sel_country = i; break; }
    g->hover_tx = g->hover_ty = -1;
    g->screen = SCREEN_MENU; FR_state = 0;
    return 0;
}

/* the lessons: the step's text in the adviser's bubble; a click on the adviser ends them */
static void tut_bubble(Game *g)
{
    int h = lf_sh(&g->mreq, 20, 2), y = 400 - 0x2C - h - 2;
    lf_spr(&g->mreq, 20, 0, y, 2, -1);
    if (g->tut == 26) return;
    char t[300]; snprintf(t, sizeof t, "%s%s", lang_nice(g, 25, g->tut), g->tut == 1 || g->tut >= 27 ? " (Click on me to end the lessons.)" : "");
    lf_bubble(g, t);
    if (lmpress && lmx < lf_sw(&g->mreq, 20, 2) && lmy >= y && lmy < y + h) {
        memcpy(g->w.r_avail, g->tut_ravail, sizeof g->tut_ravail); memcpy(g->w.s_avail, g->tut_savail, sizeof g->tut_savail);
        g->tut = -1; lmpress = 0; g->ui.pressed = 0; g->ui.clicks++;
    }
}

static void tut_marks(Game *g)                                   /* the icon to press blinks */
{
    static const uint8_t icon[4] = { [CAT_RIDES] = 6, [CAT_SHOPS] = 7, [CAT_PATHS] = 4, [CAT_STAFF] = 9 };
    if (g->tut_tab < 0 || g->tut_tab > 3 || (g->frame_count & 16)) return;
    LfPE q = lf_pe(g, icon[g->tut_tab]); int c = g->c_yellow;
    lf_fill(q.x0, q.y0 - 2, q.x1 - q.x0, 4, c); lf_fill(q.x0, q.y1 - 6, q.x1 - q.x0, 4, c);
    lf_fill(q.x0, q.y0, 4, q.y1 - q.y0 - 4, c); lf_fill(q.x1 - 4, q.y0, 4, q.y1 - q.y0 - 4, c);
}

/* the boxes over the park */
static int box_ask(Game *g, const char *title, const char *text)
{
    lf_mouse(g, g->land_press);
    int r = lf_yesno(g, title, text);
    lmpress = 0; g->ui.hot_blocked = 1;
    return r;
}

static void bk_box(Game *g)
{
    if (box_ask(g, "", lang_nice(g, 6, g->w.park.share_price > 100 ? 0x5E : 0x5F))) g->bk_shown = (int)(g->w.clock / YEAR);
}

/* a saved park is the World as it is in memory: its size and its version are looked at before it is read */
static int save_head(FILE *f)
{
    uint32_t v[2];
    fseek(f, 0, SEEK_END); long n = ftell(f);
    if (n != (long)sizeof(World)) return -1;
    fseek(f, (long)offsetof(World, magic), SEEK_SET);
    if (fread(&v[0], 4, 1, f) != 1) return -1;
    fseek(f, (long)offsetof(World, version), SEEK_SET);
    if (fread(&v[1], 4, 1, f) != 1) return -1;
    return v[0] == SAVE_MAGIC && v[1] == SAVE_VERSION ? 0 : -1;
}

static int save_name(const char *path, char *name)               /* only the park's name */
{
    FILE *f = path[0] ? fopen(path, "rb") : NULL;
    if (!f) return -1;
    size_t n = sizeof ((World *)0)->park.park_name;
    int ok = !save_head(f) && !fseek(f, (long)offsetof(World, park.park_name), SEEK_SET) && fread(name, n, 1, f) == 1;
    fclose(f);
    if (ok) name[n - 1] = 0;
    return ok ? 0 : -1;
}

int game_film(Game *g, int n)                                    /* (for tests) 0: the intro; 100, 101: the endings; else a ride's */
{
    if (n >= 100) { cut_start(g, n - 99); return 1; }
    return n ? movie_start(g, 2, n, 0) : movie_start(g, 3, 0, 0);
}

/* the 1994 demonstration park (SAVE/DEMO.GY) */
int game_demo(Game *g)
{
    char path[300]; DosSave ds;
    up_path(path, g->datadir, "SAVE/DEMO.GY");
    if (dos_load(&ds, path)) return 0;
    int n = dos_import(&g->sim, &ds, 4, NULL);
    dos_free(&ds);
    if (n <= 0) return 0;
    g->w.start_bal = (int32_t)restart_bal(g);
    econ_world_init(&g->sim);
    g->pince = 0; g->lg_tool = 0; g->toast_timer = 0; g->w.msg_new = 0; g->w.nnews = 0;
    g->aw_seen = g->w.park.aw_year; g->tut = -1; g->bk_shown = -1;
    memcpy(g->owned, g->w.park.owned, sizeof g->owned); g->nparks = g->w.park.nparks; g->carry = -1;
    g->selected = 0; g->tool = TOOL_NONE; g->lg_scr = 0; g->lg_selobj = 0; g->legacy_sel = -1;
    g->screen = SCREEN_GAME; g->paused = 0;
    return 1;
}
