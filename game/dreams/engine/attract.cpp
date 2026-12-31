// Made from internal/port/attract.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

// The attract mode (game state 2) and the start of a new game.
// stateAttract (game state 2): the table is reset, then the attract
// mode runs (messages, scrolling, on table 0 the light tour) until F1-F8
// start a game for that many players, or Esc and a yes quit (state 0).
void Ball::stateAttract() {
	ballSpriteOn(false);
	call(N_light_groups_clear_all);
	ww(V::scrollSpeed, 0);
	ww(V::scrollSpeedHi, 0);
	c.BX = V::layerLo;
	call(N_build_collision_index);
	wb(V::detailLayer, 0x80);
	wb(V::attractLights, 0xFF);
	wb(V::quitRequest, 0);
	wb(V::attractTourOn, 0);
	wb(V::serveBlinkTimer, 1);
	wb(V::playerNumber, 0);
	wb(V::lastPlayer, 0xFF);
	wb(V::playerBit, 1);
	c.AX = rw(V::attractMessages);
	ww(V::attractMessagePtr, c.AX);
	c.AX = rw(V::attractTour);
	ww(V::attractTourPtr, c.AX);
	c.BX = rw(rw(V::attractMessagePtr));
	wb((u16)(c.BX + 1), 0);
	wb(V::flippersOff, 0xFF);
	ballSpriteOn(false);
	for (; ; ) {
		{
			const u16 list1[] = {N_attract_keys, N_ball_frame, N_flipper_sprites, N_sprite_rects, N_attract_step};
			for (int n2 = 0; n2 < COUNT(list1); n2++) {
				const auto r = list1[n2];
				call(r);
			}
		}
		if (rb(V::quitRequest) != 0) {
			call(N_confirm_quit);
			if (c.CF) {
				wb(V::musicAll, 0x80);
				call(N_sound_driver_unload);
				ww(V::gameState, 0);
				return;
			}
		}
		if (rb(V::lastPlayer) != 0xFF) {
			break;
		}
	}
	wb(V::attractScrollDown, 0);
	c.DI = V::blankText;
	call(N_show_text);
	wb(V::musicRequest, 0x80);
	waitFrames(5);
	wb(V::musicRequest, 2);
	waitFrames(0x23);
	startGame();
}

// startGame scrolls the table down to the plunger lane, then starts a
// new game with its first ball (state 3). Game over enters it too, when
// a game is started during the high score display.
void Ball::startGame() {
	for (; ; ) {
		call(N_light_update);
		ww(V::scrollSpeed, 0xC000);
		ww(V::scrollSpeedHi, 0);
		call(N_scroll_update);
		{
			u16 t3 = rw(V::scrollPos);
			u16 t4 = rw(V::scrollPosHi);
			c.AX = t3;
			c.DX = t4;
		}
		u32 end = 0x29E000;
		if (rb(V::screenMode) == 2) {
			end = 0x172000;
		}
		u32 p = (((u32)(c.DX) << 16) | (u32)(c.AX));
		c.AX = (u16)((p - end));
		c.DX = (u16)((((p - end)) >> 16));
		if ((int)(p) >= (int)(end)) {
			break;
		}
	}
	wb(V::attractTourOn, 0);
	wb(V::attractLights, 0);
	for (int i = 0; i < 4; i++) {
		call(N_light_update);
	}
	call(N_new_game);
	call(N_prepare_ball);
	ww(V::gameState, 3);
}

// attractKeys reads the attract mode keys: Esc asks to quit; F1-F8 set
// last_player to 0-7, which starts a game for that many players.
void Ball::attractKeys() {
	c.BX = V::keyState;
	{
		const u16 list5[] = {0x200, 0x807, 0x1007, 0x2007, 0x4007, 0x8007, 0x108, 0x208, 0x408};
		for (int i = 0; i < COUNT(list5); i++) {
			const auto k = list5[i];
			c.AX = k;
			c.SetAL(rb((u16)(c.BX + (u16)(c.AL()))));
			if ((c.AH() & c.AL()) == 0) {
				continue;
			}
			if (i == 0) {
				wb(V::quitRequest, 0xFF);
			} else {
				wb(V::lastPlayer, (u8)((i - 1)));
			}
			return;
		}
	}
}

