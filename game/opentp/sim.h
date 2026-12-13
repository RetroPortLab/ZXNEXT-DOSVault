/* OpenTP - simulation : structures et règles communes.
   Tout ce qui est décrit ici vient de re/NOTES.md et re/findings/ (comportement de MAIN.EXE
   réécrit dans nos mots) ; les valeurs de tables sont lues dans la copie du joueur.
   PROVISOIRE = valeur ou règle non encore retrouvée dans le jeu d'origine. */
#ifndef OTP_SIM_H
#define OTP_SIM_H
#include <stdint.h>
#include "assets.h"
#include "exe.h"

#define MAP_W 64
#define MAP_H 64
#define MAX_OBJ 1400
#define MAX_RIDE_MODELS 32
#define MAX_SHOP_MODELS 20
#define MAX_STAFF_TYPES 9
#define MAX_DECOR 20
#define NSTOCK 6
#define LEDGER_LINES 49

/* Temps (rapport économie) : 1 000 ticks = un mois, 12 000 = un an */
#define MONTH 1000
#define YEAR 12000

/* Classes d'objets (champ +4 de MAIN.EXE) */
enum { CL_FREE = 0, CL_PEEP = 2, CL_RIDE = 4, CL_DOOR = 6, CL_STAFF = 8, CL_SHOP = 10, CL_BUS = 14,
       CL_FX = 20, CL_TOILET = 24, CL_INTRUDER = 26, CL_GATE = 40 /* portail : objet propre au remake */,
       CL_SIGN = 42 /* panneau : objet 0x14 en état 8 dans MAIN.EXE */, CL_TRACK = 18 /* pièce de voie */,
       CL_CAR = 46 /* voiture de montagnes russes : objet classe 0x0E dans MAIN.EXE (comme le bus) */,
       CL_BARRIER = 48 /* barrière de réparation : objet 0x14 en état 2 dans MAIN.EXE (0x33742, dessin 0x1F8F8) */ };

/* États des visiteurs (+0x0C) */
enum { P_BOAT = 18, P_KART = 54, P_FLY = 50, P_FLY2 = 68, P_FLY3 = 70,
       P_ARRIVE = 2, P_GATE = 4, P_LOST = 6, P_WALK = 8, P_QWALK = 10, P_QWAIT = 12, P_RIDE = 14,
       P_UNLOAD = 16, P_SHOPGO = 20, P_GAME = 22, P_BACK = 24, P_PAUSE = 26, P_BUS = 28, P_EXIT = 30,
       P_STUCK = 32, P_BUSQ = 34, P_QADV = 52, P_SHOPWAIT = 56, P_SERVED = 58, P_FPAUSE = 60,
       P_VOMIT = 62, P_LEAVE = 64, P_FLOOR = 66, P_DIRECT = 74, P_TOILGO = 76, P_TOILET = 78 };
/* États du bus */
enum { BUS_DRIVE = 0x14, BUS_UNLOAD = 0x16, BUS_WAIT = 0x18, BUS_ABSENT = 0x1A };
/* États du personnel (classe 8) */
enum { S_ART_IDLE = 2, S_ART_WALK = 4, S_ART_SHOW = 6, S_MEC_IDLE = 8, S_MEC_WALK = 10, S_MEC_ARRIVE = 12,
       S_MEC_REPAIR = 14, S_MEC_DONE = 16, S_MEC_GO = 18, S_MEC_HOME = 20, S_CLN_START = 22, S_CLN_WALK = 24, S_CLN_OFF = 26, S_CLN_MOW = 30,
       S_CLN_SWEEP = 28, S_CLN_GOTO = 34, S_CLN_TOILGO = 38, S_CLN_TOILET = 40, S_CLN_SHOW = 44, S_CLN_EDIT = 46, S_CLN_ROUTE = 48, S_CLN_BACK = 50, S_GRD_IDLE = 52,
       S_GRD_WALK = 54, S_GRD_EXPEL = 56, S_STRIKE_GO = 58, S_STRIKE = 60, S_STRIKE_BACK = 62, S_ART_HURT = 63,
       S_HELD = 42 /* tenu par la pince (0x15FBD cas 0x10) : aucun traitement dans 0x21681 */ };
/* Catégories d'employés (+0x32 du type) */
enum { SC_ARTIST = 0, SC_MECHANIC = 1, SC_CLEANER = 2, SC_GUARD = 3 };

/* Propriétés des types de case (table 0xB44D9) */
enum { TP_FENCE = 0x1, TP_PATH = 0x2, TP_RIDE = 0x4, TP_QUEUE = 0x8, TP_QEND = 0x10, TP_RAIL = 0x40, TP_GATE = 0x80,
       TP_SHOP = 0x100, TP_LAKE = 0x800, TP_ROAD = 0x1000, TP_DOOR = 0x4000, TP_BUILDING = 0x8000 };
/* Octet de drapeaux d'une case */
enum { TF_DIRT = 0x07, TF_FORBID = 0x08, TF_SIGN = 0x10, TF_ONEWAY = 0x20 };
/* Types de case utiles */
enum { T_QUEUE = 121, T_DOORTILE = 134, T_BUSSTOP = 136, T_SHOP = 158, T_RUBBLE = 40, T_TOILET = 103,
       T_PARKEXIT = 237, T_ROAD = 241, T_ROADBUS = 242, T_LAKE = 184 };
/* Masques d'obstacles de la recherche de chemin 0x349EB */
#define MASK_PEEP 0x29CD
#define MASK_STUCK 0x29C1
#define MASK_PATHS 0x1A     /* 0x63E5D : variante du chercheur de chemin qui ne marche que sur allées, files et entrées */
#define MASK_ARTIST 0x39C5
#define MASK_MECH 0x39C1

