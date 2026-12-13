/* NEXTDOSVAULT: Theme Park on the Next
   GPL-3.0 */
#ifndef NEXT_TP_H
#define NEXT_TP_H
#include "ngame.h"
#include "game.h"
extern int LF_skip;                      /* a step of the game's time without a picture */
void tp_music_irq(void);                 /* the timer's */
void tp_mixer_irq(void);                 /* the sampled sound wants more */
void tp_irq_start(void);
#endif