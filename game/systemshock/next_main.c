// NEXTDOSVAULT: System Shock's start, its picture and its memory: what
// Shockolate's MacSrc (Shock.c, InitMac.c, ShockBitmap.c, Modding.c) did with SDL.
//
// The game's folder: the menu's data= (its gamescr.res), saves= (saved games,
// settings and the key list).
// GPL-3.0 or later
#include "precompiled.h"
#include <malloc.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "ngame.h"
#include "lg.h"
#include "error.h"
#include "2d.h"
#include "lgsndx.h"
#include "musicai.h"
#include "rect.h"
#include "region.h"
#include "objects.h"
#include "InitMac.h"
#include "Shock.h"
#include "ShockBitmap.h"
#include "Prefs.h"
#include "Modding.h"
#include "res.h"
#include "frtypes.h"
#include "mainloop.h"
#include "setup.h"
#include "status.h"
#include "next_ss.h"

// ------------------------------------------------------------ memory
extern char __heap_start[], __heap_end[];
void *__real_malloc(size_t n);
void *__real_calloc(size_t a, size_t b);
void *__real_realloc(void *p, size_t n);

uint32_t next_heap_free(void)
{
	const struct mallinfo mi = mallinfo();
	return (uint32_t) mi.fordblks + (uint32_t) (__heap_end - (char *) sbrk(0));
}
// The engine's resources stay in memory as long as there is room: when there
// is none left, those used longest ago go, until the block fits
static void none(size_t n)
{
	static char t[64];
	snprintf(t, sizeof t, "Out of memory (%u wanted, %u free)", (unsigned) n, (unsigned) next_heap_free());
	ng_exit(t);
}
static int room(size_t n)
{
	static int busy;
	int r;
	if (busy) return 0;
	busy = 1; r = ResMakeRoom(n); busy = 0;
	return r;
}
void *__wrap_malloc(size_t n)
{
	void *p;
	while (!(p = __real_malloc(n ? n : 1))) if (!room(n)) none(n);
	return p;
}
void *__wrap_calloc(size_t a, size_t b)
{
	void *p = __wrap_malloc(a * b);
	memset(p, 0, a * b);
	return p;
}
void *__wrap_realloc(void *o, size_t n)
{
	void *p;
	while (!(p = __real_realloc(o, n ? n : 1))) if (!room(n)) none(n);
	return p;
}

// ------------------------------------------------------------ C++ without its library
void *_Znwj(size_t n) { return malloc(n); }
void *_Znaj(size_t n) { return malloc(n); }
void _ZdlPv(void *p) { free(p); }
void _ZdaPv(void *p) { free(p); }
void _ZdlPvj(void *p, size_t n) { free(p); }
void _ZdaPvj(void *p, size_t n) { free(p); }
void __cxa_pure_virtual(void) { ng_exit("pure virtual"); }
int __cxa_atexit(void (*f)(void *), void *a, void *d) { return 0; }
void *__dso_handle;
__attribute__((used)) void abort(void) { ng_exit("abort"); }
__attribute__((used)) void __assert_func(const char *file, int line, const char *func, const char *what)
{
	static char t[100];
	const char *f = strrchr(file, '/');
	snprintf(t, sizeof t, "%s line %d: %s", f ? f + 1 : file, line, what);
	ng_exit(t);
}
extern void (*__init_array_start[])(void), (*__init_array_end[])(void);

// ------------------------------------------------------------ what the engine knows of its surroundings
bool gPlayingGame;
grs_screen *cit_screen;
SDL_Window *window;
SDL_Renderer *renderer;
SDL_Palette *sdlPalette;
int num_args;
char **arg_values;
char gShockResDir[1024 / 8];
uint32_t gShockTicks, *tmd_ticks = &gShockTicks;
static uint8_t picture[NG_W * NG_H] __attribute__((aligned(4)));
static uint8_t view[NG_W * NG_H] __attribute__((aligned(4)));        // where the engine draws the 3D view, to copy it from
static SDL_Surface surface = { NG_W, NG_H, picture }, offscreen = { NG_W, NG_H, view };
SDL_Surface *drawSurface = &surface, *offscreenDrawSurface = &offscreen;
intptr_t *gScreenAddress = (intptr_t *) picture;
int32_t gScreenRowbytes = NG_W, gScreenWide = NG_W, gScreenHigh = NG_H;

void CleanupAndExit(void) { ng_exit("System Shock stopped with an error"); }
bool CheckArgument(char *arg) { return false; }
void ChangeScreenSize(int w, int h) {}
bool MouseCaptured = false;
void CaptureMouse(bool on)
{
	extern int mlook_enabled;
	SDL_SetRelativeMouseMode(on && mlook_enabled);
}

char *modding_archive_override;
char *modding_additional_files[MAX_MOD_FILES];
int num_mod_files;
int LoadModFiles(void) { return 0; }

void log_log(int level, const char *file, int line, const char *fmt, ...)
{
	char t[120];
	va_list a;
	va_start(a, fmt);
	vsnprintf(t, sizeof t, fmt, a);
	va_end(a);
	ng_log(t);
}

// a name or a text is being typed: next_sdl.c
int next_typing(void)
{
	extern int next_setup_typing(void), next_wrapper_typing(void);
	return next_setup_typing() || next_wrapper_typing();
}

int next_in_menu(void) { return _current_loop == SETUP_LOOP; }

