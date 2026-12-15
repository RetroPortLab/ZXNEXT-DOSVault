// NEXTDOSVAULT: the Pi link test (v0.22), the first step towards the Pi
// memory pager.  The program for the Pi (pi/pilink.c, on the card as
// /nextdosvault/pilink.bin; before 0.37 beside the core) is typed into the Pi's serial console
// as base64 and started, as NEXTAmiga and NEXTMegaCD do it; then
// next/pi_link.v runs transfers of each kind and the page shows how fast
// they went, how many words came wrong, and the longest wait for one word.
//
// GPL-3.0
#include "lib.h"
#include "hw.h"
#include "osd.h"
#include "input.h"
#include "icons.h"
#include "fatfs/ff.h"
#include "pi.h"
#include "games.h"

// (0.37) in the games' folder, on either card; or where it was before, beside the core
static const char *const prog_at[] = { "0:" VAULT "/pilink.bin", "1:" VAULT "/pilink.bin", "0:/machines/nextdosvault/pilink.bin" };

// ---- the Pi's console (as NEXTAmiga's fw/pi_con.h)
static char    pc_tail[25];          // the Pi's last 24 characters
static uint8_t pc_seen, pc_esc, pc_gave_up;
static char    pc_step;

static void (*note)(const char *t);

static void pc_feed(int c)
{
	pc_seen = 1;
	if (c == 27) { pc_esc = 1; return; }                 // a terminal's escape sequences left out
	if (pc_esc) { if (c >= 64 && c != '[') pc_esc = 0; return; }
	if (c == '\r' || c == '\n') c = ' ';
	if (c < 32 || c > 126) c = '|';
	if (c == ' ' && pc_tail[23] == ' ') return;
	for (int i = 0; i < 23; i++) pc_tail[i] = pc_tail[i + 1];
	pc_tail[23] = (char)c;
}
static int  pc_rx(void) { uint32_t v = PI_RX; return (v & 0x100) ? (int)(v & 0xFF) : -1; }
static void pc_tx(uint8_t c) { while (PI_CON & 0x100) { int r = pc_rx(); if (r >= 0) pc_feed(r); } PI_CON = c; }
static void pc_puts(const char *s) { while (*s) pc_tx((uint8_t)*s++); }
// Esc (or a pad's second button) gives up
static int pc_abort(void)
{
	if (pc_gave_up) return 1;
	input_poll();
	int k = input_menu_key();
	if (k == MK_ESC || k == MK_BACK || (INPUTS & 0x2020)) pc_gave_up = 1;
	return pc_gave_up;
}

// the text a (1), b (2) or c (3) from the Pi; 0 if none came in time, -1 if the user gave up
static int pc_wait(const char *a, const char *b, const char *c, uint32_t ms)
{
	const char *p[3] = { a, b, c };
	uint8_t k[3] = { 0, 0, 0 };
	uint32_t t = millis();
	while (millis() - t < ms) {
		int ch = pc_rx();
		if (ch < 0) { if (pc_abort()) return -1; continue; }
		pc_feed(ch);
		for (int i = 0; i < 3; i++) if (p[i]) {
			if (ch == p[i][k[i]]) { if (!p[i][++k[i]]) return i + 1; }
			else k[i] = (ch == p[i][0]);
		}
	}
	return 0;
}
static void pc_flush(uint32_t ms) { pc_wait(0, 0, 0, ms); }

// the Pi's shell answers (logging in to AlpineNext as root / nextpi if it asks)
static int pc_ready(void)
{
	pc_step = 'P';
	for (int i = 0; i < 45 && (i < 20 || pc_seen); i++) {
		if (i == 1) note("Waiting for the Pi (Esc: stop)");
		pc_puts("\x03");
		pc_flush(150);
		if (pc_abort()) return 0;
		pc_puts("echo PI''RDY\r");                       // (the echo of the command has PI''RDY)
		int r = pc_wait("PIRDY", "assword:", "ogin:", 2000);
		if (r < 0) return 0;
		if (r == 1) { pc_flush(100); return 1; }
		for (int n = 0; r > 0 && n < 4; n++) {
			if (r == 2) { pc_puts("\r"); r = pc_wait("ogin:", 0, 0, 8000) == 1 ? 3 : 0; }
			if (r == 3) { int q = pc_wait("assword:", 0, 0, 700); if (q < 0) return 0; if (q == 1) r = 2; else break; }
		}
		if (r == 3) {
			pc_puts("root\r");
			if (pc_wait("assword:", 0, 0, 4000) < 0) return 0;
			pc_puts("nextpi\r");
			pc_flush(1500);
		}
	}
	return 0;
}

