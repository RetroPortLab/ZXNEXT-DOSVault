// Made from internal/port/text.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

// Panel text. drawPanelGlyph paints one character at text_column in the
// four VGA planes. Texts end with FFh.
// drawChar draws DL at the current column and moves to the next one.
void Ball::drawChar() {
	call(N_draw_char);
	wb(V::textColumn, (u8)(rb(V::textColumn) + 1));
}

// showText draws text DI from column 0. Registers are kept; ZF comes
// from mode_busy_flag.
void Ball::showText() {
	Regs save = regs();
	wb(V::textColumn, 0);
	for (; ; ) {
		c.SetDL(rb(c.DI));
		c.DI++;
		if (c.DL() == 0xFF) {
			break;
		}
		drawChar();
	}
	setRegs(save);
	c.Sub8(rb(V::modeBusy), 0, false);
}

// showScore draws n BCD bytes at bx (most significant last) from
// column col, blanking leading zeros; a zero score shows a single 0.
void Ball::showScore(u16 bx, u8 col, u16 n) {
	c.BX = bx;
	wb(V::textColumn, col);
	c.CX = n;
	c.AX = 0;
	auto digit = [&](u8 d) {
		c.AX |= (u16)((u16)(d) << 8);
		if (c.AH() == 0) {
			c.SetDL(' ');
		} else {
			c.SetDL((u8)(d + '0'));
		}
		drawChar();
	};
	for (; c.CX != 0; c.CX--) {
		c.SI = (u16)(c.CX - 1);
		u8 by = rb((u16)(c.BX + c.SI));
		c.SetAL((by & 0x0F));
		digit((u8)(by >> 4));
		digit(c.AL());
	}
	if ((rb((u16)(c.BX + c.SI)) & 0x0F) == 0) {
		wb(V::textColumn, (u8)(rb(V::textColumn) - 1));
		c.SetDL('0');
		call(N_draw_char);
	}
}

void Ball::showPlayerScore() {
	showScore(rw(V::playerRecord), 8, 6);
}

void Ball::showTotalScore() {
	showScore((u16)(rw(V::playerRecord) + 8), 10, 5);
}

void Ball::showTallyScore() {
	showScore(V::tallyScore, 10, 5);
}

// playMessage plays one frame of message record DI: +0 effects (1 scroll
// in, 4 blink, 8 stop at the text's end, 10h fade in), +1 started,
// +2 blinks, +3 blink frames, +4 text, +6 frames to stay. ZF is set
// (mode_done_flag) once the message is over; the current message is
// then cleared, unless it is an idle message.
void Ball::playMessage() {
	message(false);
}

void Ball::playIdleMessage() {
	message(true);
}

void Ball::message(bool idle) {
	Regs save = regs();
	u8 flag = 0x0;
	if (idle) {
		flag = 0xFF;
	}
	wb(V::msgIdle, flag);
	ww(V::msgChars, 0);
	c.SI = c.DI;
	c.DI = rw((u16)(c.SI + 4));
	if (rb((u16)(c.SI + 1)) == 0) {
		wb(V::textColumn, 0);
		wb(V::msgBlinkCount, 1);
		wb(V::modeScript, 0xFF);
		wb(V::msgBlinkReload, rb((u16)(c.SI + 3)));
		wb(V::msgBlinkTimes, rb((u16)(c.SI + 2)));
		ww(V::msgTime, rw((u16)(c.SI + 6)));
		ww(V::msgScroll, 0);
		wb((u16)(c.SI + 1), 0xFF);
		wb(V::msgFade, 0x30);
	}
	bool done = messageStep();
	if (done) {
		if (!idle) {
			ww(V::currentMessage, 0);
			wb(V::modeScript, 0);
			ww(V::activeMode, 0);
		}
		setRegs(save);
		c.Sub8(rb(V::modeDone), 0, false);
		return;
	}
	setRegs(save);
	c.Sub8(rb(V::modeBusy), 0, false);
}

