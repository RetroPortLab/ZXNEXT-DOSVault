// NEXTDOSVAULT: stands in for the ScummVM header of this name
// GPL-3.0 or later
// (no debugger console)
#ifndef GUI_DEBUGGER_H
#define GUI_DEBUGGER_H
#include "common/scummsys.h"
namespace GUI {
class Debugger {
public:
	virtual ~Debugger() {}
	bool isActive() const { return false; }
	virtual void preEnter() {}
	virtual void postEnter() {}
	virtual void onFrame() {}
	bool attach() { return false; }
	void debugPrintf(const char *, ...) {}
};
}
#endif
