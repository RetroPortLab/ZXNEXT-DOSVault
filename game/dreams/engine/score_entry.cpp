// Made from internal/port/score_entry.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

// enterHighScore takes the score of player record SI (6 BCD bytes, low
// first) into entry_score (high first) and enters it in the high scores.
void Ball::enterHighScore() {
	u16 ax = c.AX;
	u16 bx = c.BX;
	u16 cx = c.CX;
	u16 si = c.SI;
	u16 di = c.DI;
	u16 ds = c.DS;
	u16 es = c.ES;
	c.ES = c.DS;
	c.DI = (u16)(V::entryScore + 5);
	for (c.CX = 3; c.CX != 0; c.CX--) {
		c.BX = rw(c.SI);
		wb(c.DI, c.BL());
		wb((u16)(c.DI - 1), c.BH());
		c.SI += 2;
		c.DI -= 2;
	}
	call(N_insert_high_score);
	c.AX = ax;
	c.BX = bx;
	c.CX = cx;
	c.SI = si;
	c.DI = di;
	c.DS = ds;
	c.ES = es;
}

// insertHighScore finds the rank of entry_score among the 4 high scores
// of this table (9-byte rows: 3 initials, 6 score bytes), moves the lower
// rows down, lets the player enter initials and writes the row. As in
// the original, beating the third score overwrites that row instead of
// moving it down, and an equal score does not count. The first high
// score of a game plays jingle 28h and waits for the driver to take it.
void Ball::insertHighScore() {
	u16 ax = c.AX;
	u16 bx = c.BX;
	u16 cx = c.CX;
	u16 ds = c.DS;
	u16 es = c.ES;
	u16 si = c.SI;
	u16 di = c.DI;
	Later later1([&]() {
		c.AX = ax;
		c.BX = bx;
		c.CX = cx;
		c.DS = ds;
		c.ES = es;
		c.SI = si;
		c.DI = di;
	});
	c.ES = c.DS;
	u16 table = (u16)(V::hiscoreTable + (u16)((u16)(rb(V::tableNumber)) * 0x24));
	c.SI = (u16)(table + 3);
	c.DI = V::entryScore;
	auto higher = [&]() -> bool {
		call(N_compare_score);
		return c.CX == 1;
	};
	if (higher()) {
		c.BX = 0;
	} else if (([&]() -> bool {
		c.SI += 9;
		return higher();
	})()) {
		c.BX = 1;
	} else if (([&]() -> bool {
		c.SI += 9;
		return higher();
	})()) {
		c.BX = 3;
	} else {
		c.BX = 3;
		c.SI += 9;
		call(N_compare_score);
		if (c.CX == 2) {
			return;
		}
	}
	if (rb(V::newHighScore) == 0) {
		wb(V::musicRequest, 0x28);
		// the driver takes the request in its timer tick; without the
		// driver the original would wait forever
		for (; (rb(V::musicRequest) != 0xFF) && (rb(V::soundDriverActive) != 0); ) {
			call(N_wait_vsync);
		}
		wb(V::newHighScore, (u8)~rb(V::newHighScore));
	}
	c.WW(SAVE, 3, 1);
	c.DX = (u16)(3 - c.BX);
	c.CX = c.DX;
	if (c.CX != 0) {
		c.DX--;
		// rows from the third up move one row down
		u16 src = (u16)((u16)(table + (u16)(2 * 9)) + 8);
		for (; c.CX != 0; c.CX--) {
			for (u16 i = 0x0; i < 9; i++) {
				wb((u16)((u16)(src + 9) - i), rb((u16)(src - i)));
			}
			src -= 9;
		}
		c.DF = false;
	}
	{
		u16 t2 = c.DI;
		u16 t3 = c.SI;
		c.SI = t2;
		c.DI = t3;
	}
	call(N_enter_initials);
	u16 row = (u16)(c.DI - 3);
	for (u16 i = 0x0; i < 3; i++) {
		wb((u16)(row + i), rb((u16)(V::entryInitials + i)));
	}
	for (u16 i = 0x0; i < 6; i++) {
		wb((u16)((u16)(row + 3) + i), rb((u16)(c.SI + i)));
	}
}

