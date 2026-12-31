// NEXTDOSVAULT: what adlib.cpp needs of the rest of ScummVM
// GPL-2.0 or later
#ifndef DUNE2_SHIM_H
#define DUNE2_SHIM_H
#include <stdint.h>
#include <string.h>
#include "next_dune.h"

typedef uint8_t byte;
typedef uint8_t uint8;
typedef int8_t int8;
typedef uint16_t uint16;
typedef int16_t int16;
typedef uint32_t uint32;
typedef int32_t int32;
typedef unsigned int uint;
#define ARRAYSIZE(a) ((int)(sizeof(a) / sizeof((a)[0])))
template<typename T> static inline T CLIP(T v, T lo, T hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline uint16 READ_LE_UINT16(const void *p) { const byte *b = (const byte *)p; return b[0] | b[1] << 8; }
static inline uint16 READ_BE_UINT16(const void *p) { const byte *b = (const byte *)p; return b[0] << 8 | b[1]; }
#define debugC(...) do { } while (0)
#define warning(...) do { } while (0)
#ifndef assert
#define assert(x) do { } while (0)
#endif

inline void *operator new(size_t, void *p) { return p; }

// (the timer's interrupt waits while the game calls: next_adlib.cpp)
namespace Common { struct Mutex { }; struct StackLock { StackLock(const Mutex &) { } }; }
namespace Audio { class Mixer; }
#endif
