// PartyLand once more, for the earlier edition's addresses (Edition.h). Added for NEXTDOSVAULT.
#include "engine/table/Flow.h"

#define NEXT_EARLIER_EDITION
#undef NEXT_CODE
#undef NEXT_DATA
#define NEXT_CODE(a) edition::code1(a)
#define NEXT_DATA(a) edition::data1(a)
namespace encore::earlier::at {
#include "engine/table/Names.inc"
}  // namespace encore::earlier::at
#define encore encore::earlier  // everything below is in a namespace of its own
#include "engine/table/PartyLand.cpp"
#include "engine/table/PartyLandRules.cpp"
#undef encore

namespace encore {
std::unique_ptr<Engine> makePartyLandEarlier(ByteView prg) { return std::make_unique<earlier::PartyLand>(prg); }
}  // namespace encore
