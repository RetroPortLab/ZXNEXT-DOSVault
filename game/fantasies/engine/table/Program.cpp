#include "engine/table/Program.h"

#include <algorithm>
#include <cstdio>

// NEXTDOSVAULT: the maps are plain lists in the program, laid out into tables by
// address for the one table that is played.

namespace encore {
namespace {

struct Row {
  u16 a, to[3];
};
struct Run {
  u16 table, first, last, to;
};
#define ENCORE_MAP_DATA(a, b, c, d)
#define ENCORE_MAP_CODE_DATA(a, b, c, d)
#define ENCORE_MAP_INDEXED(a, b, c, d)
#define ENCORE_MAP_VALUE(a, b, c, d)
#define ENCORE_MAP_TARGET(a, b, c, d)
#define ENCORE_MAP_CODE(t, a, b, to)
#undef ENCORE_MAP_DATA
#define ENCORE_MAP_DATA(a, b, c, d) {a, {b, c, d}},
constexpr Row kData[] = {
#include "engine/table/Maps.inc"
};
#undef ENCORE_MAP_DATA
#define ENCORE_MAP_DATA(a, b, c, d)
#undef ENCORE_MAP_CODE_DATA
#define ENCORE_MAP_CODE_DATA(a, b, c, d) {a, {b, c, d}},
constexpr Row kCodeData[] = {
#include "engine/table/Maps.inc"
};
#undef ENCORE_MAP_CODE_DATA
#define ENCORE_MAP_CODE_DATA(a, b, c, d)
#undef ENCORE_MAP_INDEXED
#define ENCORE_MAP_INDEXED(a, b, c, d) {a, {b, c, d}},
constexpr Row kIndexed[] = {
#include "engine/table/Maps.inc"
};
#undef ENCORE_MAP_INDEXED
#define ENCORE_MAP_INDEXED(a, b, c, d)
#undef ENCORE_MAP_VALUE
#define ENCORE_MAP_VALUE(a, b, c, d) {a, {b, c, d}},
constexpr Row kValue[] = {
#include "engine/table/Maps.inc"
};
#undef ENCORE_MAP_VALUE
#define ENCORE_MAP_VALUE(a, b, c, d)
#undef ENCORE_MAP_TARGET
#define ENCORE_MAP_TARGET(a, b, c, d) {a, {b, c, d}},
constexpr Row kTarget[] = {
#include "engine/table/Maps.inc"
};
#undef ENCORE_MAP_TARGET
#define ENCORE_MAP_TARGET(a, b, c, d)
#undef ENCORE_MAP_CODE
#define ENCORE_MAP_CODE(t, a, b, to) {t, a, b, to},
constexpr Run kCode[] = {
#include "engine/table/Maps.inc"
};

/// The segments of each program's listing: code, data.
constexpr u16 kCodeSegment = 0x0010;
constexpr u16 kSpeedDevilsEntry = 0x279a;
constexpr u16 kDataSegments[4] = {0x19b5, 0x18cf, 0x1896, 0x164d};

}  // namespace

void Program::lost(const char* what, u16 a) const {
  static char b[96];
  snprintf(b, sizeof b, "table %d: no place known for %s %04x", table_ + 1, what, a);
  throwDataError(b);
}

bool isEarlierEdition(ByteView prg, int table) {
  if (table < 0 || table > 1 || prg.size() < 0x200u) return false;
  // the program's entry, "mov bp, ds; mov ah, 4a", is some bytes sooner in the earlier edition
  const std::size_t entry = std::size_t{rd16le(prg, mz::headerParagraphs)} * 16u + kCodeSegment * 16u +
                            (table == 0 ? edition::code1(at::entry) : edition::code2(kSpeedDevilsEntry));
  return entry + 3 < prg.size() && prg[entry] == 0x8c && prg[entry + 1] == 0xdd && prg[entry + 2] == 0xb4 && prg[entry + 3] == 0x4a;
}

// NEXTDOSVAULT: the program stays where it was read: `prg` has 64 KB of zeros after it.
Program::Program(ByteView prg, int table) : table_(table & 3), ds_(0x10000, 0), cs_(0x10000, 0) {
  if (prg.size() < 0x200u || prg[0] != 'M' || prg[1] != 'Z') throwDataError("not a table program");
  const std::size_t header = std::size_t{rd16le(prg, mz::headerParagraphs)} * 16u;
  earlier_ = isEarlierEdition(prg, table_);
  same_ = table_ == 0 && !earlier_;
  dataSegment_ = static_cast<u16>(kDataSegments[table_] - (earlier_ ? 1 : 0));
  image_.adopt(const_cast<u8*>(prg.data()) + header, prg.size() - header + 0x10000u);
  // As DOS does on loading: every segment value the program carries gets the load segment added.
  const std::size_t relocations = rd16le(prg, mz::relocations), table0 = rd16le(prg, mz::relocationTable);
  for (std::size_t i = 0; i < relocations; ++i) {
    const std::size_t at = std::size_t{rd16le(prg, table0 + i * 4u + 2)} * 16u + rd16le(prg, table0 + i * 4u);
    if (at + 1 >= image_.size()) continue;
    const u16 v = static_cast<u16>((image_[at] | (image_[at + 1] << 8)) + kLoadSegment);
    image_[at] = static_cast<u8>(v);
    image_[at + 1] = static_cast<u8>(v >> 8);
  }
  auto segment = [&](u16 seg, std::vector<u8>& into) {
    const std::size_t from = std::size_t{seg} * 16u;
    if (from >= image_.size()) throwDataError("table program too short");
    const std::size_t n = std::min<std::size_t>(0x10000, image_.size() - from);
    memcpy(into.data(), image_.data() + from, n);
  };
  segment(kCodeSegment, cs_);
  segment(dataSegment_, ds_);
  routines_.resize(kRoutines);
  if (!same_) makeMaps();
}

void Program::makeMaps() {
  dataMap_.assign(0x10000, kNone);
  codeDataMap_.assign(0x10000, kNone);
  codeMap_.assign(0x10000, kNone);
  if (table_ == 0) {
    for (u32 a = 0; a < kNone; ++a) {
      dataMap_[a] = ownData(static_cast<u16>(a));
      codeDataMap_[a] = codeMap_[a] = ownCode(static_cast<u16>(a));
    }
    return;
  }
  const u32 t = static_cast<u32>(table_ - 1);
  // (the first of the lists that has an address counts, so they go in from the last to it)
  // as a place by itself, then as a table's address used with a register, then as a number
  for (const Row& r : kValue)
    if (r.to[t] != kNone) {
      dataMap_[r.a] = ownData(r.to[t]);
      codeDataMap_[r.a] = codeMap_[r.a] = ownCode(r.to[t]);
    }
  for (const Row& r : kIndexed) if (r.to[t] != kNone) dataMap_[r.a] = ownData(r.to[t]);
  for (const Row& r : kData) if (r.to[t] != kNone) dataMap_[r.a] = ownData(r.to[t]);
  for (const Row& r : kCodeData) if (r.to[t] != kNone) codeDataMap_[r.a] = ownCode(r.to[t]);
  // not among the instructions that line up: one of the table's own routines, which the
  // engine calls or jumps to from an instruction that does; or one kept as a pointer, which
  // an instruction that lines up carries as a number
  for (const Row& r : kTarget) if (r.to[t] != kNone) codeMap_[r.a] = ownCode(r.to[t]);
  for (u32 i = std::size(kCode); i-- > 0;) {
    const Run& r = kCode[i];
    if (r.table != t + 1) continue;
    for (u32 a = r.first; a <= r.last; ++a) codeMap_[a] = ownCode(static_cast<u16>(r.to + (a - r.first)));
  }
}

u16 Program::laterData(u16 a) const {
  if (table_ == 0) return a;
  const u32 t = static_cast<u32>(table_ - 1);
  for (const Row& r : kData) if (r.a == a && r.to[t] != kNone) return r.to[t];
  for (const Row& r : kIndexed) if (r.a == a && r.to[t] != kNone) return r.to[t];
  for (const Row& r : kValue) if (r.a == a && r.to[t] != kNone) return r.to[t];
  lost("data", a);
}

u16 Program::findSegment(u16 segment) const {
  if (table_ == 0) return static_cast<u16>(segment + kLoadSegment - (earlier_ ? 1 : 0));
  for (const Row& r : kValue)
    if (r.a == segment && r.to[table_ - 1] != kNone) return static_cast<u16>(r.to[table_ - 1] + kLoadSegment - (earlier_ ? 1 : 0));
  lost("segment", segment);
}

bool Program::has(u16 a) const { return same_ || codeMap_[a] != kNone; }

void Program::bind(u16 a, std::function<void()> fn) { bindNative(F(a), std::move(fn)); }

void Program::bindNative(u16 native, std::function<void()> fn) {
  Routine& r = routine(native);
  if (!r.fn && ++bound_ > kRoutines * 3 / 4) throwDataError("too many routines");
  r.native = native;
  r.fn = std::move(fn);
}

void Program::call(u16 native) {
  const Routine& r = routine(native);
  if (!r.fn) {
    static char b[80];
    snprintf(b, sizeof b, "table %d: the routine at %04x is not written yet", table_ + 1, native);
    throwDataError(b);
  }
  r.fn();
}

}  // namespace encore
