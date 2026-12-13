/* Économie : affluence du bus, traitement mensuel, recherche, fin d'année, prêts, stocks.
   Règles : re/findings/economie.md, visiteurs.md §1, boutiques.md §7. */
#include "sim.h"
#include <string.h>

#define W (s->w)
#define P (&s->w->park)

void econ_world_init(Sim *s)
{
    if (W->econ_init) return;
    const Rules *r = s->r;
    for (int m = 0; m < r->nshop && m < MAX_SHOP_MODELS; m++) W->s_cost[m] = r->shop[m].cost;
    for (int c = 0; c < 32; c++) {
        const Country *k = c < r->ncountry ? &r->country[c] : NULL;
        W->c_infl[c] = (int16_t)(k ? k->inflation : 450); W->c_int[c] = (int16_t)(k ? k->interest : 525); W->c_tax[c] = (int16_t)(k ? k->tax : 2000);
    }
    const Country *c = r->ncountry ? &r->country[P->country % r->ncountry] : NULL;
    W->peep_base = (int16_t)((2 - (c ? c->econ : 0)) * 1000 + 500);   /* 0x32186 : B+0x3E */
    W->econ_init = 1;
}
int econ_interest(Sim *s, int c)
{
    econ_world_init(s);
    return (uint16_t)W->c_int[c >= 0 && c < 32 ? c : 0];
}

static const Country *country(Sim *s)
{
    static const Country none = { .name = 1, .land = 50, .pop = { 500, 3000, 4000 }, .inflation = 450, .interest = 525, .taxfree = 3, .tax = 2000 };
    return s->r->ncountry ? &s->r->country[P->country % s->r->ncountry] : &none;
}

/* 0x67CD4 (et 0x6804A sans effet de bord) : passagers du prochain bus */
int econ_bus_passengers(Sim *s, int side)
{
    int V = P->excite_sum;
    if (V < 4) { if (side) P->last_bus = 0; return 0; }
    int K = P->bus_cap + P->rep, cap = P->bus_cap;
    int R = P->size_s * (P->games_sum / 2 + V) / 128;
    if (R < 1) R = 1;
    int A = K - (P->entry_price - R) * K / R;
    if (side && cap > 0) P->price_pct = (int16_t)(A * 100 / cap);   /* 0x67CD4 : +0x2C0 = A × 100 / (0xD3818 + 0x48) */
    const Country *c = country(s);
    int n = P->nrides;
    if (n < 8) { if (c->pop[0] < 500) A = A * (c->pop[0] + 200) / 700; }
    else if (n < 16) { if (c->pop[1] < 3000) A = A * (c->pop[1] + 1000) / 4000; }
    else if (c->pop[2] < 5000) A = A * (c->pop[2] + 2000) / 7000;
    int Q = P->penalty;
    if (P->leavers && n) {
        int r = (int)((long)P->leaver_rides * 100 / P->leavers) / n;
        if (r == 0) Q += 4;
        else if (n < 10 && r < 10) Q += 1;
        if (Q && r >= 11) Q -= 1;    /* les branches −2 / −4 sont inaccessibles dans le code d'origine */
        if (Q > cap * 5 / 6) Q = cap * 5 / 6;
        if (Q < 0) Q = 0;
        if (side) P->penalty = (int16_t)Q;
    }
    if (A > cap) A = cap;
    A -= Q;
    if (A + P->present > 800) { if (side) P->year_visitors += A; A = 0; }   /* parc plein */
    if (A < 0) A = 0;
    if (side) P->last_bus = (int16_t)A;
    return A;
}

/* ------------------------------------------------------------------ prêts */

int econ_loan_max(Sim *s) { return ((P->shares_total * P->share_price + 50000) / 50000 + 1) * 50000; }

int econ_borrow(Sim *s)
{
    if (P->loan >= P->shares_total * P->share_price + 50000) return 0;
    P->loan += 50000; ledger(s, 10, 50000);
    return 1;
}

int econ_repay(Sim *s)
{
    if (P->loan < 50000) return 0;
    P->loan -= 50000; ledger(s, 9, -50000);
    return 1;
}

/* ------------------------------------------------------------------ stocks */

