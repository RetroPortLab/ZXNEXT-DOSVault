// Made from internal/port/playfield.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

void Ball::initLayerSprites() {
	u16 seg = rw((u16)(V::flipperDescriptor + 2));
	for (u16 at = rw(V::flipperDescriptor); ; ) {
		u16 size = c.RW(seg, at);
		if (size == 0) {
			break;
		}
		c.WW(seg, (u16)(at + 2), rw(V::layerColor));
		c.WW(seg, (u16)(at + 4), rw(c.SI));
		at += size;
		c.SI += 2;
	}
}

// PD has its own unlit palette. PD2 derives it from lit colors.
void Ball::prepareLampPalette() {
	if (!dreams2) {
		return;
	}
	u16 dst = rw(V::lampOffPalette);
	u16 src = rw(V::lampOnPalette);
	for (u16 i = 0; i < 0xC0; i++) {
		c.WB(LAMPS, (u16)(dst + i), (u8)(c.RB(LAMPS, (u16)(src + i)) >> 1));
	}
}

void Ball::initTableLamps() {
	u16 n = rw(V::paletteColors);
	for (u16 i = 0, e1 = n; i < e1; i++) {
		u16 lamp = (u16)(V::lampSprites + (u16)(38 * i));
		ww(lamp, 0);
		ww((u16)(lamp + 34), i);
	}
	u16 src = rw(V::lampOffPalette);
	for (u16 i = 0, e2 = (u16)(n * 3); i < e2; i++) {
		wb((u16)(V::lampPalette + i), c.RB(LAMPS, (u16)(src + i)));
	}
}

void Ball::tallVideoMode() {
	c.AX = 0x13;
	c.Int(0x10);
	register_(seq, 4, 6);
	register_(seq, 0, 1);
	c.Out(0x3c2, 0xa7);
	register_(seq, 0, 3);
	changeRegister(crtc, 0x11, 0xf8, 0);
	// The two table programs use the same unchained 320x350 mode.
	// Set the timing and addressing directly so DOS imports can use it
	// even when the source has only the standard 200-line mode.
	{
		struct Row3 { u8 index; u8 value; };
		const Row3 list3[] = {{0x00, 0x6b}, {0x01, 0x4f}, {0x02, 0x5a}, {0x03, 0x8e}, {0x04, 0x5b}, {0x05, 0x87}, {0x06, 0xbf}, {0x07, 0x1f}, {0x09, 0x40}, {0x10, 0x83}, {0x11, 0xa5}, {0x12, 0x5d}, {0x14, 0x0f}, {0x15, 0x63}, {0x16, 0xba}, {0x17, 0xe3}};
		for (int n4 = 0; n4 < COUNT(list3); n4++) {
			const auto reg = list3[n4];
			register_(crtc, reg.index, reg.value);
		}
	}
	c.Out(0x3c0, 0x30);
	c.Out(0x3c0, (c.In(0x3c1) | 0x20));
	{
		c.DF = false;
		c.IF = true;
	}
}

void Ball::splitPlayfield() {
	for (u8 plane = 0; plane < 0x4; plane++) {
		planes((u8)(1 << plane), 0);
		for (u16 i = 0, e5 = c.CX; i < e5; i++) {
			int src = (((int)(i) * 4) + (int)(plane));
			c.WB(videoRAM, (u16)(c.DI + i), c.RB((u16)(c.AX + (u16)((u16)((src >> 16)) * 0x1000)), (u16)(src)));
		}
	}
}

