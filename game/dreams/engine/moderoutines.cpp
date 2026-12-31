// Made from internal/port/moderoutines.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

// Per-mode routines (mode record +16h), run by mode_queue_update when a
// mode ends, with DI the mode record and BP the player record.
// modeStepAndLight moves the step counter of the mode's trigger (+28h)
// on unless the next step is a control entry, lights the first unlit
// light of its light group (+2Ah) unless that one has flag 8, and
// reloads its timer record (+2Ch). Only DX changes.
void Ball::modeStepAndLight() {
	u16 ax = c.AX;
	u16 bx = c.BX;
	u16 cx = c.CX;
	u16 si = c.SI;
	u16 di = c.DI;
	{
		u16 t = rw((u16)(c.DI + 0x28));
		if (t != 0) {
			u16 s = (u16)((u16)(t + 2) + (u16)(rb(V::playerNumber)));
			u8 n = (u8)(rb(s) + 1);
			wb(s, n);
			if ((s16)(rw((u16)((u16)(t + (u16)((u16)(n) * 2)) + 0x0A))) < 0) {
				wb(s, (u8)(n - 1));
			}
		}
	}
	{
		u16 g = rw((u16)(c.DI + 0x2A));
		if (g != 0) {
			for (u16 l = rw(g); l != 0; l = rw((u16)(l + 6))) {
				c.SetDL(rb(V::playerBit));
				if ((rb((u16)(l + 1)) & c.DL()) != 0) {
					continue;
				}
				if ((rb(l) & 8) == 0) {
					wb((u16)(l + 1), (rb((u16)(l + 1)) | c.DL()));
				}
				break;
			}
		}
	}
	{
		u16 t = rw((u16)(c.DI + 0x2C));
		if (t != 0) {
			c.DX = rw((u16)(t + 2));
			ww(t, c.DX);
		}
	}
	c.AX = ax;
	c.BX = bx;
	c.CX = cx;
	c.SI = si;
	c.DI = di;
}

// awardExtraBall lights the extra ball light and counts the extra ball.
void Ball::awardExtraBall() {
	c.BX = rw(V::extraBallLight);
	wb((u16)(c.BX + 1), 0xFF);
	wb(V::extraBalls, (u8)(rb(V::extraBalls) + 1));
}

// collectLockJackpot pays the jackpot once, and once more per locked
// ball (the original reads it at lock entry + cell_arm), shows the count on the jackpot text, resets the jackpot and the
// locks.
void Ball::collectLockJackpot() {
	showJackpot();
	c.SetDL(1);
	c.DI = c.BP;
	bcdAdd(c.DI, V::jackpot);
	c.BX = rw(V::lockHoles);
	for (int i = 0; i < 2; i++) {
		if (i == 1) {
			c.BX += 6;
		}
		if (rb((u16)(c.BX + V::cellArm)) != 0) {
			c.SetDL((u8)(c.DL() + 1));
			c.DI = c.BP;
			bcdAdd(c.DI, V::jackpot);
		}
	}
	c.SetDL((u8)(c.DL() + '0'));
	c.DI = rw(V::scoreTexts[3]);
	wb((u16)(c.DI + 8), c.DL());
	for (u16 i = 0x0; i < 8; i += 2) {
		c.AX = rw((u16)(V::jackpotStart + i));
		ww((u16)(V::jackpot + i), c.AX);
	}
	resetLocks();
	wb(V::locksArmed, 0);
	wb(V::lockChanged, 0);
}

// addHoldPool adds the hold pool to the player's score.
void Ball::addHoldPool() {
	c.BX = rw(V::playerRecord);
	c.DI = c.BX;
	c.BP = V::holdPool;
	bcdAdd(c.DI, c.BP);
}

// doubleScore doubles the player's score (+0), doubleBonus the second
// total (+8), through a copy in double_scratch.
void Ball::doubleScore() {
	doubleAt(0);
}

void Ball::doubleBonus() {
	doubleAt(8);
}

void Ball::doubleAt(u16 off) {
	c.ES = c.DS;
	c.BX = rw(V::playerRecord);
	copyWords((u16)(c.BX + off), V::doubleScratch);
	c.DI = (u16)(c.BX + off);
	c.BP = V::doubleScratch;
	bcdAdd(c.DI, c.BP);
}

// copyWords copies 4 words from si to di like rep movsw (forward).
void Ball::copyWords(u16 si, u16 di) {
	c.SI = si;
	c.DI = di;
	for (c.CX = 4; c.CX != 0; c.CX--) {
		c.Movsw();
	}
}

// holdBonus keeps the bonus for the next ball.
void Ball::holdBonus() {
	wb(V::bonusHeld, 0xFF);
}

