// Made from internal/port/palette.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

// lampColor copies the lit (on) or unlit color of the lamp of palette
// record SI (+22h lamp index) into the lamp palette. Registers are kept,
// flags are those of the original's test of the record's flag 10h.
void Ball::lampColor(bool on) {
	c.Logic16((rw(c.SI) & 0x10));
	u16 i = (u16)(rw((u16)(c.SI + 0x22)) * 3);
	u16 pal = rw(V::lampOffPalette);
	if (on) {
		pal = rw(V::lampOnPalette);
	}
	u16 src = (u16)(pal + i);
	u16 dst = (u16)(V::lampPalette + i);
	ww(dst, c.RW(LAMPS, src));
	wb((u16)(dst + 2), c.RB(LAMPS, (u16)(src + 2)));
}

// resetLocks empties the lock holes and switches their lights' lock
// bits (2 and 4) off.
void Ball::resetLocks() {
	for (c.SI = rw(V::lockHoles); (s16)(rw(c.SI)) >= 0; c.SI += 6) {
		ww((u16)(c.SI + 4), 0);
		{
			c.AX = rw((u16)(c.SI + 2));
			if (c.AX != 0) {
				c.DI = c.AX;
				wb(c.DI, (rb(c.DI) & 0xEB));
			}
		}
	}
}

void Ball::writeColors(u16 seg, u16 off, u16 count) {
	for (int n1 = 0, e2 = ((int)(count) * 3); n1 < e2; n1++) {
		c.Out(0x3c9, c.RB(seg, off));
		off++;
	}
}

void Ball::flushPalette() {
	c.Out(0x3c8, 64);
	writeColors(DATA, V::lampPalette, rw(V::paletteColors));
}

void Ball::fillPalette() {
	u16 dx = c.DX;
	waitVsync();
	c.DX = dx;
	c.Out(0x3c8, 0);
	for (u16 n3 = 0, e4 = c.CX; n3 < e4; n3++) {
		c.Out(0x3c9, 0);
	}
}

// The upper half of the DAC holds two copies of the playfield colors.
// The last two entries belong to the score panel.
void Ball::setPalette() {
	u16 dx = c.DX;
	waitVsync();
	c.DX = dx;
	if (dreams2) {
		c.Out(0x3c8, 0);
		writeColors(c.ES, c.SI, 256);
		c.SI += (u16)(256 * 3);
		return;
	}
	u16 count = (u16)(64 + rw(V::paletteColors));
	c.BP = (u16)(128 - count);
	c.Out(0x3c8, 0);
	writeColors(c.ES, c.SI, count);
	for (int n5 = 0, e6 = ((int)(c.BP) * 3); n5 < e6; n5++) {
		c.Out(0x3c9, 0);
	}
	writeColors(c.ES, c.SI, 64);
	writeColors(c.ES, c.SI, 64);
	c.SI += (u16)(64 * 3);
	Arr<u8, 6> panel = Arr<u8, 6>{{20, 10, 5, 60, 30, 15}};
	if (rb(V::paletteMode) == 1) {
		panel = Arr<u8, 6>{{16, 16, 16, 63, 63, 63}};
	}
	c.Out(0x3c8, 254);
	{
		for (int n7 = 0; n7 < COUNT(panel); n7++) {
			const auto v = panel[n7];
			c.Out(0x3c9, v);
		}
	}
}

// Monochrome mode truncates each channel twice before adding the
// weighted contributions. A single rounded luminance differs visibly.
void Ball::loadLampPalette() {
	if (rb(V::paletteMode) != 1) {
		return;
	}
	auto gray = [&](u16 off, u16 n) {
		for (u16 n108 = 0, e109 = n; n108 < e109; n108++) {
			int y{};
			{
				const int list110[] = {30, 59, 11};
				for (int i = 0; i < COUNT(list110); i++) {
					const auto w = list110[i];
					int channel = (int)(c.RB(LAMPS, (u16)(off + (u16)(i))));
					y += (((((channel * 64) / 100)) * w) / 64);
				}
			}
			for (u16 i = 0; i < 0x3; i++) {
				c.WB(LAMPS, (u16)(off + i), (u8)(y));
			}
			off += 3;
		}
	};
	u16 n = rw(V::paletteColors);
	gray(rw(V::lampOnPalette), n);
	gray(rw(V::lampOffPalette), n);
	gray(rw(V::tablePaletteOffset), 64);
}

