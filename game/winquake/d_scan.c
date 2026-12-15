// NEXT: -O3
/*
Copyright (C) 1996-1997 Id Software, Inc.

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  

See the GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.

*/
// d_scan.c
//
// Portable C scan-level rasterization code, all pixel depths.

#include "quakedef.h"
#include "r_local.h"
#include "d_local.h"

unsigned char	*r_turb_pbase, *r_turb_pdest;
fixed16_t		r_turb_s, r_turb_t, r_turb_sstep, r_turb_tstep;
int				*r_turb_turb;
int				r_turb_spancount;

void D_DrawTurbulent8Span (void);


/*
=============
D_WarpScreen

// this performs a slight compression of the screen at the same time as
// the sine warp, to keep the edges from wrapping
=============
*/
void D_WarpScreen (void)
{
	int		w, h;
	int		u,v;
	byte	*dest;
	int		*turb;
	int		*col;
	byte	**row;
	byte	*rowptr[MAXHEIGHT+(AMP2*2)];
	int		column[MAXWIDTH+(AMP2*2)];
	float	wratio, hratio;

	w = r_refdef.vrect.width;
	h = r_refdef.vrect.height;

	wratio = w / (float)scr_vrect.width;
	hratio = h / (float)scr_vrect.height;

	for (v=0 ; v<scr_vrect.height+AMP2*2 ; v++)
	{
		rowptr[v] = d_viewbuffer + (r_refdef.vrect.y * screenwidth) +
				 (screenwidth * (int)((float)v * hratio * h / (h + AMP2 * 2)));
	}

	for (u=0 ; u<scr_vrect.width+AMP2*2 ; u++)
	{
		column[u] = r_refdef.vrect.x +
				(int)((float)u * wratio * w / (w + AMP2 * 2));
	}

	turb = intsintable + ((int)(cl.time*SPEED)&(CYCLE-1));
	dest = vid.buffer + scr_vrect.y * vid.rowbytes + scr_vrect.x;

	for (v=0 ; v<scr_vrect.height ; v++, dest += vid.rowbytes)
	{
		col = &column[turb[v]];
		row = &rowptr[v];

		for (u=0 ; u<scr_vrect.width ; u+=4)
		{
			dest[u+0] = row[turb[u+0]][col[u+0]];
			dest[u+1] = row[turb[u+1]][col[u+1]];
			dest[u+2] = row[turb[u+2]][col[u+2]];
			dest[u+3] = row[turb[u+3]][col[u+3]];
		}
	}
}


#if	!id386

/*
=============
D_DrawTurbulent8Span
=============
*/
void D_DrawTurbulent8Span (void)
{
	int		sturb, tturb;
#ifdef NEXT
	// NEXTDOSVAULT: the same, in locals: the byte stores made the compiler
	// read and write every global again for each pixel
	int				s = r_turb_s, t = r_turb_t, n = r_turb_spancount;
	const int		ss = r_turb_sstep, ts = r_turb_tstep;
	const int		*const turb = r_turb_turb;
	unsigned char	*const pbase = r_turb_pbase, *pdest = r_turb_pdest;

	do
	{
		sturb = ((s + turb[(t>>16)&(CYCLE-1)])>>16)&63;
		tturb = ((t + turb[(s>>16)&(CYCLE-1)])>>16)&63;
		*pdest++ = *(pbase + (tturb<<6) + sturb);
		s += ss;
		t += ts;
	} while (--n > 0);
	r_turb_s = s; r_turb_t = t; r_turb_pdest = pdest; r_turb_spancount = n;
#else
	do
	{
		sturb = ((r_turb_s + r_turb_turb[(r_turb_t>>16)&(CYCLE-1)])>>16)&63;
		tturb = ((r_turb_t + r_turb_turb[(r_turb_s>>16)&(CYCLE-1)])>>16)&63;
		*r_turb_pdest++ = *(r_turb_pbase + (tturb<<6) + sturb);
		r_turb_s += r_turb_sstep;
		r_turb_t += r_turb_tstep;
	} while (--r_turb_spancount > 0);
#endif
}

