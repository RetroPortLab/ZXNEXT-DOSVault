// NEXTDOSVAULT: Fade to Black's picture, drawn by the CPU into 320 x 200 colour
// numbers (render.h).  This stands in for f2bgl's render.cpp, which draws with
// OpenGL; it does what that file asks of OpenGL, the same way:
//
// - the same matrices (glFrustum, glTranslate, glRotate, glScale), here in
//   floats for the FPU, and polygons cut where they would pass the camera
// - a depth buffer (16 bits a pixel, from 1/w), on and off as the game says
// - textures drawn with the perspective right (worked out every 16 pixels),
//   colour 0 seen through (OpenGL's alpha test)
// - the light (GL_LIGHT0 from above, 0.4 ambient and 0.2 more) on plain
//   coloured polygons, shaded from corner to corner (Gouraud)
// - the fog (linear, from 16 to 256 away, to a dark grey)
// - the see-through colours (red, green, yellow, blue, shadow, light) as
//   tables of what each colour becomes under them
//
// Light and fog are tables too: for each fog step (16) and light step (8),
// the colour of the palette nearest to what each colour becomes.  They are
// made as they are needed, again when the palette changes.
//
// Based on Gregory Montoir's f2bgl render.cpp (used with his permission).
// GPL-2.0 or later
#include <math.h>
#include "render.h"
#include "next_f2b.h"
#define GEO_SP(n, v) (NG_SP(n) = (uint32_t)(v))
#include "geo.h"
#include "geo_pi.h"

uint8_t g_frame[320 * 200] __attribute__((aligned(32)));      // next_main.cpp shows it
bool g_paletteChanged = true;
bool g_backCull = true;                 // (EXTEND + 5 in next_main.cpp: off and on)
uint32_t g_drawUs, g_drawTris, g_drawPixels; // (the speed line: next_main.cpp)
uint32_t g_piUs;                        // (and the time the Pi took over the 3D maths)
extern "C" char __heap_end[];         // (the stack is above it)
const uint8_t *g_overlayPalette;        // a film's own colours while it shows (0: the game's)

