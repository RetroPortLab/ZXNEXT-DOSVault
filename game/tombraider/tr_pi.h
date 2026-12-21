// NEXTDOSVAULT: Tomb Raider's 3D maths on the Next's Pi Zero (0.59).
//
// As Fade to Black's (game/fadeblack/geo_pi.h, whose ring, pages, results and
// register shadow this uses): the game (openlara/gapi/sw.h, next_pi.h) writes
// each draw call (GAPI::DIP: a mesh's range, the matrix, the lights, the
// texture page) into the Pi's memory through the pager and rings the Pi.  The
// meshes themselves are already there (the level's data, in the paged window):
// the Pi reads their corners and indices from its own copy.  It works out what
// GAPI::DIP, drawPolyN and drawTriangleU do on the Next (the corners through
// the matrix, the light, the back faces, the cut at the near plane, the
// screen) and answers with the triangle unit's register values; a triangle
// the unit can't draw comes back as its three screen corners for the Next's
// own drawTriangleN.  The emulator (sim/ngemu.c) runs the same code.
//
// Commands (32-bit words from GEO_CMD; [3:0] the op):
//   T_CTX    x0 | x1 << 16, y0 | y1 << 16 (the clip, swClipRect); (0.60) the light
//            tables (spLight: step f's at + 2048 f), and two floats: a triangle
//            whose 1/w changes by less than the first x its least, and its light
//            by less than the second (rows), is drawn flat (0: never; below)
//   T_MATS   16 floats: the viewport x projection x view x model matrix,
//            e00 e01 e02 e03 e10 .. e33 (row by row)
//   T_LIGHTS [7:4] n [15:8] ambient; each: intensity, x, y, z, radius (floats
//            but the first: the lights in the mesh's own space, lightsRel)
//   T_DIP    [4] coloured (u = the corner's colour.x, the gradient texture);
//            corners (Next address, paged), how many, indices (Next address,
//            paged), how many, the texture page (Next address, SRAM), and the
//            polygons to draw: those starting at index from .. to - 1
//   C_END    then the sum (as geo_pi.h)
// The first command is T_CTX: that tells the Pi's program it is Tomb Raider's.
// Results: geo_pi.h's (R_BLOCK, R_END), and
//   R_REGS   (0.60) [28:8] which of TR_REG_LIST follow, in its order (a triangle's
//            registers, its GO last: fewer words than R_BLOCKs)
//   R_TRI    [8] 0; the texture page, the clip (as T_CTX's two words); 3 x 6 floats (ScreenN: x, y, 1/w, u/w,
//            v/w, light row): a triangle for the Next's drawTriangleN
// A ring with op 3 and TR_ASK is answered TR_HELLO by a program that can.
//
// GPL-2.0 or later
#ifndef TR_PI_H
#define TR_PI_H
#include <stdint.h>

enum { T_CTX = 9, T_MATS, T_LIGHTS, T_DIP };
#define R_REGS 0x44
#define TR_REG_LIST { 1, 2, 5, 6, 8, 27, 22, 33, 32, 16, 17, 18, 19, 20, 21, 23, 24, 25, 26, 31, 30 }
#define TR_REGS 21
#define TR_ASK   0x5452u
#define TR_HELLO 0x5459u              // (0.60: T_CTX 6 words, R_REGS; 0.59 answered 0x5458)
#define TR_LIGHTS_MAX 8
#define TR_VERTEX 32                    // bytes a corner (core.h's Vertex)
#define TR_NEAR_W   16.0f
#define TR_Z_UNIT   (16.0f * 65000.0f * 256.0f)
#define TR_LIGHT_STEP (13.5f / 31.0f)
#define TR_MAX_DIST  (20.0f * 1024.0f)
#define TR_FOG_START (12.0f * 1024.0f)
#endif

#if defined(GEO_PI_RUN) && defined(GEO_PI_BODY) && !defined(TR_PI_BODY)
#define TR_PI_BODY
// ---- the Pi's side (and the emulator's), after geo_pi.h

