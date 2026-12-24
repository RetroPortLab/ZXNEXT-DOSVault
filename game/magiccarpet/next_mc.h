// NEXTDOSVAULT: between the parts of the Magic Carpet program made for the Next
// GPL-3.0 or later
#ifndef NEXT_MC_H
#define NEXT_MC_H
#include <stdint.h>

// next_exe.cpp: the engine's tables out of the player's own carpet.exe.
// Returns 0, or what is wrong with the file.
const char *exe_tables_load(const char *path);

// next_sound.cpp
void snd_start(const char *game_dir);       // the backend in place, the interrupts on
void snd_poll(void);                        // the music's fades: often
extern volatile uint32_t g_snd_us;          // the time the interrupts took

// next_prof.cpp: the interrupts' look at where the program is
void prof_sample(void);
void prof_toggle(const char *saves);

// next_align.c, next_trap.S: words at odd addresses
#ifdef __cplusplus
extern "C" {
#endif
void mc_trap_start(void);
void mc_misaligned_log(void);
extern uint32_t mc_misaligned_n;
#ifdef __cplusplus
}
#endif

#endif
