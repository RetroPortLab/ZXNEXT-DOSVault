// NEXTDOSVAULT: Command & Conquer (Tiberian Dawn, 1995): the start, the memory
// and the files.  The game is EA's own source release as made portable by
// Vanilla Conquer (github.com/TheAssemblyArmada/Vanilla-Conquer at 9103a8e;
// common/ and td/, changes marked NEXTVAULT or NEXTDOSVAULT), playing the
// files of the 1995 DOS CDs at 320 x 200.  Around it:
//   next_video.cpp   picture, pointer       next_input.cpp   keys, mouse, pad
//   next_sound.cpp   mixer, interrupts      shadow/          small headers
//
// The files, in the game's folder on the card: CONQUER.MIX and the others of a
// CD, and in gdi/ and nod/ what is different on the two CDs: GENERAL.MIX and
// MOVIES.MIX.
//
// Memory: the game wanted 8 MB.  The CD's packs that it keeps in memory
// (pictures, sounds) and its store of unpacked pictures go to the Pi Zero, by
// the core's pager; the rest is in the SRAM.
//
// Arguments for tests: next_test.cpp; perf=1 the speed line, arg= the game's own
// command line.
// GPL-3.0 or later, with EA's additional terms (LICENSE-GPL3.txt)
#include "next_cnc.h"
#include "next_game.h"                          // (td/, or ../redalert/ra/: what is different between the two games)
#include "common/paths.h"
#include "common/file.h"
#include <chrono>
#include <errno.h>
#include <malloc.h>
#include <new>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/time.h>

char next_dir[64] = NEXT_GAME_DIR, next_saves[96];

// ------------------------------------------------------------ C++ without its library
extern "C" void __cxa_pure_virtual() { ng_exit("pure virtual"); }
extern "C" int __cxa_atexit(void (*)(void *), void *, void *) { return 0; }
void *__dso_handle;
extern "C" __attribute__((used)) void abort(void) { ng_exit("abort"); }
extern "C" __attribute__((used)) void __assert_func(const char *file, int line, const char *func, const char *what)
{
	static char t[140];
	const char *f = strrchr(file, '/');
	snprintf(t, sizeof(t), "%s line %d: %s", f ? f + 1 : file, line, what);
	ng_exit(t);
}
void next_logf(const char *format, ...)
{
	static char t[160];
	va_list a;
	va_start(a, format);
	vsnprintf(t, sizeof(t), format, a);
	va_end(a);
	ng_log(t);
}
extern "C" char __heap_end[];
extern "C" void *_sbrk(ptrdiff_t n);
// large blocks (animations, pictures) go to the Pi rather than take the last
// of the SRAM, which the many small ones need
void *next_malloc(size_t n)
{
	enum { LARGE = 16 * 1024, KEEP = NEXT_KEEP_KB * 1024 };
	if (n >= LARGE && __heap_end - (char *) _sbrk(0) + mallinfo().keepcost < n + KEEP) {
		void *p = next_paged_alloc(n);
		if (p) return p;
	}
	return malloc(n ? n : 1);
}
void next_free(void *p) { if (next_is_paged(p)) next_paged_free(p); else free(p); }
static void *allocate(size_t n)
{
	void *p = next_malloc(n);
	if (!p) {
		next_logf("no memory for %u bytes", (unsigned) n);
		ng_exit("The game needs more memory than there is");
	}
	if (!next_is_paged(p) || n < 400000) memset(p, 0, n);	/* the same on every machine: games over the network depend on it */
	return p;
}
void *operator new(size_t n) { return allocate(n); }
void *operator new[](size_t n) { return allocate(n); }
void *operator new(size_t n, const std::nothrow_t &) noexcept { return next_malloc(n); }
void *operator new[](size_t n, const std::nothrow_t &) noexcept { return next_malloc(n); }
void operator delete(void *p) noexcept { next_free(p); }
void operator delete[](void *p) noexcept { next_free(p); }
void operator delete(void *p, size_t) noexcept { next_free(p); }
void operator delete[](void *p, size_t) noexcept { next_free(p); }

