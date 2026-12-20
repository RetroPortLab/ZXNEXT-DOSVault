// NEXTDOSVAULT: Fade to Black's 3D maths on the Next's Pi Zero (0.53).
//
// The game (next_render.cpp) writes a frame's polygons into the Pi's memory
// through the pager (GEO_CMD, words below), sends those pages over and rings
// the Pi (next/pi_pager.v register 7).  The Pi's program (pi/pilink.c) runs
// geo_pi_run on them: the corners through the matrices, the light, the cut at
// the near plane, the screen, the back faces, and each triangle made ready for
// the core's triangle unit (geo.h, the same code the Next runs without the
// Pi).  It writes the unit's register values (GEO_RES), skipping those the
// unit already holds, and answers with how many pages they fill.  The game
// lets its old copies of those pages go, reads them and writes the registers.
// The emulator (sim/ngemu.c) runs the same code in place of the Pi.
//
// Commands (32-bit words from GEO_CMD; a polygon's header [3:0] is its op):
//   C_CTX   vx, vy, vw, vh, cx0 | cx1 << 16, lowDetail | backCull << 1,
//           fogb, litFull, ident   (Next addresses: the lit colour tables,
//           128 bytes a colour, and the plain colours' table)
//   C_MATS  16 floats proj, 16 floats model (by columns, as GL)
//   C_FLAT  [8:4] n [10:9] kind [11] depth test [12] fog [13] light [14] wide
//           [15] small [23:16] colour; each corner: x | y << 16, z | nx << 16,
//           ny | nz << 16 (the normals only with light; wide: x, y, z, nx, ny,
//           nz whole; small: one word as the objects' own, READ_VERTEX32)
//   C_TEX   as C_FLAT's bits, [31:16] dither (0 opaque); then the texture
//           where the unit reads it (0: not there), where the CPU does,
//           tw | th << 16; each corner: x | y << 16, z | u << 16 | v << 24
//           (u, v in 128ths; wide: x, y, z, u | v << 8)
//   C_LOCAL [31:4] k: the game's own drawing k comes here, in order
//   C_MESH  [4] depth test [5] fog [6] light [7] no primitive 3; an object's
//           corners (Next address, in the paged window), how many
//   C_MRUN  [31:4] k; where: the next k polygons of the object's list
//           (Game::drawSceneObjectMesh's), the plain coloured ones drawn
//           from its data here (the game sends the textured ones itself)
//   C_END   then the sum of all the words before it and itself (a check)
// Results (from GEO_RES): the number of words after these two, their sum
// (a check), then each a header's [7:0]
//   R_BLOCK [15:8] n [31:16] register: n values for the registers from there
//   R_TRI   [8] 0: the polygon's command (word index), 1: a C_FLAT header
//           as its paint; 3 x 7 floats (ScreenCorner): a triangle for the
//           game's own drawTriangle
//   R_LOCAL [31:8] k
//   R_END   then triangles, pixels (for the speed line)
//
// GPL-2.0 (as f2bgl)
#ifndef GEO_PI_H
#define GEO_PI_H
#include <stdint.h>

#define GEO_CMD   (60u << 20)          // in the paged window (the level's data stops below)
#define GEO_RES   (61u << 20)
#define GEO_RES_BYTES (2u << 20)
#define GEO_CMD_MAX 32768              // words a batch (its results then fit)

enum { C_CTX = 1, C_MATS, C_FLAT, C_TEX, C_LOCAL, C_END, C_MESH, C_MRUN };
enum { R_BLOCK = 0x40, R_TRI, R_LOCAL, R_END };
#define GEO_ANSWER_BAD 0x8000u         // (the answer: result pages, or this, with why in [14:12]:
                                       // 1 too many words, 2 not a command (at word [11:0] x 8),
                                       // 3 results too many, 4 the batch's last word not C_END,
                                       // 5 the batch's sum wrong (a page not as written)
                                       // 0 no store or no FPU)
#define GEO_HELLO 0x4753u              // (the answer to a ring with 0: this program does the 3D maths)
// (0.53 overlap) a ring's [23:22]: 0 do the batch now and answer; 1 start it (two batches and
// result areas: [21] which) and answer GEO_STARTED, the Pi answering the pager while it works;
// 2 wait for the batch started, then its answer; 3 GEO_OVERLAP if this program can do that
#define GEO_STARTED 0x4153u
#define GEO_OVERLAP 0x4154u
#define GEO_OVERLAP54 0x4155u            // ((0.54) its answer from a program that can also draw the textured
                                       // without the depth test, and fits more triangles to the unit: geo.h)