/* produit 32 bits avec débordement modulo 2^32, comme imul sur x86 (pas de comportement indéfini en C) */
#define IMUL32(a, b) ((int32_t)((uint32_t)(int32_t)(a) * (uint32_t)(int32_t)(b)))

typedef struct {
    uint8_t type, flags, decor, dmodel; /* type de case = n° de tuile MBLK ; decor = arbre (sprite MBLK) ; dmodel = petit décor posé (modèle + 1) */
    int16_t occ;                       /* premier objet mobile présent sur la case */
    int16_t bld;                       /* objet bâti qui occupe la case (attraction, boutique, porte…) */
} Tile;

/* Objet du monde (fiche de 200 octets de MAIN.EXE ; ici des champs nommés) */
typedef struct {
    uint8_t cls, state, saved, sub;    /* +4, +0x0C, +0x0D, sous-étape */
    int32_t x, y;                      /* +6/+8 : octet haut = case, octet bas = position dans la case */
    int16_t dir, speed, steps;         /* +0x12, +0x13, +0x14 */
    int16_t frame, ftick, anim;        /* frame MFRA courante, compteur, animation de base */
    int16_t tnext, tile;               /* chaînage sur la case */
    int16_t link, next, follower;      /* +0x16 cible, +0x47 liste, +0x1E suiveur */
    int16_t gx, gy;                    /* +0x56/+0x57 cible de la recherche de chemin */
    int16_t bx, by, bdir;              /* case et direction sauvegardées (retour de boutique…) */
    int16_t detour, dx, dy;            /* contournement : côté (+5 bits 4-5) et point de sortie (+0x71) */
    /* visiteur */
    int16_t type, happy, food, drink, nausea, rides, carry, drop, mood;  /* +0x59 +0x54 +0x50 +0x51 +0xC6 +0x81 +0x63 +0xC7 +0x84 */
    int32_t money, stay;               /* +0x6F, +0x82 */
    int32_t born, last, since;         /* +0x5B, +0x75, +0x20 */
    uint32_t ridden;                   /* +0x18 : bits « attraction déjà faite » */
    uint16_t owned;                    /* +0x52 : objets possédés */
    int16_t in_park, variant, pause_cd, resume, calls; /* +0x4F, +0x5A, +0x8B, +0xBC, +0xB3 */
    int16_t bubble, bubble_frame, bubble_timer, last_bubble;
    int16_t carry_anim;                /* +0x8C : objet porté */
    /* bâtiments (attraction, boutique, toilettes, porte) et personnel */
    int16_t model, ax, ay;             /* modèle, case d'ancrage */
    int16_t phase, timer, delay, ride_time, seats, aboard, depart, loops, nrides;
    int32_t wear, carried, served, prizes, cost, owed;  /* +0x2E +0x3C +0x14 +0x94 +0x5B +0x38 */
    int32_t built, waiting;            /* +0x3E, +0x2A */
    int16_t head, open, mech, door, exitdoor, player, serv_frame, saved_anim, show_idx;
    int16_t stage_frame, show_frame;   /* spectacle : R+0x87 (décor, toujours dessiné) et R+0x89 (numéro en cours) */
    int16_t salary, hired_month, count_a, count_b, post_x, post_y, flags;
    int16_t mow_x, mow_y, mow_d, count_c;   /* tonte : origine du carré 6×6 (+0x64/+0x65), sens (+0x61) ; cases tondues (remake) */
    int16_t sign_dir[3], sign_tgt[3];
    int16_t height, shape2;
    int16_t lp_anim, lp_frames, lp_list; /* pièce de tête d'un looping : +0x90 animation avec voiture, +0x80 images, +0x7A voitures dedans */
    int16_t lp_next, lp_frame, lp_head;  /* voiture : +0x7A suivante dans la boucle, +0x7C image, +0x7E pièce de tête */
    int16_t fall;
    int16_t fly_z, fly_vz, fly_g, fly_b, fly_s1, fly_s2, fly_hold; /* vol d'un éjecté : +0x5F hauteur, +0x65 vitesse, +0x34 pesanteur, +0xC4 rebonds, +0xB1/+0xB2, +0x64 */
    int16_t kdir;                        /* +0xC5 : sens d'une voiture qui tourne sur elle-même */                        /* voiture déraillée : +0x98 hauteur restante */            /* pièce de voie : +0x79 hauteur, +0x44 forme dessinée (+0x0C forme dans state) */
    int16_t spd_saved;                 /* +0x58 : vitesse à pied, rendue en fin de tour (bateau, voiture) */
    /* tournée d'un employé (0x64641) : +0x9C 8 cases (−1 = fin), +0xAC / +0xAD indices (suivi / aperçu), +0xAE/+0xAF
       case de retour, +0xB0 dernier point atteint en aperçu ; rt_pick = +5 bit 2 (désigné par le joueur) */
    int16_t route[8], rt_i, rt_j, rt_x, rt_y, rt_shown, rt_pick, rt_ret;
    int16_t nobub, fount, decor_t, qflag;   /* qflag = +0x4C */     /* +5 bit 2 (bulle « déjà ça » sautée), +5 bit 8 (fontaine vue), +0x96 (horloge >> 7 du dernier décor admiré) */
    int16_t cash;                      /* +5 bit 1 : vient de payer (0x68616) → CASH au dessin en état 24, effacé au 1er pas */
    int16_t umbrella;                  /* +5 bit 0x80 : diverti par un artiste sous la pluie (0x32BCF), jamais effacé ; protégé de la météo */
    int16_t seen;                      /* +5 bit 0x40 : posé par l'affichage (0x1D270) quand le visiteur est à l'écran et +0x8B ≤ 0 */
    int16_t qslot;                     /* +0x28 : pas de la file du bus (0xB8B9C) quand il y est rangé */  /* panneau : +0x66.. sens et +0x69.. cible (attraction, boutique, sortie) */
} Obj;

