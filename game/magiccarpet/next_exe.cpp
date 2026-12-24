// NEXT: -Os
// NEXTDOSVAULT: Magic Carpet's tables.  The engine needs 61 constant tables and
// the classes' handler lists that are part of the game's program, so they are
// not in here: they are read from the player's own carpet.exe at the start.
//
// carpet.exe is a DOS/4GW program: a DOS extender, then the game as a Linear
// Executable (LE), in pages of 4 KB.  The addresses in gen/exe_tables.inc are
// those in memory, with the program at the base its header asks for.
//
// The LE's layout as in tools/mctools/lefile.py of the Magic Carpet port.
// GPL-3.0 or later
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
extern "C" {
#include "ngame.h"
}
#include "next_mc.h"
#include "gen/dispatch_tables.h"
#include "gen/exe_tables.inc"

DispatchClass g_dispatch_classes[MC_NUM_CLASSES];

namespace {

enum { kClassTable = 0x943da, kClassStride = 0x12, kParent = 0x943cc, kRecord = 14, kObjects = 16 };

uint8_t *_d;                    // the file
uint32_t _n, _le, _pages;       // its size; the LE header; the first page
uint32_t _pageSize, _pageCount, _lastSize;
struct { uint32_t size, base, first, count; } _obj[kObjects];
uint32_t _objects;
const char *_bad;

uint32_t u8(uint32_t at)  { if (at < _n) return _d[at]; _bad = "carpet.exe is cut short"; return 0; }
uint32_t u16(uint32_t at) { return u8(at) | u8(at + 1) << 8; }
uint32_t u32(uint32_t at) { return u16(at) | u16(at + 2) << 16; }

void put(uint8_t *to, uint32_t n, uint32_t at, uint32_t from, int bytes, uint32_t v)
{
	// (the part of the value that lies in what is asked for)
	for (int i = 0; i < bytes; i++, v >>= 8)
		if (at + i >= from && at + i < from + n) to[at + i - from] = v;
}
uint32_t got(const uint8_t *to, uint32_t n, uint32_t at, uint32_t from)
{
	uint32_t v = 0;
	for (int i = 0; i < 4; i++)
		if (at + i >= from && at + i < from + n) v |= (uint32_t)to[at + i - from] << (i * 8);
	return v;
}

// one page's fixups, those that touch to[0 .. n) = the memory from address `from` on
void fixups(uint32_t page, uint32_t base, uint8_t *to, uint32_t n, uint32_t from)
{
	const uint32_t index = _le + u32(_le + 0x68) + page * 4, recs = _le + u32(_le + 0x6C);
	uint32_t p = recs + u32(index);
	const uint32_t end = recs + u32(index + 4);
	while (p < end && !_bad) {
		const uint32_t src = u8(p), flags = u8(p + 1);
		uint32_t list = 0, one = 0;
		p += 2;
		if (src & 0x20) list = u8(p++);
		else { one = u16(p); p += 2; }
		if (flags & 3) { _bad = "carpet.exe has a fixup of an unknown kind"; return; }
		uint32_t obj;
		if (flags & 0x40) { obj = u16(p); p += 2; } else obj = u8(p++);
		const uint32_t kind = src & 15;
		uint32_t off = 0;
		if (kind != 2) {
			if (flags & 0x10) { off = u32(p); p += 4; } else { off = u16(p); p += 2; }
		}
		if (!obj || obj > _objects) { _bad = "carpet.exe has a fixup to nowhere"; return; }
		const uint32_t target = _obj[obj - 1].base + off;
		for (uint32_t k = 0, many = (src & 0x20) ? list : 1; k < many; k++) {
			const int16_t s = (int16_t)((src & 0x20) ? u16(p + k * 2) : one);   // (may begin on the page before)
			const uint32_t at = base + s;
			if (at + 4 <= from || at >= from + n) continue;
			switch (kind) {
			case 7: put(to, n, at, from, 4, (src & 0x10) ? got(to, n, at, from) + target : target); break;
			case 5: put(to, n, at, from, 2, target); break;
			case 6: put(to, n, at, from, 4, target); break;
			case 8: put(to, n, at, from, 4, target - (at + 4)); break;
			}
		}
		if (src & 0x20) p += list * 2;
	}
}

// n bytes of the program's memory from address `from` on
void image(uint32_t from, void *to_, uint32_t n)
{
	uint8_t *to = (uint8_t *)to_;
	memset(to, 0, n);
	const uint32_t map = _le + u32(_le + 0x48);
	for (int pass = 0; pass < 2; pass++)                     // (the bytes of all pages, then their fixups)
	for (uint32_t o = 0; o < _objects; o++) {
		if (from >= _obj[o].base + _obj[o].size || from + n <= _obj[o].base) continue;
		for (uint32_t k = 0; k < _obj[o].count; k++) {
			const uint32_t base = _obj[o].base + k * _pageSize, page = _obj[o].first - 1 + k;
			if (base >= from + n + 4 || base + _pageSize + 4 <= from) continue;
			if (pass) { fixups(page, base, to, n, from); continue; }
			const uint32_t e = map + page * 4;
			const uint32_t no = u8(e) << 16 | u8(e + 1) << 8 | u8(e + 2);
			const uint32_t at = _pages + (no - 1) * _pageSize;
			const uint32_t size = page == _pageCount - 1 ? _lastSize : _pageSize;
			for (uint32_t i = 0; i < size; i++)
				if (base + i >= from && base + i < from + n) to[base + i - from] = u8(at + i);
		}
	}
}
uint32_t image32(uint32_t at) { uint8_t b[4]; image(at, b, 4); return b[0] | b[1] << 8 | b[2] << 16 | (uint32_t)b[3] << 24; }

const char *header()
{
	for (_le = 0; _le + 0x88 < _n && memcmp(_d + _le, "LE\0\0", 4); _le++) ;
	if (_le + 0x88 >= _n) return "carpet.exe is not the DOS game's program";
	// the game's own small DOS header, which points at the LE: the pages are counted from there
	uint32_t mz = 0;
	for (uint32_t p = _le; p-- > 0; )
		if (_d[p] == 'M' && _d[p + 1] == 'Z' && p + 0x40 <= _n && u32(p + 0x3C) == _le - p) { mz = p; break; }
	_pageCount = u32(_le + 0x14);
	_pageSize = u32(_le + 0x28);
	_lastSize = u32(_le + 0x2C);
	_pages = mz + u32(_le + 0x80);
	_objects = u32(_le + 0x44);
	if (_pageSize != 4096 || !_objects || _objects > kObjects) return "carpet.exe is not the DOS game's program";
	const uint32_t table = _le + u32(_le + 0x40);
	for (uint32_t i = 0; i < _objects; i++) {
		_obj[i].size = u32(table + i * 24);
		_obj[i].base = u32(table + i * 24 + 4);
		_obj[i].first = u32(table + i * 24 + 12);
		_obj[i].count = u32(table + i * 24 + 16);
	}
	return _bad;
}

const DispatchRec *records(uint32_t at, int most, int *count)
{
	static uint8_t raw[(MC_MAX_TABLE_A + 1) * kRecord];
	*count = 0;
	if (!at) return nullptr;
	image(at, raw, (most + 1) * kRecord);
	auto w = [](const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; };
	int n = 0;
	while (n <= most && w(raw + n * kRecord) == kParent) n++;
	if (n > most) { _bad = "carpet.exe is another version of the game (its tables are longer)"; return nullptr; }
	if (!n) return nullptr;
	// (not from the heap: they would lie in the middle of it, behind the file)
	static DispatchRec all[640];
	static int used;
	if (used + n > 640) { _bad = "carpet.exe is another version of the game (its tables are longer)"; return nullptr; }
	DispatchRec *r = all + used;
	used += n;
	for (int i = 0; i < n; i++) {
		const uint8_t *p = raw + i * kRecord;
		r[i].index = (int16_t)(p[4] | p[5] << 8);
		r[i].handler = w(p + 6);
		r[i].enabled = w(p + 10);
		r[i].name = "";
	}
	*count = n;
	return r;
}

const char *load()
{
	const char *why = header();
	if (why) return why;
	int all = 0;
	for (int c = 0; c < MC_NUM_CLASSES && !_bad; c++) {
		DispatchClass &k = g_dispatch_classes[c];
		const uint32_t a = image32(kClassTable + c * kClassStride), b = image32(kClassTable + c * kClassStride + 4);
		k.a = records(a, MC_MAX_TABLE_A, &k.a_count);
		k.b = records(b, MC_MAX_TABLE_B, &k.b_count);
		all += k.a_count + k.b_count;
	}
	if (_bad) return _bad;
	if (all < 100) return "carpet.exe is another version of the game (its tables are elsewhere)";
	for (const auto &t : kTables) image(t.at, t.to, t.bytes);
	return _bad;
}

}  // namespace

const char *exe_tables_load(const char *path)
{
	const int h = ng_open(path, NG_RD);
	if (h < 0) return "carpet.exe is not in the game's folder";
	_n = ng_size(h);
	_d = (uint8_t *)malloc(_n);
	if (!_d) { ng_close(h); return "carpet.exe is too large"; }
	const char *why = ng_read(h, 0, _d, _n) == (int)_n ? load() : "carpet.exe could not be read";
	ng_close(h);
	free(_d);
	_d = 0;
	return why;
}
