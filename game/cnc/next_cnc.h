// NEXTDOSVAULT: Command & Conquer: what the Next's files (next_*.cpp) share.
// GPL-3.0 or later
#ifndef NEXT_CNC_H
#define NEXT_CNC_H
extern "C" {
#include "ngame.h"
}
#include <stddef.h>

// interrupts off for a moment, and back as they were
static inline uint32_t next_irq_off(void) { uint32_t s; __asm__ volatile("csrrci %0, mstatus, 8" : "=r"(s)); return s & 8; }
static inline void next_irq_back(uint32_t s) { __asm__ volatile("csrs mstatus, %0" :: "r"(s)); }

void next_logf(const char *format, ...);

// next_main.cpp
extern char next_dir[64], next_saves[96];      // the game's folder on the card, its saved games' (no / at the end)
// memory in the Pi Zero (the core's pager), for what is written once and then read
void *next_paged_alloc(size_t n);
void next_paged_free(void *p);
void *next_malloc(size_t n);                    // SRAM, or there if it is large and the SRAM short
void next_free(void *p);
static inline bool next_is_paged(const void *p) { return (uint32_t) p >= 0x01000000u && (uint32_t) p < 0x05000000u; }

// next_video.cpp
void next_pointer_move(int dx, int dy);         // (from the interrupt)
void next_pointer_draw(void);
extern volatile int next_mx, next_my;

// next_input.cpp
void next_input_poll(void);                     // (from the interrupt, 60 times a second)

// next_net.cpp
void next_net_poll(void);                       // (from the interrupt, 240 times a second)

// next_sound.cpp
void next_interrupts_start(void);
extern volatile uint32_t next_snd_us;

// next_test.cpp
extern int next_perf;                           // the speed line: 1 shown, 2 in the log
extern char next_perf_line[80];
extern uint32_t next_slept_us, next_draw_us;
void next_perf_draw(void);
void next_game_frame(void);
void next_sync_log(uint32_t crc);
bool next_test_mission(void);
extern "C" void next_sleep_us(unsigned us);
#endif
