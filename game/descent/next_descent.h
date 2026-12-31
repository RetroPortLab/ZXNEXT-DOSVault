// NEXTDOSVAULT: Descent and Descent 2: what the Next's files (next_*.cpp) share.
// GPL-3.0 or later, with leave to be linked with the engine
#ifndef NEXT_DESCENT_H
#define NEXT_DESCENT_H
extern "C" {
#include "ngame.h"
}
#include <stddef.h>
#include <stdint.h>

// interrupts off for a moment, and back as they were
static inline uint32_t next_irq_off(void) { uint32_t s; __asm__ volatile("csrrci %0, mstatus, 8" : "=r"(s) :: "memory"); return s & 8; }
static inline void next_irq_back(uint32_t s) { __asm__ volatile("csrs mstatus, %0" :: "r"(s) : "memory"); }

void next_logf(const char *format, ...);

// next_main.cpp
extern char next_dir[64], next_saves[96];      // the game's folder on the card, its saved games' (no / at the end)
void *next_pi_alloc(size_t n);                  // memory in the Pi Zero (the core's pager), for good
void *next_sram_alloc(size_t n);                // never there: what the drawing unit reads or draws
void *next_film_alloc(size_t n);                 // on the Next while there is room, else the Pi
void next_film_free(void *p);
static inline bool next_in_pi(const void *p) { return (uint32_t) p >= 0x01000000u && (uint32_t) p < 0x05000000u; }

// next_files.cpp
void next_files_start(const char *chosen);      // chosen: the add-on mission from the menu, or 0
bool next_chosen(const char *mission);           // is it that one


// next_input.cpp
void next_input_poll(void);                     // (from the interrupt)

// next_sound.cpp
void next_interrupts_start(void);
extern volatile uint32_t next_snd_us;

// next_music.cpp
void next_music_irq(void);                      // (140 times a second)
int next_music_device(void);                    // _MIDI_GEN, or _MIDI_FM: the AdLib
int next_music_banks(const char *melodic, const char *drum);    // the AdLib's instruments for the next song

// next_video.cpp
extern int next_perf;                           // the speed line: 1 shown, 2 in the log
extern uint32_t next_draw_us;
extern uint8_t next_screen[320 * 400];          // the engine's video memory

struct _grs_canvas *next_canvas(int w, int h);  // the only one: its picture is not to be freed

// next_input.cpp: in a menu the pad's Fire chooses
extern int next_menus;
struct next_menu_open { next_menu_open() { next_menus++; } ~next_menu_open() { next_menus--; } };

// next_models.cpp
struct polymodel;
void next_model(struct polymodel *pm);

// next_draw.cpp
extern bool next_drawing;
extern int next_no_unit;
void next_draw_wait_now(void);
static inline void next_draw_wait(void) { if (next_drawing) next_draw_wait_now(); }     // before the processor draws or reads there
void next_draw_finish(void);
void next_draw_tables(void);                    // the fade table is another
void next_pictures_start(void);
void next_pictures_forget(void);                // the pictures' memory is used anew
void next_picture_changed(const uint8_t *of);
void next_pictures_frame(void);
struct _grs_bitmap; struct g3s_point;
bool next_tmap(struct _grs_bitmap *b, int n, struct g3s_point **p, int lit);
bool next_flat(int n, const int *xy, int colour);
bool next_scaled(struct _grs_bitmap *b, int x0, int y0, int x1, int y1, int turn);

// next_test.cpp
extern int next_test_on;                        // straight into the game
bool next_test_start(void);
void next_frame(void);                          // (a picture was shown)
#endif
