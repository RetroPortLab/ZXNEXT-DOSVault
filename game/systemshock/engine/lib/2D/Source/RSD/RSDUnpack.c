// NEXT: -O2
/*

Copyright (C) 2015-2018 Night Dive Studios, LLC.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
 
This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
 
You should have received a copy of the GNU General Public License
along with this program.  If not, see <http://www.gnu.org/licenses/>.
 
*/
// Rsd unpacking into a bitmap where row=width.
//
// 68K and PowerPC versions
//

#include "grs.h"
#include <stdbool.h>
#include <string.h>

// NEXTDOSVAULT: written anew for a CPU that reads words only at their places

static inline uchar *copy(uchar *to, const uchar *from, int n)
{
	if (n > 24) { memcpy(to, from, n); return to + n; }
	while (n--) *to++ = *from++;
	return to;
}
static inline uchar *run(uchar *to, uchar v, int n)
{
	if (n > 24) { memset(to, v, n); return to + n; }
	while (n--) *to++ = v;
	return to;
}

uchar *gr_rsd8_unpack(uchar *src, uchar *dest)
{
	for (;;) {
		const int code = *src++;
		if (!code) { dest = run(dest, src[1], src[0]); src += 2; }          // run of bytes
		else if (code < 0x80) { dest = copy(dest, src, code); src += code; }  // copy
		else if (code > 0x80) dest = run(dest, 0, code & 0x7F);             // skip
		else {
			const int n = src[0] | src[1] << 8;
			src += 2;
			if (!n) return dest;
			if (n < 0x8000) dest = run(dest, 0, n);
			else if (n < 0xC000) { dest = copy(dest, src, n & 0x3FFF); src += n & 0x3FFF; }
			else dest = run(dest, *src++, n & 0x3FFF);
		}
	}
}
