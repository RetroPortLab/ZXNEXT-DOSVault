// NEXT: -O2
// The ball, the flippers and the plunger over the table.  After internal/port/sprites.go
// of pinball-dreams-native (MIT, see LICENSE), with four planes copied at a time.
#include "ball.h"

namespace {
struct Box {
	int x0, y0, x1, y1;
	int w() const { return x1 - x0; }
	int h() const { return y1 - y0; }
	bool empty() const { return x0 >= x1 || y0 >= y1; }
};
Box sprite(u16 slot) {
	Ball &b = ball;
	const int x = (s16)b.rw(slot + 2), y = (s16)b.rw(slot + 4);
	return {x >> 2, y, (x + b.rw(slot + 6) + 3) >> 2, y + b.rw(slot + 8)};
}
Box saved(u16 slot) {
	Ball &b = ball;
	const int x = (s16)b.rw(slot + 16), y = (s16)b.rw(slot + 18);
	return {x, y, x + b.rw(slot + 20), y + b.rw(slot + 22)};
}
Box joined(const Box &a, const Box &b) { return {min(a.x0, b.x0), min(a.y0, b.y0), max(a.x1, b.x1), max(a.y1, b.y1)}; }
bool meet(const Box &a, const Box &b) { return !a.empty() && !b.empty() && a.x0 < b.x1 && b.x0 < a.x1 && a.y0 < b.y1 && b.y0 < a.y1; }

Box damage(u16 slot) {
	Ball &b = ball;
	u8 flags = b.rb(slot);
	Box area = sprite(slot);
	if (flags & spriteDrawn) area = joined(area, saved(slot));
	if (!(flags & (spriteVisible | spriteDrawn)) || !(flags & (spriteMoved | spriteDrawn)) ||
	    area.x1 < 0 || area.x0 >= planeStride || area.y1 < 0 || area.y0 >= fieldHeight) {
		flags = (flags & 0x79) | spriteDone;
		area = {0, 0, 0, 0};
	} else {
		flags &= ~(spriteDone | spriteClean);
		if (!(flags & spriteMoved)) flags |= spriteClean;
	}
	b.wb(slot, flags);
	b.ww(slot + 24, area.x0);
	b.ww(slot + 26, area.x1);
	b.ww(slot + 28, area.y0);
	b.ww(slot + 30, area.y1);
	return area;
}
}  // namespace

// A moved sprite can uncover others that stand still, and join several places to be drawn
// again: each group grows until no other sprite meets it.  The ball is drawn last.
void Ball::spriteRects() {
	const u16 first = V::spriteFlags;
	Box boxes[4];
	for (int i = 0; i < 4; i++) boxes[i] = damage(first + i * 32);
	for (int i = 0; i < 4; i++) {
		Box area = boxes[i];
		const u16 slot = first + i * 32;
		if (rb(slot) & (spriteClean | spriteDone)) continue;
		wb(slot, rb(slot) | spriteDone);
		int group = 1 << i;
		for (bool more = true; more;) {
			more = false;
			for (int j = 0; j < 4 && !more; j++) {
				const u16 s = first + j * 32;
				if ((rb(s) & spriteDone) || !meet(area, boxes[j])) continue;
				wb(s, rb(s) | spriteDone);
				group |= 1 << j;
				area = joined(area, boxes[j]);
				more = true;
			}
		}
		u16 slots[4];
		int n = 0;
		for (int j = 3; j >= 0; j--) if (group & 1 << j) slots[n++] = first + j * 32;
		composeGroup(area.x0, area.y0, area.x1, area.y1, slots, n);
	}
	changeRegister(graphics, 5, 3, 0);
}

void Ball::copyPlanesMode() {
	register_(seq, 2, 15);
	changeRegister(graphics, 5, 3, 1);
}

// The card's write mode 1: a byte read and written moves all four planes.
void Ball::copyRows(int dst, int src, int dp, int sp, int w, int h) {
	u32 *const all = (u32 *)card.planes;
	for (; h > 0; h--, dst += dp, src += sp)
		for (int x = 0; x < w; x++) all[(u16)(dst + x)] = all[(u16)(src + x)];
}

