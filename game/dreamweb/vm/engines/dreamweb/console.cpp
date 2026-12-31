// NEXTDOSVAULT: no ScummVM debugger console on the Next
#include "dreamweb/console.h"
namespace DreamWeb {
DreamWebConsole::DreamWebConsole(DreamWebEngine *vm) : GUI::Debugger(), _vm(vm) {}
DreamWebConsole::~DreamWebConsole() {}
}
