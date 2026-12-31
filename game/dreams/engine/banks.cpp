// Made from internal/port/banks.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

// Target banks are the chains of targets behind each target rectangle
// (+8: the bank's award record, whose +0 is the first target; targets
// chain through +4). Light groups are chains of lights (+6).
// checkTargetBanks pays the first bank whose targets are all lit for the
// current player, and starts switching them off one by one 28h frames
// later (target_bank_reset).
void Ball::checkTargetBanks() {
	if (rw(V::bankDelay) != 0) {
		return;
	}
	c.DX = ((u16)((u16)(rb(V::playerBit)) << 8) | (c.DX & 0xFF));
	for (c.SI = rw(V::rects[2]); rw(c.SI) != 0xFFFF; c.SI += 0x0A) {
		for (c.DI = rw(rw((u16)(c.SI + 8))); ; c.DI = c.AX) {
			c.DX = ((c.DX & 0xFF00) | (u16)((rb((u16)(c.DI + 1)) & c.DH())));
			if (c.DL() == 0) {
				break;
			}
			c.AX = rw((u16)(c.DI + 4));
			if (c.AX == 0) {
				ww(V::bankDelay, 0x28);
				c.SI = rw((u16)(c.SI + 8));
				c.BX = rw(c.SI);
				ww(V::bankNext, c.BX);
				fireAwardTrigger();
				return;
			}
		}
	}
}

// checkLightGroups pays the first light group whose lights are all lit
// for the current player (a light with bit 3 set keeps its group from
// counting), switches the group off and flashes it for 46h frames.
void Ball::checkLightGroups() {
	if (rw(V::groupFlashTimer) != 0) {
		return;
	}
	c.SI = rw(V::lightGroups);
	u8 bit = rb(V::playerBit);
	c.DX = ((c.DX & 0xFF00) | (u16)(bit));
	for (; ; ) {
		c.AX = rw(c.SI);
		c.SI += 2;
		if ((s16)(c.AX) < 0) {
			return;
		}
		if (groupLit(bit)) {
			break;
		}
	}
	c.SI = c.AX;
	ww(V::groupFlashTimer, 0x46);
	ww(V::groupFlash, c.SI);
	c.DX = ((c.DX & 0xFF00) | (u16)((u8)~bit));
	for (c.BX = rw(c.SI); ; ) {
		c.DI = c.BX;
		wb((u16)(c.DI + 1), (rb((u16)(c.DI + 1)) & c.DL()));
		wb(c.DI, (rb(c.DI) & 0xFD));
		c.BX = rw((u16)(c.DI + 6));
		if (c.BX == 0) {
			break;
		}
	}
	fireAwardTrigger();
}

// groupLit walks the light chain of group AX and reports whether every
// light of it is lit for the player.
bool Ball::groupLit(u8 bit) {
	for (c.DI = rw(c.AX); ; c.DI = c.BX) {
		c.CX = ((c.CX & 0xFF00) | (u16)(rb(c.DI)));
		if ((c.CL() & 8) != 0) {
			return false;
		}
		c.CX = ((c.CX & 0xFF00) | (u16)((rb((u16)(c.DI + 1)) & bit)));
		if (c.CL() == 0) {
			return false;
		}
		c.BX = rw((u16)(c.DI + 6));
		if (c.BX == 0) {
			return true;
		}
	}
}

// targetBankReset switches the targets of a paid bank off for the
// current player, one per frame after the first delay.
void Ball::targetBankReset() {
	if (rw(V::bankNext) == 0) {
		return;
	}
	u16 d = (u16)(rw(V::bankDelay) - 1);
	ww(V::bankDelay, d);
	if (d != 0) {
		return;
	}
	c.SI = rw(V::bankNext);
	c.DX = ((c.DX & 0xFF00) | (u16)((u8)~rb(V::playerBit)));
	wb((u16)(c.SI + 1), (rb((u16)(c.SI + 1)) & c.DL()));
	c.AX = rw((u16)(c.SI + 4));
	ww(V::bankNext, c.AX);
	if (c.AX != 0) {
		ww(V::bankDelay, 1);
	}
}

// lightGroupFlash flashes a paid light group, alternating its lights,
// with the phase flipping every 4 frames, and stops when its timer runs
// out.
void Ball::lightGroupFlash() {
	if (rw(V::groupFlash) == 0) {
		return;
	}
	u16 t = (u16)(rw(V::groupFlashTimer) - 1);
	ww(V::groupFlashTimer, t);
	c.SI = rw(V::groupFlash);
	c.BX = rw(c.SI);
	if (t == 0) {
		c.DX = 0;
		for (; ; ) {
			c.DI = c.BX;
			wb(c.DI, (rb(c.DI) & 0xFD));
			c.BX = rw((u16)(c.DI + 6));
			if (c.BX == 0) {
				break;
			}
		}
		ww(V::groupFlash, 0);
		return;
	}
	c.AX = t;
	u8 phase = 0xFF;
	if ((t & 4) != 0) {
		phase = 0;
	}
	c.CX = ((c.CX & 0xFF00) | (u16)(phase));
	c.SetAL(phase);
	for (; ; ) {
		c.DI = c.BX;
		wb((u16)(c.DI + 3), c.AL());
		wb(c.DI, (rb(c.DI) | 2));
		c.SetAL((u8)~c.AL());
		c.BX = rw((u16)(c.DI + 6));
		if (c.BX == 0) {
			break;
		}
	}
}