#if defined(__arm__)
static inline float tr_sqrtf(float x) { float r; __asm__("vsqrt.f32 %0, %1" : "=t"(r) : "t"(x)); return r; }
#else
#include <math.h>
#define tr_sqrtf sqrtf
#endif

typedef struct { float x, y, w, u, v, l; } TrCorner;
typedef struct { float x, y, iw, uw, vw, l; } TrScreen;
typedef struct { float intensity, x, y, z, radius; } TrLight;

typedef struct TrState {
	int cx0, cy0, cx1, cy1;             // swClipRect: x, y, z, w
	uint32_t lightTab;                  // spLight (the Next's address)
	float flatW, flatL;                 // (0.60) when a triangle is drawn flat
	float m[16];                        // e00 e01 e02 e03 e10 ..
	int nLights, ambient;
	TrLight light[TR_LIGHTS_MAX];
} TrState;

// (0.60) a register's value for the unit, unless it holds it already: kept until the GO
// (register 30), then all of them as one R_REGS
static const int8_t tr_regIdx[36] = { -1, 0, 1, -1, -1, 2, 3, -1, 4, -1, -1, -1, -1, -1, -1, -1,
                                      9, 10, 11, 12, 13, 14, 6, 15, 16, 17, 18, 5, -1, -1, 20, 19, 8, 7, -1, -1 };
static uint32_t tr_rv[TR_REGS], tr_rmask;
static void tr_sp(int n, uint32_t v) {
	GeoOut *o = &geo_o;
	if (n != 30 && (o->known >> n & 1) && o->shadow[n] == v) {
		return;
	}
	o->shadow[n] = v;
	o->known |= 1ull << n;
	const int i = tr_regIdx[n];
	tr_rv[i] = v;
	tr_rmask |= 1u << i;
	if (n == 30) {
		o->blk = 0;
		geo_put(R_REGS | tr_rmask << 8);
		for (int k = 0; k < TR_REGS; k++) {
			if (tr_rmask >> k & 1) geo_put(tr_rv[k]);
		}
		tr_rmask = 0;
		// (the unit steps the rows' values: no longer as sent)
		o->known &= ~(1ull << 16 | 1ull << 18 | 1ull << 20 | 1ull << 23 | 1ull << 25 | 1ull << 31);
	}
}
#define TR_SP(n, v) tr_sp((n), (uint32_t)(v))

static inline int tr_clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline int tr_ceili(float f) { const int i = (int)f; return (float)i < f ? i + 1 : i; }
static inline float tr_clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

static uint32_t tr_rtri, tr_fallLight, tr_fallFit, tr_flat;   // (the emulator's report)