void Ball::initPlayfield() {
	register_(graphics, 5, 0);
	if (!dreams2) {
		c.CX = 768;
		fillPalette();
		clearVideoMemory();
		call(N_video_display_off);
		waitVsync();
	}
	if (rb(V::screenMode) == 2) {
		tallVideoMode();
	} else {
		setVideoMode13();
	}
	clearVideoMemory();
	c.CX = 768;
	fillPalette();
	setLineCompare();
	c.AX = rw(V::tableBuffer);
	c.DI = playfieldBase;
	c.CX = (u16)(planeStride * fieldHeight);
	splitPlayfield();
	c.AX = 0x36c;
	if (dreams2) {
		c.AX = 0x3e9;
	}
	allocMemory();
	if (c.CF) {
		fatalExit();
		return;
	}
	ww(V::flippersSeg, c.AX);
	if (!readResource(DATA, V::flippersPath, c.AX, 0)) {
		fatalExit();
		return;
	}
	for (u16 i = 0; i < 0x4; i++) {
		u8 flags = 0x3;
		if (i == 0) {
			flags = 2;
		}
		wb((u16)(V::spriteFlags + (u16)(32 * i)), flags);
	}
	buildFlipperSprites();
	c.BX = 0;
	c.SI = 32;
	setSpriteFrame();
	c.BX = 5;
	c.SI = 64;
	setSpriteFrame();
	c.DI = V::blankText;
	showText();
	ww(V::scrollSpeed, 0);
	ww(V::scrollSpeedHi, 0);
	ww(V::scrollPos, 0);
	ww(V::scrollPosHi, 50);
	scrollUpdate();
	spriteRects();
	{
		const u16 list6[] = {V::tableBuffer, V::flippersSeg};
		for (int n7 = 0; n7 < COUNT(list6); n7++) {
			const auto ptr = list6[n7];
			c.AX = rw(ptr);
			freeMemory();
			if (c.CF) {
				fatalExit();
				return;
			}
		}
	}
}

// Each of the ten flipper masks overlays the playfield at its own
// position. Encode the result as one run per row on each VGA plane.
void Ball::buildFlipperSprites() {
	u16 masks = rw(V::flippersSeg);
	u16 field = rw(V::tableBuffer);
	for (u16 i = 0; i < 0xA; i++) {
		u16 rec = (u16)(rw(V::spriteFrames) + (u16)(10 * i));
		u16 x = rw(rec);
		u16 y = rw((u16)(rec + 4));
		u16 mask = c.RW(masks, (u16)(2 * i));
		u16 width = c.RW(masks, mask);
		u16 height = (u16)(c.RB(masks, (u16)(mask + 2)));
		u16 left = (x & ~(3));
		u16 right = (((u16)((u16)(x + width) + 3)) & ~(3));
		u16 span = (u16)(right - left);
		for (u8 plane = 0; plane < 0x4; plane++) {
			planes((u8)(1 << plane), plane);
			u16 dst = (u16)(0xA820 + (u16)(i * frameStride));
			c.WB(videoRAM, dst, (u8)(height));
			dst++;
			for (u16 row = 0, e8 = height; row < e8; row++) {
				u16 start = dst;
				dst += 2;
				u8 skip{};
				u8 count{};
				for (u16 col = 0x0; col < span; col += 4) {
					// A transparent group of four occupies no space in the run.
					// Individual transparent pixels within a group retain the table.
					u8 px{};
					bool visible = false;
					for (u16 sub = 0; sub < 0x4; sub++) {
						u16 sx = (u16)((u16)((u16)(left + col) + sub) - x);
						if (sx >= width) {
							continue;
						}
						u8 color = c.RB(masks, (u16)((u16)((u16)(mask + 4) + (u16)(row * width)) + sx));
						if ((color > 0) && (color < 128)) {
							visible = true;
						}
						if (sub == (u16)(plane)) {
							px = color;
						}
					}
					if (!visible) {
						if (count == 0) {
							skip++;
						}
						continue;
					}
					if (px == 0) {
						int pos = ((((int)((u16)(y + row)) * 320) + (int)((u16)(left + col))) + (int)(plane));
						px = c.RB((u16)(field + (u16)((u16)((pos >> 16)) * 0x1000)), (u16)(pos));
					}
					c.WB(videoRAM, dst, (px & 127));
					dst++;
					count++;
				}
				c.WW(videoRAM, start, ((u16)(skip) | (u16)((u16)(count) << 8)));
			}
		}
		ww((u16)(rec + 2), left);
		ww((u16)(rec + 6), span);
		ww((u16)(rec + 8), height);
	}
}

