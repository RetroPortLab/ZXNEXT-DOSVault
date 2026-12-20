// NEXTDOSVAULT: Fade to Black's 3D maths that both the Next and the Pi work
// out (0.53): a polygon cut at the near plane, put on the screen, its back
// skipped, made a fan of triangles; and a triangle made ready for the core's
// triangle unit (next/span_engine.v, registers 16-35).  The same code on both,
// so the pictures are the same whichever draws them.
//
// The file that includes this defines GEO_SP(n, v): a value to the drawing
// unit's register n (the Next: the register itself; the Pi: its list), and,
// before geo_polygon, GEO_TRIANGLE(a, b, c, p): what becomes of one triangle.
//
// GPL-2.0 (as f2bgl)
#ifndef GEO_H
#define GEO_H
#include <stdint.h>

enum { FOGS = 16, LIGHTS = 8 };
#define GEO_DEPTH_SCALE (8.f * 65535.f)

// a corner, after the matrices: clip space, then the screen
typedef struct Corner {
	float x, y, z, w;               // clip space
	float u, v;                     // the texture's, 0..1
	float light;                    // 0 .. LIGHTS-1
	float fog;                      // 0 .. FOGS-1
} Corner;

typedef struct ScreenCorner {
	float x, y, iw;                 // screen; 1/w
	float uw, vw;                   // u/w, v/w (in texels)
	float light, fog;
} ScreenCorner;

enum Kind { kSolid, kLit, kTint, kTexture };

// what the unit draws a triangle with
typedef struct GeoPaint {
	int kind;
	uint32_t tex;                   // kSolid: the colour's byte (ident + colour); kLit: its light x fog
	                                // table (LIGHTS a row); kTexture: the texture in the SRAM
	int tw, th;                     // kTexture
	int fog;                        // kTexture: fogged
} GeoPaint;

// the view and what the unit is set to
typedef struct GeoView {
	int vx, vy, vw, vh;             // the viewport
	int cx0, cx1;                   // the columns drawn (half as many with low detail)
	int lowDetail;
	int depthTest;
	int backCull;                   // shaded polygons facing away are skipped
	uint32_t fogb;                  // the fog colour table of step 0 (step f: + 2048 f)
} GeoView;

static inline int geo_ceili(float f) {
#if defined(NEXT) && defined(__riscv)
	int r;
	__asm__("fcvt.w.s %0, %1, rup" : "=r"(r) : "f"(f));
	return r;
#else
	int i = (int)f;
	return (f > (float)i) ? i + 1 : i;
#endif
}

static inline int geo_clampi(int v, int lo, int hi) {
	return v < lo ? lo : v > hi ? hi : v;
}
static inline float geo_minf(float a, float b) { return a < b ? a : b; }
static inline float geo_maxf(float a, float b) { return a > b ? a : b; }
static inline float geo_absf(float a) { return a < 0 ? -a : a; }

// A value with no pixel able to leave its range takes the triangle's own step
// on every row, with no checks there: when its corners are inside the range
// (the pixels' centres are inside the triangle, so their values are between
// the corners') and its step is small, so the rounding over a row (under one
// unit a pixel) stays inside the room left at either end.
static inline int geo_linFast(float v0, float v1, float v2, float dvdx, float scale, int lo, int hi, int *d) {
	const float a = geo_minf(v0, geo_minf(v1, v2)) * scale, b = geo_maxf(v0, geo_maxf(v1, v2)) * scale, ds = dvdx * scale;
	if (a >= (float)lo && b <= (float)hi && ds > -65536.f && ds < 65536.f) {
		*d = (int)ds;
		return 1;
	}
	return 0;
}

