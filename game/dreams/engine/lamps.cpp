// Made from internal/port/lamps.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

// Light group records: +0 first light, +16h frames to the next animation
// step, +17h its reload, +18h phase of the fill animation.
// Light records: +0 flags (1 random pick showing its flash phase, 2 the
// same for group flashes, 4 shows its blink state, 10h lit means off,
// 20h fill animation, 40h blinks), +1 lit (a bit per player), +2 blink
// state, +3 flash phase, +4 palette entry record, +6 next light.
// lightUpdate is the per-frame light work of the rules: animation, the
// lamp palette, table 0's draining chains and the ladder blinks. It
// leaves every register as it found it.
void Ball::lightUpdate() {
	u16 ax = c.AX;
	u16 bx = c.BX;
	u16 cx = c.CX;
	u16 dx = c.DX;
	u16 si = c.SI;
	u16 di = c.DI;
	u16 bp = c.BP;
	lightAnimate();
	lightRefresh();
	lightDrain();
	blinkNextLight();
	c.AX = ax;
	c.BX = bx;
	c.CX = cx;
	c.DX = dx;
	c.SI = si;
	c.DI = di;
	c.BP = bp;
}

// lightAnimate steps the animation of every light group whose step
// counter ran out: blinking lights toggle, and a fill animation sets one
// more light of the chain to its phase per step, flipping the phase once
// the whole chain has it. Lights without flag 4 only animate in attract.
void Ball::lightAnimate() {
	bool attract = (rb(V::attractLights) != 0);
	for (u16 list = rw(V::lightGroups); ; list += 2) {
		u16 g = rw(list);
		if ((s16)(g) < 0) {
			return;
		}
		if (rb((u16)(g + 0x16)) != 0) {
			wb((u16)(g + 0x16), (u8)(rb((u16)(g + 0x16)) - 1));
			continue;
		}
		wb((u16)(g + 0x16), rb((u16)(g + 0x17)));
		for (u16 l = rw(g); ; ) {
			u8 fl = rb(l);
			if (!attract && ((fl & 4) == 0)) {
				break;
			}
			if ((fl & 0x40) != 0) {
				wb((u16)(l + 2), (u8)~rb((u16)(l + 2)));
				{
					l = rw((u16)(l + 6));
					if (l != 0) {
						continue;
					}
				}
				wb((u16)(g + 0x16), (u8)(rb((u16)(g + 0x16)) - 1));
				break;
			}
			if ((fl & 0x20) != 0) {
				u8 phase = rb((u16)(g + 0x18));
				for (; ; l = rw((u16)(l + 6))) {
					if (rb((u16)(l + 2)) != phase) {
						wb((u16)(l + 2), phase);
						break;
					}
					if (rw((u16)(l + 6)) == 0) {
						wb((u16)(g + 0x18), (u8)~phase);
						break;
					}
				}
			}
			break;
		}
	}
}

// lightRefresh shows each light lit or unlit for the current player by
// copying its on or off color into the palette, changing at most 10
// lights a frame. The player record keeps what each light shows (+18h
// on, one byte per light in group order); a tilt shows them all off.
void Ball::lightRefresh() {
	bool attract = (rb(V::attractLights) != 0);
	u8 bit = rb(V::playerBit);
	u16 shown = (u16)(rw(V::playerRecord) + 0x18);
	int left = 10;
	for (u16 list = rw(V::lightGroups); ; list += 2) {
		u16 g = rw(list);
		if ((s16)(g) < 0) {
			return;
		}
		for (u16 l = rw(g); l != 0; l = rw((u16)(l + 6))) {
			u8 fl = rb(l);
			u8 on{};
			if ((fl & 2) != 0) {
				on = rb((u16)(l + 3));
			} else {
				on = (rb((u16)(l + 1)) & bit);
				if ((fl & 0x10) != 0) {
					// inverted: unlit is off, lit shows its blink state
					if (on == 0) {
						goto show;
					}
					on = 0;
				}
				if (attract || ((fl & 4) != 0)) {
					on |= rb((u16)(l + 2));
				}
			}
			show:;
			bool want = ((on != 0) && (rb(V::tilted) == 0));
			if (((rb(shown) != 0)) == want) {
				shown++;
				continue;
			}
			if (want) {
				wb(shown, 0xFF);
			} else {
				wb(shown, 0);
			}
			{
				c.SI = rw((u16)(l + 4));
				if (c.SI != 0) {
					lampColor(want);
				}
			}
			shown++;
			{
				left--;
				if (left == 0) {
					return;
				}
			}
		}
	}
}

// lightDrain runs the draining chains of table 0: each chain has a
// timer (+0, reload +2); when it runs out, the last lit light of its
// light group (+4) goes off with the chain's sound (+8: effect, music),
// and the current player's counter in the record at +6 counts down.
void Ball::lightDrain() {
	if (rb(V::tableNumber) != 0) {
		return;
	}
	u8 bit = rb(V::playerBit);
	for (u16 list = rw(V::drainChains); ; list += 2) {
		u16 ch = rw(list);
		if ((s16)(ch) < 0) {
			return;
		}
		if (rw(ch) == 0) {
			ww(ch, rw((u16)(ch + 2)));
			drainLast(ch, bit);
			{
				u16 rec = rw((u16)(ch + 6));
				if (rec != 0) {
					u16 n = (u16)((u16)(rec + 2) + (u16)(rb(V::playerNumber)));
					if (rb(n) != 0) {
						wb(n, (u8)(rb(n) - 1));
					}
				}
			}
		}
		ww(ch, (u16)(rw(ch) - 1));
	}
}

// drainLast switches off the last of the leading lit lights of the light
// group of chain ch. The lit lights are listed in drain_stack on the way;
// the word before it stands in when none is lit.
void Ball::drainLast(u16 ch, u8 bit) {
	u16 sp = V::drainStack;
	{
		u16 grp = rw((u16)(ch + 4));
		if (grp != 0) {
			for (u16 l = rw(grp); ; ) {
				if ((rb((u16)(l + 1)) & bit) == 0) {
					break;
				}
				ww(sp, l);
				sp += 2;
				{
					l = rw((u16)(l + 6));
					if (l == 0) {
						break;
					}
				}
			}
		}
	}
	sp -= 2;
	u16 l = rw(sp);
	if ((l == 0) || ((rb((u16)(l + 1)) & bit) == 0)) {
		return;
	}
	wb((u16)(l + 1), (rb((u16)(l + 1)) & ~(bit)));
	{
		u16 snd = rw((u16)(ch + 8));
		if (snd != 0) {
			wb(V::effectRequest, (u8)((u16)(snd >> 8)));
			wb(V::musicRequest, (u8)(snd));
		}
	}
}

// blinkNextLight makes the first unlit light of every ladder group blink
// and clears every light after it.
void Ball::blinkNextLight() {
	u8 bit = rb(V::playerBit);
	for (u16 list = rw(V::ladderGroups); ; list += 2) {
		u16 g = rw(list);
		if ((s16)(g) < 0) {
			return;
		}
		u16 l = rw(g);
		for (; (rb((u16)(l + 1)) & bit) != 0; ) {
			{
				l = rw((u16)(l + 6));
				if (l == 0) {
					break;
				}
			}
		}
		if (l == 0) {
			continue;
		}
		wb(l, (rb(l) | 0x40));
		for (l = rw((u16)(l + 6)); l != 0; l = rw((u16)(l + 6))) {
			wb(l, (rb(l) & 0xBF));
			wb((u16)(l + 1), (rb((u16)(l + 1)) & ~(bit)));
			wb((u16)(l + 2), 0);
		}
	}
}

