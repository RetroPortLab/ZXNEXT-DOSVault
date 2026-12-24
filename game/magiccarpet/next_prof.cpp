// NEXT: -Os
// NEXTDOSVAULT: the profiler (EXTEND + 0).  Where the processor is at each
// sound and music interrupt, counted per 64 bytes of program; the key again
// writes prof.bin to the saves folder (sim/hwprof.py reads it, with the elf).
// GPL-3.0 or later
#include <stdio.h>
#include <string.h>
extern "C" {
#include "ngame.h"
}
#include "next_mc.h"

#define PROF_SHIFT 6
#define PROF_SPAN  0x100000
#define PROF_BINS  (PROF_SPAN >> PROF_SHIFT)
static uint16_t *_prof;
static volatile uint32_t _on, _n, _other;
static uint32_t _us;

void prof_sample(void)
{
	if (!_on) return;
	const uint32_t pc = ng_irq_pc;
	if (pc < PROF_SPAN && _prof[pc >> PROF_SHIFT] != 0xFFFF) ++_prof[pc >> PROF_SHIFT];
	else ++_other;
	++_n;
}

void prof_toggle(const char *saves)
{
	if (!_on) {
		if (!_prof) _prof = new uint16_t[PROF_BINS];
		memset(_prof, 0, PROF_BINS * 2);
		_n = _other = 0;
		_us = NG_US;
		_on = 1;
		ng_log("Profile: on (EXTEND + 0 again to stop)");
		return;
	}
	_on = 0;
	uint32_t hdr[8], sum = 0;
	for (uint32_t *w = (uint32_t *)0x800; w < (uint32_t *)0x60000; ++w) sum = sum * 31 + *w;     // which build
	hdr[0] = 0x4650514E; hdr[1] = 2; hdr[2] = PROF_SHIFT; hdr[3] = PROF_BINS;
	hdr[4] = _n; hdr[5] = _other; hdr[6] = sum; hdr[7] = NG_US - _us;
	char path[200], msg[80];
	snprintf(path, sizeof(path), "%s/prof.bin", saves);
	const int h = ng_open(path, NG_WR);
	if (h >= 0) {
		ng_write(h, 0, hdr, sizeof(hdr));
		ng_write(h, sizeof(hdr), _prof, PROF_BINS * 2);
		ng_close(h);
		snprintf(msg, sizeof(msg), "Profile: %u samples in saves/prof.bin", (unsigned)_n);
	} else snprintf(msg, sizeof(msg), "Profile: could not write %s", path);
	ng_log(msg);
}