// (0.54) A triangle whose depth doesn't fit the unit as it is (geo_linFast
// failed), made to fit where that changes little; 0 if it can't.  a, b, c are
// sorted by y.  Without the depth test the depth only divides out u and v (the
// textured): any scale does, with S and T scaled the same (*kScale).  With it:
// the plain and shaded corners nearer than the depth can hold (under 8 from
// the eye) are held at the nearest, as the CPU's runs are; and a sliver (its
// step too steep for a whole row) takes its depth down its length alone, or
// one depth (its nearest) when small both ways.
static int geo_zFix(const GeoView *gv, const ScreenCorner *a, const ScreenCorner *b, const ScreenCorner *c,
                    int kind, float zs, float idet, float *zA, float *zX, float *zY, int *zStep, float *kScale) {
	const float lo = 1024.f, hi = (float)((65535 << 8) - 2048);
	float za = a->iw * zs, zb = b->iw * zs, zc = c->iw * zs;
	float mn = geo_minf(za, geo_minf(zb, zc)), mx = geo_maxf(za, geo_maxf(zb, zc));
	float gx = *zX, gy = *zY;
	if (!gv->depthTest) {
		if (kind != kTexture) {
			*zA = *zX = *zY = 0.f;          // (not used)
			*zStep = 0;
			return 1;
		}
		if (!(mn > 0.f)) {
			return 0;
		}
		const float f = hi * .5f / mx;
		if (mn * f < lo * 4.f || !(geo_absf(gx * f) < 65536.f)) {
			return 0;
		}
		*kScale = f;
		*zA = za * f;
		*zX = gx * f;
		*zY = gy * f;
		*zStep = (int)*zX;
		return 1;
	}
	if (!(mn >= lo)) {
		return 0;
	}
	if (mx > hi) {
		if (kind == kTexture) {
			return 0;               // (the depth divides u and v too: kept as it is)
		}
		za = geo_minf(za, hi);
		zb = geo_minf(zb, hi);
		zc = geo_minf(zc, hi);
		mx = hi;
		gx = ((zb - za) * (c->y - a->y) - (zc - za) * (b->y - a->y)) * idet;
		gy = ((zc - za) * (b->x - a->x) - (zb - za) * (c->x - a->x)) * idet;
		if (gx > -65536.f && gx < 65536.f) {
			*zA = za;
			*zX = gx;
			*zY = gy;
			*zStep = (int)gx;
			return 1;
		}
	}
	const float xext = geo_maxf(a->x, geo_maxf(b->x, c->x)) - geo_minf(a->x, geo_minf(b->x, c->x));
	const float yext = c->y - a->y;
	if (xext <= 3.f && yext > 3.f) {
		// (down the long edge, a to c: each row's depth between theirs)
		gx = 0.f;
		gy = (zc - za) / yext;
	} else if (yext <= 3.f && xext > 3.f && kind != kTexture) {
		// (across: along the corners furthest apart in x)
		const ScreenCorner *l = a, *r = a;
		float zl = za, zr = za;
		if (b->x < l->x) { l = b; zl = zb; }
		if (c->x < l->x) { l = c; zl = zc; }
		if (b->x > r->x) { r = b; zr = zb; }
		if (c->x > r->x) { r = c; zr = zc; }
		gx = (zr - zl) / (r->x - l->x);
		gy = 0.f;
		za = zl + (a->x - l->x) * gx;           // (on that line, at a's x)
	} else if (xext <= 3.f && yext <= 3.f) {
		gx = gy = 0.f;
		za = mx;
	} else {
		return 0;
	}
	*zA = za;
	*zX = gx;
	*zY = gy;
	*zStep = (int)gx;
	return 1;
}

