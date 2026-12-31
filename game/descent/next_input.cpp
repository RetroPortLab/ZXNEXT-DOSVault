// NEXTDOSVAULT: Descent's keys and mouse.  The engine's keyboard code
// (platform/key.cpp) was fed by the PC's keyboard interrupt, and is so here,
// 140 times a second: a key counts for as long as it was down, however slow the
// picture is.  A pad's buttons come as keys, by the core's menu.
//
// Where a menu waits (next_menus), Fire's key also chooses, so that a pad is
// enough; and a key held down repeats, as the PC's did.
// GPL-3.0 or later, with leave to be linked with the engine
// NEXT: -O2
#include "next_descent.h"
#include "platform/key.h"
#include "platform/mouse.h"
#include "platform/platform.h"

int next_menus;                                 // how many menus are open (main_d1/, main_d2/newmenu.cpp)
static volatile int dx, dy;
static uint8_t buttons;
static int again;                               // the key that is held, 0: none
static uint32_t again_ms;

static void key(int code, bool down)
{
	if (code == 0x43) { if (down) next_perf ^= 1; return; }     // EXTEND + 9
	if (next_menus && code == 0x1D) code = 0x1C;
	if (!down && code == 0x1C) KeyReleased(0x1D);
	if (!down && code == 0x1D) KeyReleased(0x1C);
	if (down) {
		KeyPressed(code);
		again = code; again_ms = NG_MS + 400;
	} else {
		KeyReleased(code);
		if (again == code) again = 0;
	}
}
void next_input_poll(void)
{
	ng_event e;
	while (ng_event_get(&e)) {
		if (e.type == NG_EV_KEY) key(e.code & 0xFF, e.down);
		else if (e.type == NG_EV_MOUSE) {
			dx += e.dx; dy -= e.dy;
			for (int b = 0; b < 3; b++) if ((buttons ^ e.buttons) >> b & 1) {
				if (e.buttons >> b & 1) MousePressed(b); else MouseReleased(b);
			}
			buttons = e.buttons & 7;
		}
	}
	if (again && (int32_t) (NG_MS - again_ms) >= 0) {
		again_ms = NG_MS + 60;
		if (keyd_repeat) KeyPressed(again);
	}
}
void plat_do_events() {}

void mouse_get_delta(int *x, int *y)
{
	const uint32_t s = next_irq_off();
	*x = dx; *y = dy;
	dx = dy = 0;
	next_irq_back(s);
}
int mouse_get_btns() { return buttons; }
void mouse_get_pos(int *x, int *y) { *x = 319; *y = 199; }      // (no pointer: the menus go by keys)
void mouse_set_pos(int, int) {}
void plat_set_mouse_relative_mode(int) {}
