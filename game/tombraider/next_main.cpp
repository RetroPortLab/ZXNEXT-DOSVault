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
// ------------------------------------------------------------ the profiler (EXTEND + 4)
// Where the processor is, at each sound interrupt (about 170 a second), counted
// per 64 bytes of program; EXTEND + 4 again writes prof.bin to the saves folder
// (sim/hwprof.py reads it, with the program's elf).
#define PROF_SHIFT 6
#define PROF_SPAN  0x100000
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

// ------------------------------------------------------------ the speed line (EXTEND + 3)
// Each second: frames a second, and per frame in ms: the game's own work, the
// drawing, waiting for the Pi's memory, the rest (copy to the screen, sound);
// and the triangles and thousands of pixels drawn.
static bool _paged;                  // the game's data is in the Pi's memory
static bool _perfOn;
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

static void perfDraw() {
	int hi = 0, lo = 0, best = -1, worst = 1 << 30;
	for (int i = 0; i < 256; ++i) {
		const int v = _palette[i * 3] + 2 * _palette[i * 3 + 1] + _palette[i * 3 + 2];
		if (v > best) { best = v; hi = i; }
		if (v < worst) { worst = v; lo = i; }
	}
	const int n = strlen(_perfLine);
	for (int y = 0; y < 9; ++y) {
		memset(_frame + y * 320, lo, n * 4 + 3 < 320 ? n * 4 + 3 : 320);
	}
	for (int i = 0; i < n; ++i) {
		const uint16_t g = glyph(_perfLine[i]);
		for (int r = 0; r < 5; ++r)
			for (int c = 0; c < 3; ++c)
				if ((g >> (14 - r * 3 - c)) & 1)
					_frame[(2 + r) * 320 + 2 + i * 4 + c] = hi;
	}
}

static void perfFrame(uint32_t gameUs, uint32_t drawUs, uint32_t frameUs, uint32_t tris) {
	static uint32_t t0, frames, game, draw, all, pi0, tri, px;
	game += gameUs;
	draw += drawUs;
	all += frameUs;
	tri += tris;
	px += GAPI::swPixels;
	GAPI::swPixels = 0;
	++frames;
	const uint32_t now = NG_MS;
	if (now - t0 >= 1000) {
		const uint32_t pi1 = _paged ? NG_PG(6) : 0;
		const uint32_t piUs = (pi1 - pi0) / 96;                  // (clocks at 96 MHz)
		const uint32_t f = frames ? frames : 1;
		const uint32_t rest = all > game + draw ? all - game - draw : 0;
		snprintf(_perfLine, sizeof(_perfLine), "FPS %u GAME %u DRAW %u PI %u REST %u TRI %u PIX %uK",
			(unsigned)(frames * 1000 / (now - t0)), (unsigned)(game / f / 1000), (unsigned)(draw / f / 1000),
			(unsigned)(piUs / f / 1000), (unsigned)(rest / f / 1000), (unsigned)(tri / f), (unsigned)(px / f / 1000));
		t0 = now;
		frames = game = draw = all = tri = px = 0;
		pi0 = pi1;
	}
}

