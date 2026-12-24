/* NEXTDOSVAULT: what the engine and the Next's side of System Shock share.
   GPL-3.0 or later */
#ifndef NEXT_SS_H
#define NEXT_SS_H
#include <stdint.h>
#include <stdio.h>
#include <SDL.h>
#ifdef __cplusplus
extern "C" {
#endif

/* next_files.c: a place in a file of fopen's (which goes to next_fopen) into
   memory, past the FILE's buffer; its position stays.  The bytes read */
uint32_t next_read_at(FILE *f, uint32_t at, void *to, uint32_t n);
FILE *next_fopen(const char *path, const char *mode);
int next_access(const char *path, int mode);
void next_files_start(const char *data, const char *saves);

/* next_sound.c */
int next_stream_room(SDL_AudioStream *s);       /* bytes it still takes */
void next_sound_start(void);
void next_sound_poll(void);                     /* sounds that ended are let go of */
void next_music_irq(void);                      /* next_music.c: 140 times a second */
void next_music_start(void);
extern volatile uint32_t next_snd_us;           /* the interrupts' time (the speed line) */

/* next_sdl.c */
void next_input_start(void);
extern int next_perf;                           /* EXTEND+9: the speed line */

void next_trap_start(void);                     /* next_align.c */
void next_misaligned_log(void);
extern uint32_t next_misaligned_n;
#ifdef __cplusplus
}
#endif
#endif
