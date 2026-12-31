// Made from internal/port/resets.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

// Resets at the start of a ball and of a game. The per-ball lists hold
// mode and trigger records; the routines for a ball skip the records
// whose state (+1) is set, the ones for a game reset them all.
// lightGroupsClearForced switches every light of the light groups off
// for the current player (except lights with flag 80h) and stops their
// flashing.
void Ball::lightGroupsClearForced() {
	for (c.BX = rw(V::lightGroups); ; ) {
		c.AX = rw(c.BX);
		c.BX += 2;
		if ((s16)(c.AX) < 0) {
			return;
		}
		for (c.SI = rw(c.AX); ; c.SI = rw((u16)(c.SI + 6))) {
			wb(c.SI, (rb(c.SI) & 0xFD));
			if ((rb(c.SI) & 0x80) == 0) {
				c.SetAL((u8)~rb(V::playerBit));
				wb((u16)(c.SI + 1), (rb((u16)(c.SI + 1)) & c.AL()));
			}
			if (rw((u16)(c.SI + 6)) == 0) {
				break;
			}
		}
	}
}

// resetModesForBall stops the per-ball modes (type 1Fh modes stay on),
// clears their timers, then resets the per-ball triggers.
void Ball::resetModesForBall() {
	for (c.BX = rw(V::modesPerBall); ; ) {
		c.AX = rw(c.BX);
		c.BX += 2;
		if ((s16)(c.AX) < 0) {
			break;
		}
		c.SI = c.AX;
		if (rb((u16)(c.SI + 1)) == 0) {
			wb((u16)(c.SI + 0x22), 0);
		}
		if (rb(c.SI) == 0x1F) {
			wb((u16)(c.SI + 0x22), 0xFF);
		}
		if ((rb((u16)(c.SI + 0x23)) & 6) != 0) {
			ww((u16)(c.SI + 0x26), 0);
		}
	}
	resetTriggersForBall();
}

// resetTriggersForBall puts the step counters of the per-ball step
// triggers back to 0.
void Ball::resetTriggersForBall() {
	for (c.BX = rw(V::triggersPerBall); ; ) {
		c.AX = rw(c.BX);
		c.BX += 2;
		if ((s16)(c.AX) < 0) {
			return;
		}
		c.SI = c.AX;
		if ((rb((u16)(c.SI + 1)) == 0) && (rb(c.SI) != 0x2A)) {
			for (u16 i = 0x2; i <= 8; i += 2) {
				ww((u16)(c.SI + i), 0);
			}
		}
	}
}

// resetModesForGame and resetTriggersForGame do the same for every
// record.
void Ball::resetModesForGame() {
	for (c.SI = rw(V::modesPerBall); ; ) {
		c.CX = rw(c.SI);
		c.SI += 2;
		if ((s16)(c.CX) < 0) {
			break;
		}
		c.DI = c.CX;
		wb((u16)(c.DI + 0x22), 0);
		if (rb(c.DI) == 0x1F) {
			wb((u16)(c.DI + 0x22), 0xFF);
		}
		c.SetDL((rb((u16)(c.DI + 0x23)) & 6));
		if (c.DL() != 0) {
			ww((u16)(c.DI + 0x26), 0);
		}
	}
	resetTriggersForGame();
}

void Ball::resetTriggersForGame() {
	for (c.SI = rw(V::triggersPerBall); ; ) {
		c.DX = rw(c.SI);
		c.SI += 2;
		if ((s16)(c.DX) < 0) {
			return;
		}
		c.DI = c.DX;
		if (rb(c.DI) != 0x2A) {
			for (u16 i = 0x2; i <= 8; i += 2) {
				ww((u16)(c.DI + i), 0);
			}
		}
	}
}

