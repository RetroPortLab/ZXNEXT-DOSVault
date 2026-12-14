// NEXTDOSVAULT: for the simulations only (it isn't put on the card).  The game
// CPU's FPU (RV32F, v0.24) on the real VexRiscv (sim/tb_game.v +prog=fputest_sim.hex)
// and in sim/ngemu.c: every result's bits summed, with the sample queue's
// interrupt running between them; the sums must be the same in both.
// GPL-2.0 or later
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include "ngame.h"

static volatile int pcms;
static void irq(uint32_t c)
{
	if (c == 11) { for (int i = 0; i < 64; i++) ng_pcm(i, -i); pcms++; }
	else ng_exit("another interrupt");
}

static uint32_t seed = 1;
static uint32_t rnd(void) { seed = seed * 1664525 + 1013904223; return seed ^ seed >> 15; }
static uint32_t bits(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }
static float val(void)
{
	// ordinary numbers of all sizes and signs, and now and then a zero or a whole one
	uint32_t r = rnd();
	if ((r & 31) == 0) return 0.0f;
	if ((r & 31) == 1) return (float)(int32_t)(rnd() % 2001 - 1000);
	float f; uint32_t u = (r & 0x807FFFFF) | ((100 + (rnd() % 56)) << 23); memcpy(&f, &u, 4);
	return f;
}

static float vec[64] __attribute__((aligned(32)));

#define SHOW(name, value) do { uint32_t us = NG_US - t0; printf("%s %08x  %u us\n", name, (unsigned)(value), (unsigned)us); fflush(stdout); t0 = NG_US; } while (0)

int main(int argc, char **argv)
{
	uint32_t t0 = NG_US, h;
	uint32_t ms; __asm__ volatile("csrr %0, mstatus" : "=r"(ms));
	if (!(ms & 0x6000)) ng_exit("no FPU");
	ng_irq = irq;
	ng_pcm_rate(44100);
	NG_PCM_LOW = 32;
	__asm__ volatile("csrw 0xBC0, %0" :: "r"(1));
	ng_irq_on(1 << 11);

	uint32_t hs[9] = { 0 };
	for (int i = 0; i < 3000; i++) {
		float a = val(), b = val(), c = val();
		hs[0] = hs[0] * 31 + bits(a + b) + bits(a - b);
		hs[1] = hs[1] * 31 + bits(a * b);
		hs[2] = hs[2] * 31 + bits(b != 0 ? a / b : a);
		hs[3] = hs[3] * 31 + bits(fmaf(a, b, c));
		hs[4] = hs[4] * 31 + bits(-fmaf(a, b, -c));
		hs[5] = hs[5] * 31 + bits(fminf(a, b)) + bits(fmaxf(a, c));
		hs[6] = hs[6] * 31 + (a < b) + 2 * (a <= c) + 4 * (b == c) + 8 * (a == a);
		hs[7] = hs[7] * 31 + bits(copysignf(a, b)) + bits(-a) + bits(fabsf(b));
	}
	SHOW("add", hs[0]); SHOW("mul", hs[1]); SHOW("div", hs[2]); SHOW("fma", hs[3]); SHOW("fnma", hs[4]);
	SHOW("minmax", hs[5]); SHOW("compare", hs[6]); SHOW("sign", hs[7]);
	h = hs[0] ^ hs[1];
	SHOW("arith", h);
	h = 0;
	for (int i = 0; i < 2000; i++) {
		float a = val();
		h = h * 31 + bits(sqrtf(fabsf(a)));
		if (fabsf(a) < 2e9f) h = h * 31 + (uint32_t)(int32_t)a + (uint32_t)(int32_t)floorf(a) + (uint32_t)lrintf(a);
		if (a >= 0 && a < 4e9f) h = h * 31 + (uint32_t)a;
		int32_t k = (int32_t)rnd() >> (rnd() & 31);
		h = h * 31 + bits((float)k) + bits((float)(uint32_t)k);
	}
	SHOW("convert", h);
	// (0.30) fcvt.w.s with its own rounding mode (Quake's floor and ceil): wrong ones against the library's
	h = 0;
	for (int i = 0; i < 2000; i++) {
		float a = i & 1 ? val() : (float)(int32_t)(rnd() % 4001 - 2000) * 0.25f;
		int up, dn, tz;
		if (!(fabsf(a) < 2e9f)) continue;
		__asm__ volatile ("fcvt.w.s %0, %1, rup" : "=r"(up) : "f"(a));
		__asm__ volatile ("fcvt.w.s %0, %1, rdn" : "=r"(dn) : "f"(a));
		__asm__ volatile ("fcvt.w.s %0, %1, rtz" : "=r"(tz) : "f"(a));
		h += (float)up != ceilf(a);
		h += (float)dn != floorf(a);
		h += (float)tz != truncf(a);
	}
	SHOW("rounding modes wrong", h);
	h = 0;
	for (int i = 0; i < 64; i++) vec[i] = val();
	for (int n = 0; n < 200; n++) {           // dot products, as Quake's are: loads and stores of floats
		float s = 0;
		for (int i = 0; i < 64; i += 4) s += vec[i] * vec[i + 1] + vec[i + 2] * vec[i + 3];
		vec[n & 63] = s * 0.5f + 1.0f;
		h = h * 31 + bits(s);
	}
	SHOW("loads", h);
	SHOW("sample interrupts", pcms > 0);
	ng_exit("done");
}