void econ_order_stock(Sim *s, int n, int q)
{
    if (n < 0 || n >= NSTOCK || q <= 0 || P->fail_s) return;   /* 0x79A04 : commandes bloquées (B+0x683) */
    Stock *st = &P->stock[n];
    int d = (q < st->ordered ? 3600 : 2600) + rnd(s, 1000);
    d -= 2 * (d / (11 - P->warehouse_level / 2));
    if (d < 250) d = 250;
    st->delay = (int16_t)d; st->elapsed = 1; st->ordered = (int16_t)q;
}

void econ_stock_tick(Sim *s)
{
    for (int n = 0; n < NSTOCK; n++) {
        Stock *st = &P->stock[n];
        if (!st->delay) continue;
        if (++st->elapsed < st->delay) continue;
        ledger(s, 16, -st->ordered * st->cost);           /* payé à la livraison */
        int q = st->qty + st->ordered;
        st->qty = (int16_t)(q > P->warehouse_cap ? P->warehouse_cap : q);
        st->ordered = st->delay = st->elapsed = 0;
    }
}

/* --------------------------------------------------------------- recherche */

static void news(Sim *s, int kind, int model)
{
    W->res_flash = 1;                    /* 0xD7768 : l'icône du panneau clignote jusqu'à l'ouverture de l'écran de recherche */
    if (W->nnews >= 8) return;
    W->news_kind[W->nnews] = (int16_t)kind; W->news_model[W->nnews] = (int16_t)model; W->nnews++;
}

/* Correctif d'un bug d'origine (re/NOTES.md) : un domaine se termine quand la dépense atteint son coût total
   (Σ recherche × 512 pour les attractions et les boutiques, × 128 pour les équipements), mais les points ne
   valent que budget / 64 (ou / 16) arrondi par défaut et chaque découverte demande strictement plus de points
   que son coût : le dernier modèle, le plus cher (la Fontaine Centrale pour les équipements), reste souvent
   introuvable. Quand le domaine est fini, ce qui reste à découvrir devient disponible. */
static void research_unlock_rest(Sim *s, int i)
{
    const Rules *r = s->r;
    if (i == 1) { for (int m = 0; m < r->nride && m < MAX_RIDE_MODELS; m++) if (!W->r_avail[m]) { W->r_avail[m] = 3; W->new_item = 1; news(s, 1, m); } }
    else if (i == 2) { for (int m = 0; m < r->nshop && m < MAX_SHOP_MODELS; m++) if (!W->s_avail[m]) { W->s_avail[m] = 3; W->new_item = 1; news(s, 2, m); } }
    else if (i == 4) { for (int m = 0; m < r->ndecor && m < MAX_DECOR; m++) if (!W->d_avail[m]) { W->d_avail[m] = 1; news(s, 3, m); } }
}

