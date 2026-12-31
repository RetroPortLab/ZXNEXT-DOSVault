// NEXTDOSVAULT: Descent's files.  What the game writes (pilots, saved games,
// scores, settings, demos) goes to the saves folder; it reads from there first,
// then from the game's folder.  Large packs (HOG, PIG, HAM, MVL, the sounds)
// stay open: the engine opens a pack again for each thing it wants from it.
//
// The core has no list of a folder's files.  For the engine's lists (pilots,
// demos, missions) the names of what the game wrote are kept in the file
// saves/files.txt, the missions and demos that were sold are tried by name, and
// the one chosen in the core's menu is added.
// GPL-3.0 or later, with leave to be linked with the engine
// NEXT: -O2
#include "next_descent.h"
#include "platform/findfile.h"
#include "platform/disk.h"
#include "misc/types.h"
#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#undef fopen
#undef printf

// ------------------------------------------------------------ text
int _stricmp(const char *a, const char *b)
{
	while (*a && tolower(*a) == tolower(*b)) a++, b++;
	return tolower(*a) != tolower(*b);
}
int _strnicmp(const char *a, const char *b, int n)
{
	for (; n > 0; n--, a++, b++) {
		if (tolower(*a) != tolower(*b)) return 1;
		if (!*a) return 0;
	}
	return 0;
}
char *_strlwr(char *s) { for (char *p = s; *p; p++) *p = tolower(*p); return s; }
char *_strupr(char *s) { for (char *p = s; *p; p++) *p = toupper(*p); return s; }
char *_strrev(char *s)
{
	for (char *a = s, *b = s + strlen(s) - 1; a < b; a++, b--) { const char c = *a; *a = *b; *b = c; }
	return s;
}
char *_itoa(int n, char *to, int max) { snprintf(to, max, "%d", n); return to; }
void _splitpath(const char *name, char *drive, char *path, char *base, char *ext)
{
	const char *s = strrchr(name, '/'), *t = strrchr(name, '\\');
	if (!s || t > s) s = t;
	s = s ? s + 1 : name;
	const char *dot = strrchr(s, '.');
	if (!dot) dot = s + strlen(s);
	if (drive) *drive = 0;
	if (path) { memcpy(path, name, s - name); path[s - name] = 0; }
	if (base) { memcpy(base, s, dot - s); base[dot - s] = 0; }
	if (ext) strcpy(ext, *dot ? dot + 1 : dot);
}
unsigned int GetFreeDiskSpace() { return 1u << 30; }
bool IsDrivePresent(int) { return false; }

// ------------------------------------------------------------ the card's handles
struct card_t { char path[120]; int h, users; uint32_t size, used; bool writes; };
enum { CARDS = 6 };                     // (of the core's 8; the SoundFont has one)
static card_t card[CARDS];
static uint32_t turn;
static void card_free(card_t &c) { if (c.path[0]) { ng_close(c.h); c.path[0] = 0; } }
static card_t *card_open(const char *path, int mode)
{
	card_t *best = nullptr;
	for (card_t &c : card) if (c.path[0] && !_stricmp(c.path, path)) {
		if (mode == NG_RD && !c.writes) { c.users++; c.used = ++turn; return &c; }
		if (c.users) return nullptr;
		card_free(c);
	}
	for (card_t &c : card) if (!c.path[0]) { best = &c; break; }
	if (!best) for (card_t &c : card) if (!c.users && (!best || c.used < best->used)) best = &c;
	if (!best) { next_logf("too many files are open"); return nullptr; }
	card_free(*best);
	const int h = ng_open(path, mode);
	if (h < 0) return nullptr;
	snprintf(best->path, sizeof best->path, "%s", path);
	best->h = h; best->users = 1; best->used = ++turn;
	best->size = ng_size(h); best->writes = mode != NG_RD;
	return best;
}
static bool stays_open(const char *path)
{
	static const char *const pack[] = { ".hog", ".pig", ".ham", ".mvl", ".s11", ".s22" };
	const char *dot = strrchr(path, '.');
	for (const char *e : pack) if (dot && !_stricmp(dot, e)) return true;
	return false;
}
static void card_close(card_t *c)
{
	if (!--c->users && (c->writes || !stays_open(c->path))) card_free(*c);
}

// ------------------------------------------------------------ names
enum { LISTED = 64 };
static char listed[LISTED][16];         // what the game will ask a list of: what it wrote, and the add-on missions chosen so far
static int listed_n;
static char chosen_dir[64], chosen_name[16];    // an add-on mission from the core's menu

