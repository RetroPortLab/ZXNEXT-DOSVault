// NEXTDOSVAULT: for the simulations only (it isn't put on the card).  The same
// work on the real VexRiscv (sim/tb_game.v) and in sim/ngemu.c, with the
// timer's and the sample queue's interrupts running: the sums must be the
// same in both, and the times show how true ngemu's clock is.
// GPL-2.0 or later
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ngame.h"
#include "doomtype.h"
#include "m_fixed.h"

void I_Error(const char *e, ...) { ng_exit(e); for (;;) ; }

static volatile int ticks, pcms;
static void irq(uint32_t c)
{
	if (c == 7) { NG_TIMER_ACK = 1; ticks++; }
	else if (c == 11) { for (int i = 0; i < 64; i++) ng_pcm(i, -i); pcms++; }
	else ng_exit("another interrupt");
}

static uint32_t seed = 1;
static uint32_t rnd(void) { seed = seed * 1664525 + 1013904223; return seed ^ seed >> 15; }
static uint32_t sum(const void *p, int n) { const uint8_t *b = p; uint32_t h = 1; while (n--) h = h * 33 + *b++; return h; }

static uint8_t big[16384] __attribute__((aligned(32))), other[16384] __attribute__((aligned(32))), view[320 * 64] __attribute__((aligned(32)));

static void __attribute__((noinline)) column(uint8_t *dest, const uint8_t *source, const uint8_t *map, uint32_t f, uint32_t step, int count)
{
	while (count >= 4) {
		unsigned a, b;
		a = source[f >> 25]; f += step; b = source[f >> 25]; f += step;
		a = map[a]; b = map[b]; dest[0] = a; dest[320] = b;
		a = source[f >> 25]; f += step; b = source[f >> 25]; f += step;
		a = map[a]; b = map[b]; dest[640] = a; dest[960] = b;
		dest += 1280; count -= 4;
	}
}

#define SHOW(name, value) do { uint32_t us = NG_US - t0; printf("%s %08x  %u us\n", name, (unsigned)(value), (unsigned)us); fflush(stdout); t0 = NG_US; } while (0)

int main(int argc, char **argv)
{
	uint32_t t0 = NG_US, h = 0;
	ng_irq = irq;
	ng_pcm_rate(44100);
	NG_PCM_LOW = 32;
	NG_TIMER = 200;
	__asm__ volatile("csrw 0xBC0, %0" :: "r"(1));
	ng_irq_on((1 << 7) | (1 << 11));
	for (int i = 0; i < 4096; i++) ((uint32_t *)big)[i] = rnd();
	SHOW("fill", sum(big, 4096));
	for (int i = 0; i < 60; i++) {              // all the ways to lie
		int a = rnd() % 64, b = rnd() % 64, n = rnd() % 90;
		memcpy(other + a, big + b, n); memmove(other + a + (rnd() % 9), other + a, n); memset(other + 200 + b, i, n % 40);
		h = h * 31 + sum(other, 300) + memcmp(other, big, 99) + strncmp((char *)other + 1, (char *)big + 2, 9);
	}
	SHOW("copies", h);
	memcpy(other, big, 8192);
	SHOW("8K copy", sum(other, 64));
	h = 0;
	for (int i = 0; i < 200; i++) { int a = (int)rnd() >> (rnd() & 15), b = (int)rnd() >> (rnd() & 15); h = h * 31 + FixedDiv(a, b | 1) + FixedMul(a, b) + a / (b | 1) + (uint32_t)a % (b | 1u); }
	SHOW("sums", h);
	for (int x = 0; x < 64; x++) column(view + x, big + x * 128, big + 12288, x * 999999, 40000000 + x * 77777, 64);
	SHOW("64 columns", sum(view, 1000));
	h = 0;
	for (int i = 0; i < 2000; i++) h += *(uint32_t *)(big + (i * 36 & 16380));
	SHOW("loads", h);
	h = 0;
	for (int i = 0; i < 2000; i++) { if (rnd() & 4) h += i; else h ^= i; }
	SHOW("branches", h);
	// the synth: 32 voices, half of them once through (0.6 ms), half looped
	static int16_t wave[64] __attribute__((aligned(4)));
	for (int i = 0; i < 64; i++) wave[i] = (i - 32) * 900;
	for (int v = 0; v < 32; v++) {
		NG_WT(v, NG_WT_BASE) = (uint32_t)wave;
		NG_WT(v, NG_WT_STEP) = 65536 * 2 + v * 100;
		NG_WT(v, NG_WT_END) = 63;
		NG_WT(v, NG_WT_LOOP) = v & 1 ? NG_WT_LOOPED | 10 : 0;
		NG_WT(v, NG_WT_VOL) = 6000u << 16 | 3000;
		NG_WT(v, NG_WT_ON) = 3;
	}
	uint32_t b0 = NG_WT_BUSY, b1;
	for (uint32_t t = NG_US; NG_US - t < 1200; ) ;
	b1 = NG_WT_BUSY;
	for (int v = 0; v < 8; v++) NG_WT(v, NG_WT_ON) = 0;
	for (uint32_t t = NG_US; NG_US - t < 2; ) ;
	printf("synth %08x %08x %08x\n", (unsigned)b0, (unsigned)b1, (unsigned)NG_WT_BUSY);
	printf("interrupts: %s %s\n", ticks > 5 ? "timer" : "NO TIMER", pcms > 5 ? "samples" : "NO SAMPLES");
	char b[60]; snprintf(b, sizeof(b), "ticks %d, samples %d", ticks, pcms);
	ng_exit(b);
}