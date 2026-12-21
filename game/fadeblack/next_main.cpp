// NEXTDOSVAULT: Fade to Black's start and main loop, its keys and its sound.
// This stands in for f2bgl's main.cpp (SDL): the game runs at its own 20 ticks
// a second, each tick a picture; the sound effects are mixed at 22050 Hz in
// the sample queue's interrupt, the music runs in the timer's (next_music.c).
//
// The keys are the PC's (the Next's keyboard and the pads come as them):
//   cursor keys    move                CAPS SHIFT (Shift)  walk
//   SYMBOL SHIFT   shoot (Ctrl)        GRAPH (Alt)         gun mode
//   SPACE          activate            ENTER               reload
//   CAPS LOCK      item group (Tab)    EDIT / BREAK        game menu (Esc)
//   I J U          inventory, jump, use the item           1 .. 5 items
//   F1 F2          fog, shading on and off (EXTEND + 1, 2)
//
// The game's folder: the menu's data= (its data/player.ini), saves= (the saves).
//
// Based on Gregory Montoir's f2bgl main.cpp (used with his permission).
// GPL-2.0 or later
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include "file.h"
#include "stub.h"
#include "mixer.h"
#include "next_f2b.h"
#include "geo_pi.h"

extern uint8_t g_frame[320 * 200];
extern bool g_paletteChanged;
extern const uint8_t *renderPalette();

// ------------------------------------------------------------ C++ without its library
void *operator new(size_t n) { void *p = malloc(n ? n : 1); if (!p) ng_exit("Out of memory"); return p; }
void *operator new[](size_t n) { return operator new(n); }
void operator delete(void *p) noexcept { free(p); }
void operator delete[](void *p) noexcept { free(p); }
void operator delete(void *p, size_t) noexcept { free(p); }
void operator delete[](void *p, size_t) noexcept { free(p); }
extern "C" void __cxa_pure_virtual() { ng_exit("pure virtual"); }
extern "C" __attribute__((used)) void abort(void) { ng_exit("abort"); }
extern "C" __attribute__((used)) void __assert_func(const char *file, int line, const char *func, const char *what) {
	static char t[100];
	const char *f = strrchr(file, '/');
	snprintf(t, sizeof(t), "%s line %d: %s", f ? f + 1 : file, line, what);
	ng_exit(t);
}

// ------------------------------------------------------------ sound effects
enum {
	kRate = 22050,
	kChunk = 128,           // samples a turn
	kQueue = 704,           // kept waiting: 32 ms
};
static Mixer *_mixer;
static volatile int _lockDepth;

// the mixer's lock: the interrupts off
static void lockAudio(int lock) {
	static uint32_t saved;
	if (lock) {
		const uint32_t s = irq_off();
		if (_lockDepth++ == 0) {
			saved = s;
		}
	} else if (_lockDepth > 0 && --_lockDepth == 0) {
		irq_back(saved);
	}
}

extern "C" void mixer_irq(void) {
	static int16_t buf[kChunk * 2];
	if (_mixer && _lockDepth == 0) {
		_mixer->mixBuf(buf, kChunk * 2);
		for (int i = 0; i < kChunk * 2; i += 2) {
			ng_pcm(buf[i], buf[i + 1]);
		}
	} else {
		for (int i = 0; i < kChunk; ++i) {
			ng_pcm(0, 0);
		}
	}
}

// ------------------------------------------------------------ the profiler (EXTEND + 4)
// Where the processor is, at each sound and music interrupt (a few hundred
// times a second), counted per 64 bytes of program; EXTEND + 4 again writes
// prof.bin to the saves folder (sim/hwprof.py reads it, with the program's elf).
#define PROF_SHIFT 6
#define PROF_SPAN  0x80000
#define PROF_BINS  (PROF_SPAN >> PROF_SHIFT)
static uint16_t _prof[PROF_BINS];
static volatile uint32_t _profOn, _profN, _profOther;
static uint32_t _profUs;