namespace {

enum { W = 320, H = 200 };
const int kOverlayWidth = 320;
const int kOverlayHeight = 200;

uint16_t zbuf[W * H] __attribute__((aligned(32)));
bool depthTest;                         // GL_DEPTH_TEST
bool fogOn;                             // GL_FOG as set for this projection
bool lightOn;                           // GL_LIGHT0 enabled

// ------------------------------------------------------------ the core's drawing unit (0.47)
// The span engine (next/span_engine.v) draws the runs of plain, lit and opaque
// textured polygons with the depth test, while the CPU goes on with the next
// run: the CPU only works out where each run starts and how it steps.  What it
// reads (textures, colour tables) must be in the SRAM and stay as it is until
// it is drawn, and the CPU waits for it (spSync) before it reads or draws
// pixels itself.  The see-through colours, dithered pictures, particles and
// the overlay are still drawn by the CPU.
#define SPZ_CMAP   NG_SP(8)
#define SPZ_MASK   NG_SP(9)
#define SPZ_STRIDE NG_SP(10)
#define SPZ_ZDEST  NG_SP(11)
#define SPZ_Z      NG_SP(12)
#define SPZ_ZSTEP  NG_SP(13)
enum { SPZ_TEST = 1 << 17, SPZ_SEE = 1 << 18, SPZ_HAS = 0x800 };
bool spOn;                              // the engine draws (core 0.47 or later, not "nospan=1")
bool spTri;                             // and its triangle unit (core 0.51 or later, not "notri=1")
bool spSee0;                            // and texels 0 left out without the depth test (core 0.54)
bool piSee0;                            // (and the Pi's program sets those up: 0.54's)
#define SPT_XL   NG_SP(16)
#define SPT_DXL  NG_SP(17)
#define SPT_XR   NG_SP(18)
#define SPT_DXR  NG_SP(19)
#define SPT_ZR   NG_SP(20)
#define SPT_ZY   NG_SP(21)
#define SPT_ZX   NG_SP(22)
#define SPT_SR   NG_SP(23)
#define SPT_SY   NG_SP(24)
#define SPT_TR   NG_SP(25)
#define SPT_TY   NG_SP(26)
#define SPT_CLIP NG_SP(27)
#define SPT_FB   NG_SP(28)
#define SPT_ZB   NG_SP(29)
#define SPT_GO   NG_SP(30)
#define SPT_FR   NG_SP(31)       // textured: fog (20.12) at CX0, its row and x steps
#define SPT_FY   NG_SP(32)
#define SPT_FX   NG_SP(33)
#define SPT_UVMAX NG_SP(34)      // [15:0] the last u, [31:16] the last v
#define SPT_FOGB NG_SP(35)       // fog step 0's colour table (step f at + 2048 f)
bool spDirty;                           // runs went to it since the last spSync
uint32_t spRuns;                        // runs queued, ever
uint8_t ident[256];                     // each colour itself: plain polygons' "texture"

inline void spSyncEngine() {
	if (spDirty) {
		ng_span_finish();
		spDirty = false;
	}
}

// (the Pi's batch of polygons first, if one is being written: see piFinish)
bool piRec;
void piFinish();
extern "C" void *f2b_shot_buffer(void);
void piPump(bool all);
void piChunk();
extern int piPend;
bool piReplaying;                       // (a batch's results being drawn: the next waits its turn)
extern const uint32_t *pumpR;
inline void spSync() {
	if ((piRec || piPend >= 0 || pumpR) && !piReplaying) {
		piFinish();
	}
	spSyncEngine();
}

inline void spCount(uint32_t v) {
	NG_SP_COUNT = v;
	++spRuns;
	spDirty = true;
}

// (an old run may still read a table or a texture until 17 more have been queued)
inline void spFree(uint32_t lastRun) {
	if (spDirty && spRuns - lastRun < 18) {
		ng_span_wait();
	}
}

// textures the engine can't read where they are (in the Pi's memory, or on the
// stack): copies in the SRAM, by where they came from, their key and size
enum { TC_BYTES = 96 * 1024, TC_SLOTS = 256 };
uint8_t tcBuf[TC_BYTES] __attribute__((aligned(4)));
struct TcEntry {
	const uint8_t *src;
	int key, size;
	uint32_t off;
};
TcEntry tcTab[TC_SLOTS];
uint32_t tcUsed;
int texKeyNow;                          // the key of the texture being drawn (drawPolygonTexture, drawSprite)

// the objects' data the Pi has been sent (Render::meshBegin), by where it is
struct MeshSeen {
	const uint8_t *p;
	uint32_t gen;
};
enum { MESH_SEEN = 256 };
MeshSeen meshSeen[MESH_SEEN];

void tcFlush() {
	memset(meshSeen, 0, sizeof(meshSeen));  // (a new level's data may be where the last one's was)
	if (piRec || piPend >= 0) {
		piFinish();             // (its textures are in the cache)
	}
	if (spDirty) {
		ng_span_wait();
	}
	memset(tcTab, 0, sizeof(tcTab));
	tcUsed = 0;
}

const uint8_t *engineTexture(const uint8_t *src, int size) {
	if ((uint32_t)src < (uint32_t)NG_PAGED && (const char *)src < __heap_end) {
		return src;             // (in the SRAM, and kept)
	}
	if (size > TC_BYTES) {
		return 0;
	}
	TcEntry &e = tcTab[(((uint32_t)src >> 4) ^ (uint32_t)texKeyNow * 37u ^ (uint32_t)size) & (TC_SLOTS - 1)];
	if (e.src == src && e.key == texKeyNow && e.size == size) {
		return tcBuf + e.off;
	}
	if (tcUsed + size > TC_BYTES) {
		tcFlush();
	}
	e.src = src;
	e.key = texKeyNow;
	e.size = size;
	e.off = tcUsed;
	memcpy(tcBuf + tcUsed, src, size);
	tcUsed += (size + 3) & ~3;
	return tcBuf + e.off;
}

// ------------------------------------------------------------ matrices (as OpenGL's: by columns)
struct Mat {
	float m[16];
};
Mat proj, model;
// proj x model, and the model's cofactors for the light (lightOf), made again after either changes
Mat mvp;
float cof[9];
bool mvpDirty = true;
uint32_t mvpGen = 1;                    // (counts the matrices made: the vertex cache's key)
// vertices through the matrices, kept: an object's polygons share most of theirs
struct KeptVertex {
	int x, y, z;
	uint32_t gen;
	float cx, cy, cw, fog;
};
enum { KEPT_VERTICES = 256 };
KeptVertex keptVertex[KEPT_VERTICES];
Mat stack[8];
int stackN;

void matIdentity(Mat &a) {
	memset(a.m, 0, sizeof(a.m));
	a.m[0] = a.m[5] = a.m[10] = a.m[15] = 1;
}

void matMul(Mat &a, const Mat &b) {       // a = a * b
	Mat r;
	for (int c = 0; c < 4; ++c) {
		for (int row = 0; row < 4; ++row) {
			r.m[c * 4 + row] = a.m[0 * 4 + row] * b.m[c * 4 + 0] + a.m[1 * 4 + row] * b.m[c * 4 + 1] + a.m[2 * 4 + row] * b.m[c * 4 + 2] + a.m[3 * 4 + row] * b.m[c * 4 + 3];
		}
	}
	a = r;
}

void translate(Mat &a, float x, float y, float z) {
	Mat t;
	matIdentity(t);
	t.m[12] = x; t.m[13] = y; t.m[14] = z;
	matMul(a, t);
}

void scale(Mat &a, float x, float y, float z) {
	Mat t;
	matIdentity(t);
	t.m[0] = x; t.m[5] = y; t.m[10] = z;
	matMul(a, t);
}

void rotateY(Mat &a, float deg) {
	Mat t;
	matIdentity(t);
	const float r = deg * 3.14159265f / 180.f;
	const float c = cosf(r), s = sinf(r);
	t.m[0] = c; t.m[8] = s;
	t.m[2] = -s; t.m[10] = c;
	matMul(a, t);
}

void frustum(Mat &a, float l, float r, float b, float t, float n, float f) {
	Mat p;
	memset(p.m, 0, sizeof(p.m));
	p.m[0] = 2 * n / (r - l);
	p.m[5] = 2 * n / (t - b);
	p.m[8] = (r + l) / (r - l);
	p.m[9] = (t + b) / (t - b);
	p.m[10] = -(f + n) / (f - n);
	p.m[11] = -1;
	p.m[14] = -2 * f * n / (f - n);
	matMul(a, p);
}

void ortho(Mat &a, float l, float r, float b, float t, float n, float f) {
	Mat p;
	matIdentity(p);
	p.m[0] = 2 / (r - l);
	p.m[5] = 2 / (t - b);
	p.m[10] = -2 / (f - n);
	p.m[12] = -(r + l) / (r - l);
	p.m[13] = -(t + b) / (t - b);
	p.m[14] = -(f + n) / (f - n);
	matMul(a, p);
}

// ------------------------------------------------------------ colours
uint8_t clut[256 * 3];                  // the colours as they are now
uint8_t byLuma[256];                    // the colours in order of brightness
int lumaOf[256];
bool tablesReady;

uint8_t shadeTab[FOGS * LIGHTS][256];
bool shadeReady[FOGS * LIGHTS];

int luma(int r, int g, int b) {
	return r * 30 + g * 59 + b * 11;
}

void prepareTables() {
	if (tablesReady) {
		return;
	}
	for (int i = 0; i < 256; ++i) {
		lumaOf[i] = luma(clut[i * 3], clut[i * 3 + 1], clut[i * 3 + 2]);
		byLuma[i] = i;
	}
	// (an insertion sort: 256 is few)
	for (int i = 1; i < 256; ++i) {
		const uint8_t c = byLuma[i];
		int j = i;
		while (j > 0 && lumaOf[byLuma[j - 1]] > lumaOf[c]) {
			byLuma[j] = byLuma[j - 1];
			--j;
		}
		byLuma[j] = c;
	}
	memset(shadeReady, 0, sizeof(shadeReady));
	tablesReady = true;
}

// the colour nearest to r, g, b (not 0, the see-through one, unless it is black)
int nearest(int r, int g, int b) {
	const int y = luma(r, g, b);
	// where y would be in byLuma
	int lo = 0, hi = 256;
	while (lo < hi) {
		const int mid = (lo + hi) >> 1;
		if (lumaOf[byLuma[mid]] < y) {
			lo = mid + 1;
		} else {
			hi = mid;
		}
	}
	int best = 0, bestD = 0x7FFFFFFF;
	// outwards from there, while the brightness alone is nearer than the best
	for (int up = lo, down = lo - 1; up < 256 || down >= 0; ) {
		bool any = false;
		if (up < 256) {
			const int c = byLuma[up++];
			const int dy = (lumaOf[c] - y) / 100;
			if (dy * dy * 3 < bestD) {
				any = true;
				const int dr = clut[c * 3] - r, dg = clut[c * 3 + 1] - g, db = clut[c * 3 + 2] - b;
				const int d = dr * dr * 3 + dg * dg * 4 + db * db * 2;
				if (d < bestD && (c != 0 || d == 0)) {
					bestD = d;
					best = c;
				}
			} else {
				up = 256;
			}
		}
		if (down >= 0) {
			const int c = byLuma[down--];
			const int dy = (y - lumaOf[c]) / 100;
			if (dy * dy * 3 < bestD) {
				any = true;
				const int dr = clut[c * 3] - r, dg = clut[c * 3 + 1] - g, db = clut[c * 3 + 2] - b;
				const int d = dr * dr * 3 + dg * dg * 4 + db * db * 2;
				if (d < bestD && (c != 0 || d == 0)) {
					bestD = d;
					best = c;
				}
			} else {
				down = -1;
			}
		}
		if (!any && up >= 256 && down < 0) {
			break;
		}
	}
	return best;
}

const int kFogGrey = 26;                // _fogColor .1, .1, .1

// fog step f (0 none .. FOGS-1 all fog), light step l (0: 0.6 .. LIGHTS-1: 1.0)
const uint8_t *shade(int f, int l) {
	const int n = f * LIGHTS + l;
	if (!shadeReady[n]) {
		prepareTables();
		const int light = 154 + l * (256 - 154) / (LIGHTS - 1);         // 0.6 .. 1 in 1/256
		const int fog = f * 256 / (FOGS - 1);                           // how much is fog, in 1/256
		uint8_t *t = shadeTab[n];
		t[0] = 0;
		for (int c = 1; c < 256; ++c) {
			int rgb[3];
			for (int k = 0; k < 3; ++k) {
				const int v = clut[c * 3 + k] * light >> 8;
				rgb[k] = (v * (256 - fog) + kFogGrey * fog) >> 8;
			}
			t[c] = (f == 0 && l == LIGHTS - 1) ? c : nearest(rgb[0], rgb[1], rgb[2]);
		}
		shadeReady[n] = true;
	}
	return shadeTab[n];
}

// what a colour becomes under a see-through one: kFlatColorRed .. kFlatColorLight9,
// and the overlay's
struct Tint {
	int r, g, b, a;                 // a: 0-255
	uint8_t t[256];
	bool ready;
};
Tint tints[8] = {
	{ 255, 0, 0, 127 }, { 0, 255, 0, 127 }, { 255, 255, 0, 127 }, { 0, 0, 255, 127 },
	{ 0, 0, 0, 63 }, { 255, 255, 255, 63 }, { 255, 255, 255, 127 }, { 255, 0, 0, 191 }
};

const uint8_t *tint(int n) {
	Tint *t = &tints[n];
	if (!t->ready) {
		prepareTables();
		for (int c = 0; c < 256; ++c) {
			const int r = (t->r * t->a + clut[c * 3] * (255 - t->a)) / 255;
			const int g = (t->g * t->a + clut[c * 3 + 1] * (255 - t->a)) / 255;
			const int b = (t->b * t->a + clut[c * 3 + 2] * (255 - t->a)) / 255;
			t->t[c] = nearest(r, g, b);
		}
		t->ready = true;
	}
	return t->t;
}

bool litFullReady[256], fogRowsReady;
uint32_t palGen = 1;                    // (counts the palettes: Render::meshBegin)
void paletteChanged() {
	spSync();
	++palGen;
	tablesReady = false;
	memset(litFullReady, 0, sizeof(litFullReady));
	fogRowsReady = false;
	for (int i = 0; i < 8; ++i) {
		tints[i].ready = false;
	}
	g_paletteChanged = true;
}

// ------------------------------------------------------------ the viewport
int vx, vy, vw = W, vh = H;             // in the picture, from its top left
// Low detail (the menu's Game options > Detail): pictures are drawn half as
// wide, into the left half, and each pixel is doubled before showing them
bool lowDetail;
bool lowUsed;                           // (this picture was drawn half as wide)
int cx0, cx1 = W;                       // the runs' ends: the viewport, halved in low detail

// ------------------------------------------------------------ textures kept by key (the menu's
// pictures of the saves, the installer's flags): their colour numbers
struct KeptTexture {
	int16_t key;
	int w, h;
	uint8_t *data;
};
enum { KEPT = 16 };
KeptTexture kept[KEPT];

KeptTexture *findKept(int16_t key) {
	for (int i = 0; i < KEPT; ++i) {
		if (kept[i].data && kept[i].key == key) {
			return &kept[i];
		}
	}
	return 0;
}

void keep(int16_t key, uint8_t *data, int w, int h) {
	spSync();
	KeptTexture *k = findKept(key);
	if (!k) {
		for (int i = 0; i < KEPT && !k; ++i) {
			if (!kept[i].data) {
				k = &kept[i];
			}
		}
	}
	if (!k) {
		free(data);
		return;
	}
	free(k->data);
	k->key = key;
	k->w = w;
	k->h = h;
	k->data = data;
}

// ------------------------------------------------------------ drawing
// (Corner, ScreenCorner and the kinds: geo.h, shared with the Pi)
// what one polygon is drawn with
struct Paint {
	Kind kind;
	int color;                      // kSolid, kLit: the colour; kTint: the table's
	const uint8_t *tab;             // kTint: the table
	const uint8_t *tex;             // kTexture
	int tw, th;
	int dither;                     // kTexture: 0 opaque, else 1-255 how much shows
	bool fog;
	const uint8_t *etex;            // kTexture: where the engine reads it (0: the CPU draws)
};

const uint8_t bayer4[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };

// the light and fog steps of a flat colour, ready for the polygon: a new one
// for each polygon, as the engine may still be reading the ones before
enum { LIT_SLOTS = 128 };
uint8_t litSlots[LIT_SLOTS][FOGS * LIGHTS] __attribute__((aligned(4)));
uint32_t litLast[LIT_SLOTS];
bool litByTri[LIT_SLOTS];               // (drawn by the triangle unit: wait for all before using it again)
int litNow;
uint8_t *litColor = litSlots[0];

const float kDepthScale = GEO_DEPTH_SCALE;
GeoView geoView;                        // (the view as geo.h's triangle unit code takes it: readyView)

void readyView() {
	geoView.vx = vx;
	geoView.vy = vy;
	geoView.vw = vw;
	geoView.vh = vh;
	geoView.cx0 = cx0;
	geoView.cx1 = cx1;
	geoView.lowDetail = lowDetail;
	geoView.depthTest = depthTest;
	geoView.backCull = g_backCull;
	geoView.fogb = (uint32_t)(shadeTab[0] + (LIGHTS - 1) * 256);
}

// ceilf to an int in one instruction (rounding up)
inline int ceili(float f) {
#ifdef NEXT
	int r;
	asm("fcvt.w.s %0, %1, rup" : "=r"(r) : "f"(f));
	return r;
#else
	return (int)ceilf(f);
#endif
}

inline int clampi(int v, int lo, int hi) {
	return v < lo ? lo : v > hi ? hi : v;
}

// a value along a run of n pixels, in fixed point (scale), kept in lo..hi:
// its step from the gradient when both ends are well inside, else from the ends
inline void runStep(float v0, float dvdx, int n, float scale, int lo, int hi, int &v, int &dv) {
	const int a = (int)(v0 * scale);
	if (n <= 1) {
		v = clampi(a, lo, hi);
		dv = 0;
		return;
	}
	const int b = (int)((v0 + dvdx * (n - 1)) * scale);
	const int d = (int)(dvdx * scale);
	const int m = n + (d < 0 ? -d : d) / 64 + 2;       // (rounding over the run)
	if (a >= lo + m && a <= hi - m && b >= lo + m && b <= hi - m) {
		v = a;
		dv = d;
	} else {
		v = clampi(a, lo, hi);
		dv = (clampi(b, lo, hi) - v) / (n - 1);
	}
}

// A value with no pixel able to leave its range takes the triangle's own step
// on every row, with no checks there: when its corners are inside the range
// (the pixels' centres are inside the triangle, so their values are between
// the corners') and its step is small, so the rounding over a row (under one
// unit a pixel) stays inside the room left at either end.
inline bool linFast(float v0, float v1, float v2, float dvdx, float scale, int lo, int hi, int &d) {
	const float a = MIN(v0, MIN(v1, v2)) * scale, b = MAX(v0, MAX(v1, v2)) * scale, ds = dvdx * scale;
	if (a >= (float)lo && b <= (float)hi && ds > -65536.f && ds < 65536.f) {
		d = (int)ds;
		return true;
	}
	return false;
}

// a row's start and step: from the triangle's (fast), else as runStep
inline void startStep(bool fast, int step, int bias, float v0, float dvdx, int n, float scale, int lo, int hi, int &v, int &dv) {
	if (fast) {
		v = (int)(v0 * scale) + bias;
		dv = step;
	} else {
		runStep(v0, dvdx, n, scale, lo, hi, v, dv);
	}
}

// one triangle, its corners on the screen
void drawTriangle(const ScreenCorner *a, const ScreenCorner *b, const ScreenCorner *c, const Paint &p) {
	++g_drawTris;
	if (spTri && (p.kind == kSolid || p.kind == kLit || (p.kind == kTexture && p.etex))) {
		// the core's triangle unit, if the triangle's values fit it (geo.h)
		GeoPaint gp;
		gp.kind = p.kind;
		gp.tex = p.kind == kSolid ? (uint32_t)(ident + p.color) : p.kind == kLit ? (uint32_t)litColor : (uint32_t)p.etex;
		gp.tw = p.tw;
		gp.th = p.th;
		gp.fog = p.fog;
		int px;
		const int r = geo_triangle_unit(&geoView, a, b, c, &gp, &px);
		if (r) {
			if (r > 1) {
				spRuns += r - 1;
				spDirty = true;
				if (p.kind == kLit) {
					litByTri[litNow] = true;
				}
			}
			g_drawPixels += px;
			return;
		}
	}
	// sorted by y
	if (b->y < a->y) { const ScreenCorner *t = a; a = b; b = t; }
	if (c->y < a->y) { const ScreenCorner *t = a; a = c; c = t; }
	if (c->y < b->y) { const ScreenCorner *t = b; b = c; c = t; }
	const float det = (b->x - a->x) * (c->y - a->y) - (c->x - a->x) * (b->y - a->y);
	if (det == 0.f || c->y - a->y < 1e-4f) {
		return;
	}
	const float idet = 1.f / det;
#define GRAD(f, dx, dy) \
	const float dx = ((b->f - a->f) * (c->y - a->y) - (c->f - a->f) * (b->y - a->y)) * idet; \
	const float dy = ((c->f - a->f) * (b->x - a->x) - (b->f - a->f) * (c->x - a->x)) * idet;
	GRAD(iw, diwdx, diwdy)
	float duwdx = 0, duwdy = 0, dvwdx = 0, dvwdy = 0, dldx = 0, dldy = 0, dfdx = 0, dfdy = 0;
	if (p.kind == kTexture) {
		GRAD(uw, tux, tuy)
		GRAD(vw, tvx, tvy)
		duwdx = tux; duwdy = tuy; dvwdx = tvx; dvwdy = tvy;
	}
	if (p.kind == kLit) {
		GRAD(light, lx, ly)
		dldx = lx; dldy = ly;
	}
	if (p.kind == kLit || p.kind == kTexture) {
		GRAD(fog, fx, fy)
		dfdx = fx; dfdy = fy;
	}
#undef GRAD
	int y0 = ceili(a->y - .5f), y1 = ceili(c->y - .5f);
	y0 = clampi(y0, vy, vy + vh);
	y1 = clampi(y1, vy, vy + vh);
	if (y0 >= y1) {
		return;
	}
	const float dxac = (c->x - a->x) / (c->y - a->y);
	const float dxab = (b->y - a->y) > 1e-4f ? (b->x - a->x) / (b->y - a->y) : 0.f;
	const float dxbc = (c->y - b->y) > 1e-4f ? (c->x - b->x) / (c->y - b->y) : 0.f;
	const bool longLeft = det > 0;    // the long edge (a to c) is on the left (b on the right)
	// depth (24.8; at least 4 above 0, as it has no bias), light and fog (20.12)
	const float zs = kDepthScale * 256.f;
	int zStep = 0, lStep = 0, fStep = 0;
	const bool zFast = linFast(a->iw, b->iw, c->iw, diwdx, zs, 1024, (65535 << 8) - 2048, zStep);
	const bool lFast = p.kind == kLit && linFast(a->light, b->light, c->light, dldx, 4096.f, 0, (LIGHTS << 12) - 2048, lStep);
	const bool fFast = (p.kind == kLit || p.kind == kTexture) && linFast(a->fog, b->fog, c->fog, dfdx, 4096.f, 0, (FOGS << 12) - 2048, fStep);
	// the edges and the values at x = 0 of each row, stepped down the rows
	const float yc0 = y0 + .5f;
	const int ymid = clampi(ceili(b->y - .5f), y0, y1);
	float xA = a->x + (yc0 - a->y) * dxac;
	float xS = y0 < ymid ? a->x + (yc0 - a->y) * dxab : b->x + (yc0 - b->y) * dxbc;
	float dxS = y0 < ymid ? dxab : dxbc;
	const float ox = .5f - a->x, oy = yc0 - a->y;
	float rIw = a->iw + ox * diwdx + oy * diwdy;
	float rUw = a->uw + ox * duwdx + oy * duwdy;
	float rVw = a->vw + ox * dvwdx + oy * dvwdy;
	float rL = a->light + ox * dldx + oy * dldy;
	float rF = a->fog + ox * dfdx + oy * dfdy;
	const bool zt = depthTest;
	const bool eng = spOn && (p.kind == kSolid || p.kind == kLit || (p.kind == kTexture && p.etex && zt));
	uint32_t cmNow = ~0u;
	if (!eng) {
		spSync();
	} else if (p.kind == kSolid) {
		NG_SP_TEX = (uint32_t)(ident + p.color);
		NG_SP_WIDTH = 0;
		NG_SP_S = NG_SP_T = NG_SP_SSTEP = NG_SP_TSTEP = 0;
		SPZ_CMAP = 0;
	} else if (p.kind == kLit) {
		NG_SP_TEX = (uint32_t)litColor;
		NG_SP_WIDTH = LIGHTS;
		SPZ_CMAP = 0;
	} else {
		NG_SP_TEX = (uint32_t)p.etex;
		NG_SP_WIDTH = p.tw;
	}
	for (int y = y0; y < y1; ++y, xA += dxac, xS += dxS, rIw += diwdy, rUw += duwdy, rVw += dvwdy, rL += dldy, rF += dfdy) {
		if (y == ymid && y != y0) {
			xS = b->x + (y + .5f - b->y) * dxbc;
			dxS = dxbc;
		}
		const float xl = longLeft ? xA : xS;
		const float xr = longLeft ? xS : xA;
		int x0 = ceili(xl - .5f), x1 = ceili(xr - .5f);
		x0 = clampi(x0, cx0, cx1);
		x1 = clampi(x1, cx0, cx1);
		if (x0 >= x1) {
			continue;
		}
		// the values at the first pixel's centre
		const float fx = (float)x0;
		float iw = rIw + fx * diwdx;
		uint8_t *dst = g_frame + y * W;
		uint16_t *zp = zbuf + y * W;
		// depth: 24.8 (a 32-bit int: the FPU converts it, no library call), kept
		// below 65535.  Everything here is linear along the run, so its two ends
		// are kept in range and the pixels between need no checks.
		const int n = x1 - x0;
		g_drawPixels += n;
		int zz, dzz;
		startStep(zFast, zStep, 0, iw, diwdx, n, zs, 0, 65535 << 8, zz, dzz);
		uint16_t *zq = zp + x0;
		uint8_t *d = dst + x0;
		if (eng) {
			NG_SP_DEST = (uint32_t)d;
			const uint32_t zbit = zt ? SPZ_TEST : 0;
			if (zt) {
				SPZ_ZDEST = (uint32_t)zq;
				SPZ_ZSTEP = (uint32_t)dzz << 8;
			}
			if (p.kind == kSolid) {
				SPZ_Z = (uint32_t)zz << 8;
				spCount(n | zbit);
			} else if (p.kind == kLit) {
				const int lMax = (LIGHTS << 12) - 1, fMax = (FOGS << 12) - 1;
				const float l0 = rL + fx * dldx, f0 = rF + fx * dfdx;
				int l, dl, f, df;
				startStep(lFast, lStep, 512, l0, dldx, n, 4096.f, 0, lMax, l, dl);
				startStep(fFast, fStep, 512, f0, dfdx, n, 4096.f, 0, fMax, f, df);
				NG_SP_S = (uint32_t)l << 4;
				NG_SP_T = (uint32_t)f << 4;
				NG_SP_SSTEP = (uint32_t)dl << 4;
				NG_SP_TSTEP = (uint32_t)df << 4;
				SPZ_Z = (uint32_t)zz << 8;
				spCount(n | zbit);
			} else {
				// textured, opaque, with the depth test: a run for each 16 pixels
				// (each with its perspective), cut where the fog steps
				float uw = rUw + fx * duwdx;
				float vw = rVw + fx * dvwdx;
				const int fMax = (FOGS << 12) - 1;
				const float f0 = rF + fx * dfdx;
				int f, df;
				startStep(fFast, fStep, 512, f0, dfdx, n, 4096.f, 0, fMax, f, df);
				const int umax = (p.tw - 1) << 16, vmax = (p.th - 1) << 16;
				const uint8_t *fogTab = p.fog ? shadeTab[0] : 0;
				float w0 = 1.f / iw;
				int u = clampi((int)(uw * w0 * 65536.f), 0, umax);
				int v = clampi((int)(vw * w0 * 65536.f), 0, vmax);
				// (where 1/w changes little along the row, longer runs keep the
				// perspective as well: under 1/64 of it over the run)
				const float adw = diwdx < 0 ? -diwdx : diwdx;
				const int sh = adw * (64 * 64) < iw ? 6 : adw * (32 * 64) < iw ? 5 : 4;
				const int ch = 1 << sh;
				for (int x = x0; x < x1; ) {
					const int m = x1 - x < ch ? x1 - x : ch;
					iw += diwdx * m;
					uw += duwdx * m;
					vw += dvwdx * m;
					const float w1 = 1.f / iw;
					const int u1 = clampi((int)(uw * w1 * 65536.f), 0, umax);
					const int v1 = clampi((int)(vw * w1 * 65536.f), 0, vmax);
					const int du = m == ch ? (u1 - u) >> sh : (u1 - u) / m, dv = m == ch ? (v1 - v) >> sh : (v1 - v) / m;
					for (int k = 0; k < m; ) {
						int len = m - k;
						uint32_t cm = 0;
						if (fogTab) {
							const int fr = f >> 12;
							if (df != 0 && ((f + df * (len - 1)) >> 12) != fr) {
								int ff = f + df;
								len = 1;
								while (k + len < m && (ff >> 12) == fr) {
									ff += df;
									++len;
								}
							}
							if (fr) {
								cm = (uint32_t)(fogTab + (fr * LIGHTS + LIGHTS - 1) * 256);
							}
							f += df * len;
						}
						if (cm != cmNow) {
							SPZ_CMAP = cm;
							cmNow = cm;
						}
						NG_SP_S = u;
						NG_SP_T = v;
						NG_SP_SSTEP = du;
						NG_SP_TSTEP = dv;
						SPZ_Z = (uint32_t)zz << 8;
						spCount(len | SPZ_TEST | SPZ_SEE);
						u += du * len;
						v += dv * len;
						zz += dzz * len;
						k += len;
					}
					x += m;
					u = u1;
					v = v1;
				}
			}
			continue;
		}
		switch (p.kind) {
		case kSolid: {
				const uint8_t color = p.color;
				if (!zt) {
					memset(d, color, n);
					break;
				}
				for (int k = 0; k < n; ++k, zz += dzz) {
					const int zv = zz >> 8;
					if (zv > zq[k]) {
						zq[k] = zv;
						d[k] = color;
					}
				}
			}
			break;
		case kTint: {
				const uint8_t *tab = p.tab;
				for (int k = 0; k < n; ++k, zz += dzz) {
					const int zv = zz >> 8;
					if (zt) {
						if (zv <= zq[k]) {
							continue;
						}
						zq[k] = zv;
					}
					d[k] = tab[d[k]];
				}
			}
			break;
		case kLit: {
				// light and fog in 20.12, their ends kept in the tables
				const int lMax = (LIGHTS << 12) - 1, fMax = (FOGS << 12) - 1;
				const float l0 = rL + fx * dldx, f0 = rF + fx * dfdx;
				int l, dl, f, df;
				startStep(lFast, lStep, 512, l0, dldx, n, 4096.f, 0, lMax, l, dl);
				startStep(fFast, fStep, 512, f0, dfdx, n, 4096.f, 0, fMax, f, df);
				if (dl == 0 && df == 0) {
					const uint8_t color = litColor[(f >> 12) * LIGHTS + (l >> 12)];
					for (int k = 0; k < n; ++k, zz += dzz) {
						const int zv = zz >> 8;
						if (zt) {
							if (zv <= zq[k]) {
								continue;
							}
							zq[k] = zv;
						}
						d[k] = color;
					}
					break;
				}
				for (int k = 0; k < n; ++k, zz += dzz, l += dl, f += df) {
					const int zv = zz >> 8;
					if (zt) {
						if (zv <= zq[k]) {
							continue;
						}
						zq[k] = zv;
					}
					d[k] = litColor[(f >> 12) * LIGHTS + (l >> 12)];
				}
			}
			break;
		case kTexture: {
				float uw = rUw + fx * duwdx;
				float vw = rVw + fx * dvwdx;
				const int fMax = (FOGS << 12) - 1;
				const float f0 = rF + fx * dfdx;
				int f, df;
				startStep(fFast, fStep, 512, f0, dfdx, n, 4096.f, 0, fMax, f, df);
				const int umax = (p.tw - 1) << 16, vmax = (p.th - 1) << 16;
				const uint8_t *tex = p.tex;
				const int tw = p.tw;
				const int dither = p.dither;
				const uint8_t *fogTab = p.fog ? shadeTab[0] : 0;     // [fog * LIGHTS + LIGHTS - 1][t]
				const uint8_t *by = bayer4 + (y & 3) * 4;
				int x = x0;
				float w0 = 1.f / iw;
				int u = clampi((int)(uw * w0 * 65536.f), 0, umax);
				int v = clampi((int)(vw * w0 * 65536.f), 0, vmax);
				while (x < x1) {
					const int m = x1 - x < 16 ? x1 - x : 16;
					iw += diwdx * m;
					uw += duwdx * m;
					vw += dvwdx * m;
					const float w1 = 1.f / iw;
					const int u1 = clampi((int)(uw * w1 * 65536.f), 0, umax);
					const int v1 = clampi((int)(vw * w1 * 65536.f), 0, vmax);
					const int du = m == 16 ? (u1 - u) >> 4 : (u1 - u) / m, dv = m == 16 ? (v1 - v) >> 4 : (v1 - v) / m;
					uint16_t *zr = zp + x;
					uint8_t *dr = dst + x;
					const int fa = f >> 12, fb = (f + df * (m - 1)) >> 12;
					if (!dither && zt && (!fogTab || fa == fb)) {
						// (the usual case: opaque, and one fog step over the 16 pixels)
						if (!fogTab || fa == 0) {
							for (int k = 0; k < m; ++k, zz += dzz, u += du, v += dv) {
								const int t = tex[(v >> 16) * tw + (u >> 16)];
								const int zv = zz >> 8;
								if (t && zv > zr[k]) {
									zr[k] = zv;
									dr[k] = t;
								}
							}
						} else {
							const uint8_t *row = fogTab + (fa * LIGHTS + LIGHTS - 1) * 256;
							for (int k = 0; k < m; ++k, zz += dzz, u += du, v += dv) {
								const int t = tex[(v >> 16) * tw + (u >> 16)];
								const int zv = zz >> 8;
								if (t && zv > zr[k]) {
									zr[k] = zv;
									dr[k] = row[t];
								}
							}
						}
						f += df * m;
					} else {
						for (int k = 0; k < m; ++k, zz += dzz, f += df, u += du, v += dv) {
							const int t = tex[(v >> 16) * tw + (u >> 16)];
							if (!t) {
								continue;
							}
							if (dither && (int)by[(x + k) & 3] * 16 + 8 >= dither) {
								continue;
							}
							const int zv = zz >> 8;
							if (zt) {
								if (zv <= zr[k]) {
									continue;
								}
								zr[k] = zv;
							}
							dr[k] = fogTab ? fogTab[((f >> 12) * LIGHTS + LIGHTS - 1) * 256 + t] : t;
						}
					}
					x += m;
					u = u1;
					v = v1;
				}
			}
			break;
		}
	}
	if (eng && p.kind == kLit) {
		litLast[litNow] = spRuns;
	}
}

// the corners through the matrices; texture u, v in 0..1; nx..: the normal (lit polygons)
float eyeZ(const Vertex &v) {
	const float *m = model.m;
	return m[2] * v.x + m[6] * v.y + m[10] * v.z + m[14];
}

void readyMvp() {
	mvp = proj;
	matMul(mvp, model);
	const float *m = model.m;
	const float a = m[0], b = m[4], c = m[8];
	const float d = m[1], e = m[5], f = m[9];
	const float g = m[2], h = m[6], i = m[10];
	cof[0] = e * i - f * h; cof[1] = -(d * i - f * g); cof[2] = d * h - e * g;     // x
	cof[3] = -(b * i - c * h); cof[4] = a * i - c * g; cof[5] = -(a * h - b * g);  // y
	cof[6] = b * f - c * e; cof[7] = -(a * f - c * d); cof[8] = a * e - b * d;     // z
	mvpDirty = false;
	++mvpGen;
}

void transform(const Vertex &v, Corner *c) {
	if (mvpDirty) {
		readyMvp();
	}
	KeptVertex &k = keptVertex[((uint32_t)(v.x * 73856093 ^ v.y * 19349663 ^ v.z * 83492791) >> 13) & (KEPT_VERTICES - 1)];
	if (k.gen == mvpGen && k.x == v.x && k.y == v.y && k.z == v.z) {
		c->x = k.cx;
		c->y = k.cy;
		c->z = 0;
		c->w = k.cw;
		c->u = c->v = 0;
		c->light = LIGHTS - 1;
		c->fog = k.fog;
		return;
	}
	const float *m = model.m;
	const float ez = m[2] * v.x + m[6] * v.y + m[10] * v.z + m[14];
	const float *p = mvp.m;
	c->x = p[0] * v.x + p[4] * v.y + p[8] * v.z + p[12];
	c->y = p[1] * v.x + p[5] * v.y + p[9] * v.z + p[13];
	c->z = 0;                       // (not needed: the depth is from 1/w)
	c->w = p[3] * v.x + p[7] * v.y + p[11] * v.z + p[15];
	c->u = c->v = 0;
	c->light = LIGHTS - 1;
	if (fogOn) {
		// linear, from 16 to 256 (eye distance)
		const float d = fabsf(ez);
		const float f = (256.f - d) * (1.f / (256.f - 16.f));
		c->fog = (f >= 1.f ? 0.f : f <= 0.f ? 1.f : 1.f - f) * (FOGS - 1);
	} else {
		c->fog = 0;
	}
	k.x = v.x;
	k.y = v.y;
	k.z = v.z;
	k.gen = mvpGen;
	k.cx = c->x;
	k.cy = c->y;
	k.cw = c->w;
	k.fog = c->fog;
}

// GL's light: from above, in the eye's space; the normal through the
// inverse of the model view's 3 x 3, made one long
float lightOf(const Vertex &v) {
	if (mvpDirty) {
		readyMvp();
	}
	// cofactors: the inverse's transpose, times the determinant (which is > 0 here)
	const float nx = v.nx, ny = v.ny, nz = v.nz;
	const float cx = cof[0] * nx + cof[1] * ny + cof[2] * nz;
	const float cy = cof[3] * nx + cof[4] * ny + cof[5] * nz;
	const float cz = cof[6] * nx + cof[7] * ny + cof[8] * nz;
	const float len2 = cx * cx + cy * cy + cz * cz;
	float k = .6f;
	if (len2 > 0.f && cy > 0.f) {
		// cy / |c|: 1/sqrt by its bits and one Newton step (0.2%: far under a light step)
		union { float f; uint32_t i; } r = { len2 };
		r.i = 0x5f3759dfu - (r.i >> 1);
		const float is = r.f * (1.5f - .5f * len2 * r.f * r.f);
		k += cy * is;
	}
	if (k > 1.f) {
		k = 1.f;
	}
	return (k - .6f) / .4f * (LIGHTS - 1);
}

// a polygon in clip space: cut at the near plane (w = 1), onto the screen,
// then as a fan of triangles
void drawPolygonTimed(Corner *in, int n, const Paint &p);
void drawPolygon(Corner *in, int n, const Paint &p) {
	const uint32_t t = NG_US;
	drawPolygonTimed(in, n, p);
	g_drawUs += NG_US - t;
}

void drawPolygonTimed(Corner *in, int n, const Paint &p) {
	readyView();
	Corner buf[2][24];
	Corner *src = in;
	int count = n;
	bool cut = false;
	for (int i = 0; i < n; ++i) {
		if (in[i].w < 1.f) {
			cut = true;
			break;
		}
	}
	if (cut) {
		int m = 0;
		Corner *out = buf[0];
		for (int i = 0; i < n && m < 22; ++i) {
			const Corner &s = in[i], &e = in[(i + 1) % n];
			const bool sIn = s.w >= 1.f, eIn = e.w >= 1.f;
			if (sIn) {
				out[m++] = s;
			}
			if (sIn != eIn) {
				const float t = (1.f - s.w) / (e.w - s.w);
				Corner &o = out[m++];
				o.x = s.x + (e.x - s.x) * t;
				o.y = s.y + (e.y - s.y) * t;
				o.z = 0;
				o.w = 1.f;
				o.u = s.u + (e.u - s.u) * t;
				o.v = s.v + (e.v - s.v) * t;
				o.light = s.light + (e.light - s.light) * t;
				o.fog = s.fog + (e.fog - s.fog) * t;
			}
		}
		if (m < 3) {
			return;
		}
		src = out;
		count = m;
	}
	ScreenCorner sc[24];
	for (int i = 0; i < count; ++i) {
		const Corner &c = src[i];
		const float iw = 1.f / c.w;
		// clip space -1..1 to the viewport; y up there, down here
		sc[i].x = vx + (c.x * iw + 1.f) * .5f * vw;
		if (lowDetail) {
			sc[i].x *= .5f;
		}
		sc[i].y = vy + (1.f - c.y * iw) * .5f * vh;
		sc[i].iw = iw;
		sc[i].uw = c.u * p.tw * iw;
		sc[i].vw = c.v * p.th * iw;
		sc[i].light = c.light;
		sc[i].fog = c.fog;
		// (far away, off the screen: no further)
		if (sc[i].x < -10000.f) sc[i].x = -10000.f; else if (sc[i].x > 10000.f) sc[i].x = 10000.f;
		if (sc[i].y < -10000.f) sc[i].y = -10000.f; else if (sc[i].y > 10000.f) sc[i].y = 10000.f;
	}
	lowUsed |= lowDetail;
	if (g_backCull && (p.kind == kLit || p.kind == kSolid) && depthTest) {
		// the objects' shaded polygons facing away (their models are closed, wound
		// one way): hidden behind the front ones anyway, so not drawn
		float area = 0;
		for (int i = 0; i < count; ++i) {
			const ScreenCorner &s0 = sc[i], &s1 = sc[i + 1 < count ? i + 1 : 0];
			area += s0.x * s1.y - s1.x * s0.y;
		}
		if (area < 0.f) {
			return;
		}
	}
	for (int i = 1; i + 1 < count; ++i) {
		drawTriangle(&sc[0], &sc[i], &sc[i + 1], p);
	}
}

// the fog steps this polygon's textures need, made before drawing
void readyFog(const Corner *c, int n) {
	float lo = FOGS, hi = 0;
	for (int i = 0; i < n; ++i) {
		if (c[i].fog < lo) lo = c[i].fog;
		if (c[i].fog > hi) hi = c[i].fog;
	}
	// (one step more at the top: the rows' rounding allowance, see linFast)
	for (int f = clampi((int)lo, 0, FOGS - 1); f <= clampi((int)hi + 1, 0, FOGS - 1); ++f) {
		shade(f, LIGHTS - 1);
	}
}

void readyLit(const Corner *c, int n, int color) {
	if (spOn) {
		litNow = (litNow + 1) % LIT_SLOTS;
		if (litByTri[litNow]) {
			if (spDirty) {
				ng_span_wait();
			}
			litByTri[litNow] = false;
		}
		spFree(litLast[litNow]);
		litColor = litSlots[litNow];
	}
	float flo = FOGS, fhi = 0, llo = LIGHTS, lhi = 0;
	for (int i = 0; i < n; ++i) {
		flo = MIN(flo, c[i].fog); fhi = MAX(fhi, c[i].fog);
		llo = MIN(llo, c[i].light); lhi = MAX(lhi, c[i].light);
	}
	for (int f = clampi((int)flo, 0, FOGS - 1); f <= clampi((int)fhi + 1, 0, FOGS - 1); ++f) {
		for (int l = clampi((int)llo, 0, LIGHTS - 1); l <= clampi((int)lhi + 1, 0, LIGHTS - 1); ++l) {
			const int k = f * LIGHTS + l;
			litColor[k] = (shadeReady[k] ? shadeTab[k] : shade(f, l))[color];
		}
	}
}

int flatTint(int color) {
	switch (color) {
	case kFlatColorRed: return 0;
	case kFlatColorGreen: return 1;
	case kFlatColorYellow: return 2;
	case kFlatColorBlue: return 3;
	case kFlatColorShadow: return 4;
	case kFlatColorLight: return 5;
	case kFlatColorLight9: return 6;
	}
	return -1;
}

bool piReady();
void piTex(const Vertex *v, int n, const float *uv, const uint8_t *tex, const uint8_t *etex, int tw, int th, int dither);
bool piTextured(const Vertex *v, int n, const float *uv, const uint8_t *tex, int tw, int th, int dither);

void drawTextured(const Vertex *v, int n, const float *uv, const uint8_t *tex, int tw, int th, int dither) {
	if (piTextured(v, n, uv, tex, tw, th, dither)) {
		return;
	}
	if (!tex || tw <= 0 || th <= 0) {
		return;
	}
	Corner c[16];
	n = MIN(n, 16);
	for (int i = 0; i < n; ++i) {
		transform(v[i], &c[i]);
		c[i].u = uv[i * 2];
		c[i].v = uv[i * 2 + 1];
	}
	Paint p;
	memset(&p, 0, sizeof(p));
	p.kind = kTexture;
	p.tex = tex;
	p.tw = tw;
	p.th = th;
	p.dither = dither >= 255 ? 0 : dither;
	p.fog = fogOn;
	if (spOn && (depthTest || spSee0) && !p.dither) {
		p.etex = engineTexture(tex, tw * th);
	}
	if (p.fog) {
		readyFog(c, n);
	}
	drawPolygon(c, n, p);
}

// as drawTextured, by the Pi
bool piTextured(const Vertex *v, int n, const float *uv, const uint8_t *tex, int tw, int th, int dither) {
	if (!piReady()) {
		return false;
	}
	if (!tex || tw <= 0 || th <= 0) {
		return true;
	}
	n = MIN(n, 16);
	dither = dither >= 255 ? 0 : dither;
	const uint8_t *etex = 0;
	if (spOn && (depthTest || (spSee0 && piSee0)) && !dither) {
		etex = engineTexture(tex, tw * th);     // (before the polygon: it may end the batch)
	}
	if (fogOn && !fogRowsReady) {
		for (int f = 0; f < FOGS; ++f) {
			shade(f, LIGHTS - 1);
		}
		fogRowsReady = true;
	}
	piTex(v, n, uv, tex, etex, tw, th, dither);
	return true;
}


// ------------------------------------------------------------ the Pi does the 3D maths (0.53)
// With the pager on, the polygons of a picture go to the Pi Zero as they come
// (their corners, colours, textures, the matrices: GEO_CMD in its memory), and
// when the picture is done (or the CPU must draw something itself) the Pi works
// them out and the drawing unit's registers come back: geo_pi.h.  "nopi=1":
// the Next does it all, as before.
int piState;                            // 0 not known yet, 1 the Pi does it, 2 not
// (0.53 overlap) two batches: the Pi works one out while the Next writes the next
// and draws the one before ("nooverlap=1": one at a time)
inline uint32_t *piCmdOf(uint32_t b) {
	return (uint32_t *)((uint8_t *)NG_PAGED + GEO_CMD + b * GEO_CMD_BUF);
}
uint32_t *piCmd = (uint32_t *)((uint8_t *)NG_PAGED + GEO_CMD);           // the batch being written
uint32_t piBuf;                         // (which)
bool piAsync;                           // the Pi's program can overlap
int piPend = -1;                        // the batch the Pi is working on (its buffer), or none
uint32_t piPendN;
int piPendLocals;
uint32_t piChunkWords = GEO_CMD_MAX - 256;  // a batch goes when this long
uint32_t piN;                           // the batch's words so far
uint32_t piMatsGen;                     // the matrices the Pi has (mvpGen)
// what the CPU draws itself, in its place in the batch: particles
struct PiLocal {
	int16_t x, y;
	uint16_t zv;
	uint8_t color, depth;
	const uint8_t *tab;
};
enum { PI_LOCALS = 1024 };
PiLocal piLocalBuf[2][PI_LOCALS];
PiLocal *piLocal = piLocalBuf[0];
int piLocals;
// the lit colours' tables, all of them (the Pi only says which colour):
// colour c's light x fog steps at litFull[c]
uint8_t litFull[256][FOGS * LIGHTS] __attribute__((aligned(4)));

// (a write to the Pi's memory can still be on its way to the pager when register 7 is written:
// the pager then starts the step under it, the write's answer goes to the pager's own read of
// the page and the CPU waits for ever. A read through the pager waits for every write before it.)
inline void pgFence() {
	(void)*(volatile uint32_t *)NG_UNCACHED(&piCmd[piN ? piN - 1 : 0]);
}

// (core 0.53: while the pager sends or lets go of a page it shares the SRAM with the CPU's
// own accesses without telling them apart: one of the CPU's (the stack, the sound's
// interrupt) then goes wrong and a wrong word goes to the Pi. So a page step is waited
// for here with interrupts off, the CPU touching nothing but the pager's registers.)
inline void pgCmd(uint32_t v) {
	pgFence();
	while (NG_PG(0) & 4) ;
	if ((v >> 30) == 3) {
		NG_PG(7) = v;           // (a ring: no SRAM)
		return;
	}
	uint32_t ms;
	__asm__ volatile("csrrci %0, mstatus, 8" : "=r"(ms));
	NG_PG(7) = v;
	while (NG_PG(0) & 4) ;
	__asm__ volatile("csrw mstatus, %0" :: "r"(ms));
}

inline uint32_t pgRing(uint32_t v) {
	pgCmd(3u << 30 | v);
	while (NG_PG(0) & 4) ;
	return (NG_PG(0) & NG_PG_FAILED) ? GEO_ANSWER_BAD : NG_PG(7) & 0xFFFF;
}

bool piReady() {
	if (piState == 0) {
		piState = 2;
		// (the pager on, with register 7: core 0.53 or later)
		if (spTri && (NG_PG(0) & 0x1B) == 0x13 && !ng_arg("nopi", 0)) {
			if (pgRing(0) == GEO_HELLO) {
				piState = 1;
				ng_log("Fade to Black: the Pi does the 3D maths");
				const uint32_t ov = pgRing(3u << 22);
				// (a 0.53 Pi program sets the textured without the depth test up for the
				// depth test: those stay the CPU's with it)
				piSee0 = ov == GEO_OVERLAP54;
				if ((ov == GEO_OVERLAP || ov == GEO_OVERLAP54) && !ng_arg("nooverlap", 0)) {
					piAsync = true;
					const char *c = ng_arg("pichunk", 0);
					piChunkWords = c ? (uint32_t)atoi(c) : 768;
					piChunkWords = piChunkWords < 512 ? 512 : piChunkWords > GEO_CMD_MAX - 256 ? GEO_CMD_MAX - 256 : piChunkWords;
					ng_log("Fade to Black: the Pi works while the Next draws");
				}
			}
		}
	}
	return piState == 1;
}

// colour c's light x fog steps, one entry at a time (only the colours used)
void readyLitFull(int c) {
	if (litFullReady[c]) {
		return;
	}
	prepareTables();
	for (int f = 0; f < FOGS; ++f) {
		for (int l = 0; l < LIGHTS; ++l) {
			const int n = f * LIGHTS + l;
			int v;
			if (shadeReady[n]) {
				v = shadeTab[n][c];
			} else if (f == 0 && l == LIGHTS - 1) {
				v = c;
			} else {
				const int light = 154 + l * (256 - 154) / (LIGHTS - 1);
				const int fog = f * 256 / (FOGS - 1);
				int rgb[3];
				for (int k = 0; k < 3; ++k) {
					const int q = clut[c * 3 + k] * light >> 8;
					rgb[k] = (q * (256 - fog) + kFogGrey * fog) >> 8;
				}
				v = c ? nearest(rgb[0], rgb[1], rgb[2]) : 0;
			}
			litFull[c][n] = v;
		}
	}
	litFullReady[c] = true;
}

uint32_t piSum;                         // (the batch's words added up: the Pi checks them)
inline void piPut(uint32_t v) {
	piSum += v;
	piCmd[piN++] = v;
}

uint32_t piBatch, meshBatch;            // (the batches begun; the one the object's C_MESH went in)
uint32_t meshHdr[3];                    // the object being drawn: its C_MESH (Render::meshBegin)

void piBegin() {
	piRec = true;
	++piBatch;
	piSum = 0;
	piN = 0;
	piMatsGen = 0;
	piPut(C_CTX);
	piPut(vx);
	piPut(vy);
	piPut(vw);
	piPut(vh);
	piPut(cx0 | cx1 << 16);
	piPut((lowDetail ? 1 : 0) | (g_backCull ? 2 : 0));
	piPut((uint32_t)(shadeTab[0] + (LIGHTS - 1) * 256));
	piPut((uint32_t)litFull);
	piPut((uint32_t)ident);
}

// a polygon's start: the batch and the matrices as they are now
void piPolygon() {
	if (pumpR) {
		piPump(false);          // (the batch before: what the unit has room for)
	}
	if (!piRec) {
		piBegin();
	}
	if (mvpDirty) {
		readyMvp();
	}
	if (piMatsGen != mvpGen) {
		piPut(C_MATS);
		for (int i = 0; i < 16; ++i) {
			uint32_t u;
			memcpy(&u, &proj.m[i], 4);
			piPut(u);
		}
		for (int i = 0; i < 16; ++i) {
			uint32_t u;
			memcpy(&u, &model.m[i], 4);
			piPut(u);
		}
		piMatsGen = mvpGen;
	}
	lowUsed |= lowDetail;
}

inline bool fits16(int v) {
	return v >= -32768 && v < 32768;
}

// a plain, lit or see-through polygon to the Pi
void piFlat(const Vertex *v, int n, Kind kind, int color, bool light) {
	piPolygon();
	bool wide = false, small = true;
	for (int i = 0; i < n; ++i) {
		const Vertex &q = v[i];
		wide |= !fits16(q.x) || !fits16(q.y) || !fits16(q.z);
		small &= q.x >= -128 && q.x < 128 && q.z >= -128 && q.z < 128 && q.y >= 0 && q.y < 128
		         && (!light || (q.nx >= -4 && q.nx < 4 && q.ny >= -4 && q.ny < 4 && q.nz >= -4 && q.nz < 4));
	}
	if (kind == kLit) {
		readyLitFull(color);
	}
	piPut(C_FLAT | n << 4 | kind << 9 | (depthTest ? 1 << 11 : 0) | (fogOn ? 1 << 12 : 0) | (light ? 1 << 13 : 0)
	      | (wide ? 1 << 14 : 0) | (small ? 1 << 15 : 0) | color << 16);
	for (int i = 0; i < n; ++i) {
		const Vertex &q = v[i];
		if (small) {
			// (an object's corner, as its data has it: one word)
			piPut((uint32_t)(q.x & 255) << 24 | (q.z & 255) << 16 | q.y << 9
			      | (light ? (q.nx & 7) << 6 | (q.ny & 7) << 3 | (q.nz & 7) : 0));
		} else if (wide) {
			piPut(q.x);
			piPut(q.y);
			piPut(q.z);
			if (light) {
				piPut(q.nx);
				piPut(q.ny);
				piPut(q.nz);
			}
		} else {
			piPut((q.x & 0xFFFF) | q.y << 16);
			if (light) {
				// (the light only takes the normal's direction: made small enough, as one)
				int nx = q.nx, ny = q.ny, nz = q.nz;
				while (!fits16(nx) || !fits16(ny) || !fits16(nz)) {
					nx >>= 1;
					ny >>= 1;
					nz >>= 1;
				}
				piPut((q.z & 0xFFFF) | nx << 16);
				piPut((ny & 0xFFFF) | nz << 16);
			} else {
				piPut(q.z & 0xFFFF);
			}
		}
	}
	if (piN > piChunkWords) {
		piChunk();
	}
}

// a textured one (u, v: 0, a half or 1)
void piTex(const Vertex *v, int n, const float *uv, const uint8_t *tex, const uint8_t *etex, int tw, int th, int dither) {
	piPolygon();
	bool wide = false;
	for (int i = 0; i < n; ++i) {
		wide |= !fits16(v[i].x) || !fits16(v[i].y) || !fits16(v[i].z);
	}
	piPut(C_TEX | n << 4 | (depthTest ? 1 << 11 : 0) | (fogOn ? 1 << 12 : 0) | (wide ? 1 << 14 : 0) | dither << 16);
	piPut((uint32_t)etex);
	piPut((uint32_t)tex);
	piPut(tw | th << 16);
	for (int i = 0; i < n; ++i) {
		const Vertex &q = v[i];
		const uint32_t u = (uint32_t)(uv[i * 2] * 128.f + .5f), w = (uint32_t)(uv[i * 2 + 1] * 128.f + .5f);
		if (wide) {
			piPut(q.x);
			piPut(q.y);
			piPut(q.z);
			piPut(u | w << 8);
		} else {
			piPut((q.x & 0xFFFF) | q.y << 16);
			piPut((q.z & 0xFFFF) | u << 16 | w << 24);
		}
	}
	if (piN > piChunkWords) {
		piChunk();
	}
}

void drawLocal(const PiLocal &l) {
	spSyncEngine();
	for (int j = l.y; j < l.y + 2; ++j) {
		if (j < vy || j >= vy + vh) {
			continue;
		}
		for (int i = l.x; i < l.x + (lowDetail ? 1 : 2); ++i) {
			if (i < cx0 || i >= cx1) {
				continue;
			}
			const int o = j * W + i;
			if (l.depth) {
				if (l.zv <= zbuf[o]) {
					continue;
				}
				zbuf[o] = l.zv;
			}
			g_frame[o] = l.tab ? l.tab[g_frame[o]] : l.color;
		}
	}
}

// a triangle the unit can't take, as the Pi left it: drawn here, as before
void piTriangle(uint32_t h, const uint32_t *cmd, const ScreenCorner *sc) {
	Paint p;
	memset(&p, 0, sizeof(p));
	depthTest = (h >> 11 & 1) != 0;
	geoView.depthTest = depthTest;
	if ((h & 15) == C_TEX) {
		p.kind = kTexture;
		p.etex = (const uint8_t *)cmd[1];
		p.tex = (const uint8_t *)cmd[2];
		p.tw = cmd[3] & 0xFFFF;
		p.th = cmd[3] >> 16;
		p.dither = h >> 16;
		p.fog = (h >> 12 & 1) != 0;
	} else {
		p.kind = (Kind)(h >> 9 & 3);
		p.color = h >> 16 & 255;
		if (p.kind == kTint) {
			p.tab = tint(p.color);  // (a see-through one's colour: its table's number)
		} else if (p.kind == kLit) {
			litColor = litFull[p.color];
		}
	}
	drawTriangle(&sc[0], &sc[1], &sc[2], p);
}

// the batch written: closed and its pages sent
void piClose() {
	piRec = false;
	piPut(C_END);
	piPut(piSum);
	// (the batch's last write has reached the pager's pool before the pages are sent:
	// pgCmd reads it back through it, which waits for that)
	const uint32_t cmdPages = (piN * 4 + 4095) >> 12;
	for (uint32_t i = 0; i < cmdPages; ++i) {
		pgCmd(1u << 30 | (((GEO_CMD + piBuf * GEO_CMD_BUF) >> 12) + i));    // (sent now if written)
	}
}

// the Pi rung for it (op: 0 do it now, 1 start it): its answer; a batch not as
// written there (a page not as sent) is sent once more
uint32_t piLaunch(uint32_t op) {
	const uint32_t v = op << 22 | piBuf << 21 | piN;
	uint32_t ans = pgRing(v);
	if ((ans & GEO_ANSWER_BAD) && ((ans >> 12 & 7) == 4 || (ans >> 12 & 7) == 5) && !(NG_PG(0) & NG_PG_FAILED)) {
		static int resent;
		if (resent < 8) {
			char m[96];
			snprintf(m, sizeof(m), "Fade to Black: batch sent again (answer %x, %u words)", (unsigned)ans, (unsigned)piN);
			ng_log(m);
		}
		++resent;
		const uint32_t cmdPages = (piN * 4 + 4095) >> 12;
		for (uint32_t i = 0; i < cmdPages; ++i) {
			volatile uint32_t *w = (volatile uint32_t *)NG_UNCACHED(piCmd + i * 1024);
			*w = *w;
		}
		for (uint32_t i = 0; i < cmdPages; ++i) {
			pgCmd(1u << 30 | (((GEO_CMD + piBuf * GEO_CMD_BUF) >> 12) + i));
		}
		ans = pgRing(v);
	}
	return ans;
}

// a refused batch: true (it is lost: a picture with things missing; after 8 the Next does it all)
bool piRefused(uint32_t ans, uint32_t n) {
	if (!(ans & GEO_ANSWER_BAD)) {
		return false;
	}
	static int fails;
	char m[96];
	snprintf(m, sizeof(m), "Fade to Black: the Pi didn't do the 3D maths: answer %x, %u words, pager %x",
	         (unsigned)ans, (unsigned)n, (unsigned)NG_PG(0));
	if (fails < 8) {
		ng_log(m);
	}
	if (++fails >= 8 || (NG_PG(0) & NG_PG_FAILED)) {
		ng_log("Fade to Black: the Next does the 3D maths");
		piState = 2;
	}
	return true;
}

inline uint32_t piWaitRing() {
	const uint32_t t0 = NG_US;
	const uint32_t ans = pgRing(2u << 22);
	const uint32_t t = NG_US - t0;
	g_piUs += t;
	g_drawUs += t;                  // (in both: the drawing waits for the Pi)
	return ans;
}


// the next to be written in the other buffer
void piSwap() {
	piBuf ^= 1;
	piCmd = piCmdOf(piBuf);
	piLocal = piLocalBuf[piBuf];
	piLocals = 0;
	piN = 0;
}

// (0.54) A batch's results go to the drawing unit a triangle at a time while
// the game goes on writing the next batch (piPump, from each polygon it
// writes), so that the unit draws while the game works: the game waits for it
// only when it must (the batch's buffers wanted again, or the picture done).
// The batch's buffer is written again meanwhile: what its CPU-drawn triangles
// and particles need from it is copied first.  "nopump=1": as before.
struct PumpTri {
	uint32_t w[4];                  // the polygon's command: header, etex, tex, tw | th
};
enum { PUMP_TRIS = 1024 };
PumpTri pumpTri[PUMP_TRIS];
PiLocal pumpLoc[PI_LOCALS];
const uint32_t *pumpR;                  // the next result to draw (0: none)
int pumpTriI, pumpNLoc;
uint32_t pumpCmdN;
uint32_t pumpBusy = 0x100;              // the status bit to wait on: (core 0.54) the triangle unit's own, else busy at all
bool pumpOn = true;

void piPump(bool all);

// (the overlap) the batch so far to the Pi; the one it did before drawn while it works
bool piReplayStart(uint32_t b, uint32_t ans, uint32_t cmdN, const PiLocal *loc, int nLoc);
void piChunk() {
	if (!piAsync) {
		piFinish();
		return;
	}
	const uint32_t t0 = NG_US;
	piClose();
	const int prev = piPend;
	const uint32_t prevN = piPendN;
	const int prevLocals = piPendLocals;
	uint32_t prevAns = 0;
	const uint32_t t1 = NG_US;
	g_piUs += t1 - t0;
	g_drawUs += t1 - t0;
	piPump(true);                   // (the one before: its results' pages are written again now)
	if (prev >= 0) {
		prevAns = piWaitRing();
	}
	const uint32_t t2 = NG_US;
	const uint32_t ans = piLaunch(1);
	piPend = -1;
	if (ans == GEO_STARTED) {
		piPend = piBuf;
		piPendN = piN;
		piPendLocals = piLocals;
	} else {
		piRefused(GEO_ANSWER_BAD | ans, piN);   // (lost)
	}
	g_piUs += NG_US - t2;
	g_drawUs += NG_US - t2;
	if (prev >= 0 && piReplayStart(prev, prevAns, prevN, piLocalBuf[prev], prevLocals)) {
		piPump(!pumpOn);
	}
	piSwap();
}

// the batch to the Pi, and all that comes back to the drawing unit
void piFinish() {
	if (piRec) {
		if (piAsync && piState == 1) {
			piChunk();
		} else {
			const uint32_t t0 = NG_US;
			piClose();
			piPump(true);
			const uint32_t ans = piLaunch(0);
			g_piUs += NG_US - t0;
			g_drawUs += NG_US - t0;
			if (piReplayStart(piBuf, ans, piN, piLocal, piLocals)) {
				piPump(true);
			}
			piLocals = 0;
			piN = 0;
		}
	}
	piPump(true);
	if (piPend >= 0) {
		const int b = piPend;
		piPend = -1;
		const uint32_t ans = piWaitRing();
		if (piReplayStart(b, ans, piPendN, piLocalBuf[b], piPendLocals)) {
			piPump(true);
		}
	}
}

// batch b's results (ans: its answer) made ready for the drawing unit: false if none
bool piReplayStart(uint32_t b, uint32_t ans, uint32_t cmdN, const PiLocal *loc, int nLoc) {
	if (piRefused(ans, cmdN)) {
		return false;
	}
	const uint32_t t1 = NG_US;
	const uint32_t resAt = b ? GEO_RES1 : GEO_RES;
	const uint32_t *cmd = piCmdOf(b);
	for (uint32_t i = 0; i < ans; ++i) {
		pgCmd(2u << 30 | ((resAt >> 12) + i));          // (the old copies let go)
	}
	while (NG_PG(0) & 4) ;
	ng_cache_flush();
	// the results, checked first: a wrong one could send the drawing unit anywhere
	const uint32_t *r = (const uint32_t *)((uint8_t *)NG_PAGED + resAt);
	{
		const uint32_t n = r[0];
		uint32_t sum = 0;
		if (n + 2 <= ans * 1024) {
			for (uint32_t i = 0; i < n; ++i) {
				sum += r[2 + i];
			}
		}
		if (n + 2 > ans * 1024 || sum != r[1] || n < 3 || r[2 + n - 3] != R_END) {
			static int bad;
			if (bad < 8) {
				char m[96];
				snprintf(m, sizeof(m), "Fade to Black: the Pi's answer not as sent: %u pages, %u words, sum %x not %x",
				         (unsigned)ans, (unsigned)n, (unsigned)sum, (unsigned)r[1]);
				ng_log(m);
			}
			if (++bad >= 8) {
				ng_log("Fade to Black: the Next does the 3D maths");
				piState = 2;
			}
			g_drawUs += NG_US - t1;
			return false;
		}
		r += 2;
	}
	// what the CPU draws, from the batch's buffers (written again from now): copied
	int nTri = 0;
	for (const uint32_t *q = r; ; ) {
		const uint32_t h = *q++;
		const uint32_t op = h & 0xFF;
		if (op == R_BLOCK) {
			q += h >> 8 & 0xFF;
		} else if (op == R_TRI) {
			if (!(h >> 8 & 1)) {
				if (q[0] >= cmdN || nTri >= PUMP_TRIS) {
					break;          // (piPump stops there)
				}
				memcpy(pumpTri[nTri++].w, cmd + q[0], 16);
			}
			q += 1 + 21;
		} else if (op != R_LOCAL) {
			break;
		}
	}
	pumpNLoc = nLoc < PI_LOCALS ? nLoc : PI_LOCALS;
	if (loc != pumpLoc) {
		memcpy(pumpLoc, loc, pumpNLoc * sizeof(PiLocal));
	}
	pumpR = r;
	pumpTriI = 0;
	pumpCmdN = cmdN;
	g_drawUs += NG_US - t1;
	return true;
}

// the batch's results to the drawing unit: all of them, or while the unit is free
void piPump(bool all) {
	if (!pumpR) {
		return;
	}
	const uint32_t t1 = NG_US;
	const bool dt = depthTest;
	readyView();
	piReplaying = true;
	const uint32_t *r = pumpR;
	for (bool more = true; more; ) {
		if (!all && (NG_SP(0) & pumpBusy)) {
			break;                  // (back to the game: the unit has work)
		}
		const uint32_t h = *r++;
		switch (h & 0xFF) {
		case R_BLOCK: {
				const uint32_t first = h >> 16, n = h >> 8 & 0xFF;
				if (first == 0 || first + n > 36 || (first <= 29 && first + n > 28)) {
					ng_log("Fade to Black: the Pi's answer has a wrong register");
					r = 0;
					more = false;
					break;
				}
				volatile uint32_t *d = &NG_SP(h >> 16);
				for (uint32_t n = h >> 8 & 0xFF; n; --n) {
					*d++ = *r++;
				}
				spDirty = true;
			}
			break;
		case R_TRI: {
				ScreenCorner sc[3];
				memcpy(sc, r + 1, sizeof(sc));
				if (h >> 8 & 1) {
					piTriangle(r[0], 0, sc);        // (an object's polygon: its paint in a C_FLAT header)
				} else {
					if (r[0] >= pumpCmdN || pumpTriI >= PUMP_TRIS) {
						r = 0;
						more = false;
						break;
					}
					const uint32_t *w = pumpTri[pumpTriI++].w;
					piTriangle(w[0], w, sc);
				}
				r += 1 + 21;
			}
			break;
		case R_LOCAL:
			if ((h >> 8) < (uint32_t)pumpNLoc) {
				drawLocal(pumpLoc[h >> 8]);
			}
			break;
		case R_END:
			g_drawTris += r[0];
			g_drawPixels += r[1];
			r = 0;
			more = false;
			break;
		default:
			ng_log("Fade to Black: the Pi's answer is not as written");
			r = 0;
			more = false;
			break;
		}
	}
	pumpR = r;
	depthTest = dt;
	geoView.depthTest = dt;
	piReplaying = false;
	g_drawUs += NG_US - t1;
}

}

