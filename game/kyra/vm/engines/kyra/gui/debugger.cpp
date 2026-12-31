// NEXTDOSVAULT: no ScummVM debugger console on the Next
#include "kyra/gui/debugger.h"
#include "kyra/engine/kyra_lok.h"
#include "kyra/engine/kyra_hof.h"
namespace Kyra {
Debugger::Debugger(KyraEngine_v1 *vm) : ::GUI::Debugger(), _vm(vm) {}
void Debugger::initialize() {}
Debugger_LoK::Debugger_LoK(KyraEngine_LoK *vm) : Debugger(vm), _vm(vm) {}
void Debugger_LoK::initialize() {}
Debugger_v2::Debugger_v2(KyraEngine_v2 *vm) : Debugger(vm), _vm(vm) {}
void Debugger_v2::initialize() {}
Debugger_HoF::Debugger_HoF(KyraEngine_HoF *vm) : Debugger_v2(vm), _vm(vm) {}
void Debugger_HoF::initialize() {}
}