// compareScore compares the BCD scores at SI (high score) and DI (entry),
// high byte first: CX 1 when the entry is higher, else 2.
void Ball::compareScore() {
	for (u16 i = 0x0; i < 6; i++) {
		u8 e = rb((u16)(c.DI + i));
		u8 h = rb((u16)(c.SI + i));
		c.Sub8(e, h, false);
		if (e > h) {
			c.CX = 1;
			return;
		}
		if (e < h) {
			break;
		}
	}
	c.CX = 2;
}

// enterInitials lets the player pick 3 initials: the flippers step
// through letter_set, the nudge key takes the letter shown, Esc leaves
// the initials blank. The letter blinks, 3 frames on and 3 off. As in
// the Fantasies port, a letter or digit typed on the keyboard is taken
// at once (not in PD.EXE; the flippers stay for gamepads).
void Ball::enterInitials() {
	u16 ax = c.AX;
	u16 bx = c.BX;
	u16 cx = c.CX;
	u16 ds = c.DS;
	u16 es = c.ES;
	u16 di = c.DI;
	u16 si = c.SI;
	Later later4([&]() {
		c.AX = ax;
		c.BX = bx;
		c.CX = cx;
		c.DS = ds;
		c.ES = es;
		c.DI = di;
		c.SI = si;
	});
	Host->Initials = true;
	Later later5([&]() {
		Host->Initials = false;
	});
	c.DI = V::entryText;
	call(N_show_text);
	wb(V::entryLetter, 0);
	wb(V::textColumn, 0x10);
	for (; ; ) {
		if (keyBit(0x200)) {
			call(N_clear_keyboard_state);
			for (u16 i = 0x0; i < 3; i++) {
				wb((u16)(V::entryInitials + i), 0x20);
			}
			return;
		} else if (keyBit(rw(V::keyLeft))) {
			s8 l = (s8)((s8)(rb(V::entryLetter)) - 1);
			if (l < 0) {
				l = 0x24;
			}
			wb(V::entryLetter, (u8)(l));
		} else if (keyBit(rw(V::keyRight))) {
			s8 l = (s8)((s8)(rb(V::entryLetter)) + 1);
			if (l > 0x24) {
				l = 0;
			}
			wb(V::entryLetter, (u8)(l));
		} else if (typedLetter() || keyBit(rw(V::keyNudge))) {
			call(N_clear_keyboard_state);
			c.DX = (u16)(rb((u16)(V::letterSet + (u16)(rb(V::entryLetter)))));
			call(N_draw_char);
			u8 col = rb(V::textColumn);
			wb((u16)((u16)(V::entryInitials + (u16)(col)) - 0x10), c.DL());
			if ((s8)(col) >= 0x12) {
				return;
			}
			wb(V::textColumn, (u8)(col + 1));
			wb(V::entryLetter, 0);
		}
		c.SI = (u16)(V::letterSet + (u16)(rb(V::entryLetter)));
		waitFrames(3);
		c.SetDL(rb(c.SI));
		call(N_draw_char);
		waitFrames(3);
		c.SetDL(0x20);
		call(N_draw_char);
	}
}

