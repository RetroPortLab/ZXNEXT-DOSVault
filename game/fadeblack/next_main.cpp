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

static __attribute__((noinline)) void irqWork(uint32_t cause) {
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

static void readEvents(GameStub *stub) {
	ng_event e;
	while (ng_event_get(&e)) {
		if (e.type != NG_EV_KEY) {
			continue;
		}
		const int code = e.code & 0xFF;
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
static bool _paged;
bool g_skipCutscenes;
static uint8_t *_levelNext;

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

extern "C" void f2b_level_reset(void) {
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
	if (_levelNext > (uint8_t *)NG_PAGED + (NG_PAGED_MB << 20)) {
		ng_exit("Out of the Pi's memory");
	}
	return p;
}

extern "C" void f2b_level_free(void *p) {
	if ((uint32_t)p < (uint32_t)NG_PAGED) {
		free(p);
	}
}

// ------------------------------------------------------------ the start
static char _dataPath[160] = "/nextdosvault/fadeblack";
static char _savePath[160] = "/nextdosvault/fadeblack/saves";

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
	}
	// the pager's pool and the music's memory first, while there is room
	g_skipCutscenes = ng_arg("nocin", 0) != 0;   // (for tests)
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
		readEvents(stub);
		stub->doTick(now);
		stub->drawGL();
		f2b_xmi_poll();
		Mixer::reap();
		if (g_paletteChanged) {
			g_paletteChanged = false;
			ng_palette(renderPalette());
		}
		ng_show(g_frame, 0);
	}
	return 0;
}
