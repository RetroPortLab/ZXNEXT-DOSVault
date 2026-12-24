// The Thing class tables (0x943da in carpet.exe): Table A = update handlers by
// state, Table B = constructors by type.  The Magic Carpet port's build makes
// this from carpet.exe; here next_exe.cpp fills it in from the player's own.
#pragma once
#include <cstdint>

struct DispatchRec {
    int16_t     index;    // must equal the requested state / type
    uint32_t    handler;  // original code address (0 = none)
    uint32_t    enabled;
    const char *name;     // (empty)
};
struct DispatchClass { const DispatchRec *a; int a_count; const DispatchRec *b; int b_count; };

constexpr int MC_NUM_CLASSES = 14;
constexpr int MC_MAX_TABLE_A = 144;     // (more records than this: next_exe.cpp stops)
constexpr int MC_MAX_TABLE_B = 80;
extern DispatchClass g_dispatch_classes[MC_NUM_CLASSES];
