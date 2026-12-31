// NEXTDOSVAULT: the adventures of other makers, in ScummVM's engines for them
// (game/<engine>/vm/engines/<engine>, from github.com/scummvm/scummvm at b2a3af8,
// changes marked NEXTDOSVAULT), on the Next's side of the SCUMM engine
// (game/scumm/next_*.cpp).  One program for several engines.  Each game is in
// a folder of its own in \\NEXTDOSVault\\adventures, under any name; with more
// than one there, the program starts with a list of them:
//   Beneath a Steel Sky (sky.dnr, sky.dsk, and ScummVM's sky.cpt)
//   Simon the Sorcerer 1 and 2, Elvira 1 and 2, Waxworks (next_agos.cpp)
//   Lure of the Temptress (next_lure.cpp; disk1.vga to disk4.vga, and ScummVM's lure.dat)
//   DreamWeb (next_dreamweb.cpp)
//
// The keys: the cursor keys, a mouse or a pad move the pointer; SYMBOL SHIFT
// (Ctrl) is the left button, GRAPH (Alt) the right one; EDIT or BREAK (Esc)
// skips.  Beneath a Steel Sky: EXTEND + 5 (F5) is the control panel (save, load,
// volumes), Enter accepts there, . skips a line, P pauses.
// GPL-3.0 or later
#include "next_scumm.h"
#include "next_start.h"
#include "next_advent.h"
#include "common/archive.h"
#include "common/config-manager.h"
#include "common/events.h"
#include "common/keyboard.h"
#include "backends/keymapper/keymapper.h"
#include "sky/sky.h"

static uint32 action(const Common::KeyState &k) {
	using namespace Common;
	switch (k.keycode) {
	case KEYCODE_RETURN: return Sky::kSkyActionConfirm;
	case KEYCODE_ESCAPE: return Sky::kSkyActionSkip;
	default: break;
	}
	// (the control panel switches these off while a saved game's name is typed)
	if (!g_system->getEventManager()->getKeymapper()->getKeymap(Sky::SkyEngine::shortcutsKeymapId)->isEnabled())
		return 0;
	switch (k.keycode) {
	case KEYCODE_F5: return Sky::kSkyActionOpenControlPanel;
	case KEYCODE_PERIOD: return Sky::kSkyActionSkipLine;
	case KEYCODE_p: return Sky::kSkyActionPause;
	default: return 0;
	}
}

Engine *nextSky(const Common::String &folder) {
	// (ScummVM's own sky.cpt is in the folder above the game's, as it comes)
	SearchMan.add("above", nextArchiveCreate("/nextdosvault/adventures/"), -1);
	ConfMan.registerDefault("alt_intro", false);
	nextTarget("sky", nullptr);
	g_nextKeyAction = action;
	return new Sky::SkyEngine(g_system);
}

// the file that shows a folder to hold one of these games
static const char *game(const Common::String &folder) {
	static const char *const files[] = { "sky.dnr", "disk1.vga", "dreamweb.r00", "dreamwfr.r00", "dreamwsp.r00", "gamepc", "gsptr30", "game32", "icon.dat" };
	for (uint i = 0; i < ARRAYSIZE(files); i++)
		if (nextThere(folder + files[i]))
			return files[i];
	return nullptr;
}

int main(int argc, char **argv) {
	Common::String folder, file;
	nextStart("/nextdosvault/adventures", "Adventures", game, folder, file);
	Engine *engine;
	if (file.equalsIgnoreCase("sky.dnr"))
		engine = nextSky(folder);
	else if (file.equalsIgnoreCase("disk1.vga"))
		engine = nextLure(folder);
	else if (file.hasPrefixIgnoreCase("dreamw"))
		engine = nextDreamWeb(folder);
	else
		engine = nextAgos(folder);
	if (!engine)
		ng_exit("This is not a version of the game that this program knows");
	nextRun(engine);
}