#endif	// !id386


/*
=============
Turbulent8
=============
*/
void Turbulent8 (espan_t *pspan)
{
	int				count;
	fixed16_t		snext, tnext;
	float			sdivz, tdivz, zi, z, du, dv, spancountminus1;
	float			sdivz16stepu, tdivz16stepu, zi16stepu;
	
	r_turb_turb = sintable + ((int)(cl.time*SPEED)&(CYCLE-1));

	r_turb_sstep = 0;	// keep compiler happy
	r_turb_tstep = 0;	// ditto

	r_turb_pbase = (unsigned char *)cacheblock;

	sdivz16stepu = d_sdivzstepu * 16;
	tdivz16stepu = d_tdivzstepu * 16;
	zi16stepu = d_zistepu * 16;

	do
	{
		r_turb_pdest = (unsigned char *)((byte *)d_viewbuffer +
				(screenwidth * pspan->v) + pspan->u);

		count = pspan->count;

	// calculate the initial s/z, t/z, 1/z, s, and t and clamp
		du = (float)pspan->u;
		dv = (float)pspan->v;

		sdivz = d_sdivzorigin + dv*d_sdivzstepv + du*d_sdivzstepu;
		tdivz = d_tdivzorigin + dv*d_tdivzstepv + du*d_tdivzstepu;
		zi = d_ziorigin + dv*d_zistepv + du*d_zistepu;
		z = (float)0x10000 / zi;	// prescale to 16.16 fixed-point

		r_turb_s = (int)(sdivz * z) + sadjust;
		if (r_turb_s > bbextents)
			r_turb_s = bbextents;
		else if (r_turb_s < 0)
			r_turb_s = 0;

		r_turb_t = (int)(tdivz * z) + tadjust;
		if (r_turb_t > bbextentt)
			r_turb_t = bbextentt;
		else if (r_turb_t < 0)
			r_turb_t = 0;

		do
		{
		// calculate s and t at the far end of the span
			if (count >= 16)
				r_turb_spancount = 16;
			else
				r_turb_spancount = count;

			count -= r_turb_spancount;

			if (count)
			{
			// calculate s/z, t/z, zi->fixed s and t at far end of span,
			// calculate s and t steps across span by shifting
				sdivz += sdivz16stepu;
				tdivz += tdivz16stepu;
				zi += zi16stepu;
				z = (float)0x10000 / zi;	// prescale to 16.16 fixed-point

				snext = (int)(sdivz * z) + sadjust;
				if (snext > bbextents)
					snext = bbextents;
				else if (snext < 16)
					snext = 16;	// prevent round-off error on <0 steps from
								//  from causing overstepping & running off the
								//  edge of the texture

				tnext = (int)(tdivz * z) + tadjust;
				if (tnext > bbextentt)
					tnext = bbextentt;
				else if (tnext < 16)
					tnext = 16;	// guard against round-off error on <0 steps

				r_turb_sstep = (snext - r_turb_s) >> 4;
				r_turb_tstep = (tnext - r_turb_t) >> 4;
			}
			else
			{
			// calculate s/z, t/z, zi->fixed s and t at last pixel in span (so
			// can't step off polygon), clamp, calculate s and t steps across
			// span by division, biasing steps low so we don't run off the
			// texture
				spancountminus1 = (float)(r_turb_spancount - 1);
				sdivz += d_sdivzstepu * spancountminus1;
				tdivz += d_tdivzstepu * spancountminus1;
				zi += d_zistepu * spancountminus1;
				z = (float)0x10000 / zi;	// prescale to 16.16 fixed-point
				snext = (int)(sdivz * z) + sadjust;
				if (snext > bbextents)
					snext = bbextents;
				else if (snext < 16)
					snext = 16;	// prevent round-off error on <0 steps from
								//  from causing overstepping & running off the
								//  edge of the texture

				tnext = (int)(tdivz * z) + tadjust;
				if (tnext > bbextentt)
					tnext = bbextentt;
				else if (tnext < 16)
					tnext = 16;	// guard against round-off error on <0 steps

				if (r_turb_spancount > 1)
				{
					r_turb_sstep = (snext - r_turb_s) / (r_turb_spancount - 1);
					r_turb_tstep = (tnext - r_turb_t) / (r_turb_spancount - 1);
				}
			}

			r_turb_s = r_turb_s & ((CYCLE<<16)-1);
			r_turb_t = r_turb_t & ((CYCLE<<16)-1);

			D_DrawTurbulent8Span ();

			r_turb_s = snext;
			r_turb_t = tnext;

		} while (count > 0);

	} while ((pspan = pspan->pnext) != NULL);
}


