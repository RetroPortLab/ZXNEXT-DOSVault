// NEXTDOSVAULT: between the parts of the Tomb Raider port (next_*.cpp)
// GPL-2.0 or later
#ifndef NEXT_TR_H
#define NEXT_TR_H
#include <stdint.h>
#include <stddef.h>
extern "C" {
#include "ngame.h"
#include "../port/port.h"      // irq_off, irq_back
}

// next_heap.cpp: new and delete, from the SRAM and then the Pi's memory
void tr_paged_reset(void *base, uint32_t bytes);
bool tr_paged(const void *p);
void *tr_alloc(size_t n);
void tr_free(void *p);
uint32_t tr_paged_used(void);
uint32_t tr_paged_most(void);
uint32_t tr_sram_used(void);
void tr_tiles_reserve(uint32_t n);    // the texture pages' own SRAM block (0.57)
void *tr_tiles_alloc(size_t n);
void tr_tiles_free(void *p);

#endif
