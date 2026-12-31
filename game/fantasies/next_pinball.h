// NEXTDOSVAULT: Pinball Fantasies' parts for the Next.
//   next_main.cpp    start, memory, files, interrupts, options and best scores
//   next_menu.cpp    the title, the table's choice, the best scores and options
//   next_table.cpp   a table: its program, music and picture put together, and keys
//   next_art.cpp     the pictures in the game's programs
//   engine/          Pinball Fantasies Encore's tables (changes marked NEXTDOSVAULT)
//   std/             the little of C++'s library that they use
// GPL-3.0 or later
#ifndef NEXT_PINBALL_H
#define NEXT_PINBALL_H
extern "C" {
#include "ngame.h"
}
#include "next_std.h"
#include "engine/audio/MusicDriver.h"

using namespace encore;

// ---- memory: a table's is taken from where next_mark() was, and all given back at once
void *next_alloc(size_t bytes);
void *next_mark();
void next_release(void *mark);
void next_logf(const char *format, ...) __attribute__((format(printf, 1, 2)));
const char *next_option(const char *key);
extern int next_perf;

// ---- files: name in the game's folder; whole, with `spare` zeros after it
struct File { uint8_t *data; uint32_t size; };
File next_load(const char *name, uint32_t spare);
extern MusicDriver *next_music;             // what the sound's interrupt plays

// ---- PINBALL.CFG and TABLEn.HI, as the DOS game keeps them
struct Score { uint8_t digits[12], name[3], none; };
struct Settings { uint8_t five, angle, scrolling, no_music, resolution, mono; };    // angle: 0 high, 1 low, 2 steeper
extern Settings settings;
extern Score best[4][4];
void next_save_settings();
void next_save_best(int table);

// ---- the picture
extern uint8_t screen[320 * 200];
struct Picture { int w, h; uint8_t *pixels; uint8_t rgb[768]; int colours; };
// a picture of the DOS files' (IFF, ILBM or PBM) at p; into `to` (w * most rows of it), or a new place
bool next_picture(const uint8_t *p, const uint8_t *end, Picture &out, uint8_t *to = nullptr, int most = 9999);
const uint8_t *next_find_picture(const uint8_t *p, const uint8_t *end);   // the next one from p on

// ---- keys: a PC's scan codes, 0x80 more for the later (E0) keys
bool next_key(int &code, bool &down);
enum { K_ESC = 1, K_ENTER = 0x1C, K_CTRL = 0x1D, K_LSHIFT = 0x2A, K_RSHIFT = 0x36, K_ALT = 0x38, K_SPACE = 0x39, K_TAB = 0x0F,
	K_UP = 0xC8, K_DOWN = 0xD0, K_LEFT = 0xCB, K_RIGHT = 0xCD, K_P = 0x19, K_M = 0x32, K_A = 0x1E, K_S = 0x1F, K_BACK = 0x0E };

int next_menu(int table);                   // the table chosen, or -1: out
void next_play(int table);
#endif