static void research(Sim *s)
{
    const Rules *r = s->r;
    int total = 0;
    for (int i = 0; i < 6; i++) if (!P->res_done[i]) total += P->res_budget[i];
    if (total > 0) ledger(s, 18, -total);
    for (int i = 0; i < 6; i++) {                       /* l'original passe chaque domaine non fini, même sans budget */
        if (P->res_done[i]) { s->res_next[i] = 0; research_unlock_rest(s, i); continue; }   /* aussi les parties déjà finies */
        s->res_next[i] = 100000;                         /* 0xD3588 : plus petit coût vu ce mois-ci */
        P->res_spent[i] += P->res_budget[i];
        P->res_points[i] += P->res_budget[i] / (i == 0 || i == 4 ? 16 : i == 5 ? 256 : 64);
        for (int k = 0; k < 8; k++) {
            int best = -1, bc = 1 << 30;
            switch (i) {
            case 0:
                for (int m = 0; m < r->nride; m++) {
                    if (!W->r_avail[m] || W->r_version[m] >= 90) continue;
                    int c = r->ride[m].research / 8 + W->r_version[m] / 2 + rnd(s, 8);
                    if (c < bc) { bc = c; best = m; }
                }
                if (best >= 0 && bc < s->res_next[i]) s->res_next[i] = bc;
                if (best < 0 || bc >= P->res_points[i]) break;
                P->res_points[i] -= bc; P->res_done_pts += bc;   /* P+0x12C */
                switch (W->r_version[best] % 10) {
                case 0: if (W->r_excite[best] < 99 && W->r_excite[best] < r->ride[best].excite + 10) W->r_excite[best]++; break;
                case 2: if (W->r_seats[best] < 2 * r->ride[best].seats) W->r_seats[best]++; break;
                case 4: if (W->r_dur[best] + 50 <= 2 * r->ride[best].dur) W->r_dur[best] += 50; break;
                case 6: if (W->r_rel[best] + 5 <= 120) W->r_rel[best] += 5; break;
                case 8: { int c = W->r_cost[best] * 15 / 16; c -= c % 100; W->r_cost[best] = c < 500 ? 500 : c; } break;
                }
                W->r_version[best] += 2;
                /* 0x53F13 cas 0 : amélioration silencieuse (ni son 0x30, ni message, ni 0xD7768) */
                continue;
            case 1:
                for (int m = 0; m < r->nride; m++)
                    if (!W->r_avail[m] && r->ride[m].research * 8 < bc) { bc = r->ride[m].research * 8; best = m; }
                if (best >= 0 && bc < s->res_next[i]) s->res_next[i] = bc;
                if (best < 0 || bc >= P->res_points[i]) break;
                P->res_points[i] -= bc; P->res_done_pts += bc; W->r_avail[best] = 3; W->new_item = 1; news(s, 1, best);   /* 0x52F37 : |= 3, 0xD7768 = 1 */
                message(s, "Research: new ride available"); sfx(s, SFX_RESEARCH);
                continue;
            case 2:
                for (int m = 0; m < r->nshop; m++)
                    if (!W->s_avail[m] && r->shop[m].research * 8 < bc) { bc = r->shop[m].research * 8; best = m; }
                if (best >= 0 && bc < s->res_next[i]) s->res_next[i] = bc;
                if (best < 0 || bc >= P->res_points[i]) break;
                P->res_points[i] -= bc; P->res_done_pts += bc; W->s_avail[best] = 3; W->new_item = 1; news(s, 2, best);
                message(s, "Research: new shop available"); sfx(s, SFX_RESEARCH);
                continue;
            case 3:
                for (int m = 0; m < r->nstaff; m++) {
                    if (W->st_level[m] >= 128) continue;
                    int c = W->st_level[m] + rnd(s, 16);
                    if (c < bc) { bc = c; best = m; }
                }
                if (best >= 0 && bc < s->res_next[i]) s->res_next[i] = bc;
                if (best < 0 || bc >= P->res_points[i]) break;
                P->res_points[i] -= 8; P->res_done_pts += 8; W->st_level[best] += 8;
                for (int o = 1; o < MAX_OBJ; o++)    /* 0x53F13 : vitesse +0x13 de tous les employés du type, sans plafond */
                    if (W->o[o].cls == CL_STAFF && W->o[o].type == best) W->o[o].speed = W->st_level[best];
                continue;
            case 4:
                for (int m = 0; m < r->ndecor; m++)
                    if (!W->d_avail[m] && r->decor[m].research * 8 < bc) { bc = r->decor[m].research * 8; best = m; }
                if (best >= 0 && bc < s->res_next[i]) s->res_next[i] = bc;
                if (best < 0 || bc >= P->res_points[i]) break;
                P->res_points[i] -= bc; P->res_done_pts += bc; W->d_avail[best] = 1; news(s, 3, best);   /* 0x53F13 cas 4 : K+0x12C += coût */
                message(s, "Research: new feature available"); sfx(s, SFX_RESEARCH);
                continue;
            case 5:
                /* 0x53F13, domaine 5 : au plus 8 fois par passage ; l'achat automatique du bus (0xD7763) vaut
                   toujours 1 (posé au lancement, jamais remis à 0) */
                if (P->res_points[i] > 40) s->res_next[i] = 40;
                for (int n = 0; n < 8 && P->res_points[i] > 40; n++) {
                    P->res_points[i] -= 40; P->res_done_pts += 40;   /* 0x53F13 cas 5 : K+0x12C += 0x28 */
                    if (P->up_level < 19) {
                        P->up_level++;
                        if (!s->autobus_off) {                       /* 0xD7763 : achat automatique (Maj + B le coupe) */
                            if (P->bus_level < 19) P->bus_level++;   /* garde-fou : la table a 20 niveaux */
                            P->bus_cap = r->bus_cap[P->bus_level];
                            ledger(s, 20, -r->bus_price[P->bus_level]);
                        }
                    }
                    if (P->warehouse_max < 19) P->warehouse_max++;
                }
                break;
            }
            break;
        }
        if (P->res_spent[i] >= P->res_cost[i]) {
            P->res_done[i] = 1; P->res_free += P->res_budget[i]; P->res_budget[i] = 0; P->res_points[i] = 0;   /* sans son dans 0x53F13 */
            research_unlock_rest(s, i);
        }
    }
}

