// NEXTDOSVAULT Pi link test: the program on the Next's Raspberry Pi Zero
// (v0.22, the first step towards the Pi memory pager).  The firmware types
// it into the Pi's serial console (AlpineNext or NextPi) as base64 and
// starts it; then the core's next/pi_link.v runs test transfers through the
// accelerator header and the menu shows how fast they went.
//
//   GPIO 0-13, 26-27  AD15:0, data (the side whose turn it is drives them)
//   GPIO 16-17        MODE from the FPGA: 0 it reads, 1 this program pushes,
//                     2 it writes, 3 report
//   GPIO 18-20        GAP from the FPGA: the wait between pushed words
//   GPIO 23           REQ from the FPGA, GPIO 24 ACK from here, GPIO 25 READY
//                     from here (high while this program runs)
//   GPIO 14, 15       the console: left alone
//
// A run: two steps with the word count (AD = count[15:0], then count[23:16]),
// then the words (see pi_link.v), then the report step, in which this
// program drives the number of wrong words it saw, and a last step in which
// it lets go of AD.  Word i is (i * 0x9E37 + 0x1234) & 0xFFFF.
//
// Ctrl-C (the firmware sends one when the test page closes) ends it; so do
// ten minutes without a step.
//
// GPL-3.0
#include <stdint.h>

static volatile uint32_t *gpio;
#define GPFSEL(n) gpio[n]
#define GPSET0    gpio[7]
#define GPCLR0    gpio[10]
#define GPLEV0    gpio[13]

#define AD_PINS  (0x00003FFFu | (3u << 26))
#define PIN_REQ  (1u << 23)
#define PIN_ACK  (1u << 24)
#define PIN_RDY  (1u << 25)

