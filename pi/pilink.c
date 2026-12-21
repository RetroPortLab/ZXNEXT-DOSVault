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
// v0.23: also the Pi memory pager's page store, 64 MB of the Pi's memory in
// 4 KB pages (next/pi_pager.v asks for them).  GAP 7 marks a page step:
//   MODE 1 (push), count = page: this program pushes the page's 2048 words
//          and a checksum word, then the report (0).
//   MODE 2 (core writes), count = page: the core writes 2048 words and a
//          checksum; the report is 0 if the checksum was right (the page is
//          kept), else 1 (it is not).
//   MODE 0 (core reads), count 0: the store is cleared; the report is the
//          store's size in 64 KB.
// checksum = 0x5AA5 + page + the sum of the words, 16 bits.
//
// v0.53: GAP 6 MODE 0 is a ring (next/pi_pager.v register 7): count = the
// number of words of Fade to Black's 3D maths batch at 60 MB in the store;
// this program works it out (game/fadeblack/geo_pi.h, the results at 61 MB)
// and the report is how many 4 KB pages of results there are.  A ring with 0
// is answered 0x4753 (GEO_HELLO) if this program can (the Pi's FPU is there).
//
// The overlap (Fade to Black, still 0.53): the ring's [23:22] (geo_pi.h): 1
// starts a batch ([21] which of two) and is answered at once; the batch is then
// worked out here while the pager's steps are still answered (pi_service,
// between polygons); 2 waits for it (its report held until it is done).
//
// v0.61: streamed page outs (next/pi_pager.v): this program says it takes
// them with bit 15 of the clear's report; a page out whose count's second step
// has AD bit 15 set comes without ACKs.  Per word the core takes VALID (GPIO 20)
// low, puts the word on AD and its number [2:0] on GPIO 19, 18, 23, then takes
// VALID high for a while: each new number read with VALID high is a word.  A
// number skipped, a count not 2049 or a bad checksum: the report is 1 and the
// core sends the page again, slower.  MODE 3 ends it.
//
// Ctrl-C (the firmware sends one when the test page closes) ends it; so do
// ten minutes without a step, unless the pager has used the store.
//
// Built with the FPU (hard float); the 3D maths is the only code that uses it.
//
// GPL-3.0
#include <stdint.h>
#include <stddef.h>

// what the compiler may call for copies (no C library here)
void *memcpy(void *d, const void *s, size_t n) { uint8_t *a = d; const uint8_t *b = s; while (n--) *a++ = *b++; return d; }
void *memset(void *d, int c, size_t n) { uint8_t *a = d; while (n--) *a++ = (uint8_t)c; return d; }
void *memmove(void *d, const void *s, size_t n) { uint8_t *a = d; const uint8_t *b = s; if (a < b) while (n--) *a++ = *b++; else while (n--) a[n] = b[n]; return d; }
void __aeabi_memcpy(void *d, const void *s, size_t n) { memcpy(d, s, n); }
void __aeabi_memcpy4(void *d, const void *s, size_t n) { memcpy(d, s, n); }
void __aeabi_memcpy8(void *d, const void *s, size_t n) { memcpy(d, s, n); }
void __aeabi_memmove(void *d, const void *s, size_t n) { memmove(d, s, n); }
void __aeabi_memmove4(void *d, const void *s, size_t n) { memmove(d, s, n); }
void __aeabi_memset(void *d, size_t n, int c) { memset(d, c, n); }
void __aeabi_memset4(void *d, size_t n, int c) { memset(d, c, n); }
void __aeabi_memclr(void *d, size_t n) { memset(d, 0, n); }
void __aeabi_memclr4(void *d, size_t n) { memset(d, 0, n); }
void __aeabi_memclr8(void *d, size_t n) { memset(d, 0, n); }

static void pi_service(void);
#define GEO_SERVICE() pi_service()
#define GEO_PI_RUN
#include "../game/fadeblack/geo_pi.h"
#include "../game/tombraider/tr_pi.h"       // (0.59: Tomb Raider's 3D maths, the same ring)
static int has_fpu;                              // (the kernel says the VFP is there: AT_HWCAP)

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

#define STORE_PAGES 16384u                       // 64 MB
static uint16_t *store;
static uint32_t store_pages;
static int paged;                                // the pager has used the store: no idle end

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
		if (t - idle_since > 600 && !paged) return 0;
	}
}