// one triangle to the unit, as sw.h's drawTriangleU: 0 if the Next is to draw it
static int tr_triU(const TrState *st, const TrScreen *a, const TrScreen *b, const TrScreen *c, uint32_t tex) {
	const TrScreen *t;
	if (b->y < a->y) { t = a; a = b; b = t; }
	if (c->y < a->y) { t = a; a = c; c = t; }
	if (c->y < b->y) { t = b; b = c; c = t; }
	const float det = (b->x - a->x) * (c->y - a->y) - (c->x - a->x) * (b->y - a->y);
	if (det == 0.0f || c->y - a->y < 1e-4f) return 1;
	const int y0 = tr_clampi(tr_ceili(a->y - 0.5f), st->cy0, st->cy1);
	const int y1 = tr_clampi(tr_ceili(c->y - 0.5f), st->cy0, st->cy1);
	if (y0 >= y1) return 1;
	if (!(a->l >= 0.0f && b->l >= 0.0f && c->l >= 0.0f && a->l <= 31.0f && b->l <= 31.0f && c->l <= 31.0f)) {
		tr_fallLight++;
		return 0;
	}
	const float idet = 1.0f / det;
#define TR_GRAD(f, dx, dy) \
	const float dx = ((b->f - a->f) * (c->y - a->y) - (c->f - a->f) * (b->y - a->y)) * idet; \
	const float dy = ((c->f - a->f) * (b->x - a->x) - (b->f - a->f) * (c->x - a->x)) * idet;
	TR_GRAD(iw, diwdx, diwdy)
	TR_GRAD(uw, duwdx, duwdy)
	TR_GRAD(vw, dvwdx, dvwdy)
	TR_GRAD(l, dldx, dldy)
#undef TR_GRAD
	const float dxac = (c->x - a->x) / (c->y - a->y);
	const float dxab = (b->y - a->y) > 1e-4f ? (b->x - a->x) / (b->y - a->y) : 0.0f;
	const float dxbc = (c->y - b->y) > 1e-4f ? (c->x - b->x) / (c->y - b->y) : 0.0f;
	if (!(geo_absf(dxac) < 30000.0f && geo_absf(dxab) < 30000.0f && geo_absf(dxbc) < 30000.0f)) { tr_fallFit++; return 0; }
	const float zs = TR_Z_UNIT, k = TR_Z_UNIT * (1.0f / 256.0f), lim = 268435456.0f;
	const float zX = diwdx * zs;
	if (!(geo_absf(zX) < 65536.0f)) { tr_fallFit++; return 0; }
	const float su = geo_maxf(geo_absf(a->uw), geo_maxf(geo_absf(b->uw), geo_absf(c->uw))) * k;
	const float sv = geo_maxf(geo_absf(a->vw), geo_maxf(geo_absf(b->vw), geo_absf(c->vw))) * k;
	if (!(su < lim && sv < lim && geo_absf(duwdx * k) * 640.0f < lim && geo_absf(dvwdx * k) * 640.0f < lim
	      && geo_absf(duwdy * k) * 480.0f < lim && geo_absf(dvwdy * k) * 480.0f < lim)) { tr_fallFit++; return 0; }
	const float iwMin = geo_minf(a->iw, geo_minf(b->iw, c->iw));
	const float iwMax = geo_maxf(a->iw, geo_maxf(b->iw, c->iw));
	const float lMin = geo_minf(a->l, geo_minf(b->l, c->l)), lMax = geo_maxf(a->l, geo_maxf(b->l, c->l));
	if (st->flatW > 0.0f && iwMax - iwMin < st->flatW * iwMin && lMax - lMin < st->flatL) {
		// (0.60) flat: u and v stepped straight across (no dividing: the unit's rows cost
		// ~14 clocks, not ~200), its light the middle's; for a triangle whose depth and
		// light change little, the same picture
		const float ua = a->uw / a->iw, ub = b->uw / b->iw, uc = c->uw / c->iw;
		const float va = a->vw / a->iw, vb = b->vw / b->iw, vc = c->vw / c->iw;
		const float dudx = ((ub - ua) * (c->y - a->y) - (uc - ua) * (b->y - a->y)) * idet;
		const float dudy = ((uc - ua) * (b->x - a->x) - (ub - ua) * (c->x - a->x)) * idet;
		const float dvdx = ((vb - va) * (c->y - a->y) - (vc - va) * (b->y - a->y)) * idet;
		const float dvdy = ((vc - va) * (b->x - a->x) - (vb - va) * (c->x - a->x)) * idet;
		if (geo_absf(dudx) < 16384.0f && geo_absf(dudy) < 16384.0f && geo_absf(dvdx) < 16384.0f && geo_absf(dvdy) < 16384.0f) {
			const float lc = (a->l + b->l + c->l) * (1.0f / 3.0f);
			const int f = tr_clampi((int)(lc * TR_LIGHT_STEP + 1.25f), 1, 15);
			const int cx0 = st->cx0, cx1 = st->cx1;
			TR_SP(1, tex);
			TR_SP(2, 256);
			TR_SP(5, (int32_t)(dudx * 65536.0f));
			TR_SP(6, (int32_t)(dvdx * 65536.0f));
			TR_SP(8, st->lightTab + (uint32_t)f * 2048);
			TR_SP(27, (uint32_t)cx0 | (uint32_t)cx1 << 16);
			TR_SP(22, (int32_t)zX);
			const uint32_t go = 0x80000000u | 0x40000000u;
			const int ymid = tr_clampi(tr_ceili(b->y - 0.5f), y0, y1);
			const int longLeft = det > 0.0f;
			const float fx = cx0 + 0.5f;
			for (int part = 0; part < 2; part++) {
				const int ys = part ? (ymid > y0 ? ymid : y0) : y0, ye = part ? y1 : ymid;
				if (ye <= ys) continue;
				const float yc = ys + 0.5f;
				if (part && ymid > y0) {
					TR_SP(longLeft ? 18 : 16, (int32_t)((b->x + (yc - b->y) * dxbc - 0.5f) * 65536.0f));
					TR_SP(longLeft ? 19 : 17, (int32_t)(dxbc * 65536.0f));
					TR_SP(30, go | (uint32_t)(ye - ys) << 16 | (uint32_t)ys);
					continue;
				}
				const float xa = a->x + (yc - a->y) * dxac;
				const float xs = part ? b->x + (yc - b->y) * dxbc : a->x + (yc - a->y) * dxab;
				const float dxs = part ? dxbc : dxab;
				TR_SP(16, (int32_t)(((longLeft ? xa : xs) - 0.5f) * 65536.0f));
				TR_SP(17, (int32_t)((longLeft ? dxac : dxs) * 65536.0f));
				TR_SP(18, (int32_t)(((longLeft ? xs : xa) - 0.5f) * 65536.0f));
				TR_SP(19, (int32_t)((longLeft ? dxs : dxac) * 65536.0f));
				const float ox = fx - a->x, oy = yc - a->y;
				TR_SP(20, (int32_t)((a->iw + ox * diwdx + oy * diwdy) * zs));
				TR_SP(21, (int32_t)(diwdy * zs));
				TR_SP(23, (int32_t)((ua + ox * dudx + oy * dudy) * 65536.0f));
				TR_SP(24, (int32_t)(dudy * 65536.0f));
				TR_SP(25, (int32_t)((va + ox * dvdx + oy * dvdy) * 65536.0f));
				TR_SP(26, (int32_t)(dvdy * 65536.0f));
				TR_SP(30, go | (uint32_t)(ye - ys) << 16 | (uint32_t)ys);
			}
			geo_o.tris++;
			tr_flat++;
			return 1;
		}
	}
	const float adw = geo_absf(diwdx);
	int ln = adw * (64 * 64) < iwMin ? 2 : adw * (32 * 64) < iwMin ? 1 : 0;
	const int32_t fStep = (int32_t)(dldx * TR_LIGHT_STEP * 4096.0f);
	const int32_t af = fStep < 0 ? -fStep : fStep;
	while (ln > 0 && af * (16 << ln) >= 4096) ln--;
	const int cx0 = st->cx0, cx1 = st->cx1;
	TR_SP(1, tex);
	TR_SP(2, 256);
	TR_SP(5, (int32_t)(duwdx * k));
	TR_SP(6, (int32_t)(dvwdx * k));
	TR_SP(27, (uint32_t)cx0 | (uint32_t)cx1 << 16);
	TR_SP(22, (int32_t)zX);
	TR_SP(33, fStep);
	TR_SP(32, (int32_t)(dldy * TR_LIGHT_STEP * 4096.0f));
	const uint32_t go = 0x80000000u | 0x40000000u | 0x10000000u | 0x20000000u | (uint32_t)ln << 25;
	const int ymid = tr_clampi(tr_ceili(b->y - 0.5f), y0, y1);
	const int longLeft = det > 0.0f;
	const float fx = cx0 + 0.5f;
	for (int part = 0; part < 2; part++) {
		const int ys = part ? (ymid > y0 ? ymid : y0) : y0, ye = part ? y1 : ymid;
		if (ye <= ys) continue;
		const float yc = ys + 0.5f;
		if (part && ymid > y0) {
			TR_SP(longLeft ? 18 : 16, (int32_t)((b->x + (yc - b->y) * dxbc - 0.5f) * 65536.0f));
			TR_SP(longLeft ? 19 : 17, (int32_t)(dxbc * 65536.0f));
			TR_SP(30, go | (uint32_t)(ye - ys) << 16 | (uint32_t)ys);
			continue;
		}
		const float xa = a->x + (yc - a->y) * dxac;
		const float xs = part ? b->x + (yc - b->y) * dxbc : a->x + (yc - a->y) * dxab;
		const float dxs = part ? dxbc : dxab;
		TR_SP(16, (int32_t)(((longLeft ? xa : xs) - 0.5f) * 65536.0f));
		TR_SP(17, (int32_t)((longLeft ? dxac : dxs) * 65536.0f));
		TR_SP(18, (int32_t)(((longLeft ? xs : xa) - 0.5f) * 65536.0f));
		TR_SP(19, (int32_t)((longLeft ? dxs : dxac) * 65536.0f));
		const float ox = fx - a->x, oy = yc - a->y;
		TR_SP(20, (int32_t)((a->iw + ox * diwdx + oy * diwdy) * zs));
		TR_SP(21, (int32_t)(diwdy * zs));
		TR_SP(23, (int32_t)((a->uw + ox * duwdx + oy * duwdy) * k));
		TR_SP(24, (int32_t)(duwdy * k));
		TR_SP(25, (int32_t)((a->vw + ox * dvwdx + oy * dvwdy) * k));
		TR_SP(26, (int32_t)(dvwdy * k));
		TR_SP(31, (int32_t)(((a->l + ox * dldx + oy * dldy) * TR_LIGHT_STEP + 1.25f) * 4096.0f));
		TR_SP(30, go | (uint32_t)(ye - ys) << 16 | (uint32_t)ys);
	}
	geo_o.tris++;
	return 1;
}

