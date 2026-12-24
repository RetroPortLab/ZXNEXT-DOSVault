// NEXTDOSVAULT: the little of SDL 2 that Shockolate's game code uses, done by
// next_sdl.c on the Next: events, the clock, the pointer, one audio stream.
// GPL-3.0 or later
#ifndef SDL_h_
#define SDL_h_
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef uint8_t Uint8; typedef uint16_t Uint16; typedef uint32_t Uint32; typedef int32_t Sint32; typedef int16_t Sint16;
typedef int SDL_bool;
#define SDL_TRUE 1
#define SDL_FALSE 0
#define SDL_ENABLE 1
#define SDL_DISABLE 0
#define SDL_QUERY -1
typedef struct SDL_Window SDL_Window;
typedef struct SDL_Renderer SDL_Renderer;
typedef struct { Uint8 r, g, b, a; } SDL_Color;
typedef struct { SDL_Color *colors; } SDL_Palette;
typedef struct { int w, h; void *pixels; } SDL_Surface;
typedef struct { volatile int value; } SDL_atomic_t;
static inline int SDL_AtomicGet(SDL_atomic_t *a) { return a->value; }
static inline int SDL_AtomicSet(SDL_atomic_t *a, int v) { int o = a->value; a->value = v; return o; }

typedef enum {
	SDLK_a = 'a', SDLK_b = 'b', SDLK_c = 'c', SDLK_d = 'd', SDLK_e = 'e', SDLK_f = 'f',
	SDLK_g = 'g', SDLK_h = 'h', SDLK_i = 'i', SDLK_j = 'j', SDLK_k = 'k', SDLK_l = 'l',
	SDLK_m = 'm', SDLK_n = 'n', SDLK_o = 'o', SDLK_p = 'p', SDLK_q = 'q', SDLK_r = 'r',
	SDLK_s = 's', SDLK_t = 't', SDLK_u = 'u', SDLK_v = 'v', SDLK_w = 'w', SDLK_x = 'x',
	SDLK_y = 'y', SDLK_z = 'z', SDLK_0 = '0', SDLK_1 = '1', SDLK_2 = '2', SDLK_3 = '3',
	SDLK_4 = '4', SDLK_5 = '5', SDLK_6 = '6', SDLK_7 = '7', SDLK_8 = '8', SDLK_9 = '9',
	SDLK_EQUALS = '=', SDLK_MINUS = '-', SDLK_RIGHTBRACKET = ']', SDLK_LEFTBRACKET = '[', SDLK_QUOTE = '\'', SDLK_SEMICOLON = ';',
	SDLK_BACKSLASH = '\\', SDLK_COMMA = ',', SDLK_SLASH = '/', SDLK_PERIOD = '.', SDLK_BACKQUOTE = '`', SDLK_SPACE = ' ',
	SDLK_RETURN = '\r', SDLK_TAB = '\t', SDLK_BACKSPACE = '\b', SDLK_ESCAPE = '\033', SDLK_DELETE = '\177', SDLK_KP_PERIOD = 0x40000100,
	SDLK_KP_MULTIPLY = 0x40000101, SDLK_KP_PLUS = 0x40000102, SDLK_KP_CLEAR = 0x40000103, SDLK_KP_DIVIDE = 0x40000104, SDLK_KP_ENTER = 0x40000105, SDLK_KP_MINUS = 0x40000106,
	SDLK_KP_EQUALS = 0x40000107, SDLK_KP_0 = 0x40000108, SDLK_KP_1 = 0x40000109, SDLK_KP_2 = 0x4000010a, SDLK_KP_3 = 0x4000010b, SDLK_KP_4 = 0x4000010c,
	SDLK_KP_5 = 0x4000010d, SDLK_KP_6 = 0x4000010e, SDLK_KP_7 = 0x4000010f, SDLK_KP_8 = 0x40000110, SDLK_KP_9 = 0x40000111, SDLK_F1 = 0x40000112,
	SDLK_F2 = 0x40000113, SDLK_F3 = 0x40000114, SDLK_F4 = 0x40000115, SDLK_F5 = 0x40000116, SDLK_F6 = 0x40000117, SDLK_F7 = 0x40000118,
	SDLK_F8 = 0x40000119, SDLK_F9 = 0x4000011a, SDLK_F10 = 0x4000011b, SDLK_F11 = 0x4000011c, SDLK_F12 = 0x4000011d, SDLK_F13 = 0x4000011e,
	SDLK_F14 = 0x4000011f, SDLK_F15 = 0x40000120, SDLK_F16 = 0x40000121, SDLK_F17 = 0x40000122, SDLK_F18 = 0x40000123, SDLK_F19 = 0x40000124,
	SDLK_F20 = 0x40000125, SDLK_VOLUMEUP = 0x40000126, SDLK_VOLUMEDOWN = 0x40000127, SDLK_MUTE = 0x40000128, SDLK_HELP = 0x40000129, SDLK_HOME = 0x4000012a,
	SDLK_END = 0x4000012b, SDLK_PAGEUP = 0x4000012c, SDLK_PAGEDOWN = 0x4000012d, SDLK_INSERT = 0x4000012e, SDLK_LEFT = 0x4000012f, SDLK_RIGHT = 0x40000130,
	SDLK_UP = 0x40000131, SDLK_DOWN = 0x40000132, SDLK_LSHIFT = 0x40000133, SDLK_RSHIFT = 0x40000134, SDLK_LCTRL = 0x40000135, SDLK_RCTRL = 0x40000136,
	SDLK_LALT = 0x40000137, SDLK_RALT = 0x40000138, SDLK_LGUI = 0x40000139, SDLK_RGUI = 0x4000013a, SDLK_CAPSLOCK = 0x4000013b
} SDL_KeyCode;
typedef Sint32 SDL_Keycode;
#define KMOD_SHIFT 3
#define KMOD_CTRL 0xC0
#define KMOD_ALT 0x300
typedef struct { SDL_Keycode sym; Uint16 mod; } SDL_Keysym;
enum { SDL_QUIT = 0x100, SDL_WINDOWEVENT = 0x200, SDL_KEYDOWN = 0x300, SDL_KEYUP, SDL_TEXTINPUT = 0x303,
	SDL_MOUSEMOTION = 0x400, SDL_MOUSEBUTTONDOWN, SDL_MOUSEBUTTONUP, SDL_MOUSEWHEEL };
