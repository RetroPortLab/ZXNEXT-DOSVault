// Made from internal/port/bounce.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

u8 signByte(u16 v) {
	if ((s16)(v) < 0) {
		return 0xFF;
	}
	return 0;
}

// clamp limits the 24-bit speed hi:lo to +-maxSpeed; only the word
// changes, as in the original.
u16 clamp(u8 hi, u16 lo) {
	int v = (((int)((s8)(hi)) << 16) | (int)(lo));
	if (v > maxSpeed) {
		return maxSpeed;
	} else if (v < -0xC80) {
		return 0xF380;
	}
	return lo;
}

// add24 adds the signed word w to the 24-bit value hi:lo.
Two<u8, u16> add24(u8 hi, u16 lo, u16 w) {
	u32 s = ((u32)(lo) + (u32)(w));
	return {(u8)((u8)(hi + signByte(w)) + (u8)((s >> 16))), (u16)(s)};
}

// sub24 takes the signed word w from the 24-bit value hi:lo.
Two<u8, u16> sub24(u8 hi, u16 lo, u16 w) {
	u8 borrow = 0x0;
	if (lo < w) {
		borrow = 1;
	}
	return {(u8)((u8)(hi - signByte(w)) - borrow), (u16)(lo - w)};
}

// quarter divides a turned speed by 4, keeping a small positive one at 1.
u16 quarter(u16 v) {
	u16 q = (u16)((s16)((s16)(v) >> 2));
	if ((q == 0) && ((v & 3) != 0)) {
		q = 1;
	}
	return q;
}

// mulFixed multiplies the speed d by the sine or cosine f.
u16 mulFixed(u16 d, Fixed f) {
	u16 r{};
	if (f.mag == 1) {
		// the quarter-turn value: whole
		r = (u16)(d << 1);
	} else {
		u8 sign = f.sign;
		if ((s16)(d) < 0) {
			d = (u16)-d;
			sign = (u8)~sign;
		}
		// the 32-bit product, scaled down by 8000h
		r = (u16)((((u32)(f.mag) * (u32)(d)) >> 15));
		f.sign = sign;
	}
	if ((f.sign & 0x80) != 0) {
		return (u16)-r;
	}
	return r;
}

// sine reads the quarter-wave table for an angle (100h per turn); the
// sign is the caller's, from the angle's top bit.
Fixed Ball::sine(u8 angle) {
	Fixed f = Fixed{0, angle};
	u8 i = (angle & 0x3F);
	if ((angle & 0x40) != 0) {
		if (i == 0) {
			f.mag = 1;
			return f;
		}
		i = (u8)(0x40 - i);
	}
	u16 seg = rw((u16)(V::sineTable + 2));
	u16 off = rw(V::sineTable);
	f.mag = c.RW(seg, (u16)(off + (u16)((u16)(i) * 2)));
	return f;
}

void Ball::putFixed(u16 at, Fixed f) {
	ww(at, f.mag);
	wb((u16)(at + 2), f.sign);
}

// bounceParams loads the surface's bounce parameters for the cell kind
// that was hit and works out the flipper surface speed or the kicker hit.
void Ball::bounceParams() {
	ww(V::pushX, 0);
	ww(V::pushY, 0);
	u8 kind = rb(V::cellKind);
	wb(V::lastHitKind, kind);
	u16 k = (u16)((kind & 0xF));
	if (k > 0) {
		k--;
		// kinds 0 and 1 share the first entry
	}
	for (u16 i = 0x0; i < 5; i++) {
		ww((u16)(V::bounceParam + (u16)(2 * i)), rw((u16)((u16)(V::surfaceParams + (u16)(k * 10)) + (u16)(2 * i))));
	}
	c.DI = (u16)(V::bounceParam + 10);
	switch (kind) {
	case 1:
	{
		flipperPush(V::leftFlipper, V::leftPivot, false);
		return;
	} break;
	case 2:
	{
		flipperPush(V::rightFlipper, V::rightPivot, true);
		return;
	} break;
	}
	u16 rec{};
	switch (kind & 0xF0) {
	case 0x10:
	{
		rec = V::kickerA;
	} break;
	case 0x20:
	{
		rec = V::kickerB;
	} break;
	default:
	{
		return;
	} break;
	}
	if (rb(V::tilted) != 0) {
		return;
	}
	wb(V::kickerHit, 0xFF);
	ww(V::hitRecord, rec);
	u16 award = 0x0;
	{
		u8 n = rb((u16)(rec + 1));
		if (n != 0) {
			award = (u16)(rec + (u16)(n));
		}
	}
	ww(V::hitAward, award);
}

// flipperPush is the speed of the flipper surface at the hit point: the
// hit's offset from the pivot turned by 90 degrees, times the flipper's
// turning speed. Only hits on the blade side of the pivot count.
void Ball::flipperPush(u16 rec, u16 pivot, bool right) {
	u16 dx = (u16)(rw(V::hitX) - rw(pivot));
	if ((((s16)(dx) < 0)) != right) {
		return;
	}
	u16 speed = rw(rec);
	u16 dy = (u16)(rw(V::hitY) - rw((u16)(pivot + 2)));
	u16 py = (u16)(speed * dx);
	u16 px = (u16)(speed * dy);
	// the low words of the signed products
	if (right) {
		px = (u16)-px;
	} else {
		py = (u16)-py;
	}
	ww(V::pushY, py);
	ww(V::pushX, px);
}

