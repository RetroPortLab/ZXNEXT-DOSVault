/* NEXTDOSVAULT: between OpenDUNE and what the port adds
   GPL-2.0 or later */
#ifndef NEXT_DUNE_H
#define NEXT_DUNE_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#include "ngame.h"
#include "../port/port.h"

/* next_main.c */
void next_paths(char *data, char *saves, int n);        /* the folder of the game's files, and the one of what it keeps */
const char *next_option(const char *key);               /* (for tests: what opendune.ini would say) */

void next_perf(void);                                   /* (for tests: perf=1 logs how long the game's turns take) */

/* next_sound.c */
int  next_music_start(int have_gm, int have_adlib);     /* 0: none, 1: the AdLib, 2: General MIDI */
extern int next_music;
void next_gm_file(const uint8_t *file, uint32_t size);  /* the instruments of a file's songs and sounds are read */
void next_dsp_irq(void);

/* next_adlib.cpp: the .ADL files (these may be called while the timer runs) */
void next_adl_init(void);
void next_adl_data(uint8_t *file, uint32_t size);       /* what plays stops; 0: the file goes away */
void next_adl_play(int sound, int volume);
void next_adl_stop_music(void);
int  next_adl_music_plays(void);
void next_adl_irq(void);                                /* 72 times a second */

#ifdef __cplusplus
}
#endif

/* the sequencer runs in the timer's interrupt: what the game asks of it waits for that */
#ifdef NEXT_MPU_LOCKED
#define NEXT_LOCKED(x) do { uint32_t lock_ = irq_off(); x; irq_back(lock_); } while (0)
#define MPU_Play(i)            NEXT_LOCKED(MPU_Play(i))
#define MPU_Stop(i)            NEXT_LOCKED(MPU_Stop(i))
#define MPU_ClearData(i)       NEXT_LOCKED(MPU_ClearData(i))
#define MPU_SetVolume(i, v, t) NEXT_LOCKED(MPU_SetVolume(i, v, t))
#define MPU_SetData(f, i, d)   ({ uint32_t lock_ = irq_off(); uint16 r_ = MPU_SetData(f, i, d); irq_back(lock_); r_; })
#endif
#endif
