// NEXTDOSVAULT: Tomb Raider, OpenLara's game (game/tombraider/openlara) on the
// game CPU: its start and main loop, keys, sound, time and files.  This stands
// in for OpenLara's platform/*/main.cpp; the picture is OpenLara's software
// renderer (openlara/gapi/sw.h), drawing colour numbers into 320 x 200.
//
// The keys are the PC's (the Next's keyboard and the pads come as them):
//   cursor keys    move                CAPS SHIFT (Shift)   walk
//   SYMBOL SHIFT   action (Ctrl)       GRAPH (Alt) or J     jump
//   SPACE          draw weapons        EDIT / BREAK (Esc)   inventory
//   ENTER          pause, select       C   look       A   roll
//   5              quick save          9   quick load
//
// The game's folder (the menu's data=, its data/gym.phd) holds DATA (the
// levels), and if they are there FMV and the music (audio, track_NN.ogg).
//
// GPL-2.0 or later (OpenLara: BSD-2-Clause, Timur Gagiev)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include "next_tr.h"
#include "game.h"

// ------------------------------------------------------------ C++ without its library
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

// the static constructors (game.ld keeps them)
extern "C" void (*__init_array_start[])(void), (*__init_array_end[])(void);
static void constructors() {
	for (void (**f)(void) = __init_array_start; f < __init_array_end; ++f) {
		(*f)();
	}
}

// ------------------------------------------------------------ what OpenLara asks of the machine
int osGetTimeMS() { return (int)NG_MS; }
bool osJoyReady(int index) { return false; }
void osJoyVibrate(int index, float L, float R) {}

// one CPU, no threads: a lock is the interrupts off (the mixer runs in them)
static int _lockDepth;
static uint32_t _lockSaved;
void *osMutexInit() { return (void *)1; }
void osMutexFree(void *obj) {}
void osMutexLock(void *obj) {
	const uint32_t s = irq_off();
	if (_lockDepth++ == 0) {
		_lockSaved = s;
	}
}
void osMutexUnlock(void *obj) {
	if (_lockDepth > 0 && --_lockDepth == 0) {
		irq_back(_lockSaved);
	}
}
void *osRWLockInit() { return (void *)1; }
void osRWLockFree(void *obj) {}
void osRWLockRead(void *obj) { osMutexLock(obj); }
void osRWUnlockRead(void *obj) { osMutexUnlock(obj); }
void osRWLockWrite(void *obj) { osMutexLock(obj); }
void osRWUnlockWrite(void *obj) { osMutexUnlock(obj); }

// the palette, as sw.h makes it (the level's, the water's, the grey one)
static uint8_t _palette[768];
static bool _paletteChanged;
void nextPalette(const uint8 *rgb) {
	memcpy(_palette, rgb, 768);
	_paletteChanged = true;
}

// ------------------------------------------------------------ the picture
static uint8_t _frame[320 * 200] __attribute__((aligned(32)));

// ------------------------------------------------------------ sound
// OpenLara mixes at 44100 Hz, here in the main loop (the music comes from
// files: no file reading in an interrupt), into a ring that the sample
// queue's interrupt empties.
enum {
	kRate = 44100,
	kRing = 8192,           // frames: 186 ms
	kChunk = 256,           // frames an interrupt
	kQueue = 640,           // kept waiting in the Next's queue: 15 ms
};
static Sound::Frame _ring[kRing];
static volatile uint32_t _ringIn, _ringOut;
static bool _soundOn;

static void mixerIrq() {
	uint32_t out = _ringOut;
	for (int i = 0; i < kChunk; ++i) {
		if (out != _ringIn) {
			const Sound::Frame &f = _ring[out % kRing];
			ng_pcm(f.L, f.R);
			++out;
		} else {
			ng_pcm(0, 0);
		}
	}
	_ringOut = out;
}

