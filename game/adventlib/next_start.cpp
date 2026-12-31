// NEXTDOSVAULT: the start of a program around one of ScummVM's other engines
// (0.96: Beneath a Steel Sky ...): what next_main.cpp is to the SCUMM engine,
// without what only that engine needs.  The program's own file (next_game.cpp
// in its folder) names the engine and its keys.
// GPL-3.0 or later
#include "next_scumm.h"
#include "next_start.h"
#include "common/config-manager.h"
#include "common/archive.h"
#include "common/language.h"
#include "common/textconsole.h"
#include "engines/engine.h"
#include <malloc.h>

// ------------------------------------------------------------ C++ without its library
extern "C" void __cxa_pure_virtual() { ng_exit("pure virtual"); }
extern "C" int __cxa_atexit(void (*)(void *), void *, void *) { return 0; }
void *__dso_handle;
extern "C" __attribute__((used)) void abort(void) { ng_exit("abort"); }
extern "C" __attribute__((used)) void __assert_func(const char *file, int line, const char *func, const char *what) {
	static char t[140];
	const char *f = strrchr(file, '/');
	snprintf(t, sizeof(t), "%s line %d: %s", f ? f + 1 : file, line, what);
	ng_exit(t);
}
static void *allocate(size_t n) {
	void *p = malloc(n ? n : 1);
	if (!p) {
		nextLog("no memory for %u bytes", (unsigned)n);
		ng_exit("The game needs more memory than there is");
	}
	return p;
}
void *operator new(size_t n) { return allocate(n); }
void *operator new[](size_t n) { return allocate(n); }
void *operator new(size_t n, const std::nothrow_t &) noexcept { return malloc(n ? n : 1); }
void *operator new[](size_t n, const std::nothrow_t &) noexcept { return malloc(n ? n : 1); }
void operator delete(void *p) noexcept { free(p); }
void operator delete[](void *p) noexcept { free(p); }
void operator delete(void *p, size_t) noexcept { free(p); }
void operator delete[](void *p, size_t) noexcept { free(p); }

// (next_missing.S: a function that this program was made without)
extern "C" __attribute__((used, noreturn)) void next_missing_called(uint32_t from) {
	static char t[80];
	snprintf(t, sizeof(t), "This version of the game is not supported (%06lx)", (unsigned long)from);
	ng_exit(t);
}

// the static constructors (game.ld keeps them)
extern "C" void (*__init_array_start[])(void), (*__init_array_end[])(void);
extern "C" char __heap_end[];
extern "C" void *_sbrk(ptrdiff_t n);

bool nextThere(const Common::String &path) {
	const int h = ng_open(path.c_str(), NG_RD);
	if (h >= 0)
		ng_close(h);
	return h >= 0;
}

int nextHeapFreeNow() { return __heap_end - (char *)_sbrk(0) + mallinfo().fordblks; }

// ---- the list of the games in the program's folder (1.00): each game is in a
// folder of its own there, named as its owner likes, and is one if it holds a
// file that the program knows
static Common::Array<Common::String> s_games, s_files;

static void pickShow(byte *pic, const char *title, int top, int at) {
	enum { kRows = 15 };
	memset(pic, 0, 320 * 200);
	nextText(pic, (320 - (int)strlen(title) * 8) / 2, 8, title, 40, 2);
	for (int i = 0; i < kRows && top + i < (int)s_games.size(); i++) {
		const int y = 28 + i * 10;
		if (top + i == at)
			for (int p = (y - 1) * 320 + 8; p < (y + 9) * 320 + 8; p += 320)
				memset(pic + p, 3, 304);
		nextText(pic, 16, y, s_games[top + i].c_str(), 36, top + i == at ? 0 : 1);
	}
	if (top > 0)
		nextText(pic, 300, 18, "^", 1, 2);
	if (top + kRows < (int)s_games.size())
		nextText(pic, 300, 178, "v", 1, 2);
	nextText(pic, 16, 188, "Enter: play        Break: back", 40, 2);
	ng_show(pic, 1);
}

static int pick(const char *title, int at) {
	enum { kRows = 15 };
	static const byte colours[12] = { 0, 0, 40,  255, 255, 255,  255, 255, 0,  0, 200, 200 };
	byte *pal = (byte *)calloc(768, 1), *pic = (byte *)malloc(320 * 200);
	memcpy(pal, colours, sizeof(colours));
	ng_palette(pal);
	free(pal);
	int top = 0, shown = -1, pad = 0;
	for (;;) {
		at = CLIP(at, 0, (int)s_games.size() - 1);
		top = CLIP(top, MAX(0, at - kRows + 1), at);
		if (shown != at)
			pickShow(pic, title, top, shown = at);
		ng_event e;
		while (ng_event_get(&e)) {
			int go = 0;                              // 1 up, 2 down, 3 play, 4 back
			if (e.type == NG_EV_KEY && e.down) {
				const int c = e.code & 0x7F;
				go = c == 0x48 ? 1 : c == 0x50 ? 2 : c == 0x1C || c == 0x1D || c == 0x39 ? 3 : c == 0x01 ? 4 : 0;
				if (c == 0x49 || c == 0x51)             // (page up and down)
					at += c == 0x49 ? -kRows : kRows;
			} else if (e.type == NG_EV_PAD) {
				const int now = e.pad & ~pad;
				pad = e.pad;
				go = now & NG_PAD_UP ? 1 : now & NG_PAD_DOWN ? 2 : now & (NG_PAD_A | NG_PAD_B | NG_PAD_C | NG_PAD_START) ? 3 : 0;
			}
			if (go == 1 || go == 2)
				at += go == 1 ? -1 : 1;
			else if (go == 3) {
				free(pic);
				return at;
			} else if (go == 4)
				ng_exit(nullptr);
			if (go || shown != at)
				shown = -1;
		}
		ng_show(pic, 1);
	}
}

