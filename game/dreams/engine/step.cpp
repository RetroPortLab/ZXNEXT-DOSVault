// Made from internal/port/step.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

// pixelStep is how many whole pixels a 1/1024 pixel position crosses when
// speed is added to it, and in which direction (+1 or -1).
Two<u8, u8> pixelStep(u16 pos, u16 speed) {
	u8 n{};
	u8 dir{};
	s8 d = (s8)((s8)((u8)((u16)(((u16)((pos & 0x3FF) + speed)) >> 8))) >> 2);
	if (d < 0) {
		return {(u8)((s8)-d), 0xFF};
	}
	return {(u8)(d), 1};
}

// stepDeltas works out the pixels the ball crosses in x and y during this
// substep. Callers read AH:AL = y pixels:y direction and CH = the pixels
// of both axes together.
void Ball::stepDeltas() {
	wb(V::walk, 0);
	auto r1 = pixelStep(rw(V::ballX), rw(V::ballDX));
	auto nx = r1.a;
	auto dx = r1.b;
	auto r2 = pixelStep(rw(V::ballY), rw(V::ballDY));
	auto ny = r2.a;
	auto dy = r2.b;
	wb(V::stepX, nx);
	wb(V::dirX, dx);
	wb(V::stepY, ny);
	wb(V::dirY, dy);
	c.AX = ((u16)((u16)(ny) << 8) | (u16)(dy));
	c.CX = ((u16)((u16)((u8)(nx + ny)) << 8) | (c.CX & 0xFF));
}

