// NEXTDOSVAULT: Command & Conquer's keys, mouse and pads.
//
//   cursor keys, mouse, pad   the pointer (faster while held)
//   CAPS SHIFT + cursor keys  the map moves (a pad: button A held); so it does
//                             when the pointer is at the picture's edge
//   SYMBOL SHIFT (Ctrl)       left button      GRAPH (Alt)  right button
//   CAPS SHIFT                with a click: add a unit to the chosen ones
//   C held                    the PC's Ctrl: fire at that place; with 1 to 0: make a team
//   Z held                    the PC's Alt: drive over it; with 1 to 0: show the team
//   , and .                   the building list up and down
// All else are the game's own keys (td/options.cpp).  On a PC's keyboard the
// right Ctrl and Alt are the game's Ctrl and Alt.
//
// The events are read in the interrupt, 60 times a second, and kept for the
// game with the pointer's place at that moment.
// GPL-3.0 or later
#include "next_cnc.h"
#include "common/wwkeyboard.h"
#include <string.h>

struct event_t { uint16_t key; uint8_t up, mouse; int16_t x, y; };
enum { QUEUE = 128 };
static event_t queue[QUEUE];
static volatile unsigned q_in, q_out;
static int held;                                // cursor keys: 1 up 2 down 4 left 8 right
static uint32_t held_ms, held_for;
static int frac_x, frac_y;
static uint8_t mouse_b, key_b, told_b;          // 1 left 2 right 4 middle
static volatile bool shift;
static volatile int scroll;                     // the map: the same bits as held

static void put(int key, bool up, bool mouse = false)
{
	if (q_in - q_out >= QUEUE) return;
	event_t &e = queue[q_in % QUEUE];
	e.key = key; e.up = up; e.mouse = mouse; e.x = next_mx; e.y = next_my;
	q_in = q_in + 1;
}
static void buttons(void)
{
	static const uint8_t vk[5] = { 0, VK_LBUTTON, VK_RBUTTON, 0, VK_MBUTTON };
	const uint8_t now = mouse_b | key_b;
	for (int b = 1; b < 8; b <<= 1) if ((now ^ told_b) & b) { told_b ^= b; put(vk[b], !(now & b), true); }
}

static const char letters[2][0x3B] = {          // by scan code, without and with Shift
	"\0\0" "1234567890-=\0\0qwertyuiop[]\0\0asdfghjkl;'`\0\\zxcvbnm,./\0*\0 ",
	"\0\0" "!\"#$%^&*()_+\0\0QWERTYUIOP{}\0\0ASDFGHJKL:@~\0|ZXCVBNM<>?\0*\0 "
};
static int vk_of(int code)
{
	const int c = code < 0x3A ? letters[0][code] : 0;
	if (c >= 'a' && c <= 'z') return c - 'a' + VK_A;
	if (c >= '0' && c <= '9') return c - '0' + VK_0;
	switch (code) {
	case 0x01: return VK_ESCAPE;    case 0x0E: return VK_BACK;      case 0x0F: return VK_TAB;
	case 0x1C: case 0x9C: return VK_RETURN;                         case 0x39: return VK_SPACE;
	case 0x2A: case 0x36: return VK_SHIFT;  case 0x9D: return VK_CONTROL;   case 0xB8: return VK_MENU;
	case 0x33: return VK_NONE_BC;   case 0x34: return VK_NONE_BE;   case 0x35: return VK_NONE_BF;
	case 0x27: return VK_NONE_BA;   case 0x28: return VK_NONE_DE;   case 0x0C: return VK_NONE_BD;
	case 0x0D: return VK_NONE_BB;   case 0x1A: return VK_NONE_DB;   case 0x1B: return VK_NONE_DD;
	case 0x57: return VK_F11;       case 0x58: return VK_F12;
	case 0xC7: return VK_HOME;      case 0xCF: return VK_END;       case 0xC9: return VK_PRIOR;     case 0xD1: return VK_NEXT;
	case 0xD2: return VK_INSERT;    case 0xD3: return VK_DELETE;
	}
	if (code >= 0x3B && code <= 0x44) return VK_F1 + code - 0x3B;
	return 0;
}

