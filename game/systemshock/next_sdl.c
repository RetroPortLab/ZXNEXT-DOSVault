// NEXTDOSVAULT: the keys, the pointer and the clock, as the engine's own input
// code (lib/INPUT/sdl_events.c) wants them from SDL.
//
//   cursor keys              the pointer; in mouse look, the view; in the title menu, its lines
//   SYMBOL SHIFT (Ctrl)      left click
//   GRAPH (Alt)              right click: fire, use, throw
//   K                        the cursor keys walk and turn / move the pointer
//   EXTEND + 9 (F9) with CAPS SHIFT held: the speed line
// All else are the game's own keys.  A mouse works as on the PC.
// GPL-3.0 or later
#include <string.h>
#include "ngame.h"
#include "next_ss.h"
#undef fopen

enum { W = 320, H = 200, QUEUE = 64 };
int next_perf;
static SDL_Event queue[QUEUE];
static unsigned q_in, q_out;
static int mx = W / 2, my = H / 2, rel_x, rel_y, relative;
static int held, walk;                      // cursor keys held: 1 up 2 down 4 left 8 right
static uint32_t held_ms, held_for;
static int frac_x, frac_y;
static uint8_t mouse_b, key_b, told_b;      // 1 left 2 right
static uint16_t mods;
static int rep_code;
static uint32_t rep_at;

extern int MouseX, MouseY;                  // sdl_events.c: the game may put its pointer elsewhere

Uint32 SDL_GetTicks(void) { return NG_MS; }
void SDL_Delay(Uint32 ms) { uint32_t t = NG_MS; while (NG_MS - t < ms) ; }
int SDL_GetModState(void) { return mods; }

static void put(const SDL_Event *e) { if (q_in - q_out < QUEUE) queue[q_in++ % QUEUE] = *e; }

static uint32_t state(void) { return (told_b & 1 ? SDL_BUTTON_LMASK : 0) | (told_b & 2 ? SDL_BUTTON_RMASK : 0); }
static void moved(int dx, int dy)
{
	SDL_Event e;
	rel_x += dx; rel_y += dy;
	mx += dx; my += dy;
	mx = mx < 0 ? 0 : mx > W - 1 ? W - 1 : mx;
	my = my < 0 ? 0 : my > H - 1 ? H - 1 : my;
	memset(&e, 0, sizeof e);
	e.motion.type = SDL_MOUSEMOTION;
	e.motion.state = state();
	e.motion.x = mx; e.motion.y = my;
	e.motion.xrel = dx; e.motion.yrel = dy;
	put(&e);
}
static void buttons(void)
{
	const uint8_t now = mouse_b | key_b;
	for (int b = 1; b < 4; b <<= 1) if ((now ^ told_b) & b) {
		SDL_Event e;
		memset(&e, 0, sizeof e);
		told_b ^= b;
		e.button.type = now & b ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
		e.button.button = b == 1 ? SDL_BUTTON_LEFT : SDL_BUTTON_RIGHT;
		e.button.state = now & b ? SDL_PRESSED : SDL_RELEASED;
		put(&e);
	}
}

static const char letters[2][0x3B] = {          // by scan code, without and with Shift
	"\0\0" "1234567890-=\0\0qwertyuiop[]\0\0asdfghjkl;'`\0\\zxcvbnm,./\0*\0 ",
	"\0\0" "!\"#$%^&*()_+\0\0QWERTYUIOP{}\0\0ASDFGHJKL:@~\0|ZXCVBNM<>?\0*\0 "
};
static const struct { uint8_t scan; int sym; } others[] = {
	{ 0x01, SDLK_ESCAPE }, { 0x0E, SDLK_BACKSPACE }, { 0x0F, SDLK_TAB }, { 0x1C, SDLK_RETURN }, { 0x9C, SDLK_KP_ENTER },
	{ 0x57, SDLK_F11 }, { 0x58, SDLK_F12 }, { 0x2A, SDLK_LSHIFT }, { 0x36, SDLK_RSHIFT },
	{ 0xC8, SDLK_UP }, { 0xD0, SDLK_DOWN }, { 0xCB, SDLK_LEFT }, { 0xCD, SDLK_RIGHT },
	{ 0xC7, SDLK_HOME }, { 0xCF, SDLK_END }, { 0xC9, SDLK_PAGEUP }, { 0xD1, SDLK_PAGEDOWN }, { 0xD2, SDLK_INSERT }, { 0xD3, SDLK_DELETE },
	{ 0x47, SDLK_KP_7 }, { 0x48, SDLK_KP_8 }, { 0x49, SDLK_KP_9 }, { 0x4B, SDLK_KP_4 }, { 0x4C, SDLK_KP_5 }, { 0x4D, SDLK_KP_6 },
	{ 0x4F, SDLK_KP_1 }, { 0x50, SDLK_KP_2 }, { 0x51, SDLK_KP_3 }, { 0x52, SDLK_KP_0 }, { 0x53, SDLK_KP_PERIOD },
	{ 0x4A, SDLK_KP_MINUS }, { 0x4E, SDLK_KP_PLUS }, { 0xB5, SDLK_KP_DIVIDE }, { 0x37, SDLK_KP_MULTIPLY },
};
static int symbol(int code)
{
	if (code < 0x3A && letters[0][code]) return letters[0][code];
	if (code >= 0x3B && code <= 0x44) return SDLK_F1 + code - 0x3B;
	for (unsigned i = 0; i < sizeof others / sizeof others[0]; i++) if (others[i].scan == code) return others[i].sym;
	return 0;
}