static const char *leaf(const char *name)
{
	const char *s = name;
	for (const char *p = name; *p; p++) if (*p == '/' || *p == '\\') s = p + 1;
	return s;
}
static bool ends(const char *name, const char *e) { const char *d = strrchr(name, '.'); return d && !_stricmp(d + 1, e); }
// (the engine asks the card first for each thing that is in a pack; a name
// that is not there costs 3 ms, so only what can be there is looked for)
static bool can_be_saved(const char *s)
{
	static const char *const e[] = { "plr", "plx", "dem", "hi", "cfg", "sgc", "sgb", "txt", "tmp", "msn", "mn2" };
	const char *d = strrchr(s, '.');
	if (!d) return false;
	if (!_strnicmp(d + 1, "sg", 2) || !_strnicmp(d + 1, "mg", 2) || isdigit(d[1])) return true;
	for (const char *x : e) if (!_stricmp(d + 1, x)) return true;
	return false;
}
static bool can_be_there(const char *s)
{
	static const char *const e[] = { "msn", "mn2", "dem", "hxm", "ini" };
	if (stays_open(s)) return true;
	for (const char *x : e) if (ends(s, x)) return true;
	return false;
}
static void saved_path(char *to, int n, const char *name) { snprintf(to, n, "%s/%s", next_saves, leaf(name)); }

static void list_write(void)
{
	char path[128], text[LISTED * 16];
	int n = 0;
	saved_path(path, sizeof path, "files.txt");
	for (int i = 0; i < listed_n; i++) n += snprintf(text + n, sizeof text - n, "%s\r\n", listed[i]);
	const int h = ng_open(path, NG_WR);
	if (h < 0) return;
	ng_write(h, 0, text, n);
	ng_close(h);
}
static bool list_wants(const char *s) { return ends(s, "plr") || ends(s, "dem") || ends(s, "msn") || ends(s, "mn2"); }
static void list_add(const char *name, bool keep = true)
{
	const char *s = leaf(name);
	if (!list_wants(s) || strlen(s) > 12 || !_stricmp(s, "tmpdemo.dem")) return;
	for (int i = 0; i < listed_n; i++) if (!_stricmp(listed[i], s)) return;
	if (listed_n == LISTED) return;
	strcpy(listed[listed_n++], s);
	if (keep) list_write();
}
static void list_drop(const char *name)
{
	const char *s = leaf(name);
	for (int i = 0; i < listed_n; i++) if (!_stricmp(listed[i], s)) {
		memmove(listed[i], listed[i + 1], (--listed_n - i) * sizeof listed[0]);
		list_write();
		return;
	}
}
void next_files_start(const char *chosen)
{
	char path[128], text[LISTED * 16 + 1];
	saved_path(path, sizeof path, "files.txt");
	const int h = ng_open(path, NG_RD);
	if (h >= 0) {
		const int n = ng_read(h, 0, text, sizeof text - 1);
		ng_close(h);
		text[n < 0 ? 0 : n] = 0;
		for (char *s = strtok(text, "\r\n"); s; s = strtok(nullptr, "\r\n")) list_add(s, false);
	}
	if (chosen && strlen(leaf(chosen)) <= 12) {
		strcpy(chosen_name, leaf(chosen));
		snprintf(chosen_dir, sizeof chosen_dir, "%.*s", (int) (leaf(chosen) - chosen), chosen);
		list_add(chosen);                       // (so that its saved games load without choosing it again)
	}
}

// ------------------------------------------------------------ FILE
struct file_t { card_t *c; uint32_t pos, at, n; uint8_t end, dirty; uint8_t *buf; };
enum { FILES = 12, BUFFER = 2048 };
static file_t file[FILES];
#define F ((file_t *) f)