// ------------------------------------------------------------ Render
static float cameraX, cameraY, cameraZ, cameraPitch;

Render::Render(const RenderParams *params) {
	memset(_clut, 0, sizeof(_clut));
	_aspectRatio = 1.;
	_fov = 0;
	_screenshotBuf = 0;
	memset(&_overlay, 0, sizeof(_overlay));
	_overlay.r = _overlay.g = _overlay.b = 255;
	_viewport.changed = true;
	_viewport.wScale = 256;
	_viewport.hScale = 256;
	_paletteGreyScale = false;
	_paletteRgbScale = 256;
	_fog = params->fog;
	_lighting = params->gouraud;
	_drawObjectIgnoreDepth = false;
	_framesCount = 0;
	_framesPerSec = 0;
	_w = W;
	_h = H;
	depthTest = false;
	for (int i = 0; i < 256; ++i) {
		ident[i] = i;
	}
	spOn = ng_span_there() && (NG_SP(0) & SPZ_HAS) && !ng_arg("nospan", 0);
	spTri = spOn && (NG_SP(0) & 0x1000) && !ng_arg("notri", 0);
	spSee0 = spTri && (NG_SP(0) & 0x2000) && !ng_arg("nosee0", 0);
	pumpBusy = (NG_SP(0) & 0x2000) ? 0x4000 : 0x100;   // (core 0.54: [14] the triangle unit works)
	pumpOn = !ng_arg("nopump", 0);
	if (spOn) {
		SPZ_MASK = 0x0FFFFFFF;
		SPT_FB = (uint32_t)g_frame;
		SPT_ZB = (uint32_t)zbuf;
		SPZ_STRIDE = 0;
		SPZ_CMAP = 0;
		ng_log("Fade to Black: the core's drawing unit draws");
	}
	matIdentity(proj);
	matIdentity(model);
}

