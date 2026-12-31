// Made from internal/port/serve.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

// stateServeBall (game state 3): a new ball is prepared, the jingles
// play and the ball waits in the plunger lane until it is shot out past
// plunger_exit_x (state 5). Esc goes back to the attract mode.
void Ball::stateServeBall() {
	wb(V::gameRunning, 0xFF);
	call(N_prepare_ball);
	serveBall();
}

// stateBallHeld (game state 4): a hole took the ball. The ball goes to
// the start position, the rules are reset for it and the table scrolls
// down to the plunger lane, then it is served like a new ball.
void Ball::stateBallHeld() {
	ballSpriteOn(false);
	// start position: 1/128 pixel to 1/1024 (24 bits)
	auto pos = [&](u16 lo, u16 hi, u16 dst) {
		u32 x = (((u32)(rw(hi)) << 16) | (u32)(rw(lo)));
		x = (u32)(((int)(x) >> 3));
		c.AX = (u16)(x);
		c.DX = (u16)((x >> 16));
		ww(dst, c.AX);
		wb((u16)(dst + 2), c.DL());
	};
	pos(V::startX, V::startXHi, V::ballX);
	pos(V::startY, V::startYHi, V::ballY);
	c.BX = rw(V::playerRecord);
	ww(V::currentMessage, 0);
	wb(V::messagePrio, 0);
	ww(V::activeMode, 0);
	ww(V::ballDX, 0);
	ww(V::ballDY, 0);
	wb(V::ballHeld, 0);
	wb(V::holeReleasing, 0);
	wb(V::holeBusy, 0);
	ww(V::queueEnd, V::triggerQueue);
	ww(V::queueStart, V::triggerQueue);
	{
		for (int i = 0; i < COUNT(V::rects); i++) {
			c.AX = rw(V::rectsLo[i]);
			ww(V::rects[i], c.AX);
		}
	}
	for (; ; ) {
		call(N_light_update);
		ww(V::scrollSpeed, 0x4000);
		ww(V::scrollSpeedHi, 0);
		call(N_scroll_update);
		{
			u16 t1 = rw(V::scrollPos);
			u16 t2 = rw(V::scrollPosHi);
			c.AX = t1;
			c.DX = t2;
		}
		u32 p = (((u32)(c.DX) << 16) | (u32)(c.AX));
		if (rb(V::screenMode) != 2) {
			if ((int)(p) < 0x29E000) {
				continue;
			}
			p -= 0x29E000;
		}
		if ((int)(p) >= 0x172000) {
			p -= 0x172000;
			c.AX = (u16)(p);
			c.DX = (u16)((p >> 16));
			break;
		}
	}
	serveBall();
}

void Ball::serveBall() {
	c.SI = V::playerRecords;
	c.BX = (u16)((u16)(rb(V::playerNumber)) << 1);
	c.AX = rw((u16)(c.BX + c.SI));
	ww(V::playerRecord, c.AX);
	wb(V::ballHeld, 0);
	// the original's serve: a pause, the serve jingle (music 3), the
	// ball's sound (effect 5), the music that waits for the plunger
	// (music 1), the panel text for 46h frames; then the ball
	int serveFrame = -1;
	if (QuickServe) {
		wb(V::musicRequest, 3);
		serveFrame = 0;
	} else {
		waitFrames(0x69);
		wb(V::musicRequest, 3);
		waitFrames(0xB4);
		wb(V::effectRequest, 5);
		waitFrames(0x2D);
		wb(V::musicRequest, 1);
		ww(V::tallyTimer, 0x46);
		for (; ; ) {
			call(N_serve_panel_text);
			call(N_light_update);
			ww(V::tallyTimer, (u16)(rw(V::tallyTimer) - 1));
			if (rw(V::tallyTimer) == 0) {
				break;
			}
		}
		waitFrames(0x0F);
	}
	ballSpriteOn(true);
	// the original keeps the flippers still until the ball leaves the
	// lane; the quick serve gives them to the player at once
	if (!QuickServe) {
		wb(V::flippersOff, 0xFF);
	}
	call(N_ball_frame);
	for (; ; ) {
		// the quick serve: the jingle's sound and music on its own time,
		// while the player has the ball
		if (serveFrame >= 0) {
			switch (serveFrame) {
			case 0xB4:
			{
				wb(V::effectRequest, 5);
			} break;
			case (0xB4 + 0x2D):
			{
				wb(V::musicRequest, 1);
			} break;
			}
			serveFrame++;
		}
		ww(V::tickCounter, (u16)(rw(V::tickCounter) + 1));
		{
			const u16 list3[] = {N_scroll_follow_ball, N_ball_frame, N_plunger_update, N_light_update, N_check_tilt};
			for (int n4 = 0; n4 < COUNT(list3); n4++) {
				const auto r = list3[n4];
				call(r);
			}
		}
		wb(V::nudgeCount, 0);
		call(N_serve_panel_text);
		call(N_scroll_update);
		if (escPressed()) {
			call(N_clear_keyboard_state);
			wb(V::musicAll, 0);
			ww(V::gameState, 2);
			ballSpriteOn(false);
			return;
		}
		c.AX = rw(V::plungerExitX);
		if ((s16)((u16)(rw(V::screenX) - c.AX)) < 0) {
			break;
		}
	}
	wb(V::extraBalls, 0);
	wb(V::musicRequest, 0);
	ww(V::gameState, 5);
	wb(V::flippersOff, 0);
}

// servePanelText draws the panel text while a ball waits in the plunger
// lane: the ball number and the player digits with the current player
// blinking; "player n" blinking after an extra ball or a lock release.
void Ball::servePanelText() {
	auto digit = [&](u16 di) {
		c.DI = di;
		c.SetDL((u8)(rb(V::playerNumber) + 0x31));
		wb((u16)(c.DI + 0x13), c.DL());
	};
	auto blink = [&](auto text) {
		c.DI = V::blankText;
		if (rb(V::serveBlink) != 0) {
			text();
		}
		wb(V::serveBlink, (u8)~rb(V::serveBlink));
		call(N_show_text);
	};
	if (rb(V::lockChanged) != 0) {
		blink([&]() {
			digit(V::playerUpText);
		});
		return;
	}
	c.DI = V::ballTextServe;
	if (rb(V::extraBalls) != 0) {
		blink([&]() {
			digit(rw(V::serveMessage));
		});
		return;
	}
	c.SetDL((u8)(rb(V::ballsPlayed) + 0x31));
	wb((u16)(c.DI + 0x0F), c.DL());
	c.SI = c.DI;
	c.SetDL(rb(V::lastPlayer));
	for (c.SetCL(0x31); ; ) {
		wb(c.SI, c.CL());
		c.SI++;
		c.SetCL((u8)(c.CL() + 1));
		c.SetDL((u8)(c.DL() - 1));
		if ((s8)(c.DL()) < 0) {
			break;
		}
	}
	wb(V::serveBlinkTimer, (u8)(rb(V::serveBlinkTimer) - 1));
	if (rb(V::serveBlinkTimer) == 0) {
		wb(V::serveBlink, (u8)~rb(V::serveBlink));
		wb(V::serveBlinkTimer, 0x14);
	}
	if (rb(V::serveBlink) != 0) {
		c.BX = (u16)(rb(V::playerNumber));
		wb((u16)(c.BX + c.DI), 0x20);
	}
	call(N_show_text);
}

