// NEXTDOSVAULT: whole-number arithmetic the engine does much of, by the CPU's
// 32-bit divider (libgcc's 64-bit division is for any numbers, and slow), with
// the same results.
// GPL-3.0 or later
// NEXT: -O2
#include <stdint.h>
#include "next_div.h"

int64_t __divdi3(int64_t a, int64_t b)
{
	const uint32_t neg = (uint32_t) (a >> 32 ^ b >> 32) >> 31;
	uint64_t n = a < 0 ? -(uint64_t) a : a, d = b < 0 ? -(uint64_t) b : b, q;
	if (!(d >> 32)) {
		const uint32_t hi = n >> 32, d32 = d;
		if (!d32) return -1;
		const uint32_t q1 = hi >= d32 ? hi / d32 : 0;
		q = (uint64_t) q1 << 32 | div_64_32(hi - q1 * d32, n, d32);
	} else {
		uint64_t r = 0;
		q = 0;
		for (int i = 63; i >= 0; i--) {                 // (rare: a divisor of more than 32 bits)
			r = r << 1 | (n >> i & 1);
			q <<= 1;
			if (r >= d) { r -= d; q |= 1; }
		}
	}
	return neg ? -q : q;
}

// the whole part of a square root
uint32_t next_isqrt(uint64_t n)
{
	uint32_t root = 0;
	if (!(n >> 32)) {
		uint32_t v = n;
		for (uint32_t bit = 1u << 30; bit; bit >>= 2) {
			if (v >= root + bit) { v -= root + bit; root = (root >> 1) + bit; }
			else root >>= 1;
		}
		return root;
	}
	uint64_t r = 0;
	for (uint64_t bit = 1ull << 62; bit; bit >>= 2) {
		if (n >= r + bit) { n -= r + bit; r = (r >> 1) + bit; }
		else r >>= 1;
	}
	return r;
}