// showProgressMessage shows the progress message for the player's loop
// count (player record +16h), if the list has one.
void Ball::showProgressMessage() {
	c.CX = (u16)(((u16)(rw((u16)(c.BP + 0x16)) - 1)) << 1);
	u16 bx = c.BX;
	u16 si = c.SI;
	c.BX = rw(V::progressMessages);
	c.SI = c.CX;
	c.CX = rw((u16)(c.BX + c.SI));
	if ((s16)(c.CX) >= 0) {
		c.SetAL(rb((u16)(c.DI + 2)));
		if (c.AL() >= rb(V::messagePrio)) {
			wb(V::messagePrio, c.AL());
			ww(V::currentMessage, c.CX);
			c.SI = c.CX;
			wb((u16)(c.SI + 1), 0);
		}
	}
	c.BX = bx;
	c.SI = si;
}

// collectJackpot adds the jackpot to the score and resets it.
void Ball::collectJackpot() {
	showJackpot();
	c.AX = c.DS;
	c.ES = c.AX;
	c.BX = rw(V::playerRecord);
	c.DI = c.BX;
	c.BP = V::jackpot;
	bcdAdd(c.DI, c.BP);
	copyWords(V::jackpotStart, V::jackpot);
}

// raiseJackpot adds the jackpot step to the jackpot and shows it.
void Ball::raiseJackpot() {
	c.DI = V::jackpot;
	c.BP = V::jackpotStep;
	bcdAdd(c.DI, c.BP);
	showJackpot();
}

// showJackpot copies the jackpot to the score the panel texts show.
void Ball::showJackpot() {
	for (u16 i = 0x0; i < 8; i += 2) {
		c.AX = rw((u16)(V::jackpot + i));
		ww((u16)(V::shownScore + i), c.AX);
	}
}

// checkHoleCapture: once the locks are lit, the mode's hole keeps the
// ball (game state 4, music 0Eh). The _2 and _3 variants also mark
// their hole. ZF comes from mode_done_flag.
void Ball::checkHoleCapture(u16 mark) {
	if (rb(V::locksArmed) != 0) {
		wb(V::musicRequest, 0x0E);
		wb(V::lockChanged, 0xFF);
		ww(V::gameState, 4);
		wb(V::ballHeld, 0xFF);
		wb(V::holeBusy, 0xFF);
		if (mark != 0) {
			ww(mark, 1);
		}
	}
	c.Sub8(rb(V::modeDone), 0, false);
}

// setBonusMultiplier returns the mode routine that sets the bonus
// multiplier to n.
void Ball::setBonusMultiplier(u8 n) {
	wb(V::bonusMultiplier, n);
}

// addMatchingScore compares four words independently, in memory order.
// A later record wins only if none of its words is smaller than the
// current player's. The current score is added to the selected record.
void Ball::addMatchingScore() {
	c.BX = rw(V::playerRecord);
	c.SI = V::playerRecordsData;
	for (u16 off = 0x0; off < 8; off += 2) {
		c.AX = rw((u16)(c.BX + off));
		ww((u16)(V::triggerUnused + off), c.AX);
	}
	c.DI = c.SI;
	c.SetDL(rb(V::lastPlayer));
	for (; ; ) {
		c.SetDL((u8)(c.DL() - 1));
		if ((s8)(c.DL()) < 0) {
			break;
		}
		c.SI += 0x98;
		bool matches = true;
		for (u16 off = 0x0; off < 8; off += 2) {
			c.AX = rw((u16)(c.SI + off));
			if (rw((u16)(V::triggerUnused + off)) > c.AX) {
				matches = false;
				break;
			}
		}
		if (matches) {
			c.DI = c.SI;
		}
	}
	c.BP = c.BX;
	bcdAdd(c.DI, c.BP);
}

void Ball::switchGameRecord() {
	wb(V::musicRequest, 0x11);
	u8 mask = rb(V::playerBit);
	u16 on = V::table3GameRecord;
	u16 off = V::previousGameRecord;
	wb((u16)(on + 0x22), (rb((u16)(on + 0x22)) | mask));
	c.BX = off;
	c.SetAL((u8)~mask);
	wb((u16)(off + 0x22), c.Logic8((rb((u16)(off + 0x22)) & ~(mask))));
}

void Ball::armLockLights() {
	if (rb(V::lockChanged) == 0) {
		wb(V::locksArmed, 0xff);
		c.SetDL(rb(V::playerBit));
		for (c.SI = rw(V::lockHoles); (s16)(rw(c.SI)) >= 0; c.SI += 6) {
			c.CX = rw((u16)(c.SI + 2));
			if (c.CX == 0) {
				continue;
			}
			c.DI = c.CX;
			wb(c.DI, (rb(c.DI) | 0x14));
			wb((u16)(c.DI + 1), (rb((u16)(c.DI + 1)) | c.DL()));
		}
	}
	c.Sub8(rb(V::modeDone), 0, false);
}

