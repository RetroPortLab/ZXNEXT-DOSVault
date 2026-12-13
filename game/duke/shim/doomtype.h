// NEXTDOSVAULT: what port/i_gmmusic.c, opl_next.c and midi_stream.c need of
// Chocolate Doom's headers
#ifndef SHIM_DOOMTYPE_H
#define SHIM_DOOMTYPE_H
#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>
typedef int boolean;
typedef uint8_t byte;
#define arrlen(array) (sizeof(array) / sizeof(*array))
#endif