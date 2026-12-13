#ifndef OTP_MOVIE_H
#define OTP_MOVIE_H
#include <stdint.h>
#include <stdio.h>

/* Films FLC du jeu (0x60C44) : DATA/RIDEANI.nnn (présentation d'une attraction) et DATA/WINGAME.DAT (partie gagnée).
   Morceau d'en-tête 0xAF12 (nombre d'images, largeur, hauteur), puis des images 0xF1FA lues À LA SUITE (la taille
   de l'image est ignorée, 0x60E30) : nombre de morceaux, 8 octets, puis des morceaux 4 (palette 6 bits, 0x60F92),
   7 (delta par mots, 0x61033), 0x0C (delta par octets, 0x6110A), 0x0F (RLE, 0x611B1), 0x10 (copie, 0x60F56). */
typedef struct Movie {
    FILE *f; uint8_t *data; uint32_t cap; long at, len, pos, start;
    int nframes, frame;               /* frame : n° de la dernière image décodée (0x BA7D0), 1 pour la première */
    uint8_t px[320 * 200];
    uint8_t pal[768];                 /* 6 bits par composante */
} Movie;

int  movie_open(Movie *m, const char *datadir, const char *name);   /* 0 si le fichier est lisible */
int  movie_next(Movie *m);            /* image suivante ; 0 à la fin (nframes images jouées) */
void movie_rewind(Movie *m);
void movie_close(Movie *m);
#endif