Render::~Render() {
	free(_screenshotBuf);
	free(_overlay.tex);
}

void Render::flushCachedTextures() {
	spSync();
	for (int i = 0; i < KEPT; ++i) {
		free(kept[i].data);
		kept[i].data = 0;
	}
}

void Render::resizeScreen(int w, int h, float *p, int fov) {
	_w = W;
	_h = H;
	_aspectRatio = 1.;
	_fov = fov / 360.;
	_viewport.x = 0;
	_viewport.y = 0;
	_viewport.w = W;
	_viewport.h = H;
	_viewport.changed = true;
}

void Render::setCameraPos(int x, int y, int z, int shift) {
	const float div = 1 << shift;
	cameraX = x / div;
	cameraZ = z / div;
	cameraY = y / div;
}

void Render::setCameraPitch(int ry) {
	cameraPitch = ry * 360 / 1024.;
}

bool Render::hasTexture(int16_t key) {
	return findKept(key) != 0;
}

void Render::prepareTextureLut(const uint8_t *data, int w, int h, const uint8_t *pal, int16_t texKey) {
	// in the colours of now: each the nearest of its own palette's
	uint8_t *d = (uint8_t *)malloc(w * h);
	if (!d) {
		return;
	}
	prepareTables();
	uint8_t map[256];
	map[0] = 0;
	for (int i = 1; i < 256; ++i) {
		map[i] = pal ? nearest(pal[i * 3], pal[i * 3 + 1], pal[i * 3 + 2]) : i;
	}
	for (int i = 0; i < w * h; ++i) {
		d[i] = map[data[i]];
	}
	keep(texKey, d, w, h);
}

