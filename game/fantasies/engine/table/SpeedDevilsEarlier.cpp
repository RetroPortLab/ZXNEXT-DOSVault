// SpeedDevils once more, for the earlier edition's addresses (Edition.h). Added for NEXTDOSVAULT.
#include "engine/table/Flow.h"

#define NEXT_EARLIER_EDITION
#undef NEXT_CODE
#undef NEXT_DATA
#define NEXT_CODE(a) edition::code2(a)
#define NEXT_DATA(a) edition::data2(a)
#define encore encore::earlier  // everything below is in a namespace of its own
#include "engine/table/SpeedDevils.cpp"
#undef encore

namespace encore {
std::unique_ptr<Engine> makeSpeedDevilsEarlier(ByteView prg) { return std::make_unique<earlier::SpeedDevils>(prg); }
}  // namespace encore
