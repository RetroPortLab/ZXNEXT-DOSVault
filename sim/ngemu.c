// NEXTDOSVAULT: runs a game program on the PC, as fast as the Next would or
// faster: the game CPU (RV32IM, with its caches' and the SRAM's time
// estimated), next/game_sys.v's registers, and the files from a folder.
//
//   ngemu game.bin folder out seconds [key=value ...] [-s script] [-p every_ms] [-S settings]
//
// folder stands for the card's /doom; out is where pictures (raw: 64000
// colour numbers and 768 palette bytes), opl.txt and pcm.raw go.
// script lines: "ms key code" (a tap), "ms down code", "ms up code",
// "ms mouse dx dy buttons", "ms pad mask", "ms shot name", "ms settings value",
// "ms poke address word"
//
// There is a WiFi module too, with the AT commands game/net/net_esp.c uses, and
// real UDP behind it: its link to a server works (NG_ESPLOG=1 shows the lines;
// NG_ESP=none, off, left (in the middle of a packet), fast (at 460800 baud);
// NG_LOSS=5 loses that many packets in a hundred).  Time is then the PC's.
//
//   gcc -O2 -o ngemu.exe ngemu.c -lws2_32 -lwinmm
// GPL-2.0 or later
#include <stdint.h>
#include <stdio.h>
#include <sys/stat.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#else
// (the same on Linux:  gcc -O2 -o ngemu ngemu.c -lm)
#include <time.h>
#include <unistd.h>
#include <fcntl.h>
#include <netdb.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <netinet/in.h>
typedef int SOCKET;
typedef unsigned long u_long;
typedef unsigned short u_short;
typedef struct { int x; } WSADATA;
typedef union { long long QuadPart; } LARGE_INTEGER;
#define INVALID_SOCKET (-1)
#define closesocket close
#define ioctlsocket ioctl
#define WSAStartup(a, b) 0
static void QueryPerformanceCounter(LARGE_INTEGER *t) { struct timespec s; clock_gettime(CLOCK_MONOTONIC, &s); t->QuadPart = s.tv_sec * 1000000000ll + s.tv_nsec; }
static void QueryPerformanceFrequency(LARGE_INTEGER *f) { f->QuadPart = 1000000000ll; }
#define timeBeginPeriod(n)
#define Sleep(ms) usleep((ms) * 1000)
#endif

#define MEM (4u << 20)
static uint8_t ram[MEM + 8], fb[65536];
static uint32_t pal[256];
static uint32_t x[32], pc;
static uint32_t fr[32], fcsr;               // the FPU's (RV32F) registers, as bits

// the Pi memory pager's window (next/pi_pager.v): 64 MB at 0x0100_0000, with
// the misses' time, as measured on the Next (v0.23): a page in 0.2 ms, and 1 ms
// more when the page it replaces must be written back first (NG_PI=1: the Pi is there)
#define PG_BASE 0x01000000u
#define PG_SIZE (64u << 20)
static uint8_t *paged;
static uint32_t pg_sets, pg_tag[256][4], pg_age[256][4], pg_dirty[256][4], pg_tick, pg_in, pg_out;
static uint64_t pg_held;
static int pg_plru = -1; static FILE *pg_dlog; static uint8_t pg_tree[256];
static int pi_there;
static uint32_t *pg_hist, pg_inh[256];
static uint32_t pg_bell;                          // (0.53) the last ring's answer            // (NG_PGHIST=1: the pages written back and read in, by 256 KB of the window)
static inline int mem_ok(uint32_t a) { a &= 0x7FFFFFFF; return a < MEM || (a - PG_BASE) < PG_SIZE; }
static inline uint8_t *mp(uint32_t a) { a &= 0x7FFFFFFF; return a < MEM ? ram + a : paged + ((a - PG_BASE) & (PG_SIZE - 1)); }
static uint64_t clk;
static void pg_touch(uint32_t a, int wr)
{
	uint32_t page = ((a & 0x7FFFFFFF) - PG_BASE) >> 12, set, w, old = 0;
	if (!pg_sets) return;
	if (pg_plru < 0) pg_plru = getenv("NG_PLRU") && atoi(getenv("NG_PLRU"));
	set = page % pg_sets;
	for (w = 0; w < 4; w++) if (pg_tag[set][w] == page + 1) break;
	if (w == 4) {
		for (int i = 1; i < 4; i++) if (pg_age[set][i] < pg_age[set][old]) old = i;
		if (pg_plru) {                          // (NG_PLRU=1) next/pi_pager.v's tree: a free way first, else the tree's
			uint32_t b = pg_tree[set];
			old = 4;
			for (int i = 0; i < 4; i++) if (!pg_tag[set][i]) { old = i; break; }
			if (old == 4) old = b & 1 ? 2 | (b >> 2 & 1) : (b >> 1 & 1);
		}
		w = old;
		static int64_t cin = -1, cout = -1;     // (NG_PGIN / NG_PGOUT: a page in / written back, us)
		if (cin < 0) { cin = getenv("NG_PGIN") ? atoi(getenv("NG_PGIN")) * 96 : 19200; cout = getenv("NG_PGOUT") ? atoi(getenv("NG_PGOUT")) * 96 : 96000; }
		uint64_t c = cin;                       // a page in: 0.2 ms
		if (pg_dirty[set][w]) { c += cout; pg_out++; if (pg_hist) pg_hist[(pg_tag[set][w] - 1) >> 6]++; }
		if (pg_hist) pg_inh[page >> 6]++;
		pg_in++; pg_held += c; clk += c;
		pg_tag[set][w] = page + 1; pg_dirty[set][w] = 0;
	}
	pg_age[set][w] = ++pg_tick;
	if (pg_plru) { uint32_t b = pg_tree[set]; pg_tree[set] = w & 2 ? (!(w & 1)) << 2 | (b & 2) : (b & 4) | (!(w & 1)) << 1 | 1; }
	if (wr && !pg_dirty[set][w] && pg_dlog) fprintf(pg_dlog, "%x %x %u\n", pc, page, (unsigned)(clk / 96000));   // (NG_DIRTYLOG=file: what makes pages dirty)
	if (wr) pg_dirty[set][w] = 1;
}
// (0.53) register 7: a page sent to the Pi now, a page let go, or the Pi rung:
// its program does Fade to Black's 3D maths (game/fadeblack/geo_pi.h), run
// here on the store, with a guess at the Pi's time (NG_PIPOLY / NG_PITRI ns)
#define GEO_PI_RUN
#include "../game/fadeblack/geo_pi.h"
#include "../game/tombraider/tr_pi.h"        // (0.59: Tomb Raider's, the same ring)
static uint64_t pg_rings, pg_ringClk;
static void pg_cmd(uint32_t v)
{
	uint32_t op = v >> 30, page = v & 0x3FFF, set = page % pg_sets, w;
	if (op == 3) {
		uint32_t n = v & 0xFFFF, rop = v >> 22 & 3, buf = v >> 21 & 1;
		uint64_t c = 9600;                                  // (the step and Linux waking: 0.1 ms)
		static uint64_t piDone;                             // (overlap: when the Pi is done with the batch started)
		static uint32_t piAns;
		if (getenv("NG_PISYNC") && rop) rop = 4;          // (NG_PISYNC=1: as the old program, no overlap)
		if (rop == 3 && n == TR_ASK) pg_bell = getenv("NG_PIOLD") ? GEO_OVERLAP54 : TR_HELLO;
		else if (rop == 3) pg_bell = getenv("NG_PIOLD") ? GEO_OVERLAP : GEO_OVERLAP54;     // (NG_PIOLD=1: as the 0.53 program says)
		else if (rop == 4) pg_bell = GEO_ANSWER_BAD | 0x1000;
		else if (rop == 2) {
			if (piDone > clk) { pg_ringClk += piDone - clk; clk = piDone; }
			pg_bell = piAns;
		}
		else if (!n) pg_bell = GEO_HELLO;
		else if (rop == 1 && geo_pi_check(paged, PG_SIZE - 1, n, buf)) pg_bell = geo_pi_check(paged, PG_SIZE - 1, n, buf);
		else {
			static int pp = -1, pt;
			if (pp < 0) { pp = getenv("NG_PIPOLY") ? atoi(getenv("NG_PIPOLY")) : 2500; pt = getenv("NG_PITRI") ? atoi(getenv("NG_PITRI")) : 1500; }
			static int dumpAt = -2;
			if (dumpAt == -2) dumpAt = getenv("NG_PIDUMP") ? atoi(getenv("NG_PIDUMP")) : -1;
			if ((int)pg_rings == dumpAt) {      // (NG_PIDUMP=k: the store before ring k and its answer, for pi/geotest.c)
				FILE *f = fopen("pistore.bin", "wb"); fwrite(paged, 1, PG_SIZE, f); fclose(f);
				f = fopen("piring.txt", "w"); fprintf(f, "%u %u\n", n, buf); fclose(f);     // (words, buffer)
			}
			pg_bell = pi_run(paged, PG_SIZE - 1, n, buf);
			if ((int)pg_rings == dumpAt) { FILE *f = fopen("pires.bin", "wb"); fwrite(paged + (buf ? GEO_RES1 : GEO_RES), 1, pg_bell * 4096, f); fclose(f); }
			const uint64_t work = ((uint64_t)geo_polys * pp + (uint64_t)geo_o.tris * pt) * 96 / 1000;
			if (rop == 1) { piAns = pg_bell; pg_bell = GEO_STARTED; piDone = clk + c + work; }
			else c += work;
			if (getenv("NG_PIDBG") && pg_rings % 20 == 0 && (((uint32_t *)(paged + GEO_CMD + buf * GEO_CMD_BUF))[0] & 15) == T_CTX) printf("TR ring: %u cmd words, %u polys, %u tris, %u result words, out %u in %u; to the Next %u (light %u values %u), flat %u\n", n, geo_polys, geo_o.tris, ((uint32_t *)(paged + (buf ? GEO_RES1 : GEO_RES)))[0], pg_out, pg_in, tr_rtri, tr_fallLight, tr_fallFit, tr_flat);
			else if (getenv("NG_PIDBG") && pg_rings % 20 == 0) printf("ring: %u cmd words, %u polys, %u tris, %u result pages, out %u in %u; left solid %u lit %u tint %u tex %u\n", n, geo_polys, geo_o.tris, pg_bell, pg_out, pg_in, geo_o.fall[0], geo_o.fall[1], geo_o.fall[2], geo_o.fall[3]);
		}
		clk += c; pg_held += 0; pg_rings++; pg_ringClk += c;
		return;
	}
	for (w = 0; w < 4; w++) if (pg_tag[set][w] == page + 1) break;
	if (w == 4) return;
	if (pg_dirty[set][w]) {
		// (0.65) [24:14] words of the page sent (0: all 1024): a step a word, so less is quicker
		const uint32_t n = op == 1 ? (v >> 14 & 0x7FF) : 0;
		const uint64_t full = getenv("NG_PGOUT") ? atoi(getenv("NG_PGOUT")) * 96 : 96000;
		clk += n && n < 1024 ? full * n / 1024 + 960 : full; pg_out++; pg_dirty[set][w] = 0;
	}
	if (op == 2) pg_tag[set][w] = 0;
}
static uint64_t icount;
static uint32_t mstatus, mie, mtvec, mepc, mcause, mtval, mscratch, extmask;
static const char *folder, *outdir;
static uint64_t end_clk;
static char why[256];
static int stop;

