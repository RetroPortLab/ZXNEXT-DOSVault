// NEXTDOSVAULT: no ScummVM debugger console on the Next
#include "lure/debugger.h"
namespace Lure {
Debugger::Debugger() : GUI::Debugger() {}
}
namespace Lure {
const char *directionList[5] = {"UP", "DOWN", "LEFT", "RIGHT", "NONE"};
}
#include "engines/metaengine.h"
const char MetaEngineDetection::GAME_NOT_IMPLEMENTED[] = "Game not implemented";