// One triangle to the triangle unit, if its values fit: 1 + the parts sent
// (GO written) if it went (pixels: about how many it covers), 0 if the caller
// is to draw it another way.  The unit steps the long edge and the values down
// the rows, so the lower part only needs its short edge.
static int geo_triangle_unit(const GeoView *gv, const ScreenCorner *a, const ScreenCorner *b, const ScreenCorner *c,
                             const GeoPaint *p, int *pixels) {
	*pixels = 0;
	// sorted by y
	if (b->y < a->y) { const ScreenCorner *t = a; a = b; b = t; }
	if (c->y < a->y) { const ScreenCorner *t = a; a = c; c = t; }
	if (c->y < b->y) { const ScreenCorner *t = b; b = c; c = t; }
	const float det = (b->x - a->x) * (c->y - a->y) - (c->x - a->x) * (b->y - a->y);
	if (det == 0.f || c->y - a->y < 1e-4f) {
		return 1;               // (nothing to draw)
	}
	const float idet = 1.f / det;
#define GEO_GRAD(f, dx, dy) \
	const float dx = ((b->f - a->f) * (c->y - a->y) - (c->f - a->f) * (b->y - a->y)) * idet; \
	const float dy = ((c->f - a->f) * (b->x - a->x) - (b->f - a->f) * (c->x - a->x)) * idet;
	GEO_GRAD(iw, diwdx, diwdy)
	float duwdx = 0, duwdy = 0, dvwdx = 0, dvwdy = 0, dldx = 0, dldy = 0, dfdx = 0, dfdy = 0;
	if (p->kind == kTexture) {
		GEO_GRAD(uw, tux, tuy)
		GEO_GRAD(vw, tvx, tvy)
		duwdx = tux; duwdy = tuy; dvwdx = tvx; dvwdy = tvy;
	}
	if (p->kind == kLit) {
		GEO_GRAD(light, lx, ly)
		dldx = lx; dldy = ly;
	}
	if (p->kind == kLit || p->kind == kTexture) {
		GEO_GRAD(fog, fx, fy)
		dfdx = fx; dfdy = fy;
	}
#undef GEO_GRAD
	int y0 = geo_ceili(a->y - .5f), y1 = geo_ceili(c->y - .5f);
	y0 = geo_clampi(y0, gv->vy, gv->vy + gv->vh);
	y1 = geo_clampi(y1, gv->vy, gv->vy + gv->vh);
	if (y0 >= y1) {
		return 1;
	}
	const float dxac = (c->x - a->x) / (c->y - a->y);
	const float dxab = (b->y - a->y) > 1e-4f ? (b->x - a->x) / (b->y - a->y) : 0.f;
	const float dxbc = (c->y - b->y) > 1e-4f ? (c->x - b->x) / (c->y - b->y) : 0.f;
	if (!(dxac > -30000.f && dxac < 30000.f && dxab > -30000.f && dxab < 30000.f && dxbc > -30000.f && dxbc < 30000.f)) {
		return 0;
	}
	const int longLeft = det > 0;   // the long edge (a to c) is on the left (b on the right)
	// depth (24.8; at least 4 above 0, as it has no bias), light and fog (20.12)
	const float zs = GEO_DEPTH_SCALE * 256.f;
	int zStep = 0, lStep = 0, fStep = 0;
	// the depth: at a, its steps a pixel and a row; S and T scaled as it is (textured)
	float zA = a->iw * zs, zX = diwdx * zs, zY = diwdy * zs, kScale = 1.f;
	int zFast = geo_linFast(a->iw, b->iw, c->iw, diwdx, zs, 1024, (65535 << 8) - 2048, &zStep);
	if (!zFast) {
		zFast = geo_zFix(gv, a, b, c, p->kind, zs, idet, &zA, &zX, &zY, &zStep, &kScale);
	}
	const int lFast = p->kind == kLit && geo_linFast(a->light, b->light, c->light, dldx, 4096.f, 0, (LIGHTS << 12) - 2048, &lStep);
	const int fFast = (p->kind == kLit || p->kind == kTexture) && geo_linFast(a->fog, b->fog, c->fog, dfdx, 4096.f, 0, (FOGS << 12) - 2048, &fStep);
	const int ymid = geo_clampi(geo_ceili(b->y - .5f), y0, y1);
	const int cx0 = gv->cx0, cx1 = gv->cx1;
	const float fx = cx0 + .5f;
	const float area = (det < 0 ? -det : det) * .5f;
	int parts = 0;
	if (!zFast) {
		return 0;
	}
	if (p->kind == kSolid || p->kind == kLit) {
		if (p->kind == kLit && !(lFast && fFast)) {
			return 0;
		}
		GEO_SP(1, p->tex);
		GEO_SP(2, p->kind == kLit ? LIGHTS : 0);
		GEO_SP(8, 0);
		if (p->kind == kLit) {
			GEO_SP(5, (uint32_t)lStep << 4);
			GEO_SP(6, (uint32_t)fStep << 4);
		} else {
			GEO_SP(5, 0);
			GEO_SP(6, 0);
		}
		GEO_SP(27, cx0 | cx1 << 16);
		GEO_SP(22, zStep);
		const uint32_t go = gv->depthTest ? 0x80000000u : 0;
		for (int part = 0; part < 2; ++part) {
			const int ys = part ? (ymid > y0 ? ymid : y0) : y0, ye = part ? y1 : ymid;
			if (ye <= ys) {
				continue;
			}
			const float yc = ys + .5f;
			if (part && ymid > y0) {
				// (the unit has stepped the long edge and the values down to here: only the short edge is new)
				GEO_SP(longLeft ? 18 : 16, (int)((b->x + (yc - b->y) * dxbc - .5f) * 65536.f));
				GEO_SP(longLeft ? 19 : 17, (int)(dxbc * 65536.f));
				GEO_SP(30, go | (uint32_t)(ye - ys) << 16 | ys);
				++parts;
				continue;
			}
			const float xa = a->x + (yc - a->y) * dxac;
			const float xs = part ? b->x + (yc - b->y) * dxbc : a->x + (yc - a->y) * dxab;
			const float dxs = part ? dxbc : dxab;
			GEO_SP(16, (int)(((longLeft ? xa : xs) - .5f) * 65536.f));
			GEO_SP(17, (int)((longLeft ? dxac : dxs) * 65536.f));
			GEO_SP(18, (int)(((longLeft ? xs : xa) - .5f) * 65536.f));
			GEO_SP(19, (int)((longLeft ? dxs : dxac) * 65536.f));
			const float ox = fx - a->x, oy = yc - a->y;
			GEO_SP(20, (int)(zA + ox * zX + oy * zY));
			GEO_SP(21, (int)zY);
			if (p->kind == kLit) {
				GEO_SP(23, (int)((a->light + ox * dldx + oy * dldy) * 65536.f) + (512 << 4));
				GEO_SP(24, (int)(dldy * 65536.f));
				GEO_SP(25, (int)((a->fog + ox * dfdx + oy * dfdy) * 65536.f) + (512 << 4));
				GEO_SP(26, (int)(dfdy * 65536.f));
			} else {
				GEO_SP(23, 0);
				GEO_SP(24, 0);
				GEO_SP(25, 0);
				GEO_SP(26, 0);
			}
			GEO_SP(30, go | (uint32_t)(ye - ys) << 16 | ys);
			++parts;
		}
		*pixels = (int)area;
		return 1 + parts;
	}
	if (p->kind != kTexture || (p->fog && !fFast) || p->tw > 1024 || p->th > 1024) {
		return 0;
	}
	// textured: the unit divides out u and v (u = S x 2^24 / Z, S = u/w x kDepthScale)
	// at the ends of each run of 16, 32 or 64 pixels.  S and T must stay well inside
	// 32 bits over the screen, and the texture under 1024 texels a side.
	const float k = GEO_DEPTH_SCALE * kScale, lim = 268435456.f;          // 2^28
	const float su = geo_maxf(geo_absf(a->uw), geo_maxf(geo_absf(b->uw), geo_absf(c->uw))) * k;
	const float sv = geo_maxf(geo_absf(a->vw), geo_maxf(geo_absf(b->vw), geo_absf(c->vw))) * k;
	if (!(su < lim && sv < lim && geo_absf(duwdx * k) * 640.f < lim && geo_absf(dvwdx * k) * 640.f < lim
	      && geo_absf(duwdy * k) * 480.f < lim && geo_absf(dvwdy * k) * 480.f < lim)) {
		return 0;
	}
	const float adw = diwdx < 0 ? -diwdx : diwdx;
	const float iwMin = geo_minf(a->iw, geo_minf(b->iw, c->iw));
	int ln = adw * (64 * 64) < iwMin ? 2 : adw * (32 * 64) < iwMin ? 1 : 0;
	if (p->fog) {           // (the fog is taken at each run's start: keep runs short where it changes)
		const int af = fStep < 0 ? -fStep : fStep;
		while (ln > 0 && af * (16 << ln) >= 4096) {
			--ln;
		}
	}
	GEO_SP(1, p->tex);
	GEO_SP(2, p->tw);
	GEO_SP(5, (uint32_t)(int)(duwdx * k));
	GEO_SP(6, (uint32_t)(int)(dvwdx * k));
	GEO_SP(27, cx0 | cx1 << 16);
	GEO_SP(22, zStep);
	GEO_SP(34, (uint32_t)(p->tw - 1) | (uint32_t)(p->th - 1) << 16);
	if (p->fog) {
		GEO_SP(33, fStep);
		GEO_SP(32, (int)(dfdy * 4096.f));
		GEO_SP(35, gv->fogb);
	}
	// (depth test,) texel 0 skipped, textured; without the depth test only with core 0.54's
	// unit (the game sends such a texture to it only then)
	const uint32_t go = (gv->depthTest ? 0x80000000u : 0) | 0x50000000u | (p->fog ? 0x20000000u : 0) | (uint32_t)ln << 25;
	for (int part = 0; part < 2; ++part) {
		const int ys = part ? (ymid > y0 ? ymid : y0) : y0, ye = part ? y1 : ymid;
		if (ye <= ys) {
			continue;
		}
		const float yc = ys + .5f;
		if (part && ymid > y0) {
			GEO_SP(longLeft ? 18 : 16, (int)((b->x + (yc - b->y) * dxbc - .5f) * 65536.f));
			GEO_SP(longLeft ? 19 : 17, (int)(dxbc * 65536.f));
			GEO_SP(30, go | (uint32_t)(ye - ys) << 16 | ys);
			++parts;
			continue;
		}
		const float xa = a->x + (yc - a->y) * dxac;
		const float xs = part ? b->x + (yc - b->y) * dxbc : a->x + (yc - a->y) * dxab;
		const float dxs = part ? dxbc : dxab;
		GEO_SP(16, (int)(((longLeft ? xa : xs) - .5f) * 65536.f));
		GEO_SP(17, (int)((longLeft ? dxac : dxs) * 65536.f));
		GEO_SP(18, (int)(((longLeft ? xs : xa) - .5f) * 65536.f));
		GEO_SP(19, (int)((longLeft ? dxs : dxac) * 65536.f));
		const float ox = fx - a->x, oy = yc - a->y;
		GEO_SP(20, (int)(zA + ox * zX + oy * zY));
		GEO_SP(21, (int)zY);
		GEO_SP(23, (int)((a->uw + ox * duwdx + oy * duwdy) * k));
		GEO_SP(24, (int)(duwdy * k));
		GEO_SP(25, (int)((a->vw + ox * dvwdx + oy * dvwdy) * k));
		GEO_SP(26, (int)(dvwdy * k));
		if (p->fog) {
			GEO_SP(31, (int)((a->fog + ox * dfdx + oy * dfdy) * 4096.f) + 512);
		}
		GEO_SP(30, go | (uint32_t)(ye - ys) << 16 | ys);
		++parts;
	}
	{       // (the area, kept within the box on the screen)
		const int bx0 = geo_clampi((int)geo_minf(a->x, geo_minf(b->x, c->x)), cx0, cx1);
		const int bx1 = geo_clampi((int)geo_maxf(a->x, geo_maxf(b->x, c->x)) + 1, cx0, cx1);
		const int box = (y1 - y0) * (bx1 - bx0);
		*pixels = (int)area < box ? (int)area : box;
	}
	return 1 + parts;
}

