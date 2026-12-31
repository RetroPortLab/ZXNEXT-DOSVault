// Made from internal/port/prepare.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

// startPos puts the ball at its start position: ball_x/ball_y are 24
// bits (1/1024 pixel), the start 32 bits (1/8192 pixel).
void Ball::startPos() {
	auto set = [&](u16 lo, u16 hi, u16 dst) {
		int p = ((int)((((u32)(rw(hi)) << 16) | (u32)(rw(lo)))) >> 3);
		c.AX = (u16)(p);
		c.DX = (u16)((p >> 16));
		ww(dst, c.AX);
		wb((u16)(dst + 2), c.DL());
	};
	set(V::startX, V::startXHi, V::ballX);
	set(V::startY, V::startYHi, V::ballY);
}

// prepareBall puts the ball in the plunger lane and resets the table
// for a new ball.
void Ball::prepareBall() {
	startPos();
	ww(V::ballDX, 0);
	ww(V::ballDY, 0);
	ww(V::gravityX, 0);
	ww(V::gravityY, 9);
	c.AX = (u16)((u8)(rb(V::difficulty) - 1));
	ww(V::gravityY, (u16)(rw(V::gravityY) + (u16)(2 * c.AX)));
	wb(V::flipperPressed, 0);
	wb(V::pendingEvent, 0xFF);
	wb(V::flippersOff, 0);
	wb(V::ballLost, 0);
	wb(V::nudgePhase, 0);
	ww(V::biasY, 0);
	wb(V::tilted, 0);
	wb(V::nudgeCount, 0);
	clearTargetLights();
	resetBallState();
	lightGroupsClearForced();
	resetModesForBall();
	lightRandom();
	tableBallStart();
	clearModeTimers();
	resetLampPalette();
}

// resetBallState clears the per-ball state: messages, the running mode,
// holes and locks, the bonus unless it was held, flashes, the
// multiplier, the mode queue and the current rectangle lists (back to
// the lower layer).
void Ball::resetBallState() {
	startPos();
	c.BX = rw(V::playerRecord);
	ww(V::currentMessage, 0);
	wb(V::messagePrio, 0);
	ww(V::activeMode, 0);
	ww(V::ballDX, 0);
	ww(V::ballDY, 0);
	wb(V::ballHeld, 0);
	wb(V::holeReleasing, 0);
	wb(V::holeBusy, 0);
	resetLocks();
	if (rb(V::bonusHeld) == 0) {
		for (u16 i = 0x8; i <= 0x0E; i += 2) {
			ww((u16)(c.BX + i), 0);
		}
	}
	wb(V::ballFlag9E, 0);
	wb(V::ballFlag9B, 0);
	wb(V::bonusHeld, 0);
	ww(V::groupFlash, 0);
	ww(V::groupFlashTimer, 0);
	ww(V::multiballInterval, 0);
	wb(V::locksArmed, 0);
	wb(V::lockChanged, 0);
	wb(V::bonusMultiplier, 1);
	ww(V::queueEnd, V::triggerQueue);
	ww(V::queueStart, V::triggerQueue);
	for (int i = 0; i < 3; i++) {
		c.AX = rw(V::rectsLo[i]);
		ww(V::rects[i], c.AX);
	}
}

// clearTargetLights switches off, for the current player, the targets
// of both layers; type 1 and 8 targets of a chain take their followers
// (+4) with them, the light update running for each.
void Ball::clearTargetLights() {
	c.DI = rw(V::rectsLo[2]);
	clearTargetLightsOf();
	c.DI = rw(V::rectsHi[2]);
	clearTargetLightsOf();
}

void Ball::clearTargetLightsOf() {
	c.SetDL((u8)~rb(V::playerBit));
	for (; ; c.DI += 0x0A) {
		c.AX = rw((u16)(c.DI + 8));
		if (c.AX == 0xFFFF) {
			return;
		}
		for (c.SI = rw(c.AX); ; c.SI = rw((u16)(c.SI + 4))) {
			wb((u16)(c.SI + 1), (rb((u16)(c.SI + 1)) & c.DL()));
			c.SetCL((rb(c.SI) & 0x7F));
			if ((c.CL() != 1) && (c.CL() != 8)) {
				break;
			}
			c.BX = c.SI;
			lightUpdate();
			if (rw((u16)(c.SI + 4)) == 0) {
				break;
			}
		}
	}
}

