// Made from internal/port/scroll.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

// The table scrolls under the panel. scroll_pos and scroll_speed are 32
// bits (low word, high word); the row at the top of the screen is
// pos >> 13.
// scrollRow is the top row of the screen.
u16 Ball::scrollRow() {
	u32 pos = (((u32)(rw(V::scrollPosHi)) << 16) | (u32)(rw(V::scrollPos)));
	return (u16)((pos >> 13)) & 0x1FF;
}

// scrollFollowBall sets the scroll speed so the ball stays within 12h
// rows of row 37h of the screen: a quarter of the distance beyond that
// band, in rows per frame (scaled by 1/8 in the 32-bit speed).
void Ball::scrollFollowBall() {
	c.AX = (u16)(rw(V::screenY) - scrollRow());
	c.DX = 0;
	c.AX -= 0x37;
	if (c.AX == 0) {
	} else if ((s16)(c.AX) >= 0) {
		if (c.AX >= 0x12) {
			c.AX -= 0x12;
			c.DX = (u16)((s16)((s16)(c.AX) >> 2));
		}
	} else {
		if (c.AX < (u16)(0x10000 - 0x12)) {
			c.AX += 0x12;
			c.DX = (u16)((s16)((s16)(c.AX) >> 2));
		}
	}
	int speed = (((int)((s16)(c.DX)) << 16) >> 3);
	c.AX = (u16)(speed);
	c.DX = (u16)((speed >> 16));
	ww(V::scrollSpeed, c.AX);
	ww(V::scrollSpeedHi, c.DX);
}

// scrollUpdate moves the scroll by its speed, keeps it on the table
// and sets the screen start (one row is 50h bytes, the table starts at
// 780h; a nudge shakes the screen by a row).
void Ball::scrollUpdate() {
	c.DI = V::scrollPos;
	c.SI = V::scrollSpeed;
	u32 pos = (((u32)(rw(V::scrollPosHi)) << 16) | (u32)(rw(V::scrollPos)));
	pos += (((u32)(rw(V::scrollSpeedHi)) << 16) | (u32)(rw(V::scrollSpeed)));
	ww(V::scrollPos, (u16)(pos));
	ww(V::scrollPosHi, (u16)((pos >> 16)));
	u16 hi = (u16)((pos >> 16));
	if ((s16)(hi) < 0) {
		ww(V::scrollPos, 0);
		ww(V::scrollPosHi, 0);
	} else if (rb(V::screenMode) == 2) {
		if (hi >= 0x17) {
			ww(V::scrollPosHi, 0x17);
			ww(V::scrollPos, 0x2000);
		}
	} else {
		if (hi >= 0x2A) {
			ww(V::scrollPosHi, 0x29);
			ww(V::scrollPos, 0xE000);
		}
	}
	c.AX = (u16)((u16)(scrollRow() * 0x50) + 0x780);
	c.DX = 0x780;
	switch (rb(V::nudgePhase)) {
	case 1:
	{
		c.AX += 0x50;
	} break;
	case 2:
	{
		c.AX -= 0x50;
	} break;
	}
	ww(V::screenStart, c.AX);
	call(N_set_screen_start);
}