typedef struct { uint8_t cat, day, month; int32_t amount; } LedgerLine;

typedef struct {
    int16_t qty, ordered, delay, elapsed, cost;   /* 0xD3C00 : stock, commande en route, délai, compteur */
} Stock;

/* Fiche du parc et du joueur (0xCF1E0, 0xD3B00, 0xD443C réunies) */
typedef struct {
    int32_t money, loan, committed, prev_money, profit;
    int16_t open, entry_price, happy_hi, happy_lo;
    int16_t fw; int32_t fw_start;   /* feux d'artifice : P+0x77 (touche F, 0x14521), P+0x78 heure de départ (−1 éteints) */
    int32_t present, year_visitors, total_visitors, year_entries;
    int16_t nrides, ntoilets, intruders, guards, ndecor, lakes, ejected;   /* lakes : +0x7E, cases de lac */
    int32_t excite_sum, seats_sum, games_sum;          /* +0x8A, +0x8E, +0x105 */
    int16_t last_bus, bus_level, bus_cap;               /* +0x47, +0x49, +0x48 */
    int16_t size_s, factor, hunger, dirtiness, contagion, tolerance, rep, rep_prev; /* +0x04 +0x08 +0x0A +0x0B +0x0D +0x06 +0x21 +0x22 */
    int32_t happy_out, leaver_rides, leavers;           /* +0x43, B+0x6B8, B+0x6BC */
    int16_t penalty;                                    /* B+0x6C0 */
    int32_t dirt, toilet_use;                           /* +0x80, +0x84 */
    int32_t last_intruders;
    int32_t value, build_spend[10];                     /* +0x19, J+0x37 */
    int16_t shares_total, shares_avail; int32_t share_price, share_prev;
    int16_t bankrupt_years;
    int16_t warehouse_level, warehouse_max; int32_t warehouse_cap;
    int16_t up_level;                                   /* +0x4A : niveau des améliorations (recherche 5), max 19 */
    Stock stock[NSTOCK];
    /* livre de comptes */
    LedgerLine ledger[LEDGER_LINES]; int16_t nledger;
    int32_t led_open;                  /* B+0x42 : solde au début du livre (0x78B53) */
    int32_t m_income, m_expense, m_entries, m_shops, m_wages;
    int32_t hist[7][3][12];
    int32_t ghist[9][3][12];  /* séries des graphiques d'origine (0x5877B / 0x11C45) : J+0xDD argent, B+0x492 recettes, B+0x526 dépenses,
                                 B+0x5EF bus, J+0x16D valeur des actions, B+0x2D6 entrées, B+0x36A boutiques, B+0x3FE salaires, J+0x1FD classement */   /* recettes, dépenses, entrées, boutiques, salaires, argent, visiteurs ; échelles mois/an/4 ans */
    /* recherche */
    int16_t res_total, res_free, res_budget[6]; int32_t res_points[6], res_spent[6], res_cost[6];
    int16_t res_done[6];
    /* humeur (barres) */
    int16_t n_unhappy, n_meh, n_happy;
    int16_t price_pct;                                  /* +0x2C0 : accueil du prix d'entrée (%) */
    int16_t country, difficulty, mode;
    int16_t visitors, rivals, rival_force;   /* formulaire de nouvelle partie : 0xD66F2 visiteurs, 0xD66F6 / 0xD66F7 concurrents */
    char park_name[40], owner[32], nick[32];
    /* négociations (0x44EA5 / 0x46F27) */
    int16_t wage[MAX_STAFF_TYPES];                      /* +0x24 des types de personnel (0xD35C0), modifié par les accords */
    int16_t wage_idx, supply_idx;                       /* P+0xCA, P+0xE5 (100 au départ) */
    int32_t t_wage, t_supply;                           /* P+0xC6, P+0xE1 : dernière négociation */
    int16_t fired;                                      /* P+0xC4 : employés licenciés (cumul) */
    uint8_t strike, fail_w, fail_s;                     /* B+0x681 grève, B+0x682 / +0x683 désaccords en cours */
    int32_t retry_w, retry_s;                           /* 0xD3BB0, 0xD3BAC */
    int16_t neg_mood; int32_t neg_last;                 /* 0xD7808, 0xD77D4 (globaux jamais remis à 0) */
    int16_t econ_idx;                                   /* 0xD668C : conjoncture (7 au départ) */
    int16_t neg_min_art, neg_cln, neg_mec;
    /* récompenses (0x76FA3) */
    int32_t res_done_pts;                               /* P+0x12C : points de recherche convertis en résultats */
    int16_t destroyed;                                  /* P+0x9F : attractions détruites */
    int16_t bus_avg;                                    /* P+0x51 : capacité moyenne du bus sur l'année (0x68E34) */
    uint8_t cst_h; uint16_t cst_n, riv_len, kart_len; int32_t cst_v;   /* B+0x641/0x642/0x644, B+0x648/0x64A : records */
    uint8_t aw[9]; int32_t aw_prize; int16_t aw_year;
    uint8_t owned[32]; int16_t nparks;                  /* 0xD66F8 / 0xD671C : pays où le joueur a déjà eu un parc */   /* résultat de l'année (0xB79FE.. : notes 1-5 et drapeaux) */              /* B+0x613 / +0x615 / +0x617 : salaires annoncés */
} Park;

