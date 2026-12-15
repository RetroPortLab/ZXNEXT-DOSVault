// NEXTDOSVAULT: Quake's system, picture, sound and input drivers (the parts
// that sys_*.c, vid_*.c, snd_*.c and in_*.c are on a PC), on game/lib/ngame.h
//
// GPL-2.0 or later
#include "quakedef.h"
#include "d_local.h"
#include "ngame.h"

#define GAME_DIR_DEFAULT "/nextdosvault/quake"

// ============================================================ memory
unsigned next_hunk_bytes;
int next_span;                            // the core has the span engine (2: with its depth mode)
cvar_t next_span_on = {"span", "1"};      // and the console lets it draw
int next_paged;                           // the hunk is in the Pi's memory

// The program, its stack, the C library's heap, the picture's buffers and the
// surface cache are in the SRAM's first 2 MB (game.ld).  With the Pi there, the
// second 2 MB are the pager's pool and the hunk (where Quake keeps a level, its
// models and its sounds) is in the Pi's memory behind it; without, the hunk is
// those 2 MB, which hold only the smaller levels.
#define POOL      ((void *)0x200000)
#define POOL_SETS 128                     // x 16 KB: 2 MB
#define PAGED_HUNK (32u << 20)

static void *hunk_take(unsigned *bytes)
{
	const char *a = ng_arg("mem", 0);         // (MB, for tests)
	if (!ng_arg("nopager", 0) && ng_pager_on(POOL, POOL_SETS)) {
		next_paged = 1;
		*bytes = a && atoi(a) > 0 && atoi(a) <= NG_PAGED_MB ? atoi(a) << 20 : PAGED_HUNK;
		return NG_PAGED;
	}
	*bytes = 0x200000;
	return POOL;
}

// ============================================================ files
// Sys_File*: the card's files by ngame.h's handles.  The control CPU writes
// what is read straight into the SRAM, so reading past it goes by a bounce buffer.
#define HANDLES 8
static struct { int h; uint32_t at, size; } fh[HANDLES];
static uint8_t bounce[16384] __attribute__((aligned(32)));

static int fh_new(void)
{
	for (int i = 0; i < HANDLES; i++) if (!fh[i].h) return i;
	Sys_Error("Too many files open");
	return -1;
}

int Sys_FileOpenRead(char *path, int *hndl)
{
	int i = fh_new(), h = ng_open(path, NG_RD);
	if (h < 0) { *hndl = -1; return -1; }
	fh[i].h = h + 1; fh[i].at = 0; fh[i].size = ng_size(h);
	*hndl = i;
	return fh[i].size;
}

int Sys_FileOpenWrite(char *path)
{
	int i = fh_new(), h = ng_open(path, NG_WR);
	if (h < 0) Sys_Error("Can't write %s", path);
	fh[i].h = h + 1; fh[i].at = 0; fh[i].size = 0;
	return i;
}

void Sys_FileClose(int i) { if (i >= 0 && i < HANDLES && fh[i].h) { ng_close(fh[i].h - 1); fh[i].h = 0; } }
void Sys_FileSeek(int i, int position) { fh[i].at = position; }

static int in_sram(const void *p, int n) { return (uint32_t)p + n <= 0x400000u; }       // (not the paged memory)

int Sys_FileRead(int i, void *dest, int count)
{
	int done = 0;
	if (in_sram(dest, count)) done = ng_read(fh[i].h - 1, fh[i].at, dest, count);
	else while (done < count) {
		int n = count - done > (int)sizeof(bounce) ? (int)sizeof(bounce) : count - done;
		int r = ng_read(fh[i].h - 1, fh[i].at + done, bounce, n);
		if (r <= 0) break;
		memcpy((uint8_t *)dest + done, bounce, r);
		done += r;
		if (r < n) break;
	}
	if (done < 0) return -1;
	fh[i].at += done;
	return done;
}

int Sys_FileWrite(int i, void *data, int count)
{
	int done = 0;
	if (in_sram(data, count)) done = ng_write(fh[i].h - 1, fh[i].at, data, count);
	else while (done < count) {
		int n = count - done > (int)sizeof(bounce) ? (int)sizeof(bounce) : count - done;
		memcpy(bounce, (uint8_t *)data + done, n);
		int r = ng_write(fh[i].h - 1, fh[i].at + done, bounce, n);
		if (r <= 0) break;
		done += r;
	}
	if (done < 0) return -1;
	fh[i].at += done;
	return done;
}

int Sys_FileTime(char *path)
{
	int h = ng_open(path, NG_RD);
	if (h < 0) return -1;
	ng_close(h);
	return 1;
}