// ------------------------------------------------------------ time
#define MHZ 96
static uint32_t us_now(void) { return clk / MHZ; }
static uint32_t settings;
static uint32_t tm_per, tm_irq; static uint64_t tm_next;
static uint32_t pcm_step = 3854, pf_low, pf_n; static uint64_t pf_clk;
static uint64_t of_clk; static uint32_t of_n;
static uint32_t vb_acked;
static FILE *fopl, *fpcm;
static uint32_t pf_q[1024], pf_w, pf_r;
static uint64_t underruns;

// ------------------------------------------------------------ the synth (next/wavetable.v), into gm.raw
static uint32_t wt_r[32][8]; static double wt_c[4][256]; static FILE *fwt, *fws; static uint64_t wt_clk; static int wt_most, wt_clip, wt_peak;
static struct { int h[4], lp, on, act, ended, y1, y2; uint32_t fr, idx, l, r; } wt_v[32];
static void wt_init(void)
{
	static int rom[1024]; char p[400]; const char *e = getenv("NG_WTHEX"); FILE *f = fopen(e ? e : "wavetable.hex", "r");
	if (!f) return;
	for (int i = 0; i < 1024; i++) { unsigned v = 0; if (fscanf(f, "%x", &v) != 1) break; rom[i] = v & 0x20000 ? (int)v - 0x40000 : (int)v; wt_c[i >> 8][i & 255] = rom[i]; }
	fclose(f);
	snprintf(p, sizeof(p), "%s/gm.raw", outdir); fwt = fopen(p, "wb");
	snprintf(p, sizeof(p), "%s/gmsend.raw", outdir); fws = fopen(p, "wb");       // what goes to the reverb, the chorus
}
static uint32_t wt_busy(void) { uint32_t b = 0; for (int v = 0; v < 32; v++) b |= (uint32_t)(wt_v[v].on && wt_v[v].act) << v; return b; }
static void wt_run(void)
{
	if (!fwt) { wt_clk = clk; return; }
	for (; wt_clk + 2000 <= clk; wt_clk += 2000) {
		int64_t L = 0, R = 0, E = 0, C = 0; int n = 0;
		for (int v = 0; v < 32; v++) if (wt_v[v].on && wt_v[v].act) {
			uint32_t *r = wt_r[v], b = r[0] & 0x3FFFFF; n++;
			wt_v[v].fr += r[1] & 0x7FFFF;
			for (int k = wt_v[v].fr >> 16; k; k--) {
				int s = 0;
				if (!wt_v[v].ended) {
					uint32_t i = wt_v[v].idx;
					int form = r[0] >> 30, plast = 0, *h = wt_v[v].h, lp = wt_v[v].lp;
					if (form) {
						static const int bits[4] = { 16, 6, 5, 4 }, count[4] = { 2, 4, 5, 6 }, g[8][2] = { { 0, 0 }, { 60, 0 }, { 115, -52 }, { 98, -55 }, { 122, -60 }, { 127, -64 }, { 80, -24 }, { 106, -44 } };
						uint32_t w; memcpy(&w, ram + ((b + (i >> 3) * 4) & (MEM - 1)), 4);
						int d = (int)(w << (32 - bits[form] * (1 + (i & 7)))) >> (32 - bits[form]), a1 = lp == 2 ? (int16_t)r[7] : h[3], a2 = lp == 2 ? (int16_t)(r[7] >> 16) : lp == 1 ? (int16_t)r[7] : h[2];
						s = ((a1 * g[w >> 25 & 7][0] + a2 * g[w >> 25 & 7][1] + 32) >> 6) + d * (1 << (w >> 28));
						s = s > 32767 ? 32767 : s < -32768 ? -32768 : s;
						plast = (int)(i & 7) == count[form] - 1;
					}
					else { int16_t q; memcpy(&q, ram + ((b + 2 * i) & (MEM - 1)), 2); s = q; }
					if (lp) wt_v[v].lp--;
					if (i >= (r[2] & 0xFFFFF)) { wt_v[v].idx = r[3] & 0xFFFFF; wt_v[v].ended = !(r[3] >> 31); wt_v[v].lp = 2; }
					else wt_v[v].idx = plast ? (i | 7) + 1 : i + 1;
				}
				wt_v[v].h[0] = wt_v[v].h[1]; wt_v[v].h[1] = wt_v[v].h[2]; wt_v[v].h[2] = wt_v[v].h[3]; wt_v[v].h[3] = s;
			}
			wt_v[v].fr &= 0xFFFF;
			double x = 0; for (int k = 0; k < 4; k++) x += wt_c[k][wt_v[v].fr >> 8] * wt_v[v].h[k];
			x /= 131072; x = x > 32767 ? 32767 : x < -32768 ? -32768 : x;
			if (r[6] & 0xFFFF) {
				wt_v[v].y1 += (int64_t)((int)floor(x + .5) * 64 - wt_v[v].y1) * (r[6] & 0xFFFF) >> 16;
				wt_v[v].y2 += (int64_t)(wt_v[v].y1 - wt_v[v].y2) * (r[6] & 0xFFFF) >> 16;
				x = wt_v[v].y2 >> 6;
			}
			int pl = (int)(x * (wt_v[v].l >> 6) / 65536), pr = (int)(x * (wt_v[v].r >> 6) / 65536), e = r[6] >> 16 & 3, c = r[6] >> 18 & 3;
			L += pl; R += pr;
			if (e) E += (pl + pr) >> (4 - e);
			if (c) C += (pl + pr) >> (4 - c);
			wt_v[v].l += (int)((r[4] >> 16) << 6) - (int)wt_v[v].l >> 6; wt_v[v].r += (int)((r[4] & 0xFFFF) << 6) - (int)wt_v[v].r >> 6;
			if (wt_v[v].ended && !(wt_v[v].h[0] | wt_v[v].h[1] | wt_v[v].h[2] | wt_v[v].h[3])) wt_v[v].act = 0;
		}
		if (n > wt_most) wt_most = n;
		int a = abs((int)L) > abs((int)R) ? abs((int)L) : abs((int)R); if (a > wt_peak) wt_peak = a; if (a > 131071) wt_clip++;
		int32_t s[2] = { (int32_t)L, (int32_t)R }; fwrite(s, 4, 2, fwt);
		if (fws) { int32_t q[2] = { (int32_t)E, (int32_t)C }; fwrite(q, 4, 2, fws); }
	}
}
static void wt_wr(uint32_t a, uint32_t v)
{
	int n = a >> 5 & 31, f = a >> 2 & 7;
	wt_run(); wt_r[n][f] = v;
	if (f == 5) { wt_v[n].on = v & 1; if (v & 2) { memset(&wt_v[n], 0, sizeof(wt_v[n])); wt_v[n].on = v & 1; wt_v[n].act = 1; wt_v[n].l = (wt_r[n][4] >> 16) << 6; wt_v[n].r = (wt_r[n][4] & 0xFFFF) << 6; } }
}

static void pcm_run(void)
{
	uint64_t per = (uint64_t)((double)(1 << 24) / pcm_step * 2);    // clocks a sample (48 MHz counter)
	if (per < 8) per = 8;                     // (a rate no sound chip has)
	while (pf_clk + per <= clk) {
		pf_clk += per;
		uint32_t v = 0;
		if (pf_n) { v = pf_q[pf_r++ & 1023]; pf_n--; } else if (pf_low) underruns++;
		if (fpcm) { int16_t s[2] = { (int16_t)(v >> 16), (int16_t)v }; fwrite(s, 2, 2, fpcm); }
	}
}
static void opl_run(void) { while (of_n && of_clk + 26 * MHZ <= clk) { of_clk += 26 * MHZ; of_n--; } if (!of_n) of_clk = clk; }

