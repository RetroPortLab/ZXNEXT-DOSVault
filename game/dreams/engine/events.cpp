// Made from internal/port/events.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

// runCellEvent runs table event AL (1-based, from an event cell) through
// the event list. An event fires once until another event fires: its
// record's +1 byte is set while it is the last one, and every other
// record of the list is cleared at the end.
//
// Record: +0 type, +1 fired, +4 award record, +6 hold interval,
// +8 hold steps, +0Ah/+0Ch ball speed, +0Eh/+10h ball position in pixels.
// Type 6 is a lock hole, type 5 holds the ball and pays its award in
// steps, other types set the frame's hit (type 14h also runs the
// award's trigger right away). Holes put the ball where the record says.
//
// The registers are kept as the original leaves them: its caller does
// not read them, but fire_award_trigger is still translated and gets
// what it got before.
void Ball::runCellEvent() {
	wb(V::pendingEvent, 0xFF);
	u16 n = (u16)((u16)((u8)(c.AL() - 1)) * 2);
	c.DX = n;
	c.BX = (u16)(rw(V::eventList) + n);
	c.DX = rw(c.BX);
	if (c.DX == 0) {
		// The original would clear a byte of the list and return through
		// a stack it never pushed; no table has an empty slot.
		fail("port: run_cell_event on an empty event slot");
	}
	u16 rec = c.DX;
	c.BX = rec;
	c.BP = rw((u16)(rec + 4));
	c.AX = rw((u16)(c.BP + 2));
	if (c.AH() != 0xFF) {
		wb(V::effectRequest, c.AH());
	}
	if (c.AL() != 0xFF) {
		wb(V::musicRequest, c.AL());
	}
	if (rb((u16)(rec + 1)) != 0) {
		wb((u16)(rec + 1), 0);
	} else if (rb(rec) == 6) {
		wb((u16)(rec + 1), 0xFF);
		wb(V::holeReleasing, 0xFF);
		if (lockHole(rec)) {
			holdBall(rec);
		}
		placeBall(rec);
	} else if (rb(rec) == 5) {
		c.AX = rw((u16)(rec + 8));
		ww(V::holdSteps, c.AX);
		c.AX = rw((u16)(rec + 6));
		ww(V::holdInterval, c.AX);
		ww(V::holdCountdown, 1);
		holdBall(rec);
		placeBall(rec);
	} else {
		ww(V::hitRecord, rec);
		c.SI = rw((u16)(rec + 4));
		if ((rb(rec) == 0x14) && (c.SI != 0)) {
			u16 si = c.SI;
			fireAwardTrigger();
			c.SI = si;
		}
		ww(V::hitAward, c.SI);
	}
	c.DX = rec;
	for (c.BX = rw(V::eventList); ; c.BX += 2) {
		c.SI = rw(c.BX);
		if (c.SI == 0xFFFF) {
			break;
		}
		if (c.SI != rec) {
			wb((u16)(c.SI + 1), 0);
		}
	}
	c.ZF = true;
}

// lockHole handles a lock hole once the locks are lit: an empty lock of
// this hole locks the ball (its light loses bits 2 and 4). It reports
// whether the ball is held; a hole that is already locked lets it go.
bool Ball::lockHole(u16 rec) {
	if (rb(V::locksArmed) == 0) {
		return true;
	}
	for (c.DI = rw(V::lockHoles); (s16)(rw(c.DI)) >= 0; c.DI += 6) {
		if (rw(c.DI) != rec) {
			continue;
		}
		u16 state = rw((u16)(c.DI + 4));
		if (state == 0) {
			wb(V::holeReleasing, 0xFF);
		}
		if ((s16)(state) < 0) {
			return false;
		}
		ww((u16)(c.DI + 4), 0xFFFF);
		wb(V::lockChanged, 0xFF);
		{
			u16 light = rw((u16)(c.DI + 2));
			if (light != 0) {
				c.BP = light;
				wb(light, (rb(light) & 0xEB));
			}
		}
		return true;
	}
	return true;
}

// holdBall keeps the ball in the hole of record rec and starts its award.
void Ball::holdBall(u16 rec) {
	wb(V::ballHeld, 0xFF);
	ww(V::multiballInterval, 0);
	ww(V::hitRecord, rec);
	c.SI = rw((u16)(rec + 4));
	ww(V::holdRecord, c.SI);
	c.AX = rw(V::queueEnd);
	ww(V::queueStart, c.AX);
	if (c.SI != 0) {
		fireAwardTrigger();
	}
	c.BX = rec;
}

// placeBall sets the ball's speed and position from hole record rec.
void Ball::placeBall(u16 rec) {
	ww(V::ballDX, rw((u16)(rec + 0x0A)));
	c.AX = rw((u16)(rec + 0x0C));
	ww(V::ballDY, c.AX);
	ww((u16)(V::ballX + 1), (u16)(rw((u16)(rec + 0x0E)) << 2));
	c.AX = (u16)(rw((u16)(rec + 0x10)) << 2);
	ww((u16)(V::ballY + 1), c.AX);
	c.CF = false;
}