// A polygon in clip space: cut at the near plane (w = 1), onto the screen, its
// back skipped (shaded ones, with the depth test), then a fan of triangles,
// each given to GEO_TRIANGLE(a, b, c).  Returns 0 if nothing was left.
#ifdef GEO_TRIANGLE
static int geo_polygon(const GeoView *gv, const Corner *in, int n, int kind, int tw, int th) {
	Corner buf[24];
	const Corner *src = in;
	int count = n;
	int cut = 0;
	for (int i = 0; i < n; ++i) {
		if (in[i].w < 1.f) {
			cut = 1;
			break;
		}
	}
	if (cut) {
		int m = 0;
		Corner *out = buf;
		for (int i = 0; i < n && m < 22; ++i) {
			const Corner *s = &in[i], *e = &in[i + 1 < n ? i + 1 : 0];   // (no divide: the Pi's ARM has none)
			const int sIn = s->w >= 1.f, eIn = e->w >= 1.f;
			if (sIn) {
				out[m++] = *s;
			}
			if (sIn != eIn) {
				const float t = (1.f - s->w) / (e->w - s->w);
				Corner *o = &out[m++];
				o->x = s->x + (e->x - s->x) * t;
				o->y = s->y + (e->y - s->y) * t;
				o->z = 0;
				o->w = 1.f;
				o->u = s->u + (e->u - s->u) * t;
				o->v = s->v + (e->v - s->v) * t;
				o->light = s->light + (e->light - s->light) * t;
				o->fog = s->fog + (e->fog - s->fog) * t;
			}
		}
		if (m < 3) {
			return 0;
		}
		src = out;
		count = m;
	}
	ScreenCorner sc[24];
	for (int i = 0; i < count; ++i) {
		const Corner *c = &src[i];
		const float iw = 1.f / c->w;
		// clip space -1..1 to the viewport; y up there, down here
		sc[i].x = gv->vx + (c->x * iw + 1.f) * .5f * gv->vw;
		if (gv->lowDetail) {
			sc[i].x *= .5f;
		}
		sc[i].y = gv->vy + (1.f - c->y * iw) * .5f * gv->vh;
		sc[i].iw = iw;
		sc[i].uw = c->u * tw * iw;
		sc[i].vw = c->v * th * iw;
		sc[i].light = c->light;
		sc[i].fog = c->fog;
		// (far away, off the screen: no further)
		if (sc[i].x < -10000.f) sc[i].x = -10000.f; else if (sc[i].x > 10000.f) sc[i].x = 10000.f;
		if (sc[i].y < -10000.f) sc[i].y = -10000.f; else if (sc[i].y > 10000.f) sc[i].y = 10000.f;
	}
	if (gv->backCull && (kind == kLit || kind == kSolid) && gv->depthTest) {
		// the objects' shaded polygons facing away (their models are closed, wound
		// one way): hidden behind the front ones anyway, so not drawn
		float area = 0;
		for (int i = 0; i < count; ++i) {
			const ScreenCorner *s0 = &sc[i], *s1 = &sc[i + 1 < count ? i + 1 : 0];
			area += s0->x * s1->y - s1->x * s0->y;
		}
		if (area < 0.f) {
			return 0;
		}
	}
	for (int i = 1; i + 1 < count; ++i) {
		GEO_TRIANGLE(&sc[0], &sc[i], &sc[i + 1]);
	}
	return 1;
}
#endif

