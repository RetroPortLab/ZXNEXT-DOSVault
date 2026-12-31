// NEXTDOSVAULT: the games' library (ngame.h), and newlib's way to the files
//
// GPL-2.0 or later
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include "ngame.h"
#include "service.h"

extern int main(int argc, char **argv);
extern char __heap_start[], __heap_end[];
extern char ng_args[896];

// ------------------------------------------------------------ requests
static game_request rq __attribute__((aligned(32)));
#define RQ ((volatile game_request *)NG_UNCACHED(&rq))

static struct { int h; uint32_t at; } fd_[8];        // newlib's descriptors 3 .. 10
static int async_on, async_res;          // a read started by ng_read_start (one at a time)

static int request(int op, int h, uint32_t at, const void *mem, uint32_t n)
{
	while (NG_REQUEST & 1) ;
	if (async_on) { async_res = RQ->result; async_on = 0; }
	RQ->op = op; RQ->h = h; RQ->at = at; RQ->mem = (uint32_t)mem; RQ->n = n; RQ->result = -1;
	(void)RQ->result;                     // (read back: the words are in the SRAM)
	NG_REQUEST = (uint32_t)&rq;
	while (NG_REQUEST & 1) ;
	return RQ->result;
}

static struct { uint8_t used; uint32_t size; } file[8];

// the control CPU reaches only the SRAM: what is elsewhere (the Pi's paged
// memory, 0.23) goes by these
static int in_sram(const void *p, uint32_t n) { uint32_t a = (uint32_t)p & 0x7FFFFFFFu; return a + n <= 0x400000u; }
static char path_copy[128];
static uint8_t bounce[4096] __attribute__((aligned(32)));

int ng_open(const char *path, int mode)
{
	if (!in_sram(path, sizeof(path_copy))) { strncpy(path_copy, path, sizeof(path_copy) - 1); path = path_copy; }
	int h = request(RQ_OPEN, 0, mode, path, 0);
	if (h >= 0 && h < 8) { file[h].used = 1; file[h].size = RQ->size; }
	return h;
}
int ng_size(int h) { return file[h].size; }
int ng_read(int h, uint32_t at, void *to, uint32_t n)
{
	if (!in_sram(to, n)) {
		uint32_t done = 0;
		while (done < n) {
			uint32_t k = n - done < sizeof(bounce) ? n - done : sizeof(bounce);
			int r = request(RQ_READ, h, at + done, bounce, k);
			ng_cache_flush();
			if (r <= 0) return done ? (int)done : r;
			memcpy((uint8_t *)to + done, bounce, r);
			done += r;
			if ((uint32_t)r < k) break;
		}
		return done;
	}
	int r = n ? request(RQ_READ, h, at, to, n) : 0;
	ng_cache_flush();
	return r;
}
// a read that goes on while the game does (the control CPU reads the card):
// into the SRAM only, and the game reads it through NG_UNCACHED, or after
// ng_cache_flush.  Any other request waits for it first.
int ng_read_start(int h, uint32_t at, void *to, uint32_t n)
{
	if (!in_sram(to, n)) return -1;
	while (NG_REQUEST & 1) ;
	if (async_on) { async_res = RQ->result; async_on = 0; }
	RQ->op = RQ_READ; RQ->h = h; RQ->at = at; RQ->mem = (uint32_t)to; RQ->n = n; RQ->result = -1;
	(void)RQ->result;
	NG_REQUEST = (uint32_t)&rq;
	async_on = 1;
	return 0;
}
int ng_read_poll(void)
{
	if (async_on) {
		if (NG_REQUEST & 1) return -2;
		async_res = RQ->result; async_on = 0;
	}
	return async_res;
}
int ng_fd_handle(int fd) { return fd >= 3 && fd < 11 && fd_[fd - 3].h ? fd_[fd - 3].h - 1 : -1; }