// tableBallStart fires the start trigger of tables 1 and 3; table 3
// also stops one mode for the player.
void Ball::tableBallStart() {
	switch (rb(V::tableNumber)) {
	case 1:
	{
		c.DI = V::table1Start;
		fireTrigger();
	} break;
	case 3:
	{
		c.DI = V::table3Start;
		fireTrigger();
		c.DI = V::table3Mode;
		c.SetAL((u8)~rb(V::playerBit));
		wb((u16)(c.DI + 0x22), (rb((u16)(c.DI + 0x22)) & c.AL()));
	} break;
	}
}

// clearModeTimers zeroes the timers of the timed modes.
void Ball::clearModeTimers() {
	for (c.SI = rw(V::timedModes); ; ) {
		c.AX = rw(c.SI);
		c.SI += 2;
		if ((s16)(c.AX) < 0) {
			return;
		}
		c.DI = c.AX;
		ww((u16)(c.DI + 0x26), 0);
	}
}

// resetLampPalette copies the unlit lamp colors into the palette and
// lights the lamps lit for the current player. Registers are kept.
void Ball::resetLampPalette() {
	Regs save = regs();
	u16 n = (u16)(rw(V::paletteColors) * 3);
	u16 src = rw(V::lampOffPalette);
	for (u16 i = 0x0; i < n; i++) {
		wb((u16)(V::lampPalette + i), c.RB(LAMPS, (u16)(src + i)));
	}
	for (c.BX = rw(V::lightGroups); ; ) {
		c.AX = rw(c.BX);
		c.BX += 2;
		if ((s16)(c.AX) < 0) {
			break;
		}
		for (c.SI = rw(c.AX); ; c.SI = rw((u16)(c.SI + 6))) {
			c.SetAL(rb(V::playerBit));
			if ((rb((u16)(c.SI + 1)) & c.AL()) != 0) {
				u16 si = c.SI;
				c.SI = rw((u16)(c.SI + 4));
				lampColor(true);
				c.SI = si;
			}
			if (rw((u16)(c.SI + 6)) == 0) {
				break;
			}
		}
	}
	setRegs(save);
}

// serveNextBall prepares the ball and serves it (game state 3).
void Ball::serveNextBall() {
	prepareBall();
	ww(V::gameState, 3);
}

// nextPlayerOrGameOver counts the ball played; after the last ball the
// game is over (state 7), else the next ball goes to player 1.
void Ball::nextPlayerOrGameOver() {
	wb(V::ballsPlayed, (u8)(rb(V::ballsPlayed) + 1));
	wb(V::ballsLeft, (u8)(rb(V::ballsLeft) - 1));
	c.SetAL(rb(V::ballsPerGame));
	if (rb(V::ballsPlayed) == c.AL()) {
		ww(V::gameState, 7);
		return;
	}
	wb(V::playerNumber, 0);
	wb(V::playerBit, 1);
	serveNextBall();
}

// statePlay is one frame of play (game state 5): the ball, the tilt,
// the plunger, the rules and the scroll. A lost ball goes to state 6;
// Esc stops the music and goes back to the attract mode (state 2).
void Ball::statePlay() {
	ww(V::tickCounter, (u16)(rw(V::tickCounter) + 1));
	// through the routine table, so the check still compares each one
	{
		const u16 list1[] = {N_scroll_follow_ball, N_ball_frame, N_check_tilt, N_plunger_update, N_rules_update, N_scroll_update};
		for (int n2 = 0; n2 < COUNT(list1); n2++) {
			const auto r = list1[n2];
			call(r);
		}
	}
	if (rb(V::ballLost) != 0) {
		ww(V::gameState, 6);
	}
	c.BX = V::keyState;
	c.AX = 0x200;
	c.SetAL(rb((u16)(c.BX + (u16)(c.AL()))));
	if ((c.AH() & c.AL()) != 0) {
		call(N_clear_keyboard_state);
		wb(V::musicAll, 0);
		ww(V::gameState, 2);
	}
}

