/* Parcs concurrents (mode Globale) : fiches joueurs 0xD3B00 (25 × 0x222) et fiches de parc 0xCF1E0 (25 × 0x250).
   Les concurrents n'ont pas de carte : le jeu les simule par des compteurs agrégés. On garde ici les fiches
   telles quelles (octets aux mêmes décalages que MAIN.EXE) et on réécrit la logique fonction par fonction :
     0x7085C  modèle de visiteurs et de recettes d'un parc IA (une fois par « mois » du parc)
     0x6EE22  mois de chaque parc (salaires, personnel, boutiques, attractions, prêts)
     0x6E7E6  création des parcs (type 7 → 3)
     0x49B5B  bourse de l'IA ; 0x4A571 achat / 0x4AAF1 vente d'une action
   Les tables de réglage de l'IA (0xBDxxx / 0xBExxx, modèles 0xB171A / 0xB301A) sont lues dans MAIN.EXE. */
#include "sim.h"
#include <string.h>
#include <stdio.h>

#define W (s->w)
#define P (&s->w->park)

typedef struct __attribute__((packed)) { int32_t v; } p32;
typedef struct __attribute__((packed)) { int16_t v; } p16;
typedef struct __attribute__((packed)) { uint16_t v; } pu16;
/* accès aux champs d'une fiche (lvalues, sans contrainte d'alignement) */
#define I_(b, o) (((p32 *)((b) + (o)))->v)
#define S_(b, o) (((p16 *)((b) + (o)))->v)
#define U_(b, o) (((pu16 *)((b) + (o)))->v)
#define B_(b, o) (*(uint8_t *)((b) + (o)))
#define C_(b, o) (*(int8_t *)((b) + (o)))

/* tables de MAIN.EXE (adresse absolue) */
static int     X8(Sim *s, uint32_t a)  { return a >= 0xB0000 && a < 0xC0000 ? s->r->tab[a - 0xB0000] : 0; }
static int     XC(Sim *s, uint32_t a)  { return (int8_t)X8(s, a); }
static int     X16(Sim *s, uint32_t a) { return X8(s, a) | X8(s, a + 1) << 8; }
static int     XS16(Sim *s, uint32_t a){ return (int16_t)X16(s, a); }
static int32_t X32(Sim *s, uint32_t a) { return (int32_t)((uint32_t)X16(s, a) | (uint32_t)X16(s, a + 2) << 16); }

/* 32 bits signés divisés comme le code d'origine (troncature vers zéro) */
static int32_t dv(int32_t a, int32_t b) { return b ? a / b : 0; }

/* ======================================================= 0x7085C : visiteurs */
/* K = fiche du parc, J = fiche du joueur (argent J+10). Les retouches de 0xD3818 (parc du joueur humain,
   selon la météo 0xB14CC) sont de toute façon inertes : le bloc ne s'exécute que si K+0x76 ≠ 0, champ jamais écrit. */