// scanLetters are the set 1 make codes of A-Z and 0-9.
static const Two<u8, u8> scanLetters[] = {{0x1E, 'A'}, {0x30, 'B'}, {0x2E, 'C'}, {0x20, 'D'}, {0x12, 'E'}, {0x21, 'F'}, {0x22, 'G'}, {0x23, 'H'}, {0x17, 'I'}, {0x24, 'J'}, {0x25, 'K'}, {0x26, 'L'}, {0x32, 'M'}, {0x31, 'N'}, {0x18, 'O'}, {0x19, 'P'}, {0x10, 'Q'}, {0x13, 'R'}, {0x1F, 'S'}, {0x14, 'T'}, {0x16, 'U'}, {0x2F, 'V'}, {0x11, 'W'}, {0x2D, 'X'}, {0x15, 'Y'}, {0x2C, 'Z'}, {0x0B, '0'}, {0x02, '1'}, {0x03, '2'}, {0x04, '3'}, {0x05, '4'}, {0x06, '5'}, {0x07, '6'}, {0x08, '7'}, {0x09, '8'}, {0x0A, '9'}};
// typedLetter reports a letter or digit key that is down and in
// letter_set, and makes it the letter shown.
bool Ball::typedLetter() {
	for (const auto &kv : scanLetters) {
		u8 code = kv.a;
		u8 ch = kv.b;
		if ((rb((u16)(V::keyState + (u16)((u8)(code >> 3)))) & ((u8)(1 << ((code & 7))))) == 0) {
			continue;
		}
		for (u16 i = 0x0; i <= 0x24; i++) {
			if (rb((u16)(V::letterSet + i)) == ch) {
				wb(V::entryLetter, (u8)(i));
				return true;
			}
		}
	}
	return false;
}

// checkHighScores runs the high score entry for each player, first to
// last.
void Ball::checkHighScores() {
	wb(V::newHighScore, 0);
	c.BX = V::playerRecords;
	c.CX = (u16)((u16)(rb(V::lastPlayer)) + 1);
	for (; ; ) {
		c.DX = (u16)((u16)((u16)(rb(V::lastPlayer)) + 1) - c.CX);
		c.SI = rw((u16)(c.BX + (u16)(c.DX << 1)));
		c.Add16(c.SI, 0, false);
		c.SetDL(c.Add8(c.DL(), 0x31, false));
		wb(V::hiscoreDigit, c.DL());
		call(N_enter_high_score);
		{
			c.CX--;
			if (c.CX == 0) {
				return;
			}
		}
	}
}

// hiscoreTexts writes the 4 high scores of this table (9-byte records:
// 3 initials and a 6-byte BCD score, high byte first) into their panel
// texts, leading zeros blank, a zero score as a single 0.
void Ball::hiscoreTexts() {
	c.AX = c.DS;
	c.ES = c.AX;
	c.SetAL(rb(V::tableNumber));
	c.SetDL(0x24);
	c.AX = (u16)((u16)(c.AL()) * (u16)(c.DL()));
	c.SI = (u16)(V::hiscoreTable + c.AX);
	for (u16 i = 0x0; i < 4; i++) {
		c.DI = (u16)(V::hiscoreText + (u16)(i * 0x15));
		for (c.CX = 3; c.CX != 0; c.CX--) {
			wb(c.DI, rb(c.SI));
			c.SI++;
			c.DI++;
		}
		c.DI += 2;
		c.SetAH(0);
		for (c.CX = 6; c.CX != 0; c.CX--) {
			c.SetAL(rb(c.SI));
			c.SetDL((u8)(c.AL() >> 4));
			c.SetAL((c.AL() & 0x0F));
			c.SetAH((c.AH() | c.DL()));
			if (c.AH() == 0) {
				c.SetDL(0x20);
			} else {
				c.SetDL((u8)(c.DL() + 0x30));
			}
			wb(c.DI, c.DL());
			c.DI++;
			c.SetAH((c.AH() | c.AL()));
			if (c.AH() == 0) {
				c.SetAL(0x20);
			} else {
				c.SetAL((u8)(c.AL() + 0x30));
			}
			wb(c.DI, c.AL());
			c.DI++;
			c.SI++;
		}
		if ((rb((u16)(c.SI - 1)) & 0x0F) == 0) {
			wb((u16)(c.DI - 1), 0x30);
		}
	}
}