// ------------------------------------------------------------ events
typedef struct { uint32_t ms, ev; char shot[32]; int kind; } sc_t;
static sc_t sc[4096]; static int sc_n, sc_i;
static uint32_t evq[64], ev_w, ev_r;
static void add(uint32_t ms, int kind, uint32_t ev, const char *shot)
{
	sc_t s = { ms, ev, "", kind };
	int i = sc_n++;
	if (shot) snprintf(s.shot, sizeof(s.shot), "%s", shot);
	for (; i > 0 && sc[i - 1].ms > ms; i--) sc[i] = sc[i - 1];
	sc[i] = s;
}
static void script(const char *f)
{
	FILE *s = fopen(f, "r"); char l[200], w[20], a[60]; int ms, b, c;
	if (!s) { printf("no script %s\n", f); exit(2); }
	while (fgets(l, sizeof(l), s)) {
		b = c = 0;
		if (sscanf(l, "%d %19s %59s %d %d", &ms, w, a, &b, &c) < 2) continue;
		uint32_t code = strtoul(a, 0, 16) & 0xFF;
		if (!strcmp(w, "key")) { add(ms, 0, 1u << 30 | 0x100 | code, 0); add(ms + (b ? b : 80), 0, 1u << 30 | code, 0); }
		if (!strcmp(w, "down")) add(ms, 0, 1u << 30 | 0x100 | code, 0);
		if (!strcmp(w, "up")) add(ms, 0, 1u << 30 | code, 0);
		if (!strcmp(w, "mouse")) add(ms, 0, 2u << 30 | (uint32_t)c << 24 | (uint32_t)(atoi(a) & 0xFFF) << 12 | (b & 0xFFF), 0);
		if (!strcmp(w, "pad")) add(ms, 0, 3u << 30 | (strtoul(a, 0, 16) & 0xFFF), 0);
		if (!strcmp(w, "shot")) add(ms, 1, 0, a);
		if (!strcmp(w, "poke")) { add(ms, 3, strtoul(a, 0, 16), 0); for (int i = 0; i < sc_n; i++) if (sc[i].kind == 3 && sc[i].ms == ms) sprintf(sc[i].shot, "%d", b); }
		if (!strcmp(w, "settings")) add(ms, 2, strtoul(a, 0, 16), 0);
	}
	fclose(s);
}
static void shot(const char *name)
{
	char p[300]; FILE *f;
	snprintf(p, sizeof(p), "%s/%s.raw", outdir, name);
	if (!(f = fopen(p, "wb"))) return;
	fwrite(fb, 1, 64000, f);
	for (int i = 0; i < 256; i++) { uint8_t c[3] = { pal[i] >> 16, pal[i] >> 8, pal[i] }; fwrite(c, 1, 3, f); }
	fclose(f);
}

// ------------------------------------------------------------ files
static FILE *fh[8]; static uint32_t fsz[8];
static uint64_t rd_bytes, rd_reqs;
static uint32_t r32(uint32_t a) { uint32_t v; memcpy(&v, ram + (a & (MEM - 1)), 4); return v; }
static void w32(uint32_t a, uint32_t v) { memcpy(ram + (a & (MEM - 1)), &v, 4); }
static const char *host(uint32_t a)
{
	static char p[400];
	const char *s = (char *)ram + (a & (MEM - 1));
	snprintf(p, sizeof(p), "%s%s", folder, strncmp(s, "/doom", 5) ? s : s + 5);
	return p;
}
#include <dirent.h>
#include <strings.h>
// FatFs ignores case: find each part of the path the same way (keeps the name as given when missing)
static void ci_path(char *p)
{
	char out[400] = "", part[256]; const char *s = p; int first = 1;
	if (*s == '/') { strcpy(out, "/"); s++; }
	while (*s) {
		const char *e = strchr(s, '/'); size_t n = e ? (size_t)(e - s) : strlen(s);
		if (n >= sizeof(part)) return;
		memcpy(part, s, n); part[n] = 0;
		DIR *d = opendir(out[0] ? out : "."); struct dirent *de;
		if (d) { while ((de = readdir(d))) if (!strcasecmp(de->d_name, part)) { strcpy(part, de->d_name); break; } closedir(d); }
		if (!first && out[strlen(out) - 1] != '/') strcat(out, "/");
		strcat(out, part); first = 0;
		s += n; if (*s == '/') s++;
	}
	strcpy(p, out);
}
static uint64_t rq_busy;
static void request(uint32_t a)
{
	uint32_t op = r32(a), h = r32(a + 4), at = r32(a + 8), mem = r32(a + 12), n = r32(a + 16);
	int32_t res = -1;
	uint64_t cost = 300;                       // us
	switch (op) {
	case 1: {
		char *p = (char *)host(mem); ci_path(p);
		for (h = 0; h < 8 && fh[h]; h++) ;
		if (h == 8) break;
		{ struct stat sb; if (!stat(p, &sb) && S_ISDIR(sb.st_mode)) { res = -4; break; } }       // (a folder is no file: so the card says too)
		fh[h] = fopen(p, at == 1 ? "w+b" : at == 2 ? "r+b" : "rb");
		if (!fh[h] && at == 1) { char *s = strrchr(p, '/'); if (s) { *s = 0; mkdir(p, 0777); *s = '/'; fh[h] = fopen(p, "w+b"); } }   // (1.00)
		if (!fh[h]) { res = -4; break; }
		fseek(fh[h], 0, SEEK_END); fsz[h] = ftell(fh[h]);
		w32(a + 24, fsz[h]); res = h; cost = 3000;
	} break;
	case 2: if (h < 8 && fh[h]) {
		fseek(fh[h], at, SEEK_SET);
		res = fread(ram + (mem & (MEM - 1)), 1, n, fh[h]);
		rd_bytes += res; rd_reqs++; cost = 500 + (uint64_t)res * 1000000 / 1500000;
	} break;
	case 3: if (h < 8 && fh[h]) { fseek(fh[h], at, SEEK_SET); res = fwrite(ram + (mem & (MEM - 1)), 1, n, fh[h]); cost = 1000 + n / 1; } break;
	case 4: if (h < 8 && fh[h]) { fclose(fh[h]); fh[h] = 0; } res = 0; break;
	case 5: res = remove(host(mem)) ? -4 : 0; cost = 3000; break;
	case 8: {                                  // (1.00) a folder's files, from the at-th on
		char *p = (char *)host(mem); ci_path(p);
		char *to = (char *)ram + (mem & (MEM - 1)); uint32_t used = 0, i = 0;
		struct dirent **list; int k = scandir(p, &list, 0, alphasort);
		if (k < 0) { res = -5; break; }
		res = 0;
		for (int j = 0; j < k; j++) {
			char q[700]; struct stat sb; snprintf(q, sizeof(q), "%s/%s", p, list[j]->d_name);
			if (stat(q, &sb) || list[j]->d_name[0] == '.' || (at >> 31 ? !S_ISDIR(sb.st_mode) : !S_ISREG(sb.st_mode))) continue;
			if (i++ < (at & 0x7FFFFFFF)) continue;
			uint32_t l = strlen(list[j]->d_name) + 1;
			if (used + l > n) break;
			memcpy(to + used, list[j]->d_name, l); used += l; res++;
		}
		for (int j = 0; j < k; j++) free(list[j]);
		free(list);
		cost = 3000 + 200 * ((at & 0x7FFFFFFF) + res);
	} break;
	case 6: printf("%8.3f  %s\n", us_now() / 1e6, (char *)ram + (mem & (MEM - 1))); res = 0; cost = 3000; break;
	case 7: snprintf(why, sizeof(why), "%s", (mem & (MEM - 1)) ? (char *)ram + (mem & (MEM - 1)) : "(no message)"); stop = 1; return;
	}
	w32(a + 20, res);
	if (getenv("NG_RQLOG") && op != 2 && op != 6) printf("%8.3f  request %u h %u at %u: %d\n", us_now() / 1e6, op, h, at, res);
	rq_busy = clk + cost * MHZ;
}

// ------------------------------------------------------------ the caches (direct mapped, 4 KB, 32-byte lines)
static uint32_t itag[1024][2], dtag[1024][2];
static uint8_t ilru[1024], dlru[1024];
static uint32_t isets = 128, iways = 2;   // the code cache: NG_IC=bytes, NG_IW=ways (the core: 8192, 2 from 0.25; 4096, 1 before)
static int ihit(uint32_t a)
{
	uint32_t l = a >> 5, i = l & (isets - 1);
	if (itag[i][0] == l) { ilru[i] = 1; return 1; }
	if (iways > 1 && itag[i][1] == l) { ilru[i] = 0; return 1; }
	int w = iways > 1 ? ilru[i] : 0;
	itag[i][w] = l; ilru[i] = !w;
	return 0;
}
static uint32_t dsets = 128, dways = 2;   // the data cache: NG_DC=bytes, NG_DW=ways (the core: 8192, 2 from 0.25; 4096, 1 before)
static int dhit(uint32_t a)
{
	uint32_t l = a >> 5, i = l & (dsets - 1);
	if (dtag[i][0] == l) { dlru[i] = 1; return 1; }
	if (dways > 1 && dtag[i][1] == l) { dlru[i] = 0; return 1; }
	int w = dways > 1 ? dlru[i] : 0;
	dtag[i][w] = l; dlru[i] = !w;
	return 0;
}
static uint64_t imiss, dmiss, stores, loads;
#define LINE_COST 41       // (measured: game/simtest, game/membench on sim/tb_game.v)

