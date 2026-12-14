// NEXTDOSVAULT: put in front of every Quake source (flags.txt's -include).
// The game CPU has a single-precision FPU and no double one: the maths
// library's double functions become the float ones, which are instructions or
// short calls, where the double ones would be done in software.
// GPL-2.0 or later
#ifndef NEXT_QUAKE_H
#define NEXT_QUAKE_H
#ifndef __ASSEMBLER__
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "ngame.h"
#define sqrt(x)     sqrtf(x)
// (0.30) floor and ceil by one conversion with its rounding mode, where the
// library's take some 40 clocks: past 2^23 a float is whole already
static inline float next_ceil(float x)
{
	int i;
	if (!(__builtin_fabsf(x) < 8388608.0f)) return x;
	__asm__ ("fcvt.w.s %0, %1, rup" : "=r"(i) : "f"(x));
	return (float)i;
}
static inline float next_floor(float x)
{
	int i;
	if (!(__builtin_fabsf(x) < 8388608.0f)) return x;
	__asm__ ("fcvt.w.s %0, %1, rdn" : "=r"(i) : "f"(x));
	return (float)i;
}
#define floor(x)    next_floor(x)
#define ceil(x)     next_ceil(x)
#define sin(x)      sinf(x)
#define cos(x)      cosf(x)
#define atan(x)     atanf(x)
#define atan2(y, x) atan2f(y, x)
#define fabs(x)     fabsf(x)
#define pow(x, y)   powf(x, y)
#define tan(x)      tanf(x)

// (0.31) SRAM for what a map writes every picture: NULL when full (next_quake.c)
void next_fast_reset(void);
void *next_fast_alloc(unsigned bytes);

// the hunk: where Quake keeps a level (next_quake.c)
extern unsigned next_hunk_bytes;
#endif
#endif
