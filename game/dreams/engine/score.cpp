// Made from internal/port/score.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

// Scores are 6-byte packed BCD numbers, lowest byte first. A player record
// holds the score at +0 and a second total at +8; an award record holds
// the points for both at +4 and +0Ch.
// bcdAdd adds the BCD number at src to the one at dst and asks the score
// panel to show it.
void Ball::bcdAdd(u16 dst, u16 src) {
	bool carry = false;
	for (u16 i = 0x0; i < 6; i++) {
		c.AX = ((c.AX & 0xFF00) | (u16)(c.Add8(rb((u16)(dst + i)), rb((u16)(src + i)), carry)));
		c.Daa();
		wb((u16)(dst + i), c.AL());
		carry = c.CF;
	}
	ww(V::panelTimer, panelRefresh);
}

// awardHitScore pays the award of the last hit to the current player.
// While the ball is held for a stepped award (hold_award_interval set), it
// pays that award's record every interval instead, and on the last step
// releases the ball with sound 8.
void Ball::awardHitScore() {
	u16 rec{};
	{
		u16 interval = rw(V::holdInterval);
		if (interval != 0) {
			u16 n = (u16)(rw(V::holdCountdown) - 1);
			ww(V::holdCountdown, n);
			if (n != 0) {
				return;
			}
			rec = rw(V::holdRecord);
			c.BX = rec;
			c.AX = interval;
			ww(V::holdCountdown, interval);
			u16 steps = (u16)(rw(V::holdSteps) - 1);
			ww(V::holdSteps, steps);
			if (steps == 0) {
				wb(V::ballHeld, 0);
				ww(V::holdInterval, 0);
				wb(V::effectRequest, 8);
				return;
			}
		} else {
			rec = rw(V::hitAward);
			if (rec == 0) {
				return;
			}
			c.BX = rec;
		}
	}
	u16 player = rw(V::playerRecord);
	c.SI = player;
	c.BP = (u16)(rec + 0xC);
	c.DI = (u16)(player + 8);
	bcdAdd(c.DI, c.BP);
	c.BP = (u16)(rec + 4);
	c.DI = player;
	bcdAdd(c.DI, c.BP);
}

// bcdSub subtracts the 6 BCD bytes at BP from those at DI; SF tells
// whether it went below zero. It leaves AX 0, like the original.
void Ball::bcdSub() {
	bool borrow = false;
	for (u16 i = 0x0; i < 6; i++) {
		c.SetAL(c.Sub8(rb((u16)(c.DI + i)), rb((u16)(c.BP + i)), borrow));
		c.Das();
		wb((u16)(c.DI + i), c.AL());
		borrow = c.CF;
	}
	c.AX = 0;
}

// addRecordScore adds the two scores of record DI to the player: +0Eh
// to the record's second total (+8), +6 to the score (+0).
void Ball::addRecordScore() {
	c.BX = rw(V::playerRecord);
	bcdAdd((u16)(c.BX + 8), (u16)(c.DI + 0x0E));
	bcdAdd(c.BX, (u16)(c.DI + 6));
}

// countModeProgress counts the loop mode and the second counted mode in
// the player record when mode DI ends: +16h loops (binary) and +14h
// (BCD); enough loops fire the loop award mode and start over. The other
// mode counts +12h (binary) and +10h (BCD).
void Ball::countModeProgress() {
	c.SI = rw(V::playerRecord);
	const u16 tag1 = c.DI;
	if (tag1 == rw(V::loopMode)) {
		c.DX = rw((u16)(c.SI + 0x16));
		if (c.DX >= rw(V::loopsForAward)) {
			u16 si = c.SI;
			c.DI = rw((u16)(rw(V::loopAwardMode) + 2));
			fireTrigger();
			c.SI = si;
			ww((u16)(c.SI + 0x14), 0);
			ww((u16)(c.SI + 0x16), 0);
			return;
		}
		c.DX++;
		ww((u16)(c.SI + 0x16), c.DX);
		bcdInc((u16)(c.SI + 0x14));
	} else if (tag1 == rw(V::countModeB)) {
		ww((u16)(c.SI + 0x12), (u16)(rw((u16)(c.SI + 0x12)) + 1));
		bcdInc((u16)(c.SI + 0x10));
	}
}

// bcdInc adds 1 to the 2 BCD bytes at a, leaving the old word in DX and
// AX as it was.
void Ball::bcdInc(u16 a) {
	c.DX = rw(a);
	u16 ax = c.AX;
	c.SetAL(c.Add8(c.DL(), 1, false));
	c.Daa();
	wb(a, c.AL());
	c.SetAL(c.Add8(c.DH(), 0, c.CF));
	c.Daa();
	wb((u16)(a + 1), c.AL());
	c.AX = ax;
}