/* ------------------------------------------------------- traitement mensuel */

static void shift_hist(Sim *s, int depth)
{
    int32_t v[7] = { P->m_income, P->m_expense, P->m_entries, P->m_shops, P->m_wages, P->money, P->present };
    for (int sc = 0; sc < depth && sc < 3; sc++)
        for (int k = 0; k < 7; k++) {
            memmove(&P->hist[k][sc][0], &P->hist[k][sc][1], sizeof(int32_t) * 11);
            P->hist[k][sc][11] = v[k];
        }
    /* 0x11C45 : les neuf séries d'origine, même décalage (le classement et le bus sur un octet) */
    int32_t gv[9] = { P->money, P->m_income, P->m_expense, P->last_bus & 0xFF, P->shares_total * P->share_price,
                      P->m_entries, P->m_shops, P->m_wages, rivals_player_rank(s) & 0xFF };
    for (int sc = 0; sc < depth && sc < 3; sc++)
        for (int k = 0; k < 9; k++) { memmove(&P->ghist[k][sc][0], &P->ghist[k][sc][1], sizeof(int32_t) * 11); P->ghist[k][sc][11] = gv[k]; }
}

void econ_month(Sim *s)
{
    int end_year = W->clock % YEAR == 0;
    int depth = end_year ? (W->clock % 48000 == 0 ? 3 : 2) : 1;
    P->profit = P->money - P->prev_money;              /* bénéfice du mois */
    P->prev_money = P->money;
    int t = s->r->ncountry ? econ_interest(s, P->country % s->r->ncountry) : country(s)->interest;   /* centièmes de % par an (table modifiée par 0x51111) */
    int32_t interest; int cat;
    if (P->money >= 1) { interest = -(P->loan * t / 10000) / 12; cat = 7; }
    else { interest = -(P->loan * t / 10000) / 12 + (int32_t)((int64_t)P->money * 2 * t / 120000); cat = 8; }
    {   /* 0x68E34 : capacité moyenne du bus sur l'année (P+0x51), mois m = (horloge % 12 000) / 1 000 */
        int m = (W->clock % 12000) / 1000;
        P->bus_avg = (int16_t)((m * P->bus_avg + (P->bus_cap & 0xFF)) / (m + 1));
        /* K+0xAE = Σ bonheur (+0x54) des visiteurs dont +0x4F ≠ −1, / présents (K+0x1F) : le visage de la barre du bas
           (0xB93BC) en dépend ; le remake ne le posait pas (visage toujours « moyen »). +0x4F vaut −1 avant le portail
           et après le départ (0x22E22, 0x28752) : c'est in_park du remake (qui ne vaut jamais −1) */
        long hs = 0;
        for (int i = 1; i < MAX_OBJ; i++) if (W->o[i].cls == CL_PEEP && W->o[i].in_park) hs += W->o[i].happy;
        rivals_player_set_k32(s, 0xAE, P->present > 0 ? (int32_t)(hs / P->present) : 0);
    }
    int32_t wages = 0;
    for (int i = 1; i < MAX_OBJ; i++) if (W->o[i].cls == CL_STAFF) wages += P->wage[W->o[i].type];
    ledger(s, 5, P->m_entries);                        /* pour mémoire */
    ledger(s, 4, P->m_shops);
    if (wages) ledger(s, 13, -wages);
    if (interest) ledger(s, cat, interest);
    research(s);
    shift_hist(s, depth);
    int32_t profit = P->m_income - P->m_expense;
    P->m_income = P->m_expense = P->m_entries = P->m_shops = P->m_wages = 0;
    if (!end_year) message(s, profit >= 0 ? "Month's profit: %ld" : "Month's loss: %ld", (long)(profit >= 0 ? profit : -profit));
}

/* ---------------------------------------------------------- fin d'année */