// ------------------------------------------------------------ the WiFi module
static uint8_t er[2048], eo[65536], es[2048]; static unsigned er_w, er_r, eo_w, eo_r, es_w, es_r;    // to the game; the module's words; from the game
static uint64_t er_clk, es_clk, esp_wait; static uint32_t esp_div = 416, esp_real = 416, esp_lost, real_on; static int esp_want = -1, esp_n, esp_echo = 1, esp_mode, esp_log, esp_loss, esp_resets, esp_held = 1; static uint64_t esp_up;     // held in reset until the game lets it go; up: when it was
static char esp_l[2048]; static SOCKET esp_s = INVALID_SOCKET; static uint64_t udp_in, udp_out;
static void esp_say(const char *s, int n) { if (n < 0) { n = strlen(s); if (esp_log) printf("%8.3f  <- %s\n", us_now() / 1e6, strspn(s, "\r\n") + s); } for (int i = 0; i < n; i++) eo[eo_w++ & 65535] = s[i]; }
static void esp_init(void)
{
	const char *e = getenv("NG_ESP"); WSADATA w;
	WSAStartup(0x202, &w);
	if (getenv("NG_ESPLOG")) esp_log = 1;
	if (getenv("NG_LOSS")) esp_loss = atoi(getenv("NG_LOSS"));
	esp_mode = !e ? 0 : !strcmp(e, "none") ? 1 : !strcmp(e, "off") ? 2 : !strcmp(e, "left") ? 3 : !strcmp(e, "fast") ? 4 : !strcmp(e, "stuck") ? 5 : 0;
	if (esp_mode == 3) esp_want = 300;
	if (esp_mode == 4) esp_real = 103;
}
static void esp_line(void)
{
	char h[100]; int port, lport;
	esp_l[esp_n] = 0;
	if (!esp_n) return;
	if (esp_log) printf("%8.3f  -> %s\n", us_now() / 1e6, esp_l);
	if (esp_echo) { esp_say(esp_l, esp_n); esp_say("\r\r\n", 3); }
	esp_wait = clk + 300 * MHZ;
	if (!strcmp(esp_l, "AT") || !strcmp(esp_l, "AT+CIPMODE=0")) esp_say("\r\nOK\r\n", -1);
	else if (!strcmp(esp_l, "ATE0")) { esp_echo = 0; esp_say("\r\nOK\r\n", -1); }
	else if (!strcmp(esp_l, "AT+CIPMUX=0")) esp_say(esp_s != INVALID_SOCKET ? "link is builded\r\n\r\nERROR\r\n" : "\r\nOK\r\n", -1);
	else if (!strcmp(esp_l, "AT+CIPSTATUS")) esp_say(esp_mode == 2 || clk - esp_up < 4000000ull * MHZ ? "STATUS:5\r\n\r\nOK\r\n" : esp_s != INVALID_SOCKET ? "STATUS:3\r\n+CIPSTATUS:0,\"UDP\",\"1.2.3.4\",2342,4000,0\r\n\r\nOK\r\n" : "STATUS:2\r\n\r\nOK\r\n", -1);
	else if (!strcmp(esp_l, "AT+CIPCLOSE")) { if (esp_s != INVALID_SOCKET) { closesocket(esp_s); esp_s = INVALID_SOCKET; esp_say("CLOSED\r\n\r\nOK\r\n", -1); } else esp_say("\r\nERROR\r\n", -1); }
	else if (sscanf(esp_l, "AT+CIPSTART=\"UDP\",\"%99[^\"]\",%d,%d,0", h, &port, &lport) == 3) {
		struct addrinfo hint = { 0 }, *r = 0; char ps[10]; u_long nb = 1; struct sockaddr_in me = { 0 };
		if (esp_s != INVALID_SOCKET) { esp_say("ALREADY CONNECTED\r\n\r\nERROR\r\n", -1); return; }
		hint.ai_family = AF_INET; hint.ai_socktype = SOCK_DGRAM; sprintf(ps, "%d", port);
		if (getaddrinfo(h, ps, &hint, &r) || !r) { esp_say("DNS Fail\r\n\r\nERROR\r\n", -1); return; }
		esp_s = socket(AF_INET, SOCK_DGRAM, 0);
		me.sin_family = AF_INET; me.sin_port = htons((u_short)lport);
		if (bind(esp_s, (struct sockaddr *)&me, sizeof(me))) printf("port %d is taken\n", lport);
		connect(esp_s, r->ai_addr, (int)r->ai_addrlen); ioctlsocket(esp_s, FIONBIO, &nb); freeaddrinfo(r);
		esp_say("CONNECT\r\n\r\nOK\r\n", -1);
		if (!real_on) { real_on = 1; }
	}
	else if (sscanf(esp_l, "AT+CIPSEND=%d", &port) == 1 && port > 0 && port <= 2048) {
		if (esp_s == INVALID_SOCKET) esp_say("link is not valid\r\n\r\nERROR\r\n", -1);
		else { esp_want = port; esp_say("\r\nOK\r\n> ", -1); }
	}
	else esp_say("\r\nERROR\r\n", -1);
}
static void esp_byte(int c)
{
	if (esp_want >= 0) {
		esp_l[esp_n++] = c;
		if (esp_n >= esp_want) {
			char t[40]; int n = esp_n;
			sprintf(t, "\r\nRecv %d bytes\r\n", n); esp_want = -1; esp_n = 0;
			esp_say(t, -1);
			if (esp_s != INVALID_SOCKET && !(esp_loss && rand() % 100 < esp_loss)) { send(esp_s, esp_l, n, 0); udp_out++; }
			esp_wait = clk + 3000 * MHZ;
			esp_say("\r\nSEND OK\r\n", -1);
		}
		return;
	}
	if (c == '\r') return;
	if (c == '\n') { esp_line(); esp_n = 0; return; }
	if (esp_n < (int)sizeof(esp_l) - 1) esp_l[esp_n++] = c;
}
static void esp_run(void)
{
	uint64_t per = (uint64_t)(esp_div + 1) * 10 * 2, perr = (uint64_t)(esp_real + 1) * 10 * 2;    // clocks a byte
	while (es_r != es_w && es_clk + per <= clk) { int c = es[es_r++ & 2047]; es_clk += per; if (!esp_held && clk - esp_up > 500000ull * MHZ && esp_mode != 1 && esp_mode != 5 && esp_div == esp_real) esp_byte(c); }
	if (es_r == es_w) es_clk = clk;
	if (esp_s != INVALID_SOCKET && eo_w - eo_r < 2000 && esp_want < 0) {
		char b[2048], t[20]; int n = recv(esp_s, b, sizeof(b), 0);
		if (n > 0 && !(esp_loss && rand() % 100 < esp_loss)) { udp_in++; sprintf(t, "\r\n+IPD,%d:", n); esp_say(t, (int)strlen(t)); esp_say(b, n); }
	}
	while (eo_r != eo_w && er_clk + perr <= clk && clk >= esp_wait) {
		er_clk += perr;
		int c = eo[eo_r++ & 65535];
		if (esp_div != esp_real) c = rand() & 255;
		if (er_w - er_r >= 2047) esp_lost = 1; else er[er_w++ & 2047] = c;
	}
	if (eo_r == eo_w || clk < esp_wait) er_clk = clk;
}
static uint32_t esp_rd(void)
{
	esp_run();
	uint32_t v = 0x8000 | (es_w - es_r >= 2040) << 9 | esp_lost << 10 | (es_r != es_w) << 11;
	if (er_r != er_w) v |= 0x100 | er[er_r++ & 2047];
	esp_lost = 0;
	return v;
}
static void esp_wr(uint32_t v)
{
	esp_run();
	if (v >> 30 == 2) esp_div = v & 0xFFFF;
	else if (v >> 30 == 3) { if (v & 1) { esp_held = 1; eo_r = eo_w; } else if (esp_held) { esp_held = 0; esp_up = clk; esp_wait = clk + 500000ull * MHZ; esp_resets++; if (esp_mode == 5 && esp_resets == 2) esp_mode = 0; esp_want = esp_mode == 3 && esp_resets == 1 ? 300 : -1; esp_n = 0; esp_echo = 1; if (esp_mode != 1 && esp_mode != 5) esp_say("\r\nready\r\n", -1); } }
	else if (es_w - es_r < 2046) es[es_w++ & 2047] = v;
}
// with a link open, no faster than the PC's clock
static void real_time(void)
{
	static LARGE_INTEGER f, t0; static uint64_t c0; LARGE_INTEGER t;
	if (!real_on) return;
	QueryPerformanceCounter(&t);
	if (real_on == 1) { real_on = 2; QueryPerformanceFrequency(&f); t0 = t; c0 = clk; timeBeginPeriod(1); }
	while ((double)(clk - c0) / (MHZ * 1e6) > (double)(t.QuadPart - t0.QuadPart) / f.QuadPart + .002) { Sleep(1); QueryPerformanceCounter(&t); }
}

