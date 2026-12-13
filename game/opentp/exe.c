#include "exe.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

static int get_at(FILE *f, uint32_t at, void *to, uint32_t n) { return fseek(f, (long)at, SEEK_SET) || fread(to, 1, n, f) != n; }

/* NEXT, the object that holds addr, from addr lo to hi (0, 0: all of it), read page by page */
int exe_load_part(ExeObject *o, const char *path, uint32_t addr, uint32_t lo, uint32_t hi)
{
    memset(o, 0, sizeof *o);
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    uint8_t h[0x90], ob[24], pm[4];
    int ret = -1;
    if (get_at(f, 0, h, 0x40)) goto done;
    uint32_t le = rd32(h + 0x3c);
    if (get_at(f, le, h, 0x88) || h[0] != 'L' || h[1] != 'E') goto done;
    uint32_t npages = rd32(h + 0x14), pagesz = rd32(h + 0x28), lastpg = rd32(h + 0x2c);
    uint32_t objtab = le + rd32(h + 0x40), nobj = rd32(h + 0x44), pagemap = le + rd32(h + 0x48), datapg = rd32(h + 0x80);
    for (uint32_t i = 0; i < nobj; i++) {
        if (get_at(f, objtab + i * 24, ob, 24)) goto done;
        uint32_t vsize = rd32(ob), base = rd32(ob + 4), pti = rd32(ob + 12), npe = rd32(ob + 16);
        if (addr < base || addr >= base + vsize) continue;
        if (!hi || hi > base + vsize) hi = base + vsize;
        if (lo < base) lo = base;
        lo = base + (lo - base) / pagesz * pagesz;
        o->base = lo; o->size = hi - lo;
        o->data = calloc(1, o->size + pagesz);
        if (!o->data) goto done;
        for (uint32_t k = (lo - base) / pagesz; k < npe && base + k * pagesz < hi; k++) {
            uint32_t lp = pti + k, num, sz = lp == npages ? lastpg : pagesz;
            if (get_at(f, pagemap + (lp - 1) * 4, pm, 4)) goto done;
            num = (uint32_t)pm[0] << 16 | (uint32_t)pm[1] << 8 | pm[2];
            if (num) (void)get_at(f, datapg + (num - 1) * pagesz, o->data + (base + k * pagesz - lo), sz);
        }
        ret = 0;
        break;
    }
done:
    fclose(f);
    return ret;
}
int exe_load_object(ExeObject *o, const char *path, uint32_t addr) { return exe_load_part(o, path, addr, 0, 0); }

void exe_free(ExeObject *o) { free(o->data); memset(o, 0, sizeof *o); }

uint8_t exe_u8(const ExeObject *o, uint32_t a)
{
    return (o->data && a >= o->base && a < o->base + o->size) ? o->data[a - o->base] : 0;
}
uint16_t exe_u16(const ExeObject *o, uint32_t a) { return (uint16_t)(exe_u8(o, a) | exe_u8(o, a+1) << 8); }
uint32_t exe_u32(const ExeObject *o, uint32_t a) { return (uint32_t)exe_u16(o, a) | (uint32_t)exe_u16(o, a+2) << 16; }
