// NEXTDOSVAULT: the part of ScummVM's Engine class (engines/engine.cpp) that
// the SCUMM engine uses here, without the launcher, its menus and the autosave
// GPL-3.0 or later (from ScummVM)
#include "next_scumm.h"
#include "engines/engine.h"
#include "engines/util.h"
#include "engines/metaengine.h"
#include "common/config-manager.h"
#include "common/events.h"
#include "common/savefile.h"
#include "common/textconsole.h"
#include "audio/mixer.h"
#include "graphics/cursorman.h"
#include "graphics/paletteman.h"
#include "graphics/thumbnail.h"
#include "graphics/hotspot_renderer.h"
#include "gui/dialog.h"
#include "gui/debugger.h"

Engine *g_engine;
bool Engine::_quitRequested;

static void outputFormatter(char *dst, const char *src, size_t size) {
	if (g_engine)
		g_engine->errorString(src, dst, size);
	else
		Common::strlcpy(dst, src, size);
}

Engine::Engine(OSystem *syst)
	: _system(syst), _mixer(syst->getMixer()), _timer(syst->getTimerManager()), _eventMan(syst->getEventManager()),
	  _saveFileMan(syst->getSavefileManager()), _mainMenuDialog(nullptr), _targetName(ConfMan.getActiveDomainName()),
	  _showHotspots(false), _hotspotForceRedraw(false), _hotspotPrevCursorVisible(false), _metaEngine(nullptr),
	  _pauseLevel(0), _pauseStartTime(0), _pauseScreenChangeID(-1), _engineStartTime(syst->getMillis()),
	  _autosaveInterval(0), _lastAutosaveTime(0), _saveSlotToLoad(-1), _autoSaving(false), _debugger(nullptr) {
	g_engine = this;
	Common::setErrorOutputFormatter(outputFormatter);
	CursorMan.pushCursor(nullptr, 0, 0, 0, 0, 0);
	defaultSyncSoundSettings();
	_activeEnhancements = ConfMan.getInt("enhancements");
}

Engine::~Engine() {}

void Engine::initializePath(const Common::FSNode &) {}      // (next_main.cpp has made SearchMan's archive)
bool Engine::enhancementEnabled(int32 cls) const { return _activeEnhancements & cls; }
void Engine::errorString(const char *in, char *out, int size) { Common::strlcpy(out, in, size); }
void Engine::handleAutoSave() {}
void Engine::saveAutosaveIfEnabled() {}
bool Engine::gameTypeHasAddOns() const { return false; }
bool Engine::dirCanBeGameAddOn(const Common::FSDirectory &) const { return false; }
bool Engine::dirMustBeGameAddOn(const Common::FSDirectory &) const { return false; }
bool Engine::existExtractedCDAudioFiles(uint) { return false; }
bool Engine::isDataAndCDAudioReadFromSameCD() { return false; }
void Engine::warnMissingExtractedCDAudio() {}
GUI::Debugger *Engine::getOrCreateDebugger() { return _debugger; }

// ------------------------------------------------------------ the end
void Engine::quitGame() { g_nextQuit = true; }
bool Engine::shouldQuit() { return g_nextQuit; }

// ------------------------------------------------------------ pauses
PauseToken Engine::pauseEngine() {
	if (++_pauseLevel == 1) {
		_pauseStartTime = _system->getMillis();
		pauseEngineIntern(true);
	}
	return PauseToken(this);
}
void Engine::resumeEngine() {
	assert(_pauseLevel > 0);
	if (--_pauseLevel == 0) {
		pauseEngineIntern(false);
		_engineStartTime += _system->getMillis() - _pauseStartTime;
		_pauseStartTime = 0;
	}
}
void Engine::pauseEngineIntern(bool pause) { _mixer->pauseAll(pause); }

PauseToken::PauseToken(const PauseToken &t2) : _engine(t2._engine) { if (_engine) _engine->_pauseLevel++; }
PauseToken::PauseToken(PauseToken &&t2) : _engine(t2._engine) { t2._engine = nullptr; }
PauseToken::~PauseToken() { if (_engine) _engine->resumeEngine(); }
void PauseToken::clear() {
	if (_engine)
		_engine->resumeEngine();
	_engine = nullptr;
}
void PauseToken::operator=(const PauseToken &t2) {
	if (_engine)
		_engine->resumeEngine();
	_engine = t2._engine;
	if (_engine)
		_engine->_pauseLevel++;
}
void PauseToken::operator=(PauseToken &&t2) {
	if (_engine)
		_engine->resumeEngine();
	_engine = t2._engine;
	t2._engine = nullptr;
}

int Engine::runDialog(GUI::Dialog &dialog) {
	PauseToken pt = pauseEngine();
	return dialog.runModal();
}
void Engine::openMainMenuDialog() {}           // (the Next's own menu is the machine's)

