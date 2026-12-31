// Made from internal/port/roulette.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

// spinRoulette runs the roulette mode, one call a frame. The first call
// picks a random start entry; each step lights the next entry's light
// (only one is lit) and shows its text, with the steps slowing down,
// until the chase stops and fires the entry's trigger. It returns ZF
// set (from mode_done_flag) when done, clear (mode_busy_flag) while it
// runs.
void Ball::spinRoulette() {
	if (rb(V::rouletteRunning) == 0) {
		wb(V::rouletteRunning, 0xFF);
		c.BX = (rw(V::tickCounter) & 0x7F);
		c.SI = rw(V::rouletteList);
		c.DI = rw(V::rouletteRandom);
		c.DX = (u16)((u16)(rb((u16)(c.BX + c.DI))) * 6);
		c.SI += c.DX;
		ww(V::roulettePos, c.SI);
		ww(V::rouletteDelay, (u16)(0x0A >> 2));
		ww(V::rouletteSpeed, 0x0A);
		c.Sub8(rb(V::modeBusy), 0, false);
		return;
	}
	c.SetAL(rb(V::playerBit));
	for (c.SI = rw(V::rouletteList); ; c.SI += 6) {
		c.CX = rw((u16)(c.SI + 2));
		if ((s16)(c.CX) < 0) {
			break;
		}
		if (c.CX != 0) {
			c.BX = c.CX;
			wb((u16)(c.BX + 1), (rb((u16)(c.BX + 1)) & ~(c.AL())));
		}
	}
	c.SI = rw(V::rouletteList);
	for (; ; ) {
		c.DI = rw(V::roulettePos);
		c.CX = rw((u16)(c.DI + 2));
		if ((s16)(c.CX) < 0) {
			ww(V::roulettePos, c.SI);
			continue;
		}
		if (c.CX != 0) {
			c.BX = c.CX;
			wb((u16)(c.BX + 1), (rb((u16)(c.BX + 1)) | c.AL()));
		}
		break;
	}
	c.BP = V::rouletteText;
	{
		c.CX = rw((u16)(c.DI + 4));
		if (c.CX != 0) {
			c.BP = c.CX;
		}
	}
	u16 di = c.DI;
	c.DI = c.BP;
	showText();
	c.DI = di;
	u16 d = (u16)(rw(V::rouletteDelay) - 1);
	ww(V::rouletteDelay, d);
	if ((s16)(d) < 0) {
		u16 sp = (u16)(rw(V::rouletteSpeed) + 1);
		ww(V::rouletteSpeed, sp);
		c.AX = 0x32;
		if (rb(V::tableNumber) == 3) {
			c.AX = 0x40;
		}
		c.Sub16(sp, c.AX, false);
		if (!c.SF) {
			u16 di = c.DI;
			c.DI = rw(c.DI);
			fireTrigger();
			c.DI = di;
			wb(V::rouletteRunning, 0);
			c.Sub8(rb(V::modeDone), 0, false);
			return;
		}
		c.AX = sp;
		ww(V::rouletteDelay, (u16)(sp >> 2));
		c.DI += 6;
	}
	ww(V::roulettePos, c.DI);
	c.Sub8(rb(V::modeBusy), 0, false);
}

