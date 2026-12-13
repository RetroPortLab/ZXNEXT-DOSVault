// NEXTDOSVAULT's hardware test: a program for the game CPU that tries the machine
// a game uses: the SRAM (all that is free of it), the speed of the CPU and
// its memory, the picture and palette, the input, the music chip, the sound
// effects and the files.  Results are on the screen; a moving bar shows the
// picture's 60 Hz.
//
// GPL-2.0 or later
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "../lib/ngame.h"
#include "../../fw/font.h"

static uint8_t scr[NG_W * NG_H] __attribute__((aligned(32)));
extern char __heap_start[], __heap_end[];

static void text(int x, int y, int col, const char *s)
{
	for (; *s; s++, x += 8) {
		const uint8_t *g = charfont[(*s & 127) < 32 ? 0 : (*s & 127) - 32];
		for (int r = 0; r < 8; r++) for (int c = 0; c < 8; c++)
			scr[(y + r) * NG_W + x + c] = (g[c] >> r) & 1 ? col : 0;
	}
}

static void palette(void)
{
	uint8_t p[768];
	for (int i = 0; i < 256; i++) {
		int h = (i >> 5) & 7, l = (i & 31) * 255 / 31;       // eight ramps of 32
		p[i * 3]     = (h == 0 || h & 1) ? l : 0;
		p[i * 3 + 1] = (h == 0 || h & 2) ? l : 0;
		p[i * 3 + 2] = (h == 0 || h & 4) ? l : 0;
	}
	ng_palette(p);
}

static uint32_t mem_test(void)
{
	// the free SRAM, past the cache: each word its own address's pattern,
	// then each the other way round
	volatile uint32_t *a = NG_UNCACHED(__heap_start), *b = NG_UNCACHED(__heap_end);
	uint32_t bad = 0;
#ifdef SIM
	b = a + 256;
#endif
	for (int inv = 0; inv < 2; inv++) {
		for (volatile uint32_t *p = a; p < b; p++) *p = ((uint32_t)p * 0x9E3779B1u) ^ (inv ? 0xFFFFFFFFu : 0);
		for (volatile uint32_t *p = a; p < b; p++) if (*p != (((uint32_t)p * 0x9E3779B1u) ^ (inv ? 0xFFFFFFFFu : 0))) bad++;
	}
	// single bytes and halves
	volatile uint8_t *c = NG_UNCACHED(__heap_start);
	for (int i = 0; i < 64; i++) c[i] = i * 7;
	*(volatile uint16_t *)(c + 10) = 0xBEEF;
	for (int i = 0; i < 64; i++) if (c[i] != (uint8_t)(i == 10 ? 0xEF : i == 11 ? 0xBE : i * 7)) bad++;
	return bad;
}

static uint32_t speed_read(void)          // KB/s through the cache
{
	volatile uint32_t *p = (volatile uint32_t *)__heap_start;
	uint32_t t = NG_US, n = 65536;
#ifdef SIM
	n = 2048;
#endif
	for (uint32_t i = 0; i < n; i += 4) (void)p[i >> 2];
	t = NG_US - t;
	return t ? n * 1000 / t * 1000 / 1024 : 0;
}

static uint32_t speed_cpu(void)           // loops of four instructions, in thousands a second
{
	uint32_t t = NG_US, n = 400000;
#ifdef SIM
	n = 1000;
#endif
	uint32_t k = n, x = 1;
	__asm__ volatile("1: mul %1, %1, %2\n xor %1, %1, %0\n addi %0, %0, -1\n bnez %0, 1b" : "+r"(k), "+r"(x) : "r"(n));
	t = NG_US - t;
	return t ? n * 1000 / t : 0;
}

// a plain two-operator note on OPL voice 0 and a fifth on voice 1
static void note(int v, int fnum, int on)
{
	static const uint8_t op[2] = { 0, 1 };
	int m = op[v];
	ng_opl(0x20 + m, 0x21); ng_opl(0x23 + m, 0x21);
	ng_opl(0x40 + m, 0x1A); ng_opl(0x43 + m, 0x04);
	ng_opl(0x60 + m, 0xF3); ng_opl(0x63 + m, 0xF3);
	ng_opl(0x80 + m, 0x55); ng_opl(0x83 + m, 0x55);
	ng_opl(0xC0 + v, 0x06);
	ng_opl(0xA0 + v, fnum & 255);
	ng_opl(0xB0 + v, (on ? 0x20 : 0) | (4 << 2) | (fnum >> 8));
}

static volatile int ticks;
static void irq(uint32_t cause) { if (cause == 7) { NG_TIMER_ACK = 1; ticks++; } }

