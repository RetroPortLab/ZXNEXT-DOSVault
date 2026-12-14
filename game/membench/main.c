// NEXTDOSVAULT: for the simulations only (it isn't put on the card).  Small
// timed loops (memory, cache misses, stores, the FPU, register writes) run on
// the real CPU (sim/tb_game.v +prog=membench_sim.hex) and in sim/ngemu.c, so
// that ngemu's timing can be checked against the hardware's.
// GPL-2.0 or later
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "ngame.h"

static uint8_t big[256 * 1024] __attribute__((aligned(32)));
static volatile uint32_t sink;
static uint32_t seed = 1;
static uint32_t rnd(void) { seed = seed * 1664525 + 1013904223; return seed ^ seed >> 15; }

#define T(name, code) do { uint32_t t0 = NG_US; __asm__ volatile("" ::: "memory"); code; __asm__ volatile("" ::: "memory"); uint32_t t = NG_US - t0; printf("%-12s %6u us\n", name, (unsigned)t); fflush(stdout); } while (0)

__attribute__((noinline)) static uint32_t seqread(int n) { uint32_t s = 0; for (int r = 0; r < n; r++) for (int i = 0; i < (int)sizeof(big); i += 32) s += *(volatile uint32_t *)(big + i); sink = s; return s; }
__attribute__((noinline)) static uint32_t hitread(int n) { uint32_t s = 0; for (int r = 0; r < n; r++) for (int i = 0; i < 4096; i += 4) s += *(volatile uint32_t *)(big + i); sink = s; return s; }
__attribute__((noinline)) static uint32_t rndread(int n, const uint32_t *ix) { uint32_t s = 0; for (int i = 0; i < n; i++) s += *(volatile uint32_t *)(big + ix[i & 1023]); sink = s; return s; }
__attribute__((noinline)) static void bytestore(int n) { for (int r = 0; r < n; r++) for (int i = 0; i < 16384; i++) ((volatile uint8_t *)big)[i] = i; }
__attribute__((noinline)) static void wordstore(int n) { for (int r = 0; r < n; r++) for (int i = 0; i < 16384; i += 4) *(volatile uint32_t *)(big + i) = i; }
__attribute__((noinline)) static float fdivs(int n) { float a = 1.5f, b = 1.0001f; for (int i = 0; i < n; i++) a = a / b + 0.25f; sink = (uint32_t)a; return a; }
__attribute__((noinline)) static float fmuls(int n) { float a = 1.5f, b = 0.9999f; for (int i = 0; i < n; i++) a = a * b + 0.25f; sink = (uint32_t)a; return a; }
__attribute__((noinline)) static int f2i(int n, float x) { int s = 0; for (int i = 0; i < n; i++) { s += (int)x; x += 1.0f; } sink = s; return s; }
__attribute__((noinline)) static void ioloop(int n) { for (int i = 0; i < n; i++) NG_SP_S = i; }
__attribute__((noinline)) static uint32_t alu(int n) { uint32_t a = 1, b = 3; for (int i = 0; i < n; i++) { a = a * 33 + b; b ^= a >> 3; if (a & 1) b++; } sink = a + b; return a + b; }

int main(int argc, char **argv)
{
	static uint32_t ix[1024];
	for (int i = 0; i < 1024; i++) ix[i] = (rnd() % (sizeof(big) / 4)) * 4;
	T("hitread", sink = hitread(16));
	T("seqread", sink = seqread(1));
	T("rndread", sink = rndread(8192, ix));
	T("bytestore", bytestore(2));
	T("wordstore", wordstore(4));
	T("memcpy", for (int r = 0; r < 2; r++) memcpy(big + 65536, big, 16384));
	T("fdiv", sink = (uint32_t)fdivs(5000));
	T("fmul", sink = (uint32_t)fmuls(20000));
	T("f2i", sink = f2i(20000, 1.25f));
	T("iowrite", ioloop(5000));
	T("alu", sink = alu(30000));
	ng_exit("done");
	return 0;
}
