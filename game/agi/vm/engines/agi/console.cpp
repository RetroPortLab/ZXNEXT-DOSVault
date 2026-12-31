// NEXTDOSVAULT: no ScummVM debugger console on the Next
#include "agi/agi.h"
#include "agi/console.h"
namespace Agi {
Console::Console(AgiEngine *vm) : GUI::Debugger() { _vm = vm; }
}
