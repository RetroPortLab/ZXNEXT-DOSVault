// Made from internal/port/substep.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

// ballSubstep moves the ball for one of the three substeps of a frame:
// both flippers sweep to their new frames (and may hit the ball), then the
// ball walks pixel by pixel, Bresenham-style, along its speed. Every step
// is probed; a hit is bounced (hit_dispatch), a blocked direction makes
// the ball slide along the other axis or stop on it. Finally the sub-pixel
// position follows the speed, the pixel position comes from the walk, and
// flippers_and_gravity runs.
void Ball::ballSubstep() {
	if (rb(V::ballHeld) != 0) {
		c.CF = false;
		c.ZF = false;
		return;
	}
	ww(V::hitAward, 0);
	wb(V::kickerHit, 0);
	ww(V::hitRecord, 0);
	stepDeltas();
	u8 total = c.CH();
	u8 cl = c.CL();
	u16 ax = c.AX;
	u16 x = (u16)((s16)((s16)(rw((u16)(V::ballX + 1))) >> 2));
	u16 y = (u16)((s16)((s16)(rw((u16)(V::ballY + 1))) >> 2));
	auto dispatch = [&](u8 ch, u8 cl) {
		c.BX = x;
		c.DX = y;
		c.CX = ((u16)((u16)(ch) << 8) | (u16)(cl));
		hitDispatch();
	};
	// the flippers
	c.CX = x;
	c.DX = y;
	c.BX = V::leftFrame;
	flipperSweep();
	bool flipperHit = false;
	u16 hitWord = rw(V::rotCos);
	if ((u8)(hitWord) != 0) {
		flipperHit = true;
		hitWord = ((hitWord & 0xFF00) | 1);
	} else {
		if (c.CX > rw(V::mirrorWidth)) {
			wb((u16)(V::rightFrame + 1), rb(V::rightFrame));
		} else {
			c.CX = (u16)(rw(V::mirrorWidth) - c.CX);
			c.BX = V::rightFrame;
			flipperSweep();
			c.CX = (u16)(rw(V::mirrorWidth) - c.CX);
			hitWord = rw(V::rotCos);
			if ((u8)(hitWord) != 0) {
				flipperHit = true;
				hitWord = ((u16)((u16)((u8)-(u8)((u16)(hitWord >> 8))) << 8) | 2);
			}
		}
	}
	x = c.CX;
	y = c.DX;
	c.AX = ((ax & 0xFF00) | (u16)(total));
	c.CX = ((u16)((u16)(total) << 8) | (u16)(cl));
	if (flipperHit) {
		ww(V::cellKind, hitWord);
		wb(V::rotSin, 0);
		wb(V::stepsLeft, total);
		dispatch(1, 0);
		if (rb(V::stepsLeft) != 0) {
			walkFrom(x, y);
		} else {
			c.BX = x;
			c.DX = y;
		}
	} else {
		if (total != 0) {
			wb(V::stepsLeft, total);
			c.CX &= 0xFF00;
			walkFrom(x, y);
		} else {
			c.BX = x;
			c.DX = y;
		}
	}
	finishSubstep();
}

// probe runs ball_probe for the step code from the pixel in BX, DX with
// the blocked-direction mask cl; it reports CF.
bool Ball::probe(u8 code, u8 cl) {
	c.AX = ((c.AX & 0xFF00) | (u16)(code));
	c.CX = ((c.CX & 0xFF00) | (u16)(cl));
	ballProbe();
	return c.CF;
}

// walkFrom walks the pixels left in steps_left from (x, y). walk_balance
// picks the axis of each step so that the steps follow the speed's slope.
// A surface is bounced off. A step into a direction already blocked in
// this substep tries the other axis first; when the ball can move neither
// way, it stops on one axis and keeps only the other axis's steps.
void Ball::walkFrom(u16 x, u16 y) {
	c.BX = x;
	c.DX = y;
	for (; ; ) {
		u8 w = rb(V::walk);
		u8 dx = (u8)(w + rb(V::stepX));
		if ((s8)(dx) < 0) {
			dx = (u8)-dx;
		}
		u8 dy = (u8)(w - rb(V::stepY));
		if ((s8)(dy) < 0) {
			dy = (u8)-dy;
		}
		u8 code = 0x1;
		if (dy < dx) {
			code = 0;
		}
		if (!probe(code, (c.CL() & 0x7F))) {
			freeStep(c.AL());
		} else {
			{
				u16 ox = c.BX;
				u16 oy = c.DX;
				if (c.ZF) {
					c.CX = ((u16)((u16)(c.AL()) << 8) | (c.CX & 0xFF));
					hitDispatch();
					c.BX = ox;
					c.DX = oy;
					if (rb(V::stepsLeft) == 0) {
						return;
					}
					continue;
				} else {
					{
						auto r1 = unblock(code, ox, oy);
						auto code = r1.a;
						auto moved = r1.b;
						if (moved) {
							slideStep(code);
						} else {
							stopAxis(code, ox, oy);
							if (rb(V::stepsLeft) == 0) {
								return;
							}
							continue;
						}
					}
				}
			}
		}
		if (rb(V::stepsLeft) == 0) {
			return;
		}
	}
}