namespace std {
void __throw_bad_alloc() { ng_exit("no memory for a text"); }
void __throw_bad_array_new_length() { ng_exit("no memory for a text"); }
void __throw_length_error(const char *t) { ng_exit(t); }
void __throw_logic_error(const char *t) { ng_exit(t); }
void __throw_out_of_range_fmt(const char *t, ...) { ng_exit(t); }
// (milliseconds are enough: the clocks stop while the core's menu is open)
namespace chrono { inline namespace _V2 {
steady_clock::time_point steady_clock::now() noexcept { return time_point(milliseconds(NG_MS)); }
system_clock::time_point system_clock::now() noexcept { return time_point(milliseconds(NG_MS)); }
} }
}

template class std::__cxx11::basic_string<char>;   // (its library is not linked)

extern "C" void (*__init_array_start[])(void), (*__init_array_end[])(void);

// ------------------------------------------------------------ the Pi's memory
// blocks in order of address, whole pages each
enum { PAGE = 4096, BLOCKS = 64 };
static struct { uint32_t at, n; } block[BLOCKS];
static int blocks;
void *next_paged_alloc(size_t n)
{
	const uint32_t want = (n + PAGE - 1) & ~(PAGE - 1);
	uint32_t at = (uint32_t) NG_PAGED;
	int i;
	for (i = 0; i < blocks && block[i].at - at < want; i++) at = block[i].at + block[i].n;
	if (blocks == BLOCKS || at + want > (uint32_t) NG_PAGED + NG_PAGED_MB * 1024 * 1024) return nullptr;
	memmove(&block[i + 1], &block[i], (blocks++ - i) * sizeof(block[0]));
	block[i].at = at; block[i].n = want;
	return (void *) at;
}
void next_paged_free(void *p)
{
	for (int i = 0; i < blocks; i++) if (block[i].at == (uint32_t) p) {
		memmove(&block[i], &block[i + 1], (--blocks - i) * sizeof(block[0]));
		return;
	}
}

// ------------------------------------------------------------ files
PathsClass Paths;
void PathsClass::Init(const char *, const char *, const char *, const char *)
{
	ProgramPath = DataPath = next_dir;
	UserPath = next_saves;
}
const char *PathsClass::Program_Path() { return ProgramPath.c_str(); }
const char *PathsClass::Data_Path() { return DataPath.c_str(); }
const char *PathsClass::User_Path() { return UserPath.c_str(); }
bool PathsClass::Create_Directory(const char *) { return true; }
bool PathsClass::Is_Absolute(const char *path) { return path && path[0] == '/'; }
std::string PathsClass::Concatenate_Paths(const char *a, const char *b)
{
	std::string s(a);
	if (!strcmp(b, ".")) return s;
	if (s.empty() || s.back() != '/') s += '/';
	return s + b;
}
std::string PathsClass::Get_Filename(const char *path)
{
	const char *s = strrchr(path, '/');
	return std::string(s ? s + 1 : path);
}
std::string PathsClass::Argv_Path(const char *) { return next_dir; }

// (a folder is there if a CD's files are in it: that is what the game asks for)
extern "C" int stat(const char *path, struct stat *s)
{
	static char seen[NEXT_FOLDERS][80];
	static bool there[NEXT_FOLDERS];
	static int n;
	int i;
	memset(s, 0, sizeof(*s));
	for (i = 0; i < n && strcmp(seen[i], path); i++) ;
	if (i == n) {
		const bool is = next_cd_there(path);
		i = n % NEXT_FOLDERS;
		snprintf(seen[i], sizeof(seen[i]), "%s", path);
		there[i] = is;
		if (n < NEXT_FOLDERS) n++;
	}
	if (!there[i]) { errno = ENOENT; return -1; }
	s->st_mode = S_IFDIR;
	return 0;
}

