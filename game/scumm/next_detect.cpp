// NEXTDOSVAULT: which game is it?  As ScummVM's detection does it
// (engines/scumm/detection_internal.h): by the MD5 sum of the first MB of the
// game's index file, in ScummVM's own tables; else, for a version they don't
// know, by the file's name.
// Also the three small functions of ScummVM's engines/scumm/metaengine.cpp
// that the engine calls.
// GPL-3.0 or later (from ScummVM)
#include "next_scumm.h"
#include "scumm/scumm.h"
#include "scumm/resource.h"
#include "scumm/detection.h"
#include "scumm/detection_tables.h"
#include "common/md5.h"

using namespace Scumm;

static const MD5Table *byMD5(const char *md5) {
	for (uint i = 0; i < ARRAYSIZE(md5table) - 1; ++i)
		if (!strcmp(md5table[i].md5, md5))
			return &md5table[i];
	return nullptr;
}

static bool there(const Common::String &path) {
	Common::SeekableReadStream *s = nextOpen(path);
	delete s;
	return s != nullptr;
}

bool nextDetect(const Common::String &folder, const Common::String &file, DetectorResult &res) {
	Common::SeekableReadStream *s = nextOpen(folder + file);
	if (!s)
		return false;
	res.md5 = Common::computeStreamMD5AsString(*s, 1024 * 1024);
	byte head[2] = {};
	s->seek(0);
	s->read(head, 2);
	delete s;
	const MD5Table *m = byMD5(res.md5.c_str());

	// which game?  Several name their index file alike (00.lfl): for a file nobody
	// knows, the folder's name tells (monkey1's game is "monkey")
	Common::String game;
	if (m) {
		game = m->gameid;
	} else {
		Common::String name(folder);
		while (name.hasSuffix("/"))
			name.deleteLastChar();
		name = strrchr(name.c_str(), '/') ? strrchr(name.c_str(), '/') + 1 : "";
		if (name.equalsIgnoreCase("monkey1"))
			name = "monkey";
		for (const GameFilenamePattern *p = gameFilenamesTable; p->gameid; ++p)
			if (name.equalsIgnoreCase(p->gameid))
				game = name;
	}

	// the file name's pattern gives the others' names and, for a file nobody knows,
	// the game and its version.  First one for this version, else any of the game's
	const GameFilenamePattern *pattern = nullptr;
	for (int pass = 0; pass < 2 && !pattern; ++pass) {
		for (const GameFilenamePattern *p = gameFilenamesTable; p->gameid && !pattern; ++p) {
			if ((p->genMethod != kGenUnchanged || strncmp(p->gameid, "rebel", 5) || (p->platform != Common::kPlatformDOS && p->platform != Common::kPlatformSegaCD)) && p->genMethod != kGenDiskNum && p->genMethod != kGenRoomNum && p->genMethod != kGenDiskNumSteam && p->genMethod != kGenRoomNumSteam)
				continue;
			if (!Common::String::format(p->pattern, 0).equalsIgnoreCase(file) || (!game.empty() && !game.equalsIgnoreCase(p->gameid)))
				continue;
			if (p->platform == Common::kPlatformFMTowns || (!m && p->variant && !strcmp(p->variant, "Steam")))
				continue;
			if (m && !pass && p->variant && scumm_stricmp(p->variant, m->variant))
				continue;
			pattern = p;
		}
	}
	if (!pattern)
		return false;
	res.fp.pattern = pattern->pattern;
	res.fp.genMethod = pattern->genMethod;

	const char *variant = m ? m->variant : pattern->variant ? pattern->variant : "";
	// (Rebel Assault II's preview film: a demo with that film and no game text)
	if (!m && !strcmp(pattern->gameid, "rebel2") && there(folder + "open/o_demo.san") && !there(folder + "systm/game.trs"))
		variant = "Demo";
	// (the first bytes tell the old games' versions apart, as in ScummVM's testGame)
	if (!m && !*variant && file.equalsIgnoreCase("00.lfl")) {
		const bool old = head[0] == 0xFF && head[1] == 0xFE, first = game.equalsIgnoreCase("maniac") || game.equalsIgnoreCase("zak");
		variant = head[0] == 0xCE && head[1] == 0xF5 ? "V1" : first ? "V2" : old ? "EGA" : "VGA";
	}
	// (the CD version of such a game has its speech in a file of its own)
	if (!m && !*variant && pattern->genMethod != kGenUnchanged && !there(folder + "monster.sou") && !there(folder + "monster.sog"))
		variant = "Floppy";
	const GameSettings *found = nullptr;
	for (const GameSettings *g = gameVariantsTable; g->gameid; ++g) {
		if (scumm_stricmp(m ? m->gameid : pattern->gameid, g->gameid))
			continue;
		if (!found || (g->variant && !scumm_stricmp(g->variant, variant))) {
			const bool exact = !g->variant || !scumm_stricmp(g->variant, variant);
			found = g;
			if (exact)
				break;
		}
	}
	if (!found)
		return false;
	res.game = *found;
	res.language = m ? m->language : pattern->language != Common::UNK_LANG ? pattern->language : Common::EN_ANY;
	res.extra = m ? m->extra : "";
	if (m && m->platform != Common::kPlatformUnknown)
		res.game.platform = m->platform;
	else if (pattern->platform == Common::kPlatformSegaCD)      // (Rebel Assault; its table says DOS)
		res.game.platform = pattern->platform;
	else if (res.game.platform == Common::kPlatformUnknown)
		res.game.platform = pattern->platform != Common::kPlatformUnknown ? pattern->platform : Common::kPlatformDOS;
	nextLog("%s, %s %s (SCUMM %d)%s", res.game.gameid, res.game.variant ? res.game.variant : "", res.extra ? res.extra : "", res.game.version, m ? "" : ", a version ScummVM doesn't know");
	return true;
}