int ng_write(int h, uint32_t at, const void *from, uint32_t n)
{
	if (!in_sram(from, n)) {
		uint32_t done = 0;
		while (done < n) {
			uint32_t k = n - done < sizeof(bounce) ? n - done : sizeof(bounce);
			memcpy(bounce, (const uint8_t *)from + done, k);
			int r = ng_write(h, at + done, bounce, k);
			if (r <= 0) return done ? (int)done : r;
			done += r;
		}
		return done;
	}
	int r = n ? request(RQ_WRITE, h, at, from, n) : 0;
	if (r > 0 && at + r > file[h].size) file[h].size = at + r;
	return r;
}
void ng_close(int h) { request(RQ_CLOSE, h, 0, 0, 0); file[h].used = 0; }
int  ng_delete(const char *path) { if (!in_sram(path, sizeof(path_copy))) { strncpy(path_copy, path, sizeof(path_copy) - 1); path = path_copy; } return request(RQ_DELETE, 0, 0, path, 0); }
int  ng_dir(const char *path, uint32_t at, char *names, int n)
{
	// (the path goes in the same memory as the names come back in; memory the
	// control CPU can't reach: by way of the bounce buffer)
	char *b = in_sram(names, n) ? names : (char *)bounce;
	int bn = b == names ? n : (int)sizeof(bounce) < n ? (int)sizeof(bounce) : n;
	if (bn < 64 || strlen(path) >= (size_t)bn) return -1;
	strcpy(b, path);
	int r = request(RQ_DIR, 0, at, b, bn);
	if (r > 0 && b != names) memcpy(names, b, bn);
	return r;
}
void ng_log(const char *text) { request(RQ_LOG, 0, 0, text, 0); }
void ng_exit(const char *why) { request(RQ_EXIT, 0, 0, why, 0); for (;;) ; }

const char *ng_arg(const char *key, int n)
{
	// (each line was ended with a 0 by ng_main)
	size_t k = strlen(key);
	for (const char *p = ng_args; *p; p += strlen(p) + 1)
		if (!strncmp(p, key, k) && p[k] == '=' && !n--) return p + k + 1;
	return 0;
}

// ------------------------------------------------------------ picture
static uint8_t pal_rgb[768];
static int pal_bright = 99;             // (none sent yet)

// the menu's brightness, -4 .. 4: the colour's curve bent upwards, by quarters
// towards its square root, or downwards, towards its square
static int bright(int c, int b)
{
	if (!b) return c;
	if (b < 0) return c + (c - c * c / 255) * b / 4;
	int r = 0;                            // sqrt(c * 255)
	for (int bit = 128; bit; bit >>= 1) if ((r + bit) * (r + bit) <= c * 255) r += bit;
	return c + (r - c) * b / 4;
}

static void pal_send(void)
{
	pal_bright = NG_SET_BRIGHT(NG_SETTINGS);
	for (int i = 0; i < 256; i++)
		NG_PALETTE[i] = ((uint32_t)bright(pal_rgb[i * 3], pal_bright) << 16) |
		                ((uint32_t)bright(pal_rgb[i * 3 + 1], pal_bright) << 8) | bright(pal_rgb[i * 3 + 2], pal_bright);
}
void ng_palette(const uint8_t *rgb) { memcpy(pal_rgb, rgb, 768); pal_send(); }

// the frame rate: 4 x 6 digits, doubled, in the picture's brightest colour
static const uint16_t digit[10] = { 0x7B6F, 0x2C97, 0x73E7, 0x73CF, 0x5BC9, 0x79CF, 0x79EF, 0x7249, 0x7BEF, 0x7BCF };
static void fps_draw(int n)
{
	int hi = 0, best = -1;
	for (int i = 0; i < 256; i++) {
		int s = pal_rgb[i * 3] + 2 * pal_rgb[i * 3 + 1] + pal_rgb[i * 3 + 2];
		if (s > best) { best = s; hi = i; }
	}
	for (int d = 0, x = 310; d < 3 && (n || !d); d++, n /= 10, x -= 8)
		for (int r = 0; r < 5; r++)
			for (int c = 0; c < 3; c++)
				if ((digit[n % 10] >> (14 - r * 3 - c)) & 1)
					for (int k = 0; k < 4; k++) NG_FRAME[(2 + r * 2 + (k >> 1)) * NG_W + x + c * 2 + (k & 1)] = hi;
}

void ng_show(const void *pixels, int wait)
{
	static uint32_t t0, count, fps;
	uint32_t s = NG_SETTINGS;
	// the copy (2 ms) stays ahead of the beam when it begins in the blank
	if (wait || (s & NG_SET_VSYNC)) { uint32_t t = NG_US; while (!(NG_VBLANK & 1) && NG_US - t < 25000) ; }
	if (pal_bright != 99 && pal_bright != NG_SET_BRIGHT(s)) pal_send();
	const uint32_t *p = pixels;
	volatile uint32_t *q = (volatile uint32_t *)NG_FRAME;
	for (int i = 0; i < NG_W * NG_H / 4; i += 8, p += 8, q += 8) {
		uint32_t a = p[0], b = p[1], c = p[2], d = p[3], e = p[4], f = p[5], g = p[6], h = p[7];
		q[0] = a; q[1] = b; q[2] = c; q[3] = d; q[4] = e; q[5] = f; q[6] = g; q[7] = h;
	}
	NG_FINISHED = 1;
	count++;
	uint32_t now = NG_MS;
	if (now - t0 >= 1000) { fps = count * 1000 / (now - t0); count = 0; t0 = now; }
	if (s & NG_SET_FPS) fps_draw(fps);
}

