// Made from internal/port/rules.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

// rulesUpdate is the per-frame work of the table rules: the panel, the
// timers, the hold pool, then for each kind of object the ball may have
// hit this frame (targets, bumpers, slingshots, event cells) its lights
// and score, then the lights, modes and holes.
void Ball::rulesUpdate() {
	updateScorePanel();
	modeTimers();
	holdAward();
	auto clearHit = [&]() {
		ww(V::hitRecord, 0);
		ww(V::hitAward, 0);
	};
	clearHit();
	findTargetHit();
	if (rw(V::hitRecord) != 0) {
		lightLinked();
		lightTarget();
		awardHitScore();
	}
	clearHit();
	findZoneHit(rw(V::rects[0]), 2);
	if (rw(V::hitRecord) != 0) {
		lightLinked();
		awardHitScore();
	}
	clearHit();
	findZoneHit(rw(V::rects[1]), 6);
	if (rw(V::hitRecord) != 0) {
		lightLinked();
		awardHitScore();
	}
	clearHit();
	c.SetAL(rb(V::pendingEvent));
	c.SetAL(c.Inc8(c.AL()));
	if (c.AL() != 0) {
		// FFh: no event; run_cell_event takes it 1-based
		runCellEvent();
	}
	if (rw(V::hitRecord) != 0) {
		lightLinked();
		awardHitScore();
	}
	randomLightFlash();
	modeQueueUpdate();
	lightUpdate();
	checkTargetBanks();
	checkLightGroups();
	targetBankReset();
	lightGroupFlash();
	rotateLaneLights();
	targetTimers();
	holeRelease();
	clearHitState();
}

