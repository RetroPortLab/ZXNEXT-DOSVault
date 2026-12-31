// NEXTDOSVAULT: Descent (1995) and Descent 2 (1996): the start and the memory.
// The engine is Parallax Software's source release as kept close to the
// originals by Chocolate Descent (github.com/InsanityBringer/ChocolateDescent
// at 03cfb6e; engine/, changes marked NEXTVAULT or NEXTDOSVAULT), playing the
// files of the DOS games at 320 x 200.  Both games are made from this folder:
// game/descent2 only has the lists of what goes into the second.  Around it:
//   next_files.cpp   the card               next_video.cpp   picture, timer
//   next_draw.cpp    the drawing unit       next_input.cpp   keys, mouse
//   next_sound.cpp   mixer, interrupts      next_music.cpp   HMP songs
//
// Memory: the games wanted 8 MB.  Everything of 24 KB and more that the engine
// allocates (the packed pictures, the sounds, a song) and its large tables
// that a level seldom needs (NEXT_IN_PI) are in the Pi Zero, by the core's
// pager; the rest is in the SRAM.
//
// Arguments for tests: next_test.cpp; arg= the game's own command line; log=1
// shows what the engine prints.
// Parallax Software's licence for the engine: not for sale, nor for any use
// that brings in money.  This file: GPL-3.0 or later, with leave to be linked
// with it.
#include "next_descent.h"
#include "platform/timer.h"
#include "platform/disk.h"
#include <malloc.h>
#include <stdarg.h>

#ifdef BUILD_DESCENT2
#define NAME "Descent 2"
char next_dir[64] = "/nextdosvault/descent2", next_saves[96];
#else
#define NAME "Descent"
char next_dir[64] = "/nextdosvault/descent", next_saves[96];
#endif
int D_DescentMain(int argc, const char **argv);         // main_d1/inferno.cpp, main_d2/inferno.cpp

// ------------------------------------------------------------ C++ without its library
extern "C" void __cxa_pure_virtual() { ng_exit("pure virtual"); }
extern "C" int __cxa_atexit(void (*)(void *), void *, void *) { return 0; }
void *__dso_handle;
extern "C" __attribute__((used)) void abort(void) { ng_exit("abort"); }
void next_logf(const char *format, ...)
{
	static char t[160];
	va_list a;
	va_start(a, format);
	vsnprintf(t, sizeof(t), format, a);
	va_end(a);
	ng_log(t);
}

// ------------------------------------------------------------ the Pi's memory
// blocks in order of address, whole pages each
extern "C" char __paged_end[], __heap_end[];
extern "C" void *_sbrk(ptrdiff_t n);
extern "C" void *__real_malloc(size_t n);
extern "C" void *__real_calloc(size_t n, size_t k);
extern "C" void *__real_realloc(void *p, size_t n);
extern "C" void __real_free(void *p);
enum { PAGE = 4096, BLOCKS = 600, LARGE = 24 * 1024 };
static struct { uint32_t at, n; } block[BLOCKS];
static int blocks;
static void *pi_alloc(size_t n)
{
	const uint32_t want = (n + PAGE - 1) & ~(PAGE - 1);
	uint32_t at = ((uint32_t) __paged_end + PAGE - 1) & ~(PAGE - 1);
	int i;
	for (i = 0; i < blocks && block[i].at - at < want; i++) at = block[i].at + block[i].n;
	if (blocks == BLOCKS || at + want > (uint32_t) NG_PAGED + NG_PAGED_MB * 1024 * 1024) return nullptr;
	memmove(&block[i + 1], &block[i], (blocks++ - i) * sizeof(block[0]));
	block[i].at = at; block[i].n = want;
	return (void *) at;
}
static int pi_block(const void *p) { for (int i = 0; i < blocks; i++) if (block[i].at == (uint32_t) p) return i; return -1; }
void *next_pi_alloc(size_t n)
{
	void *p = pi_alloc(n);
	if (!p) ng_exit("No room in the Pi's memory");
	return p;
}
extern "C" void *__wrap_malloc(size_t n)
{
	void *p = n >= LARGE ? nullptr : __real_malloc(n ? n : 1);
	return p ? p : pi_alloc(n);
}
extern "C" void __wrap_free(void *p)
{
	if (!next_in_pi(p)) { __real_free(p); return; }
	const int i = pi_block(p);
	if (i >= 0) memmove(&block[i], &block[i + 1], (--blocks - i) * sizeof(block[0]));
}
extern "C" void *__wrap_calloc(size_t n, size_t k)
{
	void *p = __wrap_malloc(n * k);
	if (p) memset(p, 0, n * k);
	return p;
}
extern "C" void *__wrap_realloc(void *p, size_t n)
{
	if (!p) return __wrap_malloc(n);
	const uint32_t had = next_in_pi(p) ? block[pi_block(p)].n : malloc_usable_size(p);
	if (!next_in_pi(p) && n < LARGE) if (void *q = __real_realloc(p, n)) return q;
	void *q = __wrap_malloc(n);
	if (q) { memcpy(q, p, had < n ? had : n); __wrap_free(p); }
	return q;
}
void *next_sram_alloc(size_t n)
{
	void *p = memalign(32, n);
	if (!p) { next_logf("no memory for %u bytes", (unsigned) n); ng_exit(NAME " needs more memory than there is"); }
	return p;
}
void *operator new(size_t n) { return malloc(n); }
void *operator new[](size_t n) { return malloc(n); }
void operator delete(void *p) noexcept { free(p); }
void operator delete[](void *p) noexcept { free(p); }
void operator delete(void *p, size_t) noexcept { free(p); }
void operator delete[](void *p, size_t) noexcept { free(p); }

