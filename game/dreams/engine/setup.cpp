// Made from internal/port/setup.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

// The table setups only store the table's data pointers and numbers into
// DS and call the palette and layer routines. Their steps, in order, are
// listed in the hints files (`setup` lines, from tools/setuphints.py): the
// values are addresses and numbers of each EXE, the order is the code.
// runSetup runs the setup steps of table t (4: the common start).
void Ball::runSetup(u16 t) {
	{
		for (int n1 = 0; n1 < COUNT(setup); n1++) {
			const auto s = setup[n1];
			if (s[0] != t) {
				continue;
			}
			switch (s[1]) {
			case 0:
			{
				ww(s[2], s[3]);
			} break;
			case 1:
			{
				c.SI = s[2];
			} break;
			case 2:
			{
				callAt(s[2]);
			} break;
			}
		}
	}
}

// tableSetup sets up the sprite records, then the selected table, then
// copies the first frames of the flipper sprites.
void Ball::tableSetup() {
	runSetup(4);
	for (u8 t = 0x0; t < 4; t++) {
		c.Sub8(rb(V::tableNumber), t, false);
		if (rb(V::tableNumber) == t) {
			{
				const u16 setups[] = {N_table_setup_0, N_table_setup_1, N_table_setup_2, N_table_setup_3};
				call(setups[t]);
			}
		}
	}
	c.BX = rw(V::spriteFrames);
	{
		const u16 list2[] = {0, 4, 0x32, 0x36};
		for (int i = 0; i < COUNT(list2); i++) {
			const auto o = list2[i];
			c.AX = rw((u16)(c.BX + o));
			u16 dst = V::spriteFrameCopyA;
			if (i >= 2) {
				dst = V::spriteFrameCopyB;
			}
			ww((u16)(dst + (u16)((u16)((i & 1)) * 2)), c.AX);
		}
	}
}

