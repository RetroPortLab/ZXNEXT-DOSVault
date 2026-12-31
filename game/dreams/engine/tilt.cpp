// Made from internal/port/tilt.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

// checkTilt counts nudges: more than 3 within 46h frames tilt the table
// (game state 9). A nudge pushes the ball (bounce_bias_y 320h for 4
// frames, then FF06h for 2 frames).
void Ball::checkTilt() {
	u8 w = (u8)(rb(V::tiltWindow) - 1);
	wb(V::tiltWindow, w);
	if ((s8)(w) < 0) {
		wb(V::tiltWindow, 0x46);
		u8 n = rb(V::nudgeCount);
		c.Sub8(n, 3, false);
		wb(V::nudgeCount, 0);
		if ((s8)(n) > 3) {
			ww(V::gameState, 9);
			return;
		}
	}
	switch (rb(V::nudgePhase)) {
	case 0:
	{
		if (!keyDown(V::keyNudge)) {
			wb(V::nudgeKeyHeld, 0);
			return;
		}
		if (rb(V::nudgeKeyHeld) != 0) {
			return;
		}
		ww(V::tickCounter, 0);
		wb(V::nudgeKeyHeld, 0xFF);
		wb(V::nudgePhase, 1);
		ww(V::biasY, 0x320);
		wb(V::nudgeCount, (u8)(rb(V::nudgeCount) + 1));
		return;
	} break;
	case 1:
	{
		if ((s16)(rw(V::tickCounter)) < 4) {
			return;
		}
		wb(V::nudgePhase, 2);
		ww(V::tickCounter, 0);
		ww(V::biasY, 0xFF06);
	} break;
	}
	if ((rb(V::nudgePhase) == 2) && ((s16)(rw(V::tickCounter)) >= 2)) {
		wb(V::nudgePhase, 0);
		ww(V::tickCounter, 0);
		ww(V::biasY, 0);
	}
}

// stateTilt (game state 9): the flippers die, the lights go out and the
// bonus is lost; the ball rolls on until it is lost (state 6).
void Ball::stateTilt() {
	wb(V::musicRequest, 6);
	wb(V::nudgePhase, 0);
	ww(V::biasY, 0);
	wb(V::flippersOff, 0xFF);
	wb(V::ballHeld, 0);
	wb(V::tilted, 0xFF);
	call(N_light_groups_clear_all);
	c.BX = rw(V::playerRecord);
	for (u16 i = 0xC; i <= 0x12; i += 2) {
		ww((u16)(c.BX + i), 0);
	}
	for (; ; ) {
		ww(V::tickCounter, (u16)(rw(V::tickCounter) + 1));
		{
			const u16 list1[] = {N_scroll_follow_ball, N_ball_frame, N_plunger_update, N_scroll_update, N_find_bumper_hit, N_find_slingshot_hit};
			for (int n2 = 0; n2 < COUNT(list1); n2++) {
				const auto r = list1[n2];
				call(r);
			}
		}
		c.DI = V::tiltText;
		call(N_show_text);
		call(N_light_update);
		call(N_target_timers);
		if (rb(V::ballLost) != 0) {
			break;
		}
	}
	ww(V::gameState, 6);
}