// ------------------------------------------------------------ input
int ng_event_get(ng_event *e)
{
	uint32_t v = NG_EVENT;
	memset(e, 0, sizeof(*e));
	e->type = v >> 30;
	switch (e->type) {
	case NG_EV_KEY:   e->down = (v >> 8) & 1; e->code = v & 0xFF; break;
	case NG_EV_MOUSE: e->buttons = (v >> 24) & 7; e->dx = (int16_t)((int32_t)(v << 8) >> 20); e->dy = (int16_t)((int32_t)(v << 20) >> 20); break;
	case NG_EV_PAD:   e->buttons = (v >> 16) & 1; e->pad = v & 0xFFF; break;
	}
	return v != 0;
}

// ------------------------------------------------------------ sound
void ng_opl(int reg, int val)
{
	while (NG_OPL & 0x100) ;              // (its queue: 126 writes, 26 us each)
	NG_OPL = ((uint32_t)(reg & 0x1FF) << 8) | (val & 0xFF);
}
void ng_pcm_rate(int hz) { NG_PCM_RATE = (uint32_t)(((uint64_t)hz << 24) / 48000000u); }

// ------------------------------------------------------------ start, traps
void (*ng_irq)(uint32_t cause);
volatile uint32_t ng_irq_pc;              // where the interrupted program was (0.34)

// (0.57) the program's code and constants, watched: a sum of each 256 bytes,
// taken at the start (read past the caches).  ng_check_code() looks at some
// of them each call; a crash looks at all.  What changed goes to the log,
// with the 64 words as they are now, so it can be told what wrote there.
extern const uint32_t __ro_end[];
#define RO_MAX 4096                       // (1 MB)
static uint32_t ro_sum[RO_MAX];
static int ro_n, ro_at, ro_told;
static uint32_t ro_block(int b)
{
	const volatile uint32_t *p = (const volatile uint32_t *)NG_UNCACHED(b * 256);
	uint32_t s = 0;
	for (int i = 0; i < 64; i++) s = (s << 5 | s >> 27) ^ p[i];
	return s;
}
static void hex8(char *d, uint32_t v) { const char *hex = "0123456789ABCDEF"; for (int i = 0; i < 8; i++) d[i] = hex[(v >> (28 - i * 4)) & 15]; }
static int ro_report(int b)
{
	if (ro_block(b) == ro_sum[b]) return 0;
	if (ro_told >= 3) return 1;
	ro_told++;
	char t[80];
	const volatile uint32_t *p = (const volatile uint32_t *)NG_UNCACHED(b * 256);
	memcpy(t, "Code changed at 00000000, after 00000000 us:", 45);
	hex8(t + 16, b * 256); hex8(t + 32, NG_US);
	ng_log(t);
	for (int l = 0; l < 8; l++) {
		for (int i = 0; i < 8; i++) { hex8(t + i * 9, p[l * 8 + i]); t[i * 9 + 8] = ' '; }
		t[71] = 0;
		ng_log(t);
	}
	return 1;
}
void ng_check_code(int blocks)
{
	for (int i = 0; i < blocks && ro_n; i++) {
		if (ro_report(ro_at)) ro_sum[ro_at] = ro_block(ro_at);   // (told once)
		if (++ro_at == ro_n) ro_at = 0;
	}
}

void ng_trap(uint32_t cause, uint32_t pc, uint32_t val)
{
	if (cause >> 31) { ng_irq_pc = pc; if (ng_irq) ng_irq(cause & 0xFF); return; }
	static char t[64] = "Crash 00 at 00000000 (00000000), there 00000000";
	const char *hex = "0123456789ABCDEF";
	if (pc < 0x400000) hex8(t + 39, *(const volatile uint32_t *)NG_UNCACHED(pc & ~3u));
	else t[32] = 0;
	for (int b = 0; b < ro_n; b++) ro_report(b);
	t[6] = hex[(cause >> 4) & 15]; t[7] = hex[cause & 15];
	for (int i = 0; i < 8; i++) { t[12 + i] = hex[(pc >> (28 - i * 4)) & 15]; t[22 + i] = hex[(val >> (28 - i * 4)) & 15]; }
	ng_exit(t);
}

