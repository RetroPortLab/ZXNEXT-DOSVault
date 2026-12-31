// NEXTDOSVAULT: Simon the Sorcerer 1 and 2, Elvira 1 and 2, Waxworks and
// Personal Nightmare in ScummVM's AGOS engine (game/agos/vm/engines/agos)
// GPL-3.0 or later
#include "next_scumm.h"
#include "next_start.h"
#include "next_ad.h"
#include "next_advent.h"
#include "common/config-manager.h"
#include "common/events.h"
#include "backends/keymapper/keymapper.h"
#include "agos/intern.h"
#include "agos/agos.h"
#include "agos/detection.h"
#include "agos/detection_tables.h"

static const AGOS::AGOSGameDescription *_game;

static bool on(const char *keymap) { return g_system->getEventManager()->getKeymapper()->getKeymap(keymap)->isEnabled(); }

static uint32 action(const Common::KeyState &k) {
	using namespace Common;
	using namespace AGOS;
	const bool simon = _game->gameType == GType_SIMON1 || _game->gameType == GType_SIMON2;
	if (k.keycode == KEYCODE_ESCAPE || (k.keycode == KEYCODE_F5 && _game->gameType == GType_SIMON2))
		return kActionExitCutscene;
	if (!on("game-shortcuts"))                  // (a saved game's name is being typed)
		return 0;
	switch (k.keycode) {
	case KEYCODE_p: return kActionPause;
	case KEYCODE_MINUS: return kActionMusicDown;
	case KEYCODE_PLUS: case KEYCODE_EQUALS: return kActionMusicUp;
	case KEYCODE_m: return kActionToggleMusic;
	case KEYCODE_s: return kActionToggleSoundEffects;
	case KEYCODE_F1: return simon ? kActionTextSpeedFast : 0;
	case KEYCODE_F2: return simon ? kActionTextSpeedMedium : 0;
	case KEYCODE_F3: return simon ? kActionTextSpeedSlow : 0;
	case KEYCODE_F10: return simon ? kActionShowObjects : 0;
	case KEYCODE_b: return _game->gameType == GType_SIMON2 ? kActionToggleBackgroundSound : 0;
	case KEYCODE_t: return _game->gameType == GType_SIMON2 ? kActionToggleSubtitle : 0;
	case KEYCODE_v: return _game->gameType == GType_SIMON2 ? kActionToggleSpeech : 0;
	case KEYCODE_f: return _game->gameId == GID_WAXWORKS ? kActionToggleFightMode : 0;
	default: return 0;
	}
}

Engine *nextAgos(const Common::String &folder) {
	using namespace AGOS;
	_game = nextAdFind(gameDescriptions, folder);
	if (!_game)
		return nullptr;
	// the engine's own settings (ScummVM's engines/agos/dialogs.cpp)
	ConfMan.registerDefault("copy_protection", false);
	ConfMan.registerDefault("opl3_mode", false);
	ConfMan.registerDefault("dos_music_tempos", _game->gameType == GType_SIMON1 && _game->desc.platform == Common::kPlatformDOS);
	ConfMan.registerDefault("prefer_digitalsfx", true);
	ConfMan.registerDefault("disable_fade_effects", false);
	ConfMan.registerDefault("use_system_cursor", false);
	ConfMan.registerDefault("midi_mode", 0);
	nextTarget(_game->desc.gameId, Common::getLanguageCode(_game->desc.language));
	g_nextKeyAction = action;
	g_system->getEventManager()->getKeymapper()->getKeymap("game-Yes/No")->setEnabled(false);
	switch (_game->gameType) {
	case GType_PN: return new AGOSEngine_PN(g_system, _game);
	case GType_ELVIRA1: return new AGOSEngine_Elvira1(g_system, _game);
	case GType_ELVIRA2: return new AGOSEngine_Elvira2(g_system, _game);
	case GType_WW: return new AGOSEngine_Waxworks(g_system, _game);
	case GType_SIMON1: return new AGOSEngine_Simon1(g_system, _game);
	case GType_SIMON2: return new AGOSEngine_Simon2(g_system, _game);
	default: return nullptr;
	}
}