static const uint8_t gap_reads[8] = { 0, 1, 2, 3, 4, 6, 8, 12 };

static uint32_t job_on, job_n, job_buf, job_ans, wait_held, quit;  // (the overlap: the batch started)
static int report(uint32_t bad);
// the report: MODE 3 and REQ != ACK; then the last step
static int report(uint32_t bad)
{
	uint32_t l;
	for (;;) {
		l = wait_step(); if (!l) return 0;
		if (((l >> 16) & 3) == 3) break;
	}
	ad_out();
	put(bad > 0xFFFF ? 0xFFFF : bad);   // (a page step's report too)
	ack_toggle();
	if (!wait_step()) return 0;
	ad_in();
	ack_toggle();
	return 1;
}

// one run of steps, its first step's pin levels l; 0: the program is to end
static int transact(uint32_t l)
{
	uint32_t n = ad_val(l);
	ack_toggle();
	l = wait_step(); if (!l) return 0;
	n |= (ad_val(l) & 0xFF) << 16;
	const uint32_t streamed = (l >> 27) & 1;    // (0.61: AD bit 15)
	uint32_t mode = (l >> 16) & 3, gap = ((l >> 18) & 7) == 7 ? 0xFF : gap_reads[(l >> 18) & 7];
	ack_toggle();
	uint32_t w = 0x1234, bad = 0;
	if (((l >> 18) & 7) == 6 && mode == 0) {
		// a ring: the 3D maths (or, with 0, whether this program does it)
		const uint32_t op = n >> 22 & 3, buf = n >> 21 & 1, words = n & 0xFFFF;
		paged = 1;
		if (!store || !has_fpu) bad = n ? GEO_ANSWER_BAD : 0;
		else if (op == 3) bad = words == TR_ASK ? TR_HELLO : GEO_OVERLAP54;
		else if (op == 2) {
			if (job_on) { wait_held = 1; return 1; }   // (the report when the batch is done)
			bad = job_ans;
		}
		else if (op == 1) {
			bad = geo_pi_check((uint8_t *)store, store_pages * 4096 - 1, words, buf);
			if (!bad && !job_on) { job_on = 1; job_n = words; job_buf = buf; job_ans = GEO_ANSWER_BAD; bad = GEO_STARTED; }
			else if (!bad) bad = GEO_ANSWER_BAD;         // (one at a time)
		}
		else if (!n) bad = GEO_HELLO;
		else if (job_on) bad = GEO_ANSWER_BAD;          // (not while one is worked out)
		else bad = pi_run((uint8_t *)store, store_pages * 4096 - 1, n, 0);
	}
	else if (gap == 0xFF) {
		// a page step (GAP 7)
		uint32_t pg = n, sum = 0x5AA5 + pg;
		uint16_t *pw = store + (pg & (store_pages - 1)) * 2048;   // (store_pages: a power of two)
		paged = 1;
		if (mode == 0) {
			for (uint32_t i = 0; i < store_pages * 2048; i++) store[i] = 0;
			// the report: the size in 64 KB.  (0.63) Streamed page outs are NOT offered (bit 15):
			// on a real Next the pins need far longer to settle than the stream gave them
			// (0.61 HW: nearly every streamed page failed, and some wrong ones passed the checksum)
			bad = store_pages >> 4;
		}
		else if (mode == 1) {
			if (!wait_step()) return 0;
			ad_out();
			for (uint32_t i = 0; i < 2049; i++) {
				uint32_t v = i < 2048 ? (store ? pw[i] : 0) : (sum & 0xFFFF);
				sum += v;
				put(v);
				ack_toggle();
			}
		}
		else if (mode == 2 && streamed) {
			// (0.61) streamed: VALID low first (GAP 7 was showing)
			static uint16_t sbuf[2049 + 8];
			uint32_t last = 7, cnt = 0, skip = 0;
			do l = GPLEV0; while ((l & (1u << 20)) && ((l >> 16) & 3) == 2);
			for (;;) {
				l = GPLEV0;
				if ((l & (3u << 16)) != (2u << 16)) break;
				if (!(l & (1u << 20))) continue;
				const uint32_t c = ((l >> 17) & 6) | ((l >> 23) & 1);
				if (c == last) continue;
				const uint32_t d = (c - last) & 7;
				skip |= d != 1;
				cnt += d; last = c;
				if (cnt <= 2049) sbuf[cnt - 1] = ad_val(l);
			}
			if (((l >> 16) & 3) != 3) return 1;        // the pager gave up: no report
			if (skip || cnt != 2049) bad = 1;
			else {
				for (uint32_t i = 0; i < 2048; i++) sum += sbuf[i];
				bad = (sum & 0xFFFF) != sbuf[2048];
				if (!bad && store) for (int i = 0; i < 2048; i++) pw[i] = sbuf[i];
			}
		}
		else if (mode == 2) {
			static uint16_t buf[2048];
			for (uint32_t i = 0; i < 2049; i++) {
				l = wait_step(); if (!l) return 0;
				uint32_t v = ad_val(l);
				if (i < 2048) { buf[i] = v; sum += v; }
				else bad = ((sum & 0xFFFF) != v);
				ack_toggle();
			}
			if (!bad && store) for (int i = 0; i < 2048; i++) pw[i] = buf[i];
		}
	}
	else if (mode == 0) {
		for (uint32_t i = 0; i < n; i++) {
			if (!wait_step()) return 0;
			if (!i) ad_out();
			// the word first, then ACK in a write of its own: a pause
			// between the two must not show the core an old word
			put(w);
			ack_toggle();
			w = (w + 0x9E37) & 0xFFFF;
		}
	}
	else if (mode == 1) {
		if (!wait_step()) return 0;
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
			l = wait_step(); if (!l) return 0;
			if (ad_val(l) != w) bad++;
			ack_toggle();
			w = (w + 0x9E37) & 0xFFFF;
		}
	}
	return report(bad);
}

