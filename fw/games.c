// NEXTDOSVAULT: the game programs on the card (/nextdosvault/programs/*.bin; before 0.37
// /machines/nextdosvault/games, still read).
// Each says in its first 2 KB (game/lib/service.h) what it is called, where
// its data files are and what each makes of it; the menu offers a game for
// every data file it finds, so a new game needs no new firmware.
//
// GPL-3.0
#include "lib.h"
#include "hw.h"
#include "games.h"
#include "input.h"
#include "fatfs/ff.h"
#include "../game/lib/service.h"

#define BIN_DIR VAULT "/programs"          // (0.37: not beside the core any more)
#define OLD_BIN_DIR "/machines/nextdosvault/games"
static const char *bin_dir = "0:" BIN_DIR;   // (the programs may be on the other card than the data files)
#define CONTRACT 1                      // next/game_sys.v's

game_t game[GAMES_MAX];
int games_n;
char bin_name[BINS_MAX][16];
static int bins_n;
const char *gm_file, *net_server, *net_player;
uint8_t net_kind, net_skill = 3, net_level = 1, net_class, net_room, net_tags = 1;

int game_find(const char *bin, const char *id)
{
	for (int g = 0; g < games_n; g++)
		if (!strcasecmp(bin_name[game[g].bin], bin) && !strcasecmp(game[g].id, id)) return g;
	return -1;
}

// a program's header, up to its arguments, into the scratch buffer
static game_header *header(const char *name)
{
	FIL f; UINT n;
	char path[64];
	game_header *h = (game_header *)scratch;
	snprintf_(path, sizeof(path), "%s/%s", bin_dir, name);
	if (f_open(&f, path, FA_READ) != FR_OK) return 0;
	int ok = f_read(&f, h, offsetof(game_header, args), &n) == FR_OK && n == offsetof(game_header, args) && h->magic == GH_MAGIC;
	f_close(&f);
	h->files[sizeof(h->files) - 1] = h->actions[sizeof(h->actions) - 1] = h->title[31] = h->dir[31] = 0;
	return ok ? h : 0;
}

// what a game's own files are named after: its data file (doom1), or that
// file's extension (wl6)
static void own_name(char *id, int n, int g, const game_header *h)
{
	const char *src = game[g].id[0] == '*' ? "game" : game[g].id;
	const char *slash = strrchr(src, '/');          // (data/gym.phd: gym, not a folder in the name)
	strlcpy_(id, slash ? slash + 1 : src, n);
	char *dot = strrchr(id, '.');
	if (dot && (h->flags & GH_SAVES_BY_EXT)) memmove(id, dot + 1, strlen(dot)); else if (dot) *dot = 0;
}

// ------------------------------------------------------------ the actions
int acts_n;
uint8_t act_key[ACTS_MAX], act_btn[ACTS_MAX];
static char act_text[sizeof(((game_header *)0)->actions)];      // the header's, its ; and = made 0
static uint16_t act_at[ACTS_MAX];