#if	defined(NEXT)

/*
=============
D_DrawSpansEngine (NEXT): the same spans, drawn by the core's span engine
(0.26): the CPU works out s and t every 16 pixels, the engine draws the
pixels between, while the CPU goes on to the next
=============
*/
#ifndef SPN_SHIFT
#define SPN_SHIFT 5
#endif
#define SPN (1 << SPN_SHIFT)
extern int next_span;
int next_zdone;               // the engine wrote these spans' z-buffer too
static void D_DrawSpansEngine (espan_t *pspan, unsigned char *pbase)
{
	// (the globals in locals: the engine's register writes would make the
	// compiler load them again for every span)
	const float		ssu = d_sdivzstepu, tsu = d_tdivzstepu, zsu = d_zistepu;
	const float		ssv = d_sdivzstepv, tsv = d_tdivzstepv, zsv = d_zistepv;
	const float		so = d_sdivzorigin, to = d_tdivzorigin, zo = d_ziorigin;
	const int		sadj = sadjust, tadj = tadjust, bbs = bbextents, bbt = bbextentt;
	const int		depth = next_span >= 2;
	const int		zstep = (int)(zsu * 0x8000 * 0x10000);
	byte			*const vbuf = (byte *)d_viewbuffer;
	short			*const zbuf = d_pzbuffer;
	const int		sw = screenwidth, zw = d_zwidth;
	static const int rcp[SPN] = { 0, 65536, 32768, 21845, 16384, 13107, 10922, 9362, 8192, 7281, 6553, 5957, 5461, 5041, 4681, 4369,
						4096, 3855, 3640, 3449, 3276, 3120, 2978, 2849, 2730, 2621, 2520, 2427, 2340, 2259, 2184, 2114 };

	NG_SP_TEX = (uint32_t)pbase;
	NG_SP_WIDTH = cachewidth;

	do
	{
		const int	u = pspan->u, v = pspan->v;
		int			count = pspan->count;
		float		du = (float)u, dv = (float)v;
		float		sdivz = so + dv*ssv + du*ssu;
		float		tdivz = to + dv*tsv + du*tsu;
		float		zi = zo + dv*zsv + du*zsu;
		fixed16_t	s, t, snext, tnext;
		int			n;

		if (depth)
		{
			NG_SP_DEST = (uint32_t)(zbuf + zw * v + u);
			NG_SP_S = (int)(zi * 0x8000 * 0x10000);
			NG_SP_SSTEP = zstep;
			NG_SP_COUNT = count | NG_SP_DEPTH;
		}
		NG_SP_DEST = (uint32_t)(vbuf + sw * v + u);

		// this run's two ends: both divides at once
		n = count > SPN ? SPN : count;
		{
			float m = count > SPN ? (float)SPN : (float)(count - 1);
			float zi1 = zi + zsu * m, sdivz1 = sdivz + ssu * m, tdivz1 = tdivz + tsu * m;
			float z = (float)0x10000 / zi, z1 = (float)0x10000 / zi1;
			s = (int)(sdivz * z) + sadj;
			t = (int)(tdivz * z) + tadj;
			snext = (int)(sdivz1 * z1) + sadj;
			tnext = (int)(tdivz1 * z1) + tadj;
			zi = zi1; sdivz = sdivz1; tdivz = tdivz1;
		}
		if (s > bbs) s = bbs; else if (s < 0) s = 0;
		if (t > bbt) t = bbt; else if (t < 0) t = 0;

		for (;;)
		{
			int sstep, tstep, nn = 0;
			float znext = 0;
			count -= n;
			if (snext > bbs) snext = bbs; else if (snext < SPN) snext = SPN;
			if (tnext > bbt) tnext = bbt; else if (tnext < SPN) tnext = SPN;

			// the next run's divide goes while this one is handed over
			if (count)
			{
				nn = count > SPN ? SPN : count;
				float m = count > SPN ? (float)SPN : (float)(count - 1);
				zi += zsu * m; sdivz += ssu * m; tdivz += tsu * m;
				znext = (float)0x10000 / zi;
			}

			if (n == SPN && count)
			{
				sstep = (snext - s) >> SPN_SHIFT;
				tstep = (tnext - t) >> SPN_SHIFT;
			}
			else if (n > 1)
			{
				int r = rcp[n - 1];
				sstep = (int)(((long long)(snext - s) * r) >> 16);
				tstep = (int)(((long long)(tnext - t) * r) >> 16);
			}
			else
				sstep = tstep = 0;

			NG_SP_S = s;
			NG_SP_T = t;
			NG_SP_SSTEP = sstep;
			NG_SP_TSTEP = tstep;
			NG_SP_COUNT = n;

			if (!count)
				break;
			s = snext;
			t = tnext;
			snext = (int)(sdivz * znext) + sadj;
			tnext = (int)(tdivz * znext) + tadj;
			n = nn;
		}

	} while ((pspan = pspan->pnext) != NULL);
	next_zdone = depth;
}