void Render::prepareTextureRgb(const uint8_t *data, int w, int h, int16_t texKey) {
	uint8_t *d = (uint8_t *)malloc(w * h);
	if (!d) {
		return;
	}
	prepareTables();
	for (int i = 0; i < w * h; ++i, data += 4) {
		const int c = nearest(data[0], data[1], data[2]);
		d[i] = c ? c : 1;
	}
	keep(texKey, d, w, h);
}

void Render::releaseTexture(int16_t texKey) {
	spSync();
	KeptTexture *k = findKept(texKey);
	if (k) {
		free(k->data);
		k->data = 0;
	}
}

void Render::drawPolygonFlat(const Vertex *vertices, int verticesCount, int color) {
	Corner c[16];
	const int n = MIN(verticesCount, 16);
	if (n < 3) {
		return;
	}
	Paint p;
	memset(&p, 0, sizeof(p));
	const int t = flatTint(color);
	if (t >= 0) {
		p.kind = kTint;
		p.tab = tint(t);
	} else if (color > 0 && color < 256) {
		p.kind = (fogOn || (_lighting && lightOn)) ? kLit : kSolid;
		p.color = color;
	} else {
		return;                 // (colour 0: seen through)
	}
	if (piReady()) {
		piFlat(vertices, n, p.kind, t >= 0 ? t : color, p.kind == kLit && _lighting && lightOn);
		return;
	}
	bool allFront = true;
	for (int i = 0; i < n; ++i) {
		transform(vertices[i], &c[i]);
		allFront &= c[i].w >= 1.f;
	}
	if (g_backCull && p.kind != kTint && depthTest && allFront) {
		// facing away (see drawPolygonTimed): known before the light is worked out.
		// The screen's y goes down, so away is a positive area here.
		float area = 0;
		const float iwl = 1.f / c[n - 1].w;
		float px = c[n - 1].x * iwl, py = c[n - 1].y * iwl;
		for (int i = 0; i < n; ++i) {
			const float iw = 1.f / c[i].w;
			const float x = c[i].x * iw, y = c[i].y * iw;
			area += px * y - x * py;
			px = x;
			py = y;
		}
		if (area > 0.f) {
			return;
		}
	}
	if (p.kind == kLit && _lighting && lightOn) {
		for (int i = 0; i < n; ++i) {
			c[i].light = lightOf(vertices[i]);
		}
	}
	if (p.kind == kLit) {
		readyLit(c, n, color);
	}
	drawPolygon(c, n, p);
}

