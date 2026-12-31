// Made from internal/port/modes.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

// Mode records: +1 state (FEh keeps its light), +2/+3 message priorities
// (end, start), +4 end sound (effect, music), +16h per-mode routine,
// +18h light lit at the end, +1Ah end message, +1Ch start sound,
// +1Eh light lit at the start and cleared at the end, +20h start
// message, +23h flags (1 its routine runs every frame until it reports
// done, 2 restart the timer at the end, 4 at the start), +24h timer
// reload, +26h timer.
//
// The trigger queue holds pairs (start flag, mode record); one pair is
// taken off its end each frame.
// modeQueueUpdate runs the routine of the running mode, or else takes
// the last queued mode record and starts or ends it: sounds, lights,
// the score, the message and the timer.
void Ball::modeQueueUpdate() {
	c.BP = rw(V::playerRecord);
	if (rw(V::activeMode) != 0) {
		runActiveMode();
		return;
	}
	c.BX = rw(V::queueEnd);
	if (c.BX == V::triggerQueue) {
		return;
	}
	ww(V::queueEnd, (u16)(c.BX - 4));
	c.BX -= 2;
	c.DI = rw(c.BX);
	c.BX -= 2;
	c.CX = rw(c.BX);
	if (c.CX != 0) {
		startMode();
		return;
	}
	addRecordScore();
	c.DX = rw((u16)(c.DI + 4));
	requestSound(c.DX);
	countModeProgress();
	{
		u16 l = rw((u16)(c.DI + 0x18));
		if (l != 0) {
			c.DX = ((c.DX & 0xFF00) | (u16)(rb(V::playerBit)));
			c.SI = l;
			wb((u16)(l + 1), (rb((u16)(l + 1)) | c.DL()));
		}
	}
	{
		u16 l = rw((u16)(c.DI + 0x1E));
		if (l != 0) {
			c.DX = ((c.DX & 0xFF00) | (u16)((u8)~rb(V::playerBit)));
			c.SI = l;
			wb((u16)(l + 1), (rb((u16)(l + 1)) & c.DL()));
		}
	}
	u8 fl = rb((u16)(c.DI + 0x23));
	if ((fl & 1) != 0) {
		ww(V::activeMode, c.DI);
		runActiveMode();
		return;
	}
	if ((fl & 2) != 0) {
		restartModeTimer();
	}
	{
		c.CX = rw((u16)(c.DI + 0x16));
		if (c.CX != 0) {
			c.BX = c.CX;
			u16 bx = c.BX;
			u16 si = c.SI;
			u16 di = c.DI;
			u16 bp = c.BP;
			callAt(c.BX);
			c.BX = bx;
			c.SI = si;
			c.DI = di;
			c.BP = bp;
		}
	}
	{
		c.CX = rw((u16)(c.DI + 0x1A));
		if (c.CX != 0) {
			showMessage(rb((u16)(c.DI + 2)));
		}
	}
}

// startMode starts mode record DI: start sound, start light, start
// message and maybe its timer.
void Ball::startMode() {
	c.BX = rw((u16)(c.DI + 0x1C));
	requestSound(c.BX);
	{
		u16 l = rw((u16)(c.DI + 0x1E));
		if ((l != 0) && (rb((u16)(c.DI + 1)) != 0xFE)) {
			c.DX = ((c.DX & 0xFF00) | (u16)(rb(V::playerBit)));
			c.SI = l;
			wb((u16)(l + 1), (rb((u16)(l + 1)) | c.DL()));
		}
	}
	{
		c.CX = rw((u16)(c.DI + 0x20));
		if (c.CX != 0) {
			showMessage(rb((u16)(c.DI + 3)));
		}
	}
	if ((rb((u16)(c.DI + 0x23)) & 4) != 0) {
		restartModeTimer();
	}
}

// runActiveMode runs the routine of the running mode; once it reports
// done (ZF) or there is none, the mode stops.
void Ball::runActiveMode() {
	c.DI = rw(V::activeMode);
	{
		c.CX = rw((u16)(c.DI + 0x16));
		if (c.CX != 0) {
			c.BX = c.CX;
			callAt(c.BX);
			if (!c.ZF) {
				return;
			}
		}
	}
	wb(V::modeScript, 0);
	ww(V::activeMode, 0);
}

// requestSound asks for the effect (high byte) and the music track (low
// byte) of w; FFh asks for nothing.
void Ball::requestSound(u16 w) {
	{
		u8 hi = (u8)((u16)(w >> 8));
		if (hi != 0xFF) {
			wb(V::effectRequest, hi);
		}
	}
	{
		u8 lo = (u8)(w);
		if (lo != 0xFF) {
			wb(V::musicRequest, lo);
		}
	}
}

// showMessage shows message CX unless a message of higher priority is
// showing; the message starts from its beginning.
void Ball::showMessage(u8 prio) {
	c.SetAL(prio);
	if (prio < rb(V::messagePrio)) {
		return;
	}
	wb(V::messagePrio, prio);
	ww(V::currentMessage, c.CX);
	c.BX = c.CX;
	wb((u16)(c.BX + 1), 0);
}

// restartModeTimer reloads the timer of mode record DI.
void Ball::restartModeTimer() {
	c.AX = rw((u16)(c.DI + 0x24));
	ww((u16)(c.DI + 0x26), c.AX);
}

