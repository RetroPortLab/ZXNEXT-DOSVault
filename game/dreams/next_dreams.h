// NEXTDOSVAULT: Pinball Dreams' parts for the Next.
//   next_main.cpp    start, memory, files, interrupts, options and best scores
//   next_menu.cpp    the slides, the table's choice, the best scores and options
//   next_table.cpp   a table: what its program asks of DOS, the card and the sound driver
//   engine/          the tables' program, after pinball-dreams-native (MIT)
// The music player and the little of C++'s library are Pinball Fantasies' (../fantasies).
// GPL-3.0 or later
#ifndef NEXT_DREAMS_H
#define NEXT_DREAMS_H
extern "C" {
#include "ngame.h"
}
#include "next_std.h"
#include "engine/audio/MusicDriver.h"
using encore::MusicDriver;
using encore::Held;

// ---- memory: a table's is taken from where next_mark() was, and all given back at once
void *next_alloc(size_t bytes);
void *next_mark();
void next_release(void *mark);
void next_logf(const char *format, ...) __attribute__((format(printf, 1, 2)));
[[noreturn]] void next_fail(const char *why);
const char *next_option(const char *key);
extern int next_perf;

// ---- files: name in the game's folder; whole, with `spare` zeros after it
struct File { uint8_t *data; uint32_t size; };
File next_load(const char *name, uint32_t spare);
int next_open(const char *name);                                    // a file of the game's; or below 0
bool next_small(bool own, const char *name, void *to, uint32_t n, bool write);   // own: in the saves' folder
extern MusicDriver *next_music;             // what the sound's interrupt plays

struct Settings { uint8_t five, music, angle; };                     // angle: 1 low, 2 high
extern Settings settings;
extern uint8_t best[4][4][9];               // as HISCORES.PD1: a name, and six bytes of two digits
void next_save_settings();
void next_save_best();

extern uint8_t screen[320 * 200];
bool next_key(int &code, bool &down);       // a PC's scan codes, 0x80 more for the later (E0) keys
enum { K_ESC = 1, K_ENTER = 0x1C, K_CTRL = 0x1D, K_LSHIFT = 0x2A, K_RSHIFT = 0x36, K_SPACE = 0x39,
	K_UP = 0xC8, K_DOWN = 0xD0, K_LEFT = 0xCB, K_RIGHT = 0xCD, K_P = 0x19, K_M = 0x32 };

int next_menu(int table);                   // the table chosen, or -1: out
void next_play(int table);
#endif
