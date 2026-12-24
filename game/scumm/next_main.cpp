// NEXTDOSVAULT: LucasArts' adventures: the start.  The games run in ScummVM's
// SCUMM engine (vm/, from github.com/scummvm/scummvm at b2a3af8, changes marked
// NEXTDOSVAULT), on a small machine of our own around it:
//   next_system.cpp   picture, pointer, keys, time
//   next_sound.cpp    mixer, AdLib, interrupts      next_music.cpp  General MIDI
//   next_files.cpp    files and saved games         next_detect.cpp which game
//   next_engine.cpp   ScummVM's Engine class        next_dialogs.cpp message boxes
//   shadow/           small headers in place of ScummVM's of that name
//   next_missing.S    what other machines' versions would need (made by
//                     tools/scumm_missing.py)
//
// The keys (the Next's keyboard; the pads come as them, header.inc):
//   cursor keys, mouse, pad   the pointer
//   SYMBOL SHIFT (Ctrl)       left button      GRAPH (Alt)  right button
//   EXTEND + 5 (F5)           the game's menu: save, load, volumes
//   SPACE                     pause            .            skip a line
//   EDIT / BREAK (Esc)        skip a scene
//
// Arguments for tests: room=n starts in a room, music=0 without music.
// GPL-3.0 or later (as ScummVM)
#include "next_scumm.h"
#include "common/config-manager.h"
#include "common/archive.h"
#include "common/debug.h"
#include "common/language.h"
#include "common/textconsole.h"
#include "scumm/scumm.h"
#include "scumm/scumm_v0.h"
#include "scumm/scumm_v2.h"
#include "scumm/scumm_v3.h"
#include "scumm/scumm_v4.h"
#include "scumm/scumm_v5.h"
#include "scumm/scumm_v6.h"
#ifdef NEXT_ONLY_V7
#include "scumm/scumm_v7.h"
#endif
#include "scumm/detection.h"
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

// (next_missing.S: a function that belongs to a version of a game for another
// machine, or to a later engine)
extern "C" __attribute__((used, noreturn)) void next_missing_called(uint32_t from) {
	static char t[80];
	snprintf(t, sizeof(t), "This version of the game is not supported (%06lx)", (unsigned long)from);
	ng_exit(t);
}

// the static constructors (game.ld keeps them)
extern "C" void (*__init_array_start[])(void), (*__init_array_end[])(void);
static void constructors() {
	for (void (**f)(void) = __init_array_start; f < __init_array_end; ++f)
		(*f)();
}

// ------------------------------------------------------------ settings
// ScummVM's names, with its defaults (base/commandLine.cpp and the SCUMM
// engine's own); what the player changes in a game's menu is kept in scummvm.ini
// in the game's saves folder
static void settings() {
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
	ConfMan.registerDefault("dump_scripts", false);
	ConfMan.registerDefault("copy_protection", false);
	ConfMan.registerDefault("talkspeed", 60);
	ConfMan.registerDefault("demo_mode", false);
	ConfMan.registerDefault("enable_demo_mode", false);
	ConfMan.registerDefault("confirm_exit", true);
	ConfMan.registerDefault("object_labels", true);
	ConfMan.registerDefault("enhancements", kEnhGameBreakingBugFixes | kEnhGrp1);
	ConfMan.registerDefault("original_gui", true);
	ConfMan.registerDefault("gamma_correction", true);
	ConfMan.registerDefault("trim_fmtowns_to_200_pixels", false);
	ConfMan.registerDefault("audio_override", false);
	ConfMan.registerDefault("use_remastered_audio", false);
	ConfMan.registerDefault("enable_ambience_sounds", false);
	ConfMan.registerDefault("enable_competitive_mods", false);
	ConfMan.registerDefault("disable_mi2_ni_demo", false);
	ConfMan.registerDefault("tts_enabled", false);
#ifdef NEXT_REBEL
	static const char *const rebel[] = { "rebel1_restored_content", "rebel2_hires", "rebel2_yoda_mode", "rebel2_restored_content" };
	for (uint i = 0; i < ARRAYSIZE(rebel); ++i)
		ConfMan.registerDefault(rebel[i], false);
	const bool test = ng_arg("cheat", 0) != nullptr;   // (tests: all chapters, no damage)
	static const char *const cheats[] = { "rebel1_unlock_all", "rebel1_no_damage", "rebel2_unlock_all", "rebel2_no_damage" };
	for (uint i = 0; i < ARRAYSIZE(cheats); ++i)
		ConfMan.registerDefault(cheats[i], test);
#endif
	ConfMan.registerDefault("loom_overture_ticks", 0);
	ConfMan.registerDefault("mi1_intro_adjustment", 0);
	ConfMan.registerDefault("mi1_outlook_adjustment", 0);
	ConfMan.registerDefault("sega_cd_wait_cursor_when_paused", false);
}


