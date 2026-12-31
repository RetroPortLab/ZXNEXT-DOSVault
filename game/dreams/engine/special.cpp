// Made from internal/port/special.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

// Cells whose kind has low nibble F are not walls.
// specialCell decides whether the ball passes a special cell (kind in
// cell_kind, angle byte in angle, step direction mask in surface_angle);
// it reports true when the cell stops the ball like a wall.
//
// Kind 0Fh is a one-way gate: while armed it lets the ball through only
// in the direction the angle byte allows, otherwise it is a wall of kind
// 6. Passing disarms it until the ball touches no cell at all.
// Kind 1Fh is an event cell: while armed, its angle byte is a table event,
// run at once for the layer and gravity events and left in pending_event
// for the others; it disarms the same way. Other kinds pass.
bool Ball::specialCell(u8 angle) {
	u8 arm = rb(V::cellArm);
	switch (rb(V::cellKind) & 0xF0) {
	case 0x00:
	{
		if ((arm & armGate) == 0) {
			return false;
		}
		wb(V::cellKind, 6);
		u8 mask = rb(V::surfaceAngle);
		u8 side = ((u8)(mask >> 1) | (u8)(mask << 7));
		// ror 1: x steps
		if (mask >= 3) {
			// y steps: ror 3, against the angle turned a quarter
			side = ((u8)(mask >> 3) | (u8)(mask << 5));
			angle -= 0x40;
		}
		if ((((side ^ angle)) & 0x80) == 0) {
			return true;
		}
		wb(V::cellArm, (arm & ~(armGate)));
	} break;
	case 0x10:
	{
		if ((arm & armEvent) == 0) {
			return false;
		}
		u8 ev = tableLayerEvent(angle);
		wb(V::cellArm, (rb(V::cellArm) & ~(armEvent)));
		wb(V::pendingEvent, ev);
	} break;
	}
	return false;
}

// tableLayerEvent runs the events an event cell handles itself and
// returns FFh for them; any other event number comes back unchanged.
// FC/FB: gravity along the table 10h/9. FE/FD: the ball goes onto the
// upper (TBLDETHI) or lower (TBLDETLO) collision layer, with its object
// lists.
u8 Ball::tableLayerEvent(u8 ev) {
	switch (ev) {
	case 0xFC:
	{
		ww(V::gravityY, 0x10);
	} break;
	case 0xFB:
	{
		ww(V::gravityY, 9);
	} break;
	case 0xFE:
	case 0xFD:
	{
		const u16 * from = V::rectsHi;
		u16 layer = V::layerHi;
		u8 detail = 0xFF;
		if (ev == 0xFD) {
			from = V::rectsLo;
			layer = V::layerLo;
			detail = 0x80;
		}
		{
			for (int i = 0; i < COUNT(V::rects); i++) {
				ww(V::rects[i], rw(from[i]));
			}
		}
		u16 bx = c.BX;
		c.BX = layer;
		call(N_build_collision_index);
		c.BX = bx;
		wb(V::detailLayer, detail);
	} break;
	default:
	{
		return ev;
	} break;
	}
	return 0xFF;
}