// tryPair probes code from the current pixel, and from there the step
// code^flip that was blocked, without the blocked mask. It returns the
// code of the last probe and whether the ball got through both.
Two<u8, bool> Ball::tryPair(u8 code, u8 flip) {
	if (probe(code, c.CL())) {
		return {c.AL(), false};
	}
	u16 saved = c.CX;
	if (!probe((c.AL() ^ flip), 0)) {
		return {c.AL(), true};
	}
	c.CX = saved;
	return {(c.AL() ^ flip), false};
}

// unblock handles a step whose direction is already blocked: it tries the
// other axis and then the blocked step from there, then the other axis the
// opposite way. It returns the code to slide with and true, or the code to
// stop with and false.
Two<u8, bool> Ball::unblock(u8 code, u16 ox, u16 oy) {
	auto r2 = tryPair((code ^ 1), 1);
	auto got = r2.a;
	auto ok = r2.b;
	if (ok) {
		return {got, true};
	}
	u8 a = (got ^ 6);
	u8 step = rb(V::stepX);
	if ((a & 1) != 0) {
		step = rb(V::stepY);
	}
	if (step != 0) {
		return {a, false};
	}
	c.BX = ox;
	c.DX = oy;
	{
		auto r3 = tryPair(a, 3);
		got = r3.a;
		ok = r3.b;
	}
	if (ok) {
		return {got, true};
	}
	return {a, false};
}

// slideStep moves the balance for a step that got around a blocked one.
void Ball::slideStep(u8 code) {
	// the original tests the code shifted right by one: its bit 2, turned
	// over for a y step
	u16 p = V::stepX;
	bool back = (((u8)(code >> 2) & 1) != 0);
	if ((code & 1) != 0) {
		p = V::stepY;
		back = !back;
	}
	u8 w = rb(V::walk);
	if (back) {
		w -= rb(p);
	} else {
		w += rb(p);
	}
	wb(V::walk, w);
	freeStep(c.AL());
}

// freeStep moves the balance for a step on the axis of code and counts
// it.
void Ball::freeStep(u8 code) {
	c.CX = ((u16)((u16)(code) << 8) | (c.CX & 0xFF));
	if ((code & 1) != 0) {
		wb(V::walk, (u8)(rb(V::walk) + rb(V::stepX)));
	} else {
		wb(V::walk, (u8)(rb(V::walk) - rb(V::stepY)));
	}
	if ((c.CL() & 0x80) != 0) {
		// an object hit while passing (not reached in PD/PD2)
		u16 y = c.DX;
		c.BX = V::stepY;
		if ((code & 1) != 0) {
			c.BX = V::stepX;
		}
		hitDispatch();
		c.DX = y;
	}
	c.CX &= 0xFF00;
	wb(V::stepsLeft, (u8)(rb(V::stepsLeft) - 1));
}

// stopAxis stops the ball on the axis of code at (ox, oy): that axis's
// steps are dropped and the balance restarts.
void Ball::stopAxis(u8 code, u16 ox, u16 oy) {
	c.BX = ox;
	c.DX = oy;
	wb(V::walk, 0);
	u8 keep = rb(V::stepX);
	if ((code & 1) == 0) {
		wb(V::stepY, 0);
	} else {
		wb(V::stepX, 0);
		keep = rb(V::stepY);
	}
	if (rb(V::stepsLeft) >= keep) {
		wb(V::stepsLeft, keep);
	}
}

// finishSubstep adds the speed to the sub-pixel position, takes the pixel
// position from the walk (BX, DX) and runs flippers_and_gravity.
void Ball::finishSubstep() {
	{
		struct Row4 { u16 pos; u16 speed; u16 pixel; };
		const Row4 list4[] = {{V::ballX, V::ballDX, c.BX}, {V::ballY, V::ballDY, c.DX}};
		for (int n5 = 0; n5 < COUNT(list4); n5++) {
			const auto a = list4[n5];
			ww(a.pos, (u16)(rw(a.pos) + rw(a.speed)));
			ww((u16)(a.pos + 1), ((u16)(a.pixel << 2) | (u16)((rb((u16)(a.pos + 1)) & 3))));
		}
	}
	flippersAndGravity();
}