static card_t *find(const char *name)
{
	char path[128];
	const char *s = leaf(name);
	if (can_be_saved(s)) {
		saved_path(path, sizeof path, s);
		if (card_t *c = card_open(path, NG_RD)) return c;
	}
	if (!can_be_there(s)) return nullptr;
	if (chosen_dir[0] && !ends(s, "dem")) {
		snprintf(path, sizeof path, "%s%s", chosen_dir, s);
		if (card_t *c = card_open(path, NG_RD)) return c;
	}
	snprintf(path, sizeof path, "%s/%s", next_dir, s);
	if (card_t *c = card_open(path, NG_RD)) return c;
	const char *folder = ends(s, "dem") ? "demos" : ends(s, "msn") || ends(s, "mn2") || ends(s, "hog") || ends(s, "ham") || ends(s, "hxm") ? "missions" : nullptr;
	if (!folder) return nullptr;
	snprintf(path, sizeof path, "%s/%s/%s", next_dir, folder, s);
	return card_open(path, NG_RD);
}
FILE *next_fopen(const char *name, const char *mode)
{
	file_t *f = nullptr;
	if (*name == 1) name++;
	for (file_t &t : file) if (!t.c) { f = &t; break; }
	if (!f) { next_logf("no file left for %s", name); return nullptr; }
	card_t *c;
	if (mode[0] == 'r') c = find(name);
	else {
		char path[128];
		saved_path(path, sizeof path, name);
		c = card_open(path, mode[0] == 'a' ? NG_RDWR : NG_WR);
		if (!c && mode[0] == 'a') c = card_open(path, NG_WR);
		if (c) list_add(name);
	}
	if (!c) { errno = ENOENT; return nullptr; }
	if (!f->buf) f->buf = (uint8_t *) malloc(BUFFER);
	if (!f->buf) { card_close(c); return nullptr; }
	f->c = c; f->pos = mode[0] == 'a' ? c->size : 0; f->at = f->n = 0; f->end = f->dirty = 0;
	return (FILE *) f;
}
static void flush(FILE *f)
{
	if (!F->dirty) return;
	F->dirty = 0;
	if (ng_write(F->c->h, F->at, F->buf, F->n) != (int) F->n) next_logf("the card is full, or it can't be written to");
	F->n = 0;
}
int next_fclose(FILE *f)
{
	if (!F || !F->c) return 0;
	flush(f);
	card_close(F->c);
	F->c = nullptr;
	free(F->buf);
	F->buf = nullptr;
	return 0;
}
size_t next_fread(void *to, size_t one, size_t count, FILE *f)
{
	uint32_t n = one * count, done = 0;
	flush(f);
	const uint32_t size = F->c->size;
	if (F->pos >= size) { F->end = n != 0; return 0; }
	if (n > size - F->pos) { n = size - F->pos; F->end = 1; }
	while (done < n) {
		uint32_t k = n - done;
		uint8_t *t = (uint8_t *) to + done;
		if (F->pos - F->at < F->n) {
			if (k > F->at + F->n - F->pos) k = F->at + F->n - F->pos;
			memcpy(t, F->buf + (F->pos - F->at), k);
		} else if (k >= BUFFER) {
			k = ((F->pos + k) & ~511u) - F->pos;
			const int r = ng_read(F->c->h, F->pos, t, k);
			if (r <= 0) break;
			k = r;
		} else {
			F->at = F->pos & ~511u;
			const int r = ng_read(F->c->h, F->at, F->buf, BUFFER);
			F->n = r < 0 ? 0 : r;
			if (F->pos >= F->at + F->n) break;
			continue;
		}
		done += k; F->pos += k;
	}
	return done == n && !F->end ? count : done / one;
}
// (small pieces are gathered)
size_t next_fwrite(const void *from, size_t one, size_t count, FILE *f)
{
	const uint32_t n = one * count;
	if (!F->c->writes) return 0;
	if (F->dirty && (F->pos != F->at + F->n || F->n + n > BUFFER)) flush(f);
	if (n >= BUFFER) {
		if (ng_write(F->c->h, F->pos, from, n) != (int) n) return 0;
		F->n = 0;
	} else {
		if (!F->dirty) { F->dirty = 1; F->at = F->pos; F->n = 0; }
		memcpy(F->buf + F->n, from, n);
		F->n += n;
	}
	F->pos += n;
	if (F->pos > F->c->size) F->c->size = F->pos;
	return count;
}
int next_fseek(FILE *f, long at, int from)
{
	at += from == SEEK_SET ? 0 : from == SEEK_CUR ? F->pos : F->c->size;
	if (at < 0) return -1;
	F->pos = at; F->end = 0;
	return 0;
}
long next_ftell(FILE *f) { return F->pos; }
int next_feof(FILE *f) { return F->end; }
int next_fgetc(FILE *f)
{
	uint8_t c;
	if (!F->dirty && F->pos - F->at < F->n) return F->buf[F->pos++ - F->at];
	return next_fread(&c, 1, 1, f) == 1 ? c : EOF;
}
int next_ungetc(int c, FILE *f) { if (F->pos) F->pos--; return c; }
char *next_fgets(char *to, int n, FILE *f)
{
	int i = 0;
	while (i < n - 1) {
		const int c = next_fgetc(f);
		if (c == EOF) break;
		if (c == '\r') continue;                // (a text of DOS)
		to[i++] = c;
		if (c == '\n') break;
	}
	to[i] = 0;
	return i ? to : nullptr;
}
static bool is_file(FILE *f) { return F >= file && F < file + FILES; }
int next_fputc(int c, FILE *f) { const uint8_t b = c; if (is_file(f)) next_fwrite(&b, 1, 1, f); return c; }
int next_fputs(const char *s, FILE *f) { if (is_file(f)) next_fwrite(s, 1, strlen(s), f); return 0; }
int next_fprintf(FILE *f, const char *format, ...)
{
	char t[256];
	va_list a;
	va_start(a, format);
	const int n = vsnprintf(t, sizeof t, format, a);
	va_end(a);
	if (is_file(f)) next_fputs(t, f);
	return n;
}
int next_printf(const char *format, ...)
{
	static int wanted = -1;
	char t[256];
	if (wanted < 0) wanted = ng_arg("log", 0) != 0;
	if (!wanted) return 0;
	va_list a;
	va_start(a, format);
	const int n = vsnprintf(t, sizeof t, format, a);
	va_end(a);
	ng_log(t);
	return n;
}
#undef F