// a text is typed: a save's name, the hacker's (then K is a letter)
extern int next_typing(void);
extern int next_in_menu(void);              // the title menu and its pages: they know the cursor keys

static void key(int code, int down)
{
	SDL_Event e;
	const int sym = symbol(code);
	const int bit = code == 0xC8 ? 1 : code == 0xD0 ? 2 : code == 0xCB ? 4 : code == 0xCD ? 8 : 0;
	if (bit && (!(walk || next_in_menu()) || (held & bit))) {
		if (down) { if (!held) { held_ms = NG_MS; held_for = 0; } held |= bit; } else held &= ~bit;
		return;
	}
	switch (code) {
	case 0x1D: key_b = down ? key_b | 1 : key_b & ~1; buttons(); return;
	case 0x38: case 0xB8: key_b = down ? key_b | 2 : key_b & ~2; buttons(); return;
	case 0x9D: mods = down ? mods | KMOD_CTRL : mods & ~KMOD_CTRL; return;      // (a PC keyboard's right Ctrl: the game's own)
	case 0x2A: case 0x36: mods = down ? mods | KMOD_SHIFT : mods & ~KMOD_SHIFT; break;
	case 0x25: if (!next_typing()) { if (down) { walk = !walk; } return; } break;
	case 0x43: if (mods & KMOD_SHIFT) { if (down) next_perf = !next_perf; return; } break;
	}
	if (!sym) return;
	memset(&e, 0, sizeof e);
	e.key.type = down ? SDL_KEYDOWN : SDL_KEYUP;
	e.key.state = down ? SDL_PRESSED : SDL_RELEASED;
	e.key.keysym.sym = sym;
	e.key.keysym.mod = mods;
	put(&e);
	if (down && sym >= 32 && sym < 127 && !(mods & KMOD_CTRL)) {
		memset(&e, 0, sizeof e);
		e.text.type = SDL_TEXTINPUT;
		e.text.text[0] = letters[mods & KMOD_SHIFT ? 1 : 0][code];
		put(&e);
	}
}

// the pointer goes on while a direction is held, faster after a while
static void steer(void)
{
	const uint32_t now = NG_MS;
	uint32_t ms = now - held_ms;
	int speed, step, dx, dy;
	if (!held || !ms) return;
	held_ms = now;
	if (ms > 100) ms = 100;
	held_for += ms;
	speed = held_for >= 550 ? 260 : held_for < 60 ? 60 : 60 + (held_for - 60) * 200 / 490;      // pixels a second
	step = speed * 256 * (int) ms / 1000;
	frac_x += (held & 8 ? step : 0) - (held & 4 ? step : 0);
	frac_y += (held & 2 ? step : 0) - (held & 1 ? step : 0);
	dx = frac_x / 256; dy = frac_y / 256;
	if (!dx && !dy) return;
	frac_x -= dx * 256; frac_y -= dy * 256;
	moved(dx, dy);
}

static void read_all(void)
{
	ng_event e;
	int dx = 0, dy = 0;
	static int begun;
	if (!begun) { begun = 1; moved(0, 0); }                 // (the pointer starts in the middle)
	else if (q_in == q_out) { mx = MouseX; my = MouseY; }
	steer();
	while (q_in - q_out < QUEUE - 4 && ng_event_get(&e)) {
		if (e.type == NG_EV_MOUSE) {
			dx += e.dx; dy -= e.dy;
			if ((e.buttons & 3) != mouse_b) {
				if (dx || dy) moved(dx, dy);
				dx = dy = 0;
				mouse_b = e.buttons & 3;
				buttons();
			}
		} else if (e.type == NG_EV_KEY) {
			const int code = e.code & 0xFF;
			key(code, e.down);
			// a letter or the backspace repeats while it is held, when a text is typed
			if (e.down) { rep_code = code == 0x0E || (code < 0x3A && letters[0][code]) ? code : 0; rep_at = NG_MS + 450; }
			else if (code == rep_code) rep_code = 0;
		}
	}
	if (dx || dy) moved(dx, dy);
	if (rep_code && next_typing() && (int32_t) (NG_MS - rep_at) >= 0) { rep_at = NG_MS + 60; key(rep_code, 1); }
}

int SDL_PollEvent(SDL_Event *e)
{
	if (q_in == q_out) read_all();
	if (q_in == q_out) return 0;
	*e = queue[q_out++ % QUEUE];
	return 1;
}
void SDL_FlushEvents(Uint32 from, Uint32 to)
{
	unsigned n = q_out;
	read_all();
	for (unsigned i = q_out; i != q_in; i++) {
		const SDL_Event e = queue[i % QUEUE];
		if (e.type < from || e.type > to) queue[n++ % QUEUE] = e;
	}
	q_in = n;
}
void SDL_WarpMouseInWindow(SDL_Window *w, int x, int y) { MouseX = mx = x; MouseY = my = y; }
int SDL_SetRelativeMouseMode(SDL_bool on) { relative = on; rel_x = rel_y = 0; return 0; }
SDL_bool SDL_GetRelativeMouseMode(void) { return relative; }
Uint32 SDL_GetMouseState(int *x, int *y) { if (x) *x = mx; if (y) *y = my; return state(); }
Uint32 SDL_GetRelativeMouseState(int *x, int *y) { *x = rel_x; *y = rel_y; rel_x = rel_y = 0; return state(); }
