// "Build Engine & Tools" Copyright (c) 1993-1997 Ken Silverman
// Ken Silverman's official web site: "http://www.advsys.net/ken"
// See the included license file "BUILDLIC.TXT" for license info.
// This file has been modified from Ken Silverman's original release
// converted from asm to c by Jonof

#include <stdio.h>
#include "platform.h"
#include "fixedPoint_math.h"


// NEXTDOSVAULT: hi:lo / d, the low 32 bits of it
int32_t next_div(int32_t hi, uint32_t lo, int32_t d)
{
	uint32_t h = hi, l = lo, b = d, bh, bl, q1, q0, r, t;
	int s;
	if (hi < 0) { l = -l; h = ~h + (l == 0); }
	if (d < 0) b = -b;
	if (h == 0 && b) { q0 = l / b; return (hi ^ d) < 0 ? -q0 : q0; }
	if (h >= b) return (int32_t) ((int64_t) ((uint64_t) (uint32_t) hi << 32 | lo) / d);
	s = __builtin_clz(b);
	if (s) { b <<= s; h = h << s | l >> (32 - s); l <<= s; }
	bh = b >> 16; bl = b & 0xFFFF;
	q1 = h / bh; r = h - q1 * bh;
	t = q1 * bl; r = r << 16 | l >> 16;
	if (r < t) { q1--; r += b; if (r >= b && r < t) { q1--; r += b; } }
	r -= t;
	q0 = r / bh; h = r - q0 * bh;
	t = q0 * bl; h = h << 16 | (l & 0xFFFF);
	if (h < t) { q0--; h += b; if (h >= b && h < t) q0--; }
	q0 += q1 << 16;
	return (hi ^ d) < 0 ? -q0 : q0;
}

void clearbuf(void *d, int32_t c, int32_t a)
{
	int32_t *p = (int32_t*)d;
	while ((c--) > 0) *(p++) = a;
}

void clearbufbyte(void *D, int32_t c, int32_t a)
{ // Cringe City
	uint8_t  *p = (uint8_t *)D;
	int32_t m[4] = { 0xffl,0xff00l,0xff0000l,0xff000000l };
	int32_t n[4] = { 0,8,16,24 };
	int32_t z=0;
	while ((c--) > 0) {
		*(p++) = (uint8_t )((a & m[z])>>n[z]);
		z=(z+1)&3;
	}
}

void copybuf(void *s, void *d, int32_t c)
{
	int32_t *p = (int32_t*)s, *q = (int32_t*)d;
	while ((c--) > 0) *(q++) = *(p++);
}

void copybufbyte(void *S, void *D, int32_t c)
{
	uint8_t  *p = (uint8_t *)S, *q = (uint8_t *)D;
	while((c--) > 0) *(q++) = *(p++);
}

void copybufreverse(void *S, void *D, int32_t c)
{
	uint8_t  *p = (uint8_t *)S, *q = (uint8_t *)D;
	while((c--) > 0) *(q++) = *(p--);
}

void qinterpolatedown16(int32_t* bufptr, int32_t num, int32_t val, int32_t add)
{ // gee, I wonder who could have provided this...
    int32_t i, *lptr = bufptr;
    for(i=0;i<num;i++) { lptr[i] = (val>>16); val += add; }
}

void qinterpolatedown16short(int32_t* bufptr, int32_t num, int32_t val, int32_t add)
{ // ...maybe the same person who provided this too?
    int32_t i; short *sptr = (short *)bufptr;
    for(i=0;i<num;i++) { sptr[i] = (short)(val>>16); val += add; }
}