void ng_main(void)
{
	for (char *p = ng_args; *p; p++) if (*p == '\n') *p = 0;
	if ((NG_ID >> 16) != 0x4E47 || (NG_ID & 0xFFFF) != NG_CONTRACT) ng_exit("This game needs another core version");
#ifdef __riscv_flen
	{ uint32_t ms; __asm__ volatile("csrr %0, mstatus" : "=r"(ms)); if (!(ms & 0x6000)) ng_exit("This game needs core 0.24 or later"); }
#endif
	ro_n = (int)((uint32_t)__ro_end / 256);       // (whole blocks: the last may run into .data)
	if (ro_n > RO_MAX) ro_n = RO_MAX;
	for (int b = 0; b < ro_n; b++) ro_sum[b] = ro_block(b);
	char *argv[2] = { "game", 0 };
	main(1, argv);
	ng_exit(0);
}

// ------------------------------------------------------------ newlib

int _open(const char *path, int flags, int mode)
{
	(void)mode;
	int w = flags & O_ACCMODE, m = w == O_RDONLY ? NG_RD : (flags & (O_CREAT | O_TRUNC)) ? NG_WR : NG_RDWR;
	int i;
	for (i = 0; i < 8 && fd_[i].h; i++) ;
	if (i == 8) { errno = EMFILE; return -1; }
	int h = ng_open(path, m);
	if (h < 0) { errno = ENOENT; return -1; }
	fd_[i].h = h + 1;
	fd_[i].at = (flags & O_APPEND) ? ng_size(h) : 0;
	return i + 3;
}
static int fd_ok(int fd) { if (fd >= 3 && fd < 11 && fd_[fd - 3].h) return 1; errno = EBADF; return 0; }
int _close(int fd) { if (fd < 3) return 0; if (!fd_ok(fd)) return -1; ng_close(fd_[fd - 3].h - 1); fd_[fd - 3].h = 0; return 0; }
int _read(int fd, void *p, size_t n)
{
	if (fd < 3) return 0;
	if (!fd_ok(fd)) return -1;
	int r = ng_read(fd_[fd - 3].h - 1, fd_[fd - 3].at, p, n);
	if (r < 0) { errno = EIO; return -1; }
	fd_[fd - 3].at += r;
	return r;
}
int _write(int fd, const void *p, size_t n)
{
	if (fd < 3) {
		// text for people: the log, a line at a time
		static char line[80]; static unsigned at;
		for (size_t i = 0; i < n; i++) {
			char c = ((const char *)p)[i];
			if (c != '\n' && at < sizeof(line) - 1) line[at++] = c;
			if (c == '\n') { line[at] = 0; if (at) ng_log(line); at = 0; }
		}
		return n;
	}
	if (!fd_ok(fd)) return -1;
	int r = ng_write(fd_[fd - 3].h - 1, fd_[fd - 3].at, p, n);
	if (r < 0) { errno = EIO; return -1; }
	fd_[fd - 3].at += r;
	return r;
}
off_t _lseek(int fd, off_t to, int from)
{
	if (fd < 3) return 0;
	if (!fd_ok(fd)) return -1;
	uint32_t base = from == 0 ? 0 : from == 1 ? fd_[fd - 3].at : (uint32_t)ng_size(fd_[fd - 3].h - 1);
	return fd_[fd - 3].at = base + to;
}
int _fstat(int fd, struct stat *s)
{
	memset(s, 0, sizeof(*s));
	if (fd < 3) { s->st_mode = S_IFCHR; return 0; }
	if (!fd_ok(fd)) return -1;
	s->st_mode = S_IFREG; s->st_size = ng_size(fd_[fd - 3].h - 1);
	return 0;
}
int _isatty(int fd) { return fd < 3; }
int _unlink(const char *path) { return ng_delete(path) < 0 ? -1 : 0; }
int _getpid(void) { return 1; }
int _kill(int pid, int sig) { (void)pid; (void)sig; return -1; }
void _exit(int code) { (void)code; ng_exit(code ? "The game stopped with an error" : 0); }
void *_sbrk(ptrdiff_t n)
{
	static char *brk = __heap_start;
	if (brk + n > __heap_end) { errno = ENOMEM; return (void *)-1; }
	char *p = brk;
	brk += n;
	return p;
}