static void rival_visitors(Sim *s, uint8_t *K, uint8_t *J)
{
    int32_t l28 = 0, l2c = 0, l70 = 0, l68 = 0, l5c = 0, l34 = 0;
    if (!B_(K, 0x18)) return;
    /* K+0xB6 (argent moyen des visiteurs) et K+0xBA sont NON signés dans 0x7085C : comparaisons, décalages et divisions
       non signés (un argent moyen qui passe sous 0 devient très grand, relevé DOS du parc de démo) */
    if (3000 < (uint32_t)I_(K, 0xBA)) l34 = (int16_t)((uint32_t)(S_(K, 0x1F) * (I_(K, 0xBA) - 3000)) >> 11);
    if (4000 < I_(K, 0xBE)) l34 += S_(K, 0x1F) * (I_(K, 0xBE) - 4000) / 0x2000;
    {
        int n = B_(K, 0x82), q = (n * 3000) >> 3;
        if (q < I_(K, 0xBE) && n) l34 += dv(S_(K, 0x1F) * (I_(K, 0xBE) - q), n * 3000 - q);
    }
    l34 = l34 * 3 / 4;
    if (S_(K, 0x1F) < l34) l34 = S_(K, 0x1F);
    if (50 < l34) l34 = 50;
    if (l34 < 0) l34 = 0;
    I_(K, 0x43) += l34 * I_(K, 0xAE);
    I_(K, 0xAA) -= l34 * I_(K, 0xAE);

    int32_t u4 = 0;                                            /* arrivées */
    if (!(I_(K, 0x8A) < 2 || 799 < S_(K, 0x1F))) {
        int32_t att = (I_(K, 0x105) >> 1) + I_(K, 0x8A);
        int32_t u9 = (S_(K, 0x1D) - ((S_(K, 0x04) * att) >> 7)) * (C_(K, 0x21) + B_(K, 0x48));
        int32_t l24 = (att * S_(K, 0x04)) >> 7;
        int32_t dd = (int32_t)(((uint32_t)(u9 >> 15) << 16) | ((uint32_t)u9 & 0xFFFF));   /* DX:AX */
        u4 = (B_(K, 0x48) + C_(K, 0x21)) - dv(dd, l24);
        if (u4 < 0) u4 = 0;
        else if (B_(K, 0x48) < u4) u4 = B_(K, 0x48);
        if (800 < u4 + S_(K, 0x1F)) u4 = 0;
    }
    int32_t s5 = (int16_t)(u4 * 3 / 4);
    B_(K, 0x47) = (uint8_t)s5;
    S_(K, 0x33) += (int16_t)s5;
    int32_t stay = S_(K, 0x1F) - l34, u9 = stay + s5;
    if (u9 < 1) {
        I_(K, 0xAE) = 0; S_(K, 0xB2) = 0; S_(K, 0xB4) = 0; I_(K, 0xB6) = 0; I_(K, 0xBA) = 0; I_(K, 0xBE) = 0;
    } else {
        I_(K, 0xAE) = (I_(K, 0xAE) * stay + s5 * 50) / u9;
        S_(K, 0xB2) = (int16_t)(S_(K, 0xB2) * stay / u9);
        S_(K, 0xB4) = (int16_t)(stay * S_(K, 0xB4) / u9);
        I_(K, 0xB6) = (int32_t)((uint32_t)((2000 - U_(K, 0x1D)) * s5 + I_(K, 0xB6) * stay) / (uint32_t)u9);
        I_(K, 0xBA) = (int32_t)((uint32_t)(stay * I_(K, 0xBA)) / (uint32_t)u9);
        I_(K, 0xBE) = stay * I_(K, 0xBE) / u9;
    }
    S_(K, 0x1F) += (int16_t)s5;
    S_(K, 0x1F) -= (int16_t)l34;
    I_(J, 10) += S_(K, 0x1D) * s5;
    I_(K, 0x23) += s5 * S_(K, 0x1D);

    if (0 < S_(K, 0x1F)) {
        int32_t N = S_(K, 0x1F);
        if (S_(K, 0x52)) {
            S_(K, 0xF6) -= S_(K, 0x52); S_(K, 0x102) -= S_(K, 0x52); S_(K, 0xD4) -= S_(K, 0x52);
            int32_t u = N < S_(K, 0x52) * 8 * B_(K, 0xE7) ? N : 0;
            I_(K, 0xAA) = I_(K, 0xAE) * (N - u) + u * (I_(K, 0xAE) - 100);
            I_(K, 0xAE) = I_(K, 0xAA) / N;
        }
        if (S_(K, 0xDA)) S_(K, 0x52) -= S_(K, 0xDA);
        if (S_(K, 0x52) < 0) S_(K, 0x52) = 0;
        if (B_(K, 0x77) == 1) I_(K, 0xAE) += 100;
        /* nourriture (0xEC boutiques) puis boissons (0xF8) */
        for (int pass = 0; pass < 2; pass++) {
            int nb = B_(K, pass ? 0xF8 : 0xEC), cap = B_(K, pass ? 0xF9 : 0xED), lim = pass ? 0x102 : 0xF6;
            int pa = pass ? 0xFA : 0xEE, pb = pass ? 0xFC : 0xF0, pr = pass ? 0xFE : 0xF2, pc = pass ? 0x100 : 0xF4;
            int16_t guard = pass ? S_(K, 0xB4) : S_(K, 0xB2);
            int16_t gq = pass ? S_(K, 0xFC) : S_(K, 0xEE);
            if (!(guard < 7 && 0 < gq && S_(K, 0x80) < 0xFA)) continue;
            int32_t acc = 0, l3c = 0;
            for (int u = nb; 0 < u; u--) {
                int32_t t = N * (12000 - I_(K, 0xBE)) / 12000;
                acc += l3c < 1 ? t : t / l3c;
                l3c += 4 - (nb ? B_(K, 0x82) / nb : 0);
            }
            /* la formule d'origine lit les prix de la nourriture (0xF2 / 0xF4) dans les deux passes */
            int32_t w = ((int32_t)((uint32_t)I_(K, 0xB6) >> 4) + I_(K, 0xAE) / 4 + (S_(K, 0xEE) + S_(K, 0xF0)) * 0x80 + nb * 0x40
                         + (S_(K, 0xB2) + S_(K, 0xB4)) * -0x40) - S_(K, 0xF2) / 2 - (dv(S_(K, 0xF2) * 100, S_(K, 0xF4)) - 0x7D);
            int32_t L = (int16_t)(acc * w / 1024);
            if (cap * S_(K, lim) < L) L = (int16_t)(S_(K, lim) * cap);
            else if (N * 2 < L) L = (int16_t)(N * 2);
            else if (L < 0) L = 0;
            S_(K, 0x80) += (int16_t)(L / 4);
            S_(K, lim) = cap ? (int16_t)((cap * S_(K, lim) - L) / cap) : 0;
            S_(K, 0xB2) = (int16_t)(((N - L) * S_(K, 0xB2) + (S_(K, 0xB2) + S_(K, pa) * 4) * L) / N);
            S_(K, 0xB4) = (int16_t)(((N - L) * S_(K, 0xB4) + (S_(K, pb) * 4 + S_(K, 0xB4)) * L) / N);
            I_(K, 0xB6) = (int32_t)((uint32_t)(L * (I_(K, 0xB6) - U_(K, pr)) + (N - L) * I_(K, 0xB6)) / (uint32_t)N);
            I_(J, 10) += L * (S_(K, pr) - S_(K, pc));
            I_(K, 0x2B) += (S_(K, pr) - S_(K, pc)) * L;
            int32_t q = dv(S_(K, pr) * 100, S_(K, pc)) - 0x7D;
            I_(K, 0xAA) = (N - L) * I_(K, 0xAE) + ((I_(K, 0xAE) + S_(K, 0xB2) + S_(K, 0xB4)) - q / 4) * L;
            I_(K, 0xAE) = I_(K, 0xAA) / N;
            if (pass) l2c = L; else l28 = L;
        }
        if (B_(K, 0x83)) {                                     /* toilettes */
            int n83 = B_(K, 0x83);
            int32_t l4c = (S_(K, 0x88) << 7) / n83;
            int32_t cap = l4c * n83 / 4;
            if (I_(K, 0x84) < cap) {
                if (S_(K, 0xB2) < 3 || 5 < S_(K, 0xB2)) { if (5 < S_(K, 0xB2)) l70 = N; }
                else l70 = N / (7 - S_(K, 0xB2));
                if (S_(K, 0xB4) < 3 || 5 < S_(K, 0xB4)) { if (5 < S_(K, 0xB4)) l70 += N; }
                else l70 += N / (7 - S_(K, 0xB4));
                if (N < l70) l70 = N;
                if (cap - I_(K, 0x84) < l70) l70 = cap - I_(K, 0x84);
                int32_t l60 = l4c * n83 * l4c / 0x4000;
                if (l70 < l60) l60 = l70;
                I_(K, 0xAA) = (N - l60) * I_(K, 0xAE) + (((I_(K, 0xAE) - I_(K, 0x84) / n83) + S_(K, 0xB2) * -4 + S_(K, 0xB4) * -4) - l4c / 4) * l60;
                I_(K, 0xAE) = I_(K, 0xAA) / N;
                S_(K, 0xB2) = (int16_t)(S_(K, 0xB2) * (N - l60) / N);
                S_(K, 0xB4) = (int16_t)(S_(K, 0xB4) * (N - l60) / N);
                I_(K, 0xBE) = ((N - l60) * I_(K, 0xBE) + l60 * ((l4c * -2 + 600) * 2 + I_(K, 0xBE))) / N;
            }
        }
        if (s5 && B_(K, 0xE7)) {                               /* boutiques de souvenirs (ballons…) */
            int32_t l30 = s5 * B_(K, 0xE7);
            l30 = l30 * ((int32_t)((uint32_t)I_(K, 0xB6) >> 3) + I_(K, 0xAE) + dv(S_(K, 0xE8) * 100, S_(K, 0xEA)) * 4 - 500) / 512;
            if (B_(K, 0xE7) * s5 < l30) l30 = s5 * B_(K, 0xE7);
            else if (l30 < 0) l30 = 0;
            I_(K, 0xB6) = (int32_t)((uint32_t)(I_(K, 0xB6) * (N - l30) + (I_(K, 0xB6) - U_(K, 0xE8)) * l30) / (uint32_t)N);
            I_(J, 10) += (S_(K, 0xE8) - S_(K, 0xEA)) * l30;
            I_(K, 0x2B) += (S_(K, 0xE8) - S_(K, 0xEA)) * l30;
        }
        if (s5 && B_(K, 0x104)) {                              /* stands de jeux (gains, 0x10B % de chance) */
            int32_t l18 = s5 * B_(K, 0x104);
            l18 = l18 * (I_(K, 0xAE) / 8 + (int32_t)((uint32_t)I_(K, 0xB6) >> 4) + S_(K, 0x10E) * -2 + B_(K, 0x10B) * 0x20 - 0x140
                         + (S_(K, 0x10C) >> 2) + S_(K, 0x109) * 8) / 512;
            if (s5 * B_(K, 0x104) < l18) l18 = s5 * B_(K, 0x104);
            else if (l18 < 0) l18 = 0;
            int win = 0, b2 = B_(K, 0x10B);
            for (int k = 0; k < l18; k++) if (rnd(s, 0x80) < (b2 << 7) / 100) win++;
            I_(K, 0xAA) = I_(K, 0xAE) * (N - win) + win * ((S_(K, 0x10C) >> 2) + I_(K, 0xAE));
            I_(K, 0xAE) = I_(K, 0xAA) / N;
            I_(K, 0xB6) = (int32_t)((uint32_t)((U_(K, 0x10C) + I_(K, 0xB6)) * win + I_(K, 0xB6) * (win + (N - l18)) + (I_(K, 0xB6) - U_(K, 0x10E)) * l18) / (uint32_t)N);
            int32_t paid = win * S_(K, 0x10C);
            I_(K, 0x3F) += paid;
            I_(J, 10) += S_(K, 0x10E) * l18 - paid;
            I_(K, 0x2B) += S_(K, 0x10E) * l18 - paid;
        }
        if (B_(K, 0x82)) {                                     /* attractions */
            int n = B_(K, 0x82), k = 0;
            for (int u = n; 0 < u; u--) {
                l5c += k < 1 ? S_(K, 0x8E) * 2 / n : S_(K, 0x8E) * 2 / n / k;
                if (k < 6) k++;
            }
        }
        if (0 < S_(K, 0x95)) l5c = l5c * 1000 / S_(K, 0x95);
        if (N < l5c) l5c = N;
        S_(K, 0xB4) = (int16_t)(((N - l5c) * S_(K, 0xB4) + (S_(K, 0xB4) - 1) * l5c) / N);
        S_(K, 0xB2) = (int16_t)((l5c * (S_(K, 0xB2) - 1) + (N - l5c) * S_(K, 0xB2)) / N);
        I_(K, 0xAA) = (N - l5c) * ((I_(K, 0xAE) + (8 - S_(K, 0xB2)) * -4 + (8 - S_(K, 0xB4)) * -4 + B_(K, 0x82) * -8) - (int32_t)(((uint32_t)I_(K, 0xBA) & 0x7FFFFFF) >> 6))
                    + ((6 - B_(K, 0x92)) * 0x10 + I_(K, 0xAE) + S_(K, 0x90) * 4 + I_(K, 0x8A) / 8) * l5c + I_(K, 0xAE) / 32;
        I_(K, 0xAE) = I_(K, 0xAA) / N;
        if (0 < S_(K, 0xD4) && I_(K, 0xAE) < 0) {               /* artistes */
            int32_t l40 = S_(K, 0xD4) << 3;
            I_(K, 0xAA) = (N - l40) * I_(K, 0xAE) + l40 * ((I_(K, 0xD6) >> 2) + I_(K, 0xAE));
            I_(K, 0xAE) = I_(K, 0xAA) / N;
        }
    }
    if (S_(K, 0xD0) != 0) {                                    /* nettoyeurs */
        S_(K, 0x80) += (int16_t)(S_(K, 0xD0) * -0x20);
        if (B_(K, 0x83)) {
            int32_t c = S_(K, 0xD0) * I_(K, 0x84) / B_(K, 0x83);
            if (I_(K, 0x84) < c) I_(K, 0x84) = 0; else I_(K, 0x84) -= c;
        }
    }
    if (S_(K, 0x80) < 0) S_(K, 0x80) = 0;
    else if (0 < S_(K, 0x80)) I_(K, 0xAE) -= S_(K, 0x80);
    if (S_(K, 0x7C)) I_(K, 0xAE) += S_(K, 0x7C) >> 2;
    if (S_(K, 0x7E)) I_(K, 0xAE) += S_(K, 0x7E);
    if (1 < l5c) {                                             /* usure et pannes des attractions */
        I_(K, 0x9B) += 1;
        I_(K, 0x97) += (7 - B_(K, 0x92)) + S_(K, 0x95) / 256 + I_(K, 0x9B) / 8;
        if (S_(K, 0x93) * 3 / 4 < I_(K, 0x97)) {
            if (0 < S_(K, 0xCC)) {                             /* mécaniciens */
                if (S_(K, 0xCC) < B_(K, 0x82)) {
                    I_(K, 0x97) = (B_(K, 0x82) - S_(K, 0xCC)) * I_(K, 0x97) / B_(K, 0x82);
                    I_(K, 0x9B) += S_(K, 0xCC) * 10 / B_(K, 0x82);
                } else { I_(K, 0x97) = 0; I_(K, 0x9B) += 10; }
            }
            if (S_(K, 0x93) * 2 < I_(K, 0x97)) {               /* une attraction casse : elle est retirée */
                int best = -1; int32_t bv = 0;
                for (int m = 0; X16(s, 0xB171A + m * 200); m++) {
                    int age = C_(J, 99 + m);
                    int32_t v = (W->clock / 12000 - age) * X8(s, 0xB17A1 + m * 200) * XS16(s, 0xB179E + m * 200);
                    if (0 < age && bv < v) { bv = v; best = m; }
                }
                if (best != -1) {
                    int y = W->clock / 12000 + 1 - C_(J, 99 + best);
                    if (-1 < y && y < 10) I_(J, 0x37 + y * 4) -= X32(s, 0xB179A + best * 200);
                    B_(J, 99 + best) = 0;
                    B_(K, 0x82) -= 1;
                    S_(K, 0x9F) += 1;
                    C_(K, 0x21) -= 1;
                    if (C_(K, 0x21) < -0x13) C_(K, 0x21) = (int8_t)0xED;
                    int n = B_(K, 0x82);
                    if (n == 0) {
                        I_(K, 0x8A) = 0; S_(K, 0x90) = 0; I_(K, 0x97) = 0; S_(K, 0x93) = 0; S_(K, 0x95) = 0; I_(K, 0x9B) = 0; S_(K, 0x8E) = 0;
                    } else {
                        I_(K, 0x8A) -= X8(s, 0xB17A1 + best * 200);
                        if (I_(K, 0x8A) < 0) I_(K, 0x8A) = 0;
                        I_(K, 0x9B) = (I_(K, 0x9B) * (n + 1) + y * -0x20) / n;
                        I_(K, 0x97) = ((n + 1) * I_(K, 0x97) + y * -0x10) / n;
                        S_(K, 0x93) = (int16_t)((S_(K, 0x93) * (n + 1) - X8(s, 0xB17A0 + best * 200)) / n);
                        S_(K, 0x95) = (int16_t)((S_(K, 0x95) * (n + 1) - XS16(s, 0xB17A4 + best * 200)) / n);
                        S_(K, 0x90) = (int16_t)(I_(K, 0x8A) / n);
                        S_(K, 0x8E) -= (int16_t)XS16(s, 0xB179E + best * 200);
                        if (S_(K, 0x8E) < 0) S_(K, 0x8E) = 0;
                    }
                }
            } else if (S_(K, 0x93) < I_(K, 0x97)) {            /* pannes : files bloquées, visiteurs déçus */
                if (0 < I_(K, 0x97) * l5c / 1024) {
                    int32_t m = (I_(K, 0x97) * l5c) / 1000;
                    l68 = m ? rnd(s, 0x10000) % m : 0;
                    if (l68) l68 = rnd(s, 0x10000) % l68;
                }
                if (l5c < l68) l68 = l5c & 0xFFFF;
                if (l68) {
                    int32_t N = S_(K, 0x1F);
                    I_(K, 0xAA) = I_(K, 0xAE) * N + l68 * -1000;
                    I_(K, 0xAE) = dv(I_(K, 0xAA), N);
                    S_(K, 0xA1) += 1;
                }
            }
        }
    }
    if (S_(K, 0x1F) < 1) { I_(K, 0xBA) = 0; I_(K, 0xBE) = 0; }
    else {
        int32_t N = S_(K, 0x1F);
        I_(K, 0xBA) = l5c * (1000 - S_(K, 0x95)) + (N - l5c) * (I_(K, 0xBA) + 1000);
        I_(K, 0xBE) = l5c * I_(K, 0xBE) + (N - l5c) * (I_(K, 0xBE) + 1000);
        I_(K, 0xBA) = (int32_t)((uint32_t)I_(K, 0xBA) / (uint32_t)N); I_(K, 0xBE) /= N;
    }
    I_(K, 0xBE) -= I_(K, 0xAE) / 16;
    if (4000 < I_(K, 0xBE)) I_(K, 0xAE) -= (I_(K, 0xBE) - 4000) / 256;
    (void)l28; (void)l2c;
}

/* ======================================================= accès aux fiches */
#define RV (&s->w->riv)
#define JP(n) (RV->J[n])
#define KP(n) (RV->K[n])
static uint8_t *Kof(Sim *s, uint8_t *J) { int n = U_(J, 2); return KP(n < NPLAYERS ? n : 0); }
static int  T5(Sim *s, uint32_t a, uint8_t *J, int lo, int hi)  { return X8(s, a + B_(J, lo) + B_(J, hi) * 5); }      /* table [hi*5 + lo] */
static int  T10(Sim *s, uint32_t a, uint8_t *J, int lo, int hi) { return X16(s, a + B_(J, lo) * 2 + B_(J, hi) * 10); } /* u16 [hi*10 + lo*2] */
#define AB 0x1B, 0x1A
#define rr(J) (rnd(s, 0x10000) % (B_(J, 0x1F) + 1))       /* 0x18B92 % (trait aléatoire + 1) */
static int32_t loan_cap(uint8_t *K) { return I_(K, 0x66) * U_(K, 0x62) * 0x80 / 0x80; }