void econ_year(Sim *s)
{
    const Rules *r = s->r;
    int32_t value = 0;                                 /* valeur du parc : amortissement sur 10 ans */
    for (int k = 0; k < 10; k++) value += (int32_t)((int64_t)P->build_spend[k] * r->depreciation[k] / 100);
    P->value = value;
    memmove(&P->build_spend[1], &P->build_spend[0], sizeof(int32_t) * 9);
    P->build_spend[0] = 0;
    /* faillite (0x729D8, parc du joueur, avant les concurrents) : argent + actions détenues (+ stocks) < 0
       ou cours < 100. Drapeau B+0x636 : 1re fois = 1 (alerte 0x5E / 0x5F après la fin d'année, état 100) ;
       déjà à 1 = 2 → animation BUSTED (0x5C7D1(1)) puis menu principal, le reste de la fin d'année est
       sauté (0x7401C) ; parc solvable = 0. */
    int32_t worth = P->money + rivals_holdings_value(s);
    if (P->mode == 2) for (int n = 0; n < NSTOCK; n++) worth += P->stock[n].qty * P->stock[n].cost;
    if (worth < 0 || P->share_price < 100) {
        if (P->bankrupt_years == 1) { P->bankrupt_years = 2; return; }
        P->bankrupt_years = 1;
    } else P->bankrupt_years = 0;
    P->nledger = 0; P->led_open = P->money;            /* 0x78B53 : livre de comptes remis à zéro (0x7401C) */
    int32_t loans = rivals_year_a(s);                   /* 0x729D8 : concurrents (valeur, dividendes, faillites) */
    /* conjoncture 0xD668C = Σ prêts / 400 000 + 3 − hasard(6), min 1 ; P+0xCA −= indice × 100 / 128 (0x729D8) */
    P->econ_idx = (int16_t)(loans / 400000 + 3 - rnd(s, 6));
    if (P->econ_idx < 1) P->econ_idx = 1;
    P->wage_idx = (int16_t)(P->wage_idx - P->econ_idx * 100 / 128);
    rivals_inflation(s);                               /* 0x51111 : impôts locaux, inflation, dérive des pays */
    rivals_awards(s);                                  /* 0x76FA3 : récompenses (après 0x729D8) */
    rivals_year_b(s);                                  /* 0x7401C / 0x73347 : arrivées, classements, réputation ; concurrents */
    if (P->mode == 2) {                                /* cours de l'action (0x4ADE6) */
        int c = P->share_price, v = value / 256;
        c += v > 1000 ? 1000 : v;
        c += 128 * P->rep + 256 * (P->rep - P->rep_prev);
        int a = 16 * (P->year_visitors - 8 * 20); a = a < -2000 ? -2000 : a > 1000 ? 1000 : a; c += a;
        int b = (P->money - P->loan) / 256; b = b < -2000 ? -2000 : b > 1000 ? 1000 : b; c += b;
        c += 4 * (128 - rnd(s, 256));
        int ir = 800 - (s->r->ncountry ? econ_interest(s, P->country % s->r->ncountry) : country(s)->interest); c += (ir < -800 ? -800 : ir) / 2;
        c -= P->shares_avail * 100 / (P->shares_total ? P->shares_total : 1);
        if (c < 99) c = 99;
        while (c > 15000 && P->shares_total < 26000) { c /= 2; P->shares_total *= 2; P->shares_avail *= 2; rivals_split(s, 0); }
        if (c > 15000) c = 15000;
        P->share_prev = P->share_price; P->share_price = c;
    }
    int y = W->clock / YEAR;
    if (P->mode != 2) {                                /* 0x7401C : hors Business, les attractions (table 0xCCEF2, +0x88)
                                                          et les boutiques (0xD3C84, +0x42) arrivent seules :
                                                          disponible dès que coût de recherche / k <= années écoulées,
                                                          k = 6 en Simple, 3 en Sim. */
        int k = P->mode == 0 ? 6 : 3;
        for (int m = 0; m < r->nride; m++)
            if (!W->r_avail[m] && r->ride[m].research / k <= y) { W->r_avail[m] = 1; news(s, 1, m); }
        for (int m = 0; m < r->nshop; m++)
            if (!W->s_avail[m] && r->shop[m].research / k <= y) { W->s_avail[m] = 1; news(s, 2, m); }
    }
    message(s, "End of year %d: %ld visitors, park value %ld", y, (long)P->year_visitors, (long)P->value);
    P->year_visitors = 0; P->year_entries = 0;
    /* 0x7401C (fin) : partants de l'année remis à zéro, B+0x6B8 (Σ tours) et B+0x6BC (nombre) ; K+0x43 (Σ bonheur des
       partants) l'est dans la boucle des fiches du même bloc. Le remake les gardait d'une année sur l'autre (relevé
       G0 → G1 de la comparaison DOS), ce qui faussait la pénalité du bus (0x67CD4) */
    P->leavers = 0; P->leaver_rides = 0; P->happy_out = 0;
    rivals_player_set_k32(s, 0x37, 0); rivals_player_set_k32(s, 0x3F, 0);   /* même boucle : K+0x37 (bonus de décor), K+0x3F */
    W->wcount = 0;                                     /* 0x76ED1, fin de 0x7401C : 0xB14D1 = 0 (pas sur le chemin de la faillite) */
}

