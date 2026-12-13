// NEXTDOSVAULT: the little of SDL 2 that Intenseflow (Wolf4SDL) still asks for
// once its picture, sound and input are the Next's own.  The key numbers are
// SDL's, as the game keeps them in its settings file.
// GPL-2.0 or later
#ifndef NEXT_SDL_H
#define NEXT_SDL_H
#include <stdint.h>

typedef struct { uint8_t r, g, b, a; } SDL_Color;

// a picture in memory, a byte a pixel
typedef struct { int w, h, pitch; uint8_t *pixels; } SDL_Surface;

uint32_t SDL_GetTicks(void);
void     SDL_Delay(uint32_t ms);
uint32_t SDL_GetRelativeMouseState(int *x, int *y);
#define SDL_BUTTON(n)     (1 << ((n) - 1))
#define SDL_BUTTON_LEFT   1
#define SDL_BUTTON_MIDDLE 2
#define SDL_BUTTON_RIGHT  3

#define SDLK_(scan) (0x40000000 | (scan))
enum {
	SDLK_BACKSPACE = 8, SDLK_TAB = 9, SDLK_RETURN = 13, SDLK_ESCAPE = 27, SDLK_SPACE = ' ',
	SDLK_EXCLAIM = '!', SDLK_QUOTEDBL = '"', SDLK_HASH = '#', SDLK_DOLLAR = '$', SDLK_AMPERSAND = '&', SDLK_QUOTE = '\'',
	SDLK_LEFTPAREN = '(', SDLK_RIGHTPAREN = ')', SDLK_ASTERISK = '*', SDLK_PLUS = '+', SDLK_COMMA = ',', SDLK_MINUS = '-',
	SDLK_PERIOD = '.', SDLK_SLASH = '/',
	SDLK_0 = '0', SDLK_1, SDLK_2, SDLK_3, SDLK_4, SDLK_5, SDLK_6, SDLK_7, SDLK_8, SDLK_9,
	SDLK_COLON = ':', SDLK_SEMICOLON = ';', SDLK_LESS = '<', SDLK_EQUALS = '=', SDLK_GREATER = '>', SDLK_QUESTION = '?', SDLK_AT = '@',
	SDLK_LEFTBRACKET = '[', SDLK_BACKSLASH = '\\', SDLK_RIGHTBRACKET = ']', SDLK_BACKQUOTE = '`',
	SDLK_a = 'a', SDLK_b, SDLK_c, SDLK_d, SDLK_e, SDLK_f, SDLK_g, SDLK_h, SDLK_i, SDLK_j, SDLK_k, SDLK_l, SDLK_m,
	SDLK_n, SDLK_o, SDLK_p, SDLK_q, SDLK_r, SDLK_s, SDLK_t, SDLK_u, SDLK_v, SDLK_w, SDLK_x, SDLK_y, SDLK_z,
	SDLK_DELETE = 127,
	SDLK_CAPSLOCK = SDLK_(57),
	SDLK_F1 = SDLK_(58), SDLK_F2, SDLK_F3, SDLK_F4, SDLK_F5, SDLK_F6, SDLK_F7, SDLK_F8, SDLK_F9, SDLK_F10, SDLK_F11, SDLK_F12,
	SDLK_PRINTSCREEN, SDLK_SCROLLLOCK, SDLK_PAUSE, SDLK_INSERT, SDLK_HOME, SDLK_PAGEUP,
	SDLK_END = SDLK_(77), SDLK_PAGEDOWN, SDLK_RIGHT, SDLK_LEFT, SDLK_DOWN, SDLK_UP, SDLK_NUMLOCKCLEAR,
	SDLK_KP_DIVIDE, SDLK_KP_MULTIPLY, SDLK_KP_MINUS, SDLK_KP_PLUS, SDLK_KP_ENTER,
	SDLK_KP_1, SDLK_KP_2, SDLK_KP_3, SDLK_KP_4, SDLK_KP_5, SDLK_KP_6, SDLK_KP_7, SDLK_KP_8, SDLK_KP_9, SDLK_KP_0, SDLK_KP_PERIOD,
	SDLK_F13 = SDLK_(104), SDLK_F14, SDLK_F15, SDLK_F16, SDLK_F17, SDLK_F18, SDLK_F19,
	SDLK_LCTRL = SDLK_(224), SDLK_LSHIFT, SDLK_LALT, SDLK_LGUI, SDLK_RCTRL, SDLK_RSHIFT, SDLK_RALT, SDLK_RGUI
};

// what the game keeps for each key (it was a std::unordered_map)
template <class T> struct KeyTable
{
	T of[512];
	T &operator[](int key) { return of[(key & 255) | (key & 0x40000000 ? 256 : 0)]; }
	void clear() { for (T &t : of) t = T(); }
};

#endif