int main(void)
{
	char b[48];
	int y = 8;
	palette();
	memset(scr, 0, sizeof(scr));
	for (int i = 0; i < 256; i++) for (int r = 0; r < 24; r++) scr[(168 + r) * NG_W + 32 + i] = i;
	text(8, y, 31, "NEXTDOSVAULT hardware test"); y += 16;
	ng_show(scr, 1);

	uint32_t bad = mem_test();
	uint32_t kb = (__heap_end - __heap_start) >> 10;
	if (bad) snprintf(b, sizeof(b), "SRAM: %u words wrong", (unsigned)bad); else snprintf(b, sizeof(b), "SRAM: %u KB free, all good", (unsigned)kb);
	text(8, y, bad ? 63 : 95, b); y += 10;
	snprintf(b, sizeof(b), "Memory: %u KB/s", (unsigned)speed_read()); text(8, y, 31, b); y += 10;
	snprintf(b, sizeof(b), "CPU: %u thousand loops/s", (unsigned)speed_cpu()); text(8, y, 31, b); y += 10;

	ng_irq = irq;
	NG_TIMER = 1000;
	ng_irq_on(1 << 7);
	uint32_t t = NG_MS;
#ifdef SIM
	while (NG_MS - t < 3) ;
	snprintf(b, sizeof(b), "Timer: %d", ticks);
#else
	while (NG_MS - t < 100) ;
	snprintf(b, sizeof(b), "Timer: %d ticks in 100 ms", ticks);
#endif
	text(8, y, 31, b); y += 10;

	int h = ng_open("/nextdosvault/hwtest.tmp", NG_WR), ok = 0;
	if (h >= 0) {
		for (int i = 0; i < 600; i++) ((uint8_t *)__heap_start)[i] = i * 5;
		ok = ng_write(h, 0, __heap_start, 600) == 600;
		ng_close(h);
		h = ng_open("/nextdosvault/hwtest.tmp", NG_RD);
		memset(__heap_start, 0, 601);
		ok = ok && h >= 0 && ng_size(h) == 600 && ng_read(h, 1, __heap_start + 1, 599) == 599;
		for (int i = 1; i < 600; i++) if (((uint8_t *)__heap_start)[i] != (uint8_t)(i * 5)) ok = 0;
		if (h >= 0) ng_close(h);
		ng_delete("/nextdosvault/hwtest.tmp");
	}
	snprintf(b, sizeof(b), "Files: %s", ok ? "good" : h < 0 ? "can't open" : "wrong"); text(8, y, ok ? 95 : 63, b); y += 14;
	ng_log(b);
#ifdef SIM
	ng_show(scr, 0);
	ng_exit(bad || !ok || ticks < 2 ? "FAIL" : "PASS");
#endif
	text(8, y, 31, "Fire: a note and an effect"); y += 10;
	text(8, y, 31, "Keys, pads and mouse show here:"); y += 12;

	ng_opl(0x01, 0x20);
	ng_pcm_rate(11025);
	int held = 0, left = 0, ph = 0, x = 0;
	uint32_t f0 = NG_VBLANK >> 1;
	for (;;) {
		ng_event e;
		while (ng_event_get(&e)) {
			int down = 0;
			if (e.type == NG_EV_KEY)   { snprintf(b, sizeof(b), "Key %02X %s             ", e.code, e.down ? "down" : "up"); down = e.down; }
			if (e.type == NG_EV_MOUSE) snprintf(b, sizeof(b), "Mouse %4d %4d buttons %d  ", e.dx, e.dy, e.buttons);
			if (e.type == NG_EV_PAD)   { snprintf(b, sizeof(b), "Pad %d: %03X            ", e.buttons + 1, e.pad); down = (e.pad & 0xFF0) != 0; }
			text(8, y, 159, b);
			if (down && !held) { note(0, 0x202, 1); note(1, 0x303, 1); left = 4000; }
			if (!down && held && e.type != NG_EV_MOUSE) { note(0, 0x202, 0); note(1, 0x303, 0); }
			if (e.type != NG_EV_MOUSE) held = down;
		}
		// the effect: a falling square wave, from left to right
		while (ng_pcm_waiting() < 600) {
			int v = 0;
			if (left) { ph += 40 + left / 16; v = (ph & 4096) ? left * 2 : -left * 2; left--; }
			ng_pcm(v * left / 4000, v * (4000 - left) / 4000);
		}
		for (int r = 0; r < 6; r++) scr[(156 + r) * NG_W + x] = 0;
		x = (x + 1) % NG_W;
		for (int r = 0; r < 6; r++) scr[(156 + r) * NG_W + x] = 31;
		ng_show(scr, 1);
		while ((NG_VBLANK >> 1) == f0) ;
		f0 = NG_VBLANK >> 1;
	}
}
