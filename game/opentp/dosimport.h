/* OpenTP - lecture des sauvegardes du jeu d'origine (SAVE/<nom>.G0 .. .G9, .GY) pour la comparaison DOS / remake.
   Le fichier du joueur est lu tel quel ; rien n'en est recopié dans le projet. Format : re/NOTES.md,
   « Sauvegardes d'origine ». */
#ifndef OTP_DOSIMPORT_H
#define OTP_DOSIMPORT_H
#include <stdint.h>
#include <stdio.h>
#include "sim.h"

/* Décalages des blocs dans le fichier (table 0xB1515) */
enum {
    DS_J = 0x00000, DS_MAP = 0x03552, DS_OBJ = 0x07552, DS_CLOCK = 0x41EDE, DS_RNG = 0x41EE2,
    DS_B = 0x41F08,            /* 0xD443C : 5 fiches de 0x6C2 (B, joueurs 0 à 4) */
    DS_K = 0x440F4, DS_RIDES = 0x47ACA, DS_SHOPS = 0x493CA, DS_DECOR = 0x49B50, DS_STAFF = 0x49FEA,
    DS_STOCK = 0x4A206, DS_COUNTRY = 0x4A2CD, DS_NAMES = 0x4A589, DS_TICKS = 0x4A618,
    DS_SIZE = 304668
};
#define DS_NOBJ 1200
#define DS_OBJSZ 200
#define DS_JSZ 0x222
#define DS_KSZ 0x250
#define DS_BSZ 0x6C2

typedef struct { uint8_t *d; long n; } DosSave;

int  dos_load(DosSave *ds, const char *path);       /* 0 = lue (taille 304 668 vérifiée) */
void dos_free(DosSave *ds);

/* Étapes de l'import (cumulatives) : 1 globales (fiches J / K / B, horloge, hasard, modèles vivants, stocks, pays),
   2 carte, 3 bâtiments et personnel, 4 visiteurs et bus. Le monde est d'abord remis à neuf (world_new).
   log : ce qui n'est pas repris ou reste approché (NULL = rien) ; renvoie le nombre d'objets importés. */
int  dos_import(Sim *s, const DosSave *ds, int stage, FILE *log);

/* Relevé commun aux deux côtés (sauvegarde d'origine ou monde du remake) */
typedef struct {
    int32_t clock, ticks, money, loan, k_happy, present, peeps, staff, rides, shops;
    int32_t carried, served, wear, dirt_tiles, leavers, happy_out, year_visitors, rides_out;
    int32_t peep_happy, peep_money, peep_food, peep_drink, peep_stay;   /* sommes sur les visiteurs */
    int32_t last_bus, penalty, rep, bus_x, bus_state;
    int32_t led[32];
    int32_t k_decor, peep_calls, flung;   /* flung : visiteurs à bonheur ≤ −900 (éjectés : 0x253BD pose −1000) */             /* K+0x37 : Σ des bonus de décor (0x277E1) */             /* livre de comptes : somme par catégorie */
    int32_t pst[96];             /* visiteurs par état (+0x0C) */
    int32_t stock[NSTOCK];
    int32_t ride_carried[32], ride_wear[32], ride_nrides[32], shop_served[32], ride_obj[32]; int nride, nshop;
} DosStats;
void dos_stats_save(const DosSave *ds, DosStats *st);
void dos_stats_world(Sim *s, DosStats *st);

#endif
