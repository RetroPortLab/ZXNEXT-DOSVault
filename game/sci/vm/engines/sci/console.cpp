// NEXTDOSVAULT: no ScummVM debugger console on the Next
#include "sci/sci.h"
#include "sci/console.h"
#include "sci/engine/features.h"
namespace Sci {
int g_debug_sleeptime_factor = 1;
int g_debug_simulated_key = 0;
bool g_debug_track_mouse_clicks = false;
Console::Console(SciEngine *engine) : GUI::Debugger(),
	_engine(engine), _debugState(engine->_debugState), _videoFrameDelay(0),
	_gameFlagsGlobal(_engine->_features->getGameFlagsGlobal()) {}
Console::~Console() {}
void Console::attach(const char *entry) {}
void Console::preEnter() {}
void Console::postEnter() {}
}
