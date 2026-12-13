/* Lecture des tables de règles directement dans MAIN.EXE (format LE de DOS/4GW).
   On ne recopie aucune donnée d'EA dans le code : tout est lu dans la copie du joueur. */
#ifndef OTP_EXE_H
#define OTP_EXE_H
#include <stdint.h>
#include <stddef.h>

typedef struct {
    uint8_t *data;     /* contenu de l'objet de données (sans relocations) */
    uint32_t base;     /* adresse de chargement */
    uint32_t size;
} ExeObject;

/* Charge l'objet LE qui contient l'adresse 'addr' (ex. 0xB179A). 0 = succès. */
int exe_load_object(ExeObject *o, const char *path, uint32_t addr);
int exe_load_part(ExeObject *o, const char *path, uint32_t addr, uint32_t lo, uint32_t hi);   /* NEXT */
void exe_free(ExeObject *o);
/* Accès bornés */
uint32_t exe_u32(const ExeObject *o, uint32_t addr);
uint16_t exe_u16(const ExeObject *o, uint32_t addr);
uint8_t  exe_u8(const ExeObject *o, uint32_t addr);

#endif