// the program from the card, typed in as base64, its length checked
static int pc_upload(void)
{
	static const char b64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	FIL f; UINT n; uint8_t in[57]; char line[80]; uint32_t bytes = 0;
	pc_step = 'F';
	int pa = 0;
	while (pa < 3 && f_open(&f, prog_at[pa], FA_READ) != FR_OK) pa++;
	if (pa == 3) { strlcpy_(pc_tail, "no pilink.bin on card", sizeof(pc_tail)); return 0; }
	pc_step = 'U';
	pc_puts("base64 -d >$D/dvpilink <<'DVPI'\r");
	pc_wait("\n", 0, 0, 1000);
	while (f_read(&f, in, sizeof(in), &n) == FR_OK && n) {
		char *o = line;
		bytes += n;
		for (UINT i = 0; i < n; i += 3) {
			uint32_t v = in[i] << 16 | (i + 1 < n ? in[i + 1] << 8 : 0) | (i + 2 < n ? in[i + 2] : 0);
			*o++ = b64[v >> 18]; *o++ = b64[(v >> 12) & 63];
			*o++ = i + 1 < n ? b64[(v >> 6) & 63] : '=';
			*o++ = i + 2 < n ? b64[v & 63] : '=';
		}
		*o++ = '\r'; *o = 0;
		pc_puts(line);
		if (pc_wait("\n", 0, 0, 500) < 0) { f_close(&f); return 0; }   // its echo: the line is in
	}
	f_close(&f);
	pc_puts("DVPI\r");
	pc_step = 'V';
	snprintf_(line, sizeof(line), "[ $(wc -c <$D/dvpilink) = %u ] && echo SZ''OK\r", (unsigned)bytes);
	pc_puts(line);
	return pc_wait("SZOK", 0, 0, 4000) == 1;
}

static int pc_prepare(void)
{
	for (int i = 0; i < 24; i++) pc_tail[i] = ' ';
	pc_tail[24] = 0;
	pc_seen = pc_esc = 0;
	while (pc_rx() >= 0) ;
	if (!pc_ready()) return 0;
	note("Setting up the Pi");
	pc_step = 'D';
	pc_puts("killall dvpilink anpiram 2>/dev/null; D=/tmp; [ -d /ram ] && D=/ram; echo D''OK\r");
	if (pc_wait("DOK", 0, 0, 4000) != 1) return 0;
	// real-time priority, with Linux's 5% taken as 0.5 ms in every 10 (as NEXTAmiga)
	pc_step = 'R';
	pc_puts("echo 9500 >/proc/sys/kernel/sched_rt_runtime_us; echo 10000 >/proc/sys/kernel/sched_rt_period_us\r");
	pc_puts("(rc-service tapeplayer stop) >/dev/null 2>&1 &\r");
	pc_puts("echo R''OK\r");
	if (pc_wait("ROK", 0, 0, 4000) != 1) return 0;
	note("Copying the test program to the Pi");
	if (!pc_upload() && (pc_abort() || pc_step == 'F' || !pc_upload())) return 0;
	return 1;
}

// The Pi's program started (its console taken for it): 1 if it announced
// itself.  The console is the firmware's afterwards.
static int start(void)
{
	PI_CTRL = 0x1993;                                    // console, link (not armed yet), timing as NEXTAmiga's
	delay_ms(20);
	pc_gave_up = 0;
	if (!(PI_CON & 0x200)) { pc_step = 0; return 0; }
	if (!pc_prepare()) return 0;
	note("Starting the program on the Pi");
	pc_puts("chmod 755 $D/dvpilink && $D/dvpilink\r");
	uint32_t t0 = millis();
	while (!(PI_CTRL & 2) && millis() - t0 < 3000) { int r = pc_rx(); if (r >= 0) pc_feed(r); }
	pc_step = 'S';
	return (PI_CTRL & 2) != 0;
}