// ------------------------------------------------------------ registers
static uint64_t frames_done, shown_at, slowest;
static uint32_t every, next_shot;
static uint32_t frame_log[200000];
// ------------------------------------------------------------ the span engine (0.26, next/span_engine.v)
// It draws at once; its time is kept: a run is done SP_RUN + SP_PIX a pixel
// clocks after the one before it (measured on sim/tb_game.v, game/spantest),
// 16 can wait, and the CPU's line fills wait SP_SHARE clocks more while it works.
#define SP_RUN 3
#define SP_PIX 6
#define SP_SHARE 6
static uint32_t sp_r[64] = { [9] = 0xFFFFFFFFu };   // (0.36) 8 CMAP, 9 MASK, 10 STRIDE; (0.51) 16-35 the triangle unit
#ifndef SP_CPIX
#define SP_CPIX 10       // (0.36) a pixel through the colour map, in a line (tb_game spantest: 12800 in ~1350 us)
#define SP_COLPIX 13     // a pixel of a column (tb_game spantest: 12800 in 1711 us)
#endif
static uint64_t sp_done[16], sp_end; static unsigned sp_n;
static uint64_t sp_runs, sp_pix, sp_full, sp_polls;
#define SP_ZPIX 3
#ifndef SP_ZTPIX
#define SP_ZTPIX 12      // (0.47, estimates until measured) a pixel with the depth test: depth, texel, writes
#define SP_ZCPIX 16      // and through the colour map
#endif
static void sp_count(uint32_t v)
{
	uint32_t n = v & 511; if (!n) return;
	if (sp_done[sp_n & 15] > clk) { sp_full += sp_done[sp_n & 15] - clk; clk = sp_done[sp_n & 15]; }     // the queue is full
	uint32_t d = sp_r[0] & 0x3FFFFF, tx = sp_r[1] & 0x3FFFFF, w = sp_r[2] & 0xFFF;
	int32_t s = sp_r[3], t = sp_r[4];
	if (v & 0x10000) {         // the depth mode (0.29)
		for (uint32_t i = 0; i < n; i++) { uint16_t z = (uint32_t)s >> 16; memcpy(ram + ((d + 2 * i) & (MEM - 2)), &z, 2); s += sp_r[5]; }
		sp_end = (sp_end > clk ? sp_end : clk) + SP_RUN + SP_ZPIX * n;
		sp_done[sp_n++ & 15] = sp_end;
		sp_r[0] = (d + 2 * n) & 0x3FFFFF;
		sp_runs++; sp_pix += n;
		return;
	}
	uint32_t cm = sp_r[8] & 0x3FFFFF, sm = sp_r[9] & 0xFFFF, tm = sp_r[9] >> 16 & 0xFFF, st = sp_r[10] & 0xFFF;
	// (0.52) the time, a group (the pixels of one word, or up to 4 of a column) at a
	// time: its reads go back to back (2 clocks each), a texel or map byte in the
	// halfword read just before is not read again; fitted to sim/tb_perf-style runs
	// through sram_arb: depths and texels max(2 (z + t) + 5, 19), map bytes 2 c + 8,
	// then the writes, 2 clocks an access
	int zt = (v & 0x20000) != 0, k0 = (v & 0x40000) != 0;
	uint32_t zd = sp_r[11] & 0x3FFFFF, z = sp_r[12];
	uint64_t cost = SP_RUN;
	uint32_t i = 0;
	const int lt = v >> 19 & 1; uint32_t sh = sp_r[36];     // (0.73) a light a pixel
	while (i < n) {
		uint32_t room = st ? 4 : 4 - ((d + i) & 3), k = n - i < room ? n - i : room;
		uint32_t lastT = ~0u, lastC = ~0u, t_n = 0, c_n = 0, wmask = 0;
		uint8_t px[4];
		for (uint32_t j = 0; j < k; j++, i++) {
			uint32_t ta = (tx + ((uint32_t)s >> 16 & sm) + ((uint32_t)t >> 16 & tm) * w) & (MEM - 1);
			if ((ta >> 1) != lastT) { t_n++; lastT = ta >> 1; }
			uint8_t tx8 = ram[ta], p8 = tx8;
			if (cm) { uint32_t ca = (cm + (lt ? (sh >> 16 & 255) << 8 : 0) + tx8) & (MEM - 1); if ((ca >> 1) != lastC) { c_n++; lastC = ca >> 1; } p8 = ram[ca]; }
			int ok = 1;
			if (zt) {
				uint16_t zb; memcpy(&zb, ram + ((zd + 2 * i) & (MEM - 2)), 2);
				ok = (z >> 16) > zb && (!k0 || tx8);
				if (ok) { uint16_t zn = z >> 16; memcpy(ram + ((zd + 2 * i) & (MEM - 2)), &zn, 2); }
				z += sp_r[13];
			}
			else if (k0) ok = tx8 != 0;     // (0.54) texels 0 left out without the depth test too
			if (ok) { ram[(d + (st ? st * i : i)) & (MEM - 1)] = p8; wmask |= 1u << j; }
			s += sp_r[5]; t += sp_r[6]; sh += sp_r[37];
		}
		uint32_t rd = zt ? (2 * (k + t_n) + 5 > 19 ? 2 * (k + t_n) + 5 : 19) : (2 * t_n + 5 > 9 ? 2 * t_n + 5 : 9);
		if (cm) rd += 2 * c_n + 8;
		uint32_t wr = 0;
		if (st) wr = 3 * k;                                     // (a column: a byte write each)
		else {
			uint32_t lo = 0, hi = 0;
			for (uint32_t j = 0; j < k; j++) if (wmask >> j & 1) { if ((((d + i - k + j) & 3)) < 2) lo = 1; else hi = 1; }
			wr = 2 * (lo + hi) + (zt ? 2 * (uint32_t)__builtin_popcount(wmask) : 0);
		}
		cost += rd + wr;
	}
	sp_end = (sp_end > clk ? sp_end : clk) + cost;
	sp_done[sp_n++ & 15] = sp_end;
	if (zt) sp_r[11] = (zd + 2 * n) & 0x3FFFFF;
	sp_r[0] = (d + (st ? st * n : n)) & 0x3FFFFF;
	sp_runs++; sp_pix += n;
}
// (0.51) the triangle unit: a trapezoid's rows, each a run as if the CPU had queued
// it (the CPU's own registers are left as they were); a write waits until the last
// one is in the queue
static uint64_t sp_gen_end;
#ifndef SP_GROW
#define SP_GROW 14       // the unit's clocks a row (estimate: edges, 9 for the multiplies, the push)
#endif
// the unit's divider: u = A x 2^24 / D (16.16, kept to 0..MAX), a step = A / D (signed)
static uint32_t sp_divuv(uint32_t a, uint32_t d, uint32_t mx)
{
	if (a >> 31) return 0;
	if ((d >> 26) || (a >> 2) >= d) return 0x3FFFFFFu > mx ? mx : 0x3FFFFFFu;
	uint32_t q = (uint32_t)(((uint64_t)a << 24) / d) & 0x3FFFFFF;
	return q > mx ? mx : q;
}
static uint32_t sp_divstep(uint32_t a, uint32_t m)
{
	uint32_t q = (((a >> 31) ? -a : a) & 0x3FFFFFF) / m;
	return (a >> 31) ? -q : q;
}
static void sp_tri(uint32_t v)
{
	uint32_t rows = v >> 16 & 511, y = v & 511, keep[14];
	if (!rows) return;
	memcpy(keep, sp_r, sizeof(keep));
	uint32_t xl = sp_r[16], xr = sp_r[18], zr = sp_r[20], sr = sp_r[23], tr = sp_r[25], fr = sp_r[31];
	int cx0 = sp_r[27] & 511, cx1 = sp_r[27] >> 16 & 511;
	uint64_t t0 = clk;
	for (uint32_t r = 0; r < rows; r++, y++) {
		int a = (int32_t)(xl + 0xFFFF) >> 16, b = (int32_t)(xr + 0xFFFF) >> 16;
		int x0 = a < cx0 ? cx0 : a > cx1 ? cx1 : a, x1 = b < cx0 ? cx0 : b > cx1 ? cx1 : b;
		clk += SP_GROW;
		if (x1 > x0 && (v >> 28 & 1)) {     // textured: runs of 16 << n, u and v divided out at each end
			uint32_t m = x0 - cx0, ln = (v >> 25 & 3) > 2 ? 2 : (v >> 25 & 3), len = 16u << ln;
			uint32_t umax = (sp_r[34] & 0xFFFF) << 16, vmax = sp_r[34] & 0xFFFF0000u;
			uint32_t cz = zr + m * sp_r[22], cu = sr + m * keep[5], cv = tr + m * keep[6], cf = fr + m * sp_r[33];
			uint32_t u0 = sp_divuv(cu, cz, umax), v0 = sp_divuv(cv, cz, vmax), x = x0, left = x1 - x0;
			clk += 60;
			while (left) {
				uint32_t n = left >= len ? len : left, u1, v1, su, sv;
				uint32_t ez = cz + n * sp_r[22], eu = cu + n * keep[5], ev = cv + n * keep[6], ef = cf + n * sp_r[33];
				u1 = sp_divuv(eu, ez, umax); v1 = sp_divuv(ev, ez, vmax);
				if (n == len) { su = (int32_t)(u1 - u0) >> (4 + ln); sv = (int32_t)(v1 - v0) >> (4 + ln); clk += 70; }
				else { su = sp_divstep(u1 - u0, n); sv = sp_divstep(v1 - v0, n); clk += 130; }
				uint32_t fs = cf >> 12 & 15;
				sp_r[8] = (!(v >> 29 & 1) || !fs) ? 0 : (sp_r[35] + fs * 2048) & 0x3FFFFF;
				sp_r[0] = (sp_r[28] + y * 320 + x) & 0x3FFFFF;
				sp_r[11] = (sp_r[29] + 2 * (y * 320 + x)) & 0x3FFFFF;
				sp_r[12] = cz << 8; sp_r[13] = sp_r[22] << 8;
				sp_r[3] = u0; sp_r[4] = v0; sp_r[5] = su; sp_r[6] = sv;
				sp_count(n | (v >> 31) << 17 | (v >> 30 & 1) << 18);
				x += n; left -= n; cz = ez; cu = eu; cv = ev; cf = ef; u0 = u1; v0 = v1;
			}
		}
		else if (x1 > x0) {
			uint32_t m = x0 - cx0;
			sp_r[0] = (sp_r[28] + y * 320 + x0) & 0x3FFFFF;
			sp_r[11] = (sp_r[29] + 2 * (y * 320 + x0)) & 0x3FFFFF;
			sp_r[12] = (zr + m * sp_r[22]) << 8;
			sp_r[13] = sp_r[22] << 8;
			sp_r[3] = sr + m * keep[5];
			sp_r[4] = tr + m * keep[6];
			sp_count((x1 - x0) | (v >> 31) << 17 | (v >> 30 & 1) << 18);
		}
		xl += sp_r[17]; xr += sp_r[19]; zr += sp_r[21]; sr += sp_r[24]; tr += sp_r[26]; fr += sp_r[32];
	}
	memcpy(sp_r, keep, sizeof(keep));
	// (the unit leaves the rows' values stepped down to the row after the last)
	sp_r[16] = xl; sp_r[18] = xr; sp_r[20] = zr; sp_r[23] = sr; sp_r[25] = tr; sp_r[31] = fr;
	sp_gen_end = clk;        // (the unit works beside the CPU, which goes on until its next write here)
	clk = t0;
}

// (0.73) the engine's write queue: when each of the last 256 writes was (or will be)
// taken by the engine; NG_NOWQ=1: a core before it
static int wq_on = -1;
static uint64_t wq_t[256], wq_end, wq_wait; static unsigned wq_n;
static int wq_there(void) { if (wq_on < 0) wq_on = !getenv("NG_NOWQ"); return wq_on; }
static unsigned wq_used(void) { unsigned u = 0; for (int i = 0; i < 256; i++) u += wq_t[i] > clk; return u; }
static void sp_wr(uint32_t r, uint32_t v)
{
	if (wq_there()) {
		uint64_t o = wq_t[wq_n & 255], c0;
		if (o > clk) { wq_wait += o - clk; clk = o; }        // full
		c0 = clk;
		if (wq_end > clk) clk = wq_end;
		if (sp_gen_end > clk) clk = sp_gen_end;
		clk++;
		if (r == 7) sp_count(v); else if (r == 30) sp_tri(v); else sp_r[r] = v;
		wq_t[wq_n++ & 255] = wq_end = clk;
		clk = c0;
		return;
	}
	if (sp_gen_end > clk) { wq_wait += sp_gen_end - clk; clk = sp_gen_end; }
	if (r == 7) sp_count(v); else if (r == 30) sp_tri(v); else sp_r[r] = v;
}

