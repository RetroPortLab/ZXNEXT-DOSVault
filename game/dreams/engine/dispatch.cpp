// Made from internal/port/dispatch.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

// hitDispatch keeps the hit point (BX, DX) and runs the handler for the
// kind of the surface that was hit, from hit_handlers (kinds 0-7 by their
// low nibble; others have none). Both programs have bounce_and_restep in
// every slot.
void Ball::hitDispatch() {
	ww(V::hitX, c.BX);
	ww(V::hitY, c.DX);
	u16 k = (u16)((rb(V::cellKind) & 0xF));
	if (k >= 8) {
		c.BX = k;
		return;
	}
	u16 h = rw((u16)(V::hitHandlers + (u16)(2 * k)));
	c.BX = h;
	if (h == N_bounce_and_restep) {
		bounceAndRestep();
		return;
	}
	c.Push(0);
	c.Call(h);
	if (c.Resume(0)) {
		fail("physics: hit handler did not return");
	}
}

// bounceAndRestep bounces the ball and works out the pixels left in this
// substep for its new speed: no more than before.
void Ball::bounceAndRestep() {
	u8 cl = c.CL();
	ballBounce();
	stepDeltas();
	c.CX = ((c.CX & 0xFF00) | (u16)(cl));
	u8 left = min<u8>(rb(V::stepsLeft), c.CH());
	wb(V::stepsLeft, left);
	c.AX = ((c.AX & 0xFF00) | (u16)(left));
}