/* ======================================================= achats d'un parc IA */
static void buy_ride(Sim *s, int m, uint8_t *J)                 /* 0x7376C */
{
    uint8_t *K = Kof(s, J); uint32_t a = 0xB171A + m * 200; int n = B_(K, 0x82);
    I_(J, 10) -= X32(s, a + 0x80);
    I_(K, 0x8A) += X8(s, a + 0x87);
    S_(K, 0x8E) += (int16_t)XS16(s, a + 0x84);
    I_(J, 0x37) += X32(s, a + 0x80);
    S_(K, 0x90) = (int16_t)(I_(K, 0x8A) / (n + 1));
    B_(K, 0x92) = (uint8_t)((n * B_(K, 0x92) + XS16(s, a + 0x96)) / (n + 1));
    I_(K, 0x97) = (XS16(s, a + 0x8C) + n * I_(K, 0x97)) / (n + 1);
    S_(K, 0x93) = (int16_t)((X8(s, a + 0x86) + S_(K, 0x93) * n) / (n + 1));
    S_(K, 0x95) = (int16_t)((XS16(s, a + 0x8A) + n * S_(K, 0x95)) / (n + 1));
    I_(K, 0x9B) = n * I_(K, 0x9B) / (n + 1);
    B_(K, 0x82) = (uint8_t)(n + 1);
    B_(J, 99 + m) = (uint8_t)(W->clock / 12000 + 1);
}

static void buy_coaster(Sim *s, int m, int size, uint8_t *J)    /* 0x73969 : montagnes russes, taille 1..6 (0xBDD92) */
{
    uint8_t *K = Kof(s, J); uint32_t a = 0xB171A + m * 200, c = 0xBDD92 + size * 0x27; int n = B_(K, 0x82);
    I_(J, 10) -= X32(s, c);
    B_(K, 0xA7) = (uint8_t)size;
    I_(K, 0x8A) += X8(s, 0xBDDB4 + B_(J, 0x1A) + size * 0x27);
    S_(K, 0x8E) += (int16_t)X8(s, 0xBDDAF + B_(J, 0x1A) + size * 0x27);
    I_(J, 0x37) += X32(s, c);
    S_(K, 0x90) = (int16_t)(I_(K, 0x8A) / (n + 1));
    B_(K, 0x92) = (uint8_t)((XS16(s, a + 0x96) + n * B_(K, 0x92)) / (n + 1));
    I_(K, 0x97) = (XS16(s, a + 0x8C) + I_(K, 0x97) * n) / (n + 1);
    S_(K, 0x93) = (int16_t)((X8(s, a + 0x86) + n * S_(K, 0x93)) / (n + 1));
    S_(K, 0x95) = (int16_t)((XS16(s, a + 0x8A) + n * S_(K, 0x95)) / (n + 1));
    I_(K, 0x9B) = n * I_(K, 0x9B) / (n + 1);
    B_(K, 0x82) = (uint8_t)(n + 1);
    B_(J, 99 + m) = (uint8_t)(W->clock / 12000);
}

static void buy_shop(Sim *s, int m, uint8_t *J)                 /* 0x73B82 */
{
    uint8_t *K = Kof(s, J); uint32_t a = 0xB301A + m * 0x6B; int f = X8(s, a + 3);
    int qf = XC(s, a + 0x34), qd = XC(s, a + 0x35), price = XS16(s, a + 0x2D), cost = XS16(s, a + 0x2B);
    I_(J, 10) -= X32(s, a + 0x27);
    if (f & 1) { int n = B_(K, 0xEC);
        S_(K, 0xEE) = (int16_t)((qf + S_(K, 0xEE) * n) / (n + 1)); S_(K, 0xF0) = (int16_t)((qd + S_(K, 0xF0) * n) / (n + 1));
        S_(K, 0xF2) = (int16_t)((price + n * S_(K, 0xF2)) / (n + 1)); S_(K, 0xF4) = (int16_t)((cost + S_(K, 0xF4) * n) / (n + 1));
        B_(K, 0xEC) = (uint8_t)(n + 1); B_(K, 0xE0)++; }
    if (f & 2) { int n = B_(K, 0xF8);
        S_(K, 0xFA) = (int16_t)((qf + S_(K, 0xFA) * n) / (n + 1)); S_(K, 0xFC) = (int16_t)((qd + S_(K, 0xFC) * n) / (n + 1));
        S_(K, 0xFE) = (int16_t)((price + n * S_(K, 0xFE)) / (n + 1)); S_(K, 0x100) = (int16_t)((cost + S_(K, 0x100) * n) / (n + 1));
        B_(K, 0xF8) = (uint8_t)(n + 1); B_(K, 0xE0)++; }
    if (f & 4) { int n = B_(K, 0xE7);
        S_(K, 0xE8) = (int16_t)((n * S_(K, 0xE8) + price) / (n + 1)); S_(K, 0xEA) = (int16_t)((cost + S_(K, 0xEA) * n) / (n + 1));
        B_(K, 0xE7) = (uint8_t)(n + 1); B_(K, 0xE0)++; }
    I_(J, 0x37) += X32(s, a + 0x27);
    B_(J, 0x83 + m) = (uint8_t)(W->clock / 12000);
}