namespace Scumm {
void debugC(int, const char *, ...) {}         // (the debug channels of engines/scumm/debugger.cpp)
}

static Scumm::ScummEngine *create(OSystem *syst, const Scumm::DetectorResult &res) {
	using namespace Scumm;
	switch (res.game.version) {
#ifndef NEXT_ONLY_V7
	case 1:
	case 2:
		return new ScummEngine_v2(syst, res);
	case 3:
		if (res.game.features & GF_OLD256)
			return new ScummEngine_v3(syst, res);
		return new ScummEngine_v3old(syst, res);
	case 4:
		return new ScummEngine_v4(syst, res);
	case 5:
		return new ScummEngine_v5(syst, res);
	case 6:
		if (!res.game.heversion)
			return new ScummEngine_v6(syst, res);
		break;
#else                                           // (game/throttle)
	case 7:
		return new ScummEngine_v7(syst, res);
#endif
	}
	return nullptr;
}

extern "C" char __heap_end[];
extern "C" void *_sbrk(ptrdiff_t n);

namespace Scumm {
int32 nextHeapFree() { return __heap_end - (char *)_sbrk(0) + mallinfo().fordblks; }
}

int main(int argc, char **argv) {
	constructors();

	const char *a = ng_arg("data", 0);
	Common::String data = a ? a : "/nextdosvault/lucasarts/atlantis/atlantis.000";
	const char *slash = strrchr(data.c_str(), '/');
	const Common::String folder(data.c_str(), slash + 1), file(slash + 1);
	Common::String saves = (a = ng_arg("saves", 0)) ? a : (folder + "saves").c_str();
	saves += '/';

	g_system = nextSystemCreate();
	nextSystemSaves(g_system, saves);
	SearchMan.add("next", nextArchiveCreate(folder));

	Scumm::DetectorResult res;
	if (!nextDetect(folder, file, res))
		ng_exit("This is not a game that this program knows");
#ifdef NEXT_REBEL
	// (the program file alone is not enough: the films are in the CD's folders)
	Common::SeekableReadStream *film = nextOpen(folder + "open/o1logo.anm");
	if (!film)
		film = nextOpen(folder + "open/o_open_a.san");
	if (!film)
		film = nextOpen(folder + "open/o_demo.san");
	if (!film)
		ng_exit("The game's folders (OPEN, SYS...) are missing");
	delete film;
#endif

	settings();
	ConfMan.loadDefaultConfigFile("");
	const Common::String target = res.game.gameid;
	if (!ConfMan.hasGameDomain(target))
		ConfMan.addGameDomain(target);
	ConfMan.setActiveDomain(target);
	ConfMan.set("gameid", target);
	ConfMan.set("language", Common::getLanguageCode(res.language));
	if ((a = ng_arg("room", 0)))
		ConfMan.set("boot_param", a, Common::ConfigManager::kTransientDomain);

	nextSoundStart();
	Scumm::ScummEngine *engine = create(g_system, res);
	if (!engine)
		ng_exit("This version of the game is not supported");
	const Common::Error err = engine->run();
	if (err.getCode() != Common::kNoError)
		nextLog("%s", err.getDesc().c_str());
	nextLog("memory: %d KB never used", (int)(__heap_end - (char *)_sbrk(0)) >> 10);
	ng_exit(err.getCode() == Common::kNoError ? nullptr : "The game could not start");
}