// a triangle back to the Next
static void tr_fall(const TrState *st, const TrScreen *a, const TrScreen *b, const TrScreen *c, uint32_t tex) {
	tr_rtri++;
	geo_o.blk = 0;
	geo_put(R_TRI);
	geo_put(tex);
	geo_put((uint32_t)(uint16_t)st->cx0 | (uint32_t)(uint16_t)st->cx1 << 16);
	geo_put((uint32_t)(uint16_t)st->cy0 | (uint32_t)(uint16_t)st->cy1 << 16);
	const TrScreen *s[3] = { a, b, c };
	for (int i = 0; i < 3; ++i) {
		const float *f = &s[i]->x;
		for (int k = 0; k < 6; ++k) {
			union { float f; uint32_t u; } q;
			q.f = f[k];
			geo_put(q.u);
		}
	}
	geo_forget();                       // (the Next's drawing changes the unit's registers)
}

// a polygon (3 or 4 corners), as sw.h's drawPolyN
static void tr_poly(const TrState *st, const TrCorner *in, int n, uint32_t tex) {
	TrCorner buf[8];
	const TrCorner *src = in;
	int count = n, cut = 0;
	for (int i = 0; i < n; i++) {
		if (in[i].w < TR_NEAR_W) { cut = 1; break; }
	}
	if (cut) {
		int m = 0;
		for (int i = 0; i < n; i++) {
			const TrCorner *s = &in[i], *e = &in[(i + 1) % n];
			const int sIn = s->w >= TR_NEAR_W, eIn = e->w >= TR_NEAR_W;
			if (sIn) buf[m++] = *s;
			if (sIn != eIn) {
				const float t = (TR_NEAR_W - s->w) / (e->w - s->w);
				TrCorner *o = &buf[m++];
				o->x = s->x + (e->x - s->x) * t;
				o->y = s->y + (e->y - s->y) * t;
				o->w = TR_NEAR_W;
				o->u = s->u + (e->u - s->u) * t;
				o->v = s->v + (e->v - s->v) * t;
				o->l = s->l + (e->l - s->l) * t;
			}
		}
		if (m < 3) return;
		src = buf;
		count = m;
	}
	TrScreen sc[8];
	for (int i = 0; i < count; i++) {
		const TrCorner *c = &src[i];
		const float iw = 1.0f / c->w;
		sc[i].x = tr_clampf(c->x * iw, -16384.0f, 16384.0f);
		sc[i].y = tr_clampf(c->y * iw, -16384.0f, 16384.0f);
		sc[i].iw = iw;
		sc[i].uw = c->u * iw;
		sc[i].vw = c->v * iw;
		sc[i].l = c->l;
	}
	float area = 0.0f;
	for (int i = 0; i < count; i++) {
		const TrScreen *p = &sc[i], *q = &sc[(i + 1) % count];
		area += p->x * q->y - q->x * p->y;
	}
	if (area <= 0.0f) return;
	{
		int left = 0, right = 0, top = 0, bottom = 0;
		for (int i = 0; i < count; i++) {
			left   += sc[i].x < st->cx0;
			right  += sc[i].x > st->cx1;
			top    += sc[i].y < st->cy0;
			bottom += sc[i].y > st->cy1;
		}
		if (left == count || right == count || top == count || bottom == count) return;
	}
	for (int i = 1; i + 1 < count; i++) {
		if (!tr_triU(st, &sc[0], &sc[i], &sc[i + 1], tex)) {
			tr_fall(st, &sc[0], &sc[i], &sc[i + 1], tex);
		}
	}
}