// ballBounce bounces the ball off the surface it hit: it puts the ball back
// on the pixel edge of the axis that hit (CH bit 0: 0 for x, 1 for y),
// turns the speed into the surface's frame, reflects the part across the
// surface with the surface's losses and the kicker's push, applies the
// friction and spin along it, and turns it back.
void Ball::ballBounce() {
	u16 cx = c.CX;
	u16 pos = V::ballX;
	u16 dir = V::dirX;
	if ((c.CH() & 1) != 0) {
		pos = V::ballY;
		dir = V::dirY;
	}
	u8 edge = (u8)~(u8)((s8)((s8)(rb(dir)) >> 1));
	// the near edge of the pixel: 0FFh moving forward, 0 back
	ww(pos, ((rw(pos) & 0xFC00) | (u16)(edge)));
	bounceParams();
	c.ES = rw((u16)(V::sineTable + 2));
	u8 a = (u8)((u8)~rb(V::surfaceAngle) + 0x40);
	Fixed cos = sine((u8)(a + 0x40));
	Fixed sin = sine(a);
	putFixed(V::rotCos, cos);
	putFixed(V::rotSin, sin);
	u16 dx = rw(V::ballDX);
	auto r1 = add24(signByte(dx), dx, rw(V::pushX));
	auto hi = r1.a;
	auto vx = r1.b;
	vx = clamp(hi, vx);
	u16 dy = rw(V::ballDY);
	auto r2 = add24(signByte(dy), dy, rw(V::pushY));
	hi = r2.a;
	auto vy = r2.b;
	auto r3 = add24(hi, vy, rw(V::biasY));
	hi = r3.a;
	vy = r3.b;
	vy = clamp(hi, vy);
	u16 along = (u16)(mulFixed(vy, cos) + mulFixed(vx, sin));
	u16 across = (u16)(mulFixed(vy, sin) - mulFixed(vx, cos));
	if ((s16)(across) >= 0) {
		// moving away from the surface
		ww(V::hitAward, 0);
		wb(V::kickerHit, 0);
		ww(V::hitRecord, 0);
		c.CX = cx;
		return;
	}
	ww(V::along, along);
	auto p = [&](u16 i) -> u16 {
		return rw((u16)(V::bounceParam + (u16)(2 * i)));
	};
	// a glancing or soft hit does not bounce
	u16 ratio = udivMem(along, across, 4);
	if (((s16)((u16)(ratio - p(4))) >= 0) || ((s16)((u16)(across - p(3))) >= 0)) {
		across = 0;
	}
	ww(V::kickBoost, 0);
	bool kicked = false;
	if ((across != 0) && (rb(V::kickerHit) != 0)) {
		u16 boost = 0xE4A8;
		bool weak = ((rb(V::cellKind) & 0xF) == 3);
		if (!weak || ((s16)((u16)(0xFC18 - across)) >= 0)) {
			if (weak) {
				boost = 0xF63C;
			}
			ww(V::kickBoost, boost);
			kicked = true;
		}
	}
	if (!kicked) {
		ww(V::hitAward, 0);
		wb(V::kickerHit, 0);
		ww(V::hitRecord, 0);
	}
	// reflect: the speed across loses 1/divisor of itself
	u16 n = (u16)(across + rw(V::kickBoost));
	bool neg = ((s16)(n) < 0);
	if (neg) {
		n = (u16)-n;
	}
	n -= udivMem(n, p(2), 8);
	if (neg) {
		n = (u16)-n;
	}
	across = n;
	// friction along the surface, weaker for soft hits
	u16 f0 = p(0);
	u16 f1 = p(1);
	if ((s16)((u16)(across - 0xFC01)) >= 0) {
		u16 k = (u16)(((u16)(((u16)-across) >> 6) & 0x3FF) + 1);
		f0 = (u16)(f0 * k);
		f1 = (u16)(f1 * k);
	}
	u16 slip = (u16)(rw(V::biasY) - rw(V::along));
	u16 spinIn = (u16)(rw(V::spin) + slip);
	ww(V::spin, (u16)(rw(V::spin) - sdivMem(spinIn, f1, 8)));
	along = (u16)(rw(V::along) + sdivMem(spinIn, f0, 8));
	along = sdivMem(along, 0x801, 0xB);
	// turn back and take the frame speeds off again
	u16 nx = (u16)(mulFixed(across, cos) + mulFixed(along, sin));
	u16 ny = (u16)(mulFixed(along, cos) - mulFixed(across, sin));
	auto r4 = sub24(signByte(quarter(ny)), quarter(ny), rw(V::pushY));
	hi = r4.a;
	vy = r4.b;
	auto r5 = sub24(hi, vy, rw(V::biasY));
	hi = r5.a;
	vy = r5.b;
	ww(V::ballDY, clamp(hi, vy));
	auto r6 = sub24(signByte(quarter(nx)), quarter(nx), rw(V::pushX));
	hi = r6.a;
	vx = r6.b;
	vx = clamp(hi, vx);
	if (vx == 0) {
		vx = 1;
	}
	ww(V::ballDX, vx);
	c.CX = cx;
}

// udivMem and sdivMem are the divisions with the original's side effect
// on div_count.
u16 Ball::udivMem(u16 n, u16 d, u8 shift) {
	wb(V::divCount, 1);
	return udiv(n, d, shift).q;
}

u16 Ball::sdivMem(u16 n, u16 d, u8 shift) {
	wb(V::divCount, 1);
	u16 q = udiv(n, d, shift).q;
	if ((((n ^ d)) & 0x8000) != 0) {
		q = (u16)-q;
	}
	return q;
}

