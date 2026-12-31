// NEXTDOSVAULT: no ScummVM debugger console on the Next
#include "agos/debugger.h"
#include "agos/agos.h"
namespace AGOS {
Debugger::Debugger(AGOSEngine *vm) : GUI::Debugger(), _vm(vm) {}
}
