// NEXTDOSVAULT's Pi memory test (0.23): the pager (next/pi_pager.v) with a
// 1 MB pool, 16 MB of the Pi's memory written and read back, then reads
// scattered over it and reads that stay in the pool.  Results are on the
// screen.
//
// GPL-2.0 or later
#include <string.h>
#include <stdio.h>
#include "../lib/ngame.h"
#include "../../fw/font.h"

static uint8_t scr[NG_W * NG_H] __attribute__((aligned(32)));
static int y = 8;

static void text(int x, int yy, int col, const char *s)
{
	for (; *s; s++, x += 8) {
		const uint8_t *g = charfont[(*s & 127) < 32 ? 0 : (*s & 127) - 32];
		for (int r = 0; r < 8; r++) for (int c = 0; c < 8; c++)
			scr[(yy + r) * NG_W + x + c] = (g[c] >> r) & 1 ? col : 0;
	}
}
static void line(int col, const char *s) { text(8, y, col, s); y += 11; ng_show(scr, 0); }

#ifdef SIM
#define MB 1                          // (the simulation: less)
#else
#define MB 16
#endif
#define POOL ((void *)0x200000)        // 1 MB: 64 sets

static uint32_t pat(uint32_t i) { return i * 0x9E3779B1u ^ 0x5A5A0000u; }
static uint32_t rate(uint32_t bytes, uint32_t us) { return us ? (uint32_t)((uint64_t)bytes * 100 / us) : 0; }   // MB/s x 100

static void stats(void)
{
	char b[48];
	snprintf(b, sizeof(b), "Pages in %u, out %u, retried %u", (unsigned)NG_PG(3), (unsigned)NG_PG(4), (unsigned)NG_PG(5));
	line(31, b);
}

int main(void)
{
	uint8_t p[768];
	char b[48];
	for (int i = 0; i < 256; i++) { p[i * 3] = p[i * 3 + 1] = p[i * 3 + 2] = (i & 31) * 255 / 31; }
	for (int i = 32; i < 64; i++) { p[i * 3] = 255; p[i * 3 + 1] = p[i * 3 + 2] = 60; }    // red
	for (int i = 64; i < 96; i++) { p[i * 3] = 60; p[i * 3 + 1] = 255; p[i * 3 + 2] = 60; } // green
	ng_palette(p);
	memset(scr, 0, sizeof(scr));
	line(31, "Pi memory test");
	y += 4;
	if (!ng_pager_on(POOL, 64)) {
		line(63, (NG_PG(0) & NG_PG_READY) ? "The Pi stopped answering" : "No Pi memory: is the Pi fitted?");
		for (;;) ng_show(scr, 1);
	}
	snprintf(b, sizeof(b), "Pi memory: %u MB, pool 1 MB", (unsigned)((NG_PG(2) & 0x7FF) / 16)); line(31, b);

	volatile uint32_t *m = NG_PAGED;
	uint32_t n = MB << 18, bad = 0, t;
	// writing: each page goes in (zeros), then out again later
	t = NG_US;
	for (uint32_t i = 0; i < n; i++) m[i] = pat(i);
	t = NG_US - t;
	snprintf(b, sizeof(b), "Write %u MB: %u.%02u MB/s", MB, (unsigned)(rate(n * 4, t) / 100), (unsigned)(rate(n * 4, t) % 100)); line(31, b);
	t = NG_US;
	for (uint32_t i = 0; i < n; i++) if (m[i] != pat(i)) bad++;
	t = NG_US - t;
	snprintf(b, sizeof(b), "Read  %u MB: %u.%02u MB/s", MB, (unsigned)(rate(n * 4, t) / 100), (unsigned)(rate(n * 4, t) % 100)); line(31, b);
	snprintf(b, sizeof(b), bad ? "%u words WRONG" : "All %u words right", (unsigned)(bad ? bad : n)); line(bad ? 63 : 95, b);
	stats();
	// scattered reads: nearly every one a page in (and a page out)
	uint32_t s = 1, k = 2000;
#ifdef SIM
	k = 20;
#endif
	bad = 0;
	t = NG_US;
	for (uint32_t i = 0; i < k; i++) { s = s * 1664525u + 1013904223u; uint32_t a = (s >> 8) % n; if (m[a] != pat(a)) bad++; }
	t = NG_US - t;
	snprintf(b, sizeof(b), "Scattered: %u us a read, %u wrong", (unsigned)(t / k), (unsigned)bad); line(bad ? 63 : 31, b);
	// reads that stay in 512 KB: from the pool, at the SRAM's speed
	t = NG_US;
	uint32_t sum = 0;
	for (int r = 0; r < 4; r++) for (uint32_t i = 0; i < (512u << 8); i++) sum += m[i];
	t = NG_US - t;
	snprintf(b, sizeof(b), "In the pool: %u.%02u MB/s", (unsigned)(rate(2u << 20, t) / 100), (unsigned)(rate(2u << 20, t) % 100)); line(31, b);
	stats();
	snprintf(b, sizeof(b), "CPU held for pages: %u ms", (unsigned)(NG_PG(6) / 96000)); line(31, b);
	line(NG_PG(0) & NG_PG_FAILED ? 63 : 95, NG_PG(0) & NG_PG_FAILED ? "The Pi stopped answering" : "Done (a photo helps)");
	ng_log(bad ? "Pi memory: WRONG" : "Pi memory: good");
	for (;;) ng_show(scr, 1);
}