static void key(int code, bool down)
{
	const int bit = code == 0xC8 || code == 0x48 ? 1 : code == 0xD0 || code == 0x50 ? 2 : code == 0xCB || code == 0x4B ? 4 : code == 0xCD || code == 0x4D ? 8 : 0;
	if (bit) {
		if (down) { if (!held) { held_ms = NG_MS; held_for = 0; } held |= bit; } else held &= ~bit;
		return;
	}
	switch (code) {
	case 0x43: next_perf ^= down; return;       // EXTEND + 9
	case 0x1D: key_b = down ? key_b | 1 : key_b & ~1; buttons(); return;
	case 0x38: key_b = down ? key_b | 2 : key_b & ~2; buttons(); return;
	case 0x2A: case 0x36: shift = down; break;
	}
	const int vk = vk_of(code);
	if (vk) put(vk, !down);
	// (after the letter itself, and let go before it: the letter is typed without Ctrl)
	if (code == 0x2E) put(VK_CONTROL, !down);
	if (code == 0x2C) put(VK_MENU, !down);
}

static void steer(void)
{
	const uint32_t now = NG_MS;
	uint32_t ms = now - held_ms;
	if (shift) { scroll = held; held_ms = now; held_for = 0; return; }
	scroll = 0;
	if (!held || !ms) return;
	held_ms = now;
	if (ms > 100) ms = 100;
	held_for += ms;
	const int speed = held_for >= 550 ? 260 : held_for < 60 ? 60 : 60 + (held_for - 60) * 200 / 490;       // pixels a second
	const int step = speed * 256 * (int) ms / 1000;
	frac_x += (held & 8 ? step : 0) - (held & 4 ? step : 0);
	frac_y += (held & 2 ? step : 0) - (held & 1 ? step : 0);
	const int dx = frac_x / 256, dy = frac_y / 256;
	frac_x -= dx * 256; frac_y -= dy * 256;
	next_pointer_move(dx, dy);
}

void next_input_poll(void)
{
	ng_event e;
	steer();
	while (ng_event_get(&e)) {
		if (e.type == NG_EV_MOUSE) {
			next_pointer_move(e.dx, -e.dy);
			if ((e.buttons & 7) != mouse_b) { mouse_b = e.buttons & 7; buttons(); }
		} else if (e.type == NG_EV_KEY) key(e.code & 0xFF, e.down);
	}
}

// ------------------------------------------------------------ the game's side
class WWKeyboardNext : public WWKeyboardClass
{
public:
	virtual ~WWKeyboardNext() {}
	void Fill_Buffer_From_System(void)
	{
		while (q_out != q_in && !Is_Buffer_Full()) {
			const event_t e = queue[q_out % QUEUE];
			q_out = q_out + 1;
			if (e.mouse) Put_Mouse_Message(e.key, e.x, e.y, e.up); else Put_Key_Message(e.key, e.up);
		}
	}
	KeyASCIIType To_ASCII(unsigned short key)
	{
		if (key & WWKEY_RLS_BIT) return KA_NONE;
		const int vk = key & 0xFF;
		switch (vk) { case VK_ESCAPE: return KA_ESC; case VK_RETURN: return KA_RETURN; case VK_BACK: return KA_BACKSPACE; case VK_TAB: return KA_TAB; }
		for (int c = 0; c < 0x3A; c++) if (letters[0][c] && vk_of(c) == vk)
			return (KeyASCIIType) letters[key & WWKEY_SHIFT_BIT ? 1 : 0][c];
		return KA_NONE;
	}
	bool Is_Analog_Scroll_Active() { return scroll != 0; }
	unsigned char Get_Scroll_Direction()
	{
		static const uint8_t way[16] = { SDIR_NONE, SDIR_N, SDIR_S, SDIR_N, SDIR_W, SDIR_NW, SDIR_SW, SDIR_W,
			SDIR_E, SDIR_NE, SDIR_SE, SDIR_E, SDIR_E, SDIR_N, SDIR_S, SDIR_N };
		return way[scroll & 15];
	}
};
WWKeyboardClass *CreateWWKeyboardClass(void) { return new WWKeyboardNext; }