/* ======================================================= 0x6EE22 : mois d'un parc IA */
static void rival_month(Sim *s, uint8_t *J)
{
    uint8_t *K = Kof(s, J);
    rival_visitors(s, K, J);
    I_(J, 10) -= S_(K, 0xCC) * S_(K, 0xCE); I_(K, 0x3B) += S_(K, 0xCE) * S_(K, 0xCC);     /* salaires */
    I_(J, 10) -= S_(K, 0xD0) * S_(K, 0xD2); I_(K, 0x3B) += S_(K, 0xD0) * S_(K, 0xD2);
    I_(J, 10) -= S_(K, 0xD4) * I_(K, 0xD6); I_(K, 0x3B) += S_(K, 0xD4) * I_(K, 0xD6);
    int b9 = (W->clock % 12000) / 1000 + 1;
    int32_t t13 = (I_(K, 0x23) + I_(K, 0x2B)) / b9 - (I_(K, 0x3B) / b9 + RV->conj2 * I_(J, 0x12) / 0x4000);
    if (0 < I_(J, 0x12)) I_(J, 10) -= I_(J, 0x12) * RV->conj2 / 0x4000;              /* intérêts */
    int32_t l40 = t13;
    int c2a = C_(J, 0x2A), c2b = C_(J, 0x2B), c2c = C_(J, 0x2C);
    if (t13 < 1) {                                                                     /* licenciements */
        if (S_(K, 0xD4) == 0) {
            if (S_(K, 0xD0) == 0) {
                if (S_(K, 0xCC) != 0 && I_(K, 0x97) < T5(s, 0xBE3C2, J, AB)) {
                    S_(K, 0xCC)--; S_(K, 0xC2)--; S_(K, 0xC4)++;
                    l40 = t13 + U_(K, 0xCE);
                    S_(J, 0x35) += T5(s, 0xBE40D, J, AB) < I_(K, 0x97) ? 0x14 : 10;
                }
            } else {
                S_(K, 0xD0)--; S_(K, 0xC2)--; S_(K, 0xC4)++;
                l40 = t13 + U_(K, 0xD2);
                S_(J, 0x35) += T5(s, 0xBE232, J, AB) * 4 < S_(K, 0x80) ? 10 : 5;
            }
        } else {
            S_(K, 0xD4)--; S_(K, 0xC2)--; S_(K, 0xC4)++;
            S_(J, 0x35) += 3; l40 = t13 + I_(K, 0xD6);
        }
    } else {
        int r = rr(J);                                                                 /* mécaniciens */
        if (T5(s, 0xBE40D, J, AB) - c2c / 4 - c2a / 8 - r < I_(K, 0x97)) {
            if (T5(s, 0xBE3C2, J, AB) < I_(K, 0x97)) { S_(K, 0xCC)++; S_(K, 0xC2)++; l40 = t13 - U_(K, 0xCE); }
            else if (t13 - U_(K, 0xCE) < 1 || C_(K, 0x0F) != -1) S_(J, 0x35) += 1;
            else { S_(K, 0xCC)++; S_(K, 0xC2)++; l40 = t13 - U_(K, 0xCE); }
        } else if (S_(K, 0xCC) != 0) {
            S_(K, 0xCC)--; S_(K, 0xC2)--; S_(K, 0xC4)++;
            S_(J, 0x35) -= 10; l40 = t13 + U_(K, 0xCE);
        }
        if (l40 < 1) S_(J, 0x35) += 2;
        else {                                                                         /* nettoyeurs */
            r = rr(J);
            if (T5(s, 0xBE232, J, AB) - c2c * 4 - c2a * 2 - c2b * 2 - r * 4 < S_(K, 0x80)) {
                if (T5(s, 0xBE232, J, AB) * 2 * (S_(K, 0xD0) + 1) < S_(K, 0x80)) { S_(K, 0xD0)++; S_(K, 0xC2)++; l40 -= U_(K, 0xD2); }
                else if (t13 - U_(K, 0xD2) * (S_(K, 0xD0) + 1) < 1 || C_(K, 0x0F) != -1) S_(J, 0x35) += 1;
                else { S_(K, 0xD0)++; S_(K, 0xC2)++; l40 -= U_(K, 0xD2); }
            } else if (S_(K, 0xD0) != 0) {
                S_(K, 0xD0)--; S_(K, 0xC2)--; S_(K, 0xC4)++;
                l40 += U_(K, 0xD2); S_(J, 0x35) -= 10;
            }
        }
        if (l40 < 1) S_(J, 0x35) += 2;
        else {                                                                         /* artistes */
            int s7 = (int16_t)T10(s, 0xBDEE0, J, AB);
            r = rr(J);
            if (I_(K, 0xAE) < r * 0x10 + s7 + c2a * 4 + c2b * 8) {
                /* bug d'origine corrigé : test non signé (jbe) → seul 0 refusait ; un artiste inabordable était embauché */
                if (t13 + (S_(K, 0xD4) + 1) * I_(K, 0xD6) * -4 < 1 || C_(K, 0x0F) != -1) S_(J, 0x35) += 1;
                else { S_(K, 0xD4)++; S_(K, 0xC2)++; l40 -= I_(K, 0xD6); }
            } else if (S_(K, 0xD4) != 0) {
                S_(K, 0xD4)--; S_(K, 0xC2)--; S_(K, 0xC4)++;
                l40 += I_(K, 0xD6); S_(J, 0x35) -= 5;
            }
        }
    }
    /* boutiques : deux passages (nombre de boutiques +0xEC puis +0xF8) */
    for (int pass = 0; pass < 2; pass++) {
        int t1ce = T5(s, 0xBE1CE, J, AB);
        if (!(S_(K, 0xB2) < (int8_t)T5(s, 0xBE1B5, J, AB))) continue;
        int r = rr(J);
        if (!(B_(K, pass ? 0xF8 : 0xEC) < (t1ce ? (B_(K, 0x82) - r / 2) / t1ce : 0) + 1)) continue;
        int32_t best = 10000000; int pick = -1;
        for (int m = 0; X16(s, 0xB301A + m * 0x6B); m++) {
            uint32_t a = 0xB301A + m * 0x6B;
            int32_t left = (I_(J, 10) - X32(s, a + 0x27)) - I_(J, 0x12) / 16;
            int32_t qf = XC(s, a + 0x34), qd = XC(s, a + 0x35);
            int32_t sc = T5(s, 0xBDF2B, J, AB) * X32(s, a + 0x27) - T10(s, 0xBDF44, J, AB) * XS16(s, a + 0x2D)
                       - (pass ? T10(s, 0xBDFA8, J, AB) * qf + qd * T10(s, 0xBDF76, J, AB)
                               : T10(s, 0xBDF76, J, AB) * qf + qd * T10(s, 0xBDFA8, J, AB));
            int ok = B_(J, 0x83 + m) == 0 && (X8(s, a + 3) & 1) && sc < best;
            if (!pass) {
                if (T10(s, 0xBE296, J, AB) < left) { if (ok) { best = sc; pick = m; } }
                else S_(J, 0x35) += 1;
            } else {
                if (left < 1) S_(J, 0x35) += 1;
                else if (ok) { best = sc; pick = m; }
            }
        }
        if (pick != -1) buy_shop(s, pick, J);
    }
    /* attractions */
    static int l1c = -1;                       /* local_1c : taille de montagnes russes retenue en dernier */
    if (I_(K, 0x14) < t13 && I_(K, 0x14) < l40 && C_(K, 0x0F) != -1 && (W->clock - I_(K, 0x10)) / 1000 < T5(s, 0xBE16A, J, AB) + 3) {
        int m = C_(K, 0x0F);
        if (T10(s, 0xBE264, J, AB) < (I_(J, 10) - X32(s, 0xB179A + m * 200)) - I_(J, 0x12) / 8) {
            buy_ride(s, m, J);
            C_(K, 0x0F) = -1; I_(K, 0x10) = -1;
            S_(J, 0x35) += (int16_t)T10(s, 0xBDEAE, J, AB) < I_(K, 0xAE) ? -0x19 : -10;
        }
    } else {
        int done = 0;
        for (int tries = 0; !done && tries < 10; tries++) {
            int32_t l4c = 10000000, l5c = 10000000; int l24 = -1, l20 = -1;
            for (int m = 0; X16(s, 0xB171A + m * 200); m++) {
                uint32_t a = 0xB171A + m * 200;
                if (!(B_(J, 99 + m) == 0 && (X16(s, a + 0x88) - 5) / 10 <= (W->clock / 1000) * 12 + 1)) continue;
                int c27 = C_(J, 0x27), c29 = C_(J, 0x29), c2b2 = C_(J, 0x2B);
                if (XS16(s, a + 0x8E) == 6) {                                         /* montagnes russes */
                    l1c = -1;
                    for (int k = 1; k < 7; k++) {
                        int32_t v = I_(J, 10) * T10(s, 0xBE138, J, AB) / 1024;
                        if ((uint32_t)X32(s, 0xBDD92 + (k - 1) * 0x27) < (uint32_t)v && v < X32(s, 0xBDD92 + k * 0x27)) l1c = k;
                    }
                    if (l1c != -1) {
                        int32_t v = (c27 / 2 + 1) * X32(s, 0xBDD92 + l1c * 0x27) * X8(s, 0xBE219 + B_(J, 0x1B) + B_(J, 0x1C) * 5)
                                  - X16(s, 0xBE1E7 + B_(J, 0x1B) * 2 + B_(J, 0x1C) * 10) * X8(s, 0xBDDB4 + B_(J, 0x1A) + l1c * 0x27) * (c29 / 2 + 1)
                                  - X8(s, 0xBDDAF + l1c * 0x27 + B_(J, 0x1A)) * T10(s, 0xBDFDA, J, AB) * (c2b2 / 2 + 1);
                        if (v - rr(J) * 3000 < l4c) { l24 = m; l4c = v; }
                    }
                } else {
                    int32_t cost = X32(s, a + 0x80);
                    int32_t v = (c27 / 3 + 1) * cost * X8(s, 0xBE219 + B_(J, 0x1B) + B_(J, 0x1C) * 5)
                              - X8(s, a + 0x87) * X16(s, 0xBE1E7 + B_(J, 0x1B) * 2 + B_(J, 0x1C) * 10) * (c29 / 3 + 1)
                              - (c2b2 / 3 + 1) * XS16(s, a + 0x84) * T10(s, 0xBDFDA, J, AB);
                    if ((I_(J, 10) - cost) - I_(J, 0x12) / 8 < 1) S_(J, 0x35) += 1;
                    else if (v - rr(J) * 3000 < l5c) { l20 = m; l5c = v; if (v < l4c) { l24 = m; l4c = v; } }
                    if (0 < l40) {
                        if (T10(s, 0xBE264, J, AB) < ((I_(J, 10) - cost) - I_(J, 0x12) / 16) + X8(s, 0xBE16A + B_(J, 0x1C) + B_(J, 0x1A) * 5) * l40) {
                            if (v - rr(J) * 3000 < l4c) { l24 = m; l4c = v; }
                        } else S_(J, 0x35) += 1;
                    }
                }
            }
            if (l20 == -1 && l24 == -1) {
                if (S_(K, 0x8E) < 1) {
                    if (loan_cap(K) < I_(J, 0x12) + 50000) done = 1;
                    else { I_(J, 0x12) += 50000; I_(J, 10) += 50000; S_(J, 0x35) = 0; }
                } else if (I_(K, 0xAE) < (int16_t)T10(s, 0xBDEAE, J, AB)) S_(J, 0x35) += 5;
                else if ((int16_t)T10(s, 0xBDEAE, J, AB) < I_(K, 0xAE)) S_(J, 0x35) += 1;
            } else {
                if (l4c < l5c - T10(s, 0xBE183, J, AB)) { C_(K, 0x0F) = (int8_t)l24; I_(K, 0x10) = W->clock; I_(K, 0x14) = t13; }
                else if (l24 >= 0) {
                    if (X8(s, 0xB17AC + l24 * 200) == 2) buy_coaster(s, l24, l1c < 1 ? 1 : l1c, J);
                    else buy_ride(s, l24, J);
                    C_(K, 0x0F) = -1; I_(K, 0x10) = -1;
                    S_(J, 0x35) += (int16_t)T10(s, 0xBDEAE, J, AB) < I_(K, 0xAE) ? -0x19 : -10;
                }
                done = 1;
            }
        }
    }
    if ((6 - B_(J, 0x1B)) * 20000 < I_(J, 10))                                        /* riche : toutes les boutiques utiles */
        for (int m = 0; X16(s, 0xB301A + m * 0x6B); m++) {
            uint32_t a = 0xB301A + m * 0x6B;
            if ((6 - B_(J, 0x1B)) * 10000 < (I_(J, 10) - X32(s, a + 0x27)) - I_(J, 0x12) / 8 && B_(J, 0x83 + m) == 0 && 0 < XS16(s, a + 0x36))
                buy_shop(s, m, J);
        }
    if (0 < C_(J, 0x2C)) {                                                             /* décor et publicité (budget +0x2C) */
        int32_t l54 = C_(J, 0x2C);
        int32_t lim = X32(s, 0xBE2C8 + B_(J, 0x1C) * 0x14 + B_(J, 0x1B) * 4);
        if (I_(J, 10) - l54 * 100 < lim) l54 = (I_(J, 10) - lim) / 100;
        if (l54 < 1) l54 = 0; else { S_(K, 0x7C) += (int16_t)l54; I_(J, 10) -= l54; }
        int32_t l58 = C_(J, 0x2C) / (B_(J, 0x1A) + 1);
        lim = X32(s, 0xBE32C + B_(J, 0x1C) * 0x14 + B_(J, 0x1B) * 4);
        if (I_(J, 10) - l58 * 5000 < lim) l58 = (I_(J, 10) - lim) / 100;
        if (l58 < 1) l58 = 0; else { S_(K, 0x7E) += (int16_t)(l58 * 9); I_(J, 10) -= l58 * 5000; }
        C_(J, 0x2C) = (int8_t)(C_(J, 0x2C) - (l54 + l58));
    }
    {                                                                                  /* entretien (vitesse) des attractions */
        int c29 = C_(J, 0x29), c2b2 = C_(J, 0x2B);
        if (I_(K, 0xAE) < XS16(s, 0xBE390 + B_(J, 0x1E) * 2 + B_(J, 0x1A) * 10) - c29 * 20 - c2b2 * 20 &&
            I_(K, 0x97) < X8(s, 0xBE3C2 + B_(J, 0x1E) + B_(J, 0x1A) * 5) && B_(K, 0x92) != 0) B_(K, 0x92)--;
        else if (XS16(s, 0xBE3DB + B_(J, 0x1E) * 2 + B_(J, 0x1A) * 10) < I_(K, 0xAE) &&
                 X8(s, 0xBE40D + B_(J, 0x1E) + B_(J, 0x1A) * 5) < I_(K, 0x97) && B_(K, 0x92) < 6) B_(K, 0x92)++;
    }
    {                                                                                  /* prix d'entrée et des boutiques */
        int c1 = XC(s, 0xBDE95 + B_(J, 0x1A) * 5 + B_(J, 0x1B)), r = rr(J);
        int den = C_(K, 0x21) + B_(K, 0x48);
        int32_t a = I_(K, 0x8A) * 320 / 128, b = I_(K, 0x8A) * 160 / 128;
        int32_t v = (a - b) * ((B_(K, 0x48) - c1) + C_(K, 0x21) + C_(J, 0x27) / 8 - C_(J, 0x28) / 8 + r / 2) / (den ? den : 1) + b;
        S_(K, 0x1D) = (int16_t)(v < 0 ? 0 : v);
        int k = X8(s, 0xBDE7C + B_(J, 0x1B) + B_(J, 0x1A) * 5) + C_(J, 0x27) * 2;   /* 0x6EE22 : octet NON signé (le remake le lisait signé : prix négatifs) */
        S_(K, 0xF2) = (int16_t)(U_(K, 0xF4) * k / 100 + S_(K, 0xF4));
        S_(K, 0xFE) = (int16_t)(U_(K, 0x100) * k / 100 + S_(K, 0x100));
        S_(K, 0xE8) = (int16_t)(k * U_(K, 0xEA) / 100 + S_(K, 0xEA));
    }
    {                                                                                  /* trésorerie, prêts, prudence */
        int32_t base = T10(s, 0xBE070, J, AB);
        if (I_(J, 10) < base) S_(J, 0x35) += (int16_t)((base - I_(J, 10)) / 64);
        else S_(J, 0x35) -= (int16_t)((I_(J, 10) - base) / 2048);
        if (I_(J, 0x12) / 256 + 100 < S_(J, 0x35) && I_(J, 0x12) + 50000 <= loan_cap(K)) { I_(J, 0x12) += 50000; I_(J, 10) += 50000; S_(J, 0x35) = 0; }
        else if (S_(J, 0x35) < -100 && 49999 < I_(J, 0x12) && 50000 < I_(J, 10)) { I_(J, 0x12) -= 50000; I_(J, 10) -= 50000; S_(J, 0x35) = 0; }
        if (I_(J, 10) < base * 2) B_(J, 0x1B) = (uint8_t)X8(s, 0xBE426 + B_(J, 0x1E) + B_(J, 0x1A) * 5);
        else if (base * 3 < I_(J, 10) && B_(J, 0x9D) != B_(J, 0x1B)) B_(J, 0x1B) = B_(J, 0x9D);
    }
}

/* ======================================================= création des parcs (0x6E7E6) */
static void park_common(Sim *s, uint8_t *J, uint8_t *K)
{
    B_(J, 0xA1) = 'D'; B_(J, 0xA2) = 7;
    B_(K, 0x14E) = 0xFF; B_(K, 0xA8) = 0xFF; B_(K, 0x152) = 0xFF;
    U_(K, 0x3E) = 0; S_(K, 0xAE) = 0; S_(K, 0xB0) = 0; S_(K, 0xD6) = 0; S_(K, 0xD8) = 0; S_(K, 0xCE) = 0; S_(K, 0xD2) = 0;
    int n = 0;
    for (int t = 0; t < s->r->nstaff; t++) {                  /* salaires de départ (types de personnel 0xD35C0) */
        int init = s->r->staff[t].init, w = s->r->staff[t].salary;
        if (init < 8) { if (init == 2) { I_(K, 0xD6) += w; n++; } }
        else if (init < 9) S_(K, 0xCE) = (int16_t)w;
        else if (init == 0x16) S_(K, 0xD2) = (int16_t)w;
    }
    if (n == 0) I_(K, 0xD6) = 0; else I_(K, 0xD6) = (int32_t)((uint32_t)I_(K, 0xD6) / n);
    U_(J, 0x95) = (uint16_t)RV->created;
    B_(J, 0x9D) = B_(J, 0x1B);
    I_(K, 0x66) = 10000; I_(K, 0x6A) = 10000; I_(K, 0x6E) = 10001; I_(K, 0x72) = 9999;   /* actions : 10 à 10 000 */
    S_(K, 0x62) = 10; S_(K, 0x60) = 10; S_(K, 0x5C) = 0; S_(K, 0x5E) = 0;
    B_(K, 0x1E) = 0xFF; I_(K, 0x10) = -1;
    I_(K, 0xC6) = 0; S_(K, 0xCA) = 100; I_(K, 0xE1) = 0; S_(K, 0xE5) = 100;
    B_(K, 0x92) = 0; B_(K, 0x4A) = 0; B_(K, 0x48) = (uint8_t)X8(s, 0xB78CC); B_(K, 0x9A) = 0; B_(K, 0x4E) = 0;
    U_(K, 0x96) = (uint16_t)X16(s, 0xB7930);
    for (int k = 0; k < NPLAYERS; k++) S_(J, 0xA3 + U_(JP(k), 2) * 2) = 0;
}