#define GEO_CMD_BUF (512u << 10)       // the second batch: GEO_CMD + this
#define GEO_RES1  (63u << 20)          // the second batch's results (1 MB; the first's 2 MB)
#ifndef GEO_SERVICE
#define GEO_SERVICE()                  // (the Pi: the pager answered while a batch is worked on)
#endif

#ifdef GEO_PI_RUN
// ---- the Pi's side (and the emulator's)
typedef struct GeoOut {
	uint32_t *w, *end;
	uint32_t shadow[64];
	uint64_t known;                     // which shadow values the unit holds
	uint32_t *blk;                      // the open R_BLOCK, and the register after its last
	int blkNext;
	int full;
	uint32_t tris, pixels;
	uint32_t fall[4];                   // (triangles left to the game, by kind: the emulator's report)
} GeoOut;
static GeoOut geo_o;

static void geo_put(uint32_t v) {
	if (geo_o.w < geo_o.end) {
		*geo_o.w++ = v;
	} else {
		geo_o.full = 1;
	}
}

static void geo_sp(int n, uint32_t v) {
	GeoOut *o = &geo_o;
	if (n != 30 && (o->known >> n & 1) && o->shadow[n] == v) {
		return;
	}
	if (o->blk && n == o->blkNext && o->w < o->end) {
		*o->blk += 1 << 8;
		*o->w++ = v;
		o->blkNext++;
	} else if (o->blk && n == o->blkNext + 1 && (o->known >> o->blkNext & 1) && o->w + 1 < o->end) {
		// (one register between, which the unit holds: sent again, cheaper than a header)
		*o->blk += 2 << 8;
		*o->w++ = o->shadow[o->blkNext];
		*o->w++ = v;
		o->blkNext += 2;
	} else {
		o->blk = o->w;
		geo_put(R_BLOCK | 1 << 8 | (uint32_t)n << 16);
		geo_put(v);
		o->blkNext = n + 1;
		if (o->full) {
			o->blk = 0;
		}
	}
	o->shadow[n] = v;
	o->known |= 1ull << n;
	if (n == 30) {
		// (the unit steps the rows' values: no longer as sent)
		o->known &= ~(1ull << 16 | 1ull << 18 | 1ull << 20 | 1ull << 23 | 1ull << 25 | 1ull << 31);
		o->blk = 0;
	}
}

#define GEO_SP(n, v) geo_sp((n), (uint32_t)(v))

static void geo_forget(void) {     // (the game draws something itself: the unit's registers change)
	geo_o.known = 0;
	geo_o.blk = 0;
}

struct ScreenCorner;
static void geo_tri(const struct ScreenCorner *a, const struct ScreenCorner *b, const struct ScreenCorner *c);
#define GEO_TRIANGLE(a, b, c) geo_tri((a), (b), (c))
#endif
#endif

#if defined(GEO_PI_RUN) && !defined(GEO_PI_BODY)
#define GEO_PI_BODY
// (geo.h after GEO_SP and GEO_TRIANGLE)
#include "geo.h"

static uint32_t geo_polys;          // (polygons in the batch: the emulator's time for it)
static uint32_t geo_cmdAt;          // the polygon being drawn: its command's word index, or
static int geo_flatHdr;             // (1) a C_FLAT header standing for it
static GeoPaint geo_paint;
static int geo_unitOk;              // the unit may draw it
static const GeoView *geo_view;

static void geo_tri(const ScreenCorner *a, const ScreenCorner *b, const ScreenCorner *c) {
	int px;
	if (geo_unitOk) {
		const int r = geo_triangle_unit(geo_view, a, b, c, &geo_paint, &px);
		if (r) {
			geo_o.tris++;
			geo_o.pixels += px;
			return;
		}
	}
	geo_o.fall[geo_paint.kind & 3]++;
	geo_o.blk = 0;
	geo_put(R_TRI | (uint32_t)geo_flatHdr << 8);
	geo_put(geo_cmdAt);
	const ScreenCorner *s[3] = { a, b, c };
	for (int i = 0; i < 3; ++i) {
		const float *f = &s[i]->x;
		for (int k = 0; k < 7; ++k) {
			union { float f; uint32_t u; } q;
			q.f = f[k];
			geo_put(q.u);
		}
	}
	geo_forget();                   // (the game counts these itself)
}

