#include "lang.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* NEXT, the accented letters of code page 850 as plain letters, 0x80 on */
static const char PLAIN[129] =
    "CueaaaaceeeiiiAA" "EaAooouuyOU$LSxf" "aiounNao?R!//!<>" "     AAAc    cY "
    "      aA       o" "dDEEEiIII    !I " "ObOOoOuPpUUUyY-'" "-+=3PS/,o.-132* ";

/* s is made plain in place, its spaces at the end go */
static char *to_plain(char *s)
{
    char *q = s;
    for (unsigned char *p = (unsigned char *)s; *p; p++) *q++ = *p < 0x80 ? (char)*p : PLAIN[*p - 0x80];
    while (q > s && q[-1] == ' ') q--;
    *q = 0;
    return s;
}

int lang_load(Lang *l, const char *path)
{
    memset(l, 0, sizeof *l);
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    unsigned char *d = malloc((size_t)n + 1);
    if (!d || fread(d, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(d); return -1; }
    fclose(f);
    d[n] = 0;
    /* 0x2E20C : u16 nombre de groupes, puis la taille de chaque groupe, puis les chaînes */
    int ng = d[0] | d[1] << 8;
    if (ng > 63) ng = 63;
    l->ngroup = ng;
    for (int g = 0, acc = 0; g < ng; g++) { l->gstart[g] = acc; acc += d[2 + 2 * g] | d[3 + 2 * g] << 8; }
    long p = (long)(ng + 1) * 2;
    int cap = 0;                     
    for (long k = p; k < n; k++) cap += !d[k];
    cap++;
    l->s = malloc(sizeof(char *) * cap);
    while (p < n && l->n < cap) {
        char *s = (char *)d + p;
        p += (long)strlen(s) + 1;
        l->s[l->n++] = to_plain(s);
    }
    l->block = d;
    return 0;
}

void lang_free(Lang *l)
{
    free(l->block);
    free(l->s);
    memset(l, 0, sizeof *l);
}

const char *lang_group(const Lang *l, int g, int k) { return (g >= 0 && g < l->ngroup) ? lang_get(l, l->gstart[g] + k) : ""; }
const char *lang_get(const Lang *l, int i) { return (i >= 0 && i < l->n) ? l->s[i] : ""; }