static void create_parks(Sim *s)
{
    for (int i = 0; i < NPLAYERS; i++) {
        uint8_t *J = JP(i);
        if (B_(J, 0) != 7) continue;
        uint8_t *K = Kof(s, J);
        S_(J, 0x33) = (int16_t)(U_(J, 2) * 0x28);
        RV->created++;
        if (i == 0) {                                          /* joueur humain : son parc vit dans Park */
            B_(J, 0) = 1; B_(J, 5) = (uint8_t)P->country;
            if (P->country >= 0 && P->country < 32) RV->owner[P->country] = 0;
            B_(K, 0x18) = 0;
        } else {
            B_(J, 5) = 0xFF;
            for (int c = 0; c < s->r->ncountry; c++)
                if (RV->owner[c] == -1 && rnd(s, 0x10000) % 8 == 0) { RV->owner[c] = (int8_t)i; B_(J, 5) = (uint8_t)c; break; }
            if (B_(J, 5) == 0xFF)
                for (int c = 0; c < s->r->ncountry; c++)
                    if (RV->owner[c] == -1) { RV->owner[c] = (int8_t)i; B_(J, 5) = (uint8_t)c; break; }
            if (B_(J, 5) == 0xFF) { B_(J, 0) = 0; return; }   /* plus de pays libre : on s'arrête (comme l'original) */
            B_(J, 0) = 3;
            S_(K, 0) = 300; U_(K, 2) = 0xFF6A; U_(K, 4) = 0xA0; U_(K, 6) = 0x19; U_(K, 8) = 0x68;
            B_(K, 0xA) = 0x10; U_(K, 0xB) = 0x80; U_(K, 0xD) = 10; B_(K, 0x18) = 1; B_(K, 0x51) = 0x14;
            for (int m = 0; X16(s, 0xB171A + m * 200); m++) {
                int g = XS16(s, 0xB17AD + m * 200);
                if (g == 0x12 || g == 4 || g == 0x10) B_(J, 99 + m) = 0xFF;       /* genres interdits à l'IA */
            }
            I_(J, 10) = I_(J, 6) + P->rival_force * 50000;
        }
        park_common(s, J, K);
    }
}

static const int RIVALS_N[4] = { 0, 4, 10, 25 };       /* table 0xB7F88 (lue aussi dans MAIN.EXE) */

void rivals_init(Sim *s, int count, int force)
{
    (void)count; (void)force;
    memset(RV, 0, sizeof *RV);
    for (int i = 0; i < NPLAYERS; i++) memcpy(JP(i), s->r->tab + (0xBA840 - 0xB0000) + i * 0x222, 0x222);
    memset(RV->owner, -1, sizeof RV->owner);
    RV->conj2 = 0x8C;
    B_(JP(0), 0) = 7;                                          /* 0x19EEE : le joueur humain est créé au lancement */
    create_parks(s);
}

/* ======================================================= synchronisation avec le parc humain */
void rivals_sync_in(Sim *s)
{
    uint8_t *J = JP(0), *K = KP(0);
    I_(J, 10) = P->money; I_(J, 0x12) = P->loan;
    C_(K, 0x21) = (int8_t)P->rep; C_(K, 0x22) = (int8_t)P->rep_prev;
    U_(K, 0x33) = (uint16_t)(P->year_visitors > 65535 ? 65535 : P->year_visitors);
    B_(K, 0x51) = 0x14; I_(K, 0x19) = P->value;
    S_(K, 0x62) = P->shares_total; S_(K, 0x60) = P->shares_avail;
    I_(K, 0x66) = P->share_price; I_(K, 0x6A) = P->share_prev;
    if (S_(K, 0x5E) + S_(K, 0x5C) + S_(K, 0x60) != S_(K, 0x62)) S_(K, 0x5E) = (int16_t)(S_(K, 0x62) - S_(K, 0x60) - S_(K, 0x5C));
    /* champs du parc lus par les classements (0x7401C) et la bourse de l'IA */
    int shops = 0, staff = 0, art = 0, mec = 0;
    for (int i = 1; i < MAX_OBJ; i++) {
        const Obj *o = &W->o[i];
        if (o->cls == CL_SHOP) shops++;
        else if (o->cls == CL_STAFF) { staff++; int c = s->r->staff[o->type].cat; if (c == SC_ARTIST) art++; else if (c == SC_MECHANIC) mec++; }
    }
    B_(K, 0x48) = (uint8_t)P->bus_cap; B_(K, 0xE0) = (uint8_t)shops; B_(K, 0x82) = (uint8_t)P->nrides; B_(K, 0x83) = (uint8_t)P->ntoilets;
    S_(K, 0x1F) = (int16_t)(P->present > 32767 ? 32767 : P->present); S_(K, 0xD4) = (int16_t)art; S_(K, 0xCC) = (int16_t)mec; U_(K, 0xC2) = (uint16_t)staff;
    I_(K, 0x8A) = P->excite_sum; S_(K, 0x80) = (int16_t)(P->dirt > 32767 ? 32767 : P->dirt); I_(K, 0x84) = P->toilet_use; I_(K, 0x43) = P->happy_out;
}

void rivals_sync_out(Sim *s)
{
    uint8_t *K = KP(0);
    P->shares_total = S_(K, 0x62); P->shares_avail = S_(K, 0x60);
    P->share_price = I_(K, 0x66); P->share_prev = I_(K, 0x6A);
}

/* ======================================================= achat / vente d'une action */
static void share_buy(Sim *s, int target, uint8_t *J)          /* 0x4A571 : J achète une action du parc de `target` */
{
    int tp = U_(JP(target), 2); uint8_t *TK = KP(tp);
    S_(J, 0xA3 + tp * 2)++;
    S_(TK, 0x60)--;
    if (U_(J, 2) == tp) S_(TK, 0x5E)++; else S_(TK, 0x5C)++;
    I_(TK, 0x6A) = I_(TK, 0x66);
    I_(TK, 0x66) += 100 / (U_(TK, 0x62) ? U_(TK, 0x62) : 1);
    if (J == JP(0)) { ledger(s, 11, -I_(TK, 0x66)); I_(J, 10) = P->money; }
    else I_(J, 10) -= I_(TK, 0x66);
    if (15000 < I_(TK, 0x66) && U_(TK, 0x62) < 26000) {     /* division des actions */
        I_(TK, 0x66) /= 2;
        S_(TK, 0x62) <<= 1; S_(TK, 0x5E) <<= 1; S_(TK, 0x5C) <<= 1; S_(TK, 0x60) <<= 1;
        /* bug d'origine corrigé : 0x4A571 doublait les parts du parc de l'acheteur (J+2) au lieu du parc divisé */
        for (int k = 0; k < NPLAYERS; k++)
            if (S_(JP(k), 0xA3 + tp * 2)) S_(JP(k), 0xA3 + tp * 2) = (int16_t)(S_(JP(k), 0xA3 + tp * 2) << 1);
    }
    if (I_(TK, 0x6E) < I_(TK, 0x66) * (U_(TK, 0x62) / 10)) I_(TK, 0x6E) = I_(TK, 0x66) * (U_(TK, 0x62) / 10);
    if (15000 < I_(TK, 0x66)) I_(TK, 0x66) = 15000;
    if (target == 0 && J != JP(0)) {                          /* message 641 */
        RV->last_buy = W->clock; RV->buyer = (int16_t)(J - JP(0)) / 0x222;
        RV->buyer_pct = (int16_t)(U_(TK, 0x62) ? S_(J, 0xA3) * 100 / U_(TK, 0x62) : 0);
    }
    if (J == JP(0) && S_(TK, 0x62) == S_(J, 0xA3 + tp * 2) && tp != 0) RV->won = 1;   /* OPA : 0x5C7D1(2) */
}

static void share_sell(Sim *s, int target, uint8_t *J)         /* 0x4AAF1 */
{
    int tp = U_(JP(target), 2); uint8_t *TK = KP(tp);
    S_(J, 0xA3 + tp * 2)--;
    S_(TK, 0x60)++;
    if (U_(J, 2) == tp) S_(TK, 0x5E)--; else S_(TK, 0x5C)--;
    I_(TK, 0x6A) = I_(TK, 0x66);
    I_(TK, 0x66) -= 100 / (U_(TK, 0x62) ? U_(TK, 0x62) : 1);
    if (J == JP(0)) { ledger(s, 12, I_(TK, 0x66)); I_(J, 10) = P->money; }
    else I_(J, 10) += I_(TK, 0x66);
    if (I_(TK, 0x66) * (U_(TK, 0x62) / 10) < I_(TK, 0x72)) I_(TK, 0x72) = I_(TK, 0x66) * (U_(TK, 0x62) / 10);
    if (I_(TK, 0x66) < 99) I_(TK, 0x66) = 99;
}

int rivals_buy(Sim *s, int player)
{
    if (player < 0 || player >= NPLAYERS || !B_(JP(player), 0)) return 0;
    rivals_sync_in(s);
    uint8_t *TK = KP(U_(JP(player), 2));
    if (S_(TK, 0x60) <= 0 || P->money < I_(TK, 0x66)) return 0;
    share_buy(s, player, JP(0));
    rivals_sync_out(s);
    return 1;
}

int rivals_sell(Sim *s, int player)
{
    if (player < 0 || player >= NPLAYERS || !B_(JP(player), 0)) return 0;
    rivals_sync_in(s);
    if (S_(JP(0), 0xA3 + U_(JP(player), 2) * 2) <= 0) return 0;
    share_sell(s, player, JP(0));
    rivals_sync_out(s);
    return 1;
}

/* ordres 0x2E / 0x30 de l'exécuteur 0x2CCF8 (posés par l'écran 0x4B56C après ses propres vérifications) :
   0x4A571 / 0x4AAF1 (fiche visée, fiche du joueur), sans autre condition */
void rivals_share_cmd(Sim *s, int target, int buy)
{
    if (target < 0 || target >= NPLAYERS || !B_(JP(target), 0)) return;
    rivals_sync_in(s);
    if (buy) share_buy(s, target, JP(0)); else share_sell(s, target, JP(0));
    rivals_sync_out(s);
}

void rivals_split(Sim *s, int park)                           /* 0x4ADE6 : parts détenues ×2 lors d'une division */
{
    if (park < 0 || park >= NPLAYERS) return;
    uint8_t *K = KP(park);
    S_(K, 0x5C) = (int16_t)(S_(K, 0x5C) << 1); S_(K, 0x5E) = (int16_t)(S_(K, 0x5E) << 1);
    for (int k = 0; k < NPLAYERS; k++)
        if (S_(JP(k), 0xA3 + park * 2)) S_(JP(k), 0xA3 + park * 2) = (int16_t)(S_(JP(k), 0xA3 + park * 2) << 1);
}

int32_t rivals_holdings_value(Sim *s)
{
    int32_t v = 0;
    for (int k = 1; k < NPLAYERS; k++)
        if (B_(JP(k), 0)) v += S_(JP(0), 0xA3 + U_(JP(k), 2) * 2) * I_(KP(U_(JP(k), 2)), 0x66);
    return v;
}

/* ======================================================= 0x49B5B : bourse d'un concurrent */
static int TF(Sim *s, uint32_t a, uint8_t *J) { return X8(s, a + B_(J, 0x1F) + B_(J, 0x1A) * 5); }   /* [0x1A*5 + 0x1F] */