static uint64_t io_busy;
static uint32_t io_rd(uint32_t a)
{
	if (io_busy > clk) clk = io_busy;
	clk += 4;
	if ((a >> 28) == 0xA) { uint32_t v; memcpy(&v, fb + (a & 0xFFFC), 4); return v; }
	if ((a >> 28) == 0xF) {
		unsigned q = 0; for (int i = 0; i < 16; i++) q += sp_done[i] > clk;
		if (sp_end > clk) sp_polls++;
		if (wq_there()) return 0x5350BE00u | (wq_used() >= 128) << 14 | (sp_end > clk || sp_gen_end > clk || wq_end > clk) << 8 | (16 - q);
		return 0x53503E00u | (sp_gen_end > clk) << 14 | (sp_end > clk || sp_gen_end > clk) << 8 | (16 - q);     // (0.54: [13], [14] the triangle unit works)
	}
	if ((a >> 28) == 0xE) switch (a >> 2 & 15) {
		case 0: return pi_there | (pg_sets ? 2 : 0) | 16; case 1: return pg_sets ? 0x80000000u | pg_sets : 0;
		case 7: return pg_bell;
		case 3: return pg_in; case 4: return pg_out; case 5: return 0; case 6: return (uint32_t)pg_held;
		default: return 0;
	}
	if ((a >> 28) != 0xC) return 0;
	uint32_t us = us_now();
	switch (a & 0x3C) {
	case 0x00: return 0x4E470001;
	case 0x04: return us / 1000;
	case 0x08: return us;
	case 0x0C: return tm_irq;
	case 0x14: { uint32_t f = us / 16667, r = us % 16667; return f << 1 | (r < 1400); }
	case 0x18: return ev_r != ev_w ? evq[ev_r++ & 63] : 0;
	case 0x1C: return settings;
	case 0x20: return rq_busy > clk;
	case 0x24: opl_run(); return (of_n != 0) << 9 | (of_n >= 126) << 8;
	case 0x28: pcm_run(); return pf_n;
	case 0x38: wt_run(); return wt_busy();
	case 0x3C: return esp_rd();
	}
	return 0;
}
static uint64_t io_busy;     // (measured: a register write goes on in the background, 3 clocks)
static void io_wr(uint32_t a, uint32_t v, int n)
{
	if (io_busy > clk) clk = io_busy;
	io_busy = clk + 3;
	if ((a >> 28) == 0xA) { memcpy(fb + (a & 0xFFFF), &v, n); return; }
	if ((a >> 28) == 0xB) { pal[a >> 2 & 255] = v & 0xFFFFFF; return; }
	if ((a >> 28) == 0xD) { wt_wr(a, v); return; }
	if ((a >> 28) == 0xF) { sp_wr(a >> 2 & 63, v); return; }
	if ((a >> 28) == 0xE) {
		if ((a >> 2 & 15) == 7 && pg_sets) pg_cmd(v);
		if ((a >> 2 & 15) == 1) { pg_sets = v >> 31 && pi_there ? v & 511 : 0; memset(pg_tag, 0, sizeof(pg_tag)); memset(pg_dirty, 0, sizeof(pg_dirty)); if (pg_sets > 256) pg_sets = 256; }
		return;
	}
	switch (a & 0x3C) {
	case 0x0C: tm_per = v; tm_next = clk + (uint64_t)v * MHZ; tm_irq = 0; break;
	case 0x10: tm_irq = 0; break;
	case 0x14: vb_acked = us_now() / 16667; break;
	case 0x20: request(v & (MEM - 1)); break;
	case 0x24: opl_run(); of_n++; if (fopl) fprintf(fopl, "%u %03X %02X\n", us_now(), v >> 8 & 0x1FF, v & 255); break;
	case 0x28: pcm_run(); if (pf_n < 1023) { pf_q[pf_w++ & 1023] = v; pf_n++; } break;
	case 0x2C: pcm_run(); pcm_step = v & 0xFFFFFF; break;
	case 0x30: pf_low = v & 1023; break;
	case 0x3C: esp_wr(v); break;
	case 0x34:
		if (frames_done < 200000) frame_log[frames_done] = us_now();
		frames_done++;
		if (every && us_now() / 1000 >= next_shot) { char s[20]; snprintf(s, sizeof(s), "t%06u", us_now() / 1000); shot(s); next_shot += every; }
		{ static int fe = -1; if (fe < 0) fe = getenv("NG_SHOTEVERY") ? atoi(getenv("NG_SHOTEVERY")) : 0;     // (0.36) by picture: the same in any timing
		  if (fe && frames_done % fe == 0) { char s[20]; snprintf(s, sizeof(s), "f%06u", (unsigned)frames_done); shot(s); } }
		break;
	}
}

static inline uint32_t load(uint32_t a, int n)
{
	loads++;
	if (a >> 28 >= 9) return io_rd(a) >> (8 * (a & 3));
	if (a >> 31) { clk += 12; if ((a & 0x7FFFFFFF) >= PG_BASE) pg_touch(a, 0); }
	else {
		if (!dhit(a)) { dmiss++; clk += LINE_COST + (sp_end > clk ? SP_SHARE : 0); if (a >= PG_BASE) pg_touch(a, 0); }
	}
	uint32_t v; memcpy(&v, mp(a), 4);
	return v;
}
static inline void store(uint32_t a, uint32_t v, int n)
{
	stores++;
	if (a >> 28 >= 9) { io_wr(a, v, n); return; }
	{	// the SRAM takes a write while the CPU goes on, unless the next comes too soon
		static uint64_t busy;
		if (busy > clk) clk = busy;
		busy = clk + (n == 4 ? 4 : 2);
	}
	if ((a & 0x7FFFFFFF) >= PG_BASE) pg_touch(a, 1);
	memcpy(mp(a), &v, n);
}

static uint32_t *csr(uint32_t n)
{
	static uint32_t none;
	switch (n) {
	case 0x300: return &mstatus; case 0x304: return &mie; case 0x305: return &mtvec; case 0x340: return &mscratch;
	case 0x341: return &mepc; case 0x342: return &mcause; case 0x343: return &mtval; case 0xBC0: return &extmask;
	case 0x003: return &fcsr;
	}
	none = 0;
	return &none;
}
static void trap(uint32_t cause, uint32_t val)
{
	mepc = pc; mcause = cause; mtval = val;
	if (!(cause >> 31) && getenv("NG_TRAPREGS")) { fprintf(stderr, "trap %u at %08X (%08X):", cause, pc, val); for (int i = 1; i < 32; i++) fprintf(stderr, " x%d=%08X", i, x[i]); fprintf(stderr, "\n"); }
	mstatus = (mstatus & ~0x88) | (mstatus & 8) << 4;
	pc = mtvec & ~3;
	clk += 4;
}