void Sys_mkdir(char *path) {}             // (the menu makes the saves' folder)

// ============================================================ system
void Sys_MakeCodeWriteable(unsigned long startaddr, unsigned long length) {}
void Sys_HighFPPrecision(void) {}
void Sys_LowFPPrecision(void) {}
char *Sys_ConsoleInput(void) { return NULL; }
void Sys_Sleep(void) {}

void Sys_Error(char *error, ...)
{
	static char text[100];
	va_list a;
	va_start(a, error);
	vsnprintf(text, sizeof(text), error, a);
	va_end(a);
	ng_log(text);
	if (!next_paged && (strstr(text, "Hunk") || strstr(text, "Cache")))
		ng_exit("Not enough memory: Quake needs the Pi for this");
	ng_exit(text);
}

// the console's text, a line at a time, into the log
void Sys_Printf(char *fmt, ...)
{
	static char line[120];
	static int at;
	char text[1024];
	va_list a;
	va_start(a, fmt);
	vsnprintf(text, sizeof(text), fmt, a);
	va_end(a);
	for (char *p = text; *p; p++) {
		char c = *p & 0x7F;                 // (Quake's coloured letters)
		if (c == '\n' || at == sizeof(line) - 1) { line[at] = 0; if (at) ng_log(line); at = 0; }
		if (c >= ' ') line[at++] = c;
	}
}

void Sys_Quit(void) { ng_exit(0); }

// seconds, from the microseconds' register (which stops while the menu is open)
double Sys_FloatTime(void)
{
	static uint32_t last;
	static uint64_t total;
	uint32_t now = NG_US;
	total += now - last;
	last = now;
	return total * 1e-6;
}

// ============================================================ picture
viddef_t vid;
unsigned short d_8to16table[256];
unsigned d_8to24table[256];

static byte vid_buffer[NG_W * NG_H] __attribute__((aligned(32)));
static short zbuffer[NG_W * NG_H];
// (0.31) 128 KB of the surface cache's room hold what the map writes every
// picture (model.h edgecache, surfvis, leafkey), which in the hunk would send
// pages back to the Pi: the biggest id1 map (e3m5) needs about 101 KB
#define FAST_SIZE (128 * 1024)
// (0.34) and 64 KB hold the underwater picture (r_main.c's warpbuffer), which was on the
// stack: Quake's deepest stack (R_RenderView_, R_EdgeDrawing, R_ScanEdges) was 300 KB, past
// the 290 KB left above the program's memory, over the heap and the end of the program's
// variables; now about 240 KB
#define WARP_SIZE (WARP_WIDTH * WARP_HEIGHT)
// (0.35) and 16 KB are the demo file's read buffer (cl_demo.c)
static byte surfcache[SURFCACHE_SIZE_AT_320X200 - FAST_SIZE - WARP_SIZE - 16384] __attribute__((aligned(32)));
char next_demobuf[16384] __attribute__((aligned(32)));
byte next_warpbuffer[WARP_SIZE] __attribute__((aligned(32)));
static byte fast[FAST_SIZE] __attribute__((aligned(16)));
static unsigned fast_used;
void next_fast_reset(void) { fast_used = 0; }
void *next_fast_alloc(unsigned bytes)
{
	bytes = (bytes + 15) & ~15u;
	if (fast_used + bytes > FAST_SIZE) return NULL;
	void *p = fast + fast_used;
	fast_used += bytes;
	memset(p, 0, bytes);
	return p;
}

void VID_SetPalette(unsigned char *palette) { ng_palette(palette); }
void VID_ShiftPalette(unsigned char *palette) { ng_palette(palette); }

static unsigned long long next_held;      // clocks the pager held the CPU (its count wraps at 44 s: added up each picture)
static uint32_t next_held_last;
static void next_held_add(void) { if (next_paged) { uint32_t n = NG_PG(6); next_held += n - next_held_last; next_held_last = n; } }

// (0.34) the profiler: with "prof 1", a timedemo samples where the processor is,
// 2,500 times a second, and writes prof.bin (counts per 64 bytes of program) to the saves folder
#define PROF_SHIFT 6
#define PROF_SPAN  0x80000                // the program's code lies below 512 KB
#define PROF_BINS  (PROF_SPAN >> PROF_SHIFT)
static cvar_t next_prof = {"prof", "0"};
static uint16_t prof[PROF_BINS];          // counts (16 KB, in fast memory, not the Pi's)
static volatile uint32_t prof_on, prof_n, prof_other;
static uint32_t prof_us;