void nextStart(const char *root, const char *title, const char *(*game)(const Common::String &folder), Common::String &folder, Common::String &file) {
	for (void (**f)(void) = __init_array_start; f < __init_array_end; ++f)
		(*f)();

	const char *a = ng_arg("data", 0);
	Common::String data;
	if (a) {                                     // (a test: the menu names no file)
		data = a;
	} else {
		const Common::String base = Common::String(root) + "/";
		const Common::StringArray dirs = nextDir(base, true);
		for (uint i = 0; i < dirs.size(); i++) {
			const char *known = game(base + dirs[i] + "/");
			if (known) {
				s_games.push_back(dirs[i]);
				s_files.push_back(known);
			}
		}
		if (s_games.empty()) {
			static char why[80];
			snprintf(why, sizeof(why), "No games in %s: see the README", root + 1);
			ng_exit(why);
		}
		// (the game played last is where the list starts)
		int at = 0;
		const Common::String lastFile = base + "last.txt";
		if (s_games.size() > 1) {
			Common::SeekableReadStream *in = nextOpen(lastFile);
			if (in) {
				const Common::String last = in->readLine();
				delete in;
				for (uint i = 0; i < s_games.size(); i++)
					if (s_games[i].equalsIgnoreCase(last))
						at = i;
			}
			at = pick(title, at);
			Common::SeekableWriteStream *out = nextCreate(lastFile);
			if (out) {
				out->writeString(s_games[at]);
				out->finalize();
				delete out;
			}
		}
		data = base + s_games[at] + "/" + s_files[at];
		s_games.clear();
		s_files.clear();
	}
	const char *slash = strrchr(data.c_str(), '/');
	folder = Common::String(data.c_str(), slash + 1);
	file = slash + 1;
	Common::String saves = (a = ng_arg("saves", 0)) && ng_arg("data", 0) ? a : (folder + "saves").c_str();
	saves += '/';

	g_system = nextSystemCreate();
	nextSystemSaves(g_system, saves);
	SearchMan.add("next", nextArchiveCreate(folder));

	// ScummVM's names, with its defaults (base/commandLine.cpp)
	ConfMan.registerDefault("render_mode", "default");
	ConfMan.registerDefault("aspect_ratio", false);
	ConfMan.registerDefault("music_volume", 192);
	ConfMan.registerDefault("sfx_volume", 192);
	ConfMan.registerDefault("speech_volume", 192);
	ConfMan.registerDefault("music_mute", false);
	ConfMan.registerDefault("sfx_mute", false);
	ConfMan.registerDefault("speech_mute", false);
	ConfMan.registerDefault("mute", false);
	ConfMan.registerDefault("multi_midi", false);
	ConfMan.registerDefault("native_mt32", false);
	ConfMan.registerDefault("enable_gs", false);
	ConfMan.registerDefault("dump_midi", false);
	ConfMan.registerDefault("path", Common::Path());
	ConfMan.registerDefault("language", "en");
	ConfMan.registerDefault("subtitles", true);
	ConfMan.registerDefault("boot_param", 0);
	ConfMan.registerDefault("talkspeed", 60);
	ConfMan.registerDefault("confirm_exit", false);
	ConfMan.registerDefault("enhancements", 0);
	ConfMan.registerDefault("tts_enabled", false);
	ConfMan.registerDefault("gamma_correction", true);
}

void nextTarget(const char *gameid, const char *language) {
	ConfMan.loadDefaultConfigFile("");
	if (!ConfMan.hasGameDomain(gameid))
		ConfMan.addGameDomain(gameid);
	ConfMan.setActiveDomain(gameid);
	ConfMan.set("gameid", gameid);
	if (language)
		ConfMan.set("language", language);
	nextSoundStart();
}

void nextRun(Engine *engine) {
	const Common::Error err = engine->run();
	if (err.getCode() != Common::kNoError)
		nextLog("%s", err.getDesc().c_str());
	nextLog("memory: %d KB never used", (int)(__heap_end - (char *)_sbrk(0)) >> 10);
	ng_exit(err.getCode() == Common::kNoError ? nullptr : "The game could not start");
}

const char gScummVMVersion[] = "2.9 (b2a3af8)";   // what the engines say theirs is
