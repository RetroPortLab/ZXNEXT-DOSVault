// NEXTDOSVAULT: Magic Carpet's start and main loop, its keys and its picture.
// This stands in for the Magic Carpet port's mcport/main.cpp (SDL): the front
// end runs a frame at a time, a level at the game's 25 ticks a second with a
// picture after each; the sound is in next_sound.cpp.
//
// The game is played with a mouse.  Here its pointer is also moved by the
// cursor keys (a pad's direction buttons come as them):
//   in the menus and the spell book   the keys move the pointer
//   in flight                         the keys steer: the pointer is held away
//                                     from the middle, and goes back when let go
//   SYMBOL SHIFT (Ctrl) or Z          the left mouse button: left hand's spell
//   GRAPH (Alt) or X                  the right mouse button: right hand's spell
//   W S A D                           faster, slower, slide left and right
//   ENTER                             the spell book and map
//   EXTEND + 9, EXTEND + 0            the speed line; the profiler (saves/prof.bin)
// All other keys are the game's own.
//
// The game's folder: the menu's data= (its carpet.exe), saves= (the saves).
// GPL-3.0 or later
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <unistd.h>
#include <new>
#include <string>
#include <chrono>
extern "C" {
#include "ngame.h"
}
#include "next_mc.h"
#include "mcengine/engine.h"
#include "mcengine/game.h"
#include "mcengine/frontend.h"
#include "mcengine/input.h"
#include "mcengine/palette_fx.h"
#include "mcengine/hud.h"
#include "mcengine/player.h"
#include "mcengine/sound.h"
#include "mcengine/demo.h"
#include "mcengine/sim.h"
#include "mcengine/savegame.h"
#include "mcengine/ui_draw.h"
#include "mcengine/mc_globals.h"
#include "mcengine/world_set.h"
#include "mcengine/fli.h"
extern "C" {
#include "mcdata/mcfile.h"
}

// ------------------------------------------------------------ C++ without its library
void *operator new(size_t n) { void *p = malloc(n ? n : 1); if (!p) ng_exit("Out of memory"); return p; }
void *operator new[](size_t n) { return operator new(n); }
void operator delete(void *p) noexcept { free(p); }
void operator delete[](void *p) noexcept { free(p); }
void operator delete(void *p, size_t) noexcept { free(p); }
void operator delete[](void *p, size_t) noexcept { free(p); }
extern "C" void __cxa_pure_virtual() { ng_exit("pure virtual"); }
extern "C" int __cxa_atexit(void (*)(void *), void *, void *) { return 0; }
void *__dso_handle;
extern "C" __attribute__((used)) void abort(void) { ng_exit("abort"); }
extern "C" __attribute__((used)) void __assert_func(const char *file, int line, const char *func, const char *what) {
	static char t[100];
	const char *f = strrchr(file, '/');
	snprintf(t, sizeof(t), "%s line %d: %s", f ? f + 1 : file, line, what);
	ng_exit(t);
}
namespace std {
void __throw_length_error(const char *s) { ng_exit(s); for (;;) ; }
void __throw_logic_error(const char *s) { ng_exit(s); for (;;) ; }
void __throw_out_of_range_fmt(const char *s, ...) { ng_exit(s); for (;;) ; }
void __throw_bad_alloc() { ng_exit("Out of memory"); for (;;) ; }
void __throw_bad_array_new_length() { ng_exit("Out of memory"); for (;;) ; }
void __throw_bad_function_call() { ng_exit("bad function call"); for (;;) ; }
}

extern "C" char __heap_start[], __heap_end[];
template class std::basic_string<char>;         // (its functions: the library's own aren't linked)
namespace std { namespace chrono { inline namespace _V2 {
steady_clock::time_point steady_clock::now() noexcept { return time_point(duration((int64_t)NG_US * 1000)); }
} } }

// the heap's room: free blocks and what was never taken
extern "C" uint32_t next_heap_free(void) {
	const struct mallinfo mi = mallinfo();
	return (uint32_t)mi.fordblks + (uint32_t)(__heap_end - (char *)sbrk(0));
}
// the static constructors (game.ld keeps them): called once the tables are read
extern "C" void (*__init_array_start[])(void), (*__init_array_end[])(void);

