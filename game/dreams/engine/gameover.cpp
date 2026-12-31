// Made from internal/port/gameover.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

// Game over (state 7) and the high score texts.
// stateGameOver (game state 7): each player enters a high score if they
// made one, then the final scores of the players are shown in turn
// with "game over" between them, four rounds, and the game goes back to
// the attract mode. F1-F8 start a new game right away; Esc asks to quit.
void Ball::stateGameOver() {
	call(N_check_high_scores);
	call(N_hiscore_texts);
	if (QuickServe && (rb(V::newHighScore) != 0)) {
		// the original writes the scores only when the table quits; the host
		// can end sooner
		call(N_save_hiscores);
	}
	Host->Scored = true;
	Later later1([&]() {
		Host->Scored = false;
	});
	if (rb(V::newHighScore) == 0) {
		wb(V::musicRequest, 5);
	}
	wb(V::newHighScore, 0);
	call(N_light_groups_clear_all);
	wb(V::ballsPlayed, 0);
	wb(V::attractLights, 0xFF);
	ballSpriteOn(false);
	c.SetDL(rb(V::lastPlayer));
	wb(V::gameOverLast, c.DL());
	wb(V::lastPlayer, 0xFF);
	// show runs one frame loop of n frames; false when the state is left
	auto show = [&](u16 n) -> bool {
		bool left{};
		ww(V::tallyTimer, n);
		for (; ; ) {
			{
				const u16 list102[] = {N_attract_keys, N_flipper_sprites, N_light_update, N_sprite_rects, N_attract_scroll};
				for (int n103 = 0; n103 < COUNT(list102); n103++) {
					const auto r = list102[n103];
					call(r);
				}
			}
			if (rb(V::quitRequest) != 0) {
				call(N_confirm_quit);
				if (c.CF) {
					call(N_sound_driver_unload);
					ww(V::gameState, 0);
					return true;
				}
			}
			if (rb(V::lastPlayer) != 0xFF) {
				ballSpriteOn(true);
				c.DI = V::blankText;
				call(N_show_text);
				wb(V::musicRequest, 2);
				wb(V::attractLights, 0);
				startGame();
				return true;
			}
			ww(V::tallyTimer, (u16)(rw(V::tallyTimer) - 1));
			if (rw(V::tallyTimer) == 0) {
				return false;
			}
		}
	};
	for (ww(V::gameOverRounds, 4); ; ) {
		c.DX = (u16)((u16)(rb(V::gameOverLast)) + 1);
		for (ww(V::gameOverPlayer, c.DX); ; ) {
			c.DX = rw(V::gameOverPlayer);
			c.BX = rw((u16)((u16)(((u16)(c.DX - 1)) << 1) + V::playerRecords));
			ww(V::playerRecord, c.BX);
			c.DI = V::finalText;
			c.SetDL((u8)(c.DL() + 0x30));
			wb((u16)(c.DI + 7), c.DL());
			call(N_show_text);
			call(N_show_player_score);
			if (show(0x46)) {
				return;
			}
			c.DI = rw(V::gameOverMessage);
			call(N_show_text);
			if (show(0x11)) {
				return;
			}
			ww(V::gameOverPlayer, (u16)(rw(V::gameOverPlayer) - 1));
			if (rw(V::gameOverPlayer) == 0) {
				break;
			}
		}
		ww(V::gameOverRounds, (u16)(rw(V::gameOverRounds) - 1));
		if (rw(V::gameOverRounds) == 0) {
			break;
		}
	}
	ww(V::gameState, 2);
}