// (the overlap) while a batch is worked out: a step waiting is answered
static void pi_service(void)
{
	if (wait_held || quit) return;
	const uint32_t l = GPLEV0;
	if (((l & PIN_REQ) ? PIN_ACK : 0) == ack) return;
	if (!transact(l)) quit = 1;
	idle_since = now_s();
}

int main(uint32_t *sp)
{
	// the aux vector, after the arguments and the environment: AT_HWCAP (16), HWCAP_VFP (64)
	{
		uint32_t *p = sp + 1 + sp[0] + 1;
		while (*p) p++;
		for (p++; p[0]; p += 2) if (p[0] == 16) has_fpu = (p[1] & 64) != 0;
	}
	long fd = sys6(SYS_open, (long)"/dev/gpiomem", 02 | 04010000, 0, 0, 0, 0);
	long pg = 0;
	if (fd < 0) { fd = sys6(SYS_open, (long)"/dev/mem", 02 | 04010000, 0, 0, 0, 0); pg = 0x20200000 >> 12; }
	if (fd < 0) { say("PILINK fail: no gpiomem\n"); return 1; }
	long p = sys6(SYS_mmap2, 0, 4096, 3, 1, fd, pg);
	if ((unsigned long)p >= (unsigned long)-4096) { say("PILINK fail: no map\n"); return 1; }
	gpio = (volatile uint32_t *)p;
	// the page store (anonymous memory: it starts as zeros); less if 64 MB is not to be had
	for (store_pages = STORE_PAGES; store_pages >= 256; store_pages >>= 1) {
		long m = sys6(SYS_mmap2, 0, store_pages * 4096, 3, 0x22 /* MAP_PRIVATE | MAP_ANONYMOUS */, -1, 0);
		if ((unsigned long)m < (unsigned long)-4096) { store = (uint16_t *)m; break; }
	}
	if (!store) store_pages = 0;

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
		if (quit) break;
		if (job_on) {
			job_ans = pi_run((uint8_t *)store, store_pages * 4096 - 1, job_n, job_buf);
			job_on = 0;
			if (quit) break;
			if (wait_held) { wait_held = 0; if (!report(job_ans)) break; }
			idle_since = now_s();
			continue;
		}
		uint32_t l = wait_step(); if (!l) break;
		if (!transact(l)) break;
		idle_since = now_s();
	}
	ad_in();
	let_go();
	say("PILINK end\n");
	return 0;
}

__attribute__((naked, noreturn)) void _start(void)
{
	__asm__ volatile("mov r0, sp\n" "bl main\n" "mov r7, #1\n" "svc #0\n");
}