// (0.53) an object whose plain coloured polygons the Pi draws from its data, which it
// has (in the paged window, sent there once): Game::drawSceneObjectMesh
bool Render::meshBegin(const uint8_t *polygons, const uint8_t *vertices, int verticesCount, bool noLight3) {
	if (!piReady()) {
		return false;
	}
	const uint32_t pa = (uint32_t)polygons & 0x7FFFFFFFu, va = (uint32_t)vertices & 0x7FFFFFFFu;
	const uint32_t lo = (uint32_t)NG_PAGED, hi = (uint32_t)NG_PAGED + GEO_CMD;
	if (pa < lo || pa >= hi || va < lo || va + verticesCount * 4 > hi) {
		return false;
	}
	MeshSeen &m = meshSeen[(pa >> 2 ^ pa >> 11) & (MESH_SEEN - 1)];
	if (m.p != polygons || m.gen != palGen) {
		// its length, and the lit colours' tables it needs
		const uint8_t *q = polygons;
		for (int count = *q++; count; count = *q++) {
			const int color = q[0] | q[1] << 8;
			q += 2 + ((count & 0x40) ? 1 : 2) * ((count & 15) + 1);
			if ((color >> 8) <= 1 && (color & 255)) {
				readyLitFull(color & 255);
			}
			if (q - polygons > 65536) {
				return false;   // (not an object's list after all)
			}
		}
		if (m.p != polygons) {
			// to the Pi, if written here since (the level's data, as it was loaded)
			const uint32_t e = (uint32_t)q & 0x7FFFFFFFu;
			for (uint32_t a = pa & ~4095u; a < e; a += 4096) {
				pgCmd(1u << 30 | (a - lo) >> 12);
			}
			for (uint32_t a = va & ~4095u; a < va + verticesCount * 4; a += 4096) {
				pgCmd(1u << 30 | (a - lo) >> 12);
			}
		}
		m.p = polygons;
		m.gen = palGen;
	}
	piPolygon();
	meshHdr[0] = C_MESH | (depthTest ? 1 << 4 : 0) | (fogOn ? 1 << 5 : 0) | (_lighting && lightOn ? 1 << 6 : 0) | (noLight3 ? 1 << 7 : 0);
	meshHdr[1] = va;
	meshHdr[2] = verticesCount;
	piPut(meshHdr[0]);
	piPut(meshHdr[1]);
	piPut(meshHdr[2]);
	meshBatch = piBatch;
	return true;
}

