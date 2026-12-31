// Made from internal/port/flippers.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

bool Ball::pressed(u16 key) {
	u16 k = rw(key);
	// scancode, mask
	return (rb((u16)(V::keyState + (u16)((u8)(k)))) & (u8)((u16)(k >> 8))) != 0;
}

// flippersAndGravity runs once per substep after the ball has moved:
// both flippers follow their keys, gravity is added and the spin decays.
void Ball::flippersAndGravity() {
	bool on = (rb(V::flippersOff) != 0xFF);
	flipperUpdate(V::leftFlipper, (on && pressed(V::keyLeft)));
	flipperUpdate(V::rightFlipper, (on && pressed(V::keyRight)));
	call(N_flipper_sprites);
	u16 gy = rw(V::gravityY);
	ww(V::ballDX, (u16)(rw(V::ballDX) + rw(V::gravityX)));
	ww(V::ballDY, (u16)(rw(V::ballDY) + gy));
	s16 spin = (s16)(rw(V::spin));
	c.DX = 0xFFFF;
	if (spin < 0) {
		c.DX = 1;
		spin++;
	} else {
		if (spin > 0) {
			spin--;
		}
	}
	ww(V::spin, (u16)(spin));
	c.AX = gy;
	c.BX = (u16)(spin);
}

// flipperUpdate turns the flipper whose record is at rec. Held flippers
// speed up toward the top, free ones fall back, and both stop at the ends.
void Ball::flipperUpdate(u16 rec, bool held) {
	s8 speed = (s8)(rb(rec));
	if (held) {
		if ((rb(V::leftDrawn) == 0) && (rb(V::rightDrawn) == 0)) {
			wb(V::effectRequest, 3);
			// flipper sound
			wb(V::flipperPressed, (rb(V::flipperPressed) | 0x80));
		}
		speed += flipperUp;
		if ((s8)(speed + 0x73) < 0) {
			// the original's byte test also catches a fast fall
			speed = flipperMaxUp;
		}
	} else {
		speed += flipperDown;
	}
	u16 angle = (u16)(rw((u16)(rec + 2)) - (u16)((s16)(speed)));
	ww(rec, (u16)((s16)(speed)));
	ww((u16)(rec + 2), angle);
	s16 frame = (s16)(sdiv(angle, flipperStep, 0));
	if (frame <= 0) {
		frame = 0;
		ww((u16)(rec + 2), flipperStep);
		ww(rec, 0);
	} else if (frame >= flipperFrames) {
		frame = flipperFrames;
		ww((u16)(rec + 2), (u16)(flipperStep * flipperFrames));
		ww(rec, 0);
	}
	wb((u16)(rec + 4), (u8)(frame));
	c.AX = 0;
	c.BX = (u16)(rec + 2);
	c.CX = (u16)(frame);
	c.DX = (u16)(0x10000 - flipperStep);
}

// flipperSprites maps 17 collision poses to five pictures per side.
void Ball::flipperSprites() {
	{
		const u16 list1[] = {V::leftFlipper, V::rightFlipper};
		for (int n2 = 0; n2 < COUNT(list1); n2++) {
			const auto rec = list1[n2];
			ww((u16)(rec + 6), rw((u16)(rec + 2)));
		}
	}
	{
		u16 t3 = 0x20;
		u16 t4 = (u16)((u8)(rb(V::leftDrawn) >> 2));
		c.SI = t3;
		c.BX = t4;
	}
	setSpriteFrame();
	{
		u16 t5 = 0x40;
		u16 t6 = (u16)(5 + (u16)((u8)(rb(V::rightDrawn) >> 2)));
		c.SI = t5;
		c.BX = t6;
	}
	setSpriteFrame();
}

void Ball::setSpriteFrame() {
	u16 slot = (u16)(V::spriteFlags + c.SI);
	c.DI = (u16)((u16)(c.BL()) << 8);
	c.AX = (u16)(spriteBase + (u16)(frameStride * (u16)(c.BL())));
	if (rw((u16)(slot + 12)) == c.AX) {
		return;
	}
	ww((u16)(slot + 12), c.AX);
	wb(slot, (rb(slot) | 2));
	c.DI = (u16)(rw(V::spriteFrames) + (u16)(10 * c.BX));
	for (u16 off = 0x2; off <= 8; off += 2) {
		c.AX = rw((u16)(c.DI + off));
		ww((u16)(slot + off), c.AX);
	}
}

// Each collision pose starts with a length that includes the length
// word itself. The collision tests want pointers to the following spans.
void Ball::indexFlipperShapes() {
	u16 desc = V::flipperDescriptor;
	{
		u16 t7 = rw((u16)(desc + 2));
		u16 t8 = rw(desc);
		c.ES = t7;
		c.BX = t8;
	}
	c.AX = c.ES;
	for (u16 i = 0; i < 0x11; i++) {
		c.CX = rw(c.BX);
		ww((u16)(V::flipperShapes + (u16)(2 * i)), (u16)(c.BX + 2));
		c.BX += c.CX;
	}
}

