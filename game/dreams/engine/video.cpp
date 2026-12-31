// Made from internal/port/video.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

void Ball::register_(u16 port, u8 index, u8 value) {
	c.Out(port, index);
	c.Out((u16)(port + 1), value);
}

u8 Ball::changeRegister(u16 port, u8 index, u8 clearBits, u8 setBits) {
	c.Out(port, index);
	u8 value = ((c.In((u16)(port + 1)) & ~(clearBits)) | setBits);
	c.Out((u16)(port + 1), value);
	return value;
}

void Ball::planes(u8 mask, u8 read) {
	register_(seq, 2, mask);
	register_(graphics, 4, read);
}

void Ball::setVideoMode13() {
	c.AX = 0x13;
	c.Int(0x10);
	// Unchain the planes and use byte addressing.
	changeRegister(graphics, 5, 0x10, 0);
	changeRegister(graphics, 6, 2, 0);
	changeRegister(seq, 4, 8, 4);
	erasePlane();
	changeRegister(crtc, 0x14, 0x40, 0);
	c.AX = (u16)(changeRegister(crtc, 0x17, 0, 0x40));
	c.DX = (u16)(crtc + 1);
}

void Ball::erasePlane() {
	c.ES = videoRAM;
	for (int i = 0; i < 65536; i++) {
		c.WB(videoRAM, (u16)(i), 0);
	}
	c.AX = 0;
	c.DI = 0;
	c.CX = 0;
}

void Ball::clearVideoMemory() {
	for (u8 plane = 0; plane < 0x4; plane++) {
		planes((u8)(1 << plane), plane);
		erasePlane();
	}
	c.DX = 0x0410;
}

void Ball::setScreenStart() {
	c.CX = rw(V::screenStart);
	register_(crtc, 12, c.CH());
	register_(crtc, 13, c.CL());
	{
		c.AX = ((u16)((u16)(c.CL()) << 8) | 13);
		c.DX = crtc;
		c.IF = true;
	}
	waitVsync();
}

void Ball::setLineCompare() {
	waitVsync();
	u16 split = 0x160;
	if (rb(V::screenMode) == 2) {
		split = 326;
	}
	register_(crtc, 0x18, (u8)(split));
	// Overflow of the split line uses bits 4 and 6 of two other registers.
	u8 hi = (u8)((u16)(split >> 8));
	changeRegister(crtc, 7, 0x10, (u8)(((hi & 1)) << 4));
	u8 last = changeRegister(crtc, 9, 0x40, (u8)(((hi & 2)) << 5));
	c.AX = ((u16)((u16)(last) << 8) | 9);
	c.BX = 0x10;
	c.DX = crtc;
	c.SetCL(4);
}

// waitVsync yields exactly once. With the driver installed the timer
// callback releases the wait. Otherwise the VGA status port alternates
// between retrace and active display.
void Ball::waitVsync() {
	u16 addr = N_wait_vsync;
	c.Hook(addr);
	if (rb(V::soundDriverActive) != 0) {
		u16 ax = c.AX;
		u16 ds = c.DS;
		c.DS = DATA;
		wb(V::soundTick, 0);
		for (; rb(V::soundTick) == 0; ) {
			c.Hook((u16)(addr + 0x13));
		}
		c.AX = ax;
		c.DS = ds;
		return;
	}
	c.DX = 0x3da;
	for (; (c.In(c.DX) & 8) == 0; ) {
	}
	for (; (c.In(c.DX) & 8) != 0; ) {
	}
}

void Ball::waitFrameCount() {
	u16 ax = c.AX;
	u16 cx = c.CX;
	u16 dx = c.DX;
	for (c.CX = ax; ; ) {
		waitVsync();
		c.CX--;
		if (c.CX == 0) {
			break;
		}
	}
	c.AX = ax;
	c.CX = cx;
	c.DX = dx;
}

// drawPanelGlyph paints a 16-segment score panel glyph. Each plane has its
// own list of pixel offsets per segment. Skip spans already in that color.
void Ball::drawPanelGlyph() {
	changeRegister(graphics, 5, 3, 0);
	u16 glyph = 0x1AB8;
	if (c.DL() != ' ') {
		glyph += (u16)(16 * (u16)((u8)(c.DL() - 0x2f)));
	}
	u16 x = (u16)(4 * (u16)(rb(V::textColumn)));
	c.ES = videoRAM;
	u16 list = 0x1900;
	for (u8 plane = 0; plane < 0x4; plane++) {
		planes((u8)(1 << plane), plane);
		for (u16 i = 0; i < 0x10; i++) {
			u16 count = c.RW(LAMPS, list);
			list += 2;
			if (count == 0) {
				continue;
			}
			u8 color = c.RB(LAMPS, (u16)(glyph + i));
			if (c.RB(videoRAM, (u16)(x + c.RW(LAMPS, (u16)(list + 2)))) == color) {
				list += c.RW(LAMPS, list);
				continue;
			}
			list += 2;
			for (u16 n1 = 0, e2 = count; n1 < e2; n1++) {
				c.WB(videoRAM, (u16)(x + c.RW(LAMPS, list)), color);
				list += 2;
			}
		}
	}
}

void Ball::waitFrames(u16 n) {
	c.AX = n;
	call(N_wait_frames);
}