/* Concurrents : fiches d'origine (octets aux décalages de MAIN.EXE), voir rivals.c */
#define NPLAYERS 25
typedef struct {
    uint8_t J[NPLAYERS][0x222];      /* fiches joueurs 0xD3B00 (index 0 = joueur humain) */
    uint8_t K[NPLAYERS][0x250];      /* fiches de parc 0xCF1E0 */
    int8_t  owner[32];               /* 0xB7B52 : joueur installé dans chaque pays (−1 libre) */
    int16_t created, conj2;          /* 0xD77A2 parcs créés ; 0xD668E (intérêts des concurrents) */
    int32_t last_buy;                /* B+0x67C : dernier achat d'une action du joueur humain */
    int16_t buyer, buyer_pct;        /* B+0x637 / B+0x63C : dernier acheteur d'actions du joueur (message 641) */
    int16_t won, lost, buy_note;     /* OPA réussie par le joueur / parc du joueur racheté / message 641 à afficher */
} Rivals;

/* Séance de négociation en cours (variables 0xD77E4..0xD780C et locales de 0x44EA5) */
typedef struct {
    int kind;                       /* 0 aucune, 2 salaires, 4 marchandises */
    int floor, max, mid, span;      /* 0xD77F8, 0xD7800, 0xD77EC, 0xD77E4 (dixièmes de %) */
    int demand, offer, last_offer;  /* 0xD7804, 0xD77FC, 0xD77F0 */
    int timer, round, result;       /* local_60 (620), local_64, local_14 : 0 en cours, 1 échec, 2 accord */
    int needle, needle_to;          /* local_30 / local_54 : aiguille de l'adversaire (affichage, rattrapage 1/image) */
} Negot;

typedef struct {
    uint32_t magic, version;
    Tile map[MAP_H][MAP_W];
    Obj o[MAX_OBJ];
    Park park;
    int32_t clock, ticks;          /* horloge 0xD3AFC, compteur des mises à jour 0xD3AF8 */
    uint32_t rng;
    int16_t bus;                   /* objet bus (unique) */
    int16_t stop_x, stop_y;        /* arrêt de bus (case 0x88) */
    int16_t meet_x, meet_y;        /* case de rassemblement devant l'arrêt (joueur +0x2CA) */
    int16_t gate_x, gate_y, exit_x, exit_y, wall_y;   /* wall_y : rangée du mur d'enceinte (dehors = au-delà) */
    int16_t camx, camy;
    int16_t placing, place_step;   /* attraction dont on pose l'entrée (1) puis la sortie (2) */
    int16_t pl_px, pl_py, pl_qx, pl_qy;   /* plateforme ouverte (0xD662E), file raccordée (0xD662C) */
    uint8_t pl_ptype, pl_etype, pl_xtype; /* types à rendre : plateforme (0xD662A), case d'entrée (+0x2BA) */
    /* état vivant des modèles (copies 0xCCED0 / 0xD3C62 / 0xCCA70 modifiées par le jeu) */
    int16_t r_excite[MAX_RIDE_MODELS], r_seats[MAX_RIDE_MODELS], r_dur[MAX_RIDE_MODELS], r_rel[MAX_RIDE_MODELS];
    int32_t r_cost[MAX_RIDE_MODELS];
    uint8_t r_avail[MAX_RIDE_MODELS], r_version[MAX_RIDE_MODELS], r_count[MAX_RIDE_MODELS];
    int16_t s_price[MAX_SHOP_MODELS], s_value[MAX_SHOP_MODELS], s_seas[MAX_SHOP_MODELS], s_chance[MAX_SHOP_MODELS];
    uint8_t s_avail[MAX_SHOP_MODELS], s_count[MAX_SHOP_MODELS];
    uint8_t new_item;                  /* 0xD7768 : nouveauté trouvée par la recherche (voyant du panneau) */
    uint8_t d_avail[MAX_DECOR];
    int16_t st_level[MAX_STAFF_TYPES], st_count[MAX_STAFF_TYPES];
    int16_t watch;
    int16_t sel_obj, route_edit;   /* 0xD6678 : objet sélectionné ; outil 0x14 (tracé de tournée) actif — posés par l'interface */
    int16_t track_orient;
    int16_t news_kind[8], news_model[8], nnews, res_flash;   /* res_flash = 0xD7768 : icône Recherche qui clignote */   /* nouveautés de la recherche à annoncer (1 attraction, 2 boutique, 3 équipement) */          /* +0x680 de la fiche du joueur : orientation d'une station à circuit (0..3, 2 au départ) */                 /* 0xD6678 : visiteur suivi dans la fiche (bulles plus fréquentes) */
    char msg[96]; int16_t msg_new;
    /* conseiller (0x5CBDB) : message courant (n° de LANG groupe 7, arguments), compteurs par règle */
    int16_t adv_cur, adv_id, adv_new, adv_name; int32_t stuck_count, lost_count, leave_count; int16_t mouse_x;   /* mouse_x : 0xBECAC, posé par l'interface */   /* +0x634 / +0x632 / +0x630 : visiteurs coincés / égarés / partants, recomptés à chaque top */ int32_t adv_a[2]; int32_t adv_last[48]; uint8_t adv_cnt[48];
    Rivals riv;
    Negot neg; int16_t neg_req;    /* séance en cours ; écran demandé par 0x12B1F (2 ou 4) */
    int16_t weather, wind, wcount; int32_t wstart;   /* 0xB14CC (1 pluie, 2 neige, 4 orage), 0xB14CB, 0xB14D1, 0xB14CD */
    int16_t pathdist[MAP_H][MAP_W];   /* distance au portail par les allées (-1 = pas de chemin) */  /* dernier message pour l'interface */
    char mname[4][32][17];   /* noms donnés aux modèles (0x793B1, fiche vivante +0) : attractions, boutiques, personnel, décor ; "" = nom LANG. Toujours en dernier (sauvegardes v38) */
    uint8_t d_count[MAX_DECOR];   /* +0x37 de 0xCCA70 : décors posés par modèle (0x40DA6 / 0x40E92), montré par les listes rapides ; v40 */
    int32_t ye_now[10], ye_last[10]; int16_t ye_year;   /* détails de fin d'année (0x7C36D) : cette année, B+0x694..0x6B4 l'an dernier ; v41 */
    /* inflation 0x51111 (v42) : la table des pays 0xB7B38 (+9 inflation, +0xB intérêt, +0xF impôt local) et les prix
       sont modifiés en cours de partie ; s_cost = prix des boutiques (+0x27 de 0xD3C84), peep_base = B+0x3E ;
       tax_paid = B+0x68C (impôts locaux de l'année) ; econ_init : copies faites */
    int32_t s_cost[MAX_SHOP_MODELS], tax_paid;
    int16_t c_infl[32], c_int[32], c_tax[32], peep_base;
    uint8_t econ_init;
    int32_t start_bal;             /* 0xD6718 : argent au départ de ce parc (terrain payé), repris par RECOMMENCER et la carte du monde ; v43 */
} World;

