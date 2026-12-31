// Made from internal/port/cells.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

// lookup finds the cell at x in row y of the list chosen by second, and
// leaves the registers the original's callers read.
Two<Cell, bool> Ball::lookup(u16 y, u8 x, bool second) {
	u16 seg = CELLS;
	u16 row = (u16)(y * 4);
	u16 off = c.RW(seg, row);
	u8 n = c.RB(seg, (u16)(row + 2));
	u16 dx = off;
	if (second) {
		u8 n1 = c.RB(seg, (u16)(row + 3));
		off += (u16)((u16)(n) + (u16)(2 * (u16)(n1)));
		n = n1;
		dx = (u16)(n1);
	}
	c.CF = false;
	c.SF = false;
	c.OF = false;
	if (n == 0) {
		c.AX = (u16)(n);
		c.BX = off;
		c.DX = dx;
		c.CX = (c.CX & 0xFF);
		{
			c.ZF = true;
			c.PF = true;
		}
		return {Cell{}, false};
	}
	for (u16 i = 0x0; i < (u16)(n); i++) {
		if (c.RB(seg, (u16)(off + i)) == x) {
			u16 at = (u16)((u16)(off + i) - (u16)(2 * (u16)(n)));
			Cell found = Cell{(c.RB(seg, at) & 0x7F), c.RB(seg, (u16)(at + (u16)(n)))};
			c.AX = (u16)(found.kind);
			c.BX = at;
			c.CX = ((u16)((u16)((u8)(n - (u8)(i))) << 8) | (u16)(x));
			c.DX = ((u16)((u16)(found.angle) << 8) | ((u16)((u8)-n) & 0xFF));
			{
				c.CF = true;
				c.ZF = (found.kind == 0);
			}
			c.PF = parity(found.kind);
			return {found, true};
		}
	}
	c.AX = (u16)((c.RB(seg, (u16)((u16)(off + (u16)(n)) - 1)) ^ x));
	c.BX = (u16)(off + (u16)(n));
	c.CX = (u16)(x);
	c.DX = ((dx & 0xFF00) | (u16)(n));
	{
		c.ZF = true;
		c.PF = true;
	}
	return {Cell{}, false};
}

void Ball::collisionLookup() {
	lookup(c.DX, c.CL(), ((c.CH() & 1) != 0));
}

bool parity(u8 v) {
	v ^= (u8)(v >> 4);
	v ^= (u8)(v >> 2);
	v ^= (u8)(v >> 1);
	return (v & 1) == 0;
}

// scanCollisionRun advances BX past the kinds, leaving the number of
// cells in AX. Empty runs have one marker and no angle or x arrays.
void Ball::scanCollisionRun() {
	u8 first = c.RB(c.ES, c.BX);
	c.SetCL((u8)(first + 1));
	c.BX++;
	if (first == 0xff) {
		c.AX = 0;
		return;
	}
	c.AX = 1;
	for (u8 kind = first; (kind & 0x80) == 0; ) {
		if (c.AX == 255) {
			fail("invalid collision run length");
		}
		kind = c.RB(c.ES, c.BX);
		c.BX++;
		c.AX++;
	}
}

// buildCollisionIndex switches to the selected layer and indexes both
// halves of each row. The first pointer skips the kinds and angles.
void Ball::buildCollisionIndex() {
	{
		u16 t1 = rw((u16)(c.BX + 2));
		u16 t2 = rw(c.BX);
		c.ES = t1;
		c.BX = t2;
	}
	for (u16 row = 0; row < 0x200; row++) {
		u16 dst = (u16)(4 * row);
		scanCollisionRun();
		c.WW(c.ES, dst, (u16)(c.BX + c.AX));
		c.WB(c.ES, (u16)(dst + 2), c.AL());
		c.BX += (u16)(2 * c.AX);
		scanCollisionRun();
		c.WB(c.ES, (u16)(dst + 3), c.AL());
		c.BX += (u16)(2 * c.AX);
	}
}

