// NEXTDOSVAULT: The Legend of Kyrandia 1, 2 (The Hand of Fate) and 3 (Malcolm's
// Revenge) in ScummVM's Kyra engine (game/kyra/vm/engines/kyra, from
// github.com/scummvm/scummvm at b2a3af8, changes marked NEXTDOSVAULT; Lands of
// Lore and Eye of the Beholder left out), on the Next's side of the SCUMM
// engine (game/scumm/next_*.cpp).  Each game is in a folder of its own in
// \\NEXTDOSVault\\adventures, under any name, beside the other adventures; with
// more than one there, the program starts with a list of them.  The engine
// wants ScummVM's own kyra.dat, which comes in the adventures folder.
// GPL-3.0 or later
#include "next_scumm.h"
#include "next_start.h"
#include "common/config-manager.h"
#include "common/archive.h"
#include "common/language.h"
#include "graphics/surface.h"

namespace Kyra {
Engine *nextKyraEngine(const Common::String &folder, const char *&gameid, Common::Language &language);
}

// the file that shows a folder to hold one of these games
static const char *game(const Common::String &folder) {
	static const char *const files[] = { "gemcut.emc", "gemcut.pak", "fate.pak", "onetime.pak" };
	for (uint i = 0; i < ARRAYSIZE(files); i++)
		if (nextThere(folder + files[i]))
			return files[i];
	return nullptr;
}

static Engine *kyra(const Common::String &folder) {
	SearchMan.add("above", nextArchiveCreate("/nextdosvault/adventures/"), -1);
	ConfMan.registerDefault("save_slot", -1);
	ConfMan.registerDefault("walkspeed", 2);
	ConfMan.registerDefault("cdaudio", true);
	ConfMan.registerDefault("studio_audience", true);
	ConfMan.registerDefault("skip_support", true);
	ConfMan.registerDefault("helium_mode", false);
	ConfMan.registerDefault("video_quality", 0);
	ConfMan.registerDefault("hqmusic", false);
	const char *gameid = nullptr;
	Common::Language language = Common::EN_ANY;
	// (the target is wanted before the engine is made, and the game's name only
	// comes with it: every Kyrandia game keeps its settings under one name)
	nextTarget("kyra", nullptr);
	Engine *engine = Kyra::nextKyraEngine(folder, gameid, language);
	if (engine) {
		ConfMan.set("gameid", gameid);
		ConfMan.set("language", Common::getLanguageCode(language));
	}
	return engine;
}

int main(int argc, char **argv) {
	Common::String folder, file;
	nextStart("/nextdosvault/adventures", "Legend of Kyrandia", game, folder, file);
	Engine *engine = kyra(folder);
	if (!engine)
		ng_exit("This is not a version of the game that this program knows");
	nextRun(engine);
}

// (no small picture of the screen in a saved game)
bool createThumbnail(Graphics::Surface *, const uint8 *, int, int, const uint8 *) { return false; }
