// Made from internal/port/holes.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

// clearHitState forgets the last hit once the frame's rules have used it,
// unless the ball is held.
void Ball::clearHitState() {
	if (rb(V::ballHeld) != 0) {
		return;
	}
	ww(V::hitAward, 0);
	ww(V::hitRecord, 0);
	ww(V::hitX, 0);
	ww(V::hitY, 0);
	wb(V::kickerHit, 0);
}

// holeRelease keeps the ball held while a hole has it, and lets it go
// (sound 8) once the hole is done and every queued message has been shown.
void Ball::holeRelease() {
	auto hold = [&]() {
		wb(V::ballHeld, 0xFF);
	};
	if (rb(V::holeReleasing) == 0) {
		if (rb(V::holeBusy) != 0) {
			hold();
		}
		return;
	}
	if (rw(V::currentMessage) != 0) {
		hold();
		return;
	}
	c.SI = rw(V::queueEnd);
	if (c.SI != rw(V::queueStart)) {
		wb(V::holeReleasing, 0xFF);
		hold();
		return;
	}
	if (rb(V::holeBusy) != 0) {
		hold();
		return;
	}
	wb(V::effectRequest, 8);
	wb(V::ballHeld, 0);
	wb(V::holeReleasing, 0);
}