// the state a batch carries
typedef struct GeoState {
	GeoView gv;
	GeoXf xf;
	uint32_t litFull, ident;
	const uint8_t *meshV;           // C_MESH
	uint32_t meshN, meshFlags;
} GeoState;

// a corner as an object's data has it (READ_VERTEX32)
static inline void geo_small(uint32_t q, int *v, int *nrm) {
	nrm[2] = (int)(q << 29) >> 29;
	nrm[1] = (int)(q << 26) >> 29;
	nrm[0] = (int)(q << 23) >> 29;
	v[1] = q >> 9 & 127;
	v[2] = (int8_t)(q >> 16);
	v[0] = (int8_t)(q >> 24);
}

// A plain, lit or see-through polygon (h: its C_FLAT header), as
// Render::drawPolygonFlat: through the matrices, facing away skipped, lit.
static void geo_flat(GeoState *st, uint32_t h, int n, int (*v)[3], int (*nrm)[3]) {
	const int kind = h >> 9 & 3, fogOn = h >> 12 & 1, light = h >> 13 & 1;
	const int color = h >> 16 & 255;
	GeoView *gv = &st->gv;
	gv->depthTest = h >> 11 & 1;
	geo_paint.kind = kind;
	geo_paint.tex = kind == kLit ? st->litFull + color * (FOGS * LIGHTS) : st->ident + color;
	geo_paint.tw = geo_paint.th = 0;
	geo_paint.fog = 0;
	geo_unitOk = kind == kSolid || kind == kLit;
	geo_polys++;
	Corner c[16];
	int allFront = 1;
	for (int k = 0; k < n; ++k) {
		geo_transform(&st->xf, v[k][0], v[k][1], v[k][2], fogOn, &c[k]);
		allFront &= c[k].w >= 1.f;
	}
	if (gv->backCull && kind != kTint && gv->depthTest && allFront) {
		float area = 0;
		const float iwl = 1.f / c[n - 1].w;
		float px = c[n - 1].x * iwl, py = c[n - 1].y * iwl;
		for (int k = 0; k < n; ++k) {
			const float iw = 1.f / c[k].w;
			const float x = c[k].x * iw, y = c[k].y * iw;
			area += px * y - x * py;
			px = x;
			py = y;
		}
		if (area > 0.f) {
			return;
		}
	}
	if (light) {
		for (int k = 0; k < n; ++k) {
			c[k].light = geo_light(&st->xf, (float)nrm[k][0], (float)nrm[k][1], (float)nrm[k][2]);
		}
	}
	geo_polygon(gv, c, n, kind, 0, 0);
}

// k polygons of an object's list from p (its plain coloured ones; the rest
// the game sends), as Game::drawSceneObjectMesh
static void geo_meshRun(GeoState *st, const uint8_t *p, const uint8_t *pend, uint32_t k) {
	const uint32_t f = st->meshFlags;
	for (; k && p < pend; --k) {
		int count = *p++;
		if (!count) {
			return;
		}
		GEO_SERVICE();
		int color = p[0] | p[1] << 8;
		p += 2;
		const int big = !(count & 0x40);
		count = (count & 15) + 1;
		int v[16][3], nrm[16][3];
		int bad = 0;
		for (int i = 0; i < count; ++i) {
			uint32_t idx;
			if (big) {
				idx = p[0] | p[1] << 8;
				p += 2;
			} else {
				idx = *p++;
			}
			if (idx >= st->meshN) {
				bad = 1;
				continue;
			}
			const uint8_t *q = st->meshV + idx * 4;
			geo_small((uint32_t)q[0] | (uint32_t)q[1] << 8 | (uint32_t)q[2] << 16 | (uint32_t)q[3] << 24, v[i], nrm[i]);
		}
		if (bad) {
			return;                 // (as the game: the rest isn't drawn)
		}
		const int fill = (color >> 8) & 31;
		if (fill == 8 || fill == 10 || fill == 11 || fill == 12) {
			continue;
		}
		int tint = -1;
		switch (color >> 8) {
		case 0: case 1: color &= 255; break;
		case 2: case 8: tint = 4; break;                        // shadow
		case 3: if (f & 0x80) { continue; } tint = 5; break;    // light
		case 4: tint = 1; break;                                // green
		case 5: tint = 0; break;                                // red
		case 6: tint = 2; break;                                // yellow
		case 7: tint = 3; break;                                // blue
		case 9: tint = 6; break;                                // light 9
		default: continue;
		}
		const int fogOn = f >> 5 & 1, lit = f >> 6 & 1;
		uint32_t h = C_FLAT | (uint32_t)count << 4 | (f >> 4 & 1) << 11 | (uint32_t)fogOn << 12;
		if (tint >= 0) {
			h |= (uint32_t)kTint << 9 | (uint32_t)tint << 16;
		} else if (color > 0 && color < 256) {
			const int kind = (fogOn || lit) ? kLit : kSolid;
			h |= (uint32_t)kind << 9 | (uint32_t)color << 16 | (kind == kLit && lit ? 1u << 13 : 0);
		} else {
			continue;
		}
		geo_cmdAt = h;
		geo_flatHdr = 1;
		geo_flat(st, h, count, v, nrm);
	}
}