static inline void profSample() {
	const uint32_t pc = ng_irq_pc;
	if (pc < PROF_SPAN && _prof[pc >> PROF_SHIFT] != 0xFFFF) {
		++_prof[pc >> PROF_SHIFT];
	} else {
		++_profOther;
	}
	++_profN;
}

static __attribute__((noinline)) void irqWork(uint32_t cause) {
	if (_profOn) {
		profSample();
	}
	if (cause == 7) {
		NG_TIMER_ACK = 1;
		opl_tick();
	} else {
		mixer_irq();
	}
}

// The trap (game/lib/crt0.S) keeps the integer registers only: the game's own
// floating point registers, those a call may change, are kept here
#define FREGS(op) \
	op " ft0, 0(%0)\n" op " ft1, 4(%0)\n" op " ft2, 8(%0)\n" op " ft3, 12(%0)\n" \
	op " ft4, 16(%0)\n" op " ft5, 20(%0)\n" op " ft6, 24(%0)\n" op " ft7, 28(%0)\n" \
	op " ft8, 32(%0)\n" op " ft9, 36(%0)\n" op " ft10, 40(%0)\n" op " ft11, 44(%0)\n" \
	op " fa0, 48(%0)\n" op " fa1, 52(%0)\n" op " fa2, 56(%0)\n" op " fa3, 60(%0)\n" \
	op " fa4, 64(%0)\n" op " fa5, 68(%0)\n" op " fa6, 72(%0)\n" op " fa7, 76(%0)\n"
static void irq(uint32_t cause) {
	uint32_t f[21];
	__asm__ volatile(FREGS("fsw") "frcsr t0\n sw t0, 80(%0)\n" :: "r"(f) : "t0", "memory");
	irqWork(cause);
	__asm__ volatile(FREGS("flw") "lw t0, 80(%0)\n fscsr t0\n" :: "r"(f) : "t0", "memory");
}

extern "C" void port_irq_start(void) {
	if (ng_irq) {
		return;
	}
	ng_irq = irq;
	__asm__ volatile("csrw 0xBC0, %0" :: "r"(1));       // of the outside ones, the sound's
	ng_irq_on((1 << 7) | (1 << 11));
}

// ------------------------------------------------------------ keys
static int keyOf(int code) {
	switch (code) {
	case 0xC8: return kKeyCodeUp;
	case 0xD0: return kKeyCodeDown;
	case 0xCB: return kKeyCodeLeft;
	case 0xCD: return kKeyCodeRight;
	case 0x38: case 0xB8: return kKeyCodeAlt;
	case 0x1D: case 0x9D: return kKeyCodeCtrl;
	case 0x2A: case 0x36: return kKeyCodeShift;
	case 0x39: return kKeyCodeSpace;
	case 0x1C: case 0x9C: return kKeyCodeReturn;
	case 0x0F: return kKeyCodeTab;
	case 0x01: return kKeyCodeEscape;
	case 0x17: return kKeyCodeI;
	case 0x24: return kKeyCodeJ;
	case 0x16: return kKeyCodeU;
	case 0x02: return kKeyCode1;
	case 0x03: return kKeyCode2;
	case 0x04: return kKeyCode3;
	case 0x05: return kKeyCode4;
	case 0x06: return kKeyCode5;
	case 0xC9: return kKeyCodePageUp;
	case 0xD1: return kKeyCodePageDown;
	}
	return 0;
}

// ------------------------------------------------------------ the speed line (EXTEND + 3)
// Each second: frames a second, and per frame in ms: the game's own work, the
// drawing of polygons, waiting for the Pi's memory, the rest (copy to the
// screen, sound, music); and the triangles and pixels drawn.
extern uint32_t g_drawUs, g_drawTris, g_drawPixels, g_piUs;
static bool _paged;                  // a level's data is in the Pi's memory
static bool _perfOn, _perfLog;
static char _perfLine[64];

