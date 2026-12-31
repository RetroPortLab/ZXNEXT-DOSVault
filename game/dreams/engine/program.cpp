// Made from internal/port/program.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

// startTable enters one table program. The engine provides the selection
// in the command tail and manages the transition back to the menu.
void Ball::startTable() {
	c.DS = DATA;
	c.ES = 0x100;
	c.BX = 0x1a40;
	if (dreams2) {
		c.BX = 0x1a4a;
	}
	c.SetAH(0x4a);
	c.Int(0x21);
	if (c.CF) {
		c.AX = 3;
		c.Int(0x10);
		c.AX = 0x4c01;
		c.Int(0x21);
		return;
	}
	c.ES = DATA;
	c.BX = 0x100;
	parseTable();
	if (c.CF) {
		fatalExit();
		return;
	}
	u8 table = c.BL();
	c.DF = false;
	for (u16 i = V::workStart; i < V::flippersSeg; i++) {
		wb(i, 0);
	}
	c.AX = 0x13;
	c.Int(0x10);
	installKeyboard();
	wb(V::musicAll, noRequest);
	wb(V::effectRequest, noRequest);
	wb(V::musicRequest, noRequest);
	wb(V::tableNumber, table);
	ww(V::videoCallback, N_idle_video_callback);
	wb(V::gameRunning, 0);
	loadHighScores();
	clearKeyboardState();
	ww(V::gameState, 1);
	loadOptions();
	mainLoop();
}

// Only four table slots exist. Do not let a malformed command tail
// select a record past the last extension or module descriptor.
void Ball::parseTable() {
	c.CF = true;
	for (u16 i = 0, e1 = (u16)(c.RB(c.BX, 0x80)); i < e1; i++) {
		u8 ch = c.RB(c.BX, (u16)(0x81 + i));
		if (ch == ' ') {
			continue;
		}
		if ((ch >= '0') && (ch <= '3')) {
			c.SetAL((u8)(ch - '0'));
			c.SetBL(c.AL());
			c.CF = false;
		}
		return;
	}
}

// Continue runs the table from its current state, in a restored machine.
void Ball::Continue() {
	mainLoop();
}

void Ball::mainLoop() {
	for (; ; ) {
		u16 state = (rw(V::gameState) & 15);
		if (OnState != nil) {
			OnState(state);
		}
		c.BX = rw((u16)(V::stateTable + (u16)(2 * state)));
		callAt(c.BX);
	}
}

void Ball::fatalExit() {
	unloadSound();
	c.AX = 3;
	c.Int(0x10);
	if (dreams2) {
		c.AX = 210;
		waitFrameCount();
	}
	exitProgram();
}

void Ball::exitProgram() {
	restoreKeyboard();
	c.CX = (u16)(256 * 3);
	fillPalette();
	clearVideoMemory();
	c.AX = 0x4c00;
	c.Int(0x21);
}

// Slot 12 is present in the state table even though the supported games
// never select it during ordinary play. Show player one's twelve digits
// and wait for the message to finish before reloading.
void Ball::unusedScoreState() {
	u16 dst = (u16)(rw((u16)(V::unusedScoreMessage + 4)) + 0x24);
	for (u16 i = 0; i < 0x6; i++) {
		u8 value = rb((u16)((u16)(V::playerRecordsData + 5) - i));
		wb((u16)(dst + (u16)(2 * i)), (u8)('0' + ((u8)(value >> 4))));
		wb((u16)((u16)(dst + (u16)(2 * i)) + 1), (u8)('0' + ((value & 15))));
	}
	ww(V::currentMessage, V::unusedScoreMessage);
	for (; rw(V::currentMessage) != 0; ) {
		waitVsync();
		holdAward();
	}
	c.DI = V::unusedScoreText;
	showText();
	c.AX = 210;
	waitFrameCount();
	unloadSound();
	ww(V::gameState, 11);
}

// stateLoadTable prepares the selected playfield with the display disabled,
// installs sound, then makes the table palette visible for attract mode.
void Ball::stateLoadTable() {
	{
		const u16 list2[] = {N_video_display_off, N_load_table_files, N_table_setup, N_init_table_lamps, N_index_flipper_shapes, N_init_playfield, N_video_display_off, N_hiscore_texts};
		for (int n3 = 0; n3 < COUNT(list2); n3++) {
			const auto name = list2[n3];
			call(name);
		}
	}
	wb(V::musicAll, 0);
	ww(V::gameState, 2);
	ww(V::videoCallback, N_flush_palette);
	call(N_sound_driver_install);
	if (!c.CF) {
		call(N_sound_driver_init);
	}
	if (c.CF) {
		call(N_fatal_error_exit);
		return;
	}
	c.AX = LAMPS;
	c.ES = c.AX;
	c.SI = rw(V::tablePaletteOffset);
	call(N_set_palette);
	call(N_video_display_on);
	ww(V::tableStartWord, 0x5208);
}

void Ball::stateReload() {
	ww(V::gameState, 1);
}

void Ball::stateQuit() {
	call(N_save_hiscores);
	ww(V::gameState, 10);
}