static void profToggle() {
	if (!_profOn) {
		memset(_prof, 0, sizeof(_prof));
		_profN = _profOther = 0;
		_profUs = NG_US;
		_profOn = 1;
		ng_log("Profile: on (EXTEND + 4 again to stop)");
		snprintf(_perfLine, sizeof(_perfLine), "PROF ON");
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
	snprintf(path, sizeof(path), "%sprof.bin", saveDir);
	const int h = ng_open(path, NG_WR);
	char msg[240];
	if (h >= 0) {
		ng_write(h, 0, hdr, sizeof(hdr));
		ng_write(h, sizeof(hdr), _prof, sizeof(_prof));
		ng_close(h);
		snprintf(msg, sizeof(msg), "Profile: %u samples in saves/prof.bin", (unsigned)_profN);
	} else {
		snprintf(msg, sizeof(msg), "Profile: could not write %s", path);
	}
	ng_log(msg);
	snprintf(_perfLine, sizeof(_perfLine), h >= 0 ? "PROF %u SAVED" : "PROF NOT SAVED", (unsigned)_profN);
}

static void readEvents() {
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
		if (code == 0x3F && !e.down) {               // (0.62) F5 (EXTEND + 5): streamed page outs to the Pi off / on
			const uint32_t on = NG_PG(2) >> 16 & 31;
			NG_PG(2) = on ? 0 : 12;
			ng_log(on ? "Pi pages: one word at a time (EXTEND + 5 again: streamed)" : "Pi pages: streamed (EXTEND + 5 again: a word at a time)");
			continue;
		}
		if (code == 0x40 && !e.down) {               // (0.62) F6 (EXTEND + 6): flat triangles off / on
			static float flatW = 0.0f;
			const float t = GAPI::piFlatW; GAPI::piFlatW = flatW; flatW = t;
			GAPI::piCtxOk = false;
			ng_log(GAPI::piFlatW > 0.0f ? "TR: flat triangles on" : "TR: flat triangles off");
			continue;
		}
		if (code == 0x3D) {                          // F3 (EXTEND + 3): the speed line
			if (!e.down) {
				_perfOn = !_perfOn;
				_perfLine[0] = 0;
			}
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

static void pagerStart() {
	if (ng_arg("nopager", 0)) {
		return;
	}
	void *pool = memalign(POOL_SETS * 16384, POOL_SETS * 16384);
	if (pool && ng_pager_on(pool, POOL_SETS)) {
		_paged = true;
		tr_paged_reset(NG_PAGED, 60u << 20);    // (0.59: from 60 MB the Pi's 3D maths, tr_pi.h)
		// (a level's texture pages, 64 KB each: as many as the SRAM above the
		// pager's pool holds, 13 (most of TR1's levels); a level with more has
		// them in the Pi's memory, drawn by the CPU)
		for (int n = 13; n >= 8 && !tr_sram_used(); n--) tr_tiles_reserve(n * 65536);
		ng_log(tr_sram_used() ? "Tomb Raider: texture pages kept in the SRAM" : "Tomb Raider: no SRAM block for the texture pages");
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
	// saves: the game's own saves folder (the firmware's "saves=" was saves/data/gym before 0.44, a
	// folder it couldn't make)
	snprintf(saveDir, sizeof(saveDir), "%ssaves/", contentDir);
	strcpy(cacheDir, saveDir);

	Core::width  = 320;
	Core::height = 200;
	Core::defLang = 0;

	if (TR::getGameVersion() == TR::VER_UNKNOWN) {
		ng_exit("Tomb Raider's files are not in its folder (DATA\\GYM.PHD)");
	}
	Game::init(ng_arg("level", 0));        // (level=DATA/LEVEL1.PHD: straight into one, for tests)
	GAPI::swColor = _frame;
	GAPI::resize();
	soundStart();

	while (!Core::isQuit) {
		const uint32_t us0 = NG_US;
		readEvents();
		if (Game::update()) {
			const uint32_t us1 = NG_US;
			Game::render();
			GAPI::spSyncAll();               // (the drawing unit's last runs, and the Pi's)
			const uint32_t us2 = NG_US;
			const uint32_t tris = Core::stats.tris;
			if (_paletteChanged) {
				_paletteChanged = false;
				ng_palette(_palette);
			}
			if (_perfOn) {
				perfDraw();
			}
			ng_show(_frame, 0);
			soundPump();
			if (_perfOn) {
				perfFrame(us1 - us0, us2 - us1, NG_US - us0, tris);
			}
		} else {
			soundPump();
		}
		static uint32_t lastLog;
		if (NG_MS - lastLog > 5000) {
			lastLog = NG_MS;
			char t[80];
			snprintf(t, sizeof(t), "TR memory: SRAM %u KB, Pi %u KB (most %u KB)", (unsigned)(tr_sram_used() >> 10), (unsigned)(tr_paged_used() >> 10), (unsigned)(tr_paged_most() >> 10));
			LOG("%s\n", t);
			LOG("TR unit: %u tris, CPU %u (light) %u (values) %u (kind)\n", (unsigned)GAPI::spHit, (unsigned)GAPI::spMiss, (unsigned)GAPI::spMissFit, (unsigned)GAPI::spNoUnit);
			GAPI::spHit = GAPI::spMiss = GAPI::spMissFit = GAPI::spNoUnit = 0;
			if (GAPI::piState == 1) {
				LOG("TR Pi: %u draw calls (%u here), unit %u tris, CPU %u\n", (unsigned)GAPI::piDips, (unsigned)GAPI::piLocalDips, (unsigned)GAPI::piTris, (unsigned)GAPI::piFalls);
			}
			GAPI::piDips = GAPI::piLocalDips = GAPI::piTris = GAPI::piFalls = 0;
			if (NG_PG(0) & 1) {
				// (0.62) the pager: pages in, out, sent again; [21] streamed outs, [20:16] the hold
				const uint32_t r2 = NG_PG(2);
				LOG("TR pager: %u in, %u out, %u again, stream %u hold %u\n", (unsigned)NG_PG(3), (unsigned)NG_PG(4), (unsigned)NG_PG(5), (unsigned)(r2 >> 21 & 1), (unsigned)(r2 >> 16 & 31));
			}
		}
	}
	Game::deinit();
	ng_exit(0);
}