/* ===================================================================== conseiller (0x5CBDB)
   Les règles sont lues dans l'ordre de la table 0xBA144 (n° de message = texte du groupe LANG 7, A, B).
   Une règle déjà dite reste muette tant que A × fois × 1024 / (maintenant − dernière fois) > 20.
   Le message courant reste affiché 200 tops au moins, puis jusqu'à B tops s'il est toujours vrai.
   Non branchée : 12 (aide contextuelle de la souris) ; 33 ne se déclenche
   jamais dans le jeu. Le reste suit le code (prix d'entrée, stocks,
   saleté, visiteurs perdus, boutiques, argent et prêts, artistes, files, attraction conseillée). */
static int adv_check(Sim *s, int id)
{
    int n = 0;
    /* NEXT: the park is counted once a tick, not once a rule */
    static int artists, staff, shops, maxq, maxr; static long sumq, sumdelay, sumhappy, summoney, sumstay; static int inpark, danger;
    static int32_t counted = -1;
    static int pr_lo, pr_hi, pr_lo_m, pr_hi_m, pr_pass = -1;   /* 0x5CBDB : calculés par la règle 29, relus par la 30 */
    if (counted != W->clock) { counted = W->clock;
    artists = staff = shops = maxq = maxr = inpark = danger = 0; sumq = sumdelay = sumhappy = summoney = sumstay = 0;
    for (int i = 1; i < MAX_OBJ; i++) {
        const Obj *o = &W->o[i];
        if (o->cls == CL_STAFF) { staff++; artists += s->r->staff[o->type].cat == 0; }
        else if (o->cls == CL_SHOP) shops++;
        else if (o->cls == CL_RIDE) {
            if (o->waiting > maxq) { maxq = o->waiting; maxr = i; }
            sumq += o->waiting; sumdelay += o->delay;
            if (o->nrides > 0x40) danger = i;                /* 0x68E34 : +0x3A > 64 → fiche +0xA5 */
        } else if (o->cls == CL_PEEP && o->in_park) { inpark++; sumhappy += o->happy; summoney += o->money; sumstay += o->stay; }
    }
    }
    int pct = P->price_pct, open = P->open && P->nrides;
    W->adv_a[0] = W->adv_a[1] = 0; W->adv_name = 0;
    switch (id) {
    case 3:                                            /* attraction dangereuse (fiche +0xA5) */
        if (danger) { W->adv_name = (int16_t)s->r->ride[W->o[danger].model].lang; return 1; }
        return 0;
    case 13:                                           /* commande de stock bientôt livrée */
        for (n = 0; n < NSTOCK; n++)
            if (P->stock[n].delay && P->stock[n].delay - P->stock[n].elapsed < 200) { W->adv_name = s->r->stock_lang[n]; W->adv_a[0] = P->stock[n].ordered; return 1; }
        return 0;
    case 23: {                                         /* tel quel : bonheur moyen + (horloge > 36000) == 0, etc. */
        int ah = P->present ? (int)(sumhappy / P->present) : 0;
        if (ah + (W->clock > 36000) != 0) return 0;
        return (uint32_t)((W->clock / 1000) * -12 + 0x1B0) < 0xFFFFFFCEu && P->nrides && sumdelay / P->nrides > 3 && P->present > 0x14;
    }
    case 29: case 30: {                                /* prix d'une boutique à monter / à baisser */
        if (!shops) return 0;
        if (id == 29) {
            int S = P->present ? (int)(summoney / P->present) : 0;   /* fiche +0xB6 : argent moyen des visiteurs */
            pr_lo = pr_hi = 0; pr_lo_m = pr_hi_m = -1; pr_pass = (int)W->clock;
            for (int m = 0; m < s->r->nshop; m++) {
                if (!W->s_count[m]) continue;
                const ShopModel *sm = &s->r->shop[m];
                int V = W->s_value[m], I;
                if (sm->cat == 8) I = (sm->appeal + W->s_chance[m] * 32 - 0xE3 + (V >> 3)) / 2;
                else I = V * ((((sm->qfood + sm->qdrink) * 8 + (S >> 4)) >> 1) + 100 + P->tolerance) / 100;
                int df = I - W->s_price[m];
                if (df < pr_lo && V < I) { pr_lo = df; pr_lo_m = m; }
                else if (pr_hi < df) { pr_hi = df; pr_hi_m = m; }
            }
            if (-pr_lo < pr_hi && pr_hi_m >= 0 && pr_hi > 4) { W->adv_name = (int16_t)s->r->shop[pr_hi_m].lang; W->adv_a[0] = pr_hi; return 1; }
            return 0;
        }
        if (pr_pass != (int)W->clock) return 0;            /* la règle 29 n'a pas été lue à ce passage */
        if (pr_lo < -pr_hi && pr_lo_m >= 0 && pr_lo < -4) { W->adv_name = (int16_t)s->r->shop[pr_lo_m].lang; W->adv_a[0] = -pr_lo; return 1; }
        return 0;
    }
    case 35: return inpark && P->present && sumstay / P->present > 0x1D4C;   /* fiche +0xBE : séjour moyen > 7500 */
    case 6:                                            /* stocks presque vides */
        for (n = 0; n < NSTOCK; n++)
            if (P->stock[n].qty && P->stock[n].qty < P->warehouse_cap / 10) { W->adv_name = s->r->stock_lang[n]; W->adv_a[0] = P->stock[n].qty; return 1; }
        return 0;
    case 7:  return W->stuck_count != 0;                  /* +0x634 */
    case 8:  return open && pct < 1 && pct > -0x66;
    case 9:  return open && pct < -99;
    case 10: return open && pct > 0 && pct < 0x1A;
    case 11: return open && pct > 0x19 && pct < 0x33;
    case 14: return P->entry_price == 0;
    case 15: return open && pct > 300;
    case 16: return open && pct > 200 && pct < 0x12D;
    case 17: return open && pct > 0x96 && pct < 0xC9;
    case 18: return open && pct > 0x7D && pct < 0x97;
    case 19: return P->dirt > 0x40;
    case 20: if (shops < P->nrides / 8) { W->adv_a[0] = P->nrides; W->adv_a[1] = P->nrides / 8; return 1; } return 0;
    case 21: return P->money < 5000 && W->clock / 12000 && P->loan < econ_loan_max(s);
    case 22: return P->money < 0 && W->clock > 12000 && P->loan > 100000 && P->loan < econ_loan_max(s) && staff > 8;
    case 24: return P->present / 20 < W->lost_count;     /* +0x632 */
    case 32: return P->present / 20 < W->leave_count && P->open;   /* +0x630 */
    case 25:                                            /* attraction plus excitante à acheter */
        if (P->present <= 20) return 0;
        for (int m = 0, best = 0; m < s->r->nride; m++)
            if (W->r_avail[m] && !W->r_count[m] && W->r_cost[m] < P->money - P->loan / 8 && W->r_excite[m] > best) { best = W->r_excite[m]; W->adv_name = (int16_t)s->r->ride[m].lang; }
        return W->adv_name != 0;
    case 26: return open && pct > 0x4B && pct < 0x65;
    case 27: return open && pct > 100 && pct < 0x7E;
    case 28: return open && pct > 0x32 && pct < 0x4C;
    case 31: return artists < P->present / 128;
    case 2:                                            /* 0x5CE80 : un concurrent a acheté des actions du joueur il y a < 1000 tops
                                                          (B+0x638) : son nom (B+0x637) et sa part (B+0x63C) */
        if (W->riv.buyer > 0 && W->riv.last_buy && W->clock - W->riv.last_buy < 1000) {
            W->adv_name = (int16_t)(-W->riv.buyer - 1); W->adv_a[0] = W->riv.buyer_pct; return 1;
        }
        return 0;
    case 12: {                                         /* 0x5E0FD : aide de la souris 0xD661E (texte LANG groupe 4), remise à 0 */
        int h = s->adv_help, t = h, sel = W->sel_obj;
        if (!h) return 0;
        s->adv_help = 0;
        const Obj *o = sel > 0 && sel < MAX_OBJ ? &W->o[sel] : NULL;   /* 0xD6678 : objet de la fiche ; le texte dépend de sa classe */
        int cl = o ? o->cls : 0;
        if (h == 0x11 || h == 0x12 || h == 0x1B) { if (cl != CL_RIDE) return 0; }                  /* places, durée, vitesse */
        else if (h == 0x13) {                                                                      /* « %s : détails / zoom » */
            if (cl == CL_PEEP) { t = 0x14; W->adv_name = (int16_t)(90 + (o->type & 7)); }
            else if (cl == CL_RIDE) W->adv_name = (int16_t)s->r->ride[o->model].lang;
            else if (cl == CL_STAFF) { t = 0x16; W->adv_name = (int16_t)s->r->staff[o->type].lang; }
            else if (cl == CL_SHOP) { t = 0x15; W->adv_name = (int16_t)s->r->shop[o->model].lang; }
            else return 0;
        } else if (h == 0x17 || h == 0x18) {                                                       /* sécurité / mécanicien */
            if (cl == CL_STAFF) { if (s->r->staff[o->type].init != 8) return 0; t = 0x18; }
            else if (cl == CL_RIDE) t = 0x17; else return 0;
        } else if (h == 0x19 || h == 0x1A) {                                                       /* ouvrir / fermer, déplacer l'employé */
            if (cl == CL_STAFF) { t = 0x1A; W->adv_name = (int16_t)s->r->staff[o->type].lang; }
            else if (cl == CL_RIDE) t = 0x19; else return 0;
        }
        W->adv_a[0] = P->money; W->adv_a[1] = t;
        return 1;
    }
    case 34:                                           /* file moyenne ≥ 26 (+0x62E / attractions) → la plus longue.
                                                          Bug d'origine corrigé : MAIN.EXE prend le plus grand +0x28 des
                                                          attractions, un n° d'animation (96 pour toutes) → toujours la
                                                          première ; ici la plus longue file (+0x2A) */
        if (P->nrides && sumq / P->nrides >= 0x1A && maxr) { W->adv_name = (int16_t)s->r->ride[W->o[maxr].model].lang; return 1; }
        return 0;
    default: return 0;
    }
}