/* ------------------------------------------------- règles lues dans MAIN.EXE */
typedef struct {
    int lang, cost, seats, rel, excite, dur, mode, naus, track, delay, bit, destroy, subx, suby, desc;
    int music;                 /* +0xB7 : morceau joué quand elle tourne à l'écran (0x1D87A) */
    int an_idle, an_run, an_stop, icon, obj_off, ent_off, exit_off, research, avail;
    int stage_anim, show_no;           /* spectacle : +0xBC (décor posé en R+0x87), +0xBE (n° de spectacle → R+0x59) */
    int ntiles; int16_t toff[22]; uint16_t ttype[22]; uint8_t side[22];
    int8_t tdx[22], tdy[22];
    int loop_frames;                   /* +0xB2 (0xCCF82) : images d'un looping / tire-bouchon */
    int door_kind;                     /* +0x2E (0xCCEFE) : 0x26A = entrée dessinée par orientation (0xB7AE2), 0 = aucune */
    int piece_cost;                    /* +0xBA (0xCCF8A) : prix d'une pièce de voie */
} RideModel;

typedef struct {
    int lang, cat, gives, icon, serv, ntiles; int16_t toff[9]; int8_t tdx[9], tdy[9];
    int cost, value, price, qfood, qdrink, mask, carry_anim, litter, chance, seas_type, seas,
        win, lose, research, avail, stock, appeal, desc, goods;
} ShopModel;

typedef struct { int lang, salary, walk, idle, act, init, cat, hurt, desc; } StaffType;
typedef struct { int lang, anim, id, cost, tool, research, kind, under, dur, qmax, places, avail, desc; } DecorModel;
typedef struct { int name, land, pop[3], inflation, interest, econ, taxfree, tax, climate, terrain, special, mx, my, cw, ch, diff; } Country;   /* cw / ch : zone cliquable +0x18 / +0x19 */