// ------------------------------------------------------------ the FPU (VexRiscv's FpuPlugin, single precision)
static float fget(uint32_t i) { float f; memcpy(&f, &fr[i], 4); return f; }
static void fset(uint32_t i, float f) { memcpy(&fr[i], &f, 4); if (f != f) fr[i] = 0x7FC00000; }
static float fround(float v, int rm)
{
	switch (rm) { case 0: return nearbyintf(v); case 1: return truncf(v); case 2: return floorf(v); case 3: return ceilf(v); case 4: return roundf(v); }
	return nearbyintf(v);
}
// The pipeline's times, measured on the real CPU (sim/tb_game.v, game/fpubench, 0.28):
// each register is ready at a clock; an instruction waits for its sources.  A load's
// result 3 clocks after it starts, a shift's 2, a multiply's 3; a dependent FPU result:
// add 9, mul 10, fused 15, divide 21, square root 26, int to float 9, flw 7; FPU results
// to the integer side: fcvt 5, compare and moves 3.  The FPU takes independent add and
// mul every 1.5 clocks, fused ones every 3, divides every 17.
static uint64_t xrdy[32], frdy[32], fstart;
static unsigned fhalf;
#define FHALF() do { if (++fhalf & 1) clk++; } while (0)
static int fpu(uint32_t in, uint32_t *r, int *wr)
{
	uint32_t rd = in >> 7 & 31, r1 = in >> 15 & 31, r2 = in >> 20 & 31, r3 = in >> 27, rm = in >> 12 & 7, f7 = in >> 25;
	float a = fget(r1), b = fget(r2), c = fget(r3);
	if (rm == 7) rm = fcsr >> 5 & 7;
	if ((in & 127) != 0x53) {
		if ((in >> 25 & 3) != 0) return 0;
		// VexRiscv's FPU fuses them, but now and then the last bit differs from a true fused
		// sum (7 times in 300, in game/fputest on tb_game.v).  NG_FMA: 0 fused, 1 the product
		// rounded first, 2 cut short first, 3 by doubles
		static int fm = -1; if (fm < 0) fm = getenv("NG_FMA") ? atoi(getenv("NG_FMA")) : 0;
		volatile float m = a * b;
		if (fm == 2) { double d = (double)a * b; m = (float)d; if (fabs((double)m) > fabs(d)) m = nextafterf(m, 0); }
		if (fm == 0 || fm == 3) {
			double p = (double)a * b, cc = (in & 127) == 0x47 || (in & 127) == 0x4F ? -c : c; if ((in & 127) >= 0x4B) p = -p;
			fset(rd, fm == 0 ? fmaf((in & 127) >= 0x4B ? -a : a, b, cc) : (float)(p + cc)); clk += 2; frdy[rd] = fstart + 15; return 1;
		}
		switch (in & 127) {
		case 0x43: fset(rd, m + c); break;
		case 0x47: fset(rd, m - c); break;
		case 0x4B: fset(rd, -m + c); break;
		case 0x4F: fset(rd, -m - c); break;
		}
		clk += 2; frdy[rd] = fstart + 15;
		return 1;
	}
	switch (f7) {
	case 0x00: fset(rd, a + b); FHALF(); frdy[rd] = fstart + 9; break;
	case 0x04: fset(rd, a - b); FHALF(); frdy[rd] = fstart + 9; break;
	case 0x08: fset(rd, a * b); FHALF(); frdy[rd] = fstart + 10; break;
	case 0x0C: fset(rd, a / b); clk += 16; frdy[rd] = fstart + 21; break;
	case 0x2C: fset(rd, sqrtf(a)); clk += 25; frdy[rd] = fstart + 26; break;
	case 0x10: {
		uint32_t s = rm == 0 ? fr[r2] & 0x80000000 : rm == 1 ? ~fr[r2] & 0x80000000 : (fr[r1] ^ fr[r2]) & 0x80000000;
		fr[rd] = (fr[r1] & 0x7FFFFFFF) | s; frdy[rd] = fstart + 4;
	} break;
	case 0x14: fset(rd, rm == 0 ? fminf(a, b) : fmaxf(a, b)); FHALF(); frdy[rd] = fstart + 9; break;
	case 0x60: {
		float t = fround(a, rm);
		if (r2 == 0) *r = t != t || t >= 2147483648.0f ? 0x7FFFFFFF : t < -2147483648.0f ? 0x80000000 : (uint32_t)(int32_t)t;
		else *r = t != t || t >= 4294967296.0f ? 0xFFFFFFFF : t <= 0 ? 0 : (uint32_t)t;
		*wr = 1; FHALF(); xrdy[rd] = fstart + 5;
	} break;
	case 0x68: fset(rd, r2 == 0 ? (float)(int32_t)x[r1] : (float)x[r1]); FHALF(); frdy[rd] = fstart + 9; break;
	case 0x70:
		if (rm == 0) *r = fr[r1];
		else if (rm == 1) {
			uint32_t v = fr[r1], e = v >> 23 & 255, m = v & 0x7FFFFF, sg = v >> 31;
			*r = e == 255 ? (m ? (m >> 22 ? 1u << 9 : 1u << 8) : sg ? 1 : 1u << 7) : e == 0 ? (m ? (sg ? 4 : 1u << 5) : (sg ? 8 : 16)) : (sg ? 2 : 1u << 6);
		} else return 0;
		*wr = 1; xrdy[rd] = fstart + 3; break;
	case 0x78: fr[rd] = x[r1]; frdy[rd] = fstart + 4; break;
	case 0x50: *r = rm == 2 ? a == b : rm == 1 ? a < b : rm == 0 ? a <= b : 0; *wr = 1; xrdy[rd] = fstart + 3; break;
	default: return 0;
	}
	return 1;
}

// a profile: instructions' clocks by address, 16 bytes a bin
static uint32_t prof[MEM >> 4], prof_i[MEM >> 4]; static int profiling; static uint64_t prof_from, idle;

static void run(void)
{
	uint64_t check = 0;
	while (!stop) {
		if (clk >= check) {
			check = clk + 2000;
			while (sc_i < sc_n && sc[sc_i].ms <= us_now() / 1000) {
				sc_t *s = &sc[sc_i++];
				if (s->kind == 0) { if (ev_w - ev_r < 63) evq[ev_w++ & 63] = s->ev; }
				else if (s->kind == 1) shot(s->shot);
				else if (s->kind == 3) { w32(s->ev, atoi(s->shot)); memset(dtag, 0xFF, sizeof(dtag)); }
				else settings = s->ev;
			}
			{ static int pg_reset; if (!pg_reset && getenv("NG_PGFROM") && us_now() / 1000 >= (uint32_t)atoi(getenv("NG_PGFROM"))) { pg_reset = 1; pg_in = pg_out = 0; pg_held = 0; if (pg_hist) { memset(pg_hist, 0, 1024); memset(pg_inh, 0, 1024); } } }
			if (tm_per && clk >= tm_next) { tm_irq = 1; tm_next += (uint64_t)tm_per * MHZ; }
			pcm_run();
			wt_run();
			esp_run();
			real_time();
			if (clk >= end_clk) { snprintf(why, sizeof(why), "(time is up)"); return; }
			if (mstatus & 8) {
				if (tm_irq && mie & 1 << 7) trap(0x80000007, 0);
				else if (pf_n < pf_low && extmask & 1 && mie & 1 << 11) trap(0x8000000B, 0);
			}
		}
		uint64_t c0 = clk;
		uint32_t p0 = pc;
		if (pc >= MEM || pc & 3) { trap(pc & 3 ? 0 : 1, pc); if (pc >= MEM) { snprintf(why, sizeof(why), "lost at %08X", p0); return; } continue; }
		if (!ihit(pc)) { imiss++; clk += LINE_COST + (sp_end > clk ? SP_SHARE : 0); }
		uint32_t in; memcpy(&in, ram + pc, 4);
		uint32_t rd = in >> 7 & 31, f3 = in >> 12 & 7, a = x[in >> 15 & 31], b = x[in >> 20 & 31], npc = pc + 4, r = 0;
		int32_t ii = (int32_t)in >> 20;
		int wr = 1;
		{	// wait for the sources
			uint32_t op = in & 127, s1 = in >> 15 & 31, s2 = in >> 20 & 31, f7 = in >> 25;
			uint64_t w = 0;
			if (op == 0x33 || op == 0x23 || op == 0x63) { w = xrdy[s1]; if (xrdy[s2] > w) w = xrdy[s2]; }
			else if (op == 0x13 || op == 0x03 || op == 0x67 || op == 0x07 || op == 0x73) w = xrdy[s1];
			else if (op == 0x27) { w = xrdy[s1]; if (frdy[s2] > w) w = frdy[s2]; }
			else if (op == 0x53) {
				if (f7 == 0x68 || f7 == 0x78) w = xrdy[s1];
				else { w = frdy[s1]; if (f7 != 0x2C && f7 != 0x60 && f7 != 0x70 && frdy[s2] > w) w = frdy[s2]; }
			}
			else if (op == 0x43 || op == 0x47 || op == 0x4B || op == 0x4F) { w = frdy[s1]; if (frdy[s2] > w) w = frdy[s2]; if (frdy[in >> 27] > w) w = frdy[in >> 27]; }
			if (w > clk) clk = w;
			fstart = clk;
		}
		clk++; icount++;
		switch (in & 127) {
		case 0x37: r = in & 0xFFFFF000; break;
		case 0x17: r = pc + (in & 0xFFFFF000); break;
		case 0x6F: r = npc; npc = pc + ((int32_t)(in & 0x80000000) >> 11 | (in & 0xFF000) | (in >> 9 & 0x800) | (in >> 20 & 0x7FE)); clk += 1; break;
		case 0x67: r = npc; npc = (a + ii) & ~1u; clk += 3; break;
		case 0x63: {
			int t = 0; wr = 0;
			switch (f3) { case 0: t = a == b; break; case 1: t = a != b; break; case 4: t = (int32_t)a < (int32_t)b; break; case 5: t = (int32_t)a >= (int32_t)b; break; case 6: t = a < b; break; case 7: t = a >= b; break; }
			int back = in >> 31;
			if (t) npc = pc + ((int32_t)(in & 0x80000000) >> 19 | (in << 4 & 0x800) | (in >> 20 & 0x7E0) | (in >> 7 & 0x1E));
			if (t != back) clk += 3; else if (t) clk += 1;    // (measured: a wrong guess 3, a jump back 1)
		} break;
		case 0x03: {
			uint32_t ad = a + ii, v;
			if ((f3 & 3) == 1 && ad & 1 || (f3 & 3) == 2 && ad & 3) { trap(4, ad); continue; }
			if (ad >> 28 < 8 && !mem_ok(ad)) { trap(5, ad); continue; }
			v = load(ad, 0);
			r = f3 == 0 ? (uint32_t)(int8_t)v : f3 == 1 ? (uint32_t)(int16_t)v : f3 == 4 ? (uint8_t)v : f3 == 5 ? (uint16_t)v : v;
			xrdy[rd] = fstart + 3;
		} break;
		case 0x23: {
			uint32_t ad = a + (((int32_t)in >> 25) << 5 | (in >> 7 & 31));
			if (f3 == 1 && ad & 1 || f3 == 2 && ad & 3) { trap(6, ad); continue; }
			if (ad >> 28 < 8 && !mem_ok(ad) || ad < 0x480) { trap(7, ad); continue; }
			store(ad, b, 1 << f3); wr = 0;
		} break;
		case 0x13: switch (f3) {
			case 0: r = a + ii; break; case 1: r = a << (ii & 31); break; case 2: r = (int32_t)a < ii; break; case 3: r = a < (uint32_t)ii; break;
			case 4: r = a ^ ii; break; case 5: r = in >> 30 & 1 ? (uint32_t)((int32_t)a >> (ii & 31)) : a >> (ii & 31); break; case 6: r = a | ii; break; case 7: r = a & ii; break;
		} break;
		case 0x33:
			if (in >> 25 == 1) switch (f3) {
				case 0: r = a * b; break; case 1: r = (uint64_t)((int64_t)(int32_t)a * (int32_t)b) >> 32; break;
				case 2: r = (uint64_t)((int64_t)(int32_t)a * (int64_t)(uint64_t)b) >> 32; break; case 3: r = (uint64_t)a * b >> 32; break;
				case 4: r = !b ? ~0u : a == 0x80000000 && b == ~0u ? a : (uint32_t)((int32_t)a / (int32_t)b); clk += 34; break;
				case 5: r = b ? a / b : ~0u; clk += 34; break;
				case 6: r = !b ? a : a == 0x80000000 && b == ~0u ? 0 : (uint32_t)((int32_t)a % (int32_t)b); clk += 34; break;
				case 7: r = b ? a % b : a; clk += 34; break;
			} else switch (f3) {
				case 0: r = in >> 30 & 1 ? a - b : a + b; break; case 1: r = a << (b & 31); break; case 2: r = (int32_t)a < (int32_t)b; break; case 3: r = a < b; break;
				case 4: r = a ^ b; break; case 5: r = in >> 30 & 1 ? (uint32_t)((int32_t)a >> (b & 31)) : a >> (b & 31); break; case 6: r = a | b; break; case 7: r = a & b; break;
			}
			break;
		case 0x0F: wr = 0; if (in == 0x500F) { memset(dtag, 0xFF, sizeof(dtag)); clk += 128; } break;
		case 0x73:
			if (in == 0x30200073) { mstatus = (mstatus & ~8u) | (mstatus >> 4 & 8) | 0x80; npc = mepc; wr = 0; clk += 3; check = 0; }
			else if (f3) {
				uint32_t *c = csr(in >> 20), o = *c, v = f3 & 4 ? in >> 15 & 31 : a;
				switch (f3 & 3) { case 1: *c = v; break; case 2: *c = o | v; break; case 3: *c = o & ~v; break; }
				r = o; check = 0;
			} else { trap(in == 0x73 ? 11 : 3, pc); continue; }
			break;
		case 0x07: case 0x27: {             // FLW, FSW
			uint32_t ad = a + ((in & 127) == 7 ? (uint32_t)ii : (uint32_t)(((int32_t)in >> 25) << 5 | (in >> 7 & 31)));
			if (f3 != 2 || !(mstatus & 0x6000)) { trap(2, in); continue; }
			if (ad & 3) { trap((in & 127) == 7 ? 4 : 6, ad); continue; }
			if (ad >> 28 < 8 && !mem_ok(ad)) { trap((in & 127) == 7 ? 5 : 7, ad); continue; }
			if ((in & 127) == 7) { fr[rd] = load(ad, 4); frdy[rd] = fstart + 7; }
			else store(ad, fr[in >> 20 & 31], 4);
			wr = 0;
		} break;
		case 0x43: case 0x47: case 0x4B: case 0x4F: case 0x53:
			if (!(mstatus & 0x6000)) { trap(2, in); continue; }
			wr = 0;
			if (!fpu(in, &r, &wr)) { trap(2, in); continue; }
			break;
		default: trap(2, in); continue;
		}
		if (((in & 127) == 0x13 || ((in & 127) == 0x33 && in >> 25 == 0)) && (f3 == 1 || f3 == 5)) xrdy[rd] = fstart + 2;
		else if ((in & 127) == 0x33 && in >> 25 == 1 && f3 < 4) xrdy[rd] = fstart + 3;
		if (wr && rd) x[rd] = r;
		pc = npc;
		if (profiling && clk >= prof_from) { prof[p0 >> 4] += clk - c0; prof_i[p0 >> 4]++; }
	}
}