// a corner's light, as sw.h's lightOfN (q: the corner)
static float tr_light(const TrState *st, const uint8_t *q, float base, float depth) {
	float lighting = 0.0f;
	if (st->nLights) {
		const int16_t *cv = (const int16_t *)q, *nv = (const int16_t *)(q + 8);
		const float cx = cv[0], cy = cv[1], cz = cv[2];
		float nx = nv[0], ny = nv[1], nz = nv[2];
		const float len = tr_sqrtf(nx * nx + ny * ny + nz * nz);
		nx /= len; ny /= len; nz /= len;            // (as vec3::normal)
		for (int i = 0; i < st->nLights; i++) {
			const TrLight *L = &st->light[i];
			const float dx = (L->x - cx) * L->radius, dy = (L->y - cy) * L->radius, dz = (L->z - cz) * L->radius;
			const float att = dx * dx + dy * dy + dz * dz;
			const float s = tr_sqrtf(att);
			const float lum = nx * (dx / s) + ny * (dy / s) + nz * (dz / s);
			lighting += (geo_maxf(0.0f, lum) * geo_maxf(0.0f, 1.0f - att)) * L->intensity;
		}
	}
	lighting += base;
	depth -= TR_FOG_START;
	if (depth > 0.0f) {
		lighting *= tr_clampf(1.0f - depth / (TR_MAX_DIST - TR_FOG_START), 0.0f, 1.0f);
	}
	return (255.0f - geo_minf(255.0f, lighting)) * (1.0f / 8.0f);
}