// messageStep runs the effects of message SI with text DI and draws it;
// it reports whether the message is over.
bool Ball::messageStep() {
	ww(V::msgChars, 0x13);
	wb(V::textColumn, 0);
	u8 fl = rb(c.SI);
	if ((fl & 1) != 0) {
		// scroll in from the right
		c.CX = rw(V::msgScroll);
		ww(V::msgScroll, (u16)(c.CX + 1));
		c.CX >>= 3;
		u16 left = (u16)(rw(V::msgTime) + rw(V::msgScroll));
		ww(V::triggerValue, left);
		if ((s16)(left) < 0) {
			return true;
		}
		c.CX -= 0x14;
		if ((s16)(c.CX) < 0) {
			c.CX = (u16)-c.CX;
			u16 n = (u16)(rw(V::msgChars) - c.CX);
			ww(V::msgChars, n);
			if ((s16)(n) < 0) {
				return false;
			}
			wb(V::textColumn, (u8)(rb(V::textColumn) + c.CL()));
		} else {
			c.DI += c.CX;
			if (rb(c.DI) == 0xFF) {
				return true;
			}
		}
	}
	if ((fl & 4) != 0) {
		// blink
		u8 n = (u8)(rb(V::msgBlinkCount) - 1);
		wb(V::msgBlinkCount, n);
		if (n == 0) {
			wb(V::msgBlinkPhase, (u8)~rb(V::msgBlinkPhase));
			wb(V::msgBlinkCount, rb(V::msgBlinkReload));
			u8 t = (u8)(rb(V::msgBlinkTimes) - 1);
			wb(V::msgBlinkTimes, t);
			if (t == 0) {
				return true;
			}
		}
		if (rb(V::msgBlinkPhase) != 0) {
			c.DI = V::blankText;
		}
	}
	if (((fl & 8) != 0) && (rb((u16)(c.DI + 0x12)) == 0xFF)) {
		return true;
	}
	if ((fl & 0x10) != 0) {
		// fade in
		ww(V::msgFadeSrc, c.DI);
		c.DI = V::fadeText;
		{
			auto r1 = fadeStep();
			auto over = r1.a;
			auto ok = r1.b;
			if (ok) {
				if (over) {
					return true;
				}
			}
		}
	}
	for (; ; ) {
		c.SetDL(rb(c.DI));
		c.DI++;
		if (c.DL() == 0xFF) {
			return false;
		}
		drawChar();
		u16 n = (u16)(rw(V::msgChars) - 1);
		ww(V::msgChars, n);
		if (n == 0xFFFF) {
			return false;
		}
	}
}

// fadeStep moves the fade-in on every msg_blink_reload frames: each
// character of the text shows at most the fade level, which rises by
// one. Once every character shows, the message counts down its time.
// ok is false while the frame only redraws; over is true when it ends.
Two<bool, bool> Ball::fadeStep() {
	bool over{};
	bool ok{};
	if (rb(V::msgFade) <= 0x5A) {
		u8 n = (u8)(rb(V::msgBlinkCount) - 1);
		wb(V::msgBlinkCount, n);
		if (n != 0) {
			return {false, false};
		}
		c.SetAL(rb(V::msgBlinkReload));
		wb(V::msgBlinkCount, c.AL());
		if (c.AL() == 0) {
			return {true, true};
		}
		ww(V::msgFadeMore, 0);
		c.BP = V::fadeText;
		c.SetCL(rb(V::msgFade));
		for (; ; ) {
			u8 ch = rb(rw(V::msgFadeSrc));
			c.SetAL(ch);
			wb(V::triggerValue, ch);
			ww(V::msgFadeSrc, (u16)(rw(V::msgFadeSrc) + 1));
			if (c.CL() <= ch) {
				wb(V::triggerValue, c.CL());
				ww(V::msgFadeMore, 0xFFFF);
			}
			c.SetAL(rb(V::triggerValue));
			wb(c.BP, c.AL());
			c.BP++;
			u16 n = (u16)(rw(V::msgChars) - 1);
			ww(V::msgChars, n);
			if (n == 0xFFFF) {
				break;
			}
		}
		wb(c.BP, 0xFF);
		c.BP++;
		wb(V::msgFade, (u8)(rb(V::msgFade) + 1));
		if ((s8)(rb(V::msgFadeMore)) < 0) {
			return {false, false};
		}
	}
	u16 t = (u16)(rw(V::msgTime) - 1);
	ww(V::msgTime, t);
	return {(t == 0), (t == 0)};
}

Regs Ball::regs() {
	return Regs{c.AX, c.BX, c.CX, c.DX, c.SI, c.DI, c.BP};
}

void Ball::setRegs(Regs r) {
	c.AX = r.ax;
	c.BX = r.bx;
	c.CX = r.cx;
	c.DX = r.dx;
	c.SI = r.si;
	c.DI = r.di;
	c.BP = r.bp;
}