// ------------------------------------------------------------ the picture
static uint8_t _fb[NG_W * NG_H] __attribute__((aligned(4)));
static uint8_t _rgb[768];
static FrameBuffer frame() { return FrameBuffer{ _fb, NG_W, NG_H }; }
static char _dataPath[160] = "/nextdosvault/magiccarpet";
static char _savePath[160] = "/nextdosvault/magiccarpet/saves";

static void uploadPalette() {
	if (!palette_display_dirty()) return;
	mc_palette_to_rgb(g_display_palette6, _rgb);
	ng_palette(_rgb);
	palette_display_clear_dirty();
}

// ------------------------------------------------------------ the speed line
static bool _perfOn, _perfLog;
static char _perfLine[64];
static uint16_t glyph(char c) {
	static const uint16_t d[10] = { 0x7B6F, 0x2C97, 0x73E7, 0x73CF, 0x5BC9, 0x79CF, 0x79EF, 0x7249, 0x7BEF, 0x7BCF };
	if (c >= '0' && c <= '9') return d[c - '0'];
	switch (c) {
	case 'A': return 0x2BED; case 'D': return 0x6B6E; case 'E': return 0x79E7; case 'F': return 0x79E4;
	case 'G': return 0x796F; case 'I': return 0x7497; case 'K': return 0x5BAD; case 'M': return 0x5FED;
	case 'O': return 0x7B6F; case 'P': return 0x7BE4; case 'R': return 0x7BAD; case 'S': return 0x79CF;
	case 'T': return 0x7492; case 'W': return 0x5B7D; case 'N': return 0x6B6D; case 'U': return 0x5B6F;
	case 'H': return 0x5BED; case 'L': return 0x4927;
	}
	return 0;
}
static void perfDraw() {
	int hi = 0, lo = 0, best = -1, worst = 1 << 30;
	for (int i = 0; i < 256; ++i) {
		const int v = _rgb[i * 3] + 2 * _rgb[i * 3 + 1] + _rgb[i * 3 + 2];
		if (v > best) { best = v; hi = i; }
		if (v < worst) { worst = v; lo = i; }
	}
	const int n = strlen(_perfLine);
	for (int y = 0; y < 9; ++y) memset(_fb + y * 320, lo, n * 4 + 3 < 320 ? n * 4 + 3 : 320);
	for (int i = 0; i < n; ++i) {
		const uint16_t g = glyph(_perfLine[i]);
		for (int r = 0; r < 5; ++r)
			for (int c = 0; c < 3; ++c)
				if ((g >> (14 - r * 3 - c)) & 1) _fb[(2 + r) * 320 + 2 + i * 4 + c] = hi;
	}
}
// per frame, in ms: the game's ticks, the drawing, the sound's interrupts, the rest
static void perfFrame(uint32_t gameUs, uint32_t drawUs, uint32_t allUs, int ticks) {
	static uint32_t t0, frames, game, draw, all, tk;
	game += gameUs; draw += drawUs; all += allUs; tk += ticks;
	++frames;
	const uint32_t now = NG_MS;
	if (now - t0 < 1000) return;
	const uint32_t snd = g_snd_us;
	g_snd_us = 0;
	const uint32_t freeK = next_heap_free() >> 10;
	const uint32_t un = mc_misaligned_n;
	mc_misaligned_n = 0;
	snprintf(_perfLine, sizeof(_perfLine), "FPS %u GAME %u DRAW %u SND %u REST %u T %u MEM %uK U %u",
		(unsigned)(frames * 1000 / (now - t0)), (unsigned)(game / frames / 1000), (unsigned)(draw / frames / 1000),
		(unsigned)(snd / frames / 1000), (unsigned)((all > game + draw ? all - game - draw : 0) / frames / 1000),
		(unsigned)(tk * 1000 / (now - t0)), (unsigned)freeK, (unsigned)(un / frames));
	if (_perfLog) { ng_log(_perfLine); mc_misaligned_log(); }
	t0 = now;
	frames = game = draw = all = tk = 0;
}

// ------------------------------------------------------------ keys and the pointer
enum { kVirtW = 640, kVirtH = 400 };
static int _px = 320, _py = 200;            // the pointer (640 x 400), as the mouse and the menus' keys left it
static int _steerX, _steerY;                // in flight: the keys' push away from the middle, 1/256 of the way
static uint8_t _dir;                        // cursor keys held: 1 up 2 down 4 left 8 right
static uint8_t _btnKeys, _btnMouse;         // buttons held: 1 left 2 right
static uint8_t _btnGame;                    // as the game was told
static uint8_t _release[64], _releases;     // keys let go, told after the game has looked
static uint8_t _releaseBtn;
static bool _inLevel;