// a draw call, as sw.h's DIP (vb: its corners, vN of them; ib: its indices)
static void tr_dip(const TrState *st, const uint8_t *vb, uint32_t vN, const uint16_t *ib, uint32_t iN,
                   uint32_t from, uint32_t to, uint32_t tex, int colored) {
	static struct TrVC { int32_t key; float x, y, w, l; int lit; } vc[512];
	static int32_t gen;
	gen += 0x10000;
	if (gen == 0) {
		memset(vc, 0, sizeof(vc));
		gen = 0x10000;
	}
	const float *m = st->m;
	TrCorner c[4];
	struct TrVC *e[4];
	const uint8_t *vq[4];
	uint32_t i = 0;
	if (to > iN) to = iN;
	while (i < to) {
		if (ib[i] >= vN) return;
		const int isTriangle = ((const int16_t *)(vb + ib[i] * TR_VERTEX))[7] == 1;   // (normal.w)
		const int n = isTriangle ? 3 : 4;
		const uint32_t step = isTriangle ? 3 : 6;
		if (i + step > iN) return;
		if (i < from) { i += step; continue; }
		GEO_SERVICE();
		geo_polys++;
		int skip = 0, nearc = 0;
		for (int k = 0; k < n; k++) {
			const uint32_t idx = ib[i + (k == 3 ? 5 : k)];
			if (idx >= vN) return;
			struct TrVC *v = &vc[idx & 511];
			const uint8_t *q = vb + idx * TR_VERTEX;
			const int16_t *s = (const int16_t *)q;
			if (v->key != (int32_t)(gen | idx)) {
				const float x = s[0], y = s[1], z = s[2];
				v->key = gen | idx;
				v->w = m[12] * x + m[13] * y + m[14] * z + m[15];
				v->x = m[0] * x + m[1] * y + m[2] * z + m[3];
				v->y = m[4] * x + m[5] * y + m[6] * z + m[7];
				v->lit = 0;
			}
			if (v->w > TR_MAX_DIST) { skip = 1; break; }
			e[k] = v;
			vq[k] = q;
			TrCorner *o = &c[k];
			o->x = v->x;
			o->y = v->y;
			o->w = v->w;
			nearc |= v->w < TR_NEAR_W;
			if (colored) {
				o->u = q[24];                       // (color.x)
				o->v = 0.0f;
			} else {
				o->u = s[8];                        // (texCoord.x, .y)
				o->v = s[9];
			}
		}
		if (!skip && !nearc) {
			float area = 0.0f, px = c[n - 1].x / c[n - 1].w, py = c[n - 1].y / c[n - 1].w;
			for (int k = 0; k < n; k++) {
				const float qx = c[k].x / c[k].w, qy = c[k].y / c[k].w;
				area += px * qy - qx * py;
				px = qx;
				py = qy;
			}
			if (area <= 0.0f) {
				i += step;
				continue;
			}
		}
		if (!skip) {
			for (int k = 0; k < n; k++) {
				struct TrVC *v = e[k];
				if (!v->lit) {
					v->l = tr_light(st, vq[k], (float)((vq[k][28] * st->ambient) >> 8), v->w);   // (light.x)
					v->lit = 1;
				}
				c[k].l = v->l;
			}
			tr_poly(st, c, n, tex);
		}
		i += step;
	}
}

