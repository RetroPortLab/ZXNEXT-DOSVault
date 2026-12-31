// NEXTDOSVAULT: Descent's 3D drawing on the core's drawing unit, in place of
// the engine's texture mapper (texmap/) and bitmap scaler (2d/scale.cpp).
//
// A polygon is walked down its two sides here, as the engine did it, and each
// row becomes runs of pixels for the unit: 16 at a time, with the texture's
// place worked out exactly at the ends of each and a light of its own for every
// pixel (COUNT's bit 19).  The processor goes on while the unit draws, so what
// the processor itself draws or reads has to wait for it: next_draw_wait().
//
// The unit reads the SRAM only, and the game's pictures are in the Pi's memory,
// packed: those in use are kept here, unpacked.  It leaves out texel 0, where
// Descent's see-through colour is 255: they are kept the other way round
// (255 - the colour), and the tables that they go through as well.
// GPL-3.0 or later, with leave to be linked with the engine
// NEXT: -O2
#include "next_descent.h"
#include "2d/gr.h"
#include "2d/grdef.h"
#include "2d/palette.h"
#include "2d/rle.h"
#include "3d/3d.h"
#include "texmap/texmap.h"
#include "misc/error.h"
#include <malloc.h>

enum { LIT = 1 << 19, HOLES = 1 << 18, PAGE = 4096, PAGES = 160, TALLEST = 480 };
#define SHADE  NG_SP(36)
#define SHSTEP NG_SP(37)
#define CMAP   NG_SP(8)
#define MASK   NG_SP(9)
#define STRIDE NG_SP(10)

bool next_drawing;                              // the unit was given something since the last wait
int next_no_unit;                               // (a test: the engine's own drawing)
extern int Window_clip_right, Window_clip_bot;

static uint8_t fade[34 * 256] __attribute__((aligned(256)));    // gr_fade_table, the colours the other way round
static uint8_t turned[256] __attribute__((aligned(256)));       // 255 - the colour, alone
static float over[TALLEST + 1];                 // 1 / n

void next_draw_wait_now(void) { ng_span_finish(); next_drawing = false; }
void next_draw_finish(void) { next_draw_wait(); }
void next_draw_tables(void)
{
	next_draw_wait();
	for (int l = 0; l < 34; l++) for (int c = 0; c < 256; c++) fade[l * 256 + c] = gr_fade_table[l * 256 + 255 - c];
	for (int c = 0; c < 256; c++) turned[c] = 255 - c;
	over[0] = 1;
	for (int n = 1; n <= TALLEST; n++) over[n] = 1.0f / n;
}

// ------------------------------------------------------------ the pictures in use
static uint8_t *pool;
static int pages, frame_no = 1;
static struct { const uint8_t *of; uint16_t frame; uint8_t n, first; } page[PAGES];     // of: the packed picture; n: its pages (0: none)

void next_pictures_start(void)
{
	// what room there is now, less what a level and the menus will want
	extern char __heap_end[];
	extern void *_sbrk(ptrdiff_t n) __asm__("_sbrk");
	const int left = __heap_end - (char *) _sbrk(0) - NEXT_ROOM;
	pages = left / PAGE;
	if (pages > PAGES) pages = PAGES;
	if (pages < 24) pages = 24;
	pool = (uint8_t *) next_sram_alloc(pages * PAGE);
	next_logf("%d pages for the pictures in use", pages);
}
// a film's pictures: there is no game while it plays
void *next_film_alloc(size_t n)
{
	if (pool && n <= (size_t) pages * PAGE) { next_pictures_forget(); return pool; }
	void *p = memalign(32, n);
	return p ? p : next_pi_alloc(n);
}
void next_film_free(void *p) { if (p != pool) free(p); }
void next_pictures_forget(void)
{
	next_draw_wait();
	memset(page, 0, sizeof page);
}
void next_picture_changed(const uint8_t *of)
{
	for (int i = 0; i < pages; i++) if (page[i].of == of && page[i].n) page[i].of = nullptr;
}
void next_pictures_frame(void) { if (++frame_no == 65535) { frame_no = 1; for (int i = 0; i < pages; i++) page[i].frame = 0; } }

