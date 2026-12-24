// NEXTDOSVAULT: a place of its own for The Dig's large resources.
//
// Its rooms, screens and costumes (up to 270 KB each) come and go among thousands
// of small things that stay, and after a few rooms the free memory was all there
// but in pieces.  So the large ones live here, the two screens from the top down,
// the rest from the bottom up, and malloc() has the memory below.  When malloc()
// has no room, this place helps out, and then the resources that were not used for
// the longest time go.
//
// GPL-3.0-or-later.  Tyke, Retro Port Lab

#include "scumm/scumm.h"
#include "scumm/resource.h"
#include <malloc.h>

extern "C" void *__real_malloc(size_t);
extern "C" void __real_free(void *);
extern "C" void *__real_realloc(void *, size_t);

namespace Scumm {

struct ArenaBlock {
	uint32 size;                           // (with this header; bit 0: in use)
	uint32 before;                         // the size of the block below
};

static byte *arena, *arenaEnd;
static const uint32 H = sizeof(ArenaBlock);

static inline ArenaBlock *at(byte *p) { return (ArenaBlock *)p; }
static inline byte *next(byte *p) { return p + (at(p)->size & ~1); }

bool nextArenaMake(uint32 size) {
	size &= ~7;
	if (arena || !(arena = (byte *)__real_malloc(size)))
		return arena != nullptr;
	arenaEnd = arena + size;
	at(arena)->size = size;
	at(arena)->before = 0;
	return true;
}

bool nextArenaHas(const void *p) {
	return arena && (const byte *)p >= arena && (const byte *)p < arenaEnd;
}

void nextArenaFree(uint32 *free, uint32 *largest) {
	*free = *largest = 0;
	for (byte *p = arena; p < arenaEnd; p = next(p)) {
		if (!(at(p)->size & 1)) {
			*free += at(p)->size;
			*largest = MAX<uint32>(*largest, at(p)->size);
		}
	}
}

void *nextArenaAlloc(uint32 size, bool top) {
	if (!arena)
		return nullptr;
	size = (size + H + 7) & ~7;
	byte *found = nullptr;
	for (byte *p = arena; p < arenaEnd; p = next(p)) {
		if (!(at(p)->size & 1) && at(p)->size >= size) {
			found = p;
			if (!top)
				break;
		}
	}
	if (!found)
		return nullptr;
	const uint32 rest = at(found)->size - size;
	if (rest >= 64) {                      // the free part stays on the other side
		byte *const upper = found + (top ? rest : size);
		at(found)->size = top ? rest : size;
		at(upper)->size = top ? size : rest;
		at(upper)->before = at(found)->size;
		if (next(upper) < arenaEnd)
			at(next(upper))->before = at(upper)->size;
		if (top)
			found = upper;
	}
	at(found)->size |= 1;
	return found + H;
}

// Moves the blocks down over the free places below them, but for those that moved()
// refuses.  Only when nobody has an address in them: see initVirtScreen()
void nextArenaPack(bool (*moved)(byte *from, byte *to)) {
	uint32 before = 0;
	for (byte *p = arena; p < arenaEnd; before = at(p)->size & ~1, p = next(p)) {
		if (at(p)->size & 1)
			continue;
		const uint32 hole = at(p)->size;
		byte *const n = p + hole;
		if (n >= arenaEnd)
			break;
		if (!moved(n + H, p + H))      // (n is in use: free blocks don't touch)
			continue;
		const uint32 size = at(n)->size & ~1;
		memmove(p, n, size);
		at(p)->before = before;
		byte *const f = p + size;
		at(f)->size = hole;
		at(f)->before = size;
		byte *const m = f + hole;
		if (m < arenaEnd) {
			if (!(at(m)->size & 1)) {
				at(f)->size += at(m)->size;
				if (next(f) < arenaEnd)
					at(next(f))->before = at(f)->size;
			} else
				at(m)->before = hole;
		}
	}
}

static void arenaFree(void *mem) {
	byte *p = (byte *)mem - H;
	assert(at(p)->size & 1);
	at(p)->size &= ~1;
	byte *n = next(p);
	if (n < arenaEnd && !(at(n)->size & 1))
		at(p)->size += at(n)->size;
	if (p > arena) {
		byte *const b = p - (at(p)->before);
		if (!(at(b)->size & 1)) {
			at(b)->size += at(p)->size;
			p = b;
		}
	}
	n = next(p);
	if (n < arenaEnd)
		at(n)->before = at(p)->size;
}

} // End of namespace Scumm

using namespace Scumm;

#ifdef NEXT_REBEL
namespace Scumm { bool nextDropPictures(); }
#endif

extern "C" void *__wrap_malloc(size_t size) {
	void *p = __real_malloc(size);
#ifdef NEXT_REBEL
	if (!p && Scumm::nextDropPictures())
		p = __real_malloc(size);
#endif
	while (!p && arena) {
		p = nextArenaAlloc(size, false);
		if (!p && !g_scumm->_res->expireOldest())
			break;
		if (!p)
			p = __real_malloc(size);
	}
	return p;
}

extern "C" void __wrap_free(void *p) {
	if (nextArenaHas(p))
		arenaFree(p);
	else
		__real_free(p);
}

extern "C" void *__wrap_realloc(void *p, size_t size) {
	if (!p)
		return malloc(size);
	if (!nextArenaHas(p)) {
		void *q = __real_realloc(p, size);
		if (q || !size || !arena)
			return q;
	}
	void *q = malloc(size);
	if (q) {
		const size_t old = nextArenaHas(p) ? (at((byte *)p - H)->size & ~1) - H : malloc_usable_size(p);
		memcpy(q, p, MIN(size, old));
		free(p);
	}
	return q;
}

extern "C" void *__wrap_calloc(size_t n, size_t size) {
	void *p = malloc(n * size);
	if (p)
		memset(p, 0, n * size);
	return p;
}