/*
=============
D_DrawSpans8 (NEXT: 16-pixel steps of perspective, the pixel loop unrolled)
=============
*/
void D_DrawSpans8 (espan_t *pspan)
{
	int				count, spancount;
	unsigned char	*pbase, *pdest;
	fixed16_t		s, t, snext, tnext, sstep, tstep;
	float			sdivz, tdivz, zi, z, du, dv, spancountminus1;
	float			sdivz16stepu, tdivz16stepu, zi16stepu;
	int				cw = cachewidth;

	sstep = 0;
	tstep = 0;

	pbase = (unsigned char *)cacheblock;

	sdivz16stepu = d_sdivzstepu * 16;
	tdivz16stepu = d_tdivzstepu * 16;
	zi16stepu = d_zistepu * 16;
	next_zdone = 0;

	{
		extern int next_span;
		extern cvar_t next_span_on;
		if (next_span && next_span_on.value && (unsigned)pbase < 0x400000u)
		{
			D_DrawSpansEngine (pspan, pbase);
			return;
		}
	}

	do
	{
		pdest = (unsigned char *)((byte *)d_viewbuffer +
				(screenwidth * pspan->v) + pspan->u);

		count = pspan->count;

		du = (float)pspan->u;
		dv = (float)pspan->v;

		sdivz = d_sdivzorigin + dv*d_sdivzstepv + du*d_sdivzstepu;
		tdivz = d_tdivzorigin + dv*d_tdivzstepv + du*d_tdivzstepu;
		zi = d_ziorigin + dv*d_zistepv + du*d_zistepu;
		z = (float)0x10000 / zi;

		s = (int)(sdivz * z) + sadjust;
		if (s > bbextents) s = bbextents;
		else if (s < 0) s = 0;

		t = (int)(tdivz * z) + tadjust;
		if (t > bbextentt) t = bbextentt;
		else if (t < 0) t = 0;

		do
		{
			spancount = count >= 16 ? 16 : count;
			count -= spancount;

			if (count)
			{
				sdivz += sdivz16stepu;
				tdivz += tdivz16stepu;
				zi += zi16stepu;
				z = (float)0x10000 / zi;

				snext = (int)(sdivz * z) + sadjust;
				if (snext > bbextents) snext = bbextents;
				else if (snext < 16) snext = 16;

				tnext = (int)(tdivz * z) + tadjust;
				if (tnext > bbextentt) tnext = bbextentt;
				else if (tnext < 16) tnext = 16;

				sstep = (snext - s) >> 4;
				tstep = (tnext - t) >> 4;
			}
			else
			{
				spancountminus1 = (float)(spancount - 1);
				sdivz += d_sdivzstepu * spancountminus1;
				tdivz += d_tdivzstepu * spancountminus1;
				zi += d_zistepu * spancountminus1;
				z = (float)0x10000 / zi;
				snext = (int)(sdivz * z) + sadjust;
				if (snext > bbextents) snext = bbextents;
				else if (snext < 16) snext = 16;

				tnext = (int)(tdivz * z) + tadjust;
				if (tnext > bbextentt) tnext = bbextentt;
				else if (tnext < 16) tnext = 16;

				if (spancount > 1)
				{
					static const int rcp[16] = { 0, 65536, 32768, 21845, 16384, 13107, 10922, 9362, 8192, 7281, 6553, 5957, 5461, 5041, 4681, 4369 };
					int r = rcp[spancount - 1];	// (biased low, like the divide)
					sstep = (int)(((long long)(snext - s) * r) >> 16);
					tstep = (int)(((long long)(tnext - t) * r) >> 16);
				}
			}

			pdest += spancount;
			switch (spancount)
			{
#define P(n)		case n: pdest[-n] = pbase[(s >> 16) + (t >> 16) * cw]; s += sstep; t += tstep;
			P(16) P(15) P(14) P(13) P(12) P(11) P(10) P(9)
			P(8) P(7) P(6) P(5) P(4) P(3) P(2) P(1)
#undef P
			}

			s = snext;
			t = tnext;

		} while (count > 0);

	} while ((pspan = pspan->pnext) != NULL);
}