static void unpack(const grs_bitmap *b, uint8_t *to)
{
	const uint8_t *s = b->bm_data;
	const int w = b->bm_w, h = b->bm_h;
	static uint32_t line[512 / 4 + 1];
	uint8_t *const l = (uint8_t *) line;
	if (!(b->bm_flags & BM_FLAG_RLE)) {
		for (int y = 0; y < h; y++, s += b->bm_rowsize) for (int x = 0; x < w; x++) *to++ = ~s[x];
		return;
	}
	const bool big = b->bm_flags & BM_FLAG_RLE_BIG;
	const uint8_t *size = s + 4;
	s = size + (big ? h * 2 : h);
	for (int y = 0; y < h; y++) {
		const uint8_t *p = s;
		int x = 0;
		while (x < w) {
			int c = *p++;
			if ((c & 0xE0) != 0xE0) { l[x++] = ~c; continue; }
			int n = c & 31;
			if (!n) break;
			c = ~*p++;
			if (n > w - x) n = w - x;
			while (n-- > 0) l[x++] = c;
		}
		while (x < w) l[x++] = 0;
		if (!(w & 3)) {
			uint32_t *q = (uint32_t *) to;
			for (int i = 0; i < w >> 2; i++) q[i] = line[i];
		} else memcpy(to, l, w);
		to += w;
		s += big ? size[y * 2] | size[y * 2 + 1] << 8 : size[y];
	}
}
// the picture's texels, unpacked in the SRAM (0: too large for that)
static const uint8_t *picture(grs_bitmap *b)
{
	const int had = b->bm_selector - 1;
	if (had >= 0 && had < pages && page[had].of == b->bm_data && page[had].n) {
		if (page[had].frame != frame_no) for (int i = 0; i < page[had].n; i++) page[had + i].frame = frame_no;
		return pool + had * PAGE;
	}
	const int size = b->bm_w * b->bm_h, n = (size + PAGE - 1) / PAGE;
	if (n > 8 || b->bm_w > 512 || !pool) return nullptr;
	// the pages that were used longest ago
	int best = 0; uint32_t best_age = ~0u;
	static int hand;
	for (int k = 0, i = hand; k < pages; k++, i = i + 1 >= pages ? 0 : i + 1) {
		if (i + n > pages) continue;
		uint32_t age = 0;
		for (int j = 0; j < n; j++) if (page[i + j].frame > age) age = page[i + j].frame;
		if (age < best_age) { best = i; if (!(best_age = age)) break; }
	}
	hand = best + n >= pages ? 0 : best + n;
	if (best_age + 1 >= (uint32_t) frame_no) next_draw_wait();              // (the unit may still read them)
	// whoever had any of them has none now
	for (int j = 0; j < n; j++) {
		const int f = page[best + j].first, m = page[f].n;
		if (f <= best + j && f + m > best + j) { for (int i = 0; i < m; i++) if (f + i < best || f + i >= best + n) { page[f + i].frame = 0; page[f + i].first = f + i; } page[f].n = 0; page[f].of = nullptr; }
	}
	for (int j = 0; j < n; j++) { page[best + j].frame = frame_no; page[best + j].first = best; page[best + j].n = 0; page[best + j].of = nullptr; }
	page[best].of = b->bm_data; page[best].n = n;
	b->bm_selector = best + 1;
	unpack(b, pool + best * PAGE);
	return pool + best * PAGE;
}

// ------------------------------------------------------------ polygons
struct corner { int x, y, l; float z, u, v; };          // x: 16.16; l: 16.16, of 32; u, v: x 65536, over the depth
struct side { int a, x, dx, l, dl; float z, u, v, dz, du, dv; };
static corner c[MAX_TMAP_VERTS];

static inline void begin(side &s, const corner &a, const corner &b)
{
	const int dy = b.y - a.y;
	const float r = over[dy > TALLEST ? TALLEST : dy < 0 ? 0 : dy];
	const float dz = b.z - a.z, du = b.u - a.u, dv = b.v - a.v, dx = (float) (b.x - a.x), dl = (float) (b.l - a.l);
	s.x = a.x; s.l = a.l; s.z = a.z; s.u = a.u; s.v = a.v;
	s.dz = dz * r; s.du = du * r; s.dv = dv * r;
	s.dx = (int) (dx * r); s.dl = (int) (dl * r);
}
static inline void set(uint32_t &was, volatile uint32_t &reg, uint32_t v) { (void) was; reg = v; }

