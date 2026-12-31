// NEXTDOSVAULT: Sierra's SCI adventures of 1988 to 1994 (King's Quest 4 to 6,
// Space Quest 3 to 5 and the remade 1, Leisure Suit Larry 2 to 6 and the remade
// 1, Police Quest 1 to 3, Quest for Glory 1 to 3, Gabriel Knight's floppy
// version and the rest of the 320x200 ones) in ScummVM's SCI engine
// (game/sci/vm/engines/sci, from github.com/scummvm/scummvm at b2a3af8, changes
// marked NEXTDOSVAULT), on the Next's side of the SCUMM engine
// (game/scumm/next_*.cpp).  The later 640x480 games are not built in.  Each
// game is in a folder of its own in \\NEXTDOSVault\\sierra, under any name; with
// more than one there, the program starts with a list of them.  (The earlier
// AGI games in that folder are game/agi's.)
//
// The keys: the cursor keys, a mouse or a pad move the pointer (in the typed
// games the cursor keys walk); SYMBOL SHIFT (Ctrl) is the left button, GRAPH
// (Alt) the right one; the games' own keys do the rest (EXTEND + 5 saves,
// EXTEND + 7 restores).
// GPL-3.0 or later
#include "next_scumm.h"
#include "next_start.h"
#include "common/config-manager.h"
#include "engines/engine.h"

namespace Sci { Engine *nextSciEngine(OSystem *syst); }
extern "C" void ng_exit(const char *why);

// the file that shows a folder to hold one of these games
static const char *game(const Common::String &folder) {
	return nextThere(folder + "resource.map") ? "resource.map" : nullptr;
}

int main(int argc, char **argv) {
	Common::String folder, file;
	nextStart("/nextdosvault/sierra", "Sierra adventures", game, folder, file);
	// the engine's own settings (ScummVM's engines/sci/detection_options.h)
	static const char *const off[] = { "disable_dithering", "enable_high_resolution_graphics", "hires_uniform_pixels",
		"enable_censoring", "enable_video_upscale", "rgb_rendering", "palette_mods", "silver_cursors", "windows_cursors",
		"use_cdaudio", "native_fb01", "enable_bearded_musicians", "tts_enabled", "gmm_save_enabled" };
	for (uint i = 0; i < ARRAYSIZE(off); i++)
		ConfMan.registerDefault(off[i], false);
	ConfMan.registerDefault("prefer_digitalsfx", true);
	ConfMan.registerDefault("originalsaveload", true);    // the games' own save and restore windows
	ConfMan.registerDefault("audio_popfix_enabled", true);
	ConfMan.registerDefault("midi_mode", 0);
	ConfMan.registerDefault("save_slot", -1);           // (no saved game to start from)
	nextTarget("sci", nullptr);
	Engine *engine = Sci::nextSciEngine(g_system);
	if (!engine)
		ng_exit("This is not a Sierra game that this program can run");
	nextRun(engine);
}
