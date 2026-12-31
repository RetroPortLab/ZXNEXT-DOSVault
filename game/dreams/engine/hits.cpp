// Made from internal/port/hits.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

// Table objects are found by the hit point of the last bounce (hit_x,
// hit_y) in rectangle lists: x0, y0, x1, y1 and a record pointer, 10
// bytes each, ended by FFFFh.
// findZoneHit looks the hit point up in a bumper or slingshot list at si.
// A hit (x1, y1 excluded) makes the record the hit record, its award at
// +4 the award, marks a kick and asks for the sound, unless the table is
// tilted.
void Ball::findZoneHit(u16 si, u8 sound) {
	u16 x = rw(V::hitX);
	u16 y = rw(V::hitY);
	c.AX = x;
	c.DX = y;
	for (; rw(si) != endOfList; si += 10) {
		if ((((x < rw(si)) || (y < rw((u16)(si + 2)))) || (x >= rw((u16)(si + 4)))) || (y >= rw((u16)(si + 6)))) {
			continue;
		}
		if (rb(V::tilted) != 0) {
			break;
		}
		u16 rec = rw((u16)(si + 8));
		ww(V::hitRecord, rec);
		si = rec;
		c.BX = rw((u16)(rec + 4));
		ww(V::hitAward, c.BX);
		wb(V::kickerHit, 0xFF);
		wb(V::effectRequest, sound);
		break;
	}
	c.SI = si;
	c.CX = ((c.CX & 0xFF00) | (u16)(sound));
}

// findTargetHit looks the hit point up in the target groups (target_rects,
// bounds included): a group rectangle, then its chain of targets (x0, y0,
// x1, y1 at +6, next at +4). A target already lit for this player, or a
// type 7 target whose timer still runs, gives no hit. The group's record
// is the award and holds the sound and music to ask for (FFh: none).
// Nothing is looked up after a kicker hit; a hit on a kind 5 surface
// clears the hit.
void Ball::findTargetHit() {
	if (rb(V::kickerHit) != 0) {
		return;
	}
	auto clear = [&]() {
		ww(V::hitRecord, 0);
		ww(V::hitAward, 0);
	};
	if (rb(V::lastHitKind) == 5) {
		clear();
		return;
	}
	u8 player = rb(V::playerBit);
	u16 x = rw(V::hitX);
	u16 y = rw(V::hitY);
	c.AX = x;
	c.BX = y;
	c.DX = ((c.DX & 0xFF00) | (u16)(player));
	u16 scratch = (u16)(N_find_target_hit - 2);
	// the original keeps the sounds in its code segment
	auto inside = [&](u16 at) -> bool {
		return (((x >= rw(at)) && (y >= rw((u16)(at + 2)))) && (x <= rw((u16)(at + 4)))) && (y <= rw((u16)(at + 6)));
	};
	u16 si = rw(V::rects[2]);
	for (; ; ) {
		if (rw(si) == endOfList) {
			c.SI = si;
			clear();
			return;
		}
		if (inside(si)) {
			break;
		}
		si += 10;
	}
	u16 group = rw((u16)(si + 8));
	ww(V::hitAward, group);
	u16 sounds = rw((u16)(group + 2));
	c.CX = sounds;
	c.WW(c.CS, scratch, sounds);
	u16 t = rw(group);
	for (; !inside((u16)(t + 6)); ) {
		u16 next = rw((u16)(t + 4));
		c.CX = next;
		if (next == 0) {
			c.SI = t;
			clear();
			return;
		}
		t = next;
	}
	c.SI = t;
	u8 lit = (rb((u16)(t + 1)) & player);
	c.DX = ((u16)((u16)(lit) << 8) | (u16)(player));
	if (lit != 0) {
		clear();
		return;
	}
	ww(V::hitRecord, t);
	if ((rb(t) == 7) && (rw((u16)(t + 0xE)) != 0)) {
		ww(V::hitAward, 0);
		ww(V::hitRecord, 0);
	}
	c.CX = sounds;
	if ((u16)(sounds >> 8) != 0xFF) {
		wb(V::effectRequest, (u8)((u16)(sounds >> 8)));
	}
	if ((u8)(sounds) != 0xFF) {
		wb(V::musicRequest, (u8)(sounds));
	}
}

// lightLinked lights, for the current player, the record that the hit
// record links to (+2).
void Ball::lightLinked() {
	u16 rec = rw(V::hitRecord);
	if (rec == 0) {
		return;
	}
	c.BX = rec;
	c.DX = rw((u16)(rec + 2));
	if (c.DX == 0) {
		return;
	}
	c.BX = c.DX;
	u8 p = rb(V::playerBit);
	c.AX = ((c.AX & 0xFF00) | (u16)(p));
	wb((u16)(c.BX + 1), (rb((u16)(c.BX + 1)) | p));
}

// lightTarget: targets of type 1 and 8 light for the current player, type
// 7 starts its timer (14h).
void Ball::lightTarget() {
	u16 rec = rw(V::hitRecord);
	if (rec == 0) {
		return;
	}
	c.SI = rec;
	u8 kind = (rb(rec) & 0x7F);
	c.DX = ((u16)((u16)(kind) << 8) | (c.DX & 0xFF));
	switch (kind) {
	case 1:
	case 8:
	{
		u8 p = rb(V::playerBit);
		c.AX = ((c.AX & 0xFF00) | (u16)(p));
		wb((u16)(rec + 1), (rb((u16)(rec + 1)) | p));
	} break;
	case 7:
	{
		ww((u16)(rec + 0xE), 0x14);
	} break;
	}
}

