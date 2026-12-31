// NEXTDOSVAULT: Lure of the Temptress in ScummVM's Lure engine
// (game/lure/vm/engines/lure).  It wants ScummVM's own lure.dat, which comes in
// the adventures folder.
// GPL-3.0 or later
#include "next_scumm.h"
#include "next_start.h"
#include "next_ad.h"
#include "next_advent.h"
#include "common/config-manager.h"
#include "common/archive.h"
#include "common/events.h"
#include "backends/keymapper/keymapper.h"
#include "lure/lure.h"
#include "lure/fights.h"
#include "lure/detection.h"
#include "lure/next_tables.h"

// EDIT or BREAK skips; EXTEND + 5 saves, EXTEND + 7 restores, EXTEND + 9 starts
// again; Y and N answer; in a fight Z and X step left and right
static uint32 action(const Common::KeyState &k) {
	using namespace Common;
	using namespace Lure;
	switch (k.keycode) {
	case KEYCODE_ESCAPE: return kActionEscape;
	case KEYCODE_F5: return kActionSaveGame;
	case KEYCODE_F7: return kActionRestoreGame;
	case KEYCODE_F9: return kActionRestartGame;
	default: break;
	}
	if (Fights.isFighting()) {
		if (k.keycode == KEYCODE_z || k.keycode == KEYCODE_LEFT)
			return kActionFightMoveLeft;
		if (k.keycode == KEYCODE_x || k.keycode == KEYCODE_RIGHT)
			return kActionFightMoveRight;
	}
	if (g_system->getEventManager()->getKeymapper()->getKeymap("yesno-shortcut")->isEnabled()) {
		if (k.keycode == KEYCODE_y)
			return kActionYes;
		if (k.keycode == KEYCODE_n)
			return kActionNo;
	}
	return 0;
}

Engine *nextLure(const Common::String &folder) {
	const Lure::LureGameDescription *game = nextAdFind(Lure::gameDescriptions, folder);
	// a copy ScummVM has no note of is taken for the English VGA one
	if (!game && nextThere(folder + "disk1.vga"))
		game = &Lure::gameDescriptions[0];
	if (!game)
		return nullptr;
	SearchMan.add("above", nextArchiveCreate("/nextdosvault/adventures/"), -1);
	ConfMan.registerDefault("copy_protection", false);
	ConfMan.registerDefault("tts_narrator", false);
	ConfMan.registerDefault("save_slot", -1);
	nextTarget("lure", Common::getLanguageCode(game->desc.language));
	g_nextKeyAction = action;
	g_system->getEventManager()->getKeymapper()->getKeymap("yesno-shortcut")->setEnabled(false);
	return new Lure::LureEngine(g_system, game);
}