static const uint16_t kGlyphs[] = {    // 3 x 5, from the top row
	0x7B6F, 0x2C97, 0x73E7, 0x73CF, 0x5BC9, 0x79CF, 0x79EF, 0x7249, 0x7BEF, 0x7BCF,
};
static uint16_t glyph(char c) {
	if (c >= '0' && c <= '9') return kGlyphs[c - '0'];
	switch (c) {
	case 'A': return 0x2BED; case 'D': return 0x6B6E; case 'E': return 0x79E7; case 'F': return 0x79E4;
	case 'G': return 0x796F; case 'I': return 0x7497; case 'K': return 0x5BAD; case 'M': return 0x5FED;
	case 'O': return 0x7B6F; case 'P': return 0x7BE4; case 'R': return 0x7BAD; case 'S': return 0x79CF;
	case 'T': return 0x7492; case 'W': return 0x5B7D; case 'X': return 0x5AAD; case 'N': return 0x6B6D;
	case 'U': return 0x5B6F; case 'H': return 0x5BED; case 'L': return 0x4927; case '.': return 0x0002;
	}
	return 0;
}

static void perfDraw(const uint8_t *pal) {
	int hi = 0, lo = 0, best = -1, worst = 1 << 30;
	for (int i = 0; i < 256; ++i) {
		const int v = pal[i * 3] + 2 * pal[i * 3 + 1] + pal[i * 3 + 2];
		if (v > best) { best = v; hi = i; }
		if (v < worst) { worst = v; lo = i; }
	}
	const int n = strlen(_perfLine);
	for (int y = 0; y < 9; ++y) {
		memset(g_frame + y * 320, lo, n * 4 + 3 < 320 ? n * 4 + 3 : 320);
	}
	for (int i = 0; i < n; ++i) {
		const uint16_t g = glyph(_perfLine[i]);
		for (int r = 0; r < 5; ++r)
			for (int c = 0; c < 3; ++c)
				if ((g >> (14 - r * 3 - c)) & 1)
					g_frame[(2 + r) * 320 + 2 + i * 4 + c] = hi;
	}
}

static void perfFrame(uint32_t tickUs, uint32_t frameUs) {
	static uint32_t t0, frames, tick, draw, all, pi0, tris, px;
	tick += tickUs;
	all += frameUs;
	draw += g_drawUs;
	tris += g_drawTris;
	px += g_drawPixels;
	g_drawUs = g_drawTris = g_drawPixels = 0;
	++frames;
	const uint32_t now = NG_MS;
	if (now - t0 >= 1000) {
		const uint32_t pi1 = _paged ? NG_PG(6) : 0;
		const uint32_t piUs = (pi1 - pi0) / 96 + g_piUs;         // (clocks at 96 MHz; and the Pi's 3D maths)
		g_piUs = 0;
		const uint32_t f = frames ? frames : 1;
		const uint32_t game = tick > draw ? tick - draw : 0;
		snprintf(_perfLine, sizeof(_perfLine), "FPS %u GAME %u DRAW %u PI %u REST %u TRI %u PIX %uK",
			(unsigned)(frames * 1000 / (now - t0)), (unsigned)(game / f / 1000), (unsigned)(draw / f / 1000),
			(unsigned)(piUs / f / 1000), (unsigned)((all > tick ? all - tick : 0) / f / 1000),
			(unsigned)(tris / f), (unsigned)(px / f / 1000));
		if (_perfLog) {
			ng_log(_perfLine);          // (for tests: perf=1)
		}
		t0 = now;
		frames = tick = draw = all = tris = px = 0;
		pi0 = pi1;
	}
}

static char _savePath[160] = "/nextdosvault/fadeblack/saves";

