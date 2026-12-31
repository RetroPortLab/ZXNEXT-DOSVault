// NEXTDOSVAULT: Sierra's first adventures, the AGI ones (King's Quest 1 to 3 and the early 4,
// Space Quest 1 and 2, Leisure Suit Larry 1, Police Quest 1, Manhunter 1 and 2,
// Gold Rush!, The Black Cauldron, Mixed-Up Mother Goose, Donald Duck's
// Playground and games made by fans) in ScummVM's AGI engine
// (game/agi/vm/engines/agi, from github.com/scummvm/scummvm at b2a3af8, changes
// marked NEXTDOSVAULT), on the Next's side of the SCUMM engine
// (game/scumm/next_*.cpp).  Each game is in a folder of its own in
// \\NEXTDOSVault\\sierra, under any name; with more than one there, the program
// starts with a list of them.  The games are typed to: the cursor keys walk,
// EXTEND + 5 saves, EXTEND + 7 restores.
// GPL-3.0 or later
#include "next_scumm.h"
#include "next_start.h"
#include "next_ad.h"
#include "common/config-manager.h"
#include "agi/agi.h"
#include "agi/detection.h"
#include "agi/detection_tables.h"

// the file that shows a folder to hold one of these games: logdir, or kq4dir
// and the like in the later ones
static Common::String s_dir;
static const char *game(const Common::String &folder) {
	if (nextThere(folder + "resource.map"))      // (a later game: the Sierra adventures program's)
		return nullptr;
	if (nextThere(folder + "logdir"))
		return "logdir";
	const Common::StringArray names = nextDir(folder, false);
	for (uint i = 0; i < names.size(); i++)
		if (names[i].size() <= 8 && names[i].hasSuffixIgnoreCase("dir") && !names[i].contains('.')) {
			s_dir = names[i];
			return s_dir.c_str();
		}
	return nullptr;
}

int main(int argc, char **argv) {
	Common::String folder, file;
	nextStart("/nextdosvault/sierra", "Sierra early adventures", game, folder, file);
	using namespace Agi;
	const AGIGameDescription *game = nextAdFind(gameDescriptions, folder);
	if (!game || game->gameType == GType_PreAGI || game->gameType == GType_A2 || game->gameType == GType_GAL)
		ng_exit("This is not a version of the game that this program knows");
	// the engine's own settings (ScummVM's engines/agi/metaengine.cpp)
	ConfMan.registerDefault("originalsaveload", true);       // the game's own save and restore windows
	ConfMan.registerDefault("altamigapalette", false);
	ConfMan.registerDefault("mousesupport", true);
	ConfMan.registerDefault("predictivedlgonmouseclick", false);
	ConfMan.registerDefault("herculesfont", false);
	ConfMan.registerDefault("commandpromptwindow", false);
	ConfMan.registerDefault("apple2gs_speedmenu", false);
	ConfMan.registerDefault("copy_protection", false);
	ConfMan.registerDefault("pcjr_16bitnoise", false);
	ConfMan.registerDefault("tts_enabled", false);
	nextTarget(game->desc.gameId, nullptr);
	nextRun(new AgiEngine(g_system, game));
}