// attractStep is one frame of the attract mode. On table 0 the light
// tour shows its entries in turn (message, light list, scroll position),
// with a pause of 10h frames between them; otherwise the attract messages
// play while the table scrolls up and down. After the last message the
// tour starts.
void Ball::attractStep() {
	if ((rb(V::tableNumber) == 0) && (rb(V::attractTourOn) != 0)) {
		if (rb(V::tourPause) != 0) {
			wb(V::tourPause, (u8)(rb(V::tourPause) - 1));
			call(N_tour_scroll);
			wb(V::attractLights, 0);
			call(N_light_update);
			wb(V::attractLights, 0xFF);
			return;
		}
		c.BX = rw(V::attractTourPtr);
		c.DI = rw(c.BX);
		c.AX = rw((u16)(c.BX + 2));
		ww(V::attractLightList, c.AX);
		c.AX = rw((u16)(c.BX + 4));
		ww(V::tourScrollY, c.AX);
		call(N_play_idle_message);
		if (c.ZF) {
			c.AX = rw((u16)(c.BX + 6));
			if ((s16)(c.AX) >= 0) {
				ww(V::attractTourPtr, (u16)(rw(V::attractTourPtr) + 6));
				call(N_light_groups_clear_all);
				wb(V::tourPause, 0x10);
				c.BX = rw(rw(V::attractTourPtr));
				wb((u16)(c.BX + 1), 0);
				return;
			}
			c.BP = rw(V::attractTour);
			ww(V::attractTourPtr, c.BP);
			wb(V::attractTourOn, 0);
			c.BX = rw(rw(V::attractTourPtr));
			wb((u16)(c.BX + 1), 0);
		}
		call(N_tour_scroll);
		call(N_attract_lights_step);
		return;
	}
	call(N_attract_scroll);
	call(N_light_update);
	c.BX = rw(V::attractMessagePtr);
	c.DI = rw(c.BX);
	call(N_play_idle_message);
	if (!c.ZF) {
		return;
	}
	c.AX = rw((u16)(c.BX + 2));
	if ((s16)(c.AX) < 0) {
		c.BP = rw(V::attractMessages);
		ww(V::attractMessagePtr, c.BP);
		wb(V::attractTourOn, 0xFF);
		call(N_light_groups_clear_all);
		wb(V::tourPause, 0x10);
	} else {
		ww(V::attractMessagePtr, (u16)(rw(V::attractMessagePtr) + 2));
	}
	c.BX = rw(rw(V::attractMessagePtr));
	wb((u16)(c.BX + 1), 0);
}

// scrollBy moves the scroll position by d (32 bits).
void Ball::scrollBy(int d) {
	u32 p = (((u32)(rw(V::scrollPosHi)) << 16) | (u32)(rw(V::scrollPos)));
	p += (u32)(d);
	ww(V::scrollPos, (u16)(p));
	ww(V::scrollPosHi, (u16)((p >> 16)));
}

// tourScroll scrolls a row toward the tour entry's position (in the
// short screen mode 7Eh rows less), then shows the scroll position.
void Ball::tourScroll() {
	c.DX = rw(V::tourScrollY);
	if (rb(V::screenMode) == 2) {
		c.CX = (u16)(c.DX - 0x7E);
		if ((s16)(c.CX) >= 0) {
			c.DX = c.CX;
		}
	}
	c.DX >>= 3;
	{
		u16 hi = rw(V::scrollPosHi);
		if (c.DX != hi) {
			if ((s16)((u16)(c.DX - hi)) >= 0) {
				scrollBy(0x2000);
			} else {
				scrollBy(-0x2000);
			}
		}
	}
	call(N_show_scroll);
}

// attractScroll scrolls the attract mode a row down the table to its end,
// then back up to the top, and shows the scroll position.
void Ball::attractScroll() {
	u16 hi = rw(V::scrollPosHi);
	if (rb(V::attractScrollDown) == 0) {
		u16 end = 0x29;
		if (rb(V::screenMode) == 2) {
			end = 0x17;
		}
		if ((s16)((u16)(hi - end)) < 0) {
			scrollBy(0x2000);
			call(N_show_scroll);
			return;
		}
	} else {
		if (hi != 0) {
			scrollBy(-0x2000);
			call(N_show_scroll);
			return;
		}
	}
	wb(V::attractScrollDown, (u8)~rb(V::attractScrollDown));
	call(N_show_scroll);
}

// showScroll sets the screen start to the scroll row (shaken by the
// nudge) and waits for the frame.
void Ball::showScroll() {
	c.AX = (u16)((u16)(scrollRow() * 0x50) + 0x780);
	c.DX = 0x780;
	switch (rb(V::nudgePhase)) {
	case 1:
	{
		c.AX += 0x50;
	} break;
	case 2:
	{
		c.AX -= 0x50;
	} break;
	}
	ww(V::screenStart, c.AX);
	call(N_set_screen_start);
}

