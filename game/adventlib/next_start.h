// NEXTDOSVAULT: next_start.cpp, for the programs around ScummVM's other engines
// GPL-3.0 or later
#ifndef NEXT_START_H
#define NEXT_START_H
#include "common/str.h"
class Engine;
// The machine, the game's folder and ScummVM's settings.  The games are in
// folders of their own in root ("/nextdosvault/sierra"): game() says which file
// in a folder shows that it is one (nullptr: none), and with more than one such
// folder the player picks from a list under the title.  The game's file and
// its folder come back.  (A data= argument names the file instead, for tests.)
void nextStart(const char *root, const char *title, const char *(*game)(const Common::String &folder), Common::String &folder, Common::String &file);
bool nextThere(const Common::String &path);    // there is such a file
// the game's own settings (scummvm.ini in its saves folder), and the sound
void nextTarget(const char *gameid, const char *language);
void nextRun(Engine *engine);                  // does not come back
int nextHeapFreeNow();
#endif
