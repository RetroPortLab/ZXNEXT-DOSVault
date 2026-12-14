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