static long sys6(long n, long a, long b, long c, long d, long e, long f)
{
	register long r0 __asm__("r0") = a, r1 __asm__("r1") = b, r2 __asm__("r2") = c;
	register long r3 __asm__("r3") = d, r4 __asm__("r4") = e, r5 __asm__("r5") = f;
	register long r7 __asm__("r7") = n;
	__asm__ volatile("svc #0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r3), "r"(r4), "r"(r5), "r"(r7) : "memory");
	return r0;
}
#define SYS_exit         1
#define SYS_write        4
#define SYS_open         5
#define SYS_setpriority  97
#define SYS_mlockall     152
#define SYS_sched_setscheduler 156
#define SYS_mmap2        192
#define SYS_clock_gettime 263
#define SYS_rt_sigaction 174

static void say(const char *s) { long n = 0; while (s[n]) n++; sys6(SYS_write, 1, (long)s, n, 0, 0, 0); }

static uint32_t now_s(void)
{
	long ts[2];
	sys6(SYS_clock_gettime, 1 /* CLOCK_MONOTONIC */, (long)ts, 0, 0, 0, 0);
	return (uint32_t)ts[0];
}

static uint32_t f0, f1, f2;                      // the pin functions as found
static uint32_t f0_out, f1_out, f2_out, f0_in, f1_in, f2_in;
static uint32_t ack;                             // ACK as driven (0 or PIN_ACK)

static inline void ad_out(void) { GPFSEL(0) = f0_out; GPFSEL(1) = f1_out; GPFSEL(2) = f2_out; }
static inline void ad_in(void)  { GPFSEL(0) = f0_in;  GPFSEL(1) = f1_in;  GPFSEL(2) = f2_in; }
static inline uint32_t ad_pins(uint32_t v) { return (v & 0x3FFF) | ((v & 0xC000) << 12); }
static inline uint32_t ad_val(uint32_t l)  { return (l & 0x3FFF) | ((l >> 12) & 0xC000); }
static inline void ack_toggle(void) { ack ^= PIN_ACK; if (ack) GPSET0 = PIN_ACK; else GPCLR0 = PIN_ACK; }
static inline void put(uint32_t v) { uint32_t p = ad_pins(v); GPCLR0 = AD_PINS & ~p; GPSET0 = p; }

static volatile int stop;
static void on_sigint(int s) { (void)s; stop = 1; }

static void let_go(void)
{
	GPCLR0 = PIN_ACK | PIN_RDY;
	GPFSEL(0) = f0; GPFSEL(1) = f1; GPFSEL(2) = f2;
}

// the next step: REQ differs from ACK.  Returns the pin levels then, or 0
// when the program is to end.
static uint32_t idle_since;
static uint32_t wait_step(void)
{
	uint32_t l;
	for (;;) {
		for (int i = 0; i < 200000; i++) {
			l = GPLEV0;
			if (((l & PIN_REQ) ? PIN_ACK : 0) != ack) return l;
		}
		if (stop) return 0;
		uint32_t t = now_s();
		if (t - idle_since > 600) return 0;
	}
}

static const uint8_t gap_reads[8] = { 0, 1, 2, 3, 4, 6, 8, 12 };

int main(void)
{
	long fd = sys6(SYS_open, (long)"/dev/gpiomem", 02 | 04010000, 0, 0, 0, 0);
	long pg = 0;
	if (fd < 0) { fd = sys6(SYS_open, (long)"/dev/mem", 02 | 04010000, 0, 0, 0, 0); pg = 0x20200000 >> 12; }
	if (fd < 0) { say("PILINK fail: no gpiomem\n"); return 1; }
	long p = sys6(SYS_mmap2, 0, 4096, 3, 1, fd, pg);
	if ((unsigned long)p >= (unsigned long)-4096) { say("PILINK fail: no map\n"); return 1; }
	gpio = (volatile uint32_t *)p;

	// Ctrl-C: end cleanly (sa_handler, flags SA_RESTORER-less: the kernel's own return)
	static long sa[5];
	sa[0] = (long)on_sigint; sa[1] = 0; sa[2] = 0; sa[3] = 0;
	sys6(SYS_rt_sigaction, 2 /* SIGINT */, (long)sa, 0, 8, 0, 0);
	sys6(SYS_setpriority, 0, 0, -20, 0, 0, 0);
	sys6(SYS_mlockall, 3, 0, 0, 0, 0, 0);
	static int prio = 50;
	sys6(SYS_sched_setscheduler, 0, 1 /* SCHED_FIFO */, (long)&prio, 0, 0, 0);

	// AD: input or output; ACK (24) and READY (25) outputs; MODE, GAP, REQ
	// inputs; 14, 15 (the console), 21, 22 and 28, 29 stay as they are
	f0 = GPFSEL(0); f1 = GPFSEL(1); f2 = GPFSEL(2);
	f0_out = 0x09249249;                                   f0_in = 0;
	f1_out = (f1 & 0x0003F000u) | 0x00000249u;            // 10-13 out; 14, 15 kept; 16-19 in
	f1_in  = (f1 & 0x0003F000u);
	// GPIO 20 in, 21, 22 kept, 23 in, 24, 25 out, 26, 27 out (AD), 28, 29 kept
	f2_out = (f2 & (0x3Fu << 3 | 0x3Fu << 24)) | (1u << 12) | (1u << 15) | (1u << 18) | (1u << 21);
	f2_in  = (f2 & (0x3Fu << 3 | 0x3Fu << 24)) | (1u << 12) | (1u << 15);
	GPCLR0 = AD_PINS | PIN_ACK | PIN_RDY;
	ad_in();
	ack = 0;

	// announce: eight pulses on READY, then high (pi_link.v arms on that)
	for (int k = 0; k < 8; k++) {
		GPSET0 = PIN_RDY; for (int i = 0; i < 400; i++) (void)GPLEV0;
		GPCLR0 = PIN_RDY; for (int i = 0; i < 400; i++) (void)GPLEV0;
	}
	// ACK follows REQ before READY goes high: the core starts its REQ alike
	if (GPLEV0 & PIN_REQ) { ack = PIN_ACK; GPSET0 = PIN_ACK; }
	GPSET0 = PIN_RDY;
	say("PILINK ready\n");

	idle_since = now_s();
	for (;;) {
		uint32_t l = wait_step(); if (!l) break;
		uint32_t n = ad_val(l);
		ack_toggle();
		l = wait_step(); if (!l) break;
		n |= (ad_val(l) & 0xFF) << 16;
		uint32_t mode = (l >> 16) & 3, gap = gap_reads[(l >> 18) & 7];
		ack_toggle();
		uint32_t w = 0x1234, bad = 0;
		if (mode == 0) {
			for (uint32_t i = 0; i < n; i++) {
				if (!wait_step()) goto out;
				if (!i) ad_out();
				uint32_t pv = ad_pins(w);
				// the data and ACK together: the core waits before it takes the data
				ack ^= PIN_ACK;
				GPCLR0 = (AD_PINS & ~pv) | (ack ? 0 : PIN_ACK);
				GPSET0 = pv | ack;
				w = (w + 0x9E37) & 0xFFFF;
			}
		}
		else if (mode == 1) {
			if (!wait_step()) goto out;
			ad_out();
			for (uint32_t i = 0; i < n; i++) {
				put(w);
				for (uint32_t k = 0; k < gap; k++) (void)GPLEV0;
				ack_toggle();
				for (uint32_t k = 0; k < gap; k++) (void)GPLEV0;
				w = (w + 0x9E37) & 0xFFFF;
			}
		}
		else if (mode == 2) {
			for (uint32_t i = 0; i < n; i++) {
				l = wait_step(); if (!l) goto out;
				if (ad_val(l) != w) bad++;
				ack_toggle();
				w = (w + 0x9E37) & 0xFFFF;
			}
		}
		// the report: MODE 3 and REQ != ACK
		for (;;) {
			l = wait_step(); if (!l) goto out;
			if (((l >> 16) & 3) == 3) break;
		}
		ad_out();
		put(bad > 0xFFFF ? 0xFFFF : bad);
		ack_toggle();
		if (!wait_step()) goto out;
		ad_in();
		ack_toggle();
		idle_since = now_s();
	}
out:
	ad_in();
	let_go();
	say("PILINK end\n");
	return 0;
}

__attribute__((naked, noreturn)) void _start(void)
{
	__asm__ volatile("bl main\n" "mov r7, #1\n" "svc #0\n");
}
