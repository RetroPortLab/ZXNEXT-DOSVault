// NEXTDOSVAULT: Pinball Fantasies (Digital Illusions / 21st Century Entertainment,
// 1994, for DOS), by Pinball Fantasies Encore's engine: the tables' programs written
// again as C++ (github.com/pedrocatalao/pinball-fantasies-encore at cf54291).  The
// player's own files are needed: INTRO.PRG, TABLE1-4.PRG and .MOD, and the MODs of
// the menu.  The start, the memory, the files and the interrupts.
//
// Arguments for tests (arg=...): table=1..4 starts there, seed=N, perf=1
// GPL-3.0 or later
#include "next_pinball.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

static char dir[64] = "/nextdosvault/pinball/fantasies", saves[96];
int next_perf;
Settings settings = { 1, 0, 1, 0, 0, 0 };
Score best[4][4];
uint8_t screen[320 * 200] __attribute__((aligned(16)));
MusicDriver *next_music;

// ------------------------------------------------------------ C++ without its library
extern "C" {
void __cxa_pure_virtual() { ng_exit("pure virtual"); }
int __cxa_atexit(void (*)(void *), void *, void *) { return 0; }
void *__dso_handle;
__attribute__((used)) void abort(void) { ng_exit("abort"); }
extern char __heap_start[], __heap_end[];
}
void operator delete(void *) noexcept {}
void operator delete(void *, size_t) noexcept {}
[[noreturn]] void next_fail(const char *why) { ng_log(why); ng_exit(why); }
void next_logf(const char *format, ...)
{
	static char t[160];
	va_list a;
	va_start(a, format);
	vsnprintf(t, sizeof t, format, a);
	va_end(a);
	ng_log(t);
}

// ------------------------------------------------------------ memory: taken in turn, given back all at once
static uint8_t *heap;
void *next_alloc(size_t n)
{
	n = (n + 15) & ~15u;
	if (n > (size_t)((uint8_t *)__heap_end - heap)) next_fail("no memory left");
	uint8_t *p = heap;
	heap += n;
	memset(p, 0, n);
	return p;
}
void *next_mark() { return heap; }
void next_release(void *mark) { heap = (uint8_t *)mark; }

// ------------------------------------------------------------ files
File next_load(const char *name, uint32_t spare)
{
	static char t[128];
	snprintf(t, sizeof t, "%s/%s", dir, name);
	int h = ng_open(t, NG_RD);
	if (h < 0) {
		static char why[64];
		snprintf(why, sizeof why, "%s is missing", name);
		next_fail(why);
	}
	File f;
	f.size = ng_size(h);
	f.data = (uint8_t *)next_alloc(f.size + spare);
	if (ng_read(h, 0, f.data, f.size) != (int)f.size) next_fail("a file could not be read");
	ng_close(h);
	return f;
}
static bool small_file(const char *folder, const char *name, void *to, uint32_t n, bool write)
{
	char t[128];
	snprintf(t, sizeof t, "%s/%s", folder, name);
	int h = ng_open(t, write ? NG_WR : NG_RD);
	if (h < 0) return false;
	bool ok = write ? ng_write(h, 0, to, n) == (int)n : ng_size(h) == (int)n && ng_read(h, 0, to, n) == (int)n;
	ng_close(h);
	return ok;
}
void next_save_settings() { if (!small_file(saves, "pinball.cfg", &settings, 6, true)) ng_log("the options could not be saved"); }
void next_save_best(int table)
{
	char t[16];
	snprintf(t, sizeof t, "table%d.hi", table + 1);
	if (!small_file(saves, t, best[table], 64, true)) ng_log("the best scores could not be saved");
}
static void read_saves()
{
	static const char names[] = "TSPICEANYJ LTSPJ LICEANYTSPANYJ LICETSPICEANYJ L";
	static const uint32_t scores[4][4] = { { 50000000, 25000000, 10000000, 5000000 }, { 100000000, 50000000, 25000000, 10000000 },
		{ 50000000, 25000000, 10000000, 5000000 }, { 100000000, 50000000, 25000000, 10000000 } };
	for (int t = 0; t < 4; t++) {
		char n[16];
		snprintf(n, sizeof n, "table%d.hi", t + 1);
		Score s[4];
		if (small_file(saves, n, s, 64, false) || small_file(dir, n, s, 64, false)) { memcpy(best[t], s, 64); continue; }
		for (int i = 0; i < 4; i++) {
			uint32_t v = scores[t][i];
			for (int d = 11; d >= 0; d--, v /= 10) best[t][i].digits[d] = v % 10;
			memcpy(best[t][i].name, names + (t * 4 + i) * 3, 3);
		}
	}
	Settings s;                                          // (not the game folder's: some disc copies come with the music off)
	if (small_file(saves, "pinball.cfg", &s, 6, false)) {
		if (s.angle > 2) s.angle = 0;
		if (s.scrolling > 2) s.scrolling = 1;
		settings = s;
	}
}

// ------------------------------------------------------------ keys
bool next_key(int &code, bool &down)
{
	ng_event ev;
	while (ng_event_get(&ev))
		if (ev.type == NG_EV_KEY) { code = ev.code & 0xFF; down = ev.down; return true; }
	return false;
}

// ------------------------------------------------------------ sound
static void irq(uint32_t cause)
{
	static int l[MusicDriver::kChunk], r[MusicDriver::kChunk];
	if (cause == 7) { NG_TIMER_ACK = 1; return; }
	if (next_music) next_music->render(l, r);
	else for (int i = 0; i < MusicDriver::kChunk; i++) l[i] = r[i] = 0;
	for (int i = 0; i < MusicDriver::kChunk; i++) {
		int a = l[i] >> 6, b = r[i] >> 6;
		a = a > 32767 ? 32767 : a < -32768 ? -32768 : a;
		b = b > 32767 ? 32767 : b < -32768 ? -32768 : b;
		ng_pcm(a, b);
	}
}

const char *next_option(const char *key)
{
	const char *a;
	size_t k = strlen(key);
	for (int i = 0; (a = ng_arg("arg", i)); i++) if (!strncmp(a, key, k) && a[k] == '=') return a + k + 1;
	return nullptr;
}

int main()
{
	heap = (uint8_t *)(((uintptr_t)__heap_start + 15) & ~15u);
	const char *a = ng_arg("data", 0);
	if (a) {
		snprintf(dir, sizeof dir, "%s", a);
		char *s = strrchr(dir, '/');
		if (s) *s = 0;
	}
	a = ng_arg("saves", 0);
	snprintf(saves, sizeof saves, "%s", a ? a : dir);
	next_perf = next_option("perf") != nullptr;
	read_saves();
	ng_pcm_rate(MusicDriver::kRate);
	ng_irq = irq;
	__asm__ volatile("csrw 0xBC0, %0" :: "r"(1));       // of the outside ones, the sound's
	ng_irq_on(1 << 11);
	NG_PCM_LOW = 384;                                   // kept waiting: 12 to 16 ms
	const char *t = next_option("table");
	int table = t ? *t - '1' : -1;
	if (table >= 0) next_play(table & 3);
	for (;;) {
		table = next_menu(table < 0 ? 0 : table);
		if (table < 0) ng_exit(nullptr);
		next_play(table);
	}
}
