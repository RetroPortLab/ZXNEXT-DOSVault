// NEXTDOSVAULT (0.36): the core's span engine (next/span_engine.v) draws the Doom
// family's columns (walls, sprites, sky) and floor and ceiling spans: each pixel
// through the light's colour map, with the texture's wrap; a column goes down the
// screen.  The CPU queues a run (16 can wait) and goes on with the next.
//
// The engine's pixels go to the SRAM behind the CPU's back, and it reads the
// textures from it as it gets to them: so a drawer that reads or overwrites the
// screen, the end of the view, and the zone when it frees memory call sd_sync()
// first, which waits for the engine and flushes the data cache.
#ifndef SPAN_DOOM_H
#define SPAN_DOOM_H
#include <stdint.h>
#include "ngame.h"

extern int sd_on;                    // the engine draws (core 0.36 or later, and not "nospan")
extern int sd_busy;                  // runs were queued since the last sd_sync()
extern int sd_mode;                  // 1 columns, 2 spans: what the shared registers hold
void sd_init(int screenwidth);       // once, before the first picture

#define NG_SP_CMAP    NG_SP(8)       // the colour map's byte address (0: none)
#define NG_SP_MASK    NG_SP(9)       // [15:0] the mask of S's whole part, [27:16] T's
#define NG_SP_STRIDE  NG_SP(10)      // 0: along a line; else the bytes from a pixel to the next
#define NG_SP_HAS_DOOM 0x400         // in the status: the three are there

static inline void sd_sync(void) { if (sd_busy) { ng_span_finish(); sd_busy = 0; } }

// count pixels down from dest: source[(frac >> 16) & 127] through cmap
static inline void sd_column(uint8_t *dest, const uint8_t *source, const uint8_t *cmap, uint32_t frac, uint32_t step, int count)
{
	extern int sd_width;
	if (sd_mode != 1) { NG_SP_T = 0; NG_SP_TSTEP = 0; NG_SP_WIDTH = 0; NG_SP_MASK = 127; NG_SP_STRIDE = sd_width; sd_mode = 1; }
	NG_SP_DEST = (uint32_t) dest; NG_SP_TEX = (uint32_t) source; NG_SP_CMAP = (uint32_t) cmap;
	NG_SP_S = frac; NG_SP_SSTEP = step; NG_SP_COUNT = count;
	sd_busy = 1;
}

// count pixels along from dest: a 64x64 flat, source[((y >> 16) & 63) * 64 + ((x >> 16) & 63)] through cmap
static inline void sd_span(uint8_t *dest, const uint8_t *source, const uint8_t *cmap, uint32_t x, uint32_t y, uint32_t xstep, uint32_t ystep, int count)
{
	if (sd_mode != 2) { NG_SP_WIDTH = 64; NG_SP_MASK = 63 | 63 << 16; NG_SP_STRIDE = 0; sd_mode = 2; }
	NG_SP_DEST = (uint32_t) dest; NG_SP_TEX = (uint32_t) source; NG_SP_CMAP = (uint32_t) cmap;
	NG_SP_S = x; NG_SP_T = y; NG_SP_SSTEP = xstep; NG_SP_TSTEP = ystep; NG_SP_COUNT = count;
	sd_busy = 1;
}
#endif
