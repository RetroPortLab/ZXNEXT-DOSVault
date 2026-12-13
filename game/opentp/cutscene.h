#ifndef OTP_CUTSCENE_H
#define OTP_CUTSCENE_H
#include <stdint.h>

/* Animations plein écran de fin de partie (0x5C7D1) : faillite (BUSTED / BUSPAL, musique 0x16) et
   rachat d'un parc concurrent (TAKOVER / TAKPAL, musique 0x14).
   .DAT = "MINA", taille du .ANM (4), 0, nom du .anm, puis l'image de départ 320 × 200 (0x5BD48) ;
   .ANM = nb d'images, largeur, hauteur (3 mots), puis des trames FLC (0xF1FA) décodées en place (0x81EC9). */
typedef struct {
    uint8_t *dat, *anm;
    long anm_len;
    uint8_t *px;          /* 320 × 200, dans dat */
    uint8_t pal[768];     /* 6 bits par composante */
    int nframes, cur, w, h;
    long pos;
} Cutscene;

int  cutscene_load(Cutscene *c, const char *datadir, const char *dat, const char *pal, const char *anm);
int  cutscene_next(Cutscene *c);          /* décode l'image suivante ; 0 quand toutes ont été jouées */
void cutscene_free(Cutscene *c);

#endif