// ---- the matrices (as OpenGL's: by columns) and the corners through them
typedef struct GeoMat {
	float m[16];
} GeoMat;

static inline void geo_matMul(GeoMat *a, const GeoMat *b) {       // a = a * b
	GeoMat r;
	for (int c = 0; c < 4; ++c) {
		for (int row = 0; row < 4; ++row) {
			r.m[c * 4 + row] = a->m[0 * 4 + row] * b->m[c * 4 + 0] + a->m[1 * 4 + row] * b->m[c * 4 + 1] + a->m[2 * 4 + row] * b->m[c * 4 + 2] + a->m[3 * 4 + row] * b->m[c * 4 + 3];
		}
	}
	*a = r;
}

// proj x model and the model's cofactors (the light), made from the two
typedef struct GeoXf {
	GeoMat proj, model, mvp;
	float cof[9];
} GeoXf;

static inline void geo_readyMvp(GeoXf *x) {
	x->mvp = x->proj;
	geo_matMul(&x->mvp, &x->model);
	const float *m = x->model.m;
	const float a = m[0], b = m[4], c = m[8];
	const float d = m[1], e = m[5], f = m[9];
	const float g = m[2], h = m[6], i = m[10];
	float *cof = x->cof;
	cof[0] = e * i - f * h; cof[1] = -(d * i - f * g); cof[2] = d * h - e * g;     // x
	cof[3] = -(b * i - c * h); cof[4] = a * i - c * g; cof[5] = -(a * h - b * g);  // y
	cof[6] = b * f - c * e; cof[7] = -(a * f - c * d); cof[8] = a * e - b * d;     // z
}

