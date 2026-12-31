// NEXTDOSVAULT: starts ScummVM's Kyra engine for the game in a folder, in place
// of ScummVM's launcher (from engines/kyra/metaengine.cpp)
// GPL-3.0 or later
#include "common/system.h"
#include "common/config-manager.h"
#include "engines/advancedDetector.h"
#include "common/translation.h"
#include "kyra/detection.h"
#include "kyra/next_tables.h"
#include "kyra/engine/kyra_lok.h"
#include "kyra/engine/kyra_hof.h"
#include "kyra/engine/kyra_mr.h"
#include "next_ad.h"

bool Kyra::KyraEngine_v1::hasFeature(EngineFeature f) const {
	return
	    (f == kSupportsReturnToLauncher) ||
	    (f == kSupportsLoadingDuringRuntime) ||
	    (f == kSupportsSavingDuringRuntime) ||
	    (f == kSupportsSubtitleOptions);
}

namespace Kyra {

// the engine for the game in the folder, or nullptr; gameid gets "kyra1" to "kyra3"
Engine *nextKyraEngine(const Common::String &folder, const char *&gameid, Common::Language &language) {
	const KYRAGameDescription *gd = nextAdFind(adGameDescs, folder, 1024 * 1024);   // (the sums are of the first megabyte)
	if (!gd)
		return nullptr;
	GameFlags flags = gd->flags;
	flags.lang = gd->desc.language;
	flags.platform = gd->desc.platform;
	if (flags.lang == Common::UNK_LANG)
		flags.lang = Common::EN_ANY;
	gameid = gd->desc.gameId;
	language = flags.lang;
	switch (flags.gameID) {
	case GI_KYRA1: return new KyraEngine_LoK(g_system, flags);
	case GI_KYRA2: return new KyraEngine_HoF(g_system, flags);
	case GI_KYRA3: return new KyraEngine_MR(g_system, flags);
	default: return nullptr;
	}
}

}