static int hex_(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
const char *act_name(int a) { return act_text + act_at[a]; }
int act_of(int btn) { for (int a = 0; a < acts_n; a++) if (act_btn[a] == btn) return a; return -1; }
int act_strafe(void) { for (int a = 0; a < acts_n; a++) if (act_key[a] == 0x38) return act_btn[a]; return NO_BUTTON; }
void act_default(void)
{
	for (int a = 0; a < acts_n; a++) {
		int b = hex_(act_name(a)[strlen(act_name(a)) + 3]);
		act_btn[a] = b < 0 ? NO_BUTTON : b;
	}
}

void game_own(int g, char *cfg, int n)
{
	game_header *h = g >= 0 ? header(bin_name[game[g].bin]) : 0;
	char id[14];
	acts_n = 0;
	cfg[0] = 0;
	if (!h) return;
	if (game[g].id[0] != '*') { own_name(id, sizeof(id), g, h); snprintf_(cfg, n, "%s/%s.cfg", h->dir, id); }
	strlcpy_(act_text, h->actions[0] ? h->actions : "Fire=1D0;Use, open=391;Run=2A5;Strafe=383;Weapon before=1A4;Weapon after=1B2;Map=0F7;Game menu=016", sizeof(act_text));
	for (char *e = act_text, *next; *e && acts_n < ACTS_MAX; e = next) {
		next = strchr(e, ';');
		if (next) *next++ = 0; else next = e + strlen(e);
		char *v = strchr(e, '=');
		if (!v || strlen(v) < 4) continue;
		*v = 0;
		act_at[acts_n] = e - act_text;
		act_key[acts_n++] = hex_(v[1]) << 4 | hex_(v[2]);
	}
	act_default();
}

static void add_games(int b)
{
	game_header *h = header(bin_name[b]);
	FILINFO fi;
	char path[64];
	if (!h) return;
	for (char *e = h->files; *e && games_n < GAMES_MAX; ) {
		char *next = strchr(e, ';');
		if (next) *next++ = 0; else next = e + strlen(e);
		char *t = strchr(e, ':');
		if (t) *t++ = 0; else t = h->title;
		snprintf_(path, sizeof(path), "%s/%s", h->dir, e);
		if (e[0] == '*' || (f_stat(path, &fi) == FR_OK && !(fi.fattrib & AM_DIR))) {
			game_t *g = &game[games_n++];
			g->bin = b;
			g->addons = h->flags & 1;
			g->pager = !!(h->flags & GH_PAGER);
			g->net = h->flags & (GH_NET | GH_CLASS | GH_DM);
			strlcpy_(g->title, t, sizeof(g->title));
			strlcpy_(g->id, e, sizeof(g->id));
		}
		e = next;
	}
}

// how many games of the list have a data file on the card
int games_with_data(void)
{
	int n = 0;
	for (int g = 0; g < games_n; g++) n += game[g].id[0] != '*';
	return n;
}

void games_scan(void)
{
	DIR d; FILINFO fi;
	bins_n = games_n = 0;
	// on the card the core came from, as they belong together, or the other
	static const char *const dirs[] = { "0:" BIN_DIR, "1:" BIN_DIR, "0:" OLD_BIN_DIR, "1:" OLD_BIN_DIR };
	int i = 0;
	while (i < 4 && f_opendir(&d, dirs[i]) != FR_OK) i++;
	if (i == 4) return;
	bin_dir = dirs[i];
	while (bins_n < BINS_MAX && f_readdir(&d, &fi) == FR_OK && fi.fname[0]) {
		const char *e = strrchr(fi.fname, '.');
		if ((fi.fattrib & (AM_DIR | AM_HID | AM_SYS)) || !e || strcasecmp(e, ".bin") || strlen(fi.fname) > 15) continue;
		// (the test programs, *test.bin and *bench.bin, only with debug=1 in nextdosvault.cfg)
		if (!debug && e - fi.fname >= 4 && (!strcasecmp(e - 4, "test.bin") || (e - fi.fname >= 5 && !strcasecmp(e - 5, "bench.bin")))) continue;
		// (in the order of their names, the hardware test last)
		int i = bins_n++;
		#define LATE(s) (!strcasecmp(s, "hwtest.bin"))
		for (; i > 0 && (LATE(bin_name[i - 1]) > LATE(fi.fname) ||
		     (LATE(bin_name[i - 1]) == LATE(fi.fname) && strcasecmp(bin_name[i - 1], fi.fname) > 0)); i--) memcpy(bin_name[i], bin_name[i - 1], 16);
		strlcpy_(bin_name[i], fi.fname, 16);
	}
	f_closedir(&d);
	for (int b = 0; b < bins_n; b++) add_games(b);
}

int game_load(int g, const char *const *addon, int addons, const char **why)
{
	FIL f; UINT n;
	char path[64];
	uint8_t *ram = (uint8_t *)SRAM;
	game_header *h = header(bin_name[game[g].bin]);
	*why = "Can't read the game's program";
	if (!h) return 0;
	if (h->contract != CONTRACT) { *why = h->contract > CONTRACT ? "This game needs a newer core" : "This game's program is too old"; return 0; }
	uint32_t size = h->bytes;
	char dir[32]; strlcpy_(dir, h->dir, sizeof(dir));
	char id[14]; own_name(id, sizeof(id), g, h);

	snprintf_(path, sizeof(path), "%s/%s", bin_dir, bin_name[game[g].bin]);
	if (f_open(&f, path, FA_READ) != FR_OK) return 0;
	int ok = size == f_size(&f) && size < SRAM_SIZE - 0x20000 && f_read(&f, ram, size, &n) == FR_OK && n == size;
	f_close(&f);
	if (!ok) return 0;

	// the arguments, and a folder for its saved games
	char *a = (char *)scratch;
	int room = sizeof(((game_header *)0)->args);
	snprintf_(a, room, "title=%s\ndir=%s\n", game[g].title, dir);
	if (game[g].id[0] != '*') { int l = strlen(a); snprintf_(a + l, room - l, "data=%s/%s\n", dir, game[g].id); }
	for (int i = 0; i < addons; i++) if (addon[i][0]) {
		int l = strlen(a);
		if (l + (int)strlen(addon[i]) + 8 < room) snprintf_(a + l, room - l, "addon=%s\n", addon[i]);
	}
	if (gm_file) { int l = strlen(a); snprintf_(a + l, room - l, "gm=%s\n", gm_file); }
	if (net_server) {
		static const char *const kind[] = { "", "arg=-deathmatch\n", "arg=-deathmatch\narg=-altdeath\n" };       // (Heretic and Hexen know only the first)
		int l = strlen(a);
		snprintf_(a + l, room - l, "names=%d\nplayer=%s\narg=-connect\narg=%s\n%sarg=-skill\narg=%d\narg=-level\narg=%d\narg=-class\narg=%d\narg=-room\narg=%d\n", net_tags, net_player, net_server, kind[net_kind], net_skill, net_level, net_class, net_room);
	}
	snprintf_(path, sizeof(path), "%s/saves", dir);
	int own = game[g].id[0] != '*';        // (one without data files keeps nothing)
	f_mkdir(VAULT);
	if (own) { f_mkdir(dir); f_mkdir(path); }
	snprintf_(path, sizeof(path), "%s/saves/%s", dir, id);
	if (own) f_mkdir(path);
	{ int l = strlen(a); snprintf_(a + l, room - l, "saves=%s\n", path); }
	memcpy(ram + offsetof(game_header, args), a, strlen(a) + 1);
	return 1;
}