void advisor_tick(Sim *s)
{
    const Rules *R = s->r;
    long now = W->clock;
    int k = -1;
    if (W->adv_cur > 0 && W->adv_cur <= R->nadv) {
        int c = W->adv_cur - 1;
        if (now - W->adv_last[c] < 200) { if (adv_check(s, R->adv_rule[c])) k = c; }
        else if (R->adv_hold[c] <= now - W->adv_last[c]) W->adv_cur = 0;
    }
    for (int i = 0; k < 0 && i < R->nadv; i++) {
        if (i + 1 != W->adv_cur && W->adv_last[i] && W->adv_last[i] < now
            && (long)R->adv_wait[i] * W->adv_cnt[i] * 1024 / (now - W->adv_last[i]) > 20) continue;   /* encore trop tôt */
        if (adv_check(s, R->adv_rule[i])) k = i;
    }
    if (k < 0) return;
    if (k + 1 != W->adv_cur) {
        W->adv_cur = (int16_t)(k + 1);
        if (W->adv_cnt[k] < 255) W->adv_cnt[k]++;
        W->adv_last[k] = (int32_t)now;
        W->adv_id = R->adv_rule[k]; W->adv_new = 1;
    }
}

/* Agrandissement de l'entrepôt (écran des stocks 0x79A04) : si niveau < niveau maximal atteint par la recherche
   (P+0x4E) : niveau P+0x4D + 1, capacité P+0x4B = 0xB7930[niveau], payé 0xB78E0[niveau] (catégorie 0x14) */
int econ_grow_warehouse(Sim *s)
{
    if (P->warehouse_level >= P->warehouse_max || P->warehouse_level >= 19) return 0;
    int n = P->warehouse_level + 1;
    if (P->money < s->r->ware_price[n]) return -1;
    P->warehouse_level = (int16_t)n;
    P->warehouse_cap = s->r->ware_cap[n];
    ledger(s, 0x14, -s->r->ware_price[n]);
    return 1;
}
