// Made from internal/port/sweep.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

// framePixel tests the ball pixel (x, y) against the flipper frame shape at
// p (layout in shapeHit). A pixel between the first and last edge pixel of
// its row is inside the blade; the result is the angle of the nearest edge
// pixel of that row. base is where the row lists start.
Three<u8, u16, bool> Ball::framePixel(u16 p, u16 x, u16 y) {
	u8 angle{};
	u16 base{};
	bool hit{};
	u16 xo = (u16)(x - rw(p));
	u16 yo = (u16)(y - rw((u16)(p + 2)));
	if (((((u16)(xo >> 8) != 0) || ((s16)(yo) < 0)) || ((u8)(xo) > rb((u16)(p + 4)))) || (yo >= rw((u16)(p + 6)))) {
		return {0, 0, false};
	}
	u16 rows = (u16)(p + 6);
	u16 h = rw(rows);
	base = (u16)((u16)(rows + 1) + (u16)(2 * h));
	u16 start = 0x0;
	if (yo != 0) {
		start = rw((u16)(rows + (u16)(2 * yo)));
	}
	u16 n = (u16)((u16)(rw((u16)((u16)(rows + (u16)(2 * yo)) + 2)) - start) - 1);
	if ((u16)(n >> 8) != 0) {
		return {0, 0, false};
	}
	u16 list = (u16)((u16)(base + 1) + start);
	u16 last = (u16)(list + n);
	if (((u8)(xo) < rb(list)) || (rb(last) < (u8)(xo))) {
		return {0, 0, false};
	}
	u16 best = 0x0;
	u8 dist = 0xFF;
	for (u16 i = 0x0; i <= (n & 0xFF); i++) {
		u8 d = (u8)(rb((u16)(list + i)) - (u8)(xo));
		if ((int)(rb((u16)(list + i))) < (int)((u8)(xo))) {
			d = (u8)-d;
		}
		if (d < dist) {
			best = i;
			dist = d;
		}
	}
	return {rb((u16)((u16)(list + best) + rw((u16)(base - 1)))), base, true};
}

// flipperSweep moves a flipper's collision frame (record at BX: target
// frame, drawn frame) one frame at a time toward its target, and pushes
// the ball pixel (CX, DX) out of every frame it passes through, one pixel
// at a time along the edge's angle. rot_cos is the hit flag (byte 1 on a
// hit, its second byte the last edge angle). CX and DX come back pushed
// out.
void Ball::flipperSweep() {
	u16 rec = c.BX;
	u16 x = c.CX;
	u16 y = c.DX;
	ww(V::rotCos, 0);
	for (; ; ) {
		u8 target = rb(rec);
		u8 drawn = rb((u16)(rec + 1));
		if (drawn == target) {
			break;
		}
		if (target < drawn) {
			drawn--;
		} else {
			drawn++;
		}
		wb((u16)(rec + 1), drawn);
		u16 shape = rw((u16)(V::flipperShapes + (u16)(2 * (u16)(drawn))));
		for (; ; ) {
			auto r1 = framePixel(shape, x, y);
			auto angle = r1.a;
			auto base = r1.b;
			auto hit = r1.c;
			if (!hit) {
				break;
			}
			c.DI = (u16)(base - 1);
			wb((u16)(V::rotCos + 1), angle);
			u8 a = (u8)(angle - 0x20);
			u16 step = 0xFFFF;
			if ((a & 0x80) != 0) {
				step = 1;
			}
			if ((a & 0x40) == 0) {
				x += step;
			} else {
				y += step;
			}
			wb(V::rotCos, 1);
		}
	}
	c.BX = rec;
	c.CX = x;
	c.DX = y;
	c.AX = (u16)(rb(rec));
}