static int inputMode() { return _inLevel ? g_state->players[g_state->local_player & 7].input_mode : -1; }
static bool flying() { const int m = inputMode(); return m == 0 || m == 4; }

static void warpPointer(int x, int y) { _px = x; _py = y; _steerX = _steerY = 0; }

static void platformRequest(InputPlatformRequest what, int arg) {
	sound_handle_input_request(what, arg);      // (the 640 x 480 mode: not here)
}

static void keyDown(int sc) { input_key_event(sc, true); }
static void keyUp(int sc) { if (_releases < sizeof(_release)) _release[_releases++] = sc; else input_key_event(sc, false); }

static void buttons() {
	const uint8_t now = _btnKeys | _btnMouse;
	for (int b = 0; b < 2; b++) {
		const uint8_t m = 1 << b;
		if ((now & m) && !(_btnGame & m)) { input_mouse_button(b, true); _btnGame |= m; }
		if (!(now & m) && (_btnGame & m)) { _releaseBtn |= m; _btnGame &= ~m; }
	}
}
static void applyReleases() {
	for (int i = 0; i < _releases; i++) input_key_event(_release[i], false);
	_releases = 0;
	for (int b = 0; b < 2; b++) if (_releaseBtn & (1 << b)) input_mouse_button(b, false);
	_releaseBtn = 0;
}

static void readEvents() {
	ng_event e;
	while (ng_event_get(&e)) {
		if (e.type == NG_EV_MOUSE) {
			_px += e.dx * 2;
			_py -= e.dy * 2;
			_btnMouse = e.buttons & 3;
			continue;
		}
		if (e.type != NG_EV_KEY) continue;
		const int code = e.code & 0xFF, typing = inputMode() == 3;
		uint8_t dir = 0, btn = 0;
		int sc = code & 0x7F;
		switch (code) {
		case 0xC8: dir = 1; break;
		case 0xD0: dir = 2; break;
		case 0xCB: dir = 4; break;
		case 0xCD: dir = 8; break;
		case 0x1D: case 0x9D: btn = 1; break;
		case 0x38: case 0xB8: btn = 2; break;
		case 0x43:                                   // F9: the speed line
			if (!e.down) { _perfOn = !_perfOn; _perfLine[0] = 0; }
			continue;
		case 0x44:                                   // F10: the profiler
			if (!e.down) prof_toggle(_savePath);
			continue;
		}
		if (_inLevel && !typing) {
			switch (code) {
			case 0x2C: btn = 1; break;               // Z X
			case 0x2D: btn = 2; break;
			case 0x11: sc = MC_SC_UP; break;         // W S A D
			case 0x1F: if (!g_key_down[MC_SC_ALT]) sc = MC_SC_DOWN; break;
			case 0x1E: sc = MC_SC_LEFT; break;
			case 0x20: sc = MC_SC_RIGHT; break;
			}
		}
		if (dir) { _dir = e.down ? _dir | dir : _dir & ~dir; continue; }
		if (btn) { _btnKeys = e.down ? _btnKeys | btn : _btnKeys & ~btn; continue; }
		if (e.down) keyDown(sc); else keyUp(sc);
	}
}

// the pointer, moved by the keys for the time that passed
static void pointer(uint32_t us) {
	static uint32_t held;                        // us a direction has been held: the pointer speeds up
	const int dx = ((_dir & 8) ? 1 : 0) - ((_dir & 4) ? 1 : 0), dy = ((_dir & 2) ? 1 : 0) - ((_dir & 1) ? 1 : 0);
	if (us > 100000) us = 100000;
	int x, y;
	if (flying()) {
		// full push in 0.25 s, back in 0.15 s
		const int in = (int)(us * 256 / 250000) + 1, out = (int)(us * 256 / 150000) + 1;
		int *s[2] = { &_steerX, &_steerY };
		const int d[2] = { dx, dy };
		for (int i = 0; i < 2; i++) {
			if (d[i]) *s[i] += d[i] * in;
			else if (*s[i] > 0) *s[i] = *s[i] > out ? *s[i] - out : 0;
			else *s[i] = *s[i] < -out ? *s[i] + out : 0;
			if (*s[i] > 256) *s[i] = 256;
			if (*s[i] < -256) *s[i] = -256;
		}
		x = _px + _steerX * 319 / 256;
		y = _py + _steerY * 199 / 256;
		held = 0;
	} else {
		_steerX = _steerY = 0;
		if (dx || dy) {
			held += us;
			const int speed = held < 150000 ? 100 : held < 600000 ? 250 : 500;     // virtual pixels a second
			static int accX, accY;
			accX += dx * speed * (int)(us / 100);
			accY += dy * speed * (int)(us / 100);
			_px += accX / 10000; accX %= 10000;
			_py += accY / 10000; accY %= 10000;
		} else held = 0;
		x = _px; y = _py;
	}
	_px = _px < 0 ? 0 : _px > kVirtW - 1 ? kVirtW - 1 : _px;
	_py = _py < 0 ? 0 : _py > kVirtH - 1 ? kVirtH - 1 : _py;
	x = x < 0 ? 0 : x > kVirtW - 1 ? kVirtW - 1 : x;
	y = y < 0 ? 0 : y > kVirtH - 1 ? kVirtH - 1 : y;
	input_mouse_move(x, y);
	buttons();
}