// ------------------------------------------------------------ hotspots
// (ScummVM's marks on the things to look at need its overlay)
void Engine::showHotspots(bool) {}
void Engine::suspendHotspots() {}
void Engine::getHotspotPositions(Common::Array<Graphics::HotspotInfo> &) {}
void Engine::drawHotspots() {}
Graphics::HotspotRenderer *Engine::createHotspotRenderer() { return nullptr; }
bool Engine::hotspotDirty() const { return false; }
HotspotKeyMode Engine::effectiveHotspotKeyMode() const { return kHotspotKeyModeToggle; }

// ------------------------------------------------------------ time and sound
uint32 Engine::getTotalPlayTime() const { return (_pauseLevel ? _pauseStartTime : _system->getMillis()) - _engineStartTime; }
void Engine::setTotalPlayTime(uint32 time) {
	const uint32 now = _system->getMillis();
	if (_pauseLevel > 0)
		_pauseStartTime = now;
	_engineStartTime = now - time;
}
void Engine::syncSoundSettings() { defaultSyncSoundSettings(); }
void Engine::defaultSyncSoundSettings() {
	const bool mute = ConfMan.hasKey("mute") && ConfMan.getBool("mute");
	_mixer->muteSoundType(Audio::Mixer::kPlainSoundType, mute);
	_mixer->muteSoundType(Audio::Mixer::kMusicSoundType, mute);
	_mixer->muteSoundType(Audio::Mixer::kSFXSoundType, mute);
	_mixer->muteSoundType(Audio::Mixer::kSpeechSoundType, mute || ConfMan.getBool("speech_mute"));
	_mixer->setVolumeForSoundType(Audio::Mixer::kPlainSoundType, Audio::Mixer::kMaxMixerVolume);
	_mixer->setVolumeForSoundType(Audio::Mixer::kMusicSoundType, ConfMan.getInt("music_volume"));
	_mixer->setVolumeForSoundType(Audio::Mixer::kSFXSoundType, ConfMan.getInt("sfx_volume"));
	_mixer->setVolumeForSoundType(Audio::Mixer::kSpeechSoundType, ConfMan.getInt("speech_volume"));
}
void Engine::flipMute() {
	ConfMan.setBool("mute", !(ConfMan.hasKey("mute") && ConfMan.getBool("mute")));
	syncSoundSettings();
}

// ------------------------------------------------------------ saved games (the engine's own functions do the work)
Common::Error Engine::loadGameState(int) { return Common::kReadingFailed; }
Common::Error Engine::loadGameStream(Common::SeekableReadStream *) { return Common::kReadingFailed; }
bool Engine::canLoadGameStateCurrently(Common::U32String *) { return false; }
Common::Error Engine::saveGameState(int, const Common::String &, bool) { return Common::kWritingFailed; }
Common::Error Engine::saveGameStream(Common::WriteStream *, bool) { return Common::kWritingFailed; }
bool Engine::canSaveGameStateCurrently(Common::U32String *) { return false; }
void Engine::setGameToLoadSlot(int slot) { _saveSlotToLoad = slot; }

ChainedGamesManager::ChainedGamesManager() {}
void ChainedGamesManager::clear() { _chainedGames.clear(); }
void ChainedGamesManager::push(const Common::String &target, const int slot) {}
bool ChainedGamesManager::pop(Common::String &, int &) { return false; }
namespace Common { DECLARE_SINGLETON(ChainedGamesManager); }

// ------------------------------------------------------------ the picture's size
void initGraphics(int width, int height, const Graphics::PixelFormat *format) { g_system->initSize(width, height, format); }
void initGraphics(int width, int height) { g_system->initSize(width, height); }
void initGraphics(int width, int height, const Common::List<Graphics::PixelFormat> &) { g_system->initSize(width, height); }
void initGraphicsModes(const Graphics::ModeList &) {}
void GUIErrorMessage(const Common::U32String &msg, const char *) { nextLog("%s", msg.encode().c_str()); }
void GUIErrorMessage(const Common::String &msg, const char *) { nextLog("%s", msg.c_str()); }

// ------------------------------------------------------------ no small pictures in the saved games
// (ScummVM reads such a file, and one of its own is read here)
namespace Graphics {
static const uint32 kThumbId = MKTAG('T', 'H', 'M', 'B');
bool checkThumbnailHeader(Common::SeekableReadStream &in) {
	const uint32 pos = in.pos();
	const uint32 id = in.readUint32BE();
	in.seek(pos, SEEK_SET);
	return id == kThumbId;
}
bool skipThumbnail(Common::SeekableReadStream &in) {
	const uint32 pos = in.pos();
	if (in.readUint32BE() != kThumbId) {
		in.seek(pos, SEEK_SET);
		return false;
	}
	const uint32 size = in.readUint32BE();
	in.seek(pos + size, SEEK_SET);
	return true;
}
bool loadThumbnail(Common::SeekableReadStream &in, Surface *&thumbnail, bool) {
	thumbnail = nullptr;
	return skipThumbnail(in);
}
bool createThumbnail(Surface &) { return false; }
bool saveThumbnail(Common::WriteStream &) { return true; }
bool saveThumbnail(Common::WriteStream &, const Surface &) { return true; }
}