// The game looks for each of its hundreds of files on the card, in four
// folders, before it looks in its packs; a name that is not there costs the
// card about 3 ms.  Only packs, settings, saved games and scores can be there.
static bool can_be_there(const char *name)
{
	const char *s = strrchr(name, '/'), *dot = strrchr(name, '.');
	return name[0] == '/' && dot && (!strcasecmp(dot, ".mix") || !strcasecmp(dot, ".ini")
		|| !strcasecmp(dot, ".dat") || !strncasecmp(s + 1, "savegame.", 9));
}

// Its files go straight to the core's: small reads through a buffer that a
// seek nearby keeps, large ones to where they are wanted.
// Small writes one after the other (a saved game's) are gathered too.
struct NextFile { int h; uint32_t pos, size, at, n, wat, wn; bool end; uint8_t *w; uint8_t buf[2048]; };
enum { WRITES = 4096 };
#define F ((NextFile *) f)
FILE *next_fopen(const char *name, const char *mode)
{
	const bool rd = mode[0] == 'r' && !strchr(mode, 'w');
	if (rd && !can_be_there(name)) { errno = ENOENT; return nullptr; }
	int h = ng_open(name, rd ? NG_RD : mode[0] == 'r' ? NG_RDWR : NG_WR);
	if (h < 0 && !rd) h = ng_open(name, NG_WR);
	if (h < 0) { errno = ENOENT; return nullptr; }
	NextFile *f = (NextFile *) allocate(sizeof(NextFile));
	f->h = h; f->pos = f->at = f->n = f->wat = f->wn = 0; f->w = nullptr; f->size = ng_size(h); f->end = false;
	return (FILE *) f;
}
static bool write_out(NextFile *f)
{
	const uint32_t n = f->wn;
	f->wn = 0;
	return !n || ng_write(f->h, f->wat, f->w, n) == (int) n;
}
int next_fclose(FILE *f)
{
	const bool ok = write_out(F);
	ng_close(F->h);
	free(F->w);
	free(f);
	return ok ? 0 : EOF;
}
size_t next_fread(void *to, size_t one, size_t count, FILE *f)
{
	if (F->wn && !write_out(F)) return 0;
	uint32_t n = one * count, done = 0;
	if (F->pos >= F->size) { F->end = n != 0; return 0; }
	if (n > F->size - F->pos) { n = F->size - F->pos; F->end = true; }
	while (done < n) {
		uint32_t k = n - done;
		uint8_t *t = (uint8_t *) to + done;
		if (F->pos >= F->at && F->pos < F->at + F->n) {
			if (k > F->at + F->n - F->pos) k = F->at + F->n - F->pos;
			memcpy(t, F->buf + (F->pos - F->at), k);
		} else if (k >= sizeof(F->buf)) {
			k = ((F->pos + k) & ~511u) - F->pos;
			const int r = ng_read(F->h, F->pos, t, k);
			if (r <= 0) break;
			k = r;
		} else {
			F->at = F->pos & ~511u;
			const int r = ng_read(F->h, F->at, F->buf, sizeof(F->buf));
			F->n = r < 0 ? 0 : r;
			if (F->pos >= F->at + F->n) break;
			continue;
		}
		done += k; F->pos += k;
	}
	return done / one;
}
size_t next_fwrite(const void *from, size_t one, size_t count, FILE *f)
{
	const uint32_t n = one * count;
	if (!n) return 0;
	if (F->wn && (F->pos != F->wat + F->wn || F->wn + n > WRITES) && !write_out(F)) return 0;
	if (n >= WRITES) {
		if (ng_write(F->h, F->pos, from, n) != (int) n) return 0;
	} else {
		if (!F->w && !(F->w = (uint8_t *) malloc(WRITES))) return 0;
		if (!F->wn) F->wat = F->pos;
		memcpy(F->w + F->wn, from, n);
		F->wn += n;
	}
	F->n = 0;
	F->pos += n;
	if (F->pos > F->size) F->size = F->pos;
	return count;
}
int next_fseek(FILE *f, long at, int from)
{
	at += from == SEEK_SET ? 0 : from == SEEK_CUR ? F->pos : F->size;
	if (at < 0) { errno = EINVAL; return -1; }
	F->pos = at; F->end = false;
	return 0;
}
long next_ftell(FILE *f) { return F->pos; }
int next_feof(FILE *f) { return F->end; }
#undef F

