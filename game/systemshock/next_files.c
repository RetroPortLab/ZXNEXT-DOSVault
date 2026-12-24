// NEXTDOSVAULT: System Shock's files on the SD card.  The engine keeps a dozen
// resource files open; the control CPU gives a game eight.  So a FILE here is
// a name and a place, and the card's handles go to the files read last.
//
// Names: "res/data/x" is the folder of the file the menu found (data=),
// "res/sound/x" the sound folder beside it; all else (saved games, settings)
// goes to the saves folder.
// GPL-3.0 or later
#define _GNU_SOURCE
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "ngame.h"
#include "next_ss.h"
#undef fopen
#undef access

#define FILES   28
#define HANDLES 5

typedef struct {
	char path[120];
	FILE *f;                        // 0: free
	int h;                          // -1: closed for now
	int mode;                       // NG_RD, NG_RDWR
	uint32_t pos, size, used;
} file_t;
static file_t file[FILES];
static uint32_t clock_;
static char data_dir[100], sound_dir[108], saves_dir[100];

static int has(const char *path)
{
	int h = ng_open(path, NG_RD);
	if (h < 0) return 0;
	ng_close(h);
	return 1;
}

void next_files_start(const char *data, const char *saves)
{
	char *s;
	snprintf(data_dir, sizeof data_dir, "%s", data);
	if ((s = strrchr(data_dir, '/'))) *s = 0;
	// .../data beside .../sound, or sound inside the game's folder
	snprintf(sound_dir, sizeof sound_dir, "%s", data_dir);
	s = strrchr(sound_dir, '/');
	if (s && !strcasecmp(s + 1, "data")) strcpy(s, "/sound"); else strcat(sound_dir, "/sound");
	snprintf(saves_dir, sizeof saves_dir, "%s", saves);
}

static void place(const char *name, char *to, size_t n)
{
	if (!strncasecmp(name, "res/data/", 9)) snprintf(to, n, "%s/%s", data_dir, name + 9);
	else if (!strncasecmp(name, "res/sound/", 10)) snprintf(to, n, "%s/%s", sound_dir, name + 10);
	else snprintf(to, n, "%s/%s", saves_dir, name);
}

static void let_go(file_t *v) { if (v->h >= 0) { ng_close(v->h); v->h = -1; } }
static int handle(file_t *v)
{
	v->used = ++clock_;
	if (v->h >= 0) return v->h;
	for (;;) {
		int open = 0;
		file_t *old = 0;
		for (int i = 0; i < FILES; i++) if (file[i].h >= 0 && file[i].f) {
			open++;
			if (!old || file[i].used < old->used) old = &file[i];
		}
		if (open < HANDLES && (v->h = ng_open(v->path, v->mode)) >= 0) return v->h;
		if (!old) return -1;
		let_go(old);
	}
}
static uint32_t read_at(file_t *v, uint32_t at, void *to, uint32_t n)
{
	int h, r;
	if (at >= v->size) return 0;
	if (n > v->size - at) n = v->size - at;
	if (!n || (h = handle(v)) < 0) return 0;
	r = ng_read(h, at, to, n);
	return r < 0 ? 0 : r;
}

static ssize_t f_read(void *c, char *to, size_t n)
{
	file_t *v = c;
	uint32_t r = read_at(v, v->pos, to, n);
	v->pos += r;
	return r;
}
static ssize_t f_write(void *c, const char *from, size_t n)
{
	file_t *v = c;
	int h = handle(v), r = h < 0 ? -1 : ng_write(h, v->pos, from, n);
	if (r <= 0) return 0;
	v->pos += r;
	if (v->pos > v->size) v->size = v->pos;
	return r;
}
static int f_seek(void *c, off_t *at, int from)
{
	file_t *v = c;
	int32_t to = (int32_t) *at + (from == SEEK_CUR ? (int32_t) v->pos : from == SEEK_END ? (int32_t) v->size : 0);
	if (to < 0) return -1;
	*at = v->pos = to;
	return 0;
}
static int f_close(void *c)
{
	file_t *v = c;
	let_go(v);
	v->f = 0;
	return 0;
}

FILE *next_fopen(const char *name, const char *mode)
{
	static const cookie_io_functions_t io = { f_read, f_write, f_seek, f_close };
	file_t *v = 0;
	const int make = mode[0] == 'w', change = make || strchr(mode, '+') != 0;
	for (int i = 0; i < FILES && !v; i++) if (!file[i].f) v = &file[i];
	if (!v) return 0;
	place(name, v->path, sizeof v->path);
	v->h = -1;
	v->mode = change ? NG_RDWR : NG_RD;
	v->pos = v->size = 0;
	if (make) {
		int h = ng_open(v->path, NG_WR);
		if (h < 0) {                            // (all handles taken?)
			for (int i = 0; i < FILES; i++) if (file[i].f) let_go(&file[i]);
			if ((h = ng_open(v->path, NG_WR)) < 0) return 0;
		}
		ng_close(h);
	}
	if (handle(v) < 0) return 0;
	v->size = ng_size(v->h);
	v->f = fopencookie(v, change ? "r+" : "r", io);
	if (!v->f) let_go(v);
	return v->f;
}
FILE *fopen_caseless(const char *name, const char *mode) { return next_fopen(name, mode); }

int next_access(const char *name, int mode)
{
	char p[120];
	place(name, p, sizeof p);
	return has(p) ? 0 : -1;
}

uint32_t next_read_at(FILE *f, uint32_t at, void *to, uint32_t n)
{
	for (int i = 0; i < FILES; i++) if (file[i].f == f) {
		if (file[i].mode != NG_RD) fflush(f);
		return read_at(&file[i], at, to, n);
	}
	return 0;
}

char *SDL_GetPrefPath(const char *org, const char *app) { return calloc(1, 1); }      // (the names go to the saves folder anyway)
int ftruncate(int f, off_t n) { return 0; }     // (only the engine's own tools shorten a file)
