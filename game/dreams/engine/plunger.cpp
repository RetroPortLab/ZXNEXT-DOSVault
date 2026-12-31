// Made from internal/port/plunger.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

// plungerUpdate pulls the plunger while its key is down (up to 20h
// frames, the sprite moving down 1000h/65536 per frame) and lets it go
// when released (sound 7): a ball in the lane gets the pull times 8 as
// upward speed. The plunger's draw record follows the sprite.
void Ball::plungerUpdate() {
	c.SI = V::plungerSprite;
	c.DI = V::ballSprite;
	if ((Host != nil) && Host->Pulling) {
		holdPlunger(Host->Pull);
	} else {
		if (keyDown(V::keyPlunger)) {
			if ((s16)(rw(V::plungerPull)) < 0x20) {
				u32 lo = ((u32)(rw((u16)(c.SI + 6))) + 0x1000);
				ww((u16)(c.SI + 6), (u16)(lo));
				wb((u16)(c.SI + 8), (u8)(rb((u16)(c.SI + 8)) + (u8)((lo >> 16))));
				ww(V::plungerPull, (u16)(rw(V::plungerPull) + 1));
			}
		} else {
			c.AX = rw(V::plungerPull);
			ww(V::plungerPull, 0);
			if (c.AX == 0) {
				return;
			}
			wb(V::effectRequest, 7);
			c.SetCL(4);
			c.AX <<= 4;
			u16 w = rw((u16)(c.SI + 7));
			ww((u16)(c.SI + 7), (u16)(w - c.AX));
			wb((u16)(c.SI + 9), (u8)(rb((u16)(c.SI + 9)) - (u8)(bit((w < c.AX)))));
			c.DX = (u16)(rw(V::startXHi) - 1);
			if ((s16)(rw((u16)(c.DI + 4))) >= (s16)(c.DX)) {
				c.DX = rw(V::startYHi);
				if ((s16)(rw((u16)(c.DI + 8))) >= (s16)(c.DX)) {
					c.SetCL(3);
					c.AX <<= 3;
					ww(V::ballDY, (u16)(rw(V::ballDY) - c.AX));
				}
			}
		}
	}
	auto r1 = pixels(rw((u16)(c.SI + 8)), rw((u16)(c.SI + 6)));
	c.AX = r1.a;
	c.BX = r1.b;
	ww((u16)(V::plungerDraw + 4), c.AX);
	auto r2 = pixels(rw((u16)(c.SI + 4)), rw((u16)(c.SI + 2)));
	c.AX = r2.a;
	c.BX = r2.b;
	ww((u16)(V::plungerDraw + 2), c.AX);
	wb(V::plungerDraw, (rb(V::plungerDraw) | 3));
}

// holdPlunger puts the plunger where a finger holds it, as many frames'
// pull of the key as target.
void Ball::holdPlunger(u16 target) {
	target = min<u16>(target, 0x20);
	u32 at = (((u32)(rb((u16)(V::plungerSprite + 8))) << 16) | (u32)(rw((u16)(V::plungerSprite + 6))));
	at += ((((u32)(target) - (u32)(rw(V::plungerPull)))) * 0x1000);
	ww((u16)(V::plungerSprite + 6), (u16)(at));
	wb((u16)(V::plungerSprite + 8), (u8)((at >> 16)));
	ww(V::plungerPull, target);
}

// pixels turns a sprite coordinate (hi word, and the fraction in the lo
// word's top byte) into pixels: the top 3 bits of the fraction shift
// into hi. It also returns BX as the original's shifts leave it.
Two<u16, u16> pixels(u16 hi, u16 lo) {
	u16 ax{};
	u16 bx{};
	u8 bh = (u8)((u16)(lo >> 8));
	return {((u16)(hi << 3) | (u16)((u8)(bh >> 5))), ((u16)((u16)((u8)(bh << 3)) << 8) | (lo & 0xFF))};
}