// for a game that uses the pager: the program left running, the console let go
int pi_up(void (*say)(const char *))
{
	if (PI_CTRL & 2) return 1;                           // (running already)
	note = say;
	int ok = start();
	if (!ok) { pc_puts("\x03"); pc_flush(200); }
	PI_CTRL = ok ? 0x1992 : 0x1990;                      // the link stays on for the pager; the console is let go
	return ok;
}

// ---- the page
static uint8_t line_n;
static void draw(int l, const char *s, int st) { char b[34]; snprintf_(b, sizeof(b), " %s", s); osd_print(l, b, 0); osd_style(l, st); }
static void note_page(const char *t) { draw(15, t, ST_FOOT); osd_update(); }

// a run: mode 0 the core reads, 1 the Pi pushes (gap), 2 the core writes
static int run(const char *name, int mode, int gap, uint32_t words)
{
	char b[34];
	PI_RUN = words << 8 | gap << 2 | mode;
	uint32_t t0 = millis();
	while (PI_CTRL & 4) if (millis() - t0 > 30000) break;
	uint32_t clk = PI_CLK, done = PI_DONE, lw = PI_LONG, err = PI_ERR;
	int ok = !(PI_CTRL & 8) && done == words;
	if (!ok) snprintf_(b, sizeof(b), "%-9s no answer: %u of %u", name, (unsigned)done, (unsigned)words);
	else {
		uint32_t r = clk >= 100 ? done * 96u / (clk / 100u) : 0;   // MB/s x 100: words x 2 bytes x 48 MHz / clocks
		uint32_t bad = (err & 0xFFFF) + (err >> 16);
		snprintf_(b, sizeof(b), "%-9s%3u.%02u %5u %7uus", name, (unsigned)(r / 100), (unsigned)(r % 100),
		          (unsigned)(bad > 99999 ? 99999 : bad), (unsigned)((lw / 48) > 9999999 ? 9999999 : lw / 48));
		ok = !bad;
	}
	draw(line_n++, b, ok ? ST_BODY : ST_WARN);
	osd_update();
	return ok;
}

void pi_test(void)
{
	osd_clear();
	draw(0, "Pi link test", ST_TITLE);
	draw(1, "How fast the Pi's link is", ST_DIM);
	draw(2, "Run        MB/s Wrong  Longest", ST_DIM);
	line_n = 3;
	note = note_page;
	note("Looking for the Pi");
	int ok = 0;
	if (!start()) {
		char b[34];
		snprintf_(b, sizeof(b), "Pi (%c): %s", pc_step, pc_tail);
		draw(4, !pc_step ? "No Pi found (its serial line is low)" : pc_gave_up ? "Stopped" : pc_step == 'S' ? "The test program did not start"
		     : pc_seen ? "The Pi did not take the program" : "The Pi's console did not answer", ST_WARN);
		if (pc_step) draw(5, b, ST_DIM);
		goto done;
	}
	note("Testing...");
	run("Core read", 0, 0, 65536);
	run("Core wrt", 2, 0, 65536);
	ok = 1;
	static const uint8_t gaps[4] = { 0, 1, 2, 4 };
	for (int i = 0; i < 4; i++) {
		char n[10]; snprintf_(n, sizeof(n), "Push %u", gaps[i]);
		run(n, 1, gaps[i], 262144);
	}
	run("Big read", 0, 0, 1048576);
	run("Big push", 1, 2, 4194304);
done:
	pc_puts("\x03");                                     // the Pi's program ends
	pc_flush(300);
	PI_CTRL = 0x1990;                                    // the console and the pins let go
	note(ok ? "Done: Esc back (a photo helps)" : "Esc back");
	for (;;) {
		input_poll();
		int k = input_menu_key();
		if (k == MK_ESC || k == MK_BACK || k == MK_ENTER) break;
		if (INPUTS & 0x3030) { while (INPUTS & 0x3030) ; break; }
	}
}
