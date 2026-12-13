/* OpenTP - chargement des données originales de Theme Park (DOS, 1994) */
#ifndef OTP_ASSETS_H
#define OTP_ASSETS_H
#include <stdint.h>
#include <stddef.h>

/* Palette VGA : 256 couleurs, stockées sur 6 bits par composante dans les fichiers,
   converties ici en 8 bits. */
typedef struct { uint8_t rgb[768]; } Palette;

/* Une entrée de fichier .TAB : 6 octets = décalage u32 dans le .DAT, largeur u8, hauteur u8 */
typedef struct { uint32_t off; uint8_t w, h; } SpriteEntry;

typedef struct {
    SpriteEntry *e;
    int count;
    uint8_t *dat;
    size_t datlen;
} SpriteSet;

/* Image 8 bits indexée (framebuffer ou écran plein 320x200) */
typedef struct { uint8_t *px; int w, h; } Surface8;

uint8_t *otp_load_file(const char *dir, const char *name, size_t *len);

int  pal_load(Palette *p, const char *dir, const char *name);
int  pal_nearest(const Palette *p, int r, int g, int b);

int  spr_load(SpriteSet *s, const char *dir, const char *tab, const char *dat);
void spr_free(SpriteSet *s);
/* Dessine le sprite idx avec son coin haut-gauche en (x,y), avec découpage. */
void spr_draw(Surface8 *dst, const SpriteSet *s, int idx, int x, int y);
void spr_draw_ex(Surface8 *dst, const SpriteSet *s, int idx, int x, int y, int flip);
/* 0x5ED21 avec 0xBECBC & 0x40 : chaque point opaque du sprite dans une seule couleur */
void spr_draw_color(Surface8 *dst, const SpriteSet *s, int idx, int x, int y, uint8_t color);

void spr_draw_scaled(Surface8 *dst, const SpriteSet *s, int idx, int x0, int y0, int dw, int dh, int flip);

/* Animations (MSTA / MFRA / MELE) :
     MSTA : u16 par animation = index de sa première frame
     MFRA : 8 octets par frame = u16 premier élément, u8 l, u8 h, u16 drapeaux, u16 frame suivante
     MELE : 10 octets par élément = u16 décalage dans le .TAB (index*6), i16 x, i16 y,
            u16 drapeaux (bit 0 = miroir horizontal), u16 élément suivant (0 = fin) */
typedef struct { uint16_t elem; uint8_t w, h; uint16_t flags, next; } AnimFrame;
typedef struct { uint16_t tab_off; int16_t x, y; uint16_t flags, next; } AnimElem;
typedef struct {
    uint16_t *start; int nstart;
    AnimFrame *fra;  int nfra;
    AnimElem *ele;   int nele;
} AnimSet;
int  anim_load(AnimSet *a, const char *dir, const char *sta, const char *fra, const char *ele);
void anim_free(AnimSet *a);
int  anim_first(const AnimSet *a, int anim);
int  anim_next(const AnimSet *a, int frame);
void anim_draw_scaled(Surface8 *dst, const SpriteSet *s, const AnimSet *a, int frame, int x, int y, int w, int h);
void anim_draw(Surface8 *dst, const SpriteSet *s, const AnimSet *a, int frame, int x, int y);
extern int anim_tiny_dx, anim_tiny_dy;
void anim_draw_scaled1(Surface8 *dst, const SpriteSet *s, const AnimSet *a, int frame, int x, int y, int w, int h);   /* « rendre tout petit » (Maj + T) : diviseurs 0xD6640 / 0xD6642, 0 = normal */
void surf_fill(Surface8 *s, uint8_t c);
void surf_pset(Surface8 *s, int x, int y, uint8_t c);
int  raw_load(Surface8 *s, const char *dir, const char *name);

#endif