// The game looks for its saved games and for add-on packs by a pattern; the
// core has no list of a folder's files, so the names there can be are tried.
class FindCard : public Find_File_Data
{
	char full[160];
	const char *name = nullptr;
	int at = 0, missed = 0;
	bool saves = false;
	bool next()
	{
		while (missed < 8 && at < (saves ? 100 : 2)) {
			sprintf((char *) name, saves ? "savegame.%03d" : "sc-%03d.mix", at++);
			const int h = ng_open(full, NG_RD);
			if (h >= 0) { ng_close(h); missed = 0; return true; }
			missed++;
		}
		name = nullptr;
		return false;
	}
public:
	virtual ~FindCard() {}
	const char *GetName() const { return name; }
	const char *GetFullName() const { return name ? full : nullptr; }
	unsigned GetTime() const { return at; }         // (the last made is the first shown)
	bool FindFirst(const char *path)
	{
		const char *s = strrchr(path, '/');
		// (a whole name is asked for its upper and lower case, which the card does not mind)
		if (!s || path[0] != '/' || s - path > 120 || !strchr(s, '*')) return false;
		s++;
		saves = !strncasecmp(s, "savegame", 8);
		if (!saves && strncasecmp(s, "sc", 2)) return false;
		memcpy(full, path, s - path);
		name = full + (s - path);
		at = missed = 0;
		return next();
	}
	bool FindNext() { return name && next(); }
	void Close() {}
};
Find_File_Data *Find_File_Data::CreateFindData() { return new FindCard; }

// ------------------------------------------------------------ odds and ends
// (the Next has no calendar for a game: this only starts the game's dice)
extern "C" int _gettimeofday(struct timeval *t, void *) { t->tv_sec = 820454400 + NG_MS / 1000; t->tv_usec = NG_US % 1000000; return 0; }
extern "C" void next_sleep_us(unsigned us) 
{
	const uint32_t t = NG_US;
	while (NG_US - t < us) ;
	next_slept_us += us;
}

#include "common/gitinfo.h"
const char GitSHA1[] = "9103a8e", GitShortSHA1[] = "9103a8e", GitTag[] = "", GitCommitDate[] = "", GitCommitAuthorName[] = "";
time_t GitCommitTimeStamp;
bool GitUncommittedChanges, GitHaveInfo = true;
int GitRevision;

int next_game_main(int argc, char **argv);      // td/startup.cpp, ra/startup.cpp

int main(int, char **)
{
	const char *a;
	if ((a = ng_arg("data", 0))) {
		snprintf(next_dir, sizeof(next_dir), "%s", a);
		char *s = strrchr(next_dir, '/');
		if (s) *s = 0;
	}
	if ((a = ng_arg("saves", 0))) snprintf(next_saves, sizeof(next_saves), "%s", a);
	else snprintf(next_saves, sizeof(next_saves), "%s/saves", next_dir);
	if (next_saves[0] && next_saves[strlen(next_saves) - 1] == '/') next_saves[strlen(next_saves) - 1] = 0;
	if (ng_arg("perf", 0)) next_perf = 3;

	next_check_files();
	enum { SETS = 64 };
	void *pool = memalign(SETS * 16384, SETS * 16384);
	if (!pool) ng_exit("No room for the Pi's pages");
	if (!ng_pager_on(pool, SETS)) ng_exit(NEXT_GAME_NAME " needs the Next's Pi Zero");

	for (void (**f)(void) = __init_array_start; f < __init_array_end; ++f) (*f)();
	next_interrupts_start();

	static char *argv[12] = { (char *) "game" };
	int argc = 1;
	while (argc < 11 && (a = ng_arg("arg", argc - 1))) argv[argc++] = (char *) a;
	next_game_main(argc, argv);
	next_logf("memory: %d KB never used", (int) (__heap_end - (char *) _sbrk(0)) >> 10);
	ng_exit(nullptr);
}