#elif	!id386

/*
=============
D_DrawSpans8
=============
*/
void D_DrawSpans8 (espan_t *pspan)
{
	int				count, spancount;
	unsigned char	*pbase, *pdest;
	fixed16_t		s, t, snext, tnext, sstep, tstep;
	float			sdivz, tdivz, zi, z, du, dv, spancountminus1;
	float			sdivz8stepu, tdivz8stepu, zi8stepu;

	sstep = 0;	// keep compiler happy
	tstep = 0;	// ditto

	pbase = (unsigned char *)cacheblock;

	sdivz8stepu = d_sdivzstepu * 8;
	tdivz8stepu = d_tdivzstepu * 8;
	zi8stepu = d_zistepu * 8;

	do
	{
		pdest = (unsigned char *)((byte *)d_viewbuffer +
				(screenwidth * pspan->v) + pspan->u);

		count = pspan->count;

	// calculate the initial s/z, t/z, 1/z, s, and t and clamp
		du = (float)pspan->u;
		dv = (float)pspan->v;

		sdivz = d_sdivzorigin + dv*d_sdivzstepv + du*d_sdivzstepu;
		tdivz = d_tdivzorigin + dv*d_tdivzstepv + du*d_tdivzstepu;
		zi = d_ziorigin + dv*d_zistepv + du*d_zistepu;
		z = (float)0x10000 / zi;	// prescale to 16.16 fixed-point

		s = (int)(sdivz * z) + sadjust;
		if (s > bbextents)
			s = bbextents;
		else if (s < 0)
			s = 0;

		t = (int)(tdivz * z) + tadjust;
		if (t > bbextentt)
			t = bbextentt;
		else if (t < 0)
			t = 0;

		do
		{
		// calculate s and t at the far end of the span
			if (count >= 8)
				spancount = 8;
			else
				spancount = count;

			count -= spancount;

			if (count)
			{
			// calculate s/z, t/z, zi->fixed s and t at far end of span,
			// calculate s and t steps across span by shifting
				sdivz += sdivz8stepu;
				tdivz += tdivz8stepu;
				zi += zi8stepu;
				z = (float)0x10000 / zi;	// prescale to 16.16 fixed-point

				snext = (int)(sdivz * z) + sadjust;
				if (snext > bbextents)
					snext = bbextents;
				else if (snext < 8)
					snext = 8;	// prevent round-off error on <0 steps from
								//  from causing overstepping & running off the
								//  edge of the texture

				tnext = (int)(tdivz * z) + tadjust;
				if (tnext > bbextentt)
					tnext = bbextentt;
				else if (tnext < 8)
					tnext = 8;	// guard against round-off error on <0 steps

				sstep = (snext - s) >> 3;
				tstep = (tnext - t) >> 3;
			}
			else
			{
			// calculate s/z, t/z, zi->fixed s and t at last pixel in span (so
			// can't step off polygon), clamp, calculate s and t steps across
			// span by division, biasing steps low so we don't run off the
			// texture
				spancountminus1 = (float)(spancount - 1);
				sdivz += d_sdivzstepu * spancountminus1;
				tdivz += d_tdivzstepu * spancountminus1;
				zi += d_zistepu * spancountminus1;
				z = (float)0x10000 / zi;	// prescale to 16.16 fixed-point
				snext = (int)(sdivz * z) + sadjust;
				if (snext > bbextents)
					snext = bbextents;
				else if (snext < 8)
					snext = 8;	// prevent round-off error on <0 steps from
								//  from causing overstepping & running off the
								//  edge of the texture

				tnext = (int)(tdivz * z) + tadjust;
				if (tnext > bbextentt)
					tnext = bbextentt;
				else if (tnext < 8)
					tnext = 8;	// guard against round-off error on <0 steps

				if (spancount > 1)
				{
					sstep = (snext - s) / (spancount - 1);
					tstep = (tnext - t) / (spancount - 1);
				}
			}

			do
			{
				*pdest++ = *(pbase + (s >> 16) + (t >> 16) * cachewidth);
				s += sstep;
				t += tstep;
			} while (--spancount > 0);

			s = snext;
			t = tnext;

		} while (count > 0);

	} while ((pspan = pspan->pnext) != NULL);
}