static void soundPump() {
	if (!_soundOn) {
		return;
	}
	for (;;) {
		const uint32_t in = _ringIn;
		uint32_t n = kRing - (in - _ringOut);
		if (n < kChunk) {
			break;
		}
		const uint32_t at = in % kRing;
		if (n > kRing - at) {
			n = kRing - at;
		}
		if (n > 1024) {
			n = 1024;
		}
		Sound::fill(_ring + at, n);
		_ringIn = in + n;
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
static __attribute__((noinline)) void irqWork(uint32_t cause) {
	if (cause == 7) {
		NG_TIMER_ACK = 1;
	} else {
		mixerIrq();
	}
}
static void irq(uint32_t cause) {
	uint32_t f[21];
	__asm__ volatile(FREGS("fsw") "frcsr t0\n sw t0, 80(%0)\n" :: "r"(f) : "t0", "memory");
	irqWork(cause);
	__asm__ volatile(FREGS("flw") "lw t0, 80(%0)\n fscsr t0\n" :: "r"(f) : "t0", "memory");
}

static void soundStart() {
	ng_pcm_rate(kRate);
	ng_irq = irq;
	__asm__ volatile("csrw 0xBC0, %0" :: "r"(1));       // of the outside ones, the sound's
	ng_irq_on(1 << 11);
	NG_PCM_LOW = kQueue;
	_soundOn = true;
}

// ------------------------------------------------------------ keys
static InputKey keyOf(int code) {
	switch (code) {
	case 0xC8: return ikUp;
	case 0xD0: return ikDown;
	case 0xCB: return ikLeft;
	case 0xCD: return ikRight;
	case 0x38: case 0xB8: case 0x24: return ikAlt;      // (J: a pad's Jump, Alt being the menu's Strafe)
	case 0x1D: case 0x9D: return ikCtrl;
	case 0x2A: case 0x36: return ikShift;
	case 0x39: return ikSpace;
	case 0x1C: case 0x9C: return ikEnter;
	case 0x0F: return ikTab;
	case 0x01: return ikEscape;
	case 0x0E: return ikBack;
	case 0xC7: return ikHome;
	case 0xCF: return ikEnd;
	case 0xD3: return ikDel;
	case 0xD2: return ikIns;
	case 0xC9: return ikPrev;
	case 0xD1: return ikNext;
	case 0x0B: return ik0;
	case 0x3B: return ikF1;
	case 0x3C: return ikF2;
	case 0x3D: return ikF3;
	case 0x3E: return ikF4;
	case 0x0C: return ikMinus;
	case 0x0D: return ikPlus;
	}
	if (code >= 0x02 && code <= 0x0A) {
		return InputKey(ik1 + code - 0x02);
	}
	static const uint8_t letters[26] = {   // A .. Z: their scan codes
		0x1E, 0x30, 0x2E, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17, 0x24, 0x25, 0x26, 0x32,
		0x31, 0x18, 0x19, 0x10, 0x13, 0x1F, 0x14, 0x16, 0x2F, 0x11, 0x2D, 0x15, 0x2C };
	for (int i = 0; i < 26; ++i) {
		if (letters[i] == code) {
			return InputKey(ikA + i);
		}
	}
	return ikNone;
}

static void readEvents() {
	ng_event e;
	while (ng_event_get(&e)) {
		if (e.type != NG_EV_KEY) {
			continue;
		}
		const InputKey k = keyOf(e.code & 0xFF);
		if (k != ikNone) {
			Input::setDown(k, e.down != 0);
		}
	}
}

// ------------------------------------------------------------ the Pi's memory
#define POOL_SETS 64                     // x 16 KB: 1 MB of the SRAM for its pages in use
static bool _paged;

static void pagerStart() {
	if (ng_arg("nopager", 0)) {
		return;
	}
	void *pool = memalign(POOL_SETS * 16384, POOL_SETS * 16384);
	if (pool && ng_pager_on(pool, POOL_SETS)) {
		_paged = true;
		tr_paged_reset(NG_PAGED, NG_PAGED_MB << 20);
		ng_log("Tomb Raider: data in the Pi's memory");
	} else {
		free(pool);
	}
}

// ------------------------------------------------------------ the start
int main(int argc, char **argv) {
	constructors();
	pagerStart();

	// the game's folder: the one above data/gym.phd
	cacheDir[0] = saveDir[0] = contentDir[0] = 0;
	strcpy(contentDir, "/nextdosvault/tombraider/");
	const char *a;
	if ((a = ng_arg("data", 0))) {
		snprintf(contentDir, sizeof(contentDir), "%s", a);
		for (int k = 0; k < 2; ++k) {
			char *s = strrchr(contentDir, '/');
			if (s && s != contentDir) {
				*s = 0;
			}
		}
		strcat(contentDir, "/");
	}
	if ((a = ng_arg("saves", 0))) {
		snprintf(saveDir, sizeof(saveDir), "%s/", a);
	} else {
		snprintf(saveDir, sizeof(saveDir), "%ssaves/", contentDir);
	}
	strcpy(cacheDir, saveDir);

	Core::width  = 320;
	Core::height = 200;
	Core::defLang = 0;

	if (TR::getGameVersion() == TR::VER_UNKNOWN) {
		ng_exit("Tomb Raider's files are not in its folder (DATA\\GYM.PHD)");
	}
	Game::init((const char *)NULL);
	GAPI::swColor = _frame;
	GAPI::resize();
	soundStart();

	while (!Core::isQuit) {
		readEvents();
		if (Game::update()) {
			Game::render();
			if (_paletteChanged) {
				_paletteChanged = false;
				ng_palette(_palette);
			}
			ng_show(_frame, 0);
		}
		soundPump();
	}
	Game::deinit();
	ng_exit(0);
}
