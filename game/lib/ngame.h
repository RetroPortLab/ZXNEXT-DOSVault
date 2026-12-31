// NEXTDOSVAULT: what a game program sees of the machine (next/game_sys.v) and of
// the control CPU's services (fw/serve.c).  A game is a program for
// rv32im_zicsr/ilp32, linked with game.ld at 0, that starts in main().
//
// GPL-2.0 or later
#ifndef NGAME_H
#define NGAME_H

#include <stdint.h>

#define NG_CONTRACT 1

// ------------------------------------------------------------ hardware
#define NG_W 320
#define NG_H 200
#define NG_FRAME   ((volatile uint8_t *)0xA0000000u)
#define NG_PALETTE ((volatile uint32_t *)0xB0000000u)     // 0x00RRGGBB
#define NG_REG(n)  (*(volatile uint32_t *)(0xC0000000u + (n)))
#define NG_ID        NG_REG(0x00)
#define NG_MS        NG_REG(0x04)   // these two stop while the menu is open
#define NG_US        NG_REG(0x08)
#define NG_TIMER     NG_REG(0x0C)   // period in us; read: waiting
#define NG_TIMER_ACK NG_REG(0x10)
#define NG_VBLANK    NG_REG(0x14)   // [31:1] frames shown, [0] in the blank; write: interrupt taken
#define NG_EVENT     NG_REG(0x18)
#define NG_SETTINGS  NG_REG(0x1C)
#define NG_REQUEST   NG_REG(0x20)
#define NG_OPL       NG_REG(0x24)
#define NG_PCM       NG_REG(0x28)
#define NG_PCM_RATE  NG_REG(0x2C)
#define NG_PCM_LOW   NG_REG(0x30)
#define NG_FINISHED  NG_REG(0x34)
#define NG_WT_BUSY   NG_REG(0x38)   // the synth's voices that still sound, a bit each
#define NG_ESP       NG_REG(0x3C)   // the WiFi module's serial line: next/esp_uart.v
// the wavetable synth's 32 voices (next/wavetable.v)
#define NG_WT(v, f)  (*(volatile uint32_t *)(0xD0000000u + (v) * 32 + (f) * 4))
enum { NG_WT_BASE, NG_WT_STEP, NG_WT_END, NG_WT_LOOP, NG_WT_VOL, NG_WT_ON, NG_WT_FILTER, NG_WT_HIST };
#define NG_WT_PACKED(form) ((uint32_t)(form) << 30)     // in NG_WT_BASE: game/port/pack.h
#define NG_WT_REVERB(n) ((uint32_t)(n) << 16)           // in NG_WT_FILTER: none, 1/8, 1/4, 1/2
#define NG_WT_CHORUS(n) ((uint32_t)(n) << 18)
#define NG_WT_LOOPED 0x80000000u    // in NG_WT_LOOP

// the same memory, past the cache
#define NG_UNCACHED(p) ((void *)((uint32_t)(p) | 0x80000000u))

// ------------------------------------------------------------ the Pi memory pager (0.23: next/pi_pager.v)
// 64 MB more at NG_PAGED, kept on the Next's Pi Zero, once ng_pager_on has
// set aside a pool in the SRAM for the pages in use (sets x 16 KB, at an
// address that is a multiple of that).  The game's header needs GH_PAGER, so
// that the menu starts the Pi's program.  Data only: no code runs from it.
#define NG_PAGED     ((void *)0x01000000u)
#define NG_PAGED_MB  64
#define NG_PG(n)     (*(volatile uint32_t *)(0xE0000000u + (n) * 4))
#define NG_PG_READY  1              // NG_PG(0): the Pi's program runs
#define NG_PG_FAILED 8              // the Pi stopped answering
// sets: 1, 2, 4 .. 256.  1: the Pi is there and the pager is on (the paged memory reads as zeros)
static inline int ng_pager_on(void *pool, int sets)
{
	if (!(NG_PG(0) & NG_PG_READY)) return 0;
	NG_PG(0) = (uint32_t)pool;
	NG_PG(1) = 0x80000000u | (uint32_t)sets;
	while (NG_PG(0) & 4) ;          // the store and the pool are cleared
	return !(NG_PG(0) & NG_PG_FAILED);
}
static inline void ng_pager_off(void) { NG_PG(1) = 0; }

// The span engine (core 0.26, next/span_engine.v): draws texture-mapped runs
// into the SRAM while the CPU goes on: for each pixel
//   *dest++ = tex[(s >> 16) + (t >> 16) * width]; s += sstep; t += tstep;
// Writing NG_SP_COUNT queues a run (it waits if 16 are queued) and moves DEST
// on by COUNT.  The CPU's data cache does not see what the engine writes:
// ng_span_finish() waits until it is idle and flushes the cache.
#define NG_SP(n)      (*(volatile uint32_t *)(0xF0000000u + (n) * 4))
#define NG_SP_DEST    NG_SP(0)
#define NG_SP_TEX     NG_SP(1)
#define NG_SP_WIDTH   NG_SP(2)
#define NG_SP_S       NG_SP(3)
#define NG_SP_T       NG_SP(4)
#define NG_SP_SSTEP   NG_SP(5)
#define NG_SP_TSTEP   NG_SP(6)
#define NG_SP_COUNT   NG_SP(7)
#define NG_SP_BUSY    0x100
#define NG_SP_DEPTH   0x10000      // in COUNT (core 0.29): 16-bit pixels, s >> 16, no texture
#define NG_SP_HAS_DEPTH 0x200      // in the status: the depth mode is there
static inline int  ng_span_there(void) { return (NG_SP(0) >> 16) == 0x5350; }
static inline void ng_span_wait(void) { while (NG_SP(0) & NG_SP_BUSY) ; }
static inline void ng_span_finish(void) { ng_span_wait(); __asm__ volatile(".word 0x500F" ::: "memory"); }