#endif


#if	!id386

/*
=============
D_DrawZSpans
=============
*/
void D_DrawZSpans (espan_t *pspan)
{
	int				count, doublecount, izistep;
	int				izi;
	short			*pdest;
	unsigned		ltemp;
	float			zi;
	float			du, dv;

// FIXME: check for clamping/range problems
// we count on FP exceptions being turned off to avoid range problems
	izistep = (int)(d_zistepu * 0x8000 * 0x10000);

#ifdef NEXT
	{
		// the span engine's depth mode (core 0.29): it writes the z-buffer's run
		extern int next_span;
		extern cvar_t next_span_on;
		if (next_span >= 2 && next_span_on.value && (unsigned)d_pzbuffer < 0x400000u)
		{
			NG_SP_SSTEP = izistep;
			do
			{
				du = (float)pspan->u;
				dv = (float)pspan->v;
				zi = d_ziorigin + dv*d_zistepv + du*d_zistepu;
				NG_SP_DEST = (uint32_t)(d_pzbuffer + (d_zwidth * pspan->v) + pspan->u);
				NG_SP_S = (int)(zi * 0x8000 * 0x10000);
				NG_SP_COUNT = pspan->count | NG_SP_DEPTH;
			} while ((pspan = pspan->pnext) != NULL);
			return;
		}
	}
#endif

	do
	{
		pdest = d_pzbuffer + (d_zwidth * pspan->v) + pspan->u;

		count = pspan->count;

	// calculate the initial 1/z
		du = (float)pspan->u;
		dv = (float)pspan->v;

		zi = d_ziorigin + dv*d_zistepv + du*d_zistepu;
	// we count on FP exceptions being turned off to avoid range problems
		izi = (int)(zi * 0x8000 * 0x10000);

		if ((long)pdest & 0x02)
		{
			*pdest++ = (short)(izi >> 16);
			izi += izistep;
			count--;
		}

		if ((doublecount = count >> 1) > 0)
		{
			do
			{
				ltemp = izi >> 16;
				izi += izistep;
				ltemp |= izi & 0xFFFF0000;
				izi += izistep;
				*(int *)pdest = ltemp;
				pdest += 2;
			} while (--doublecount > 0);
		}

		if (count & 1)
			*pdest = (short)(izi >> 16);

	} while ((pspan = pspan->pnext) != NULL);
}

#endif

