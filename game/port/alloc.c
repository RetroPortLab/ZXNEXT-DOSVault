// NEXTDOSVAULT: malloc from the game's own zone, so that all the free memory is
// one pool
// GPL-2.0 or later
#include <string.h>
#include <reent.h>
#include "doomtype.h"
#include "z_zone.h"

int Z_BlockBytes(void *p);          // z_zone.c

void *malloc(size_t n) { return Z_Malloc(n ? n : 1, PU_STATIC, 0); }
void free(void *p) { if (p) Z_Free(p); }
void *calloc(size_t a, size_t b) { void *p = malloc(a * b); memset(p, 0, a * b); return p; }
void *realloc(void *p, size_t n)
{
    void *q;
    size_t had;
    if (!p) return malloc(n);
    had = Z_BlockBytes(p);
    if (n <= had && had - n < 256) return p;
    q = malloc(n);
    memcpy(q, p, had < n ? had : n);
    free(p);
    return q;
}
void *_malloc_r(struct _reent *r, size_t n) { return malloc(n); }
void  _free_r(struct _reent *r, void *p) { free(p); }
void *_calloc_r(struct _reent *r, size_t a, size_t b) { return calloc(a, b); }
void *_realloc_r(struct _reent *r, void *p, size_t n) { return realloc(p, n); }