static void rival_trade(Sim *s, int me)
{
    uint8_t *J = JP(me);
    int t = B_(J, 0);
    if (t == 0 || t == 1 || t == 6) return;
    int mp = U_(J, 2); uint8_t *MK = KP(mp);
    int32_t lim_hi = X32(s, 0xB9355 + B_(J, 0x1A) * 0x14 + B_(J, 0x1C) * 4);
    int32_t lim_lo = X32(s, 0xB92F1 + B_(J, 0x1A) * 0x14 + B_(J, 0x1C) * 4);
    int32_t l30;
    if (I_(J, 10) < lim_hi && 12000 < W->clock) l30 = 1000000;
    else if (S_(J, 0x35) < -100 && I_(J, 10) < 50000) l30 = 100;
    else l30 = 0;
    int base = X16(s, 0xB92BF + B_(J, 0x1B) * 2 + B_(J, 0x1A) * 10);
    l30 += base;
    int32_t l2c = base, l1c = 0, l3c = -1; int l38 = -1;
    int t1ac = X8(s, 0xB91AC + B_(J, 0x1C) + B_(J, 0x1A) * 5);
    int32_t l40 = t1ac, l44 = t1ac;
    int buy = 0xFFFF, sell = 0xFFFF;
    for (int k = 0; k < NPLAYERS; k++) {
        uint8_t *O = JP(k); int op = U_(O, 2), ot = B_(O, 0); uint8_t *OK = KP(op);
        int elig = (op != mp && (S_(OK, 0x60) != 0 || S_(J, 0xA3 + op * 2) != 0) && ot != 1 && ot != 6)
                || ((ot == 1 || ot == 6) && 1000 < W->clock - RV->last_buy);
        if (!elig) continue;
        int32_t sc = ((C_(OK, 0x21) - C_(OK, 0x22)) * 0x100 + C_(OK, 0x21) * 0x80) * TF(s, 0xB9229, J)
                   + (U_(OK, 0x33) + B_(OK, 0x51) * -8) * 0x10 * TF(s, 0xB91F7, J)
                   + ((I_(O, 10) - I_(O, 0x12)) / 256) * TF(s, 0xB92A6, J)
                   + (I_(OK, 0x19) / 512) * TF(s, 0xB9210, J)
                   + (int32_t)(rnd(s, 0x10000) % (B_(J, 0x1F) + 1)) * 0x100;
        if (U_(OK, 0x62) != 0) {
            int32_t pct = S_(J, 0xA3 + op * 2) * 100 / U_(OK, 0x62);
            int w = TF(s, 0xB9274, J); if (!(pct < 0x29 || 0x3B < pct)) w *= 4;
            sc = (sc - TF(s, 0xB928D, J) * U_(OK, 0x60) * 100 / U_(OK, 0x62)) + w * pct;
            if (k == C_(J, 0x32)) sc += S_(J, 0x30);
            int32_t theirs = U_(O, 0xA3 + mp * 2) * 100 / U_(OK, 0x62);
            if (l1c < theirs) { l38 = k; l3c = theirs * X8(s, 0xB91C5 + B_(J, 0x1C) + B_(J, 0x1A) * 5); l1c = theirs; }
        }
        int32_t mine_left = I_(O, 10) - I_(MK, 0x66) * U_(MK, 0x62) / 2;
        if (U_(J, 0xA3 + mp * 2) < U_(O, 0xA3 + mp * 2) && 0 < mine_left) l40 = t1ac * 0x1E + 1000;
        if (U_(J, 0xA3 + mp * 2) < U_(O, 0xA3 + mp * 2) + 1 && 0 < mine_left) l44 = t1ac * 0x1E + 1000;
        if (sc < l30 && S_(J, 0xA3 + op * 2) != 0) { l30 = sc; sell = k; }
        if (l2c < sc - I_(OK, 0x66) / 32 && S_(OK, 0x60) != 0 && lim_hi < I_(J, 10) - I_(OK, 0x66)) { l2c = sc; buy = k; }
    }
    if (-1 < l38) C_(J, 0x32) = (int8_t)l38;
    if (0 < l3c) S_(J, 0x30) = (int16_t)(l3c / 2);
    if (S_(MK, 0x60) != 0) {                                  /* son propre parc */
        int32_t sc = TF(s, 0xB9229, J) * (C_(MK, 0x21) * 0x80 + (C_(MK, 0x21) - C_(MK, 0x22)) * 0x100)
                   + TF(s, 0xB91F7, J) * (U_(MK, 0x33) + B_(MK, 0x51) * -8) * 4
                   + ((I_(J, 10) - I_(J, 0x12)) / 256) * TF(s, 0xB92A6, J)
                   + (I_(MK, 0x19) / 512) * TF(s, 0xB9210, J);
        if (U_(MK, 0x62) != 0) {
            int32_t v = sc - U_(MK, 0x60) * 100 / U_(MK, 0x62) * TF(s, 0xB928D, J);
            int32_t pct = U_(J, 0xA3 + mp * 2) * 100 / U_(MK, 0x62);
            sc = v + TF(s, 0xB9274, J) * ((pct < 0x1F || 0x32 < pct) ? 1 : 4) * pct;
        }
        if (l2c < sc + l40 && S_(MK, 0x60) != 0 && lim_hi < I_(J, 10) - I_(MK, 0x66)) buy = me;
        if (sc + l44 < l30 && S_(J, 0xA3 + mp * 2) != 0) sell = me;
    }
    if (sell == 0xFFFF || sell == buy) {
        if (sell == 0xFFFF || lim_hi <= I_(J, 10)) {
            if ((buy != 0xFFFF && lim_lo < I_(J, 10)) || (buy == me && (lim_lo / 4 < I_(J, 10) || (W->clock < 12000 && 0 < I_(J, 10)))))
                share_buy(s, buy, J);
        } else share_sell(s, sell, J);
    } else share_sell(s, sell, J);
    if (I_(J, 10) < lim_lo) S_(J, 0x35) += 10;
    else if (I_(J, 10) < lim_hi) S_(J, 0x35) += 0x14;
    else if (I_(J, 10) < 0) S_(J, 0x35) += 0x32;
    if (I_(J, 0x12) / 256 + 100 < S_(J, 0x35) && I_(J, 0x12) + 50000 <= loan_cap(MK)) {
        I_(J, 0x12) += 50000; I_(J, 10) += 50000; S_(J, 0x35) = 0;
    }
}

/* ======================================================= par tick (0x12B1F) */
void rivals_tick(Sim *s)
{
    rivals_sync_in(s);
    for (int i = 0; i < NPLAYERS; i++) {                      /* 0x6EE22 */
        uint8_t *J = JP(i);
        if (!B_(J, 0)) continue;
        S_(J, 0x33)++;
        if (S_(J, 0x33) != S_(J, 0x2E)) continue;
        S_(J, 0x33) = 0;
        if (B_(J, 0) == 1 || B_(J, 0) == 6) continue;        /* joueur humain : traité par le jeu lui-même */
        rival_month(s, J);
    }
    if (1999 < W->clock && P->mode == 2) rival_trade(s, (W->clock % 1000) % 25);
    rivals_sync_out(s);
    if (RV->last_buy == W->clock && RV->buyer > 0) RV->buy_note = 1;      /* message 641 : composé par l'interface */
}

/* ======================================================= fin d'année */
int32_t rivals_year_a(Sim *s)                                 /* 0x729D8 */
{
    rivals_sync_in(s);
    int32_t got = 0, paid = 0, loans = 0;
    for (int i = 0; i < NPLAYERS; i++) {
        uint8_t *J = JP(i);
        if (!B_(J, 0)) continue;
        uint8_t *K = Kof(s, J);
        if (i != 0) {                                          /* valeur du parc (le parc humain est fait par econ_year) */
            I_(K, 0x19) = 0;
            for (int k = 9; k >= 0; k--) {
                I_(K, 0x19) += I_(J, 0x37 + k * 4) * XS16(s, 0xB52DA + k * 2) / 100;
                if (k) I_(J, 0x37 + k * 4) = I_(J, 0x33 + k * 4);
            }
            I_(J, 0x37) = 0;
        }
        B_(J, 0xA1) = 'D'; B_(J, 0xA2) = 7;
        int32_t worth = 0;
        for (int k = 0; k < NPLAYERS; k++) {                  /* dividendes */
            uint8_t *O = JP(k); int op = U_(O, 2);
            int16_t h = S_(J, 0xA3 + k * 2);
            if (!B_(O, 0) || !h || U_(J, 2) == op) continue;
            if (0 < I_(O, 10)) {
                int tot = U_(KP(op), 0x62); if (!tot) tot = 1;
                int32_t d = h < tot / 2 ? h * I_(O, 10) / (tot << 5) : h * I_(O, 10) / (tot << 4);
                if (30000 < d) d = 30000;
                if (B_(J, 0) == 1 || B_(J, 0) == 6) { if (i == 0) got += d; } else I_(J, 10) += d;
                if (B_(O, 0) == 1 || B_(O, 0) == 6) { if (k == 0) paid += d; } else I_(O, 10) -= d;
            }
            worth += h * I_(KP(op), 0x66);
        }
        if (i == 0) { loans += P->loan; continue; }          /* faillite du joueur humain : econ_year */
        if (I_(J, 10) + worth < 0 || I_(K, 0x66) < 100) {      /* faillite d'un concurrent : il disparaît */
            int mp = U_(J, 2);
            B_(K, 0x18) = 0; B_(J, 0) = 0; B_(J, 1) = 0;
            if (B_(J, 5) < 32) RV->owner[B_(J, 5)] = -1;
            B_(K, 0xA7) = 0xFF; I_(K, 0x66) = 0; S_(K, 0x62) = 0;
            for (int k = 0; k < NPLAYERS; k++) {
                if (!B_(JP(k), 0)) continue;
                int16_t h = S_(J, 0xA3 + k * 2);
                if (h == 0 || mp == k) { if (h) { S_(J, 0xA3 + k * 2) = 0; S_(K, 0x5E) = 0; } }
                else {
                    uint8_t *OK = KP(U_(JP(k), 2));
                    I_(OK, 0x6A) = I_(OK, 0x66);
                    S_(OK, 0x60) += h;
                    I_(OK, 0x66) -= h * 100 / (U_(OK, 0x62) ? U_(OK, 0x62) : 1);
                    if ((U_(OK, 0x62) / 10) * I_(OK, 0x66) < I_(OK, 0x72)) I_(OK, 0x72) = I_(OK, 0x66) * (U_(OK, 0x62) / 10);
                    S_(OK, 0x5C) -= h;
                    if (I_(OK, 0x66) < 100) I_(OK, 0x66) = 99;
                    S_(J, 0xA3 + k * 2) = 0;
                }
            }
            for (int k = 0; k < NPLAYERS; k++) S_(JP(k), 0xA3 + mp * 2) = 0;
            S_(K, 0x5C) = 0; S_(K, 0x60) = 0;
            RV->created--;
            memcpy(J, s->r->tab + (0xBA840 - 0xB0000) + mp * 0x222, 0x222);
            message(s, "A rival park has gone bankrupt.");
            continue;
        }
        loans += I_(J, 0x12);
    }
    if (got) ledger(s, 21, got);
    if (paid) ledger(s, 22, -paid);
    rivals_sync_out(s);
    return loans;
}

/* 0x7401C : six classements annuels (score sur 27 bits, tri décroissant 0x811AA / 0x3F296), J+0x97..+0x9C = rangs,
   J+0x95 = somme ; puis 0x73347 : réputation d'après le rang et dérive des traits de l'IA (J+0x27..+0x2C). */
/* 0x811AA : tri rapide de la bibliothèque du jeu (pivot au milieu, pile explicite), comparateur 0x3F296 = décroissant.
   Reproduit tel quel pour que l'ordre des ex æquo soit celui de l'original. */