// ------------------------------------------------------------ picture
// a finished picture of 320 x 200 colour numbers (4-byte aligned) to the
// screen; waits for the vertical blank first if wait, or the menu's Vsync, is set.  Draws the
// frame rate in a corner when the menu asks for it.
void ng_show(const void *pixels, int wait);
// 256 colours, 3 bytes each, 8 bits a gun; the menu's brightness is applied
// (and applied again by ng_show when it is changed)
void ng_palette(const uint8_t *rgb);

// ------------------------------------------------------------ input events
enum { NG_EV_KEY = 1, NG_EV_MOUSE = 2, NG_EV_PAD = 3 };
typedef struct {
	uint8_t type;
	uint8_t down;             // KEY: 1 pressed, 0 let go
	uint16_t code;            // KEY: PC scan code set 1, | 0x80 for an extended (E0) key
	int16_t dx, dy;           // MOUSE: right and up are positive
	uint8_t buttons;          // MOUSE: 1 left, 2 right, 4 middle;  PAD: which pad (0, 1)
	uint16_t pad;             // PAD: all its buttons (NG_PAD_*)
} ng_event;
#define NG_PAD_RIGHT 0x001
#define NG_PAD_LEFT  0x002
#define NG_PAD_DOWN  0x004
#define NG_PAD_UP    0x008
#define NG_PAD_B     0x010
#define NG_PAD_C     0x020
#define NG_PAD_Z     0x040
#define NG_PAD_Y     0x080
#define NG_PAD_X     0x100
#define NG_PAD_A     0x200
#define NG_PAD_START 0x400
#define NG_PAD_MODE  0x800
int ng_event_get(ng_event *e);     // 0: none waits

// ------------------------------------------------------------ the menu's settings
#define NG_SET_BRIGHT(s)  ((s) & 0x40 ? -(int)((s) & 7) : (int)((s) & 7))      // -4 .. 4
#define NG_SET_VSYNC      0x80                 // ng_show always waits for the vertical blank
#define NG_SET_FPS        0x08
#define NG_SET_RUN        0x10                 // always run
#define NG_SET_LOWDETAIL  0x20
#define NG_SET_SIZE(s)    (((s) >> 8) & 15)    // 0: the game's own; else 3 .. 11

// ------------------------------------------------------------ sound
void ng_opl(int reg, int val);                 // reg: 0x000-0x0FF (0x100-0x1FF: an OPL3's, dropped)
void ng_pcm_rate(int hz);
static inline int  ng_pcm_waiting(void) { return NG_PCM & 1023; }
static inline void ng_pcm(int l, int r) { NG_PCM = ((uint32_t)l << 16) | (r & 0xFFFF); }

// ------------------------------------------------------------ files (on the SD card)
// also under newlib's open / read / fopen ...  Paths are the card's, from its
// root; names the menu gave come in the arguments.
#define NG_RD     0
#define NG_WR     1                            // made, or emptied
#define NG_RDWR   2                            // must exist
int  ng_open(const char *path, int mode);      // a handle (0-7), or < 0
int  ng_size(int h);
int  ng_read(int h, uint32_t at, void *to, uint32_t n);         // bytes read, or < 0
int  ng_read_start(int h, uint32_t at, void *to, uint32_t n);   // a read into the SRAM that goes on meanwhile (0.44)
int  ng_read_poll(void);                                        // -2 while it goes on, then bytes read (or < 0)
int  ng_fd_handle(int fd);                                      // newlib's file descriptor's handle, or -1
int  ng_write(int h, uint32_t at, const void *from, uint32_t n);
void ng_close(int h);
int  ng_delete(const char *path);
// (1.00) the names of a folder's files (with NG_DIR_FOLDERS added to at: of its
// folders), each ended by a 0, from its at-th on, as many as fit in the n
// bytes: how many (0: no more), or < 0 (also from a core before 1.00).  A file
// opened with NG_WR in a folder that isn't there gets it made (1.00).
#define NG_DIR_FOLDERS 0x80000000u
int  ng_dir(const char *path, uint32_t at, char *names, int n);
void ng_check_code(int blocks);                // (0.57) look at some of the code: a change goes to the log
void ng_log(const char *text);                 // the last line shows in the menu's footer
void ng_exit(const char *why) __attribute__((noreturn));   // back to the menu (why: shown there, or 0)

// the menu's arguments, "key=value" lines: the value of the n-th with that
// key, or 0
const char *ng_arg(const char *key, int n);

// the data cache holds what memory had: after something else wrote there
static inline void ng_cache_flush(void) { __asm__ volatile(".word 0x500F" ::: "memory"); }

// interrupts: called with the cause (7 timer, 11 external)
extern void (*ng_irq)(uint32_t cause);
extern volatile uint32_t ng_irq_pc;       // in ng_irq: where the program was
static inline void ng_irq_on(uint32_t mie_bits) { __asm__ volatile("csrs mie, %0\n csrsi mstatus, 8" :: "r"(mie_bits)); }

#endif