static void prof_sample(void)             // in the timer's interrupt
{
	uint32_t pc = ng_irq_pc;
	if (pc < PROF_SPAN && prof[pc >> PROF_SHIFT] != 0xFFFF) prof[pc >> PROF_SHIFT]++; else prof_other++;
	prof_n++;
}

static void prof_start(void)
{
	if (!next_prof.value) return;
	memset(prof, 0, sizeof(prof));
	prof_n = prof_other = 0;
	prof_us = NG_US;
	prof_on = 1;
	NG_TIMER = 400;                       // us: 2,500 a second
	ng_irq_on(1 << 7);
}

static void prof_stop(void)
{
	if (!prof_on) return;
	NG_TIMER = 0;
	NG_TIMER_ACK = 1;
	prof_on = 0;
	uint32_t hdr[8], sum = 0;
	for (uint32_t *w = (uint32_t *)0x800; w < (uint32_t *)0x60000; w++) sum = sum * 31 + *w;   // which build
	hdr[0] = 0x4650514E; hdr[1] = 2; hdr[2] = PROF_SHIFT; hdr[3] = PROF_BINS;
	hdr[4] = prof_n; hdr[5] = prof_other; hdr[6] = sum; hdr[7] = NG_US - prof_us;
	char path[MAX_OSPATH];
	snprintf(path, sizeof(path), "%s/prof.bin", com_gamedir);
	int f = Sys_FileOpenWrite(path);
	Sys_FileWrite(f, hdr, sizeof(hdr));
	Sys_FileWrite(f, prof, sizeof(prof));
	Sys_FileClose(f);
	// the busiest places, for a photo
	Con_Printf("Profile: %u samples, written to %s\n", (unsigned)prof_n, path);
	uint32_t shown[6];
	for (int k = 0; k < 6; k++) {
		uint32_t best = 0, at = 0;
		for (uint32_t i = 0; i < PROF_BINS; i++) {
			int seen = 0;
			for (int j = 0; j < k; j++) if (shown[j] == i) seen = 1;
			if (!seen && prof[i] > best) { best = prof[i]; at = i; }
		}
		shown[k] = at;
		Con_Printf("  %05x %u.%u%%\n", (unsigned)(at << PROF_SHIFT), (unsigned)(best * 100 / (prof_n | !prof_n)), (unsigned)(best * 1000 / (prof_n | !prof_n) % 10));
	}
}

// (0.31) the Pi's share of a timedemo: counted from its first frame, shown with its result
static uint32_t mark_in, mark_out;
static unsigned long long mark_held;
void Next_PagerMark(void)
{
	prof_start();
	if (!next_paged) return;
	next_held_add();
	mark_in = NG_PG(3); mark_out = NG_PG(4); mark_held = next_held;
}
void Next_PagerReport(void)
{
	if (next_paged) {
		next_held_add();
		uint32_t held = (uint32_t)((next_held - mark_held) / 9600000u);
		Con_Printf("Pi: %u pages in, %u out, waited %u.%u s\n", (unsigned)(NG_PG(3) - mark_in), (unsigned)(NG_PG(4) - mark_out), held / 10, held % 10);
	}
	prof_stop();
}

// console: next - what the core gives Quake (0.30)
static void Next_Status_f(void)
{
	next_held_add();
	Con_Printf("Span engine: %s\n", !next_span ? "none (core 0.26 or later)"
	           : next_span_on.value ? (next_span >= 2 ? "on, with depth" : "on") : "off (span 1 turns it on)");
	if (next_paged) {
		uint32_t held = (uint32_t)(next_held / 9600000u);   // tenths of a second
		Con_Printf("Pi memory: on, %d MB for Quake\n", (int)(next_hunk_bytes >> 20));
		Con_Printf("  pages in %u, out %u, retries %u\n", (unsigned)NG_PG(3), (unsigned)NG_PG(4), (unsigned)NG_PG(5));
		Con_Printf("  Quake waited %u.%u s for the Pi\n", held / 10, held % 10);
	} else
		Con_Printf("Pi memory: off (%s), 2 MB for Quake\n", ng_arg("nopager", 0) ? "nopager" : (NG_PG(0) & 1) ? "Pi failed" : "no Pi");
}