// a corner through the matrices (fog: linear, from 16 to 256 eye distance)
static inline void geo_transform(const GeoXf *x, int vx, int vy, int vz, int fogOn, Corner *c) {
	const float *m = x->model.m;
	const float ez = m[2] * vx + m[6] * vy + m[10] * vz + m[14];
	const float *p = x->mvp.m;
	c->x = p[0] * vx + p[4] * vy + p[8] * vz + p[12];
	c->y = p[1] * vx + p[5] * vy + p[9] * vz + p[13];
	c->z = 0;                       // (not needed: the depth is from 1/w)
	c->w = p[3] * vx + p[7] * vy + p[11] * vz + p[15];
	c->u = c->v = 0;
	c->light = LIGHTS - 1;
	if (fogOn) {
		const float d = geo_absf(ez);
		const float f = (256.f - d) * (1.f / (256.f - 16.f));
		c->fog = (f >= 1.f ? 0.f : f <= 0.f ? 1.f : 1.f - f) * (FOGS - 1);
	} else {
		c->fog = 0;
	}
}

// GL's light: from above, in the eye's space; the normal through the inverse of
// the model view's 3 x 3 (its cofactors), made one long
static inline float geo_light(const GeoXf *x, float nx, float ny, float nz) {
	const float *cof = x->cof;
	const float cx = cof[0] * nx + cof[1] * ny + cof[2] * nz;
	const float cy = cof[3] * nx + cof[4] * ny + cof[5] * nz;
	const float cz = cof[6] * nx + cof[7] * ny + cof[8] * nz;
	const float len2 = cx * cx + cy * cy + cz * cz;
	float k = .6f;
	if (len2 > 0.f && cy > 0.f) {
		// cy / |c|: 1/sqrt by its bits and one Newton step (0.2%: far under a light step)
		union { float f; uint32_t i; } r;
		r.f = len2;
		r.i = 0x5f3759dfu - (r.i >> 1);
		const float is = r.f * (1.5f - .5f * len2 * r.f * r.f);
		k += cy * is;
	}
	if (k > 1.f) {
		k = 1.f;
	}
	return (k - .6f) / .4f * (LIGHTS - 1);
}

#endif
