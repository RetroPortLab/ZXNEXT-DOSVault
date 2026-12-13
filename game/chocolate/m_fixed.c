//
// Copyright(C) 1993-1996 Id Software, Inc.
// Copyright(C) 2005-2014 Simon Howard
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// DESCRIPTION:
//	Fixed point implementation.
//



#include "stdlib.h"

#include "doomtype.h"
#include "i_system.h"

#include "m_fixed.h"




// Fixme. __USE_C_FIXED__ or something.

// (NEXTDOSVAULT: FixedMul is in m_fixed.h)



//
// FixedDiv, C version.
//

fixed_t FixedDiv(fixed_t a, fixed_t b)
{
    if ((abs(a) >> 14) >= abs(b))
    {
	return (a^b) < 0 ? INT_MIN : INT_MAX;
    }
    else
    {
	// NEXTDOSVAULT: the same, with the CPU's own 32-bit divide (two digits of
	// 16 bits, as the result is known to fit 32)
	uint32_t n = abs(a), v = abs(b), u1, u0, q1, q0, r;
	int s = __builtin_clz(v);

	v <<= s;
	u1 = s <= 16 ? n >> (16 - s) : n << (s - 16);
	u0 = (n << 16) << s;
	q1 = u1 / (v >> 16);
	r = u1 - q1 * (v >> 16);
	while (q1 >> 16 || q1 * (v & 0xffff) > (r << 16 | u0 >> 16))
	{
	    q1--;
	    r += v >> 16;
	    if (r >> 16) break;
	}
	u1 = (u1 << 16 | u0 >> 16) - q1 * v;
	q0 = u1 / (v >> 16);
	r = u1 - q0 * (v >> 16);
	while (q0 >> 16 || q0 * (v & 0xffff) > (r << 16 | (u0 & 0xffff)))
	{
	    q0--;
	    r += v >> 16;
	    if (r >> 16) break;
	}
	q0 += q1 << 16;
	return (a ^ b) < 0 ? -(fixed_t) q0 : (fixed_t) q0;
    }
}