void VID_Init(unsigned char *palette)
{
	vid.maxwarpwidth = vid.width = vid.conwidth = NG_W;
	vid.maxwarpheight = vid.height = vid.conheight = NG_H;
	vid.aspect = ((float)vid.height / (float)vid.width) * (320.0f / 240.0f);
	vid.numpages = 1;
	vid.fullbright = 256 - LittleLong(*((int *)host_colormap + 2048));
	{	// (0.32) a copy on a 256-byte boundary: r_surf.c's light loops need it
		byte *c = Hunk_AllocName(64 * 256 + 1 + 256, "colormap");
		c = (byte *)(((unsigned)c + 255) & ~255u);
		memcpy(c, host_colormap, 64 * 256 + 1);
		vid.colormap = c;
	}
	vid.buffer = vid.conbuffer = vid_buffer;
	vid.rowbytes = vid.conrowbytes = NG_W;
	d_pzbuffer = zbuffer;
	D_InitCaches(surfcache, sizeof(surfcache));
	next_span = ng_span_there() && !ng_arg("nospan", 0) ? ((NG_SP(0) & NG_SP_HAS_DEPTH) ? 2 : 1) : 0;   // the core's span engine (0.26) draws the walls' and floors' pixels
	Cvar_RegisterVariable(&next_span_on);   // console: span 0 / span 1
	Cvar_RegisterVariable(&next_prof);      // console: prof 1, then timedemo demo1
	Cmd_AddCommand("next", Next_Status_f);  // console: next
	Next_Status_f();
	VID_SetPalette(palette);
}

void VID_Shutdown(void) {}
void VID_Update(vrect_t *rects) { ng_show(vid_buffer, 0); next_held_add(); }
void VID_HandlePause(qboolean pause) {}

// the disc while loading: straight onto the screen, and taken off again
void D_BeginDirectRect(int x, int y, byte *pbitmap, int width, int height)
{
	for (int r = 0; r < height; r++)
		for (int c = 0; c < width; c++)
			NG_FRAME[(y + r) * NG_W + x + c] = pbitmap[r * width + c];
}

void D_EndDirectRect(int x, int y, int width, int height)
{
	for (int r = 0; r < height; r++)
		for (int c = 0; c < width; c++)
			NG_FRAME[(y + r) * NG_W + x + c] = vid_buffer[(y + r) * NG_W + x + c];
}

// ============================================================ sound
// Quake mixes ahead into a ring; the sample queue's interrupt takes from it.
#define RATE    11025
#define FRAMES  8192                      // the ring: 0.74 s, two channels of 16 bits
#define CHUNK   128
#define QUEUE   384
static int16_t ring[FRAMES * 2] __attribute__((aligned(32)));
static volatile uint32_t ring_pos;        // in frames

static void irq(uint32_t cause)
{
	if (cause == 7) { NG_TIMER_ACK = 1; if (prof_on) prof_sample(); return; }
	uint32_t p = ring_pos;
	for (int i = 0; i < CHUNK; i++, p = (p + 1) & (FRAMES - 1))
		ng_pcm(ring[p * 2], ring[p * 2 + 1]);
	ring_pos = p;
}

qboolean SNDDMA_Init(void)
{
	shm = &sn;
	shm->splitbuffer = 0;
	shm->channels = 2;
	shm->samplebits = 16;
	shm->speed = RATE;
	shm->samples = FRAMES * 2;
	shm->samplepos = 0;
	shm->submission_chunk = 1;
	shm->soundalive = true;
	shm->gamealive = true;
	shm->buffer = (unsigned char *)ring;
	memset(ring, 0, sizeof(ring));
	ng_pcm_rate(RATE);
	ng_irq = irq;
	__asm__ volatile("csrw 0xBC0, %0" :: "r"(1));      // of the outside interrupts, the sound's
	NG_PCM_LOW = QUEUE;
	ng_irq_on(1 << 11);
	return true;
}

int SNDDMA_GetDMAPos(void)
{
	shm->samplepos = ring_pos * 2;
	return shm->samplepos;
}

void SNDDMA_Shutdown(void) { NG_PCM_LOW = 0; }
void SNDDMA_Submit(void) {}

// ============================================================ input
// PC scan codes (set 1) to Quake's keys; the pads come as keys too, as the
// menu's Controls page says
static const byte plain[0x59] = {
	0, K_ESCAPE, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', K_BACKSPACE, K_TAB,
	'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', K_ENTER, K_CTRL, 'a', 's',
	'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`', K_SHIFT, '\\', 'z', 'x', 'c', 'v',
	'b', 'n', 'm', ',', '.', '/', K_SHIFT, '*', K_ALT, ' ', 0, K_F1, K_F2, K_F3, K_F4, K_F5,
	K_F6, K_F7, K_F8, K_F9, K_F10, K_PAUSE, 0, K_HOME, K_UPARROW, K_PGUP, '-', K_LEFTARROW, '5', K_RIGHTARROW, '+', K_END,
	K_DOWNARROW, K_PGDN, K_INS, K_DEL, 0, 0, '\\', K_F11, K_F12 };

