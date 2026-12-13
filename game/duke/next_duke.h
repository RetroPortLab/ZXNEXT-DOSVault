// NEXTDOSVAULT: between the parts of the Duke Nukem 3D port
// GPL-2.0 or later
#ifndef NEXT_DUKE_H
#define NEXT_DUKE_H
#include <stdint.h>
#include "ngame.h"

#include "../port/port.h"      // irq_off, irq_back, port_irq_start, mixer_irq, opl_tick

int  duke_main(int argc, char **argv);          // game.c
void next_settings(void);                       // next_keys.c: what the core's menu says
void next_first_settings(void);
void next_key(int code, int down, void (*send)(int code, int down));
void next_music_start(void);                    // next_music.c, before the game takes the memory
void next_fx_done(void);                        // next_fx.c: tells the game which sounds ended
extern const char *next_data;                   // the GRP's path
#endif