void Render::meshRun(const uint8_t *p, int count) {
	if (count <= 0) {
		return;
	}
	if (piN > piChunkWords) {
		piChunk();
	}
	piPolygon();
	if (meshBatch != piBatch) {
		piPut(meshHdr[0]);
		piPut(meshHdr[1]);
		piPut(meshHdr[2]);
		meshBatch = piBatch;
	}
	piPut(C_MRUN | count << 4);
	piPut((uint32_t)p & 0x7FFFFFFFu);
}

void Render::meshEnd() {
}

void Render::drawPolygonTexture(const Vertex *vertices, int verticesCount, int primitive, const uint8_t *texData, int texW, int texH, int16_t texKey) {
	texKeyNow = texKey;
	if (!texData) {
		const KeptTexture *k = findKept(texKey);
		if (!k) {
			return;
		}
		texData = k->data;
		texW = k->w;
		texH = k->h;
	}
	switch (primitive) {
	case 0:
	case 2: {
			static const float uv[] = { 0, 0, 1, 0, 1, 1, 0, 1 };
			drawTextured(vertices, 4, uv, texData, texW, texH, 255);
		}
		break;
	case 1: {
			static const float uv[] = { .5f, 0, 1, 1, 0, 1 };
			drawTextured(vertices, 3, uv, texData, texW, texH, 255);
		}
		break;
	case 3:
	case 5: {
			static const float uv[] = { 1, 0, 1, 1, 0, 1, 0, 0 };
			drawTextured(vertices, 4, uv, texData, texW, texH, 255);
		}
		break;
	case 4: {
			static const float uv[] = { 1, 1, 0, 1, .5f, 0 };
			drawTextured(vertices, 3, uv, texData, texW, texH, 255);
		}
		break;
	case 6:
	case 8: {
			static const float uv[] = { 1, 1, 0, 1, 0, 0, 1, 0 };
			drawTextured(vertices, 4, uv, texData, texW, texH, 255);
		}
		break;
	case 7: {
			static const float uv[] = { 0, 1, .5f, 0, 1, 1 };
			drawTextured(vertices, 3, uv, texData, texW, texH, 255);
		}
		break;
	case 9:
	case 10: {
			static const float uv[] = { 0, 0, 0, 1, 1, 1, 1, 0 };
			drawTextured(vertices, 4, uv, texData, texW, texH, 255);
		}
		break;
	default:
		warning("Render::drawPolygonTexture() unhandled primitive %d", primitive);
		break;
	}
}

void Render::drawParticle(const Vertex *pos, int color) {
	if (!piRec) {
		spSync();
	}
	Corner c;
	transform(*pos, &c);
	if (c.w < 1.f) {
		return;
	}
	const uint8_t *tab = 0;
	const int t = flatTint(color);
	if (t >= 0) {
		tab = tint(t);
	} else if (color <= 0 || color > 255) {
		return;
	} else if (fogOn) {
		color = shade(clampi((int)(c.fog + .5f), 0, FOGS - 1), LIGHTS - 1)[color];
	}
	const float iw = 1.f / c.w;
	// 4 pixels of a 640 x 480 window: 2 x 2 here
	int x = (int)floorf(vx + (c.x * iw + 1.f) * .5f * vw - .5f);
	if (lowDetail) {
		x >>= 1;
		lowUsed = true;
	}
	const int y = (int)floorf(vy + (1.f - c.y * iw) * .5f * vh - .5f);
	int zv = (int)(iw * kDepthScale);
	zv = zv > 65535 ? 65535 : zv;
	if (piRec) {
		// (in its place among the Pi's polygons)
		if (piLocals == PI_LOCALS) {
			piFinish();
			spSyncEngine();
		} else {
			PiLocal &l = piLocal[piLocals];
			l.x = x;
			l.y = y;
			l.zv = zv;
			l.color = color;
			l.depth = depthTest;
			l.tab = tab;
			piPut(C_LOCAL | piLocals++ << 4);
			return;
		}
	}
	for (int j = y; j < y + 2; ++j) {
		if (j < vy || j >= vy + vh) {
			continue;
		}
		for (int i = x; i < x + (lowDetail ? 1 : 2); ++i) {
			if (i < cx0 || i >= cx1) {
				continue;
			}
			const int o = j * W + i;
			if (depthTest) {
				if (zv <= zbuf[o]) {
					continue;
				}
				zbuf[o] = zv;
			}
			g_frame[o] = tab ? tab[g_frame[o]] : color;
		}
	}
}