namespace Scumm {

Common::Path ScummEngine::generateFilename(const int room) const {
	const int diskNumber = (room > 0) ? _res->_types[rtRoom][room]._roomno : 0;
	Common::String result;

	if (_game.version == 4) {
		if (room == 0 || room >= 900) {
			result = Common::String::format("%03d.lfl", room);
		} else {
			result = Common::String::format("disk%02d.lec", diskNumber);
		}
	} else {
		switch (_filenamePattern.genMethod) {
		case kGenDiskNum:
		case kGenDiskNumSteam:
			result = Common::String::format(_filenamePattern.pattern, diskNumber);
			break;

		case kGenRoomNum:
		case kGenRoomNumSteam:
			result = Common::String::format(_filenamePattern.pattern, room);
			break;

		case kGenUnchanged:
			result = _filenamePattern.pattern;
			break;

		default:
			error("generateFilename: Unsupported genMethod");
		}
	}

	return Common::Path(result, Common::Path::kNoSeparator);
}

bool ScummEngine::hasFeature(EngineFeature f) const {
#ifdef ENABLE_REBEL2_PSX
	if (_game.id == GID_REBEL2 && _game.platform == Common::kPlatformPSX &&
			(f == kSupportsLoadingDuringRuntime || f == kSupportsSavingDuringRuntime))
		return false;
#endif
	return
		(f == kSupportsReturnToLauncher) ||
		(f == kSupportsLoadingDuringRuntime) ||
		(f == kSupportsSavingDuringRuntime) ||
		(f == kSupportsSubtitleOptions) ||
		(f == kSupportsHelp) ||
		(
			f == kSupportsChangingOptionsDuringRuntime &&
			(Common::String(_game.guioptions).contains(GAMEOPTION_AUDIO_OVERRIDE) ||
			 Common::String(_game.guioptions).contains(GAMEOPTION_NETWORK))
		) ||
		(f == kSupportsQuitDialogOverride && (gameSupportsQuitDialogOverride() || !ChainedGamesMan.empty()));
}

bool ScummEngine::gameSupportsQuitDialogOverride() const {
	bool supportsOverride = isUsingOriginalGUI();

	supportsOverride &= !(_game.platform == Common::kPlatformNES);
	supportsOverride &= !(_game.platform == Common::kPlatformSegaCD);

	return supportsOverride;
}


} // End of namespace Scumm
