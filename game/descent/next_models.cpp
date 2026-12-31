// NEXTDOSVAULT: Descent's models, laid out again for this processor.  A model
// is a program (3d/interp.cpp) whose parts may begin at any even byte; its
// points are words, which the Next can read at multiples of four only.  Each
// part is copied to such a place and the jumps to it are put right.
// GPL-3.0 or later, with leave to be linked with the engine
#include "next_descent.h"
#ifdef BUILD_DESCENT2
#include "main_d2/polyobj.h"
#else
#include "main_d1/polyobj.h"
#endif
#include "misc/error.h"
#include "mem/mem.h"

static const uint8_t *from;
static uint8_t *to;
static uint32_t from_n, to_n, at;
static uint16_t *moved;                         // where each place of the old went, in pairs of bytes; 0xFFFF: nowhere yet

static inline int w(const uint8_t *p) { return (int16_t) (p[0] | p[1] << 8); }
static void put(uint32_t p, int v) { if (v < -32768 || v > 32767) Error("Model too large"); to[p] = v; to[p + 1] = v >> 8; }
static uint32_t part(uint32_t old)
{
	if (old >= from_n || old & 1) Error("Bad model");
	if (moved[old >> 1] != 0xFFFF) return moved[old >> 1] * 2;
	at = (at + 3) & ~3u;
	const uint32_t start = at;
	uint32_t p = old;
	for (;;) {
		const uint8_t *q = from + p;
		const int op = w(q), n = w(q + 2);
		uint32_t len;
		switch (op) {
		case 0: len = 2; break;
		case 1: len = 4 + n * 12; break;
		case 7: len = 8 + n * 12; break;
		case 2: len = 30 + ((n & ~1) + 1) * 2; break;
		case 3: len = 30 + ((n & ~1) + 1) * 2 + n * 12; break;
		case 4: len = 32; break;
		case 5: len = 36; break;
		case 6: len = 20; break;
		case 8: len = 4; break;
		default: Error("Bad model"); return 0;
		}
		if (p + len > from_n || at + len > to_n) Error("Bad model");
		memcpy(to + at, q, len);
		moved[p >> 1] = at >> 1;
		p += len; at += len;
		if (!op) break;
	}
	// the parts that it calls
	for (uint32_t o = old, a = start; w(from + o); ) {
		const uint8_t *q = from + o;
		const int op = w(q), n = w(q + 2);
		uint32_t len = 4;
		switch (op) {
		case 1: len = 4 + n * 12; break;
		case 7: len = 8 + n * 12; break;
		case 2: len = 30 + ((n & ~1) + 1) * 2; break;
		case 3: len = 30 + ((n & ~1) + 1) * 2 + n * 12; break;
		case 4: len = 32;
			put(a + 28, part(o + w(q + 28)) - a);
			put(a + 30, part(o + w(q + 30)) - a);
			break;
		case 5: len = 36; break;
		case 6: len = 20;
			put(a + 16, part(o + w(q + 16)) - a);
			break;
		}
		o += len; a += len;
	}
	return start;
}
void next_model(polymodel *pm)
{
	from = pm->model_data; from_n = pm->model_data_size;
	to_n = from_n + from_n / 8 + 64;
	uint8_t *all = (uint8_t *) malloc(to_n);
	moved = (uint16_t *) malloc((from_n / 2 + 1) * 2);
	if (!all || !moved) Error("Out of memory");
	memset(moved, 0xFF, (from_n / 2 + 1) * 2);
	to = all; at = 0;
	part(0);
	for (int i = 0; i < pm->n_models && i < MAX_SUBMODELS; i++) pm->submodel_ptrs[i] = part(pm->submodel_ptrs[i]);
	free(moved);
	mem_free(pm->model_data);
	pm->model_data = (uint8_t *) next_pi_alloc((at + 3) & ~3u);
	memcpy(pm->model_data, all, at);
	pm->model_data_size = at;
	free(all);
}