void Ball::composeGroup(int x0, int y0, int x1, int y1, const u16 *slots, int n) {
	const u16 first = V::spriteFlags;
	const int stride = x1 - x0;
	ww(first - 24, x0);
	ww(first - 22, y0);
	ww(first - 20, stride);
	ww(first - 18, y1 - y0);
	ww(first - 14, first - 8 + 2 * n);
	for (int i = 0; i < n; i++) ww(first - 8 + 2 * i, slots[i] - first);
	copyPlanesMode();
	if (y0 < 0) return;
	const int base = playfieldBase + y0 * planeStride, height = min<int>(fieldHeight, y1) - y0;
	ww(first - 12, base);
	ww(first - 10, height);
	const int on_screen = base + x0;
	copyRows(workPlane, on_screen, stride, planeStride, stride, height);
	// every old picture is taken away before a new background is saved
	for (int i = 0; i < n; i++) {
		const u16 slot = slots[i];
		if (!(rb(slot) & spriteDrawn)) continue;
		const Box b = saved(slot);
		const int x = b.x0 - x0, y = b.y0 - y0;
		if (x >= 0 && y >= 0) copyRows(workPlane + y * stride + x, rw(slot + 10), stride, b.w(), b.w(), b.h());
	}
	for (int i = 0; i < n; i++) {
		const u16 slot = slots[i];
		const u8 flags = rb(slot);
		u8 next = flags & ~(spriteMoved | spriteDrawn);
		if (flags & spriteVisible) next |= spriteDrawn;
		wb(slot, next);
		if (!(flags & spriteMoved)) continue;
		const Box b = sprite(slot);
		ww(slot + 16, b.x0);
		ww(slot + 18, b.y0);
		ww(slot + 20, b.w());
		ww(slot + 22, b.h());
		const int x = b.x0 - x0, y = b.y0 - y0;
		if (x >= 0 && y >= 0) copyRows(rw(slot + 10), workPlane + y * stride + x, b.w(), stride, b.w(), b.h());
	}
	for (int i = 0; i < n; i++) {
		if (!(rb(slots[i]) & spriteDrawn)) continue;
		const Box b = sprite(slots[i]);
		const int x = b.x0 - x0, y = b.y0 - y0;
		if (x >= 0 && y >= 0) drawRuns(slots[i], workPlane + y * stride + x, stride);
	}
	if (rb(V::spriteTickFlag) & 1) {
		wb(V::spriteTickFlag, 0);
		scrollUpdate();
	}
	copyPlanesMode();
	copyRows(on_screen, workPlane, planeStride, stride, stride, height);
}

void Ball::drawRuns(u16 slot, int dst, int stride) {
	u16 src = rw(slot + 12);
	const u16 seg = rw(slot + 14);
	if (seg == 0) {     // the flippers' pictures are made beforehand, in all four planes
		copyPlanesMode();
		int height = c.RB(videoRAM, src);
		src++;
		for (; height > 0; height--, dst += stride) {
			const u8 skip = c.RB(videoRAM, src), count = c.RB(videoRAM, src + 1);
			src += 2;
			copyRows(dst + skip, src, 0, 0, count, 1);
			src += count;
		}
		return;
	}
	// the ball and the plunger: a plane after another from the dot they are at, over what is
	// lower than they are
	changeRegister(graphics, 5, 3, 0);
	const u8 limit = rb(slot + 1);
	const u8 *from = memory + seg * 16 + src;
	u8 plane = rb(slot + 2) & 3;
	for (int p = 0; p < 4; p++) {
		planes(1 << plane, plane);
		const int height = *from++;
		for (int row = 0; row < height; row++) {
			const u8 skip = from[0], count = from[1];
			from += 2;
			u16 at = dst + row * stride + skip;
			for (int i = 0; i < count; i++, at++, from++) {
				u8 &dot = card.planes[at * 4 + plane];
				if (dot < limit) dot = *from;
			}
		}
		plane = (plane + 1) & 3;
		if (plane == 0) dst++;
	}
}

void Ball::ballSpriteOn(bool on) {
	if (on) {
		ww(V::ballSprite, rw(V::ballSprite) | 1);
		wb(V::spriteFlags, rb(V::spriteFlags) | 3);
		return;
	}
	ww(V::ballSprite, rw(V::ballSprite) & 0xFFFE);
	wb(V::spriteFlags, (rb(V::spriteFlags) & 0xFE) | 2);
}