static void profToggle() {
	if (!_profOn) {
		memset(_prof, 0, sizeof(_prof));
		_profN = _profOther = 0;
		_profUs = NG_US;
		_profOn = 1;
		ng_log("Profile: on (EXTEND + 4 again to stop)");
		return;
	}
	_profOn = 0;
	uint32_t hdr[8], sum = 0;
	for (uint32_t *w = (uint32_t *)0x800; w < (uint32_t *)0x60000; ++w) {
		sum = sum * 31 + *w;          // which build
	}
	hdr[0] = 0x4650514E; hdr[1] = 2; hdr[2] = PROF_SHIFT; hdr[3] = PROF_BINS;
	hdr[4] = _profN; hdr[5] = _profOther; hdr[6] = sum; hdr[7] = NG_US - _profUs;
	char path[200];
	snprintf(path, sizeof(path), "%s/prof.bin", _savePath);
	const int h = ng_open(path, NG_WR);
	char msg[80];
	if (h >= 0) {
		ng_write(h, 0, hdr, sizeof(hdr));
		ng_write(h, sizeof(hdr), _prof, sizeof(_prof));
		ng_close(h);
		snprintf(msg, sizeof(msg), "Profile: %u samples in saves/prof.bin", (unsigned)_profN);
	} else {
		snprintf(msg, sizeof(msg), "Profile: could not write %s", path);
	}
	ng_log(msg);
	snprintf(_perfLine, sizeof(_perfLine), "PROF %u SAVED", (unsigned)_profN);
}

static void readEvents(GameStub *stub) {
	ng_event e;
	while (ng_event_get(&e)) {
		if (e.type != NG_EV_KEY) {
			continue;
		}
		const int code = e.code & 0xFF;
		if (code == 0x3E) {                          // F4 (EXTEND + 4): the profiler
			if (!e.down) {
				profToggle();
			}
			continue;
		}
		if (code == 0x3F) {                          // F5 (EXTEND + 5): the back faces drawn or not
			if (!e.down) {
				extern bool g_backCull;
				g_backCull = !g_backCull;
			}
			continue;
		}
		if (code == 0x3D) {                          // F3 (EXTEND + 3): the speed line
			if (!e.down) {
				_perfOn = !_perfOn;
				_perfLine[0] = 0;
			}
			continue;
		}
		if (code == 0x3B || code == 0x3C) {        // F1 F2: as the SDL version, when let go
			if (!e.down) {
				stub->queueKeyInput(code == 0x3B ? kKeyCodeToggleFog : kKeyCodeToggleGouraudShading, 1);
			}
			continue;
		}
		const int k = keyOf(code);
		if (k) {
			stub->queueKeyInput(k, e.down);
		}
	}
}

// ------------------------------------------------------------ a level's data
// A level is 2.5-3.5 MB of models, pictures and sounds: more than the SRAM has
// room for next to the program.  With the Pi there its memory holds them,
// behind a 1 MB pool in the SRAM (the pages in use); without, the heap tries.
#define POOL_SETS 64                     // x 16 KB: 1 MB
bool g_skipCutscenes;
static uint8_t *_levelNext;
#define SHOT_BYTES (320 * 200 * 4)

static void pagerStart() {
	if (ng_arg("nopager", 0)) {
		return;
	}
	void *pool = memalign(POOL_SETS * 16384, POOL_SETS * 16384);
	if (pool && ng_pager_on(pool, POOL_SETS)) {
		_paged = true;
		_levelNext = (uint8_t *)NG_PAGED;
		ng_log("Fade to Black: level data in the Pi's memory");
	} else {
		free(pool);
	}
}

void f2b_render_level();
void f2b_render_sync();

extern "C" void f2b_level_reset(void) {
	f2b_render_level();
	_levelNext = (uint8_t *)NG_PAGED;
}

extern "C" void *f2b_level_alloc(uint32_t n) {
	if (!_paged) {
		void *p = malloc(n);
		if (!p) {
			ng_exit("Out of memory: this level needs the Pi memory pager (a Pi Zero on the Next)");
		}
		return p;
	}
	uint8_t *p = _levelNext;
	_levelNext += (n + 15) & ~15u;
	if (_levelNext > (uint8_t *)NG_PAGED + GEO_CMD - SHOT_BYTES) {   // (above: the save's picture, then the Pi's 3D maths, geo_pi.h)
		ng_exit("Out of the Pi's memory");
	}
	return p;
}