// (a film is read by the number of its open pack)
int next_fileno(FILE *f) { return (file_t *) f - file + 100; }
int next_open(const char *name) { FILE *f = next_fopen(name, "rb"); return f ? 100 + (int) ((file_t *) f - file) : -1; }
int next_close(int no) { return next_fclose((FILE *) &file[no - 100]); }
int next_filelength(int no) { return file[no - 100].c->size; }
int next_read(int no, void *to, unsigned n) { return next_fread(to, 1, n, (FILE *) &file[no - 100]); }
int next_lseek(int no, int at, int from) { next_fseek((FILE *) &file[no - 100], at, from); return file[no - 100].pos; }

int next_remove(const char *name)
{
	char path[128];
	saved_path(path, sizeof path, name);
	list_drop(name);
	return ng_delete(path) < 0 ? -1 : 0;
}
int next_rename(const char *from, const char *to)       // (the core has none: copied)
{
	char path[128];
	saved_path(path, sizeof path, from);
	card_t *c = card_open(path, NG_RD);
	if (!c) return -1;
	FILE *o = next_fopen(to, "wb");
	uint8_t *b = (uint8_t *) malloc(8192);
	bool ok = o && b;
	for (uint32_t at = 0; ok && at < c->size; ) {
		const int n = ng_read(c->h, at, b, 8192);
		if (n <= 0 || next_fwrite(b, 1, n, o) != (size_t) n) ok = false;
		at += n;
	}
	free(b);
	if (o) next_fclose(o);
	card_close(c);
	if (ok) next_remove(from);
	return ok ? 0 : -1;
}

// ------------------------------------------------------------ the engine's lists
static struct { const char *ext; int at, known; } look;
static bool there(const char *name) { card_t *c = find(name); if (c) card_close(c); return c != nullptr; }
int FileFindNext(FILEFINDSTRUCT *to)
{
#ifdef BUILD_DESCENT2
	static const char *const known[] = { "d2x.mn2", "d2chaos.mn2", "d2-2plyr.mn2", "descent2.dem" };
#else
	static const char *const known[] = { "chaos.msn", "descent.dem", "miniboss.dem", "level18.dem" };
#endif
	const bool mission = !_stricmp(look.ext, "msn") || !_stricmp(look.ext, "mn2");
	to->type = FF_TYPE_FILE; to->size = 0;
	while (look.at < listed_n) {
		const char *s = listed[look.at++];
		if (ends(s, look.ext) && (!mission || there(s))) { strcpy(to->name, s); return 0; }
	}
	while (look.known < (int) (sizeof known / sizeof *known)) {
		const char *s = known[look.known++];
		bool twice = !ends(s, look.ext) ;
		for (int i = 0; i < listed_n; i++) if (!_stricmp(listed[i], s)) twice = true;
		if (!twice && there(s)) { strcpy(to->name, s); return 0; }
	}
	return 1;
}
int FileFindFirst(const char *what, FILEFINDSTRUCT *to)
{
	static char ext[8];
	const char *dot = strrchr(what, '.');
	snprintf(ext, sizeof ext, "%s", dot ? dot + 1 : "");
	look.ext = ext; look.at = look.known = 0;
	return FileFindNext(to);
}
// the mission chosen in the core's menu is the one a new game offers first
bool next_chosen(const char *mission)
{
	const char *d = strrchr(chosen_name, '.');
	const size_t n = d ? d - chosen_name : 0;
	return n && strlen(mission) == n && !_strnicmp(mission, chosen_name, n);
}
int FileFindClose(void) { return 0; }