// the game's memory at the end: Doom's zone, by tag (zone: where mainzone is)
static void zone_report(uint32_t zone)
{
	uint32_t z = r32(zone), b = r32(z + 4 + 16), t[12] = { 0 }, big = 0;
	for (int n = 0; b != z + 4 && n < 100000; n++, b = r32(b + 16)) {
		uint32_t size = r32(b), tag = r32(b + 8);
		t[tag < 12 ? tag : 0] += size;
		if (tag == 4 && size > big) big = size;
		if (getenv("NG_ZONE") && (tag != 7 && tag != 8)) printf("%06X tag %u %u user %X %.8s: %08X %08X %08X %08X\n", b, tag, size, r32(b + 4), r32(b + 4) > 20 ? (char *)ram + r32(b + 4) - 20 : "", r32(b + 24), r32(b + 28), r32(b + 32), r32(b + 36));
	}
	printf("memory, KB: all %u; static %u, sound %u, music %u, free %u (largest %u), level %u, special %u, cache %u\n", r32(z) >> 10, t[1] >> 10, t[2] >> 10, t[3] >> 10, t[4] >> 10, big >> 10, t[5] >> 10, t[6] >> 10, (t[7] + t[8]) >> 10);
}

int main(int argc, char **argv)
{
	FILE *f; char p[400]; uint32_t n;
	if (argc < 5) { printf("ngemu game.bin folder out seconds [key=value ...] [-s script] [-p ms] [-S settings] [-P from_ms]\n"); return 2; }
	folder = argv[2]; outdir = argv[3];
	if (!(f = fopen(argv[1], "rb"))) return 2;
	memset(ram, 0xA5, MEM);                    // (not zero: as the SRAM may be)
	paged = calloc(1, PG_SIZE);
	pi_there = getenv("NG_PI") ? 1 : 0;
	if (getenv("NG_PGHIST")) pg_hist = calloc(256, 4);
	if (getenv("NG_DIRTYLOG")) pg_dlog = fopen(getenv("NG_DIRTYLOG"), "w");
	n = fread(ram, 1, MEM, f); fclose(f);
	end_clk = (uint64_t)(atof(argv[4]) * 1e6) * MHZ;
	uint32_t zone = 0;
	char *a = (char *)ram + 0x480;             // game_header.args
	a[0] = 0;
	for (int i = 5; i < argc; i++) {
		if (!strcmp(argv[i], "-s")) script(argv[++i]);
		else if (!strcmp(argv[i], "-p")) every = atoi(argv[++i]);
		else if (!strcmp(argv[i], "-S")) settings = strtoul(argv[++i], 0, 16);
		else if (!strcmp(argv[i], "-Z")) zone = strtoul(argv[++i], 0, 16);
		else if (!strcmp(argv[i], "-P")) { profiling = 1; prof_from = (uint64_t)atoi(argv[++i]) * 1000 * MHZ; }
		else { strcat(a, argv[i]); strcat(a, "\n"); }
	}
	snprintf(p, sizeof(p), "%s/opl.txt", outdir); fopl = fopen(p, "w");
	snprintf(p, sizeof(p), "%s/pcm.raw", outdir); fpcm = fopen(p, "wb");
	wt_init();
	esp_init();
	if (getenv("NG_IW")) iways = atoi(getenv("NG_IW")) > 1 ? 2 : 1;
	if (getenv("NG_IC")) { isets = atoi(getenv("NG_IC")) / 32 / iways; if (isets < 1) isets = 1; if (isets > 1024) isets = 1024; }
	if (getenv("NG_DW")) dways = atoi(getenv("NG_DW")) > 1 ? 2 : 1;
	if (getenv("NG_DC")) { dsets = atoi(getenv("NG_DC")) / 32 / dways; if (dsets < 1) dsets = 1; if (dsets > 1024) dsets = 1024; }
	memset(itag, 0xFF, sizeof(itag)); memset(dtag, 0xFF, sizeof(dtag));
	run();
	shot("last");
	if (zone) zone_report(zone);
	{ uint32_t i = MEM - 65536; while (i < MEM && ram[i] == 0xA5) i++; printf("stack: %u bytes of 65536\n", MEM - i); }
	if (udp_out) printf("network: %llu packets out, %llu in; %u resets of the module\n", (unsigned long long)udp_out, (unsigned long long)udp_in, esp_resets);
	if (fopl) fclose(fopl);
	if (fpcm) fclose(fpcm);
	if (fwt) { fclose(fwt); printf("synth: %d voices at most, peak %d, %d samples clipped\n", wt_most, wt_peak, wt_clip); }
	printf("\nended at %.3f s: %s\n", us_now() / 1e6, why);
	printf("%llu M instructions, %.2f clocks each; %.1f code and %.1f data lines a thousand, %.0f%% stores, %.0f%% loads\n",
		(unsigned long long)(icount / 1000000), (double)clk / icount, imiss * 1e3 / icount, dmiss * 1e3 / icount, stores * 100.0 / icount, loads * 100.0 / icount);
	if (pg_hist) for (int i = 0; i < 256; i++) if (pg_hist[i] || pg_inh[i]) printf("  window +%3u KB: %u in, %u written back\n", i * 256, pg_inh[i], pg_hist[i]);
	if (pg_in) printf("pager: %u pages in, %u out, %.1f s held\n", pg_in, pg_out, pg_held / (MHZ * 1e6));
	if (pg_rings) printf("pi 3D maths: %llu rings, %.1f s\n", (unsigned long long)pg_rings, pg_ringClk / (MHZ * 1e6));
	if (sp_runs) printf("span engine: the CPU's writes waited %.2f s\n", wq_wait / (MHZ * 1e6));
	if (sp_runs) printf("span engine: %llu runs, %llu pixels; the CPU waited %.2f s for room, %llu polls busy\n", (unsigned long long)sp_runs, (unsigned long long)sp_pix, sp_full / (MHZ * 1e6), (unsigned long long)sp_polls);
	printf("%llu pictures, %llu reads, %llu KB read, %llu samples missing\n", (unsigned long long)frames_done, (unsigned long long)rd_reqs, (unsigned long long)(rd_bytes >> 10), (unsigned long long)underruns);
	// pictures a second, for each two seconds
	if (frames_done) { printf("rate:"); uint32_t i = 0; for (uint32_t t = 0; t <= us_now() / 2000000; t++) { int c = 0; while (i < frames_done && i < 200000 && frame_log[i] / 2000000 == t) { c++; i++; } printf(" %.0f", c / 2.0); } printf("\n"); }
	snprintf(p, sizeof(p), "%s/frames.txt", outdir); if ((f = fopen(p, "w"))) { for (uint32_t i = 0; i < frames_done && i < 200000; i++) fprintf(f, "%u\n", frame_log[i]); fclose(f); }
	if (profiling) { snprintf(p, sizeof(p), "%s/prof.txt", outdir); f = fopen(p, "w"); for (uint32_t i = 0; i < MEM >> 4; i++) if (prof[i]) fprintf(f, "%x %u %u\n", i << 4, prof[i], prof_i[i]); fclose(f); }
	return 0;
}
