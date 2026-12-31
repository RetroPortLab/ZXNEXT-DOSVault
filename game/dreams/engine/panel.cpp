// Made from internal/port/panel.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

// updateScorePanel writes the numbers into the panel texts: player and
// ball, the score just awarded into the texts that show it, the hold
// pool, the bonus multiplier, and on table 0 a counter of the player.
//
// The bonus multiplier goes through daa, so the flags the digit loop
// leaves are kept as the original leaves them.
void Ball::updateScorePanel() {
	c.BX = rw(V::ballText);
	c.SetAL((u8)(rb(V::playerNumber) + '1'));
	wb((u16)(c.BX + 8), c.AL());
	c.SetAL((u8)((u8)(3 - rb(V::ballsLeft)) + '1'));
	wb((u16)(c.BX + 0x12), c.AL());
	{
		const u16 list1[] = {V::scoreTexts[0], V::scoreTexts[1], V::scoreTexts[2]};
		for (int n2 = 0; n2 < COUNT(list1); n2++) {
			const auto t = list1[n2];
			bcdText(V::shownScore, (u16)(rw(t) + 0x13));
		}
	}
	bcdText(V::holdPool, (u16)(rw(V::holdMessage) + 0x13));
	c.Logic8((rb(V::tableNumber) & 2));
	if ((rb(V::tableNumber) & 2) != 0) {
		bcdText(V::shownScore, (u16)(rw(V::scoreTexts[3]) + 0x13));
	}
	c.BX = rw(V::bonusText);
	c.SetAL(rb(V::bonusMultiplier));
	c.Daa();
	u8 hi = (u8)((u8)(c.AL() >> 4) + '0');
	u8 lo = (u8)((c.AL() & 0x0F) + '0');
	if (hi == '0') {
		hi = ' ';
	}
	c.SetAL(lo);
	c.SetDL(hi);
	wb((u16)(c.BX + 0x0B), lo);
	wb((u16)(c.BX + 0x0A), hi);
	if (rb(V::tableNumber) != 0) {
		return;
	}
	c.BX = V::counterText;
	c.SI = rw(V::playerRecord);
	u8 n = rb((u16)(c.SI + 0x10));
	c.SetAL((u8)((u8)(n >> 4) + '0'));
	c.SetDL((u8)((n & 0x0F) + '0'));
	wb((u16)(c.BX + 5), c.AL());
	wb((u16)(c.BX + 6), c.DL());
}

// bcdText writes the 4 BCD bytes at si (low byte first) as 8 digits
// ending at di, leaving the registers and flags of the original loop.
void Ball::bcdText(u16 si, u16 di) {
	c.SI = si;
	c.DI = di;
	for (c.CX = 4; c.CX != 0; c.CX--) {
		u8 n = rb(c.SI);
		c.SI++;
		c.SetAL((u8)((u8)(n >> 4) + '0'));
		c.SetDL(c.Add8((n & 0x0F), '0', false));
		wb(c.DI, c.DL());
		c.DI--;
		wb(c.DI, c.AL());
		c.DI = c.Dec16(c.DI);
	}
}