static int extended(int c)
{
	switch (c) {
	case 0x1C: return K_ENTER;
	case 0x1D: return K_CTRL;
	case 0x35: return '/';
	case 0x38: return K_ALT;
	case 0x47: return K_HOME;
	case 0x48: return K_UPARROW;
	case 0x49: return K_PGUP;
	case 0x4B: return K_LEFTARROW;
	case 0x4D: return K_RIGHTARROW;
	case 0x4F: return K_END;
	case 0x50: return K_DOWNARROW;
	case 0x51: return K_PGDN;
	case 0x52: return K_INS;
	case 0x53: return K_DEL;
	}
	return 0;
}

static int mouse_dx, mouse_dy, mouse_held;

void Sys_SendKeyEvents(void)
{
	ng_event e;
	while (ng_event_get(&e)) {
		if (e.type == NG_EV_KEY) {
			int k = e.code & 0x80 ? extended(e.code & 0x7F) : e.code < sizeof(plain) ? plain[e.code] : 0;
			if (k) Key_Event(k, e.down);
		} else if (e.type == NG_EV_MOUSE) {
			mouse_dx += e.dx;
			mouse_dy -= e.dy;                 // (up is positive; Quake's is down)
			for (int b = 0; b < 3; b++)
				if (((e.buttons ^ mouse_held) >> b) & 1) Key_Event(K_MOUSE1 + b, (e.buttons >> b) & 1);
			mouse_held = e.buttons;
		}
	}
}

void IN_Init(void) {}
void IN_Shutdown(void) {}
void IN_Commands(void) {}

void IN_Move(usercmd_t *cmd)
{
	float mx = mouse_dx * sensitivity.value, my = mouse_dy * sensitivity.value;
	mouse_dx = mouse_dy = 0;
	if ((in_strafe.state & 1) || (lookstrafe.value && (in_mlook.state & 1)))
		cmd->sidemove += m_side.value * mx;
	else
		cl.viewangles[YAW] -= m_yaw.value * mx;
	if (in_mlook.state & 1) V_StopPitchDrift();
	if ((in_mlook.state & 1) && !(in_strafe.state & 1)) {
		cl.viewangles[PITCH] += m_pitch.value * my;
		if (cl.viewangles[PITCH] > 80) cl.viewangles[PITCH] = 80;
		if (cl.viewangles[PITCH] < -70) cl.viewangles[PITCH] = -70;
	} else if ((in_strafe.state & 1) && noclip_anglehack)
		cmd->upmove -= m_forward.value * my;
	else
		cmd->forwardmove -= m_forward.value * my;
}

// ============================================================ start
// the folder the game's files are in: the menu's data file's (".../quake/id1/pak0.pak"
// or ".../quake/pak0.pak"), the saves' folder, and the menu's own arguments
char next_basedir[MAX_OSPATH], next_saves[MAX_OSPATH];
int next_flat;                            // the pak files beside the program's folder, not in id1

int main(int argc_, char **argv_)
{
	static quakeparms_t parms;
	static char *argv[48];
	int argc = 0;
	const char *a;

	snprintf(next_basedir, sizeof(next_basedir), "%s", (a = ng_arg("data", 0)) ? a : GAME_DIR_DEFAULT "/id1/pak0.pak");
	char *slash = strrchr(next_basedir, '/');
	if (slash) *slash = 0;
	slash = strrchr(next_basedir, '/');
	if (slash && !strcasecmp(slash + 1, "id1")) *slash = 0; else next_flat = 1;
	if ((a = ng_arg("saves", 0))) snprintf(next_saves, sizeof(next_saves), "%s", a);

	argv[argc++] = "quake";
	for (int i = 0; (a = ng_arg("arg", i)) && argc < 47; i++) argv[argc++] = (char *)a;
	argv[argc] = 0;

	parms.membase = hunk_take((unsigned *)&parms.memsize);
	next_hunk_bytes = parms.memsize;
	parms.basedir = next_basedir;
	COM_InitArgv(argc, argv);
	parms.argc = com_argc;
	parms.argv = com_argv;
	Host_Init(&parms);
	// (after the settings: the pad's Weapon before, and the mouse looks up and down)
	Cbuf_AddText("bind [ \"impulse 12\"\n+mlook\n");

	double old = Sys_FloatTime();
	for (;;) {
		double now = Sys_FloatTime();
		Host_Frame(now - old);
		old = now;
	}
}