static void qsort_orig(int *a, int n, const int32_t *key)
{
    int sb[32], sn[32], sp = 0, base = 0;
#define CMP(x, y) (key[a[y]] - key[a[x]])                     /* −(x − y) */
#define SWP(x, y) do { int t_ = a[x]; a[x] = a[y]; a[y] = t_; } while (0)
    for (;;) {
        while (n < 2) { if (sp == 0) return; sp--; base = sb[sp]; n = sn[sp]; }
        if (n == 2) { if (0 < CMP(base, base + 1)) SWP(base, base + 1); n = 0; continue; }
        SWP(base, base + n / 2);
        int last = base, m = 0, lastne = 0;
        for (int i = 1; i < n; i++) {
            int c = CMP(base + i, base);
            if (c < 1) { last++; m++; if (m != i) SWP(base + i, last); }
            if (c != 0) lastne = m;
        }
        if (m == n - 1 && lastne == 0) { n = 0; continue; }
        if (m != 0) SWP(base, last);
        int n2 = n - m - 1;
        if (m != lastne) m = lastne + 1;
        int right = last + 1;
        if (m < n2) { sb[sp] = right; sn[sp] = n2; n = m; }
        else { sb[sp] = base; sn[sp] = m; base = right; n = n2; }
        sp++;
    }
#undef CMP
#undef SWP
}

static int32_t s27(int32_t v) { return (int32_t)((uint32_t)v << 5) >> 5; }
static int rank_scores(Sim *s, int idx[NPLAYERS], int32_t sc[6][NPLAYERS], int clear)
{
    int n = 0;
    for (int i = 0; i < NPLAYERS; i++) {
        uint8_t *J = JP(i); if (clear) S_(J, 0x95) = 0;
        if (!B_(J, 0)) continue;
        uint8_t *K = Kof(s, J);
        int32_t hold = 0;
        for (int k = 0; k < NPLAYERS; k++) hold += U_(J, 0xA3 + k * 2) * I_(KP(U_(JP(k), 2)), 0x66);
        sc[0][n] = s27((I_(J, 10) - I_(J, 0x12)) + hold);
        sc[1][n] = s27(B_(K, 0x48) + B_(K, 0xE0) * 8 + B_(K, 0x82) * 0x10 + U_(K, 0x33) * 2 + S_(K, 0x1F));
        sc[2][n] = s27(S_(K, 0xD4) * 4 + B_(K, 0x92) * B_(K, 0x82) + I_(K, 0x8A));
        sc[3][n] = s27(B_(K, 0x83) * 8 + B_(K, 0xE0) * 8 + U_(K, 0xC2));
        int32_t v = s27(U_(K, 0x7C) + (S_(K, 0x80) * -2 - I_(K, 0x97)) + S_(K, 0xCC) * 8 + U_(K, 0x7E) * 0x40 + (int32_t)((uint32_t)I_(K, 0x37) >> 6));
        if (B_(K, 0x83)) v = s27((int32_t)((20 - (uint32_t)I_(K, 0x84) / B_(K, 0x83)) * 4) + v);
        sc[4][n] = v;
        sc[5][n] = s27(I_(K, 0x43));
        idx[n++] = i;
    }
    return n;
}
/* listes des classements telles que l'écran 0x7401C les affiche : l[0..5] = classements (ordre des scores sc0..sc5),
   l[6] = classement général (somme des rangs, 0xDE1E0) ; valeurs = n° de fiche ; renvoie le nombre de parcs */
int rivals_rank_lists(Sim *s, int l[7][NPLAYERS])
{
    int idx[NPLAYERS]; int32_t sc[6][NPLAYERS], sum[NPLAYERS];
    int n = rank_scores(s, idx, sc, 0);
    for (int k = 0; k < n; k++) sum[k] = 0;
    for (int c = 0; c < 6; c++) {
        int ord[NPLAYERS]; for (int k = 0; k < n; k++) ord[k] = k;
        qsort_orig(ord, n, sc[c]);
        for (int r = 0; r < n; r++) { l[c][r] = idx[ord[r]]; sum[ord[r]] += r; }
    }
    int ord[NPLAYERS]; for (int k = 0; k < n; k++) { ord[k] = k; sum[k] = s27(-sum[k]); }
    qsort_orig(ord, n, sum);
    for (int r = 0; r < n; r++) l[6][r] = idx[ord[r]];
    return n;
}
static void rankings(Sim *s)
{
    int idx[NPLAYERS]; int32_t sc[6][NPLAYERS];
    int n = rank_scores(s, idx, sc, 1);
    static const int RANKOFF[6] = { 0x97, 0x9A, 0x98, 0x9B, 0x99, 0x9C };
    for (int c = 0; c < 6; c++) {
        int ord[NPLAYERS]; for (int k = 0; k < n; k++) ord[k] = k;
        qsort_orig(ord, n, sc[c]);
        for (int r = 0; r < n; r++) { uint8_t *J = JP(idx[ord[r]]); U_(J, 0x95) += (uint16_t)r; B_(J, RANKOFF[c]) = (uint8_t)r; }
    }
    {   /* 0x7401C, page du classement général (cas 0x0A) : tri sur −(somme des rangs) (0xDE1E0), puis J+0x95 = place + 1
           (de 1 à n). 0x73347 lit cette place, pas la somme : sans ça, un joueur seul (somme 0) passait dans la tranche
           « premier quart » de la réputation. Vérifié sur les sauvegardes de test (J+0x95 = 1 après la fin d'année). */
        int32_t sum[NPLAYERS] = { 0 }; int ord[NPLAYERS];
        for (int k = 0; k < n; k++) { ord[k] = k; sum[k] = s27(-(int32_t)U_(JP(idx[k]), 0x95)); }
        qsort_orig(ord, n, sum);
        for (int r = 0; r < n; r++) U_(JP(idx[ord[r]]), 0x95) = (uint16_t)(r + 1);
    }
    int np = RV->created ? RV->created : 1;
    for (int i = 0; i < NPLAYERS; i++) {                        /* 0x73347 */
        uint8_t *J = JP(i);
        if (!B_(J, 0)) continue;
        uint8_t *K = Kof(s, J);
        C_(K, 0x22) = C_(K, 0x21);
        uint8_t pc = (uint8_t)(U_(J, 0x95) * 100 / np);
        if (pc < 0x1A) C_(K, 0x21) = (int8_t)X8(s, 0xB52EC + U_(J, 0x95) + 1);
        else if (0x4A < pc) C_(K, 0x21) = (int8_t)X8(s, 0xB52F8 + np - U_(J, 0x95));
        static const int TR[6][2] = { { 0x27, 0x20 }, { 0x29, 0x22 }, { 0x2A, 0x23 }, { 0x2B, 0x24 }, { 0x28, 0x21 }, { 0x2C, 0x25 } };
        static const int RK[6] = { 0x97, 0x98, 0x99, 0x9A, 0x9B, 0x9C };
        for (int k = 0; k < 6; k++) {
            C_(J, TR[k][0]) = (int8_t)((C_(J, RK[k]) - np * C_(J, TR[k][1]) / 100) / 2);
            if (C_(J, TR[k][0]) == 0) C_(J, TR[k][0]) = 1;
        }
        int d = (B_(J, 0x1C) + 1) / 2;
        if (d < C_(J, 0x97) && X8(s, 0xBE057 + B_(J, 0x1B) + B_(J, 0x1A) * 5) * 12000 < W->clock) C_(J, 0x97) = (int8_t)(C_(J, 0x97) - d);
        static const int DEC[5] = { 0x9A, 0x98, 0x9B, 0x99, 0x9C };
        for (int k = 0; k < 5; k++) if (d < C_(J, DEC[k])) C_(J, DEC[k]) = (int8_t)(C_(J, DEC[k]) - d);
    }
    P->rep_prev = C_(KP(0), 0x22); P->rep = C_(KP(0), 0x21);   /* réputation du joueur humain */
}

void rivals_year_b(Sim *s)
{
    rivals_sync_in(s);
    /* 0x7401C : arrivée de concurrents, au plus 4 par an, jusqu'au nombre choisi (0xD66F0) */
    int want = RIVALS_N[P->rivals < 0 || P->rivals > 3 ? 0 : P->rivals], have = 0;
    for (int i = 1; i < NPLAYERS; i++) if (B_(JP(i), 0)) have++;
    if (have < want) {
        int add = want > 4 ? 4 : want, n0 = add;
        for (int i = 1; i < NPLAYERS && add; i++) if (!B_(JP(i), 0)) { B_(JP(i), 0) = 7; add--; }
        if (add != n0) { create_parks(s); message(s, "New rival parks have opened their gates."); }
    }
    rankings(s);
    for (int i = 1; i < NPLAYERS; i++) {
        uint8_t *J = JP(i);
        if (!B_(J, 0)) continue;
        uint8_t *K = Kof(s, J);
        S_(K, 0xCA) = (int16_t)(S_(K, 0xCA) - P->econ_idx * 100 / 128);
        I_(K, 0x27) = I_(K, 0x23); I_(K, 0x23) = 0;           /* cumuls de l'année */
        I_(K, 0x2F) = I_(K, 0x2B); I_(K, 0x2B) = 0;
        S_(K, 0x35) = S_(K, 0x33); S_(K, 0x33) = 0;
        I_(K, 0x43) = 0; I_(K, 0x37) = 0; I_(K, 0x3F) = 0;     /* 0x7401C : remis à zéro avec les cumuls (manquaient) */
        if (P->mode == 2) {                                    /* cours annuel 0x4ADE6 */
            int32_t c = I_(K, 0x66), v = I_(K, 0x19) / 256;
            c += v > 1000 ? 1000 : v;
            c += 128 * C_(K, 0x21) + 256 * (C_(K, 0x21) - C_(K, 0x22));
            int32_t a = 16 * (S_(K, 0x35) - 8 * B_(K, 0x51)); a = a < -2000 ? -2000 : a > 1000 ? 1000 : a; c += a;
            int32_t b = (I_(J, 10) - I_(J, 0x12)) / 256; b = b < -2000 ? -2000 : b > 1000 ? 1000 : b; c += b;
            c += 4 * (128 - rnd(s, 256));
            int ctry = B_(J, 5);
            int ir = 800 - (ctry < s->r->ncountry ? econ_interest(s, ctry) : 0); c += (ir < -800 ? -800 : ir) / 2;
            c -= S_(K, 0x60) * 100 / (S_(K, 0x62) ? S_(K, 0x62) : 1);
            if (c < 99) c = 99;
            while (c > 15000 && S_(K, 0x62) < 26000) { c /= 2; S_(K, 0x62) *= 2; S_(K, 0x60) *= 2; rivals_split(s, U_(J, 2)); }
            if (c > 15000) c = 15000;
            I_(K, 0x6A) = I_(K, 0x66); I_(K, 0x66) = c;
        }
    }
    RV->conj2 = (int16_t)((P->econ_idx + 2 + rnd(s, 0x10000) % 2) * 0x80 / 12);
    rivals_sync_out(s);
}

/* ======================================================= récompenses de l'année (0x76FA3) */
static uint8_t grade(int32_t v, int32_t a, int32_t b, int32_t c, int32_t d, int32_t *prize)
{
    if (a <= v) { *prize += 10000; return 1; }
    if (b <= v) { *prize += 5000; return 2; }
    if (c <= v) return 3;
    if (d <= v) return 4;
    return 5;
}

