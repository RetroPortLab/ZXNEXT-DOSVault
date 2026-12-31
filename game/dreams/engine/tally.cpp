// Made from internal/port/tally.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

// tallyBonus counts the bonus (player record +8) into the score on the
// panel, a step every few frames, running the frames itself; it returns
// with ZF set. It is not checked call by call (it runs frames), only
// through the dumps and its parts (tally_step, show_tally_score).
void Ball::tallyBonus() {
	ww(V::tallyTimer, 0x46);
	ww(V::tallyDigit, 0x0F);
	ww(V::multiballInterval, 4);
	for (u16 i = 0x0; i < 8; i += 2) {
		c.AX = rw((u16)(V::tallyUnitStart + i));
		ww((u16)(V::tallyUnit + i), c.AX);
	}
	c.BX = rw(V::playerRecord);
	for (u16 i = 0x0; i < 8; i += 2) {
		c.AX = rw((u16)((u16)(c.BX + 8) + i));
		ww((u16)(V::tallyScore + i), c.AX);
	}
	c.DI = rw(V::tallyMessage);
	showText();
	for (; ; ) {
		call(N_wait_vsync);
		// through the routine table, so the check compares each one
		call(N_show_tally_score);
		call(N_light_update);
		call(N_tally_step);
		if (c.AX != 0) {
			break;
		}
	}
	c.AX = 0x1E;
	call(N_wait_frames);
	showTallyScore();
	c.AX = 0x28;
	call(N_wait_frames);
	c.AX = 0;
	c.Logic16(0);
}

// tallyStep moves one unit of the bonus into the score every
// tally_timer frames (sound 11h). The unit starts at the lowest digit
// and moves a digit up once that digit of the bonus is counted out. AX
// is FFFFh when the bonus is all counted.
void Ball::tallyStep() {
	u16 t = (u16)(rw(V::tallyTimer) - 1);
	ww(V::tallyTimer, t);
	if (t != 0) {
		c.AX = 0;
		return;
	}
	c.AX = rw(V::multiballInterval);
	ww(V::tallyTimer, c.AX);
	c.BX = rw(V::playerRecord);
	c.SI = c.BX;
	c.DI = V::tallyScore;
	c.BP = V::tallyUnit;
	ww(V::tallyUnitPtr, c.BP);
	ww(V::tallyScorePtr, V::tallyScore);
	c.CX = (u16)(0x0F - rw(V::tallyDigit));
	c.DX = c.CX;
	c.CX >>= 1;
	u8 n = rb((u16)(V::tallyScore + c.CX));
	bool odd = ((c.DL() & 1) != 0);
	c.SetDL((u8)(c.DL() >> 1));
	if (odd) {
		n &= 0xF0;
	} else {
		n &= 0x0F;
	}
	wb(V::tallyNibble, n);
	if (n == 0) {
		tallyNextDigit();
		return;
	}
	wb(V::effectRequest, 0x11);
	u16 bx = c.BX;
	c.BX = rw(V::tallyUnitPtr);
	bool borrow = false;
	for (int i = 0; i < 6; i++) {
		c.SetAL(c.Sub8(rb(c.DI), rb(c.BX), borrow));
		c.Das();
		borrow = c.CF;
		wb(c.DI, c.AL());
		c.BX++;
		c.DI++;
	}
	ww(V::tallyUnitPtr, c.BX);
	c.BX = bx;
	bool carry = false;
	for (int i = 0; i < 6; i++) {
		c.SetAL(c.Add8(rb(c.SI), rb(c.BP), carry));
		c.Daa();
		carry = c.CF;
		wb(c.SI, c.AL());
		c.BP++;
		c.SI++;
	}
	c.AX = 0;
}

// tallyNextDigit moves the unit a digit up; the tally is done when no
// digit is left or the bonus is zero.
void Ball::tallyNextDigit() {
	u16 d = (u16)(rw(V::tallyDigit) - 1);
	ww(V::tallyDigit, d);
	if (d == 0) {
		c.AX = 0xFFFF;
		return;
	}
	for (int k = 0; k < 4; k++) {
		bool carry = false;
		for (u16 i = 0x0; i < 8; i += 2) {
			u16 w = rw((u16)(V::tallyUnit + i));
			ww((u16)(V::tallyUnit + i), ((u16)(w << 1) | bit(carry)));
			carry = ((w & 0x8000) != 0);
		}
		c.CF = carry;
	}
	for (u16 i = 0x0; i < 8; i += 2) {
		if (rw((u16)(V::tallyScore + i)) != 0) {
			c.AX = rw(V::multiballInterval);
			ww(V::tallyTimer, c.AX);
			c.AX = 0;
			return;
		}
	}
	c.AX = 0xFFFF;
}

u16 bit(bool b) {
	if (b) {
		return 1;
	}
	return 0;
}