// ------------------------------------------------------------ the picture
static uint8_t rgb[768];
bool UseCutscenePalette = FALSE;                // see cutsloop.c

void SetSDLPalette(int index, int count, uchar *pal)
{
	static uint8_t lut[256];
	static int made = -1;
	int g = gShockPrefs.doGamma;
	g = g < 10 ? 10 : g > 100 ? 100 : g;
	if (g != made) {
		const float d = 1 - g / 100.0f, e = 1 / ((1 - d * d) * 2.2f);
		for (int i = 0; i < 256; i++) lut[i] = (uint8_t) (powf(i / 255.0f, e) * 255);
		made = g;
	}
	for (int i = index * 3; i < (index + count) * 3 && i < 768; i++) rgb[i] = lut[*pal++];
	if (!UseCutscenePalette) rgb[765] = rgb[766] = rgb[767] = 0;
	ng_palette(rgb);
}

static char line[64];
static uint16_t glyph(char c)
{
	static const uint16_t d[10] = { 0x7B6F, 0x2C97, 0x73E7, 0x73CF, 0x5BC9, 0x79CF, 0x79EF, 0x7249, 0x7BEF, 0x7BCF };
	if (c >= '0' && c <= '9') return d[c - '0'];
	switch (c) {
	case 'D': return 0x6B6E; case 'E': return 0x79E7; case 'F': return 0x79E4; case 'K': return 0x5BAD; case 'M': return 0x5FED;
	case 'N': return 0x6B6D; case 'P': return 0x7BE4; case 'S': return 0x79CF; case 'U': return 0x5B6F;
	}
	return 0;
}
static void write_line(uint8_t *to)
{
	int hi = 0, lo = 0, best = -1, worst = 1 << 30;
	const int n = strlen(line);
	for (int i = 0; i < 256; i++) {
		const int v = rgb[i * 3] + 2 * rgb[i * 3 + 1] + rgb[i * 3 + 2];
		if (v > best) { best = v; hi = i; }
		if (v < worst) { worst = v; lo = i; }
	}
	for (int y = 0; y < 9; y++) memset(to + y * NG_W, lo, n * 4 + 3);
	for (int i = 0; i < n; i++) {
		const uint16_t g = glyph(line[i]);
		for (int r = 0; r < 5; r++) for (int c = 0; c < 3; c++)
			if (g >> (14 - r * 3 - c) & 1) to[(2 + r) * NG_W + 2 + i * 4 + c] = hi;
	}
}

static int log_line;
void SDLDraw(void)
{
	static uint32_t t0, frames;
	uint8_t under[NG_W * 9];
	const uint32_t now = NG_MS;
	next_sound_poll();
	frames++;
	if (now - t0 >= 1000) {
		snprintf(line, sizeof line, "FPS %u SND %u MEM %uK UN %u", (unsigned) (frames * 1000 / (now - t0)),
			(unsigned) (next_snd_us / frames / 1000), (unsigned) (next_heap_free() >> 10), (unsigned) (next_misaligned_n / frames));
		if (log_line) { ng_log(line); next_misaligned_log(); }
		t0 = now; frames = 0; next_snd_us = 0; next_misaligned_n = 0;
	}
	if (next_perf) { memcpy(under, picture, sizeof under); write_line(picture); }     // (the game draws only what changes)
	ng_show(picture, 0);
	if (next_perf) memcpy(picture, under, sizeof under);
}

void InitSDL(void)
{
	extern grs_screen *svga_screen;
	extern short svga_mode_data[];
	gr_init();
	gr_set_mode(svga_mode_data[0], TRUE);
	grd_mode_cap.vbase = (uchar *) picture;
	svga_screen = cit_screen = gr_alloc_screen(grd_cap->w, grd_cap->h);
	gr_set_screen(svga_screen);
	gr_alloc_ipal();
}

// ------------------------------------------------------------ the start
int main(int argc, char **argv)
{
	extern void init_all(void), CreateDefaultKeybindsFile(void), LoadHotkeyKeybinds(void), LoadMoveKeybinds(void);
	extern errtype load_da_palette(void);
	extern void splash_draw(bool show_splash);
	extern void stop_music(void);
	extern short mode_id;
	const char *data = ng_arg("data", 0), *saves = ng_arg("saves", 0);

	next_trap_start();
	log_line = ng_arg("perf", 0) != 0;                  // (for tests: the speed line in the log)
	next_files_start(data ? data : "/nextdosvault/systemshock/data/gamescr.res", saves ? saves : "/nextdosvault/systemshock/saves");
	for (void (**f)(void) = __init_array_start; f < __init_array_end; f++) (*f)();
	if (next_access("res/data/digifx.res", 0) || next_access("res/data/citmat.res", 0))
		ng_exit("Not all of System Shock's data files are in the folder");

	next_music_start();
	next_sound_start();
	SetDefaultPrefs();
	LoadPrefs();
	mode_id = gShockPrefs.doVideoMode = 0;              // 320 x 200
	gShockPrefs.doUseOpenGL = false;
	CreateDefaultKeybindsFile();
	LoadHotkeyKeybinds();
	LoadMoveKeybinds();

	init_all();
	setup_init();
	gPlayingGame = true;
	load_da_palette();
	gr_clear(0xFF);
	splash_draw(!ng_arg("nosplash", 0));

	_new_mode = _current_loop = SETUP_LOOP;
	loopmode_enter(SETUP_LOOP);
	mainloop(argc, argv);

	status_bio_end();
	stop_music();
	return 0;
}