// The batch's checks (buf: which of the two): 0 if it is as written
static uint32_t geo_pi_check(uint8_t *store, uint32_t mask, uint32_t cmdWords, uint32_t buf) {
	const uint32_t *cmd = (const uint32_t *)(store + ((GEO_CMD + buf * GEO_CMD_BUF) & mask));
	if (cmdWords > GEO_CMD_MAX + 64) {
		return GEO_ANSWER_BAD | 0x1000;
	}
	if (cmdWords < 2 || cmd[cmdWords - 2] != C_END) {
		return GEO_ANSWER_BAD | 0x4000;     // (not all of it here: a page not sent?)
	}
	uint32_t sum = 0;
	for (uint32_t k = 0; k + 1 < cmdWords; ++k) {
		sum += cmd[k];
	}
	return sum != cmd[cmdWords - 1] ? GEO_ANSWER_BAD | 0x5000 : 0;
}

// The batch of cmdWords words at GEO_CMD (or the second) in the store (mask: its
// size - 1), done: the answer is how many 4 KB pages of results there are.
static uint32_t geo_pi_run(uint8_t *store, uint32_t mask, uint32_t cmdWords, uint32_t buf) {
	const uint32_t *cmd = (const uint32_t *)(store + ((GEO_CMD + buf * GEO_CMD_BUF) & mask));
	uint32_t *res = (uint32_t *)(store + ((buf ? GEO_RES1 : GEO_RES) & mask));
	static GeoState st;
	const GeoView gv0 = { 0, 0, 320, 200, 0, 320, 0, 0, 1, 0 };
	st.gv = gv0;
	st.litFull = st.ident = 0;
	st.meshV = 0;
	st.meshN = 0;
	geo_o.w = res + 2;
	geo_o.end = res + (buf ? GEO_RES_BYTES / 2 : GEO_RES_BYTES) / 4 - 8;
	geo_o.full = 0;
	geo_o.fall[0] = geo_o.fall[1] = geo_o.fall[2] = geo_o.fall[3] = 0;
	geo_o.tris = geo_o.pixels = 0;
	geo_forget();
	geo_view = &st.gv;
	for (int i = 0; i < 16; ++i) {
		st.xf.proj.m[i] = st.xf.model.m[i] = (i % 5) == 0;
	}
	geo_readyMvp(&st.xf);
	{
		const uint32_t bad = geo_pi_check(store, mask, cmdWords, buf);
		if (bad) {
			return bad;
		}
	}
	// (a Next address in the paged window to here, and the end of the level's data)
#define GEO_AT(a) (store + (((a) - 0x01000000u) & mask))
	const uint8_t *levelEnd = store + (GEO_CMD & mask);
	uint32_t i = 0;
	geo_polys = 0;
	while (i < cmdWords && !geo_o.full) {
		GEO_SERVICE();
		const uint32_t h = cmd[i];
		const uint32_t op = h & 15;
		if (op == C_END) {
			break;
		} else if (op == C_CTX) {
			st.gv.vx = (int)cmd[i + 1];
			st.gv.vy = (int)cmd[i + 2];
			st.gv.vw = (int)cmd[i + 3];
			st.gv.vh = (int)cmd[i + 4];
			st.gv.cx0 = cmd[i + 5] & 0xFFFF;
			st.gv.cx1 = cmd[i + 5] >> 16;
			st.gv.lowDetail = cmd[i + 6] & 1;
			st.gv.backCull = cmd[i + 6] >> 1 & 1;
			st.gv.fogb = cmd[i + 7];
			st.litFull = cmd[i + 8];
			st.ident = cmd[i + 9];
			i += 10;
		} else if (op == C_MATS) {
			for (int k = 0; k < 16; ++k) {
				union { uint32_t u; float f; } q;
				q.u = cmd[i + 1 + k];
				st.xf.proj.m[k] = q.f;
				q.u = cmd[i + 17 + k];
				st.xf.model.m[k] = q.f;
			}
			geo_readyMvp(&st.xf);
			i += 33;
		} else if (op == C_LOCAL) {
			geo_o.blk = 0;
			geo_put(R_LOCAL | (h >> 4) << 8);
			i += 1;
		} else if (op == C_MESH) {
			st.meshFlags = h;
			st.meshV = GEO_AT((cmd[i + 1] & 0x7FFFFFFFu));
			st.meshN = cmd[i + 2];
			if (st.meshV + st.meshN * 4 > levelEnd) {
				st.meshN = 0;
			}
			i += 3;
		} else if (op == C_MRUN) {
			geo_meshRun(&st, GEO_AT((cmd[i + 1] & 0x7FFFFFFFu)), levelEnd, h >> 4);
			i += 2;
		} else if (op == C_FLAT) {
			const int n = h >> 4 & 31, wide = h >> 14 & 1, small = h >> 15 & 1, light = h >> 13 & 1;
			int v[16][3], nrm[16][3];
			uint32_t j = i + 1;
			for (int k = 0; k < n && k < 16; ++k) {
				if (small) {
					geo_small(cmd[j++], v[k], nrm[k]);
				} else if (wide) {
					v[k][0] = (int)cmd[j]; v[k][1] = (int)cmd[j + 1]; v[k][2] = (int)cmd[j + 2];
					j += 3;
					if (light) {
						nrm[k][0] = (int)cmd[j]; nrm[k][1] = (int)cmd[j + 1]; nrm[k][2] = (int)cmd[j + 2];
						j += 3;
					}
				} else {
					const uint32_t w0 = cmd[j], w1 = cmd[j + 1];
					v[k][0] = (int16_t)(w0 & 0xFFFF); v[k][1] = (int16_t)(w0 >> 16); v[k][2] = (int16_t)(w1 & 0xFFFF);
					j += 2;
					if (light) {
						nrm[k][0] = (int16_t)(w1 >> 16);
						nrm[k][1] = (int16_t)(cmd[j] & 0xFFFF);
						nrm[k][2] = (int16_t)(cmd[j] >> 16);
						j += 1;
					}
				}
			}
			geo_cmdAt = i;
			geo_flatHdr = 0;
			i = j;
			if (n >= 3 && n <= 16) {
				geo_flat(&st, h, n, v, nrm);
			}
		} else if (op == C_TEX) {
			const int n = h >> 4 & 31, wide = h >> 14 & 1, fogOn = h >> 12 & 1;
			st.gv.depthTest = h >> 11 & 1;
			geo_cmdAt = i;
			geo_flatHdr = 0;
			geo_polys++;
			geo_paint.kind = kTexture;
			geo_paint.tex = cmd[i + 1];
			const int tw = cmd[i + 3] & 0xFFFF, th = cmd[i + 3] >> 16;
			geo_paint.tw = tw;
			geo_paint.th = th;
			geo_paint.fog = fogOn;
			geo_unitOk = cmd[i + 1] != 0;
			uint32_t j = i + 4;
			Corner c[16];
			for (int k = 0; k < n && k < 16; ++k) {
				int x, y, z;
				uint32_t uv;
				if (wide) {
					x = (int)cmd[j]; y = (int)cmd[j + 1]; z = (int)cmd[j + 2];
					uv = cmd[j + 3] & 0xFFFF;
					j += 4;
				} else {
					x = (int16_t)(cmd[j] & 0xFFFF); y = (int16_t)(cmd[j] >> 16); z = (int16_t)(cmd[j + 1] & 0xFFFF);
					uv = cmd[j + 1] >> 16;
					j += 2;
				}
				geo_transform(&st.xf, x, y, z, fogOn, &c[k]);
				c[k].u = (uv & 255) * (1.f / 128.f);
				c[k].v = (uv >> 8 & 255) * (1.f / 128.f);
			}
			i = j;
			if (n >= 3 && n <= 16) {
				geo_polygon(&st.gv, c, n, kTexture, tw, th);
			}
		} else {
			return GEO_ANSWER_BAD | 0x2000 | (i >> 3 & 0xFFF);  // (not a command: the batch is not as written)
		}
	}
#undef GEO_AT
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
#endif