// The rows of the polygon in c[], n corners.  kind: LIT, HOLES; persp: u and v are over the depth
static void rows(int n, uint32_t kind, bool persp)
{
	grs_bitmap *const bm = &grd_curcanv->cv_bitmap;
	const int right_edge = Window_clip_right;
	int top = 0, y1 = c[0].y;
	for (int i = 1; i < n; i++) {
		if (c[i].y < c[top].y || (c[i].y == c[top].y && c[i].x < c[top].x)) top = i;
		if (c[i].y > y1) y1 = c[i].y;
	}
	int y = c[top].y;
	if (y > Window_clip_bot || y1 < 0) return;
	side L, R;
	int la = top, lb = top, ra = top, rb = top;
	const bool one = y == y1;
	if (one) {
		// all on one row: from the leftmost to the rightmost
		int r = top;
		for (int i = 0; i < n; i++) if (c[i].x > c[r].x) r = i;
		begin(L, c[top], c[top]); begin(R, c[r], c[r]);
	}
	const int last = y1 > Window_clip_bot ? Window_clip_bot : y1;
	uint8_t *row = bm->bm_data + bm->bm_rowsize * y;
	const int pitch = bm->bm_rowsize;
	next_drawing = true;
	for (;; y++, row += pitch) {
		if (!one && y < y1) {
			if (c[lb].y == y) {
				int k = n;
				do { la = lb; lb = lb ? lb - 1 : n - 1; } while (c[lb].y == y && --k);
				begin(L, c[la], c[lb]);
			}
			if (c[rb].y == y) {
				int k = n;
				do { ra = rb; rb = rb + 1 < n ? rb + 1 : 0; } while (c[rb].y == y && --k);
				begin(R, c[ra], c[rb]);
			}
		}
		int x0 = L.x >> 16, x1 = R.x >> 16;
		const int dx = x1 - x0;
		if (dx >= 0 && y >= 0 && x0 <= right_edge && x1 >= 0) {
			const float r = over[dx > TALLEST ? TALLEST : dx];
			float z = L.z, u = L.u, v = L.v;
			const float dz = (R.z - z) * r, du = (R.u - u) * r, dv = (R.v - v) * r;
			int l = L.l;
			const int dl = kind & LIT ? (int) ((float) (R.l - l) * r) : 0;
			if (x1 > right_edge) x1 = right_edge;
			if (x0 < 0) { const float k = -x0; z += dz * k; u += du * k; v += dv * k; l -= dl * x0; x0 = 0; }
			int left = x1 - x0 + 1;
			NG_SP_DEST = (uint32_t) (row + x0);
			if (kind & LIT) { SHSTEP = dl; SHADE = l; }
			if (!persp) {
				NG_SP_S = (int) u; NG_SP_T = (int) v;
				NG_SP_SSTEP = (int) du; NG_SP_TSTEP = (int) dv;
				NG_SP_COUNT = left | kind;
			} else {
				float w = 1.0f / z;
				int s = (int) (u * w), t = (int) (v * w);
				while (left > 16) {
					z += dz * 16; u += du * 16; v += dv * 16;
					w = 1.0f / z;
					NG_SP_S = s; NG_SP_T = t;
					const float fs = u * w, ft = v * w;
					const int s1 = (int) fs, t1 = (int) ft;
					NG_SP_SSTEP = (s1 - s) >> 4;
					NG_SP_TSTEP = (t1 - t) >> 4;
					NG_SP_COUNT = 16 | kind;
					if (kind & LIT) { l += dl * 16; SHADE = l; }
					s = s1; t = t1;
					left -= 16;
				}
				NG_SP_S = s; NG_SP_T = t;
				if (left > 1) {
					const int m = left - 1;
					const float k = m;
					z += dz * k; u += du * k; v += dv * k;
					w = 1.0f / z;
					const float q = over[m] * w;
					const float s0 = (float) s * over[m], t0 = (float) t * over[m];
					NG_SP_SSTEP = (int) (u * q - s0);
					NG_SP_TSTEP = (int) (v * q - t0);
				}
				NG_SP_COUNT = left | kind;
			}
		}
		if (y >= last) break;
		L.x += L.dx; R.x += R.dx; L.l += L.dl; R.l += R.dl;
		L.z += L.dz; L.u += L.du; L.v += L.dv;
		R.z += R.dz; R.u += R.du; R.v += R.dv;
	}
}

