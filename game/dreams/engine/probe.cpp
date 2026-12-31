// Made from internal/port/probe.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

// ball_probe tests the pixel next to the ball (BX x, DX y) in one
// direction. AL holds the step code: bit 0 the axis (0 x, 1 y), bit 1 set
// to step against the ball's direction. CL collects the directions that
// are already blocked in this substep, as a mask: 1 x-, 2 x+, 4 y-, 8 y+
// (as the ball moves; see sideMask).
//
// Results, as the walk in ball_substep reads them:
//   - blocked before: CF and not ZF, position unchanged;
//   - hit: CF and ZF, position unchanged, surface_angle and cell_kind
//     describe the surface, the direction is added to CL;
//   - free: no CF, BX and DX are the new pixel.
// sideMask is the bit for a step: the sign of the step on its axis.
u8 sideMask(u8 code, u8 dir) {
	bool forward = ((code & 2) == 0);
	bool up = ((s8)(dir) < 0);
	// moving toward smaller x or y
	u8 m = 0x2;
	if (up == forward) {
		m = 1;
	}
	if ((code & 1) != 0) {
		m <<= 2;
	}
	return m;
}

// shapeHit tests the pixel (x, y) against one flipper frame shape at p:
// x0, y0 (words), width, kind (bytes), height (word), then for kinds
// without bit 7 a cumulative count per row, the x positions of the edge
// pixels of each row and their angles.
Three<u8, u8, bool> Ball::shapeHit(u16 p, u16 x, u16 y) {
	u8 kind{};
	u8 angle{};
	bool hit{};
	u16 xo = (u16)(x - rw(p));
	u16 yo = (u16)(y - rw((u16)(p + 2)));
	if (((((u16)(xo >> 8) != 0) || ((s16)(yo) < 0)) || ((u8)(xo) > rb((u16)(p + 4)))) || (yo >= rw((u16)(p + 6)))) {
		return {0, 0, false};
	}
	kind = rb((u16)(p + 5));
	wb(V::cellKind, kind);
	// even if the rows below miss
	if ((kind & 0x80) != 0) {
		// a solid box: straight up or down
		return {(kind & 0x3F), ((u8)((kind & 0x40) << 1) | 0x40), true};
	}
	u16 rows = (u16)(p + 6);
	u16 h = rw(rows);
	u16 base = (u16)((u16)(rows + 1) + (u16)(2 * h));
	u16 start = 0x0;
	if (yo != 0) {
		start = rw((u16)(rows + (u16)(2 * yo)));
	}
	u16 n = (u16)((u16)(rw((u16)((u16)(rows + (u16)(2 * yo)) + 2)) - start) - 1);
	if ((u16)(n >> 8) != 0) {
		return {0, 0, false};
	}
	int count = ((int)((u8)(n)) + 1);
	u16 list = (u16)((u16)(base + 1) + start);
	for (int i = 0; i < count; i++) {
		if (rb((u16)(list + (u16)(i))) == (u8)(xo)) {
			u16 total = rw((u16)(base - 1));
			return {0, rb((u16)((u16)(list + (u16)(i)) + total)), true};
		}
	}
	return {0, 0, false};
}

void Ball::ballProbe() {
	u16 x0 = c.BX;
	u16 y0 = c.DX;
	u8 code = c.AL();
	u8 flags = c.CL();
	wb(V::rotSin, 0);
	// counts the flipper shapes missed
	u16 x = x0;
	u16 y = y0;
	u8 mask{};
	if ((code & 1) == 0) {
		u8 dir = rb(V::dirX);
		u16 step = (u16)((s16)((s8)(dir)));
		if ((code & 2) == 0) {
			x += step;
		} else {
			x -= step;
		}
		mask = sideMask(code, dir);
	} else {
		u8 dir = rb(V::dirY);
		u16 step = (u16)((s16)((s8)(dir)));
		if ((code & 2) == 0) {
			y += step;
		} else {
			y -= step;
		}
		mask = sideMask(code, dir);
	}
	wb(V::surfaceAngle, mask);
	u16 cx = ((u16)((u16)(code) << 8) | (u16)(flags));
	c.SF = false;
	c.OF = false;
	if ((mask & flags) != 0) {
		c.AX = (u16)(code);
		c.BX = x0;
		c.DX = y0;
		c.CX = cx;
		{
			c.CF = true;
			c.ZF = false;
		}
		return;
	}
	c.SI = cx;
	ww(V::rotCos, x);
	ww(V::probeY, y);
	auto hit = [&](u8 angle) {
		wb(V::surfaceAngle, angle);
		c.AX = (u16)(code);
		c.BX = x0;
		c.DX = y0;
		c.CX = ((u16)((u16)(code) << 8) | (u16)((flags | mask)));
		{
			c.CF = true;
			c.ZF = true;
		}
	};
	auto free = [&]() {
		c.AX = (u16)(code);
		c.BX = x;
		c.DX = y;
		c.CX = cx;
		c.CF = false;
		c.ZF = (code == 0);
	};
	// the flippers, the right one mirrored
	for (u8 side = 0x1; side <= 2; side++) {
		u8 frame = rb(V::leftDrawn);
		u16 fx = x;
		if (side == 2) {
			frame = rb(V::rightDrawn);
			if (x > rw(V::mirrorWidth)) {
				break;
			}
			fx = (u16)(rw(V::mirrorWidth) - x);
		}
		u16 shape = rw((u16)(V::flipperShapes + (u16)(2 * (u16)(frame))));
		auto r1 = shapeHit(shape, fx, y);
		auto kind = r1.a;
		auto angle = r1.b;
		auto ok = r1.c;
		if (!ok) {
			wb(V::rotSin, (u8)(rb(V::rotSin) + 1));
			continue;
		}
		if ((rb((u16)(shape + 5)) & 0x80) != 0) {
			wb(V::cellKind, kind);
		} else {
			wb(V::cellKind, side);
			if (side == 2) {
				angle = (u8)-angle;
			}
		}
		hit(angle);
		return;
	}
	// the collision layer
	if ((u16)(y >> 8) >= 2) {
		wb(V::cellArm, 0xFF);
		free();
		return;
	}
	auto r2 = lookup(y, (u8)(x), ((x & 0x100) != 0));
	auto cl = r2.a;
	auto ok = r2.b;
	if (!ok) {
		wb(V::cellArm, 0xFF);
		free();
		return;
	}
	wb(V::cellKind, cl.kind);
	if (((cl.kind & 0xF) == 0xF) && !specialCell(cl.angle)) {
		free();
		return;
	}
	hit(cl.angle);
}

