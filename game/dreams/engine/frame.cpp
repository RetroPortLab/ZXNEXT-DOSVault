// Made from internal/port/frame.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

// ballFrame is one frame of the ball: the pause key, three substeps, then
// the ball's sprite record and playfield position from the physics state,
// and ball_lost once the ball is below the table.
void Ball::ballFrame() {
	// In the original P sets the state everywhere, but only play acts on it:
	// the plunger lane, the attract mode and a tilt run on and set their own
	// next state. The host reads the state, so with QuickServe it stays true.
	if (((rb((u16)(V::keyState + scanPause)) & pauseMask) != 0) && ((!QuickServe || (rw(V::gameState) == statePlaying)))) {
		ww(V::gameState, statePaused);
	}
	ww(V::hitAward, 0);
	wb(V::kickerHit, 0);
	ww(V::hitRecord, 0);
	for (int i = 0; i < 3; i++) {
		ballSubstep();
	}
	// the sprite record keeps the position and speed as 32-bit values in
	// 1/8192 pixel; the screen position is the whole pixels of it
	u16 s = V::ballSprite;
	u16 bx{};
	{
		struct Row1 { u16 pos; u16 screen; };
		const Row1 list1[] = {{V::ballX, V::screenX}, {V::ballY, V::screenY}};
		for (int i = 0; i < COUNT(list1); i++) {
			const auto a = list1[i];
			u16 at = (u16)((u16)(s + 2) + (u16)(4 * (u16)(i)));
			u32 p = (((u32)(((int)((s16)(rw((u16)(a.pos + 1)))) >> 5)) << 16) | (u32)((u16)(rw(a.pos) << 3)));
			p -= 0xE000;
			ww(at, (u16)(p));
			ww((u16)(at + 2), (u16)((p >> 16)));
			ww(a.screen, (u16)((p >> 13)));
			bx = (((u16)(p) & 0x00FF) | (u16)((u16)((u8)((u8)((p >> 8)) << 3)) << 8));
		}
	}
	wb(V::spriteFlags, (rb(V::spriteFlags) | 2));
	u16 ax{};
	{
		const u16 list2[] = {V::ballDX, V::ballDY};
		for (int i = 0; i < COUNT(list2); i++) {
			const auto sp = list2[i];
			u16 at = (u16)((u16)(s + 0x12) + (u16)(4 * (u16)(i)));
			ww(at, (u16)(rw(sp) << 3));
			ax = (u16)((s16)((s16)((s8)(rb((u16)(sp + 1)))) >> 5));
			ww((u16)(at + 2), ax);
		}
	}
	if ((s16)(rw((u16)(s + 8))) >= lostBelow) {
		wb(V::ballLost, 0xFF);
	}
	c.SI = s;
	c.AX = ax;
	c.BX = bx;
	c.CX = ((c.CX & 0xFF00) | 5);
}

