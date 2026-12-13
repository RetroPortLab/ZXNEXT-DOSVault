/* Textes du jeu (LANGn-0.DAT) : en-tête de 27 u16, puis chaînes terminées par 0 (code page 850).
   Convertis en UTF-8 au chargement. LANG4 = français. */
#ifndef OTP_LANG_H
#define OTP_LANG_H
typedef struct { char **s; int n; int ngroup; int gstart[64]; void *block; } Lang;  /* gstart : 1re chaîne de chaque groupe */
int  lang_load(Lang *l, const char *path);
void lang_free(Lang *l);
/* Chaîne i, espaces de fin retirés, "" si absente */
const char *lang_get(const Lang *l, int i);
/* Chaîne k du groupe g (tables de pointeurs 0xD7B88… remplies par 0x2E20C) */
const char *lang_group(const Lang *l, int g, int k);
#endif