#include <sys/time.h>
// (the Next has no calendar for a game: this only starts the game's dice)
extern "C" int _gettimeofday(struct timeval *t, void *) { t->tv_sec = 820454400 + NG_MS / 1000; t->tv_usec = NG_US % 1000000; return 0; }

extern "C" void (*__init_array_start[])(void), (*__init_array_end[])(void);

// ------------------------------------------------------------ the start
static void check_files(void)                   // (the engine itself would stop with less to say)
{
#ifdef BUILD_DESCENT2
	static const char *const need[] = { "descent2.hog", "descent2.ham", "descent2.s11", "groupa.pig", "water.pig", "fire.pig", "ice.pig", "alien1.pig", "alien2.pig" };
#else
	static const char *const need[] = { "descent.hog", "descent.pig" };
#endif
	static char t[96];
	for (const char *n : need) {
		snprintf(t, sizeof(t), "%s/%s", next_dir, n);
		const int h = ng_open(t, NG_RD);
		if (h >= 0) { ng_close(h); continue; }
		snprintf(t, sizeof(t), "%s is missing from the game's folder", n);
		ng_exit(t);
	}
}

int main(int, char **)
{
	const char *a, *chosen = nullptr;
	if ((a = ng_arg("data", 0))) {
		snprintf(next_dir, sizeof(next_dir), "%s", a);
		char *s = strrchr(next_dir, '/');
		if (s) *s = 0;
	}
	// (the menu's saves= ends with the data file's name; both games' saves folders are their own already)
	if ((a = ng_arg("saves", 0)) && strrchr(a, '/')) snprintf(next_saves, sizeof(next_saves), "%.*s", (int) (strrchr(a, '/') - a), a);
	else snprintf(next_saves, sizeof(next_saves), "%s/saves", next_dir);
	if (next_saves[0] && next_saves[strlen(next_saves) - 1] == '/') next_saves[strlen(next_saves) - 1] = 0;
	chosen = ng_arg("addon", 0);
	next_test_on = ng_arg("level", 0) || ng_arg("demo", 0);
	if (ng_arg("perf", 0)) next_perf = 3;

	check_files();
	enum { SETS = NEXT_SETS };
	void *pool = memalign(SETS * 16384, SETS * 16384);
	if (!pool) ng_exit("No room for the Pi's pages");
	if (!ng_pager_on(pool, SETS)) ng_exit(NAME " needs the Next's Pi Zero");

	for (void (**f)(void) = __init_array_start; f < __init_array_end; ++f) (*f)();
	next_files_start(chosen);
	timer_init();
	next_interrupts_start();

	static const char *argv[12] = { "descent" };
	int argc = 1;
	while (argc < 11 && (a = ng_arg("arg", argc - 1))) argv[argc++] = a;
	D_DescentMain(argc, argv);
	next_logf("memory: %d KB never used", (int) (__heap_end - (char *) _sbrk(0)) >> 10);
	ng_exit(nullptr);
}