typedef struct {
    uint16_t props[256]; uint8_t shape[256];
    uint8_t exits[64];        /* 0xB4990 : forme -> sorties (bits N1 E2 S4 O8) */
    int8_t forced[64];        /* 0xB533A */
    uint8_t path_type[256];   /* 0xB4D5A */
    uint8_t queue_shape[16];  /* 0xB8BEF */
    uint8_t border[5];        /* 0xB7E12 : bordure posée le long des allées selon y % 5 */
    uint8_t qexits[18];       /* 0xB49C1 (formes 0..17) */
    uint8_t qdir[16];         /* 0xB4B14 : masque d'une seule sortie → sens */
    uint8_t qx[32];           /* 0xB49D3 : sorties d'une case de file selon sa forme (0x243DD) */
    /* circuits (rivière, circuit auto) */
    int8_t  tr_launch[11];    /* 0xB493A : forme de la case voisine de la station -> sens de départ (−1 aucun) */
    uint8_t tr_speed[8];      /* 0xB49E5 : vitesse de l'attraction (+0x13) -> vitesse du bateau / de la voiture */
    uint8_t tr_pick[16];      /* 0xB4970 : masque de sorties -> sens */
    uint8_t tr_turn[11];      /* 0xB4965 : bonus de bonheur des virages (voitures) */
    uint8_t tr_open[24];      /* 0xB8BD8 : forme -> bout libre (bit) */
    uint8_t tr_shape[16];     /* 0xB8C01 : masque de raccords -> forme */
    uint8_t tr_conn[24];      /* 0xB8BB0 : forme -> ses deux raccords (bits) */
    uint8_t path_bridge[18];  /* 0xB8BC6 : 16/17 = formes de pont sur allée */
    uint8_t queue_bridge[18]; /* 0xB8BEF : 16/17 = formes de pont sur file */
    int16_t trk_base[4];      /* 0xB4397 (10 octets / type de voie) : 1re animation des pièces */
    uint8_t trk_shape[16];    /* 0xB8C11 : raccords -> forme de pièce (255 = impossible) */
    uint8_t trk_exits[24];    /* 0xB7B21 : forme de pièce -> sorties */
    uint8_t trk_in[48];       /* 0xB7AEA : deux bits d'arrivée par forme (parcours 0x43689) */
    uint8_t trk_rec[4][24][25]; /* fiches de forme (pointeur 0xB4399) : +5 animations de voiture par sens,
                                   +0xD accélération par sens, +0x11 sorties, +0x12.. hauteur, +0x15 son */
    int16_t trk_cost[15], trk_fun[15];
    int16_t pause_var[4], kspin[4];
    uint16_t own_anim[16];            /* 0xB53A2 : animation de l'objet porté, par bit de +0x52 */
    int16_t loop_grav[256];   /* 0xB4E90 : freinage dans un looping selon l'avancement (× 13 / 256) */ /* 0xB5302 prix d'une pièce / 0xB531E bonheur, selon la hauteur */
    int8_t  slope_ns[5], slope_ew[5]; /* 0xB8C25 / 0xB8C2F [écart −2..2] : forme dessinée d'une pente */
    int8_t  car_dir[4];
    /* stations à circuit, par orientation (0x2EBB7, fiches de 0x1D octets à 0xB7A45) */
    uint8_t fence_shape[16], fence_mask[16]; /* 0xB8BA0 raccords -> forme ; 0xB4980 forme -> raccords (haies, murs, barrières) */
    struct { int8_t dx, dy, ax, ay, bx, by; uint8_t ma, mb, sel; } lake[9];  /* 0xB8F44 (10 octets) */
    uint8_t lake_sh[2][16];   /* 0xB8F9E / 0xB8FAE */
    int8_t  fount_dx[6], fount_dy[6]; /* 0xB8FBE : emprise d'une fontaine (genre 4) */
    int16_t st_exit[4];          /* 0xB7A45 : case de sortie (décalage de case) */
    int8_t  st_px[4][5], st_py[4][5]; /* 0xB7A47 / 0xB7A49 : les 5 pièces posées avec une station de montagnes russes */
    int16_t st_door[4];          /* 0xB7AE2 : animation de l'entrée-station (+0x2E = 0x26A) */
    int16_t door_dir_anim[4];    /* 0xB7ADA : animation d'entrée ordinaire selon le sens */       /* 0xB8FCC : sens de la 1re voiture selon le côté de la station */
    uint8_t days[12];         /* 0xB7E06 */
    uint8_t bus_cap[20]; int32_t bus_price[20];   /* 0xB78CC / 0xB787C : 20 niveaux */
    int32_t start_money[3];
    int16_t depreciation[10];
    int16_t ware_cap[20]; int32_t ware_price[20];   /* 0xB7930 / 0xB78E0 : 20 niveaux */
    int16_t peep_anim[8][18], intruder_anim[5][5], show[4][8];
    RideModel ride[MAX_RIDE_MODELS]; int nride;
    ShopModel shop[MAX_SHOP_MODELS]; int nshop;
    StaffType staff[MAX_STAFF_TYPES]; int nstaff;
    DecorModel decor[MAX_DECOR]; int ndecor;
    int16_t stock_lang[NSTOCK], stock_cost[NSTOCK], stock_init[NSTOCK];
    int16_t adv_rule[48], adv_wait[48], adv_hold[48]; int nadv;   /* 0xBA144 : règles du conseiller (n°, A, B) */
    Country country[32]; int ncountry;
    int16_t bus_anim[2][3];
    int nent; int16_t ent_off[32], ent_obj[32], ent_tile[32];   /* 0xB4CCA : abords de l'entrée du parc */
    int16_t maze_fx[9][3];                      /* 0xB4E5A : labyrinthe, 9 animations spéciales (anim, dx, dy) */
    int16_t maze_walk[8];                       /* 0xB4A0E + type × 0x24 : visiteur montré dans le labyrinthe */
    int16_t mec_idle[16];                       /* 0xB8CA0 : enchaînement des animations de repos du mécanicien (fin 0) */
    int16_t mv_frame[5][16]; uint8_t mv_op[5][16]; uint16_t mv_arg[5][16];   /* scripts des films (code 0x5BF14…), fin = −1 */
    uint16_t rider_spr[8][47];                  /* 0xB9A78 : sprite d'un passager selon le type de visiteur */                     /* 0xB7870 : avant, milieu (répété), arrière */
    int have_tmpl;                              /* carte d'origine (SAVE/DEMO.GY) : abords du parc */
    uint8_t tmpl_type[MAP_H][MAP_W], tmpl_flags[MAP_H][MAP_W];
    /* légende des pensées 0xB7958 (bonnes) / 0xB79AD (mauvaises) : 5 octets = bulle, texte (groupe 19), catégorie */
    int nthought[2]; struct { int16_t anim; uint8_t text, cat; } thought[2][32];
    int ngate; struct { int16_t x, y, subx, suby, frame, state; } gate[8];   /* objets classe 0x14 du portail */
    uint8_t tab[0x10000];              /* copie de 0xB0000..0xBFFFF : tables de l'IA des concurrents (lues par rivals.c) */
} Rules;

/* Contexte de simulation */
typedef struct Sim {
    World *w;
    const Rules *r;
    const AnimSet *anim;
    uint8_t sfx_q[32]; int sfx_n;     /* sons demandés par la simulation (SNDS0 : n° de fiche) */
    int8_t sfx_tx[32], sfx_ty[32];    /* case d'origine du son (−1 : sans position) — son positionnel du remake */
    int adv_help;                     /* 0xD661E : aide de la souris (0x149A4), lue par la règle 12 du conseiller */
    int train_go;                     /* amélioration du remake : un train non plein part après une attente (0 = original) */
    int autobus_off;                  /* 0xD7763 = 0 (Maj + B) : achat automatique du bus coupé ; 1 au lancement (0x129F1) */
    int32_t res_next[6];              /* 0xD3588 : coût de la prochaine découverte de chaque domaine (jauges de l'écran de recherche) */
    uint32_t rnd_count;               /* tirages du hasard depuis le lancement (comparaison DOS : la graine sauvée dit combien le jeu en a fait) */
} Sim;
/* bruitages (SNDS0-*.TAB) */
enum { SFX_BUTTON = 1, SFX_BUSCOME = 3, SFX_BUSAWAY = 4, SFX_DIG = 6, SFX_CASH = 16, SFX_FLUSH = 20, SFX_TRACK = 9, SFX_SICK = 13, SFX_THUNDER = 15,
       SFX_ATMOS = 21, SFX_EXPLODE = 35, SFX_HURRAY2 = 40, SFX_THUG = 45, SFX_CRY = 47, SFX_RESEARCH = 48 };
