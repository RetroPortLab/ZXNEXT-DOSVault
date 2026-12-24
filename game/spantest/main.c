// NEXTDOSVAULT: for the simulations only (it isn't put on the card).  The span
// engine (v0.26, next/span_engine.v) on sim/tb_game.v (+prog=spantest_sim.hex)
// and in sim/ngemu.c: random runs drawn by the engine and by the CPU must give
// the same picture, also where the CPU's cache held the old one; and the time
// each takes.
// GPL-2.0 or later
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "ngame.h"

#define TW 72
#define TH 40
static uint8_t tex[TW * TH] __attribute__((aligned(32)));
static uint8_t pa[320 * 40] __attribute__((aligned(32)));
static uint8_t pb[320 * 40] __attribute__((aligned(32)));
static uint8_t flat[64 * 64] __attribute__((aligned(32)));
static uint8_t cmapb[256 + 8] __attribute__((aligned(32)));
#define CMAP (cmapb + 3)      // (not on a 256-byte boundary)

static uint32_t seed = 1;
static uint32_t rnd(void) { seed = seed * 1664525 + 1013904223; return seed ^ seed >> 15; }

struct run { int dest, n; int32_t s, t, ss, ts; };

static void cpu_run(uint8_t *dest, const struct run *r)
{
	int32_t s = r->s, t = r->t;
	uint8_t *d = dest + r->dest;
	for (int i = 0; i < r->n; i++) { *d++ = tex[(s >> 16) + (t >> 16) * TW]; s += r->ss; t += r->ts; }
}

static void make(struct run *r)
{
	r->n = 1 + rnd() % 40;
	r->dest = rnd() % (sizeof(pa) - r->n);
	int32_t s0 = rnd() % ((TW - 1) << 16), t0 = rnd() % ((TH - 1) << 16);
	int32_t s1 = rnd() % ((TW - 1) << 16), t1 = rnd() % ((TH - 1) << 16);
	r->s = s0; r->t = t0;
	r->ss = r->n > 1 ? (s1 - s0) / (r->n - 1) : 0;
	r->ts = r->n > 1 ? (t1 - t0) / (r->n - 1) : 0;
	if (r->ss < 0 && r->n > 1) r->ss += 1;      // (stay in the texture)
	if (r->ts < 0 && r->n > 1) r->ts += 1;
}

static uint32_t sum(const uint8_t *p, int n) { uint32_t h = 0; for (int i = 0; i < n; i++) h = h * 31 + p[i]; return h; }

