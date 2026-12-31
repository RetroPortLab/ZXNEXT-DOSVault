// NEXTDOSVAULT: files and text for the running game (game/lib/service.h).  The
// SRAM is in this CPU's memory, so FatFs reads straight into the game's
// buffers.
//
// GPL-3.0
#include "lib.h"
#include "hw.h"
#include "games.h"
#include "fatfs/ff.h"
#include "../game/lib/service.h"

#define FILES 8
static FIL file[FILES];
static uint8_t used[FILES];
// Where a file's clusters are, so that a jump to a WAD's far end doesn't walk
// its whole chain: for the first files opened for reading (a file in more
// pieces than fit here is read without)
#define MAPS  3
#define MAP_N 66
static DWORD map[MAPS][MAP_N];
static int8_t map_of[MAPS] = { -1, -1, -1 };

char log_line[34];
static FIL logf;
static uint8_t log_on;
static char exit_why[34];
static uint8_t exited;

static void text(char *to, int n, uint32_t mem)
{
	const char *s = (const char *)(SRAM | (mem & (SRAM_SIZE - 1)));
	int i = 0;
	if (mem) for (; i < n - 1 && s[i]; i++) to[i] = s[i];
	to[i] = 0;
}

static void close_(int h)
{
	if (!used[h]) return;
	f_close(&file[h]);
	used[h] = 0;
	for (int m = 0; m < MAPS; m++) if (map_of[m] == h) map_of[m] = -1;
}

static int open_(volatile game_request *r)
{
	static const uint8_t mode[3] = { FA_READ, FA_READ | FA_WRITE | FA_CREATE_ALWAYS, FA_READ | FA_WRITE };
	char path[PATH_LEN];
	int h;
	text(path, sizeof(path), r->mem);
	for (h = 0; h < FILES && used[h]; h++) ;
	if (h == FILES) return -FR_TOO_MANY_OPEN_FILES;
	int e = f_open(&file[h], path, mode[r->at > 2 ? 0 : r->at]);
	if (e == FR_NO_PATH && r->at == 1) {                 // (1.00) a new file's folder is made for it
		char *s = strrchr(path, '/');
		if (s && s != path) { *s = 0; f_mkdir(path); *s = '/'; e = f_open(&file[h], path, mode[1]); }
	}
	if (e) return -e;
	used[h] = 1;
	r->size = f_size(&file[h]);
	if (r->at == 0) for (int m = 0; m < MAPS; m++) if (map_of[m] < 0) {
		map[m][0] = MAP_N;
		file[h].cltbl = map[m];
		if (f_lseek(&file[h], CREATE_LINKMAP) == FR_OK) map_of[m] = h; else file[h].cltbl = 0;
		break;
	}
	return h;
}

static int rw(volatile game_request *r, int write)
{
	UINT n = 0;
	int h = r->h;
	uint32_t a = r->mem & (SRAM_SIZE - 1), len = r->n;
	if (h < 0 || h >= FILES || !used[h] || len > SRAM_SIZE - a) return -FR_INVALID_OBJECT;
	int e = f_tell(&file[h]) == r->at ? 0 : f_lseek(&file[h], r->at);
	if (!e) e = write ? f_write(&file[h], (void *)(SRAM | a), len, &n) : f_read(&file[h], (void *)(SRAM | a), len, &n);
	return e ? -e : (int)n;
}

// (1.00) the names of a folder's files (or, at's top bit: of its folders), from
// the at-th on, as many as fit: over
// the folder's path in the game's memory
static int dir_(volatile game_request *r, char *path)
{
	DIR d; FILINFO fi;
	uint32_t a = r->mem & (SRAM_SIZE - 1), len = r->n, used = 0, skip = r->at & 0x7FFFFFFF;
	uint8_t folders = r->at >> 31 ? AM_DIR : 0;
	int found = 0;
	if (len > SRAM_SIZE - a) return -FR_INVALID_PARAMETER;
	char *to = (char *)(SRAM | a);
	text(path, PATH_LEN, r->mem);
	int e = f_opendir(&d, path);
	if (e) return -e;
	while (f_readdir(&d, &fi) == FR_OK && fi.fname[0]) {
		if ((fi.fattrib & AM_DIR) != folders) continue;
		if (skip) { skip--; continue; }
		uint32_t l = strlen(fi.fname) + 1;
		if (used + l > len) break;
		memcpy(to + used, fi.fname, l);
		used += l; found++;
	}
	f_closedir(&d);
	return found;
}

static void log_(uint32_t mem)
{
	char s[82]; UINT n;
	text(s, sizeof(s) - 1, mem);
	strlcpy_(log_line, s, sizeof(log_line));
	printf_("game: %s\n", s);
	if (!log_on) return;
	int l = strlen(s); s[l++] = '\n';
	f_write(&logf, s, l, &n);
	f_sync(&logf);
}

void serve_stop(void)
{
	for (int h = 0; h < FILES; h++) close_(h);
	if (log_on) { f_close(&logf); log_on = 0; }
}

void serve_start(void)
{
	serve_stop();
	exited = 0;
	log_line[0] = 0;
	if (GAME_RQ >> 31) GAME_RQ = 0;                     // (one the last game left)
	log_on = f_open(&logf, VAULT "/nextdosvault.log", FA_WRITE | FA_CREATE_ALWAYS) == FR_OK;
}

int serve_exited(char *why, int n)
{
	if (!exited) return 0;
	exited = 0;
	strlcpy_(why, exit_why, n);
	return 1;
}

void serve_poll(void)
{
	uint32_t q = GAME_RQ;
	if (!(q >> 31) || exited) return;
	volatile game_request *r = (volatile game_request *)(SRAM | (q & (SRAM_SIZE - 4)));
	int e = -FR_INVALID_PARAMETER;
	char path[PATH_LEN];
	switch (r->op) {
	case RQ_OPEN:   e = open_(r); break;
	case RQ_READ:   e = rw(r, 0); break;
	case RQ_WRITE:  e = rw(r, 1); break;
	case RQ_CLOSE:  if ((uint32_t)r->h < FILES) close_(r->h); e = 0; break;
	case RQ_DELETE: text(path, sizeof(path), r->mem); e = -(int)f_unlink(path); break;
	case RQ_DIR:    e = dir_(r, path); break;
	case RQ_LOG:    log_(r->mem); e = 0; break;
	case RQ_EXIT:   text(exit_why, sizeof(exit_why), r->mem); if (exit_why[0]) log_(r->mem); exited = 1; return;   // (never answered)
	}
	r->result = e;
	(void)r->result;                                     // (read back: it is in the SRAM)
	GAME_RQ = 0;
}
