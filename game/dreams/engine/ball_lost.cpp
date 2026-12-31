// Made from internal/port/ball_lost.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

// Game states that run frames of their own. They are not compared call
// by call; they call their parts through the routine table (b.call), so
// the check still compares those, and the dumps cover the rest.
// stateBallLost (game state 6): the ball rolls out for 17 frames, then
// the bonus is counted (not after a tilt), a held bonus is counted
// again, and the counted steps of player record +10h are paid out. Then
// an extra ball, the next player, or game over. When a lock hole locked
// a ball this frame instead, the locked ball is put back in play.
void Ball::stateBallLost() {
	wb(V::musicRequest, 0x80);
	ballSpriteOn(false);
	wb(V::flippersOff, 0xFF);
	for (int i = 0; i < 17; i++) {
		call(N_ball_frame);
		call(N_scroll_update);
	}
	copy8(V::savedScore, (u16)(rw(V::playerRecord) + 8));
	waitFrames(0x19);
	wb(V::musicRequest, 7);
	if ((rb(V::tilted) == 0) && (rb(V::lockChanged) != 0)) {
		releaseLocked();
		return;
	}
	ww(V::biasY, 0);
	call(N_light_groups_clear_forced);
	ww(V::tallyTimer, 0x46);
	wb(V::flippersOff, 0xFF);
	wb(V::ballHeld, 0xFF);
	c.DI = rw(V::lostMessage);
	call(N_show_text);
	for (; ; ) {
		waitFrames(1);
		call(N_wait_vsync);
		ww(V::tallyTimer, (u16)(rw(V::tallyTimer) - 1));
		if (rw(V::tallyTimer) == 0) {
			break;
		}
	}
	if (rb(V::tilted) == 0) {
		for (; ; ) {
			call(N_end_of_ball_bonus);
			call(N_show_tally_score);
			waitFrames(0x14);
			if (rb(V::bonusHeld) == 0) {
				break;
			}
			c.DI = V::heldText;
			call(N_show_text);
			waitFrames(0x46);
			wb(V::bonusHeld, 0);
			copy8((u16)(rw(V::playerRecord) + 8), V::savedScore);
		}
		c.BP = rw((u16)(rw(V::playerRecord) + 0x10));
		ww(V::countLeft, c.BP);
		for (; ; ) {
			waitFrames(5);
			if (rw(V::countLeft) == 0) {
				break;
			}
			wb(V::effectRequest, 0x12);
			c.DI = rw(V::countMessage);
			c.SI = (u16)(c.DI + rw(V::countWidth));
			c.AX = rw(V::countLeft);
			// the count in digits, high zeros left out, then a blank
			for (c.DX = 1; ; ) {
				c.CX = c.AX;
				if (c.CX == 0) {
					break;
				}
				c.CX = (u16)((c.CX & 0xF) + 0x30);
				c.SI--;
				wb(c.SI, c.CL());
				c.AX >>= 4;
				c.DX--;
				if ((s16)(c.DX) < 0) {
					break;
				}
			}
			c.SI--;
			wb(c.SI, 0x20);
			call(N_show_text);
			call(N_add_count_points);
			u16 ax = c.AX;
			c.BX = V::countLeft;
			c.SI = V::countStep;
			c.SetAL(c.Sub8(rb(c.BX), rb(c.SI), false));
			c.Das();
			wb(c.BX, c.AL());
			c.SetAL(c.Sub8(rb((u16)(c.BX + 1)), rb((u16)(c.SI + 1)), c.CF));
			c.Das();
			wb((u16)(c.BX + 1), c.AL());
			c.AX = ax;
		}
		if (!QuickServe) {
			waitFrames(0x23);
		}
		c.DI = V::finalText;
	}
	if (rb(V::extraBalls) == 0) {
		c.SetAL((u8)(rb(V::playerNumber) + 1));
		c.SetCL(rb(V::lastPlayer));
		wb(V::playerBit, (u8)(rb(V::playerBit) << 1));
		wb(V::playerNumber, c.AL());
		if (c.CL() < c.AL()) {
			call(N_next_player_or_game_over);
			return;
		}
	}
	call(N_serve_next_ball);
}