void Render::drawSprite(int x, int y, const uint8_t *texData, int texW, int texH, int primitive, int16_t texKey, uint8_t transparentScale) {
	texKeyNow = texKey;
	if (!texData) {
		const KeptTexture *k = findKept(texKey);
		if (!k) {
			return;
		}
		texData = k->data;
	}
	if (transparentScale == 0) {
		return;
	}
	Vertex v[4];
	memset(v, 0, sizeof(v));
	v[0].x = x;        v[0].y = y;
	v[1].x = x + texW; v[1].y = y;
	v[2].x = x + texW; v[2].y = y + texH;
	v[3].x = x;        v[3].y = y + texH;
	switch (primitive) {
	case 0: {
			static const float uv[] = { 0, 0, 1, 0, 1, 1, 0, 1 };
			drawTextured(v, 4, uv, texData, texW, texH, transparentScale);
		}
		break;
	case 9: {
			static const float uv[] = { 0, 0, 0, 1, 1, 1, 1, 0 };
			drawTextured(v, 4, uv, texData, texW, texH, transparentScale);
		}
		break;
	default:
		warning("Render::drawSprite() unhandled primitive %d", primitive);
		break;
	}
}

void Render::drawRectangle(int x, int y, int w, int h, int color) {
	if (color <= 0 || color > 255) {
		return;
	}
	Vertex v[4];
	memset(v, 0, sizeof(v));
	v[0].x = x;     v[0].y = y;
	v[1].x = x + w; v[1].y = y;
	v[2].x = x + w; v[2].y = y + h;
	v[3].x = x;     v[3].y = y + h;
	if (piReady()) {
		piFlat(v, 4, kSolid, color, false);
		return;
	}
	Corner c[4];
	for (int i = 0; i < 4; ++i) {
		transform(v[i], &c[i]);
	}
	Paint p;
	memset(&p, 0, sizeof(p));
	p.kind = kSolid;
	p.color = color;
	drawPolygon(c, 4, p);
}

void Render::copyToOverlay(int x, int y, int w, int h, const uint8_t *data, bool rgb, const uint8_t *pal) {
	if (rgb) {
		return;                 // (the PlayStation's films)
	}
	_overlay.x = x;
	_overlay.y = y;
	_overlay.w = w;
	_overlay.h = h;
	if (!_overlay.tex) {
		_overlay.tex = (Texture *)malloc(kOverlayWidth * kOverlayHeight + 768);
		if (!_overlay.tex) {
			return;
		}
	}
	uint8_t *o = (uint8_t *)_overlay.tex;
	if (w > kOverlayWidth) w = kOverlayWidth;
	if (h > kOverlayHeight) h = kOverlayHeight;
	memcpy(o, data, w * h);
	if (pal) {
		memcpy(o + kOverlayWidth * kOverlayHeight, pal, 768);
	}
	_overlay.rgbTex = false;
}

void Render::setIgnoreDepth(bool ignoreDepth) {
	if (_drawObjectIgnoreDepth != ignoreDepth) {
		depthTest = !ignoreDepth;
		_drawObjectIgnoreDepth = ignoreDepth;
	}
}

void Render::beginObjectDraw(int x, int y, int z, int ry, int shift) {
	if (stackN < 8) {
		stack[stackN++] = model;
	}
	const float div = 1 << shift;
	translate(model, x / div, y / div, z / div);
	rotateY(model, ry * 360 / 1024.f);
	scale(model, 1 / 8.f, 1 / 2.f, 1 / 8.f);
	mvpDirty = true;
}

void Render::endObjectDraw() {
	if (stackN > 0) {
		model = stack[--stackN];
	}
	mvpDirty = true;
}

void Render::setOverlayBlendColor(int r, int g, int b) {
	_overlay.r = r;
	_overlay.g = g;
	_overlay.b = b;
}

void Render::resizeOverlay(int w, int h, bool rgb, int displayWidth, int displayHeight) {
	if (w == 0 || h == 0) {
		free(_overlay.tex);
		_overlay.tex = 0;
		g_overlayPalette = 0;
		g_paletteChanged = true;
	}
	_overlay.w = w;
	_overlay.h = h;
	_overlay.displayWidth  = displayWidth  == 0 ? w : displayWidth;
	_overlay.displayHeight = displayHeight == 0 ? h : displayHeight;
}

void Render::setPaletteScale(bool greyScale, int rgbScale) {
	_paletteGreyScale = greyScale;
	_paletteRgbScale = rgbScale;
}

void Render::setPalette(const uint8_t *pal, int offset, int count) {
	spSync();
	int color = 3 * offset;
	for (int i = 0; i < count; ++i) {
		int r = pal[0];
		int g = pal[1];
		int b = pal[2];
		pal += 3;
		if (_paletteGreyScale) {
			const int grey = (r * 30 + g * 59 + b * 11) / 100;
			r = g = b = grey;
		}
		if (_paletteRgbScale != 256) {
			r = CLIP((r * _paletteRgbScale) >> 8, 0, 255);
			g = CLIP((g * _paletteRgbScale) >> 8, 0, 255);
			b = CLIP((b * _paletteRgbScale) >> 8, 0, 255);
		}
		_clut[color + 0] = r;
		_clut[color + 1] = g;
		_clut[color + 2] = b;
		color += 3;
	}
	if (memcmp(clut, _clut, sizeof(clut)) != 0) {
		memcpy(clut, _clut, sizeof(clut));
		paletteChanged();
	}
}

void Render::clearScreen() {
	spSync();
	memset(g_frame, 0, sizeof(g_frame));
	memset(zbuf, 0, sizeof(zbuf));
	if (_viewport.changed) {
		_viewport.changed = false;
		const int w = W * _viewport.wScale >> 8;
		const int h = H * _viewport.hScale >> 8;
		vw = CLIP(w, 16, (int)W);
		vh = CLIP(h, 16, (int)H);
		vx = (W - vw) / 2;
		vy = (H - vh) / 2;
	}
	lowDetail = (NG_SETTINGS & NG_SET_LOWDETAIL) != 0;
	lowUsed = false;
	cx0 = lowDetail ? vx >> 1 : vx;
	cx1 = lowDetail ? (vx + vw + 1) >> 1 : vx + vw;
}

void Render::setupProjection(int mode) {
	const float aspect = 1.5f * _aspectRatio;
	stackN = 0;
	mvpDirty = true;
	switch (mode) {
	case kProj2D:
		matIdentity(proj);
		ortho(proj, -1. / _aspectRatio, 1. / _aspectRatio, kOverlayHeight, 0, 0, 1);
		matIdentity(model);
		translate(model, -1., 0., 0.);
		scale(model, 2. / kOverlayWidth, 1., 1.);
		fogOn = false;
		break;
	case kProjMenu:
		matIdentity(proj);
		frustum(proj, -.5, .5, -aspect / 2, 0., 1., 512.);
		translate(proj, 0., 0., -20.);
		matIdentity(model);
		lightOn = _lighting;
		scale(model, 1., -.5, 1.);
		translate(model, 0., 14. * _aspectRatio, -72.);
		fogOn = false;
		break;
	case kProjInstall:
		matIdentity(proj);
		frustum(proj, -.5, .5, -aspect / 2, 0., 1., 4096.);
		translate(proj, 0., 0., -64.);
		matIdentity(model);
		lightOn = _lighting;
		translate(model, 0, -1024., -3092.);
		fogOn = false;
		break;
	case kProjGame:
		matIdentity(proj);
		if (_fov != 0.) {
			const float h = -tanf(_fov * .5f) * 7.5f;
			const float w = aspect * h / 2;
			frustum(proj, w, -w, h, 0, 1., 1024);
		} else {
			frustum(proj, -.5, .5, -aspect / 2, 0., 1., 1024);
		}
		translate(proj, 0., 0., -16.);
		matIdentity(model);
		lightOn = _lighting;
		scale(model, 1., -.5, -1.);
		rotateY(model, cameraPitch);
		translate(model, -cameraX, cameraY, -cameraZ);
		fogOn = _fog;
		break;
	}
}

void Render::drawOverlay() {
	spSync();
	if (lowUsed) {
		// each pixel twice: from the right, so nothing is read after it is written
		for (int y = 0; y < (int)H; ++y) {
			uint8_t *p = g_frame + y * W;
			for (int x = W - 2; x >= 0; x -= 2) {
				p[x] = p[x + 1] = p[x >> 1];
			}
		}
		lowUsed = false;
	}
	const bool hasOverlayTexture = (_overlay.tex != 0);
	const bool hasOverlayColor = (_overlay.r != 255 || _overlay.g != 255 || _overlay.b != 255);
	if (hasOverlayTexture) {
		// a film: its picture, in its own colours, the width of the screen
		const uint8_t *o = (const uint8_t *)_overlay.tex;
		const int w = MIN(_overlay.w, kOverlayWidth), h = MIN(_overlay.h, kOverlayHeight);
		const int dh = _overlay.displayHeight ? _overlay.displayHeight : h;
		memset(g_frame, 0, sizeof(g_frame));
		for (int y = 0; y < h; ++y) {
			const int sy = H - 1 - (_overlay.y + y) * H / dh;   // (rows go up the screen, as in GL)
			if (sy < 0 || sy >= H) {
				continue;
			}
			if (w == W) {
				memcpy(g_frame + sy * W, o + y * w, W);
			} else {
				for (int x = 0; x < W; ++x) {
					g_frame[sy * W + x] = o[y * w + x * w / W];
				}
			}
		}
		g_overlayPalette = o + kOverlayWidth * kOverlayHeight;
		g_paletteChanged = true;
	}
	if (hasOverlayColor) {
		tints[7].r = _overlay.r;
		tints[7].g = _overlay.g;
		tints[7].b = _overlay.b;
		tints[7].ready = false;
		const uint8_t *t = tint(7);
		for (int y = vy; y < vy + vh; ++y) {
			uint8_t *p = g_frame + y * W;
			for (int x = vx; x < vx + vw; ++x) {
				p[x] = t[p[x]];
			}
		}
		_overlay.r = _overlay.g = _overlay.b = 255;
	}
	++_framesCount;
}

const uint8_t *Render::captureScreen(int *w, int *h) {
	spSync();
	// RGBA, from the bottom row up (as glReadPixels)
	uint8_t *buf = (uint8_t *)f2b_shot_buffer();
	if (!buf) {
		if (!_screenshotBuf) {
			_screenshotBuf = (uint8_t *)malloc(W * H * 4);
		}
		buf = _screenshotBuf;
	}
	if (!buf) {
		*w = *h = 0;
		return 0;
	}
	{
		uint8_t *d = buf;
		for (int y = H - 1; y >= 0; --y) {
			for (int x = 0; x < W; ++x, d += 4) {
				const int c = g_frame[y * W + x];
				d[0] = clut[c * 3];
				d[1] = clut[c * 3 + 1];
				d[2] = clut[c * 3 + 2];
				d[3] = 255;
			}
		}
		*w = W;
		*h = H;
	}
	return buf;
}

// the colours to show: the game's, or a film's
const uint8_t *renderPalette() {
	return g_overlayPalette ? g_overlayPalette : clut;
}

// the engine's last runs drawn, before the picture is shown (next_main.cpp)
void f2b_render_sync() {
	const uint32_t t = NG_US;
	spSync();
	g_drawUs += NG_US - t;
}

// a new level's data may be where the last one's was (next_main.cpp)
void f2b_render_level() {
	tcFlush();
}
