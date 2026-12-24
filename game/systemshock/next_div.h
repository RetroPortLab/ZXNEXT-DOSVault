// NEXTDOSVAULT: a 64-bit number by a 32-bit one, on the CPU's 32-bit divider
// GPL-3.0 or later
#ifndef NEXT_DIV_H
#define NEXT_DIV_H
#include <stdint.h>

// n / d for n's high word below d (Hacker's Delight, divlu)
static inline uint32_t div_64_32(uint32_t hi, uint32_t lo, uint32_t d)
{
	if (!hi) return lo / d;
	if (!(d >> 16)) {
		// (hi < d: the rest is always below 65536)
		uint32_t a = hi << 16 | lo >> 16, q = a / d, r = a - q * d;
		a = r << 16 | (lo & 0xFFFF);
		return q << 16 | a / d;
	}
	const int s = d >> 24 ? (d >> 28 ? (d >> 30 ? (d >> 31 ? 0 : 1) : d >> 29 ? 2 : 3) : (d >> 26 ? (d >> 27 ? 4 : 5) : d >> 25 ? 6 : 7))
		: (d >> 20 ? (d >> 22 ? (d >> 23 ? 8 : 9) : d >> 21 ? 10 : 11) : (d >> 18 ? (d >> 19 ? 12 : 13) : d >> 17 ? 14 : 15));
	d <<= s;
	if (s) { hi = hi << s | lo >> (32 - s); lo <<= s; }
	const uint32_t d1 = d >> 16, d0 = d & 0xFFFF, l1 = lo >> 16, l0 = lo & 0xFFFF;
	uint32_t q1 = hi / d1, r = hi - q1 * d1;
	while (q1 >> 16 || q1 * d0 > (r << 16 | l1)) { q1--; r += d1; if (r >> 16) break; }
	const uint32_t m = (hi << 16 | l1) - q1 * d;
	uint32_t q0 = m / d1;
	r = m - q0 * d1;
	while (q0 >> 16 || q0 * d0 > (r << 16 | l0)) { q0--; r += d1; if (r >> 16) break; }
	return (q1 << 16) + q0;
}

#endif
