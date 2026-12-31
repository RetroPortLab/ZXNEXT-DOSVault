#pragma once
// The two editions of Pinball Fantasies for DOS (added for NEXTDOSVAULT).
//
// The engine was written from the later one. In the earlier one, the disk release most people
// have, Billion Dollar Gameshow and Stones 'N Bones are the same to the byte, but Party Land
// and Speed Devils have a few instructions more or fewer, so that most things in them are some
// bytes further back or on. These say where, from the later edition's address.
#include <memory>

#include "core/Types.h"

namespace encore::edition {

constexpr u16 back(u16 a, int by) { return static_cast<u16>(a - by); }

constexpr u16 code1(u16 a) { return a < 0x2298 ? a : back(a, a < 0x70a0 ? 5 : 16); }
constexpr u16 data1(u16 a) {
  if (a < 0x230a) return a;
  if (a < 0x2312) return back(a, -1);
  return a < 0x4600 ? back(a, -2) : a;
}
constexpr u16 code2(u16 a) {
  if (a < 0x0021) return a;
  if (a < 0x099d) return back(a, 5);
  if (a < 0x09f0) return back(a, 4);
  if (a < 0x0a60) return back(a, 3);
  if (a < 0x0b08) return back(a, 7);
  if (a < 0x1ea0) return back(a, 22);
  if (a < 0x2784) return back(a, 26);
  return back(a, a < 0x6890 ? 30 : 16);
}
constexpr u16 data2(u16 a) { return a < 0x0072 || a >= 0x2100 ? a : back(a, 1); }

}  // namespace encore::edition

namespace encore {
class Engine;
/// The two tables' rules for the earlier edition.
std::unique_ptr<Engine> makePartyLandEarlier(ByteView prg);
std::unique_ptr<Engine> makeSpeedDevilsEarlier(ByteView prg);
/// Whether a TABLE1.PRG or TABLE2.PRG (table 0 or 1) is the earlier edition's.
bool isEarlierEdition(ByteView prg, int table);
}  // namespace encore

#ifndef NEXT_EARLIER_EDITION
// What the lists of names (Names.inc, PartyLand.h, SpeedDevils.h) put round each address: a
// table's rules are compiled once for each edition.
#define NEXT_CODE(a) (a)
#define NEXT_DATA(a) (a)
#define NEXT_VALUE(a) (a)
#endif