void sfx(Sim *s, int id);
void sfx_at(Sim *s, int id, int tx, int ty);   /* même son, avec la case d'où il vient */

extern const int DX[4], DY[4];

/* rules.c */
int  rules_load(Rules *r, const ExeObject *exe);
void rules_relocate_riders(Rules *r, const char *exepath, const char *datadir);
void rules_load_template(Rules *r, const char *save_path);
int  outside_park(Sim *s, int y);

/* world.c : objets, cases, hasard, livre de comptes */
int  rnd(Sim *s, int n);
void weather_tick(Sim *s);   /* 0x12B1F : début / fin d'un épisode de mauvais temps (tous les 64 tops) */
int  in_map(int x, int y);
Tile *tile_at(Sim *s, int x, int y);
int  props_at(Sim *s, int x, int y);
int  obj_new(Sim *s, int cls);
void obj_free(Sim *s, int i);
void obj_place(Sim *s, int i);
void obj_unplace(Sim *s, int i);
void obj_center(Sim *s, int i, int tx, int ty);
int  obj_tx(const Obj *o);
int  obj_ty(const Obj *o);
void obj_move(Sim *s, int i);
int  anim_step(Sim *s, Obj *o, int every);  /* avance d'une frame tous les `every` ticks ; 1 = fin d'animation */
void obj_set_anim(Sim *s, Obj *o, int anim);
int  frame_is_last(Sim *s, int frame);
void ledger(Sim *s, int cat, int32_t amount);
void message(Sim *s, const char *fmt, ...);
int  pathfind(Sim *s, int i, int limit, int mask);
int  peep_force_pause(Sim *s, int i);
int  dir_to(int fx, int fy, int tx, int ty);
int  count_on_tile(Sim *s, int x, int y, int cls, int state);
void world_new(Sim *s, int seed, int difficulty, int mode);
/* Réglages du formulaire de nouvelle partie et pays choisi sur la carte du monde, après world_new :
   visitors = 0xD66F2 (heureux / normaux / râleurs), country = n° de pays (son prix est payé) */
void world_setup(Sim *s, int visitors, int country);
void world_tick(Sim *s);
void day_month_year(const Sim *s, int *day, int *month, int *year);