// ------------------------------------------------------------ the game's clock
static void timerTicks() {
	// the PC's timer as the game set it: 119.06 a second
	static uint32_t last, frac;
	static bool on;
	const uint32_t now = NG_US;
	if (!on) { on = true; last = now; }
	uint32_t us = now - last;
	last = now;
	if (us > 1000000) us = 1000000;
	const uint64_t n = (uint64_t)us * 11906 + frac;
	g_timer_ticks += (uint32_t)(n / 100000000u);
	frac = (uint32_t)(n % 100000000u);
}

static bool startMovie(int movie) {
	sim_prepare_movie();
	if (movie == 0) engine_load_level(38);
	if (!demo_open(_dataPath, movie)) return false;
	input_snapshot();
	if (!engine_tick()) return false;
	palette_display_set(g_palette6);
	return true;
}

// ------------------------------------------------------------ the start
int main(int argc, char **argv) {
	const char *a;
	if ((a = ng_arg("data", 0))) {
		// .../carpet.exe: the game's folder is the one it is in
		snprintf(_dataPath, sizeof(_dataPath), "%s", a);
		char *s = strrchr(_dataPath, '/');
		if (s && s != _dataPath) *s = 0;
	}
	if ((a = ng_arg("saves", 0))) {
		snprintf(_savePath, sizeof(_savePath), "%s", a);
		char *k = strstr(_savePath, "/saves/");      // (the menu makes only the saves folder itself)
		if (k) k[6] = 0;
	} else snprintf(_savePath, sizeof(_savePath), "%s/saves", _dataPath);
	_perfOn = _perfLog = ng_arg("perf", 0) != 0;     // (for tests: the speed line in the log)

	mc_trap_start();
	char exe[200];
	snprintf(exe, sizeof(exe), "%s/carpet.exe", _dataPath);
	{ extern int g_next_span; g_next_span = ng_span_there() && (NG_SP(0) & 0x400) && !ng_arg("nospan", 0) ? (NG_SP(0) & 0x8000) && !ng_arg("nolight", 0) ? 2 : 1 : 0; }   // (nospan=1: for tests)
	const char *why = exe_tables_load(exe);
	if (why) ng_exit(why);
	for (void (**f)(void) = __init_array_start; f < __init_array_end; ++f) (*f)();

	if (!engine_init(_dataPath)) ng_exit("Magic Carpet's data files are not in the folder");
	g_video_mode_flags = 1;                          // 320 x 200
	ui_draw_set_video_mode(_dataPath);
	palette_fx_set_game_dir(_dataPath);
	world_set_init(_dataPath, nullptr);
	void (*gameInput)() = g_hook_player_local_input;
	palette_display_set(g_palette6);
	uploadPalette();

	snd_start(_dataPath);
	g_fli_subtitles_enabled = (g_cfg->language != 0 || !g_sound_available);
	g_hook_input_platform = platformRequest;
	g_hook_input_mouse_warp = warpPointer;
	g_hook_game_tick = engine_tick;
	g_hook_game_fade_out = [] { palette_fade_start(nullptr, 0x10); };
	g_hook_game_title_screen = [] { title_screen_show(_dataPath, frame()); };
	g_hook_game_mouse_cursor = mouse_cursor_set_pointer;
	g_hook_player_mouse_cursor = mouse_cursor_set_pointer;
	mouse_cursor_set_pointer(0);

	fe_set_save_dir(_savePath, _dataPath);
	demo_set_record_dir(_savePath);
	input_reset();
	input_mouse_center();
	input_text_load(_dataPath, g_cfg->language);

	enum { kFe, kLevel, kDemo } run = kFe;
	int level = 0;
	if ((a = ng_arg("level", 0))) {                  // (for tests: straight into a level)
		level = atoi(a);
		if (!fe_init(_dataPath, 2)) ng_exit("Magic Carpet's menu files are not in the folder");
		sound_load_bank(_dataPath, 0);
		music_load_bank(_dataPath, 0);
		g_cfg->level = (uint16_t)level;
		if (!game_level_begin(level)) ng_exit("Magic Carpet: the level could not be loaded");
		run = kLevel;
	} else {
		if (!fe_init(_dataPath, ng_arg("nointro", 0) ? 2 : 6)) ng_exit("Magic Carpet's menu files are not in the folder");
		game_before_frontend();
	}

	uint32_t nextTick = NG_US, nextFade = nextTick, nextFe = nextTick, last = nextTick;
	bool demoRunning = false;
	for (;;) {
		const uint32_t now = NG_US;
		_inLevel = run == kLevel;
		readEvents();
		pointer(now - last);
		last = now;
		timerTicks();
		snd_poll();

		// a fade holds the game up, as on the PC: a step each 1/70 s, the picture as it is
		if (palette_fade_active()) {
			if ((int32_t)(now - nextFade) >= 0) {
				nextFade = now + 1000000 / 70;
				palette_fade_step();
				applyReleases();
				uploadPalette();
				ng_show(_fb, 0);
			}
			nextTick = nextFe = now;
			continue;
		}

		uint32_t gameUs = 0, drawUs = 0;
		int ticks = 0;
		if (run == kFe) {
			if ((int32_t)(now - nextFe) < 0) continue;
			nextFe += 1000000 / 70;
			if ((int32_t)(now - nextFe) > 100000) nextFe = now;
			int lvl = 0;
			const FeResult r = fe_frame(frame(), g_timer_ticks, &lvl);
			applyReleases();
			drawUs = NG_US - now;
			if (r == FE_QUIT) break;
			if (r == FE_START_LEVEL) {
				level = game_after_frontend(lvl);
				if (!game_level_begin(level)) ng_exit("Magic Carpet: the level could not be loaded");
				run = kLevel;
				nextTick = NG_US;
			} else if (r == FE_START_DEMO) {
				g_hook_player_local_input = nullptr;
				if (startMovie(lvl)) { run = kDemo; demoRunning = true; nextTick = NG_US; }
				else { g_hook_player_local_input = gameInput; game_before_frontend(); }
			}
		} else {
			const uint32_t period = run == kLevel ? 1000000 / 25 : 1000000 / 20;
			if ((int32_t)(now - nextTick) < 0) continue;
			bool left = false;
			// (behind: two ticks to a picture, and no more catching up than that)
			while ((int32_t)(now - nextTick) >= 0 && ticks < 2) {
				nextTick += period;
				ticks++;
				if (run == kLevel) {
					const GameStatus s = game_level_tick();
					applyReleases();
					if (s != GAME_RUNNING) {
						game_level_end();
						if (s == GAME_QUIT) ng_exit(0);
						game_before_frontend();
						fe_enter(5);
						run = kFe;
						left = true;
						break;
					}
				} else {
					if (demoRunning) demoRunning = engine_tick();
					applyReleases();
					if (!demoRunning || input_changed()) {
						demo_close();
						g_hook_player_local_input = gameInput;
						game_before_frontend();
						run = kFe;
						left = true;
						break;
					}
				}
				if (palette_fade_active()) break;
			}
			if ((int32_t)(now - nextTick) >= 0) nextTick = NG_US;
			gameUs = NG_US - now;
			if (left || palette_fade_active()) continue;
			const uint32_t t = NG_US;
			render_frame_draw(frame(), g_state->local_player);
			{ void next_span_sync(); next_span_sync(); }      // (the last rows of the span engine: raster.cpp)
			if (run == kLevel) mouse_cursor_draw(frame());
			drawUs = NG_US - t;
		}
		uploadPalette();
		if (_perfOn) perfDraw();
		ng_show(_fb, 0);
		ng_check_code(16);
		if (_perfOn) perfFrame(gameUs, drawUs, NG_US - now, ticks);
	}
	ng_exit(0);
	return 0;
}
