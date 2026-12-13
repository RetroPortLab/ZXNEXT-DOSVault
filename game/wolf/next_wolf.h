// NEXTDOSVAULT: between the parts of the Wolfenstein 3D port
// GPL-2.0 or later
#ifndef NEXT_WOLF_H
#define NEXT_WOLF_H
#include <stdint.h>
extern "C" {
#include "ngame.h"
}

// the game CPU's interrupts (the music and the mixer run in them)
static inline uint32_t irq_off(void) { uint32_t s; __asm__ volatile("csrrci %0, mstatus, 8" : "=r"(s) :: "memory"); return s & 8; }
static inline void irq_back(uint32_t s) { __asm__ volatile("csrs mstatus, %0" :: "r"(s) : "memory"); }

void next_settings(void);       // next_wolf.cpp: what the core's menu says, when it has changed
void next_first_settings(void);
extern bool next_redraw;        // the play screen has a new size
void next_save_config(bool write);      // wl_main.cpp: the game's settings file, if they changed
int  wolf_main(int argc, char **argv);

#endif