// draw_tmap's work.  false: the engine has to do it
bool next_tmap(grs_bitmap *b, int n, g3s_point **p, int lit)
{
	if (next_no_unit || n > MAX_TMAP_VERTS) return false;
	const uint8_t *tex = picture(b);
	if (!tex) return false;
	int near_z = 0x7FFFFFFF, far_z = 0;
	for (int i = 0; i < n; i++) {
		int z = p[i]->p3_z;
		if (z < 256) z = 256;
		if (z < near_z) near_z = z;
		if (z > far_z) far_z = z;
	}
	const bool persp = far_z - near_z > near_z >> 5;
	const int most = (32 << 16) - 0x8000;
	for (int i = 0; i < n; i++) {
		const g3s_point *q = p[i];
		corner &k = c[i];
		k.x = q->p3_sx; k.y = q->p3_sy >> 16;
		const float u = (float) (q->p3_u << 6), v = (float) (q->p3_v << 6);
		if (persp) {
			const float z = 65536.0f / (float) (q->p3_z < 256 ? 256 : q->p3_z);
			k.z = z; k.u = u * z; k.v = v * z;
		} else { k.z = 1; k.u = u; k.v = v; }
		if (lit) { int l = q->p3_l * 32; k.l = l < 0 ? 0 : l > most ? most : l; }
	}
	NG_SP_TEX = (uint32_t) tex;
	NG_SP_WIDTH = 64;
	MASK = 63 << 16 | 63;
	CMAP = (uint32_t) (lit ? fade : turned);
	rows(n, (lit ? LIT : 0) | (b->bm_flags & BM_FLAG_TRANSPARENT ? HOLES : 0), persp);
	return true;
}
// a polygon of one colour
bool next_flat(int n, const int *xy, int colour)
{
	if (next_no_unit || n > MAX_TMAP_VERTS) return false;
	for (int i = 0; i < n; i++) {
		c[i].x = xy[i * 2]; c[i].y = xy[i * 2 + 1] >> 16;
		c[i].z = 1; c[i].u = c[i].v = 0;
	}
	NG_SP_TEX = (uint32_t) (turned + colour);       // (it holds 255 - the colour, as a texture would)
	NG_SP_WIDTH = 0;
	CMAP = (uint32_t) turned;
	rows(n, 0, false);
	return true;
}

// ------------------------------------------------------------ explosions, things to pick up
// from x0, y0 to x1, y1 (16.16).  turn: 1 left and right changed over, 2 up and down
bool next_scaled(grs_bitmap *b, int x0, int y0, int x1, int y1, int turn)
{
	grs_bitmap *const bm = &grd_curcanv->cv_bitmap;
	if (next_no_unit || turn & ~3) return false;
	const int X0 = x0 >> 16, Y0 = y0 >> 16, X1 = x1 >> 16, Y1 = y1 >> 16;
	if (X1 <= X0 || Y1 <= Y0 || X1 < 0 || Y1 < 0 || X0 >= bm->bm_w || Y0 >= bm->bm_h) return true;
	const uint8_t *tex = picture(b);
	if (!tex) return false;
	const float su = (float) (b->bm_w << 16) / (float) (X1 - X0 + 1), sv = (float) (b->bm_h << 16) / (float) (Y1 - Y0 + 1);
	const int ax = X0 < 0 ? 0 : X0, bx = X1 >= bm->bm_w ? bm->bm_w - 1 : X1;
	const int ay = Y0 < 0 ? 0 : Y0, by = Y1 >= bm->bm_h ? bm->bm_h - 1 : Y1;
	int u = (int) (su * ((float) (ax - X0) + 0.5f)), du = (int) su;
	if (turn & 1) { u = (b->bm_w << 16) - 1 - u; du = -du; }
	next_drawing = true;
	NG_SP_TEX = (uint32_t) tex;
	NG_SP_WIDTH = b->bm_w;
	MASK = 0xFFFFFFFF;
	CMAP = (uint32_t) turned;
	NG_SP_S = u; NG_SP_SSTEP = du; NG_SP_TSTEP = 0;
	const uint32_t count = (bx - ax + 1) | HOLES;
	uint8_t *row = bm->bm_data + bm->bm_rowsize * ay + ax;
	const int dv = (int) sv;
	int v = (int) (sv * ((float) (ay - Y0) + 0.5f));
	for (int y = ay; y <= by; y++, v += dv, row += bm->bm_rowsize) {
		NG_SP_DEST = (uint32_t) row;
		NG_SP_T = turn & 2 ? (b->bm_h << 16) - 1 - v : v;
		NG_SP_COUNT = count;
	}
	return true;
}