// (0.66) the picture of the game kept for a save, 320 x 200 RGBA: in the Pi's
// memory, below the 3D maths' buffers (a malloc of 256 KB could fail late in a
// game: the save's picture came out empty)
extern "C" void *f2b_shot_buffer(void) {
	return _paged ? (void *)((uint8_t *)NG_PAGED + GEO_CMD - SHOT_BYTES) : 0;
}

extern "C" void f2b_level_free(void *p) {
	if ((uint32_t)p < (uint32_t)NG_PAGED) {
		free(p);
	}
}

// ------------------------------------------------------------ the start
static char _dataPath[160] = "/nextdosvault/fadeblack";
static const int kTickDuration = 50;

int main(int argc, char **argv) {
	const char *a;
	if ((a = ng_arg("data", 0))) {
		// .../data/player.ini: the game's folder is the one above data
		snprintf(_dataPath, sizeof(_dataPath), "%s", a);
		for (int k = 0; k < 2; ++k) {
			char *s = strrchr(_dataPath, '/');
			if (s && s != _dataPath) {
				*s = 0;
			}
		}
	}
	if ((a = ng_arg("saves", 0))) {
		snprintf(_savePath, sizeof(_savePath), "%s", a);
		// The menu names saves/<the data file's name>, here saves/data/player,
		// but it makes only one folder level of that: keep to saves itself
		char *k = strstr(_savePath, "/saves/");
		if (k) {
			k[6] = 0;
		}
	}
	// the pager's pool and the music's memory first, while there is room
	g_skipCutscenes = ng_arg("nocin", 0) != 0;   // (for tests)
	_perfOn = _perfLog = ng_arg("perf", 0) != 0; // (for tests: the speed line in the log)
	pagerStart();
	f2b_music_start();

	static char dataArg[180], saveArg[180];
	snprintf(dataArg, sizeof(dataArg), "--datapath=%s", _dataPath);
	snprintf(saveArg, sizeof(saveArg), "--savepath=%s", _savePath);
	static char *args[24] = { (char *)"f2b", dataArg, saveArg, (char *)"--soundfont=gm" };
	int n = 4;
	for (int i = 0; (a = ng_arg("arg", i)) && n < 23; ++i) {     // (for tests)
		args[n++] = (char *)a;
	}
	GameStub *stub = GameStub_create();
	if (!stub || stub->setArgs(n, args) != 0) {
		ng_exit("Fade to Black: bad arguments");
	}
	if (stub->init() != 0) {
		ng_exit("Fade to Black's data files are not in the folder");
	}
	float ar[4] = { 0, 0, 1, 1 };
	stub->initGL(320, 200, ar);

	StubMixProc mix = stub->getMixProc(kRate, 0, lockAudio);
	_mixer = (Mixer *)mix.data;
	ng_pcm_rate(kRate);
	port_irq_start();
	NG_PCM_LOW = kQueue;

	uint32_t next = NG_MS;
	for (;;) {
		const uint32_t now = NG_MS;
		if ((int32_t)(next - now) > 0) {
			f2b_xmi_poll();
			Mixer::reap();
			continue;
		}
		next += kTickDuration;
		if ((int32_t)(now - next) > 4 * kTickDuration) {
			next = now + kTickDuration;          // (far behind: no hurrying to catch up)
		}
		const uint32_t us0 = NG_US;
		readEvents(stub);
		stub->doTick(now);
		stub->drawGL();
		f2b_render_sync();
		const uint32_t us1 = NG_US;
		f2b_xmi_poll();
		Mixer::reap();
		if (g_paletteChanged) {
			g_paletteChanged = false;
			ng_palette(renderPalette());
		}
		if (_perfOn) {
			perfDraw(renderPalette());
		}
		ng_show(g_frame, 0);
		ng_check_code(16);                   // (0.57) the code watched for changes: 4 KB a frame
		if (_perfOn) {
			perfFrame(us1 - us0, NG_US - us0);
		}
	}
	return 0;
}
