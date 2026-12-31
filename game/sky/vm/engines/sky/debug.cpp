// NEXTDOSVAULT: in place of ScummVM's engines/sky/debug.cpp: no debugger console
// GPL-3.0 or later
#include "sky/debug.h"
namespace Sky {
Debugger::Debugger(Logic *logic, Mouse *mouse, Screen *screen, SkyCompact *skyCompact)
	: _logic(logic), _mouse(mouse), _screen(screen), _skyCompact(skyCompact), _showGrid(false) {}
void Debugger::preEnter() {}
void Debugger::postEnter() {}
void Debug::logic(uint32) {}
void Debug::script(uint32, uint16 *) {}
void Debug::mcode(uint32, uint32, uint32, uint32) {}
}
