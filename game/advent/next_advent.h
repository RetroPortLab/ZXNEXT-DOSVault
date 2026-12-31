// NEXTDOSVAULT: the engines of the adventures program: each makes its engine
// for the game in a folder (and sets its keys and settings), or gives nullptr
// GPL-3.0 or later
#ifndef NEXT_ADVENT_H
#define NEXT_ADVENT_H
#include "common/str.h"
class Engine;
Engine *nextSky(const Common::String &folder);
Engine *nextAgos(const Common::String &folder);
Engine *nextLure(const Common::String &folder);
Engine *nextDreamWeb(const Common::String &folder);
#endif