// releaseLocked puts the first locked ball of the lock holes back in
// play, from its hole's start position and speeds, and goes back to
// state 5.
void Ball::releaseLocked() {
	for (c.BX = rw(V::lockHoles); (s16)(rw((u16)(c.BX + 4))) >= 0; c.BX += 6) {
	}
	ww((u16)(c.BX + 4), 0);
	{
		c.SI = rw((u16)(c.BX + 2));
		if (c.SI != 0) {
			c.SetAL((u8)~rb(V::playerBit));
			wb((u16)(c.SI + 1), (rb((u16)(c.SI + 1)) & c.AL()));
			wb(c.SI, (rb(c.SI) & 0xEB));
		}
	}
	c.BX = rw(c.BX);
	ww(V::ballDX, rw((u16)(c.BX + 0xA)));
	ww(V::ballDY, rw((u16)(c.BX + 0xC)));
	ww((u16)(V::ballX + 1), (u16)(rw((u16)(c.BX + 0xE)) << 2));
	ww((u16)(V::ballY + 1), (u16)(rw((u16)(c.BX + 0x10)) << 2));
	wb(V::locksArmed, 0);
	c.SetAL(0);
	for (c.BX = rw(V::lockHoles); ; c.BX += 6) {
		u16 w = rw((u16)(c.BX + 4));
		if ((w != 0) && ((s16)(w) >= 0)) {
			break;
		}
		if (w != 0) {
			c.SetAL(0xFF);
		}
	}
	wb(V::lockChanged, c.AL());
	wb(V::flippersOff, 0);
	wb(V::ballHeld, 0);
	wb(V::holeBusy, 0);
	ballSpriteOn(true);
	wb(V::ballLost, 0);
	ww(V::gameState, 5);
	wb(V::musicRequest, 0);
}

// endOfBallBonus counts the bonus after a lost ball: with a multiplier
// above 1, each step 2x, 3x .. shows the multiplier and adds the bonus
// once more to the second total; then the bonus is tallied into the
// score like tally_bonus.
void Ball::endOfBallBonus() {
	ww(V::tallyTimer, 0x46);
	ww(V::tallyDigit, 0x0F);
	ww(V::multiballInterval, 4);
	copy8(V::tallyUnit, V::tallyUnitStart);
	c.BX = rw(V::playerRecord);
	copy8(V::tallyScore, (u16)(c.BX + 8));
	c.DI = V::multiplierText;
	wb((u16)(c.DI + 8), 0x30);
	wb((u16)(c.DI + 9), 0x31);
	call(N_show_text);
	c.CX = (u16)((u16)(rb(V::bonusMultiplier)) - 1);
	if (c.CX != 0) {
		c.SetDL(1);
		for (; ; ) {
			wb(V::effectRequest, 0x10);
			c.SetAL(c.Add8(c.DL(), 1, false));
			c.Daa();
			c.SetDL(c.AL());
			u16 bx = c.BX;
			u16 cx = c.CX;
			u16 dx = c.DX;
			call(N_show_total_score);
			call(N_light_update);
			waitFrames(0x1E);
			c.BX = bx;
			c.CX = cx;
			c.DX = dx;
			if (c.CX == 0) {
				break;
			}
			c.DI = V::multiplierText;
			wb((u16)(c.DI + 8), (u8)((u8)(c.DL() >> 4) + 0x30));
			wb((u16)(c.DI + 9), (u8)((c.DL() & 0xF) + 0x30));
			cx = c.CX;
			dx = c.DX;
			call(N_show_text);
			c.DI = (u16)(c.BX + 8);
			c.BP = V::tallyScore;
			call(N_bcd_add);
			c.CX = cx;
			c.DX = dx;
			c.CX--;
			if ((s16)(c.CX) < 0) {
				break;
			}
		}
		copy8(V::tallyScore, (u16)(rw(V::playerRecord) + 8));
	}
	for (; ; ) {
		call(N_wait_vsync);
		call(N_show_tally_score);
		call(N_light_update);
		call(N_tally_step);
		if (c.AX != 0) {
			break;
		}
	}
	waitFrames(0x1E);
	call(N_show_tally_score);
	// the quick serve goes on to the next ball without the last pauses
	if (!QuickServe) {
		waitFrames(0x1E);
	}
}

// addCountPoints adds count_points to the player's score.
void Ball::addCountPoints() {
	c.SI = V::countPoints;
	c.DI = rw(V::playerRecord);             // (+4 in the later edition: a slip there, the points went nowhere)
	bool carry = false;
	for (u16 i = 0x0; i < 6; i++) {
		c.SetAL(c.Add8(rb((u16)(c.DI + i)), rb((u16)(c.SI + i)), carry));
		c.Daa();
		wb((u16)(c.DI + i), c.AL());
		carry = c.CF;
	}
}

