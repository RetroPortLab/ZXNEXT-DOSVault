// Made from internal/port/div.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

divResult udiv(u16 n, u16 d, u8 shift) {
	if ((s16)(n) < 0) {
		n = (u16)-n;
	}
	if ((s16)(d) >= 0) {
		d = (u16)-d;
		// the loop adds the negated divisor
	}
	// the dividend: up to 8 high bits above n, then n, then one more bit
	u8 hi{};
	for (; shift > 0; shift--) {
		hi = ((u8)(hi << 1) | (u8)((u16)(n >> 15)));
		n <<= 1;
	}
	bool cf = ((u16)(n >> 15) != 0);
	u16 q = (u16)(n << 1);
	u16 r = (u16)(hi);
	u16 ax{};
	for (int i = 0; i < 16; i++) {
		u16 in{};
		if (cf) {
			in = 1;
		}
		r = ((u16)(r << 1) | in);
		// never overflows: r stays below |d|*2
		ax = (u16)(r + d);
		bool ok = (((u32)(r) + (u32)(d)) > 0xFFFF);
		if (ok) {
			r = ax;
		}
		cf = ((u16)(q >> 15) != 0);
		q <<= 1;
		if (ok) {
			q |= 1;
		}
	}
	return divResult{q, r, (ax & 0xFF00), d, cf};
}

void Ball::udiv16() {
	divResult res = udiv(c.BX, c.DX, c.CH());
	wb(V::divCount, 1);
	c.CX = res.q;
	c.BX = res.r;
	c.AX = res.ax;
	c.DX = res.dx;
	c.CF = res.cf;
}

// sdiv is udiv with the sign of n*d.
u16 Ball::sdiv(u16 n, u16 d, u8 shift) {
	divResult res = udiv(n, d, shift);
	wb(V::divCount, 1);
	u16 sign = (((d ^ n)) & 0x8000);
	u16 ax = ((u16)(((d ^ n)) << 1) | boolBit(res.cf));
	u16 q = res.q;
	if (sign != 0) {
		q = (u16)-q;
	}
	c.CX = q;
	c.BX = res.r;
	c.AX = ax;
	c.DX = res.dx;
	return q;
}

void Ball::sdiv16() {
	sdiv(c.BX, c.DX, c.CH());
}

u16 boolBit(bool v) {
	if (v) {
		return 1;
	}
	return 0;
}

