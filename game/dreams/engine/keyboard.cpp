// Made from internal/port/keyboard.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

// Hosts deliver keys directly through Machine.SetKey and SetBinding.
// Keep the vector and raw scancode entry points for the DOS interface.
void Ball::installKeyboard() {
	u16 v = V::keyboardVector;
	u16 ax = c.AX;
	u16 bx = c.BX;
	u16 ds = c.DS;
	u16 es = c.ES;
	c.AX = 0x3509;
	c.Int(0x21);
	ww(v, c.BX);
	ww((u16)(v + 2), c.ES);
	c.AX = 0x2509;
	c.DS = c.CS;
	c.DX = N_keyboard_interrupt_handler;
	c.Int(0x21);
	c.AX = ax;
	c.BX = bx;
	c.DS = ds;
	c.ES = es;
}

void Ball::restoreKeyboard() {
	u16 v = V::keyboardVector;
	u16 ax = c.AX;
	u16 ds = c.DS;
	u16 dx = c.DX;
	{
		u16 t1 = 0x2509;
		u16 t2 = rw((u16)(v + 2));
		u16 t3 = rw(v);
		c.AX = t1;
		c.DS = t2;
		c.DX = t3;
	}
	c.Int(0x21);
	c.AX = ax;
	c.DS = ds;
	c.DX = dx;
}

void Ball::keyboardInterrupt() {
	Later later4([&]() { c.Out(0x20, 0x20); });
	u8 raw = c.In(0x60);
	if (raw == 0xe0) {
		extendedKey = true;
		return;
	}
	u8 key = (raw & 0x7f);
	if (extendedKey) {
		extendedKey = false;
		if ((key == 0x2a) || (key == 0x36)) {
			return;
		}
		// synthetic shifts
		key |= 0x80;
	}
	u16 off = (u16)(V::keyState + (u16)((u8)(key >> 3)));
	u8 mask = (u8)(0x1 << ((key & 7)));
	if ((raw & 0x80) == 0) {
		wb(off, (rb(off) | mask));
	} else {
		wb(off, (rb(off) & ~(mask)));
	}
}

// keyDown reports a key_state bit through xlat, as the original tests do.
bool Ball::keyBit(u16 k) {
	c.BX = V::keyState;
	c.AX = k;
	c.SetAL(rb((u16)(c.BX + (u16)(c.AL()))));
	return (c.AH() & c.AL()) != 0;
}

// clearKeyboardState waits until no key is down. The original waits in a
// loop without frames for the keyboard interrupt to see the keys go up;
// here a frame runs in each turn, so the host can release them.
void Ball::clearKeyboardState() {
	for (; ; ) {
		bool up = true;
		for (u16 i = 0x0; i < 0x20; i++) {
			if (rb((u16)(V::keyState + i)) != 0) {
				up = false;
				break;
			}
		}
		if (up) {
			c.ZF = true;
			return;
		}
		call(N_wait_vsync);
	}
}

// keyDown reports whether the key of key table entry at kv (scan index
// in the low byte, mask in the high byte) is down, like xlat and test.
bool Ball::keyDown(u16 kv) {
	c.BX = V::keyState;
	c.AX = rw(kv);
	c.SetAL(rb((u16)(c.BX + (u16)(c.AL()))));
	return (c.AH() & c.AL()) != 0;
}

// escPressed is the Esc test of the play loops (key_state bit 1 of the
// first byte, through xlat).
bool Ball::escPressed() {
	c.BX = V::keyState;
	c.AX = 0x200;
	c.SetAL(rb((u16)(c.BX + (u16)(c.AL()))));
	return (c.AH() & c.AL()) != 0;
}

