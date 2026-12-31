// Made from internal/port/lights.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

// Light records: +0 flags (bit 1 random pick), +1 lit for each player
// (one bit per player), +3 flash phase, +6 next light of a lane chain.
// Lists of record pointers end with a negative word.
// modeTimers counts down the timers of the running modes (+26h); a
// timer that runs out switches the mode (+22h) off for the current
// player. A mode without a timer, or whose timer ran out, also switches
// off its light (+1Eh) for the player.
void Ball::modeTimers() {
	for (c.SI = rw(V::timedModes); ; ) {
		c.AX = rw(c.SI);
		c.SI += 2;
		if ((s16)(c.AX) < 0) {
			return;
		}
		c.DI = c.AX;
		{
			u16 t = rw((u16)(c.DI + 0x26));
			if (t != 0) {
				ww((u16)(c.DI + 0x26), (u16)(t - 1));
				if ((u16)(t - 1) != 0) {
					continue;
				}
				notPlayerBit();
				wb((u16)(c.DI + 0x22), (rb((u16)(c.DI + 0x22)) & c.DL()));
			}
		}
		c.AX = rw((u16)(c.DI + 0x1E));
		if (c.AX != 0) {
			c.DI = c.AX;
			notPlayerBit();
			wb((u16)(c.DI + 1), (rb((u16)(c.DI + 1)) & c.DL()));
		}
	}
}

// notPlayerBit leaves the mask of the other players in DL.
void Ball::notPlayerBit() {
	c.DX = ((c.DX & 0xFF00) | (u16)((u8)~rb(V::playerBit)));
}

// targetTimers counts down the timers (+0Eh) of the type 7 targets in
// the chains of every target rectangle.
void Ball::targetTimers() {
	for (c.SI = rw(V::rects[2]); ; c.SI += 0x0A) {
		c.DX = rw((u16)(c.SI + 8));
		if ((s16)(c.DX) < 0) {
			return;
		}
		for (c.DI = rw(c.DX); (c.DI != 0) && (rb(c.DI) == 7); c.DI = rw((u16)(c.DI + 4))) {
			{
				u16 t = rw((u16)(c.DI + 0x0E));
				if (t != 0) {
					ww((u16)(c.DI + 0x0E), (u16)(t - 1));
				}
			}
		}
	}
}

// rotateLaneLights moves the lit state of every lane chain one light
// back along the chain (the first light gets the last one's) when a
// flipper was pressed this frame.
void Ball::rotateLaneLights() {
	if (rb(V::flipperPressed) != 0) {
		for (c.BX = rw(V::laneGroups); ; ) {
			c.DX = rw(c.BX);
			c.BX += 2;
			if ((s16)(c.DX) < 0) {
				break;
			}
			c.SI = rw(c.DX);
			u8 first = rb((u16)(c.SI + 1));
			c.DX = ((c.DX & 0xFF00) | (u16)(first));
			c.DI = c.SI;
			for (; ; ) {
				c.CX = rw((u16)(c.DI + 6));
				if (c.CX == 0) {
					break;
				}
				c.DI = c.CX;
				c.SetAL(rb((u16)(c.DI + 1)));
				wb((u16)(c.SI + 1), c.AL());
				c.SI = c.DI;
			}
			wb((u16)(c.SI + 1), first);
		}
	}
	wb(V::flipperPressed, 0);
}

// lightRandom picks an entry of the random-light list from the frame
// counter, marks it as the random pick and starts the flashing.
void Ball::lightRandom() {
	c.CX = (rw(V::tickCounter) & 7);
	for (; ; ) {
		for (c.BX = rw(V::randomLights); ; ) {
			c.DX = rw(c.BX);
			c.BX += 2;
			if ((s16)(c.DX) < 0) {
				goto next_outer;
			}
			c.CX--;
			if (c.CX == 0) {
				goto done_outer;
			}
		}
		next_outer:;
	}
	done_outer:;
	c.BX = rw((u16)(c.DX + 2));
	wb(c.BX, (rb(c.BX) | 2));
	wb((u16)(c.BX + 1), 0);
	wb((u16)(c.BX + 3), 0);
	wb(V::randomFlash, 0xFF);
}

// randomLightFlash flashes the random lights while they run. When one
// of them gets lit, the pick pays the random-light award if it was that
// one, and the flashing stops.
void Ball::randomLightFlash() {
	if (rb(V::randomFlash) == 0) {
		return;
	}
	for (c.SI = rw(V::randomLights); ; ) {
		c.DX = rw(c.SI);
		c.SI += 2;
		if ((s16)(c.DX) < 0) {
			return;
		}
		c.DI = c.DX;
		c.BX = rw((u16)(c.DI + 2));
		wb((u16)(c.BX + 3), (u8)~rb((u16)(c.BX + 3)));
		if (rb((u16)(c.BX + 1)) != 0) {
			break;
		}
	}
	if ((rb(c.BX) & 2) != 0) {
		c.SI = rw(rw(V::randomAward));
		fireAwardTrigger();
	}
	for (c.SI = rw(V::randomLights); ; ) {
		c.DX = rw(c.SI);
		c.SI += 2;
		if ((s16)(c.DX) < 0) {
			break;
		}
		c.DI = c.DX;
		c.BX = rw((u16)(c.DI + 2));
		wb(c.BX, (rb(c.BX) & 0xFD));
		wb((u16)(c.BX + 3), 0);
	}
	wb(V::randomFlash, 0);
}

// lightGroupsClearAll switches every light of the light groups off for
// all players and stops their flashing.
void Ball::lightGroupsClearAll() {
	for (c.BX = rw(V::lightGroups); ; ) {
		c.AX = rw(c.BX);
		c.BX += 2;
		if ((s16)(c.AX) < 0) {
			return;
		}
		for (c.SI = rw(c.AX); ; c.SI = rw((u16)(c.SI + 6))) {
			wb(c.SI, (rb(c.SI) & 0xFD));
			wb((u16)(c.SI + 1), 0);
			if (rw((u16)(c.SI + 6)) == 0) {
				break;
			}
		}
	}
}

