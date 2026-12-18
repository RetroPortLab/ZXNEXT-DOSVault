// NEXTDOSVAULT: between the parts of the Fade to Black port (next_*.cpp, next_music.c)
// GPL-2.0 or later
#ifndef NEXT_F2B_H
#define NEXT_F2B_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#include "ngame.h"
#include "../port/port.h"      // irq_off, irq_back, port_irq_start, mixer_irq, opl_tick

// next_music.c
void f2b_music_start(void);                     // before the game takes the memory
void f2b_music_play(uint8_t *midi, int n);      // a MIDI file made with malloc: kept, then freed
void f2b_music_stop(void);
void f2b_music_volume(int v);                   // 0-255
// next_main.cpp: a level's data (Resource::loadLevelData), in the Pi's memory when it's there
void *f2b_level_alloc(uint32_t n);
void f2b_level_free(void *p);                   // (the Pi's memory is only taken back level by level)
void f2b_level_reset(void);
// next_xmi.cpp
void f2b_xmi_poll(void);                        // a song the game asked for starts here, outside the mixer's lock
#ifdef __cplusplus
}
#endif

#endif
