// NEXTDOSVAULT: DreamWeb in ScummVM's DreamWeb engine
// (game/dreamweb/vm/engines/dreamweb)
// GPL-3.0 or later
#include "next_scumm.h"
#include "next_start.h"
#include "next_ad.h"
#include "next_advent.h"
#include "common/config-manager.h"
#include "dreamweb/dreamweb.h"
#include "dreamweb/detection.h"
#include "dreamweb/detection_tables.h"

Engine *nextDreamWeb(const Common::String &folder) {
	const DreamWeb::DreamWebGameDescription *game = nextAdFind(DreamWeb::gameDescriptions, folder);
	if (!game)
		return nullptr;
	ConfMan.registerDefault("originalsaveload", true);       // the game's own save and load screens
	ConfMan.registerDefault("bright_palette", true);
	ConfMan.registerDefault("copy_protection", false);
	ConfMan.registerDefault("tts_enabled_objects", false);
	ConfMan.registerDefault("tts_enabled_speech", false);
	ConfMan.registerDefault("save_slot", -1);
	nextTarget("dreamweb", Common::getLanguageCode(game->desc.language));
	return new DreamWeb::DreamWebEngine(g_system, game);
}
