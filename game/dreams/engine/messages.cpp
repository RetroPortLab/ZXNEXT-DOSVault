// Made from internal/port/messages.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

// holdAward grows the hold pool of the hold mode by its step every frame
// while the mode runs for the current player and the ball is in play;
// on table 3 (PD) the pool counts down instead and the mode stops when it
// runs out. The pool is shown on the panel unless a message of priority
// 64h or more is on. Otherwise the panel shows its messages.
void Ball::holdAward() {
	if (rw(V::activeMode) != 0) {
		return;
	}
	if (rb(V::ballHeld) != 0) {
		panelMessages();
		return;
	}
	c.SetAL(rb(V::playerBit));
	c.BX = rw(V::holdMode);
	if ((rb((u16)(c.BX + 0x22)) & c.AL()) == 0) {
		panelMessages();
		return;
	}
	c.DI = V::holdPool;
	c.BP = V::holdStep;
	if (rb(V::tableNumber) != 3) {
		bcdAdd(c.DI, c.BP);
	} else {
		bcdSub();
		if (c.SF) {
			wb(V::musicRequest, 0);
			c.SetAL((u8)~rb(V::playerBit));
			wb((u16)(c.BX + 0x22), (rb((u16)(c.BX + 0x22)) & c.AL()));
		}
	}
	if (rb(V::messagePrio) >= 0x64) {
		panelMessages();
		return;
	}
	ww(V::currentMessage, 0);
	wb(V::messagePrio, 0);
	c.DI = rw(V::holdMessage);
	showText();
}

// panelMessages plays the current message; without one, the panel
// shows the player and the score for 348h frames and then the idle
// messages in turn.
void Ball::panelMessages() {
	{
		c.DI = rw(V::currentMessage);
		if (c.DI != 0) {
			playMessage();
			if (c.ZF) {
				ww(V::currentMessage, 0);
				wb(V::messagePrio, 0);
			}
			return;
		}
	}
	ww(V::currentMessage, 0);
	wb(V::messagePrio, 0);
	bool idle = true;
	{
		u16 t = rw(V::panelTimer);
		if ((s16)(t) >= 0) {
			t--;
			ww(V::panelTimer, t);
			if ((s16)(t) >= 0) {
				idle = false;
			} else {
				c.AX = rw(V::idleMessages);
				ww(V::idlePtr, c.AX);
			}
		}
	}
	if (idle) {
		c.DI = rw(rw(V::idlePtr));
		if (c.DI != 0xFFFF) {
			playIdleMessage();
			if (c.ZF) {
				ww(V::idlePtr, (u16)(rw(V::idlePtr) + 2));
			}
			return;
		}
		c.AX = rw(V::idleMessages);
		ww(V::idlePtr, c.AX);
		ww(V::panelTimer, 0x348);
	}
	// rewind the idle messages and show the player and the score
	for (c.BX = rw(V::idleMessages); ; ) {
		c.DX = rw(c.BX);
		c.BX += 2;
		if ((s16)(c.DX) < 0) {
			break;
		}
		c.BP = c.DX;
		wb((u16)(c.BP + 1), 0);
	}
	c.DI = V::playerText;
	c.DX = ((c.DX & 0xFF00) | (u16)((u8)(rb(V::playerNumber) + '1')));
	wb((u16)(c.DI + 7), c.DL());
	showText();
	showPlayerScore();
}