/* build.c : pose et démolition */
int  place_path(Sim *s, int x, int y);
int  place_queue(Sim *s, int x, int y);
int  place_track_model(Sim *s, int model, int x, int y);   /* outil voie (10) : prolonge une voie du même type */
int  place_oneway(Sim *s, int x, int y, int remove);   /* 0x2B576 : flèche de sens unique sur une allée */
int  place_water(Sim *s, int x, int y);   /* 0x29340 */
int  place_kart(Sim *s, int x, int y);    /* 0x29686 */
int  track_at(Sim *s, int x, int y);
int  place_track(Sim *s, int ride, int x, int y);   /* 0x29835 */
int  place_track_ex(Sim *s, int ride, int x, int y, int fixed);
int  station_at(Sim *s, int x, int y);
int  remove_track(Sim *s, int x, int y);            /* 0x2C6B8 */
int  track_height(Sim *s, int x, int y, int delta);
int  place_loop(Sim *s, int model, int x, int y);
int  place_fence(Sim *s, int model, int x, int y);  /* 0x287D8 */
int  place_lake(Sim *s, int model, int x, int y, int remove);   /* 0x412E0 */   /* 0x29E03 : looping, tire-bouchon, plongeon */ /* 0x2A2F1 : 1 ok, −1 hors limites, −2 bloqué */
int  coaster_open(Sim *s, int ride);                /* bouton « ouvrir » : 0x43689 + 0x41936 */
void coaster_close(Sim *s, int ride);
void mono_demolish(Sim *s, int ride);   /* 0x31748 : démolition d'une station de monorail (la ligne continue) */
void car_tick(Sim *s, int i);
int  place_ride(Sim *s, int model, int ax, int ay);
int  door_candidate(Sim *s, int ride, int hx, int hy, int *ox, int *oy, int *odir);
int  place_door(Sim *s, int ride, int hx, int hy);
void door_face(Sim *s, int door, int dir);
int  door_hover(Sim *s, int ride, int hx, int hy);
int  place_sign(Sim *s, int x, int y, int target);
int  sign_at(Sim *s, int x, int y);
int  place_shop(Sim *s, int model, int ax, int ay);
int  place_toilet(Sim *s, int model, int x, int y);
int  place_tree(Sim *s, int x, int y, int sprite);
int  hire_staff(Sim *s, int type, int x, int y);
void staff_select(Sim *s, int i);                /* 0x64387 bouton 0x10 : employé désigné */
void staff_route_edit(Sim *s, int i);
void negot_check(Sim *s);                         /* 0x12B1F, toutes les 64 ticks après 24 000 */
void negot_start(Sim *s, int kind);
int  negot_frame(Sim *s, int dir);               /* une image ; dir −1/0/+1 ; renvoie le résultat (0 en cours) */
void negot_close(Sim *s);
void strike_tick(Sim *s, int i);
void coaster_records(Sim *s, int ri);
int  ride_call_mechanic(Sim *s, int ri);         /* 0x3302A */             /* 0x43689(·, 1) */
int32_t rivals_awards(Sim *s);
int  rivals_next_bidder(Sim *s, int32_t price, int cur);
int32_t rivals_sale_price(Sim *s);
int  rivals_can_sell(Sim *s);
int32_t rivals_settle_sale(Sim *s, int winner, int32_t paid);                    /* 0x76FA3 : récompenses de l'année (joueur humain) */
void rivals_init(Sim *s, int count, int force);   /* nouvelle partie : fiches 0xBA840, joueur humain créé */
void rivals_tick(Sim *s);                         /* 0x12B1F : 0x6EE22 chaque tick, 0x49B5B après 2 000 (Business) */
int32_t rivals_year_a(Sim *s);                    /* 0x729D8 : valeur, dividendes, faillites ; renvoie Σ prêts */
void rivals_year_b(Sim *s);                       /* cumuls, cours (0x4ADE6), arrivée de concurrents (0x7401C) */
int  rivals_buy(Sim *s, int player);              /* le joueur humain achète / vend une action (0x4A571 / 0x4AAF1) */
int  rivals_sell(Sim *s, int player);
void rivals_share_cmd(Sim *s, int target, int buy);   /* ordres 0x2E / 0x30 : achat / vente d'une action par le joueur */
int32_t rivals_holdings_value(Sim *s);
int  rivals_player_rank(Sim *s);
int  rivals_rank_lists(Sim *s, int l[7][NPLAYERS]);   /* classements affichés en fin d'année (0x7401C) */
int32_t rivals_player_k32(Sim *s, int off);
void    rivals_player_set_k32(Sim *s, int off, int32_t v);   /* 0x68E34 : statistiques du joueur posées dans sa fiche K */      /* K+off (32 bits) du joueur */                 /* J+0x95 du joueur (somme des rangs) */
void rivals_split(Sim *s, int park);            /* Σ actions détenues par le joueur × cours */
void rivals_sync_in(Sim *s);                      /* parc humain → fiches */
void rivals_sync_out(Sim *s);                     /* fiches → parc humain (actions) */                  /* états 58, 60, 62 */            /* bouton 0x15 : tracer / arrêter de tracer */
void staff_route_clear(Sim *s, int i);           /* bouton 0x11 : effacer la tournée */
void staff_designate(Sim *s, int i);             /* 0x64387(0x10) complet : désigner, ou renvoyer au travail */
void staff_drop(Sim *s, int i, int x, int y);    /* 0x348ED (ordre 0x22) : l'employé tenu est reposé */
int  staff_send(Sim *s, int i, int ride);        /* 0x20FF5, outil 0x15 : envoyer le mécanicien libre */
int  staff_route_add(Sim *s, int i, int x, int y);   /* 0x64CF5 : un point de plus (8 au plus) */
int  staff_route_path(Sim *s, int i, int16_t *tiles, int max);   /* 0x64940 : cases de la tournée, pour le dessin */
void fire_staff(Sim *s, int i);
int  bulldoze(Sim *s, int x, int y);
void demolish(Sim *s, int i);
void refresh_path(Sim *s, int x, int y);
int  ride_fits(Sim *s, int model, int ax, int ay);
int  shop_fits(Sim *s, int model, int ax, int ay);

/* peep.c */
int  peep_create(Sim *s, int x, int y);
void peep_tick(Sim *s, int i);
void peep_epilogue_reset(Sim *s);
void peep_leave_park(Sim *s, int i);
int  peep_mood(Sim *s, int i);
void peep_board(Sim *s, int ride, int p);
void peep_set_walk_anim(Sim *s, Obj *o);
int  peeps_wants_leave(Sim *s, Obj *o, int limit);

/* ride.c : attractions, boutiques, toilettes */
void ride_tick(Sim *s, int i);
void shop_tick(Sim *s, int i);
void ride_unload(Sim *s, int ride, int p);
void track_unload(Sim *s, int ride, int p);
void peep_track(Sim *s, int p);
void peep_eject(Sim *s, int p, int type, int from, int speed);   /* 0x66189 */
void ride_evacuate(Sim *s, int ride);
int  shop_decide(Sim *s, int p, int shop, int bubbles);
int  shop_transaction(Sim *s, int p);
int  queue_ride_at(Sim *s, int x, int y);
void ride_pay_owed(Sim *s, Obj *r, int cat);

/* staff.c */
void staff_tick(Sim *s, int i);
void intruder_tick(Sim *s, int i);
void intruders_spawn(Sim *s);
void mech_sanity(Sim *s);           /* remake : réparations abandonnées (attraction restée fermée, réservation, barrières) */

/* economy.c */
void econ_month(Sim *s);
void econ_year(Sim *s);
void econ_world_init(Sim *s);                     /* copies modifiables (pays, prix des boutiques, B+0x3E) */
int  econ_interest(Sim *s, int country);           /* taux d'intérêt courant du pays (centièmes de %) */
void rivals_inflation(Sim *s);                    /* 0x51111 : impôts locaux, inflation des prix, dérive des pays */
void econ_stock_tick(Sim *s);
int  econ_bus_passengers(Sim *s, int side_effects);
int  econ_borrow(Sim *s);
int  econ_repay(Sim *s);
int  econ_loan_max(Sim *s);
void advisor_tick(Sim *s);                       /* 0x5CBDB, toutes les 64 tops */
int  econ_grow_warehouse(Sim *s);                 /* écran des stocks : agrandir l'entrepôt */
void econ_order_stock(Sim *s, int n, int qty);

#endif