enum { SDL_WINDOWEVENT_MOVED = 4, SDL_WINDOWEVENT_RESIZED, SDL_WINDOWEVENT_SIZE_CHANGED, SDL_WINDOWEVENT_FOCUS_GAINED = 12, SDL_WINDOWEVENT_FOCUS_LOST };
#define SDL_PRESSED 1
#define SDL_RELEASED 0
#define SDL_BUTTON_LEFT 1
#define SDL_BUTTON_MIDDLE 2
#define SDL_BUTTON_RIGHT 3
#define SDL_BUTTON(x) (1 << ((x) - 1))
#define SDL_BUTTON_LMASK SDL_BUTTON(1)
#define SDL_BUTTON_RMASK SDL_BUTTON(3)
typedef union {
	Uint32 type;
	struct { Uint32 type; Uint8 state; SDL_Keysym keysym; } key;
	struct { Uint32 type; char text[8]; } text;
	struct { Uint32 type; Uint8 button, state; } button;
	struct { Uint32 type, state; Sint32 x, y, xrel, yrel; } motion;
	struct { Uint32 type; Sint32 x, y; } wheel;
	struct { Uint32 type; Uint8 event; Sint32 data1, data2; } window;
} SDL_Event;
int SDL_PollEvent(SDL_Event *e);
void SDL_FlushEvents(Uint32 from, Uint32 to);
Uint32 SDL_GetTicks(void);
void SDL_Delay(Uint32 ms);
int SDL_GetModState(void);

#define SDL_WINDOW_FULLSCREEN_DESKTOP 0x1001
#define SDL_WINDOW_MAXIMIZED 0x80
#define SDL_WINDOW_INPUT_FOCUS 0x200
#define SDL_WINDOWPOS_CENTERED 0
static inline int SDL_SetWindowFullscreen(SDL_Window *w, Uint32 f) { return 0; }
static inline Uint32 SDL_GetWindowFlags(SDL_Window *w) { return SDL_WINDOW_INPUT_FOCUS; }
static inline void SDL_SetWindowPosition(SDL_Window *w, int x, int y) {}
static inline void SDL_GetWindowSize(SDL_Window *win, int *w, int *h) { *w = 320; *h = 200; }
static inline void SDL_RenderGetLogicalSize(SDL_Renderer *r, int *w, int *h) { *w = 320; *h = 200; }
static inline int SDL_ShowCursor(int on) { return 0; }
void SDL_WarpMouseInWindow(SDL_Window *w, int x, int y);
int SDL_SetRelativeMouseMode(SDL_bool on);
SDL_bool SDL_GetRelativeMouseMode(void);
Uint32 SDL_GetMouseState(int *x, int *y);
Uint32 SDL_GetRelativeMouseState(int *x, int *y);
static inline void SDL_free(void *p) { free(p); }
char *SDL_GetPrefPath(const char *org, const char *app);

// one stream of 8-bit sound: the films' and the logs' voices (next_sound.c)
typedef Uint32 SDL_AudioDeviceID;
typedef struct SDL_AudioStream SDL_AudioStream;
#define AUDIO_U8 0x0008
#define AUDIO_S16SYS 0x8010
SDL_AudioStream *SDL_NewAudioStream(int sfmt, int sch, int srate, int dfmt, int dch, int drate);
int SDL_AudioStreamPut(SDL_AudioStream *s, const void *buf, int len);
int SDL_AudioStreamGet(SDL_AudioStream *s, void *buf, int len);
int SDL_AudioStreamAvailable(SDL_AudioStream *s);
void SDL_AudioStreamClear(SDL_AudioStream *s);
void SDL_FreeAudioStream(SDL_AudioStream *s);
void SDL_PauseAudioDevice(SDL_AudioDeviceID d, int on);
#ifdef __cplusplus
}
#endif
#endif