int main(int argc, char **argv)
{
	if (!ng_span_there()) ng_exit("no span engine");
	for (int i = 0; i < TW * TH; i++) tex[i] = rnd();
	memset(pa, 0x11, sizeof(pa)); memset(pb, 0x11, sizeof(pb));
	printf("pictures same at the start: %d\n", sum(pa, sizeof(pa)) == sum(pb, sizeof(pb))); fflush(stdout);

	// 1: random runs, one at a time and queued; the cache holds the old picture (read before)
	int bad = 0;
	for (int round = 0; round < 6; round++) {
		volatile uint32_t warm = sum(pa, sizeof(pa)); (void)warm;   // the old picture in the cache
		uint32_t keep = seed;
		NG_SP_TEX = (uint32_t)tex; NG_SP_WIDTH = TW;
		for (int k = 0; k < 40; k++) {
			struct run r; make(&r);
			NG_SP_DEST = (uint32_t)pa + r.dest;
			NG_SP_S = r.s; NG_SP_T = r.t; NG_SP_SSTEP = r.ss; NG_SP_TSTEP = r.ts;
			NG_SP_COUNT = r.n;
		}
		seed = keep;
		for (int k = 0; k < 40; k++) { struct run r; make(&r); cpu_run(pb, &r); }
		ng_span_finish();
		int b = 0; for (int i = 0; i < (int)sizeof(pa); i++) b += pa[i] != pb[i];
		printf("round %d: %d bytes differ, sum %08x\n", round, b, (unsigned)sum(pa, sizeof(pa))); fflush(stdout);
		bad += b;
	}

	// 2: a line in runs of 16 that follow on (DEST set once)
	{
		NG_SP_TEX = (uint32_t)tex; NG_SP_WIDTH = TW;
		NG_SP_DEST = (uint32_t)pa + 3;
		int32_t s = 5 << 16, t = 2 << 16;
		for (int x = 0; x < 300; x += 16) {
			struct run r = { 3 + x, 16, s, t, 0x3000, 0x1100 };
			NG_SP_S = s; NG_SP_T = t; NG_SP_SSTEP = r.ss; NG_SP_TSTEP = r.ts; NG_SP_COUNT = 16;
			cpu_run(pb, &r);
			s += 16 * r.ss; t += 16 * r.ts;
		}
		ng_span_finish();
		int b = 0; for (int i = 0; i < (int)sizeof(pa); i++) b += pa[i] != pb[i];
		printf("a line in runs: %d bytes differ\n", b); fflush(stdout);
		bad += b;
	}

	// 2b: the depth mode (0.29): 16-bit pixels, s >> 16
	if (NG_SP(0) & NG_SP_HAS_DEPTH) {
		uint16_t *za = (uint16_t *)pa, *zb = (uint16_t *)pb;
		volatile uint32_t warm = sum(pa, sizeof(pa)); (void)warm;
		uint32_t keep = seed;
		for (int k = 0; k < 60; k++) {
			int n = 1 + rnd() % 60, at = rnd() % (sizeof(pa) / 2 - n);
			int32_t z0 = rnd(), st = (int32_t)rnd() >> 8;
			NG_SP_DEST = (uint32_t)(za + at); NG_SP_S = z0; NG_SP_SSTEP = st; NG_SP_COUNT = n | NG_SP_DEPTH;
		}
		seed = keep;
		for (int k = 0; k < 60; k++) {
			int n = 1 + rnd() % 60, at = rnd() % (sizeof(pa) / 2 - n);
			int32_t z0 = rnd(), st = (int32_t)rnd() >> 8;
			for (int i = 0; i < n; i++) { zb[at + i] = (uint32_t)z0 >> 16; z0 += st; }
		}
		ng_span_finish();
		int b = 0; for (int i = 0; i < (int)sizeof(pa); i++) b += pa[i] != pb[i];
		printf("depth runs: %d bytes differ\n", b); fflush(stdout);
		bad += b;
	}
	else { printf("no depth mode\n"); fflush(stdout); }

	// 2c: the Doom family's modes (0.36): columns down the screen and 64x64 floors, through a colour map
	if (NG_SP(0) & 0x400) {
		for (int i = 0; i < 64 * 64; i++) flat[i] = rnd();
		for (int i = 0; i < 256; i++) CMAP[i] = rnd();
		volatile uint32_t warm = sum(pa, sizeof(pa)); (void)warm;
		uint32_t keep = seed;
		for (int pass = 0; pass < 2; pass++) {
			seed = keep;
			for (int k = 0; k < 80; k++) {
				int col = rnd() & 1, cm = rnd() % 3 != 0;
				if (col) {
					int n = 1 + rnd() % 40, x = rnd() % 320, y = rnd() % (40 - n + 1);
					uint32_t f = rnd(), st = rnd() >> 12;
					uint8_t *d = (pass ? pb : pa) + y * 320 + x;
					if (!pass) {
						NG_SP_T = 0; NG_SP_TSTEP = 0; NG_SP_WIDTH = 0; NG_SP(9) = 127; NG_SP(10) = 320;
						NG_SP_DEST = (uint32_t)d; NG_SP_TEX = (uint32_t)tex; NG_SP(8) = cm ? (uint32_t)CMAP : 0;
						NG_SP_S = f; NG_SP_SSTEP = st; NG_SP_COUNT = n;
					}
					else for (int i = 0; i < n; i++) { uint8_t p = tex[(f >> 16) & 127]; d[i * 320] = cm ? CMAP[p] : p; f += st; }
				}
				else {
					int n = 1 + rnd() % 200, at = rnd() % (sizeof(pa) - n);
					uint32_t x = rnd(), y = rnd(), xs = (int32_t)rnd() >> 10, ys = (int32_t)rnd() >> 10;
					uint8_t *d = (pass ? pb : pa) + at;
					if (!pass) {
						NG_SP_WIDTH = 64; NG_SP(9) = 63 | 63 << 16; NG_SP(10) = 0;
						NG_SP_DEST = (uint32_t)d; NG_SP_TEX = (uint32_t)flat; NG_SP(8) = cm ? (uint32_t)CMAP : 0;
						NG_SP_S = x; NG_SP_T = y; NG_SP_SSTEP = xs; NG_SP_TSTEP = ys; NG_SP_COUNT = n;
					}
					else for (int i = 0; i < n; i++) { uint8_t p = flat[((y >> 16) & 63) * 64 + ((x >> 16) & 63)]; d[i] = cm ? CMAP[p] : p; x += xs; y += ys; }
				}
			}
			if (!pass) ng_span_finish();
		}
		int b = 0; for (int i = 0; i < (int)sizeof(pa); i++) b += pa[i] != pb[i];
		printf("Doom columns and floors: %d bytes differ\n", b); fflush(stdout);
		bad += b;

		// their time: 320 columns of 40, then 40 floor lines of 320, through the map
		uint32_t t0 = NG_US;
		NG_SP_T = 0; NG_SP_TSTEP = 0; NG_SP_WIDTH = 0; NG_SP(9) = 127; NG_SP(10) = 320; NG_SP(8) = (uint32_t)CMAP;
		for (int x = 0; x < 320; x++) { NG_SP_DEST = (uint32_t)pa + x; NG_SP_TEX = (uint32_t)tex; NG_SP_S = x << 16; NG_SP_SSTEP = 0x9000; NG_SP_COUNT = 40; }
		ng_span_finish();
		uint32_t t1 = NG_US;
		NG_SP_WIDTH = 64; NG_SP(9) = 63 | 63 << 16; NG_SP(10) = 0;
		for (int y = 0; y < 40; y++) { NG_SP_DEST = (uint32_t)pa + y * 320; NG_SP_TEX = (uint32_t)flat; NG_SP_S = y << 16; NG_SP_T = 0; NG_SP_SSTEP = 0x5000; NG_SP_TSTEP = 0x3000; NG_SP_COUNT = 320; }
		ng_span_finish();
		uint32_t t2 = NG_US;
		printf("12800 pixels: columns %u us, floors %u us\n", (unsigned)(t1 - t0), (unsigned)(t2 - t1)); fflush(stdout);
		NG_SP(8) = 0; NG_SP(9) = 0xFFFFFFFFu; NG_SP(10) = 0;      // as before, for the rest
		memcpy(pb, pa, sizeof(pa));
	}
	else { printf("no Doom modes\n"); fflush(stdout); }

	// 2d: a light a pixel (0.73): lines through a table of 256-byte rows
	if (NG_SP(0) & 0x8000) {
		static uint8_t shade[16 * 256] __attribute__((aligned(32)));
		for (int i = 0; i < 16 * 256; i++) shade[i] = rnd();
		for (int i = 0; i < 64 * 64; i++) flat[i] = rnd();
		volatile uint32_t warm = sum(pa, sizeof(pa)); (void)warm;
		uint32_t keep = seed;
		for (int pass = 0; pass < 2; pass++) {
			seed = keep;
			NG_SP_WIDTH = 64; NG_SP(9) = 63 | 63 << 16; NG_SP(10) = 0; NG_SP(8) = (uint32_t)shade; NG_SP_TEX = (uint32_t)flat;
			for (int k = 0; k < 80; k++) {
				int n = 1 + rnd() % 200, at = rnd() % (sizeof(pa) - n), one = rnd() % 4 == 0;
				uint32_t x = rnd(), y = rnd(), xs = (int32_t)rnd() >> 10, ys = (int32_t)rnd() >> 10;
				int32_t l = rnd() % (16 << 16), l1 = rnd() % (16 << 16), ls = (l1 - l) / n;
				if (!pass) {
					NG_SP_DEST = (uint32_t)pa + at; NG_SP_S = x; NG_SP_T = y; NG_SP_SSTEP = xs; NG_SP_TSTEP = ys;
					NG_SP(36) = l; NG_SP(37) = ls; NG_SP_COUNT = n | (one ? 0 : 0x80000);
				}
				else for (int i = 0; i < n; i++) {
					uint8_t p = flat[((y >> 16) & 63) * 64 + ((x >> 16) & 63)];
					pb[at + i] = shade[(one ? 0 : l >> 16) * 256 + p]; x += xs; y += ys; l += ls;
				}
			}
			ng_span_finish();
		}
		int b = 0; for (int i = 0; i < (int)sizeof(pa); i++) b += pa[i] != pb[i];
		printf("a light a pixel: %d bytes differ\n", b); fflush(stdout);
		bad += b;
		NG_SP(8) = 0; NG_SP(9) = 0xFFFFFFFFu;
	}
	else { printf("no light a pixel\n"); fflush(stdout); }

	// 3: time: 20 lines of 320
	{
		uint32_t t0 = NG_US;
		NG_SP_TEX = (uint32_t)tex; NG_SP_WIDTH = TW;
		for (int y = 0; y < 20; y++) {
			NG_SP_DEST = (uint32_t)pa + y * 320;
			for (int x = 0; x < 320; x += 16) { NG_SP_S = 1 << 16; NG_SP_T = 1 << 16; NG_SP_SSTEP = 0x2345; NG_SP_TSTEP = 0x1234; NG_SP_COUNT = 16; }
		}
		uint32_t t1 = NG_US;
		ng_span_finish();
		uint32_t t2 = NG_US;
		for (int y = 0; y < 20; y++) for (int x = 0; x < 320; x += 16) {
			struct run r = { y * 320 + x, 16, 1 << 16, 1 << 16, 0x2345, 0x1234 };
			cpu_run(pb, &r);
		}
		uint32_t t3 = NG_US;
		int b = 0; for (int i = 0; i < 320 * 20; i++) b += pa[i] != pb[i];
		printf("6400 pixels: engine %u us (queued in %u), CPU %u us; %d differ\n", (unsigned)(t2 - t0), (unsigned)(t1 - t0), (unsigned)(t3 - t2), b); fflush(stdout);
		bad += b;
	}
	ng_exit(bad ? "WRONG" : "done");
	return 0;
}