void Ball::attractLightsStep() {
	call(N_light_animate);
	call(N_light_refresh_attract);
}

// lightRefreshAttract shows the lights of attract_light_list by their
// blink state alone, at most 10 lamps a frame.
void Ball::lightRefreshAttract() {
	auto lamp = [&](u16 name) {
		u16 bx = c.BX;
		u16 cx = c.CX;
		u16 di = c.DI;
		call(name);
		c.BX = bx;
		c.CX = cx;
		c.DI = di;
	};
	c.DI = V::attractLightList;
	c.CX = 10;
	for (; ; ) {
		c.AX = rw(c.DI);
		c.DI += 2;
		if ((s16)(c.AX) < 0) {
			return;
		}
		c.BX = c.AX;
		c.AX = rw(c.BX);
		if (c.AX == 0) {
			continue;
		}
		for (c.BX = c.AX; ; c.BX = rw((u16)(c.BX + 6))) {
			c.SetDL(rb((u16)(c.BX + 2)));
			c.SI = rw((u16)(c.BX + 4));
			if (c.SI != 0) {
				if (c.DL() != 0) {
					lamp(N_lamp_on_color);
				} else {
					lamp(N_copy_palette_entry);
				}
			}
			{
				c.CX--;
				if (c.CX == 0) {
					return;
				}
			}
			if (rw((u16)(c.BX + 6)) == 0) {
				break;
			}
		}
	}
}

// newGame resets the 8 player records, the rules, the jackpot and the
// ball count for a new game; the random seeds come from the tick counter.
void Ball::newGame() {
	ww(V::hole2, 0);
	ww(V::hole3, 0);
	call(N_reset_players);
	c.BX = V::ballTextServe;
	for (u16 i = 0x0; i < 8; i += 2) {
		ww((u16)(c.BX + i), 0x2020);
	}
	for (u16 i = 0x0; i < 8; i += 2) {
		c.AX = rw((u16)(V::jackpotStart + i));
		ww((u16)(V::jackpot + i), c.AX);
		ww((u16)(V::shownScore + i), c.AX);
	}
	for (u16 i = 0x0; i < 8; i++) {
		c.SI = (u16)(V::playerRecordsData + (u16)(i * recordSize));
		call(N_clear_record_scores);
	}
	wb(V::playerBit, 1);
	ww(V::playerRecord, V::playerRecordsData);
	wb(V::playerNumber, 0);
	c.AX = rw(V::tickCounter);
	wb(V::randomSeedA, c.AL());
	c.SetAL((u8)~c.AL());
	wb(V::randomSeedB, c.AL());
	c.SetAL(rb(V::options));
	wb(V::ballsLeft, c.AL());
	wb(V::ballsPerGame, c.AL());
	wb(V::extraBalls, 0);
	wb(V::ballsPlayed, 0);
	wb(V::quitRequest, 0);
	wb(V::lockChanged, 0);
}

void Ball::clearRecordScores() {
	for (u16 i = 0x0; i < 0x18; i += 2) {
		ww((u16)(c.SI + i), 0);
	}
}

// resetPlayers clears the shown lights of all 8 player records and
// resets the lights, modes and timers for a new game.
void Ball::resetPlayers() {
	for (u16 i = 0x0; i < 8; i++) {
		c.DI = (u16)(V::playerRecordsData + (u16)(i * recordSize));
		call(N_clear_shown_lights);
	}
	{
		const u16 list6[] = {N_light_groups_clear_all, N_reset_modes_for_game, N_clear_mode_timers, N_table_game_start};
		for (int n7 = 0; n7 < COUNT(list6); n7++) {
			const auto r = list6[n7];
			call(r);
		}
	}
}

// clearShownLights zeroes the shown-light words of record DI (rep stosw).
void Ball::clearShownLights() {
	c.DI += 0x18;
	c.ES = c.DS;
	c.AX = 0;
	for (c.CX = 0x40; c.CX != 0; c.CX--) {
		ww(c.DI, 0);
		c.DI += 2;
	}
}

void Ball::tableGameStart() {
	if (rb(V::tableNumber) == 3) {
		c.BX = V::table3GameRecord;
		wb((u16)(c.BX + 0x22), 0xFF);
	}
}