int32_t rivals_awards(Sim *s)
{
    rivals_sync_in(s);
    int32_t prize = 0, y = W->clock / 12000;
    memset(P->aw, 0, sizeof P->aw);
    if (P->mode == 2) {                                         /* parc le mieux coté (0xB7A36) */
        int32_t best = 0; int who = 0xFF;
        for (int k = 0; k < NPLAYERS; k++) {
            uint8_t *K = KP(U_(JP(k), 2));
            if (best < U_(K, 0x62) * I_(K, 0x66)) { best = I_(K, 0x66) * U_(K, 0x62); who = k; }
        }
        if (who == 0) { P->aw[7] = 1; prize = 10000; }
    }
    /* rides du joueur : coaster (records 0x43689) et variété ; rivière et circuit auto : longueurs relevées à la pose (place_ride) */
    uint8_t cnt[MAX_RIDE_MODELS]; memset(cnt, 0, sizeof cnt);
    int variety = 0, nr = 0, mec = 0; int32_t relsum = 0, wearsum = 0;
    for (int i = 1; i < MAX_OBJ; i++) {
        const Obj *o = &W->o[i];
        if (o->cls == CL_STAFF && s->r->staff[o->type].cat == SC_MECHANIC) mec++;
        if (o->cls != CL_RIDE || o->model < 0 || o->model >= MAX_RIDE_MODELS) continue;
        const RideModel *m = &s->r->ride[o->model];
        if (m->mode == 6 && m->track != 3) coaster_records(s, i);
        if (cnt[o->model]++ < 2) variety++; else variety--;
        nr++; relsum += W->r_rel[o->model]; wearsum += o->wear;
    }
    /* records de montagnes russes : comparés aux autres joueurs (les IA d'après la taille de leurs montagnes russes) */
    int hh = P->cst_h, hn = P->cst_n; int32_t hv = P->cst_v;
    for (int k = 0; k < NPLAYERS; k++) {                      /* comme l'original : les 25 fiches, actives ou non */
        uint8_t *J = JP(k), *K = KP(U_(J, 2));
        if (B_(J, 0) == 1 && U_(J, 2) != 0) continue;           /* autre joueur humain : aucun en solo */
        int sz = C_(K, 0xA7);
        if (sz == -1) continue;
        int a = X8(s, 0xBDDA0 + B_(J, 0x1A) + sz * 0x27), b = X16(s, 0xBDD96 + B_(J, 0x1A) * 2 + sz * 0x27);
        int32_t c = X32(s, 0xBDD92 + sz * 0x27);
        if (hh < a) hh = a;
        if (hn < b) hn = b;
        if ((uint32_t)hv < (uint32_t)c) hv = c;
    }
    if (hh == P->cst_h && 4 < P->cst_h) { P->aw[6] |= 1; prize += 10000; }
    if (hn == P->cst_n && 0x1E < P->cst_n) { P->aw[6] |= 2; prize += 10000; }
    if (hv == P->cst_v && 30000 < P->cst_v) { P->aw[6] |= 4; prize += 10000; }
    if (0x1E < P->riv_len) { P->aw[8] = 1; prize += 5000; }    /* aucun concurrent IA n'a de rivière ni de circuit */
    if (0x1E < P->kart_len) { P->aw[5] = 1; prize += 5000; }
    P->aw[2] = grade(P->res_done_pts / (y + 1), 200, 150, 100, 50, &prize);          /* technologie (0xB7A0E) */
    if (nr) {                                                                         /* sécurité (0xB79FE) */
        int32_t v = (mec - nr / 4) * 16 + relsum / nr - 3 * (wearsum / nr) - P->ejected / (y + 1) - (P->destroyed << 7) / (y + 1);
        P->aw[0] = grade(v, 0x1E, 0xF, 0, -0x1E, &prize);
    }
    if (P->open && P->bus_avg) {                                                      /* popularité (0xB7A06) */
        int32_t v = (int32_t)(P->year_visitors > 65535 ? 65535 : P->year_visitors) * 100 / (P->bus_avg * 12);
        /* K+0x33 est un mot : dans l'original il reboucle à 65 536 (un parc très fréquenté retomberait à « lamentable »).
           Bug d'origine corrigé : bloqué à 65 535. P+0x51 nul : l'original divise par zéro (plantage) ; ici pas de note */
        P->aw[1] = grade(v, 0x5A, 0x4B, 0x37, 0x23, &prize);
    }
    if (nr) {                                                                         /* variété (0xB7A16) */
        if (y * 2 + 6 <= variety || 0x14 <= variety) { P->aw[3] = 1; prize += 10000; }
        else if ((y * 3) / 2 + 5 <= variety) { P->aw[3] = 2; prize += 5000; }
        else if (y + 4 <= variety) P->aw[3] = 3;
        else if (y / 2 + 3 <= variety) P->aw[3] = 4;
        else P->aw[3] = 5;
    }
    if (P->present) {                                                                 /* ambiance (0xB7A1E) */
        int64_t sum = 0; int np = 0;
        for (int i = 1; i < MAX_OBJ; i++) if (W->o[i].cls == CL_PEEP && W->o[i].in_park) { sum += W->o[i].happy; np++; }
        int32_t h = np ? (int32_t)(sum / np) : 0;
        if (P->happy_hi <= h) { P->aw[4] = 1; prize += 10000; }
        else if (P->happy_hi - 100 <= h) { P->aw[4] = 2; prize += 5000; }
        else if (P->happy_lo <= h) P->aw[4] = 3;
        else if (P->happy_lo - 200 <= h) P->aw[4] = 4;
        else P->aw[4] = 5;
    }
    P->aw_prize = prize; P->aw_year = (int16_t)y;
    if (prize) ledger(s, 15, prize);
    return prize;
}

/* ======================================================= vente du parc aux enchères (0x7C36D, 0x7B73E) */
int rivals_next_bidder(Sim *s, int32_t price, int cur)          /* 0x73EE8 : premier joueur assez riche */
{
    rivals_sync_in(s);
    for (int k = 0; k < NPLAYERS; k++) {
        uint8_t *J = JP(k);
        if (!B_(J, 0) || k == cur || k == 0) continue;
        int32_t w = 0;
        for (int p = 0; p < NPLAYERS; p++)
            if (B_(JP(p), 0) && S_(J, 0xA3 + p * 2)) w += S_(J, 0xA3 + p * 2) * I_(KP(U_(JP(p), 2)), 0x66);
        if (price / 2 < w + (I_(J, 10) - I_(J, 0x12))) return k;
    }
    return -1;
}

int32_t rivals_sale_price(Sim *s) { return P->value * 2 / 1000 * 1000; }

int rivals_can_sell(Sim *s)
{
    int32_t pr = rivals_sale_price(s);
    return 50000 < pr && rivals_next_bidder(s, pr, -1) >= 0 && 60000 < W->clock;
}

/* Règlement : l'acheteur paie (et, comme l'original, retranche aussi son propre prêt), vend des actions s'il passe
   sous 0 ; le joueur vend toutes ses actions ; renvoie l'argent de départ du parc suivant (0xD6718). */
int32_t rivals_settle_sale(Sim *s, int winner, int32_t paid)
{
    rivals_sync_in(s);
    uint8_t *WJ = JP(winner);
    I_(WJ, 10) -= paid;
    I_(WJ, 10) -= I_(WJ, 0x12);
    for (int k = 0; k < NPLAYERS && I_(WJ, 10) < 0; k++)
        if (B_(JP(k), 0) && S_(WJ, 0xA3 + k * 2))
            for (int n = S_(WJ, 0xA3 + k * 2); n > 0 && I_(WJ, 10) < 0; n--) share_sell(s, k, WJ);
    for (int k = 0; k < NPLAYERS; k++)
        while (S_(JP(0), 0xA3 + k * 2) > 0) share_sell(s, k, JP(0));
    rivals_sync_out(s);
    return paid - P->loan + P->money;
}

int rivals_player_rank(Sim *s) { uint8_t *J = JP(0); return U_(J, 0x95); }
int32_t rivals_player_k32(Sim *s, int off) { uint8_t *K = KP(0); return I_(K, off); }
void rivals_player_set_k32(Sim *s, int off, int32_t v) { uint8_t *K = KP(0); I_(K, off) = v; }

/* ======================================================= 0x51111 : impôts locaux et inflation (fin d'année)
   Pour chaque fiche active, pays c = J+5 (négatif : entrée 0) dans la table 0xB7B38 (copie World.c_*) :
   - terrain non racheté (J+0x221 = 0) : base = cases dont 0xB44D9[type] ≠ 0 (joueur humain, ajoutées au compteur,
     jamais remis à 0 : comme l'original), ou (boutiques K+0xE0 + attractions K+0x82) × 32 (IA, sauf fiche 1) ;
     impôt = base × impôt du pays / 100, dû après les années d'exemption (+0xE) : joueur → livre (0x19) et B+0x68C,
     IA → J+10 ; puis impôt du pays += inflation × impôt / 10 000 ;
   - fiche 1 (le joueur) : prix des attractions et des boutiques += inflation × prix / 10 000, arrondis à 250 près
     en dessous ; B+0x3E (argent des visiteurs) += B+0x3E × (inflation >> 4) / 10 000 (< 200 → 0, max 10 000) ;
   - autres fiches (sauf 6) : J+0xD9 (au moins 128) += J+0xD9 × inflation / 10 000 ;
   - dérive du pays : d = inflation / 4 − hasard % (inflation / 2) ; si d ≠ 0 : inflation + d bornée [10, 10 000],
     intérêt + (hasard % 2d) (reste toujours ≥ 0, division signée 64 bits) : < 10 → 10, > 15 000 → 10 000. */
void rivals_inflation(Sim *s)
{
    econ_world_init(s);
    int16_t cnt = 0;
    for (int i = 0; i < NPLAYERS; i++) {
        uint8_t *J = JP(i);
        if (!B_(J, 0)) continue;
        int c = (int8_t)B_(J, 5) < 0 ? 0 : B_(J, 5); if (c >= 32) c = 0;
        uint16_t infl = (uint16_t)W->c_infl[c];
        if (!B_(J, 0x221)) {
            if (i == 0) { for (int y = 0; y < MAP_H; y++) for (int x = 0; x < MAP_W; x++) if (s->r->props[W->map[y][x].type]) cnt++; }
            else if (B_(J, 0) != 1) { uint8_t *K = Kof(s, J); cnt = (int16_t)((B_(K, 0xE0) + B_(K, 0x82)) * 0x20); }
            int32_t tax = (int32_t)cnt * (uint16_t)W->c_tax[c] / 100;
            int exempt = c < s->r->ncountry ? s->r->country[c].taxfree : 3;
            if (tax != 0 && exempt < (int)(W->clock / 12000)) {
                if (i == 0) { ledger(s, 0x19, -tax); W->tax_paid = tax; I_(J, 10) = P->money; }
                else if (B_(J, 0) != 1) I_(J, 10) -= tax;
                W->c_tax[c] = (int16_t)((int32_t)infl * (uint16_t)W->c_tax[c] / 10000 + W->c_tax[c]);
            }
        }
        /* IMUL32 : produit 32 bits qui déborde comme l'imul d'origine (après une vingtaine d'années d'inflation,
           coût × taux dépasse 2^31 : l'original repart en négatif ; reproduit sans comportement indéfini en C) */
        if (B_(J, 0) == 1) {
            for (int m = 0; m < s->r->nride && m < MAX_RIDE_MODELS; m++) { W->r_cost[m] += IMUL32(infl, W->r_cost[m]) / 10000; W->r_cost[m] -= W->r_cost[m] % 250; }
            for (int m = 0; m < s->r->nshop && m < MAX_SHOP_MODELS; m++) { W->s_cost[m] += IMUL32(infl, W->s_cost[m]) / 10000; W->s_cost[m] -= W->s_cost[m] % 250; }
            uint32_t b = (uint16_t)W->peep_base, nb = b + b * (uint32_t)(infl >> 4) / 10000;
            if (nb < 200) nb = 0;
            if (nb > 10000) nb = 10000;
            W->peep_base = (int16_t)nb;
        } else if (B_(J, 0) != 6) {
            if (I_(J, 0xD9) < 0x80) I_(J, 0xD9) = 0x80;
            I_(J, 0xD9) += I_(J, 0xD9) * (int32_t)infl / 10000;
        }
        int d = (infl >> 2) - (int)((unsigned)rnd(s, 0x10000) % (unsigned)(infl / 2 ? infl / 2 : 1));
        if (d != 0) {
            int ni = (uint16_t)W->c_infl[c] + d;
            W->c_infl[c] = (int16_t)(ni < 10 ? 10 : ni < 0x2711 ? ni : 10000);
            long long r = (long long)rnd(s, 0x10000) % (long long)(d * 2);
            int nr = (uint16_t)W->c_int[c] + (int)r;
            W->c_int[c] = (int16_t)(nr < 10 ? 10 : nr < 0x3A99 ? nr : 10000);
        }
    }
}
