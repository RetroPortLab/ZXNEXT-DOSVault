// NEXTDOSVAULT: Tomb Raider's memory.  OpenLara takes all it needs with new:
// first from the SRAM (the heap, newlib's malloc), and once that is down to
// what the C library and the sound keep needing, from the Pi's memory (64 MB
// behind a pool in the SRAM: game/lib/ngame.h).  The Pi's memory is handed
// out here: blocks with their size before and after them (to join a freed
// block to the free ones beside it), the free ones in lists by size.
//
// GPL-2.0 or later
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <stdio.h>
#include "next_tr.h"

extern "C" char __heap_start[], __heap_end[];

// ------------------------------------------------------------ the Pi's memory
namespace {

enum { kBins = 28, kMin = 32 };

struct Block {                      // a free block; a used one keeps only the sizes
	uint32_t size;                  // bytes, the two words included; bit 0: in use
	Block *prev, *next;             // in its bin
};

uint8_t *_base, *_end;              // the window
Block *_bin[kBins];
uint32_t _used, _most;

inline uint32_t &tail(Block *b) { return *(uint32_t *)((uint8_t *)b + (b->size & ~1u) - 4); }

int binOf(uint32_t n) {
	int b = 31 - __builtin_clz(n);
	return b >= kBins ? kBins - 1 : b;
}

void unlink(Block *b) {
	if (b->prev) b->prev->next = b->next; else _bin[binOf(b->size)] = b->next;
	if (b->next) b->next->prev = b->prev;
}

void put(Block *b, uint32_t size) {        // free, in its bin
	b->size = size;
	tail(b) = size;
	const int i = binOf(size);
	b->prev = 0;
	b->next = _bin[i];
	if (b->next) b->next->prev = b;
	_bin[i] = b;
}

}  // namespace

void tr_paged_reset(void *base, uint32_t bytes) {
	_base = (uint8_t *)base;
	_end = _base + bytes;
	memset(_bin, 0, sizeof(_bin));
	// a used word at each end, so that no block joins past them
	*(uint32_t *)_base = 1;
	*(uint32_t *)(_end - 4) = 1;
	put((Block *)(_base + 4), bytes - 8);
	_used = _most = 0;
}

bool tr_paged(const void *p) {
	return _base && (const uint8_t *)p >= _base && (const uint8_t *)p < _end;
}

void *tr_paged_alloc(uint32_t n) {
	if (!_base) return 0;
	uint32_t size = (n + 8 + 7) & ~7u;
	if (size < kMin) size = kMin;
	for (int i = binOf(size); i < kBins; i++) {
		for (Block *b = _bin[i]; b; b = b->next) {
			if (b->size < size) continue;
			unlink(b);
			const uint32_t rest = b->size - size;
			if (rest >= kMin) {
				put((Block *)((uint8_t *)b + size), rest);
			} else {
				size = b->size;
			}
			b->size = size | 1;
			tail(b) = size | 1;
			_used += size;
			if (_used > _most) _most = _used;
			return (uint8_t *)b + 4;
		}
	}
	return 0;
}

void tr_paged_free(void *p) {
	Block *b = (Block *)((uint8_t *)p - 4);
	uint32_t size = b->size & ~1u;
	_used -= size;
	// the one after
	Block *after = (Block *)((uint8_t *)b + size);
	if (!(after->size & 1)) {
		unlink(after);
		size += after->size;
	}
	// the one before
	const uint32_t before = *((uint32_t *)b - 1);
	if (!(before & 1)) {
		b = (Block *)((uint8_t *)b - before);
		unlink(b);
		size += before;
	}
	put(b, size);
}

uint32_t tr_paged_used(void) { return _used; }
uint32_t tr_paged_most(void) { return _most; }

// ------------------------------------------------------------ new and delete
// The SRAM's heap keeps this much for malloc's own users (the files, the
// sound's buffers) once the Pi's memory is there.
static const uint32_t kKeep = 256 * 1024;
static uint32_t _sramUsed;

uint32_t tr_sram_used(void) { return _sramUsed; }

void *tr_alloc(size_t n) {
	if (!n) n = 1;
	if (!_base || _sramUsed + n + kKeep < (uint32_t)(__heap_end - __heap_start)) {
		void *p = malloc(n);
		if (p) {
			_sramUsed += malloc_usable_size(p);
			return p;
		}
	}
	void *p = tr_paged_alloc(n);
	if (!p) {
		static char t[96];
		if (_base) {
			snprintf(t, sizeof(t), "Out of memory: %u KB asked, Pi %u KB used, SRAM %u KB", (unsigned)(n >> 10), (unsigned)(_used >> 10), (unsigned)(_sramUsed >> 10));
		} else {
			snprintf(t, sizeof(t), "Out of memory (%u KB asked): Tomb Raider needs the Pi memory pager (a Pi Zero on the Next)", (unsigned)(n >> 10));
		}
		ng_exit(t);
	}
	return p;
}

void tr_free(void *p) {
	if (!p) return;
	if (tr_paged(p)) {
		tr_paged_free(p);
	} else {
		_sramUsed -= malloc_usable_size(p);
		free(p);
	}
}

// (0.57) The level's texture pages (64 KB each) must be in the SRAM for the
// drawing unit to read them.  After the title screen the SRAM's heap is in
// pieces too small for them, so a block for them is set aside at the start.
static uint8_t *_tiles;
static uint32_t _tilesSize;
static bool _tilesUsed;

void tr_tiles_reserve(uint32_t n) {
	_tiles = (uint8_t *)memalign(64, n);
	if (_tiles) {
		_tilesSize = n;
		_sramUsed += malloc_usable_size(_tiles);
	}
}

void *tr_tiles_alloc(size_t n) {
	if (_tiles && !_tilesUsed && n <= _tilesSize) {
		_tilesUsed = true;
		return _tiles;
	}
	return tr_alloc(n);
}

void tr_tiles_free(void *p) {
	if (p && p == _tiles) {
		_tilesUsed = false;
	} else {
		tr_free(p);
	}
}

void *operator new(size_t n) { return tr_alloc(n); }
void *operator new[](size_t n) { return tr_alloc(n); }
void operator delete(void *p) noexcept { tr_free(p); }
void operator delete[](void *p) noexcept { tr_free(p); }
void operator delete(void *p, size_t) noexcept { tr_free(p); }
void operator delete[](void *p, size_t) noexcept { tr_free(p); }