// Tomb Raider's batch (its first command T_CTX): as geo_pi_run
static uint32_t tr_pi_run(uint8_t *store, uint32_t mask, uint32_t cmdWords, uint32_t buf) {
	const uint32_t *cmd = (const uint32_t *)(store + ((GEO_CMD + buf * GEO_CMD_BUF) & mask));
	uint32_t *res = (uint32_t *)(store + ((buf ? GEO_RES1 : GEO_RES) & mask));
	static TrState st;
	geo_o.w = res + 2;
	geo_o.end = res + (buf ? GEO_RES_BYTES / 2 : GEO_RES_BYTES) / 4 - 8;
	geo_o.full = 0;
	geo_o.tris = geo_o.pixels = 0;
	geo_forget();
	tr_rmask = 0;
	tr_rtri = tr_fallLight = tr_fallFit = tr_flat = 0;
	geo_polys = 0;
	memset(&st, 0, sizeof(st));
	{
		const uint32_t bad = geo_pi_check(store, mask, cmdWords, buf);
		if (bad) return bad;
	}
#define TR_AT(a) (store + (((a) - 0x01000000u) & mask))
	uint32_t i = 0;
	while (i < cmdWords && !geo_o.full) {
		GEO_SERVICE();
		const uint32_t h = cmd[i];
		const uint32_t op = h & 15;
		if (op == C_END) {
			break;
		} else if (op == T_CTX) {
			st.cx0 = (int16_t)(cmd[i + 1] & 0xFFFF);
			st.cx1 = (int16_t)(cmd[i + 1] >> 16);
			st.cy0 = (int16_t)(cmd[i + 2] & 0xFFFF);
			st.cy1 = (int16_t)(cmd[i + 2] >> 16);
			st.lightTab = cmd[i + 3];
			{
				union { uint32_t u; float f; } q;
				q.u = cmd[i + 4]; st.flatW = q.f;
				q.u = cmd[i + 5]; st.flatL = q.f;
			}
			i += 6;
		} else if (op == T_MATS) {
			for (int k = 0; k < 16; ++k) {
				union { uint32_t u; float f; } q;
				q.u = cmd[i + 1 + k];
				st.m[k] = q.f;
			}
			i += 17;
		} else if (op == T_LIGHTS) {
			const int n = h >> 4 & 15;
			st.nLights = n > TR_LIGHTS_MAX ? TR_LIGHTS_MAX : n;
			st.ambient = h >> 8 & 255;
			for (int k = 0; k < n; ++k) {
				union { uint32_t u; float f; } q[5];
				for (int j = 0; j < 5; ++j) q[j].u = cmd[i + 1 + k * 5 + j];
				if (k < TR_LIGHTS_MAX) {
					st.light[k].intensity = (float)q[0].u;
					st.light[k].x = q[1].f;
					st.light[k].y = q[2].f;
					st.light[k].z = q[3].f;
					st.light[k].radius = q[4].f;
				}
			}
			i += 1 + n * 5;
		} else if (op == T_DIP) {
			const uint32_t va = cmd[i + 1], vN = cmd[i + 2], ia = cmd[i + 3], iN = cmd[i + 4];
			const uint32_t tex = cmd[i + 5], from = cmd[i + 6], to = cmd[i + 7];
			const uint32_t lo = 0x01000000u, hi = 0x01000000u + GEO_CMD;
			i += 8;
			if (va < lo || va + vN * TR_VERTEX > hi || ia < lo || ia + iN * 2 > hi || (ia & 1) || (va & 1) || tex >= 0x400000u) {
				continue;               // (not as the Next would send it)
			}
			tr_dip(&st, TR_AT(va), vN, (const uint16_t *)TR_AT(ia), iN, from, to, tex, h >> 4 & 1);
		} else {
			return GEO_ANSWER_BAD | 0x2000 | (i >> 3 & 0xFFF);
		}
	}
#undef TR_AT
	if (geo_o.full) {
		return GEO_ANSWER_BAD | 0x3000;
	}
	geo_o.blk = 0;
	geo_put(R_END);
	geo_put(geo_o.tris);
	geo_put(geo_o.pixels);
	{
		uint32_t sum = 0;
		for (uint32_t *p = res + 2; p < geo_o.w; ++p) {
			sum += *p;
		}
		res[0] = (uint32_t)(geo_o.w - (res + 2));
		res[1] = sum;
	}
	return (uint32_t)(((uint8_t *)geo_o.w - (uint8_t *)res + 4095) >> 12);
}

// a batch, whichever game's
static uint32_t pi_run(uint8_t *store, uint32_t mask, uint32_t cmdWords, uint32_t buf) {
	const uint32_t *cmd = (const uint32_t *)(store + ((GEO_CMD + buf * GEO_CMD_BUF) & mask));
	if (cmdWords >= 1 && (cmd[0] & 15) == T_CTX) {
		return tr_pi_run(store, mask, cmdWords, buf);
	}
	return geo_pi_run(store, mask, cmdWords, buf);
}
#endif
