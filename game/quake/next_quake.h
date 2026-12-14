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
#define floor(x)    floorf(x)
#define ceil(x)     ceilf(x)
#define sin(x)      sinf(x)
#define cos(x)      cosf(x)
#define atan(x)     atanf(x)
#define atan2(y, x) atan2f(y, x)
#define fabs(x)     fabsf(x)
#define pow(x, y)   powf(x, y)
#define tan(x)      tanf(x)

// the hunk: where Quake keeps a level (next_quake.c)
extern unsigned next_hunk_bytes;
#endif
#endif
