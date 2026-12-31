// NEXTDOSVAULT: a word read or written at an address that isn't on its line,
// done a byte at a time for the instruction that tried (next_trap.S).  Where
// it happens is counted, so that the places that do it often can be found
// (perf=2: the log) and changed.  (From Magic Carpet's.)
// GPL-3.0 or later
#include <stdint.h>
#include <stdio.h>
#include "ngame.h"

extern void next_trap(void);
#define SITES 64
static struct { uint32_t pc, n; } site[SITES];
uint32_t next_misaligned_n;

// x: the registers (x[0] is 0).  1: done
int next_misaligned(uint32_t *x, uint32_t pc)
{
	if (pc >= 0x400000 || (pc & 3)) return 0;
	const uint32_t i = *(const uint32_t *)pc, f3 = (i >> 12) & 7, rs1 = (i >> 15) & 31, rd = (i >> 7) & 31;
	if ((i & 0x7F) == 0x03) {
		const uint8_t *p = (const uint8_t *)(x[rs1] + ((int32_t)i >> 20));
		uint32_t v;
		if (f3 == 2) v = p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
		else if (f3 == 1) v = (uint32_t)(int16_t)(p[0] | p[1] << 8);
		else if (f3 == 5) v = p[0] | p[1] << 8;
		else return 0;
		if (rd) x[rd] = v;
	} else if ((i & 0x7F) == 0x23) {
		uint8_t *p = (uint8_t *)(x[rs1] + (((int32_t)i >> 25) << 5 | rd));
		const uint32_t v = x[(i >> 20) & 31];
		if (f3 == 2) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }
		else if (f3 == 1) { p[0] = v; p[1] = v >> 8; }
		else return 0;
	} else return 0;
	next_misaligned_n++;
	uint32_t h = (pc >> 2) % SITES;
	for (int k = 0; k < 8; k++, h = (h + 1) % SITES)
		if (site[h].pc == pc || !site[h].n) { site[h].pc = pc; site[h].n++; break; }
	return 1;
}

void next_trap_start(void) { __asm__ volatile("csrw mtvec, %0" :: "r"(next_trap)); }

// the busiest places to the log, and the counts cleared
void next_misaligned_log(void)
{
	char t[80];
	for (int k = 0; k < 4; k++) {
		int best = -1;
		for (int h = 0; h < SITES; h++) if (site[h].n && (best < 0 || site[h].n > site[best].n)) best = h;
		if (best < 0 || site[best].n < 20) break;
		snprintf(t, sizeof(t), "Unaligned: %u at %05X", (unsigned)site[best].n, (unsigned)site[best].pc);
		ng_log(t);
		site[best].n = 0;
	}
	for (int h = 0; h < SITES; h++) site[h].n = site[h].pc = 0;
}
