/*
THE COMPUTER CODE CONTAINED HEREIN IS THE SOLE PROPERTY OF PARALLAX
SOFTWARE CORPORATION ("PARALLAX").  PARALLAX, IN DISTRIBUTING THE CODE TO
END-USERS, AND SUBJECT TO ALL OF THE TERMS AND CONDITIONS HEREIN, GRANTS A
ROYALTY-FREE, PERPETUAL LICENSE TO SUCH END-USERS FOR USE BY SUCH END-USERS
IN USING, DISPLAYING,  AND CREATING DERIVATIVE WORKS THEREOF, SO LONG AS
SUCH USE, DISPLAY OR CREATION IS FOR NON-COMMERCIAL, ROYALTY OR REVENUE
FREE PURPOSES.  IN NO EVENT SHALL THE END-USER USE THE COMPUTER CODE
CONTAINED HEREIN FOR REVENUE-BEARING PURPOSES.  THE END-USER UNDERSTANDS
AND AGREES TO THE TERMS HEREIN AND ACCEPTS THE SAME BY USE OF THIS FILE.
COPYRIGHT 1993-1998 PARALLAX SOFTWARE CORPORATION.  ALL RIGHTS RESERVED.
*/

#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include "misc/error.h"
#include "fix/fix.h"

extern uint8_t guess_table[];
extern short sincos_table[];
extern uint16_t asin_table[];
extern uint16_t acos_table[];
extern fix isqrt_guess_table[];

//negate a quad
void fixquadnegate(quad* q)
{
	q->low = 0 - q->low;
	q->high = 0 - q->high - (q->low != 0);
}

// NEXTDOSVAULT
#include "../../../systemshock/next_div.h"
int32_t next_div64(int64_t n, uint32_t d)
{
	const bool minus = n < 0;
	const uint64_t m = minus ? -(uint64_t)n : (uint64_t)n;
	uint32_t h = m >> 32;
	if (h >= d) h %= d;
	const uint32_t q = div_64_32(h, (uint32_t)m, d);
	return minus ? -q : q;
}

//divide a quad by a fix, returning a fix
uint32_t ufixdivquadlong(uint32_t nl, uint32_t nh, uint32_t d)
{
	return div_64_32(nh >= d ? nh % d : nh, nl, d);
}

fixang fix_atan2(fix cos, fix sin)
{
	int64_t q;
	fix m, t;

	//Assert(!(cos==0 && sin==0));

	//find smaller of two

	q = 0;

	fixmulaccum(&q, sin, sin);
	fixmulaccum(&q, cos, cos);

	m = quad_sqrt(q);

	if (m == 0)
		return 0;

	if (labs(sin) < labs(cos)) //sin is smaller, use arcsin
	{
		t = fix_asin(fixdiv(sin, m));
		if (cos < 0)
			t = 0x8000 - t;
		return (fixang)t; //[ISB] cast, fixes C4244
	}
	else 
	{
		t = fix_acos(fixdiv(cos, m));
		if (sin < 0)
			t = -t;
		return (fixang)t; //[ISB] cast
	}

}

// NEXTDOSVAULT: the square roots with the processor's own, put right to the last
// bit (both round up, as they did)

//computes the square root of a quad, returning a long 
uint32_t quad_sqrt(int64_t q)
{
	if (q < 0) return 0;
	const uint32_t h = q >> 32, l = (uint32_t)q;
	if (!h && !(l >> 31)) return long_sqrt(l);
	const float f = __builtin_sqrtf((float)h * 4294967296.0f + (float)l);
	uint32_t r = (uint32_t)f;
	const int64_t left = q - (int64_t)((uint64_t)r * r);
	r += (int32_t)(((float)(int32_t)(left >> 16) * 32768.0f) / f);
	while ((uint64_t)r * r > (uint64_t)q) r--;
	uint64_t s = (uint64_t)r * r;
	while (s + r + r < (uint64_t)q) { s += (uint64_t)r + r + 1; r++; }
	return s == (uint64_t)q ? r : r + 1;
}

//computes the square root of a long, returning a short
uint16_t long_sqrt(int32_t a)
{
	if (a <= 0) return 0;
	int r = (int)__builtin_sqrtf((float)a);
	while (r * r > a || r > 46340) r--;
	while (r < 46340 && (r + 1) * (r + 1) <= a) r++;
	return r * r == a ? r : r + 1;
}

//computes the square root of a fix, returning a fix
fix fix_sqrt(fix a)
{
	return ((fix)long_sqrt(a)) << 8;
}


//compute sine and cosine of an angle, filling in the variables
//either of the pointers can be NULL
//with interpolation
void fix_sincos(fix a, fix* s, fix* c)
{
	int i, f;
	fix ss, cc;

	i = (a >> 8) & 0xff;
	f = a & 0xff;

	ss = sincos_table[i];
	*s = (ss + (((sincos_table[i + 1] - ss) * f) >> 8)) << 2;

	cc = sincos_table[i + 64];
	*c = (cc + (((sincos_table[i + 64 + 1] - cc) * f) >> 8)) << 2;

}

//compute sine and cosine of an angle, filling in the variables
//either of the pointers can be NULL
//no interpolation
void fix_fastsincos(fix a, fix* s, fix* c)
{
	int i;

	i = (a >> 8) & 0xff;

	if (s)
	{
		*s = sincos_table[i] << 2;
	}
	if (c)
	{
		*c = sincos_table[i + 64] << 2;
	}
}

//compute inverse sine
fixang fix_asin(fix v)
{
	fix vv;
	int i, f, aa;

	vv = labs(v);

	if (vv >= f1_0)		//check for out of range
		return 0x4000;

	i = (vv >> 8) & 0xff;
	f = vv & 0xff;

	aa = asin_table[i];
	aa = aa + (((asin_table[i + 1] - aa) * f) >> 8);

	if (v < 0)
		aa = -aa;

	return aa;
}

//compute inverse cosine
fixang fix_acos(fix v)
{
	fix vv;
	int i, f, aa;

	vv = labs(v);

	if (vv >= f1_0)		//check for out of range
		return 0;

	i = (vv >> 8) & 0xff;
	f = vv & 0xff;

	aa = acos_table[i];
	aa = aa + (((acos_table[i + 1] - aa) * f) >> 8);

	if (v < 0)
		aa = 0x8000 - aa;

	return aa;
}

#define TABLE_SIZE 1024

//for passed value a, returns 1/sqrt(a) 
fix fix_isqrt(fix a)
{
	int i, b = a;
	int cnt = 0;
	int r;

	if (a == 0) return 0;

	while (b >= TABLE_SIZE) 
	{
		b >>= 1;
		cnt++;
	}

	//printf( "Count = %d (%d>>%d)\n", cnt, b, (cnt+1)/2 );
	r = isqrt_guess_table[b] >> ((cnt + 1) / 2);

	//printf( "Initial r = %d\n", r );

	for (i = 0; i < 3; i++) 
	{
		int old_r = r;
		r = fixmul(((3 * 65536) - fixmul(fixmul(r, r), a)), r) / 2;
		//printf( "r %d  = %d\n", i, r );
		if (old_r >= r) return (r + old_r) / 2;
	}

	return r;
}

