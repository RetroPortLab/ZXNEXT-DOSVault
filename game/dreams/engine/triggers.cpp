// Made from internal/port/triggers.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

// Triggers. A trigger record is either a list ("*" at +0: every entry
// fires) or a step trigger (+0 type, +2 one step counter per player,
// +0Ah step table): each firing takes the entry at the player's step and
// moves the step on (type 29h keeps it). Step entries FFFFh do nothing,
// FFFEh restart, FFFDh step back, FFFCh jump to the step in the next
// word. Entries: bit 14 a nested trigger, bit 15 a mode to start, else a
// mode to finish (type 1Eh modes only when running, 1Fh always).
// Modes are queued as (FFFFh start or 0 finish, record) for
// mode_queue_update.
//
// The registers are kept as the original leaves them, because nested
// triggers and the translated routines that call this read them back.
// fireAwardTrigger fires the trigger (+14h) of award record SI, if any.
void Ball::fireAwardTrigger() {
	c.BP = c.SI;
	if (c.BP == 0) {
		return;
	}
	{
		c.AX = rw((u16)(c.BP + 0x14));
		if (c.AX == 0) {
			return;
		}
	}
	c.DI = c.AX;
	fireTrigger();
}

// fireTrigger fires trigger DI for the current player.
void Ball::fireTrigger() {
	c.SI = rw(V::queueEnd);
	ww(V::triggerUnused, 0);
	c.CX = 0;
	ww(V::triggerValue, 0);
	c.DX = (u16)(rb(V::playerNumber));
	ww(V::triggerPlayer, 0);
	c.SetAL(rb(V::playerBit));
	wb(V::triggerPlayer, c.AL());
	if (rb(c.DI) == 0x2A) {
		fireList();
		return;
	}
	auto step = [&]() -> u16 {
		return (u16)((u16)(c.DI + c.DX) + 2);
	};
	for (; ; ) {
		ww(V::triggerValue, 0);
		c.SetAL(c.Shl8(rb(step()), 1));
		wb(V::triggerValue, c.AL());
		c.CX = rw((u16)((u16)(c.DI + rw(V::triggerValue)) + 0x0A));
		switch (c.CX) {
		case 0xFFFF:
		{
			return;
		} break;
		case 0xFFFE:
		{
			wb(step(), 0);
			continue;
		} break;
		case 0xFFFD:
		{
			wb(step(), (u8)(rb(step()) - 1));
			continue;
		} break;
		case 0xFFFC:
		{
			c.AX = rw((u16)((u16)(c.DI + rw(V::triggerValue)) + 0x0C));
			wb(step(), c.AL());
			continue;
		} break;
		}
		break;
	}
	ww(V::triggerValue, 0);
	if (rb(c.DI) != 0x29) {
		wb(step(), (u8)(rb(step()) + 1));
	}
	if (testCX(0x4000)) {
		c.CX &= (u16)~(0x4000);
		u16 ax = c.AX;
		u16 bx = c.BX;
		u16 cx = c.CX;
		u16 dx = c.DX;
		u16 di = c.DI;
		u16 bp = c.BP;
		ww(V::queueEnd, c.SI);
		c.DI = c.CX;
		fireTrigger();
		c.AX = ax;
		c.BX = bx;
		c.CX = cx;
		c.DX = dx;
		c.DI = di;
		c.BP = bp;
		return;
	} else if (testCX(0x8000)) {
		c.CX &= (u16)~(0x8000);
		ww(V::triggerValue, 0xFFFF);
		c.BX = c.CX;
		c.SetAL(rb(V::triggerPlayer));
		wb((u16)(c.BX + 0x22), (rb((u16)(c.BX + 0x22)) | c.AL()));
	} else {
		c.BX = c.CX;
		switch (rb(c.BX)) {
		case 0x1E:
		{
			c.SetAL(rb(V::triggerPlayer));
			if ((rb((u16)(c.BX + 0x22)) & c.AL()) == 0) {
				// not running: the step does not count
				wb(step(), (u8)(rb(step()) - 1));
				return;
			}
			if (rb((u16)(c.BX + 1)) != 0xFE) {
				wb((u16)(c.BX + 0x22), (rb((u16)(c.BX + 0x22)) & ~(c.AL())));
			}
		} break;
		case 0x1F:
		{
		} break;
		default:
		{
			return;
		} break;
		}
	}
	c.AX = rw(V::triggerValue);
	queueMode(c.AX);
	ww(V::queueEnd, c.SI);
}

// fireList fires every entry of list trigger DI.
void Ball::fireList() {
	c.DI += 2;
	for (; ; ) {
		c.CX = rw(c.DI);
		c.DI += 2;
		if (c.CX == 0xFFFF) {
			ww(V::queueEnd, c.SI);
			return;
		} else if (testCX(0x4000)) {
			c.CX &= (u16)~(0x4000);
			u16 di = c.DI;
			ww(V::queueEnd, c.SI);
			c.DI = c.CX;
			fireTrigger();
			c.DI = di;
		} else if (testCX(0x8000)) {
			c.CX &= (u16)~(0x8000);
			c.BX = c.CX;
			c.SetAL(rb(V::triggerPlayer));
			wb((u16)(c.BX + 0x22), (rb((u16)(c.BX + 0x22)) | c.AL()));
			if (c.BX == rw(V::holdMode)) {
				for (u16 i = 0x0; i < 8; i += 2) {
					c.AX = rw((u16)(V::holdStart + i));
					ww((u16)(V::holdPool + i), c.AX);
				}
			}
			queueMode(0xFFFF);
		} else {
			c.BX = c.CX;
			if (rb(c.BX) != 0x1F) {
				c.SetAL(rb(V::triggerPlayer));
				if ((rb((u16)(c.BX + 0x22)) & c.AL()) == 0) {
					continue;
				}
				if (rb((u16)(c.BX + 1)) != 0xFE) {
					wb((u16)(c.BX + 0x22), (rb((u16)(c.BX + 0x22)) & ~(c.AL())));
				}
			}
			queueMode(0);
		}
	}
}

// queueMode appends (start, mode BX) at SI.
void Ball::queueMode(u16 start) {
	ww(c.SI, start);
	c.SI += 2;
	ww(c.SI, c.BX);
	c.SI += 2;
}

// testCX tests CX against an entry bit; the original keeps the result
// in AH (lahf) across the masking, so AH holds the flags afterwards.
bool Ball::testCX(u16 mask) {
	c.Logic16((c.CX & mask));
	c.SetAH((u8)(c.Flags()));
	return (c.CX & mask) != 0;
}

