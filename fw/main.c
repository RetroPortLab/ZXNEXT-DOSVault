// NEXTDOSVAULT control firmware: the menu, the list of games, the settings, and
// what a running game needs from the SD card (serve.c).  The game itself is a
// program for the other CPU, loaded from the card (games.c).
// (NEXTOric's firmware made over: its file list, settings file and look are the
// same, with NEXTSNES's Controls, Picture and Sound pages.)
//
// GPL-3.0
#include "lib.h"
#include "hw.h"
#include "osd.h"
#include "icons.h"
#include "input.h"
#include "games.h"
#include "pi.h"
#include "../game/lib/service.h"
#include "fatfs/ff.h"

#include "version.h"     // CORE_VERSION, made from ../VERSION by build.py (0.67)
#define VERSION "NEXTDOSVAULT " CORE_VERSION

// Drives: 0: and 1: are the first FAT32 or exFAT partition of SD0 (the card the
// Next boots from) and SD1; 2: and 3: are SD0's partitions 2 and 3
PARTITION VolToPart[FF_VOLUMES] = { {0,0}, {1,0}, {0,2}, {0,3} };
static FATFS fs[FF_VOLUMES];
static int sd_mounted;
static int card_ok[FF_VOLUMES];   // per drive: mounted
static int home_card;             // the card with the games: the default drive

// ------------------------------------------------------------ settings
#define ADDONS 2
static char addon[ADDONS][PATH_LEN];      // the chosen add-on files (PWADs)
static char last_bin[16], last_id[24];    // the game chosen last
static int  cur = -1;                     // ... its place in the list

static uint8_t hdmi720 = 1;      // a new install starts at 720p
static uint8_t aspect43 = 1;     // 4:3, as a PC's monitor showed it, or square pixels
static uint8_t scanlines;
static uint8_t bright = 4;       // 0 .. 8: -4 .. 4
static uint8_t vsync;
static uint8_t show_fps;
uint8_t debug;                   // debug=1 in nextdosvault.cfg: the test items and programs
static uint8_t vga_mode;         // VGA connector: 0 as the Next is set up, 1 31 kHz, 2 15 kHz RGB
static int8_t  next_rgb = -1;    // the Next's config.ini: 1 scandoubler=0 (RGB), 0 VGA, -1 not found
static uint8_t vol_music = 8, vol_sfx = 8;   // 0 .. 10; 8: as it comes
static uint8_t mono, lowpass;
static uint8_t opl_wide = 1, reverb = 2, chorus = 1, bass = 5, treble = 4;    // next/fx.v
static uint8_t gen_midi;         // the music: the AdLib, or General MIDI with the instruments of a SoundFont, a .sf2 file
static char gm_name[48];         // the file chosen
static char gm_path[80];         // where that is, or empty
static uint8_t hdmi_audio = 1;
static uint8_t mdpad = 1, joyswap;
static uint8_t mouse = 1, mouse_speed = 5;
static uint8_t autoload = 1;     // start the last game
static uint8_t always_run = 1, low_detail, screen_size;   // 0: the game's own, else 3 .. 11

// playing over the internet
static char server[44] = "149.248.206.177", player[13] = "Player";
static uint8_t net_on;           // the game was started to
static int8_t editing;           // one of these two is being typed: it has the keys

static int running;
static char status_msg[34];
static uint32_t cfg_shadow;

#define CFG_NAME VAULT "/nextdosvault.cfg"      // what all the games share
static char own_cfg[64];         // the chosen game's own settings, or empty
static int atoi_(const char *v) { int n = 0; while (*v >= '0' && *v <= '9') n = n * 10 + *v++ - '0'; return n; }

typedef struct { const char *key; uint8_t *v; uint8_t max, first; } cfg_t;
static const cfg_t cfg_num[] = {       // (the first ones are a game's own)
	{ "light", &bright, 8, 4 }, { "music_volume", &vol_music, 10, 8 }, { "effects_volume", &vol_sfx, 10, 8 }, { "general_midi", &gen_midi, 1, 0 },
	{ "mouse", &mouse, 1, 1 }, { "mouse_speed", &mouse_speed, 9, 5 }, { "always_run", &always_run, 1, 1 }, { "low_detail", &low_detail, 1, 0 },
	{ "screen_size", &screen_size, 11, 0 },
#define CFG_OWN 9
	{ "hdmi_720p", &hdmi720, 1, 1 }, { "aspect43", &aspect43, 1, 1 }, { "scanlines", &scanlines, 3, 0 },
	{ "show_fps", &show_fps, 1, 0 }, { "vsync", &vsync, 1, 0 }, { "vga", &vga_mode, 2, 0 }, { "mono", &mono, 1, 0 }, { "lowpass", &lowpass, 2, 0 },
	{ "adlib_stereo", &opl_wide, 1, 1 }, { "reverb", &reverb, 3, 2 }, { "chorus", &chorus, 3, 1 }, { "bass", &bass, 8, 5 }, { "treble", &treble, 8, 4 },
	 { "hdmi_audio", &hdmi_audio, 1, 1 },
	{ "megadrive_pads", &mdpad, 1, 1 }, { "swap_ports", &joyswap, 1, 0 }, { "autoload", &autoload, 1, 1 },
	{ "net_game", &net_kind, 2, 0 }, { "net_skill", &net_skill, 5, 3 }, { "net_level", &net_level, 45, 1 }, { "net_class", &net_class, 2, 0 }, { "net_room", &net_room, 8, 0 }, { "net_names", &net_tags, 1, 1 },
	{ "debug", &debug, 1, 0 },
};
#define CFG_NUMS (sizeof(cfg_num) / sizeof(cfg_num[0]))

static const char *const btn_names[8] = { "B", "C", "Z", "Y", "X", "A", "Start", "Mode" };
// a button's name, "Y+X" for one with Strafe's held
static const char *btn_text(int b)
{
	static char v[16];
	if (b > 15) return "none";
	int s = act_strafe();
	snprintf_(v, sizeof(v), "%s%s%s", b < 8 ? "" : s < 8 ? btn_names[s] : "Strafe", b < 8 ? "" : "+", btn_names[b & 7]);
	return v;
}
static int btn_number(const char *t)
{
	const char *p = strchr(t, '+');
	for (int b = 0; b < 8; b++) if (!strcmp(p ? p + 1 : t, btn_names[b])) return p ? b + WITH_STRAFE : b;
	return NO_BUTTON;
}

// one of the two files: what the games share, or the chosen game's own
static void cfg_write(int own)
{
	FIL fl; UINT n; char *line = (char *)scratch;
	const char *name = own ? own_cfg : CFG_NAME;
	f_mkdir(VAULT);
	if (!name[0] || f_open(&fl, name, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return;
	#define ADD(...) do { int l = strlen(line); snprintf_(line + l, sizeof(scratch) - l, __VA_ARGS__); } while (0)
	line[0] = 0;
	if (own) {
		for (int a = 0; a < acts_n; a++) ADD("button %s=%s\n", act_name(a), btn_text(act_btn[a]));
		for (int i = 0; i < ADDONS; i++) ADD("addon%d=%s\n", i + 1, addon[i]);
	}
	else ADD("game=%s\ngame_data=%s\ninstruments=%s\nserver=%s\nplayer=%s\n", last_bin, last_id, gm_name, server, player);
	for (unsigned i = own ? 0 : CFG_OWN; i < (own ? CFG_OWN : CFG_NUMS); i++) ADD("%s=%u\n", cfg_num[i].key, *cfg_num[i].v);
	f_write(&fl, line, strlen(line), &n);
	f_close(&fl);
}
static void cfg_save(void) { cfg_write(0); cfg_write(1); }

static char *file_text(const char *name)
{
	FIL f; UINT n;
	if (f_open(&f, name, FA_READ) != FR_OK) return 0;
	if (f_read(&f, scratch, sizeof(scratch) - 1, &n) != FR_OK) n = 0;
	scratch[n] = 0;
	f_close(&f);
	return (char *)scratch;
}

// The Next's own video setting (NextZXOS keeps it): scandoubler=0 is 15 kHz
// RGB for SCART, 1 is 31 kHz VGA (NEXTMegaCD's)
static __attribute__((noinline)) void next_cfg_load(void)
{
	char *l = file_text("0:/machines/next/config.ini");
	if (!l && !(l = file_text("1:/machines/next/config.ini"))) return;
	while (*l) {
		char *e = strchr(l, '\n'); if (e) *e = 0;
		char *c = strchr(l, ';'); if (c) *c = 0;
		while (*l == ' ' || *l == '\t') l++;
		if (!memcmp(l, "scandoubler", 11)) {
			char *v = strchr(l, '=');
			if (v) { v++; while (*v == ' ') v++; next_rgb = *v == '0'; }
		}
		if (!e) break;
		l = e + 1;
	}
}

static __attribute__((noinline)) void cfg_load(const char *name)
{
	char *l = file_text(name);
	if (!l) return;
	while (*l) {
		char *e = strchr(l, '\n'); if (e) *e = 0;
		char *r = strchr(l, '\r'); if (r) *r = 0;
		char *v = strchr(l, '=');
		if (v) {
			*v++ = 0;
			if (!strcmp(l, "game")) strlcpy_(last_bin, v, sizeof(last_bin));
			else if (!strcmp(l, "game_data")) strlcpy_(last_id, v, sizeof(last_id));
			else if (!strcmp(l, "instruments")) strlcpy_(gm_name, v, sizeof(gm_name));
			else if (!strcmp(l, "server")) strlcpy_(server, v, sizeof(server));
			else if (!strcmp(l, "player")) strlcpy_(player, v, sizeof(player));
			else if (!memcmp(l, "addon", 5)) { int i = l[5] - '1'; if (i >= 0 && i < ADDONS) strlcpy_(addon[i], v, PATH_LEN); }
			else if (!memcmp(l, "button ", 7)) { for (int a = 0; a < acts_n; a++) if (!strcmp(l + 7, act_name(a))) act_btn[a] = btn_number(v); }
			else for (unsigned i = 0; i < CFG_NUMS; i++) if (!strcmp(l, cfg_num[i].key)) { int x = atoi_(v); *cfg_num[i].v = x > cfg_num[i].max ? cfg_num[i].max : x; }
		}
		if (!e) break;
		l = e + 1;
	}
	if (!mouse_speed) mouse_speed = 1;
	if (!net_skill) net_skill = 1;
	if (!net_level) net_level = 1;
	if (screen_size && screen_size < 3) screen_size = 3;
}

// the chosen game's actions and its own settings, or as they are at first
static void own_load(void)
{
	game_own(cur, own_cfg, sizeof(own_cfg));
	for (int i = 0; i < CFG_OWN; i++) *cfg_num[i].v = cfg_num[i].first;
	for (int i = 0; i < ADDONS; i++) addon[i][0] = 0;
	if (own_cfg[0]) cfg_load(own_cfg);
}

// ------------------------------------------------------------ core control
// 15 kHz RGB on the VGA connector (HDMI then 480p, without the menu)
static int vga_rgb(void) { return vga_mode == 2 || (vga_mode == 0 && next_rgb == 1); }

// all the settings to the core and the game
static void apply(void)
{
	static const uint8_t vol[11] = { 0, 8, 16, 26, 38, 54, 74, 98, 128, 176, 240 };
	VIDEO = (scanlines & 3) | (aspect43 ? 8u : 0) | ((uint32_t)hdmi720 << 14);
	MISC  = (hdmi_audio ? 0 : MISC_DVI) | (vga_rgb() ? MISC_RGB15K : 0);
	uint32_t c = (cfg_shadow & CC_RUN) | CC_LOWPASS(lowpass);
	if (osd_visible() && !net_on) c |= CC_PAUSE;     // (the others play on)
	if (mono)  c |= CC_MONO;
	if (mdpad) c |= CC_MDPAD;
	cfg_shadow = c;
	CORE_CFG  = c;
	CORE_CFG2 = vol[vol_music] | ((uint32_t)vol[vol_sfx] << 8) | ((uint32_t)(opl_wide && !mono) << 16) | ((uint32_t)reverb << 17)
		| ((uint32_t)chorus << 19) | ((uint32_t)bass << 21) | ((uint32_t)treble << 25);
	GAME_SET  = (bright < 4 ? 0x44u - bright : bright - 4u) | (vsync ? 0x80 : 0) | (show_fps && debug ? 0x08 : 0) | (always_run ? 0x10 : 0) | (low_detail ? 0x20 : 0) | ((uint32_t)screen_size << 8);
	input_pad_setup(joyswap);
	input_mouse_setup(mouse, mouse_speed);
}

static void game_stop(void)
{
	cfg_shadow &= ~CC_RUN;
	apply();
	delay_ms(2);
	serve_stop();
	running = 0;
}

// the instruments: beside the core, or in the games' folder
// step: 0 the file chosen, or the first there is; 1 the one after it by name
// (round to the first); -1 the one before
static __attribute__((noinline)) void gm_find(int step)
{
	static const char *const at[] = { "0:/machines/nextdosvault", "1:/machines/nextdosvault", VAULT };
	DIR d; FILINFO fi;
	char was[48];
	strlcpy_(was, gm_name, sizeof(was));
	gm_path[0] = 0;
	for (int round = 0; round < 2 && !gm_path[0]; round++)
		for (int i = 0; i < 3; i++) {
			if (f_opendir(&d, at[i]) != FR_OK) continue;
			while (f_readdir(&d, &fi) == FR_OK && fi.fname[0]) {
				const char *e = strrchr(fi.fname, '.');
				if ((fi.fattrib & (AM_DIR | AM_HID | AM_SYS)) || !e || strcasecmp(e, ".sf2") || strlen(fi.fname) >= sizeof(gm_name)) continue;
				// (the first round looks past the name, the second at them all)
				int c = strcasecmp(fi.fname, was), b = gm_path[0] ? strcasecmp(fi.fname, gm_name) : 0;
				if (!round && (step ? c * step <= 0 : c)) continue;
				if (gm_path[0] && (step < 0 ? b <= 0 : b >= 0)) continue;
				strlcpy_(gm_name, fi.fname, sizeof(gm_name));
				snprintf_(gm_path, sizeof(gm_path), "%s/%s", at[i], gm_name);
			}
			f_closedir(&d);
		}
}

static void draw_footer(const char *text, int warn);
static void pi_say(const char *t) { draw_footer(t, 0); osd_update(); }

static int game_start(int net)
{
	const char *why = "Choose a game first";
	const char *a[ADDONS];
	status_msg[0] = 0;
	game_stop();
	net_on = net;
	net_server = net ? server : 0;
	net_player = player;
	for (int i = 0; i < ADDONS; i++) a[i] = cur >= 0 && game[cur].addons ? addon[i] : "";
	if (gen_midi) gm_find(0);
	if (cur >= 0 && game[cur].pager) pi_up(pi_say);   // (the game sees whether the Pi is there)
	gm_file = gen_midi && gm_path[0] ? gm_path : 0;
	if (cur < 0 || !game_load(cur, a, ADDONS, &why)) { strlcpy_(status_msg, why, sizeof(status_msg)); return 0; }
	serve_start();
	cfg_shadow |= CC_RUN;
	apply();
	running = 1;
	return 1;
}

static void game_choose(int g)
{
	int other = g != cur;
	net_on = 0;
	if (other) game_stop();             // (the keys it holds are let go with its own actions)
	cur = g;
	strlcpy_(last_bin, bin_name[game[g].bin], sizeof(last_bin));
	strlcpy_(last_id, game[g].id, sizeof(last_id));
	if (other) own_load();
	cfg_write(0);
}

// ------------------------------------------------------------ file list
// (NEXTMegaCD's: only the lines on the screen are held, a window of WIN
// entries in the scratch buffer, so a folder can hold any number of files)
#define WIN  13
#define SLOT 130
#define SLOTP(i) ((char *)scratch + (i) * SLOT)
#define WKEY  SLOTP(WIN)
#define WCAND SLOTP(WIN + 1)
#define FNAME(n) (SLOTP((n) - menu_top) + 1)
#define ISDIR(n) (SLOTP((n) - menu_top)[0] < 2)
#define ISNONE(n) (SLOTP((n) - menu_top)[0] == 0 && !strcmp(FNAME(n), "\x01"))
static int menu_sel, menu_top;
static int file_count, wn, wrank;
static uint8_t wmode, wkeyed;
static char cur_dir[128] = VAULT "/doom";
static int pick;                  // which add-on the file list is choosing

static const char *basename_(const char *p) { const char *s = strrchr(p, '/'); return s ? s + 1 : p; }
static char *mk_entry(char *e, int cls, const char *name) { e[0] = cls; strlcpy_(e + 1, name, SLOT - 1); return e; }
static int ecmp(const char *a, const char *b) { return a[0] != b[0] ? a[0] - b[0] : strcasecmp(a + 1, b + 1); }

static void win_add(int cls, const char *name)
{
	char *c = mk_entry(WCAND, cls, name);
	int i;
	file_count++;
	if (wkeyed) {
		int d = ecmp(c, WKEY);
		if (wmode == 2 ? d >= 0 : wmode ? d < 0 : d <= 0) { if (wmode != 2) wrank++; return; }
	}
	if (wmode != 2) {
		for (i = wn; i > 0 && ecmp(c, SLOTP(i - 1)) < 0; i--) ;
		if (i >= WIN) return;
		if (wn < WIN) wn++;
		memmove(SLOTP(i + 1), SLOTP(i), (wn - 1 - i) * SLOT);
	}
	else {
		for (i = 0; i < wn && ecmp(c, SLOTP(i)) > 0; i++) ;
		if (wn < WIN) { memmove(SLOTP(i + 1), SLOTP(i), (wn - i) * SLOT); wn++; }
		else { if (!i) return; i--; memmove(SLOTP(0), SLOTP(1), i * SLOT); }
	}
	memcpy(SLOTP(i), c, SLOT);
}

static int at_root(const char *p)
{
	if (p[0] && p[1] == ':') p += 2;
	return !p[0] || !strcmp(p, "/");
}
static int is_card_name(const char *n) { return n[0] >= '0' && n[0] < '0' + FF_VOLUMES && n[1] == ':' && !n[2]; }
// "SD card 0", or "SD0 part 2" for a card's further partitions
static const char *drive_name(const char *n)
{
	static char b[16];
	int v = n[0] - '0';
	if (v < 2) snprintf_(b, sizeof(b), "SD card %d", v);
	else snprintf_(b, sizeof(b), "SD%d part %d", VolToPart[v].pd, VolToPart[v].pt);
	return b;
}

static void win_load(const char *key, int mode)
{
	DIR d; FILINFO fi;
	wkeyed = key != 0; wmode = mode;
	if (key) memmove(WKEY, key, SLOT);
	file_count = wn = wrank = 0;
	if (addon[pick][0]) win_add(0, "\x01");               // "None": sorts first
	if (!at_root(cur_dir)) win_add(0, "..");
	else {
		// at a drive's root: the other drives (cards and their further partitions)
		int here = (cur_dir[0] && cur_dir[1] == ':') ? cur_dir[0] - '0' : home_card;
		for (int v = 0; v < FF_VOLUMES; v++)
			if (card_ok[v] && v != here) { char dn[3] = { '0' + v, ':', 0 }; win_add(0, dn); }
	}
	if (f_opendir(&d, cur_dir[0] ? cur_dir : "/") != FR_OK) return;
	while (f_readdir(&d, &fi) == FR_OK && fi.fname[0]) {
		if (fi.fattrib & (AM_HID | AM_SYS)) continue;
		int dir = (fi.fattrib & AM_DIR) != 0;
		const char *e = strrchr(fi.fname, '.');
		if (!dir && !(e && (!strcasecmp(e, ".wad") || !strcasecmp(e, ".deh")))) continue;
		win_add(dir ? 1 : 2, fi.fname);
	}
	f_closedir(&d);
}

static void win_start(const char *name)
{
	if (name) {
		win_load(mk_entry(WKEY, 2, name), 1);
		menu_top = wrank;
		if (wn) { menu_sel = menu_top; return; }
	}
	win_load(0, 0);
	menu_sel = menu_top = 0;
}

// ------------------------------------------------------------ the menu's pages
enum { PG_MAIN, PG_GAME, PG_CTRL, PG_VIDEO, PG_SOUND, PG_NET, PG_GAMES, PG_FILES, PG_BTN };
static int page;

// what an item is: a setting with names for its values, a number, another
// page, or something to do
enum { T_PICK, T_NUM, T_PAGE, T_DO };
enum { DO_START, DO_ADDON, DO_EXIT, DO_BACK, DO_GM, DO_JOIN, DO_TEXT, DO_PI };
typedef struct {
	uint8_t type, min, max, rule;       // T_PAGE, T_DO: max says which; T_DO: min is its number
	const char *icon, *label;
	uint8_t *v;
	const char *const *names;
} item_t;

static const char *const n_onoff[]  = { "off", "on" };
static const char *const n_scan[]   = { "off", "light (25%)", "medium (50%)", "dark (75%)" };
static const char *const n_shape[]  = { "square pixels", "4:3" };
static const char *const n_hdmi[]   = { "480p", "720p (VGA off)" };
static const char *const n_vga[]    = { "as Next", "31 kHz", "15 kHz RGB" };
static const char *const n_lp[]     = { "off", "light", "strong" };
static const char *const n_music[]  = { "AdLib", "General MIDI" };
static const char *const n_mono[]   = { "stereo", "mono" };
static const char *const n_wide[]   = { "as it was", "wide stereo" };
static const char *const n_much[]   = { "off", "light", "medium", "strong" };
static const char *const n_tone[]   = { "-8 dB", "-6 dB", "-4 dB", "-2 dB", "0", "+2 dB", "+4 dB", "+6 dB", "+8 dB" };
static const char *const n_dvi[]    = { "off (DVI)", "on" };
static const char *const n_port[]   = { "left port", "right port" };
static const char *const n_start[]  = { "this menu", "the last game" };
static const char *const n_detail[] = { "high", "low" };
static const char *const n_kind[]   = { "co-operative", "deathmatch", "deathmatch 2" };
static const char *const n_class[]  = { "fighter", "cleric", "mage" };

#define PAGE(ic, l, p, r)            { T_PAGE, 0, p, r, ic, l, 0, 0 }
#define DO(ic, l, d, n, r)           { T_DO, n, d, r, ic, l, 0, 0 }
#define PICK(ic, l, var, names, r)   { T_PICK, 0, sizeof(names) / sizeof(names[0]) - 1, r, ic, l, &var, names }
#define NUM(ic, l, var, lo, hi, r)   { T_NUM, lo, hi, r, ic, l, &var, 0 }
static const item_t it_main[] = {
	PAGE(IC_MACHINE, "Game", PG_GAMES, 0),
	DO(IC_FILE, "Add-on 1", DO_ADDON, 0, 0),
	DO(IC_FILE, "Add-on 2", DO_ADDON, 1, 0),
	DO(IC_RESET, "Start the game", DO_START, 0, 1),
	PAGE(IC_MACHINE, "Game options", PG_GAME, 0),
	PAGE(IC_JOYSTICK, "Controls", PG_CTRL, 0),
	PAGE(IC_VIDEO, "Picture", PG_VIDEO, 0),
	PAGE(IC_AUDIO, "Sound", PG_SOUND, 0),
	PAGE(IC_THUMB, "Internet game", PG_NET, 0),
	DO(IC_CPU, "Pi link test", DO_PI, 0, 0),
	PICK(IC_TRACK, "At start", autoload, n_start, 1),
	DO(IC_EXIT, "Exit menu", DO_EXIT, 0, 0),
};
static const item_t it_game[] = {
	PICK(IC_MACHINE, "Always run", always_run, n_onoff, 0),
	NUM(IC_VIDEO, "Screen size", screen_size, 2, 11, 0),
	PICK(IC_VIDEO, "Detail", low_detail, n_detail, 1),
	DO(IC_EXIT, "Back", DO_BACK, 0, 0),
};
static const item_t it_ctrl[] = {
	PICK(IC_JOYSTICK, "Mega Drive pads", mdpad, n_onoff, 0),
	PICK(IC_JOYSTICK, "Player 1", joyswap, n_port, 1),
	PAGE(IC_JOYSTICK, "Buttons", PG_BTN, 1),
	PICK(IC_THUMB, "Mouse", mouse, n_onoff, 0),
	NUM(IC_THUMB, "Mouse speed", mouse_speed, 1, 9, 1),
	DO(IC_EXIT, "Back", DO_BACK, 0, 0),
};
static const item_t it_video[] = {
	PICK(IC_VIDEO, "HDMI video", hdmi720, n_hdmi, 0),
	PICK(IC_VIDEO, "Shape", aspect43, n_shape, 0),
	PICK(IC_VIDEO, "Scanlines", scanlines, n_scan, 0),
	NUM(IC_VIDEO, "Brightness", bright, 0, 8, 0),
	PICK(IC_VIDEO, "Vsync", vsync, n_onoff, 0),
	PICK(IC_VIDEO, "VGA", vga_mode, n_vga, 1),
	PICK(IC_TRACK, "Show frame rate", show_fps, n_onoff, 1),
	DO(IC_EXIT, "Back", DO_BACK, 0, 0),
};
static const item_t it_sound[] = {
	PICK(IC_AUDIO, "Music", gen_midi, n_music, 0),
	DO(IC_FILE, "Instruments", DO_GM, 0, 1),
	NUM(IC_AUDIO, "Music volume", vol_music, 0, 10, 0),
	NUM(IC_AUDIO, "Effects volume", vol_sfx, 0, 10, 0),
	PICK(IC_AUDIO, "AdLib", opl_wide, n_wide, 0),
	PICK(IC_AUDIO, "Reverb", reverb, n_much, 0),
	PICK(IC_AUDIO, "Chorus", chorus, n_much, 0),
	PICK(IC_AUDIO, "Bass", bass, n_tone, 0),
	PICK(IC_AUDIO, "Treble", treble, n_tone, 0),
	PICK(IC_AUDIO, "Low-pass filter", lowpass, n_lp, 0),
	PICK(IC_AUDIO, "Sound", mono, n_mono, 0),
	PICK(IC_AUDIO, "HDMI audio", hdmi_audio, n_dvi, 1),
	DO(IC_EXIT, "Back", DO_BACK, 0, 0),
};
static const item_t it_net[] = {
	DO(IC_RESET, "Join the game", DO_JOIN, 0, 1),
	NUM(IC_FOLDER, "Room", net_room, 0, 8, 0),
	DO(IC_FILE, "Server", DO_TEXT, 0, 0),
	DO(IC_FILE, "Your name", DO_TEXT, 1, 0),
	PICK(IC_FILE, "Names over heads", net_tags, n_onoff, 1),
	PICK(IC_MACHINE, "Game", net_kind, n_kind, 0),
	NUM(IC_MACHINE, "Skill", net_skill, 1, 5, 0),
	NUM(IC_MACHINE, "Level", net_level, 1, 45, 0),
	PICK(IC_JOYSTICK, "Hexen class", net_class, n_class, 1),
	DO(IC_EXIT, "Back", DO_BACK, 0, 0),
};
#define PG(title, items) { title, items, sizeof(items) / sizeof(items[0]) }
static const struct { const char *title; const item_t *it; int n; } pages[] = {
	PG(0, it_main), PG("Game options", it_game), PG("Controls", it_ctrl), PG("Picture", it_video), PG("Sound", it_sound),
	PG("Internet game", it_net),
};

// an item that does nothing now: shown dim, and passed over
// a test item, shown only with debug=1 in nextdosvault.cfg
static int item_hidden(const item_t *i)
{
	return !debug && ((i->type == T_DO && i->max == DO_PI) || i->v == &show_fps);
}

static int item_off(const item_t *i)
{
	int rgb = vga_rgb();
	if (item_hidden(i)) return 1;
	if (i->type == T_DO && i->max == DO_ADDON) return cur < 0 || !game[cur].addons;
	if (i->type == T_DO && i->max == DO_GM) return !gen_midi;
	if (i->type == T_DO && i->max == DO_JOIN) return cur < 0 || !game[cur].net;
	if (i->type == T_PAGE && i->max == PG_BTN) return cur < 0 || !acts_n;
	if (i->v == &hdmi720) return rgb;
	if (i->v == &scanlines) return rgb || !hdmi720;
	if (i->v == &mouse_speed) return !mouse;
	if (i->v == &opl_wide) return mono;
	if (i->v == &net_class) return cur < 0 || !(game[cur].net & GH_CLASS);
	return 0;
}

static int scroll_t, scroll_on;
static int learning;              // the Controls page waits for a pad button
static const char *scrolled(const char *s, int room)
{
	int max = (int)strlen(s) - room;
	if (max <= 0) return s;
	scroll_on = 1;
	if (scroll_t > max + 10) scroll_t = 0;
	int pos = scroll_t < 5 ? 0 : scroll_t - 5;
	return s + (pos > max ? max : pos);
}

static const char *item_value(const item_t *i, int sel)
{
	static char v[18];
	if (i->type == T_PAGE && i->max == PG_NET) return 0;
	if (i->type == T_PAGE && i->max == PG_BTN) return cur >= 0 ? scrolled(game[cur].title, sel ? 19 : 99) : "choose a game";
	if (i->type == T_PAGE) return i->max != PG_GAMES ? 0 : cur >= 0 ? scrolled(game[cur].title, sel ? 22 : 99) : games_n ? "choose one" : "none found";
	if (i->type == T_DO) {
		if (i->max == DO_ADDON) { const char *a = addon[i->min]; return item_off(i) ? "" : a[0] ? scrolled(basename_(a), sel ? 18 : 99) : "none"; }
		if (i->max == DO_GM) return !gen_midi ? "" : gm_path[0] ? scrolled(gm_name, sel ? 18 : 99) : "none found";
		if (i->max == DO_JOIN) return cur < 0 ? "choose a game" : game[cur].net ? scrolled(game[cur].title, sel ? 16 : 99) : "not this one";
		if (i->max == DO_TEXT) {
			const char *t = i->min ? player : server;
			int n = strlen(t);
			if (!editing || !sel) return scrolled(t, sel ? 19 : 99);
			snprintf_(v, sizeof(v), "%s|", t + (n > 16 ? n - 16 : 0));
			return v;
		}
		return 0;
	}
	if (i->v == &vga_mode && vga_mode == 0) return vga_rgb() ? "as Next: RGB" : "as Next: 31 kHz";
	if (i->v == &hdmi720 && vga_rgb()) return "480p (VGA is RGB)";
	if (i->v == &scanlines && item_off(i)) return "(720p only)";
	if (i->v == &screen_size && screen_size < 3) return "set in the game";
	if (i->v == &net_room && !net_room) return "choose there";
	if (i->v == &net_kind && !net_kind && cur >= 0 && (game[cur].net & GH_DM)) return n_kind[1];      // (Strife)
	if (i->type == T_PICK) return i->names[*i->v];
	if (i->v == &bright && bright < 4) snprintf_(v, sizeof(v), "-%d", 4 - bright);
	else if (i->v == &net_level) snprintf_(v, sizeof(v), "%d or E%dM%d", net_level, (net_level - 1) / 9 + 1, (net_level - 1) % 9 + 1);
	else if (i->v == &bright) snprintf_(v, sizeof(v), bright > 4 ? "+%d" : "%d", bright - 4);
	else snprintf_(v, sizeof(v), "%d", *i->v);
	return v;
}

static void draw_title(const char *t)
{
	char line[40];
	snprintf_(line, sizeof(line), " %s", t ? t : VERSION);
	if (!t) strlcat_(line, "       by Tyke", sizeof(line));
	osd_print(0, line, 0);
	osd_style(0, ST_TITLE);
}

static void draw_footer(const char *text, int warn)
{
	char line[40];
	snprintf_(line, sizeof(line), " %s", text);
	osd_print(15, line, 0);
	osd_style(15, warn ? ST_WARN : ST_FOOT);
}

static void draw_menu(void)
{
	char v[40];
	osd_clear();
	scroll_on = 0;
	if (page <= PG_NET) {
		const item_t *it = pages[page].it, *s = &it[menu_sel];
		draw_title(pages[page].title);
		for (int i = 0, r = 1; i < pages[page].n; i++) {
			if (item_hidden(&it[i])) continue;
			int sel = i == menu_sel, off = item_off(&it[i]);
			const char *l = it[i].label;
			if (it[i].type == T_DO && it[i].max == DO_START && running) l = "Start the game again";
			osd_item(r, it[i].icon, l, item_value(&it[i], sel), sel, !off && it[i].type <= T_NUM);
			if (off) osd_style(r, ST_DIM);
			if (it[i].rule) osd_rule(r);
			r++;
		}
		if (page == PG_MAIN && !sd_mounted) draw_footer("No SD card (FAT32 or exFAT)", 1);
		else if (status_msg[0]) draw_footer(status_msg, 1);
		else if (editing) draw_footer("Type it, then Enter", 0);
		else if (page == PG_NET && s->type <= T_NUM && s->v != &net_class && s->v != &net_room && s->v != &net_tags) draw_footer("\x1e \x1f change   Player 1's count", 0);
		else if (s->type <= T_NUM) draw_footer(page == PG_MAIN ? "\x1e \x1f change   Esc close" : "\x1e \x1f change   Esc back", 0);
		else if (page == PG_MAIN && running && log_line[0] && s->max == DO_EXIT) draw_footer(log_line, 0);
		else draw_footer(page == PG_MAIN ? "Enter select   Esc close" : "Enter select   Esc back", 0);
	}
	else if (page == PG_BTN) {
		// the game's actions, then "Default buttons" and "Back"
		snprintf_(v, sizeof(v), "Buttons: %s", game[cur].title);
		draw_title(v);
		if (menu_sel < menu_top) menu_top = menu_sel;
		if (menu_sel >= menu_top + 14) menu_top = menu_sel - 13;
		for (int i = 0; i < 14 && menu_top + i < acts_n + 2; i++) {
			int a = menu_top + i, sel = a == menu_sel;
			if (a >= acts_n) osd_item(1 + i, a == acts_n ? IC_RESET : IC_EXIT, a == acts_n ? "Default buttons" : "Back", 0, sel, 0);
			else {
				osd_item(1 + i, IC_JOYSTICK, act_name(a), sel && learning ? "press a button" : btn_text(act_btn[a]), sel, 0);
				if (!sel && (act_btn[a] > 15 || (!mdpad && (act_btn[a] & 7) > 1))) osd_style(1 + i, ST_DIM);
			}
		}
		osd_scrollbar(1, 14, menu_top, 14, acts_n + 2);
		if (learning) draw_footer(act_key[menu_sel] == 0x38 ? "Press a button" : "Press it, or hold Strafe and it", 0);
		else draw_footer(menu_sel < acts_n ? "Enter set   \x1e none   Esc back" : "Enter select   Esc back", 0);
	}
	else if (page == PG_GAMES) {
		draw_title("Choose a game");
		if (menu_sel < menu_top) menu_top = menu_sel;
		if (menu_sel >= menu_top + 14) menu_top = menu_sel - 13;
		for (int i = 0; i < 14 && menu_top + i < games_n; i++) {
			int n = menu_top + i;
			const char *f = strrchr(game[n].id, '/');       // (its name, without a folder's)
			osd_item(1 + i, n == cur ? IC_CHECK : IC_MACHINE, game[n].title, game[n].id[0] == '*' ? "" : f ? f + 1 : game[n].id, n == menu_sel, 0);
		}
		osd_scrollbar(1, 14, menu_top, 14, games_n);
		if (!games_n) osd_item(2, 0, "No games on the SD cards", 0, 0, 0);
		draw_footer("Enter start   Esc back", 0);
	}
	else {
		snprintf_(v, sizeof(v), "Choose: add-on %d", pick + 1);
		draw_title(v);
		for (int i = 0; i < WIN; i++) {
			int n = menu_top + i;
			if (i >= wn) break;
			const char *ic = ISNONE(n) ? IC_EJECT : ISDIR(n) ? (strcmp(FNAME(n), "..") ? IC_FOLDER : IC_PARENT) : IC_FILE;
			const char *nm = ISNONE(n) ? "None" : !strcmp(FNAME(n), "..") ? "Parent folder" :
			                 is_card_name(FNAME(n)) ? drive_name(FNAME(n)) : FNAME(n);
			if (n == menu_sel) { strlcpy_(v, scrolled(nm, 28), 29); nm = v; }
			osd_item(2 + i, ic, nm, 0, n == menu_sel, 0);
		}
		osd_scrollbar(2, WIN, menu_top, WIN, file_count);
		snprintf_(v, sizeof(v), " %s", cur_dir[0] ? cur_dir : "/");
		osd_print(1, v, 0);
		osd_style(1, ST_DIM);
		osd_rule(1);
		if (!file_count) osd_item(3, 0, "No WAD files here", 0, 0, 0);
		draw_footer(".wad and .deh files", 0);
	}
	osd_update();
}

static void go_page(int p, int sel) { page = p; menu_sel = sel; menu_top = 0; learning = 0; input_pad_learn(0); }

// back on the page before, at the item that led here
static void go_back(void)
{
	int from = page, n = 0;
	if (from == PG_BTN) {
		while (it_ctrl[n].type != T_PAGE) n++;
		go_page(PG_CTRL, n);
		return;
	}
	if (from == PG_FILES) n = 1 + pick;
	else for (int i = 0; i < pages[PG_MAIN].n; i++) if (it_main[i].type == T_PAGE && it_main[i].max == from) n = i;
	go_page(PG_MAIN, n);
}

static void menu_open(void)
{
	input_release_all();
	osd_show(1);
	apply();                    // (the game's time stands still)
	go_page(PG_MAIN, 0);
	draw_menu();
}

static void menu_close(void)
{
	learning = editing = 0;
	input_pad_learn(0);
	osd_show(0);
	apply();
}

static void open_files(int a)
{
	pick = a;
	page = PG_FILES;
	const char *path = addon[a];
	if (path[0]) {
		strlcpy_(cur_dir, path, sizeof(cur_dir));
		char *s = strrchr(cur_dir, '/'); if (s) *s = 0; else cur_dir[0] = 0;
	}
	DIR d; if (f_opendir(&d, cur_dir[0] ? cur_dir : "/") != FR_OK) strcpy(cur_dir, VAULT); else f_closedir(&d);
	win_start(path[0] ? basename_(path) : 0);
}

static void start_from_menu(int net)
{
	draw_footer("Loading...", 0); osd_update();
	if (game_start(net)) menu_close(); else { go_page(PG_MAIN, 0); draw_menu(); }
}

static void gm_changed(int step)
{
	if (gen_midi) gm_find(step);
	if (gen_midi && !gm_path[0]) strlcpy_(status_msg, "Needs a .sf2 file: see README", sizeof(status_msg));
	else if (running) strlcpy_(status_msg, "From the game's next start", sizeof(status_msg));
}

static void item_key(int k)
{
	const item_t *i = &pages[page].it[menu_sel];
	int n = pages[page].n, enter = k == MK_ENTER;
	status_msg[0] = 0;
	switch (k) {
	case MK_UP:   do menu_sel = (menu_sel + n - 1) % n; while (item_off(&pages[page].it[menu_sel])); break;
	case MK_DOWN: do menu_sel = (menu_sel + 1) % n;     while (item_off(&pages[page].it[menu_sel])); break;
	case MK_ESC: case MK_BACK: if (page == PG_MAIN) { if (running) menu_close(); return; } go_back(); break;
	case MK_LEFT: case MK_RIGHT: case MK_ENTER:
		if (item_off(i)) break;
		if (i->type == T_PICK || i->type == T_NUM) {
			int x = *i->v;
			if (i->v == &screen_size && x < 3) x = 2;        // (2 is shown as the game's own)
			x += k == MK_LEFT ? -1 : 1;
			if (i->type == T_PICK || i->v == &screen_size) x = x < i->min ? i->max : x > i->max ? i->min : x;
			else x = x < i->min ? i->min : x > i->max ? (enter ? i->min : i->max) : x;
			if (i->v == &screen_size && x < 3) x = 0;
			*i->v = x;
			int own = 0;
			while (own < (int)CFG_NUMS && cfg_num[own].v != i->v) own++;
			apply(); cfg_write(own < CFG_OWN);
			if (i->v == &gen_midi) gm_changed(0);
		}
		else if (i->type == T_PAGE) {
			if (k == MK_LEFT) break;
			if (i->max == PG_GAMES) {
				draw_footer("Looking for games...", 0); osd_update();
				games_scan();
				cur = game_find(last_bin, last_id);
				go_page(PG_GAMES, cur > 0 ? cur : 0);
			}
			else { if (i->max == PG_SOUND && gen_midi) gm_find(0); go_page(i->max, 0); }
		}
		else switch (i->max) {
		case DO_START: if (enter) { start_from_menu(0); return; } break;
		case DO_JOIN:  if (enter) { start_from_menu(1); return; } break;
		case DO_TEXT:  editing = 1; break;
		case DO_ADDON:
			if (k == MK_LEFT) { addon[i->min][0] = 0; cfg_save(); }
			else open_files(i->min);
			break;
		case DO_EXIT:  if (enter && running) { menu_close(); return; } break;
		case DO_BACK:  if (enter) go_back(); break;
		case DO_PI:    if (enter) pi_test(); break;
		case DO_GM:    gm_changed(k == MK_LEFT ? -1 : 1); cfg_save(); break;
		}
		break;
	}
	draw_menu();
}

// typing a text: on the pad, up and down change the last letter, left takes it
// out and right adds one
static void text_key(int k)
{
	static const char set[] = "abcdefghijklmnopqrstuvwxyz0123456789.-:";
	int name = pages[page].it[menu_sel].min, n, max = name ? sizeof(player) - 1 : sizeof(server) - 1;
	char *t = name ? player : server;
	n = strlen(t);
	if (k == MK_ENTER || k == MK_ESC) { editing = 0; if (n) cfg_write(0); else cfg_load(CFG_NAME); }
	else if (k == MK_LEFT || k == MK_BACK) { if (n) t[n - 1] = 0; }
	else if (n && (k == MK_UP || k == MK_DOWN)) {
		const char *c = strchr(set, tolower(t[n - 1]));
		int i = c ? c - set : 0, m = sizeof(set) - 1;
		t[n - 1] = set[(i + (k == MK_UP ? 1 : m - 1)) % m];
	}
	else if (n < max) { t[n] = k < 0x100 ? k : n ? t[n - 1] : 'a'; t[n + 1] = 0; }
	draw_menu();
}

static void btn_key(int k)
{
	int n = acts_n + 2;
	switch (k) {
	case MK_UP:    menu_sel = (menu_sel + n - 1) % n; break;
	case MK_DOWN:  menu_sel = (menu_sel + 1) % n; break;
	case MK_ESC: case MK_BACK: go_back(); break;
	case MK_LEFT:  if (menu_sel < acts_n) { act_btn[menu_sel] = NO_BUTTON; cfg_write(1); } break;
	case MK_ENTER:
		if (menu_sel < acts_n) { learning = 1; input_pad_learn(act_key[menu_sel] == 0x38 ? 2 : 1); }
		else if (menu_sel == acts_n) { act_default(); cfg_write(1); }
		else go_back();
		break;
	}
	draw_menu();
}

static void games_key(int k)
{
	switch (k) {
	case MK_UP:    if (menu_sel > 0) menu_sel--; break;
	case MK_DOWN:  if (menu_sel < games_n - 1) menu_sel++; break;
	case MK_LEFT:  menu_sel = menu_sel > 13 ? menu_sel - 13 : 0; break;
	case MK_RIGHT: if (games_n) menu_sel = menu_sel + 13 < games_n ? menu_sel + 13 : games_n - 1; break;
	case MK_ESC: case MK_BACK: go_back(); break;
	case MK_ENTER: if (games_n) { game_choose(menu_sel); start_from_menu(0); return; } break;
	default:       // a letter: the next game that starts with it
		for (int i = 1; i <= games_n; i++) { int n = (menu_sel + i) % games_n; if (tolower(game[n].title[0]) == k) { menu_sel = n; break; } }
	}
	draw_menu();
}

static void files_key(int k)
{
	switch (k) {
	case MK_UP:
		if (menu_sel <= 0) break;
		if (--menu_sel < menu_top) {
			int e = menu_top + wn - 1;
			win_load(SLOTP(wn - 1), 2); menu_top = e - wn;
			if (wn < WIN) { win_load(0, 0); menu_top = 0; }
		}
		break;
	case MK_DOWN:
		if (menu_sel >= file_count - 1) break;
		if (++menu_sel >= menu_top + wn) { win_load(SLOTP(0), 0); menu_top++; }
		break;
	case MK_LEFT:
		if (menu_top < WIN) win_start(0);
		else { win_load(SLOTP(0), 2); menu_top -= wn; menu_sel = menu_top; }
		break;
	case MK_RIGHT:
		if (menu_top + wn < file_count) { menu_top += wn; win_load(SLOTP(wn - 1), 0); menu_sel = menu_top; }
		else if (file_count) menu_sel = file_count - 1;
		break;
	case MK_ESC: case MK_BACK: go_back(); break;
	case MK_ENTER:
		if (!file_count) break;
		if (ISNONE(menu_sel)) { addon[pick][0] = 0; go_back(); cfg_save(); }
		else if (ISDIR(menu_sel)) {
			if (!strcmp(FNAME(menu_sel), "..")) { char *s = strrchr(cur_dir, '/'); if (s) *s = 0; }
			else if (is_card_name(FNAME(menu_sel))) strlcpy_(cur_dir, FNAME(menu_sel), sizeof(cur_dir));
			else { strlcat_(cur_dir, "/", sizeof(cur_dir)); strlcat_(cur_dir, FNAME(menu_sel), sizeof(cur_dir)); }
			win_start(0);
		}
		else {
			snprintf_(addon[pick], PATH_LEN, "%s/%s", cur_dir, FNAME(menu_sel));
			go_back();
			cfg_save();
			strlcpy_(status_msg, "Start the game to use it", sizeof(status_msg));
		}
		break;
	default:
		if (k > 0 && k < 0x100) { char l[2] = { (char)k, 0 }; win_start(l); }
		break;
	}
	draw_menu();
}

static __attribute__((noinline)) void menu_key(int k)
{
	scroll_t = 0;
	if (learning) {
		// (Esc stops waiting; anything else is ignored until the press comes)
		if (k == MK_ESC || k == MK_BACK) { learning = 0; input_pad_learn(0); }
		draw_menu();
	}
	else if (editing) text_key(k);
	else if (page <= PG_NET) item_key(k);
	else if (page == PG_BTN) btn_key(k);
	else if (page == PG_GAMES) games_key(k);
	else files_key(k);
}

// The menu with a joystick: directions move (repeating while held),
// fire 1 = Enter, fire 2 = back.  Either port.
static void joy_menu_poll(void)
{
	static uint32_t prev, t_next;
	uint32_t in = INPUTS, j = (in & 0x3F) | ((in >> 8) & 0x3F);
	uint32_t now = millis(), pressed = j & ~prev;
	prev = j;
	if (learning || input_pads_held()) return;
	if (pressed & 0x08) input_menu_push(MK_UP);
	if (pressed & 0x04) input_menu_push(MK_DOWN);
	if (pressed & 0x02) input_menu_push(MK_LEFT);
	if (pressed & 0x01) input_menu_push(MK_RIGHT);
	if (pressed & 0x10) input_menu_push(MK_ENTER);
	if (pressed & 0x20) input_menu_push(MK_ESC);
	if (pressed & 0x0F) t_next = now + 400;
	else if ((j & 0x0C) && (int32_t)(now - t_next) >= 0) {
		input_menu_push((j & 0x08) ? MK_UP : MK_DOWN);
		t_next = now + 80;
	}
}

// the pad button the Buttons page waits for: the action that had it takes
// the one this action had
static void learn_poll(void)
{
	if (!learning) return;
	int b = input_pad_learnt();
	if (b < 0) return;
	int a = menu_sel, was = act_btn[a], o = act_of(b);
	if (o >= 0 && o != a) act_btn[o] = act_key[o] == 0x38 && was > 7 ? NO_BUTTON : was;   // (Strafe can't be held with itself)
	act_btn[a] = b;
	if ((o = act_of(act_strafe() + WITH_STRAFE)) >= 0 && act_strafe() < 8) act_btn[o] = NO_BUTTON;
	learning = 0;
	cfg_write(1);
	draw_menu();
}

// ------------------------------------------------------------ main
// the card with the WAD files: the one with more games, or the one the Next
// starts from if they are equal
static __attribute__((noinline)) void pick_home_card(void)
{
	int n[2] = { -1, -1 };
	for (int c = 0; c < 2; c++) {
		if (!card_ok[c]) continue;
		f_chdrive(c ? "1:" : "0:");
		games_scan();
		n[c] = games_with_data();
	}
	home_card = n[1] > n[0];
	f_chdrive(home_card ? "1:" : "0:");
}

int main(void)
{
	POST = 0x01;
	printf_("\n" VERSION "\n");
	CORE_CFG = 0;
	apply();
	osd_show(0);
	input_init();

	for (int tries = 0; tries < 3 && !card_ok[0]; tries++) {
		card_ok[0] = f_mount(&fs[0], "0:", 1) == FR_OK;
		if (!card_ok[0]) delay_ms(200);
	}
	card_ok[1] = f_mount(&fs[1], "1:", 1) == FR_OK;
	// a card's further partitions (an exFAT one beside the Next's FAT32 one, say);
	// none on a card without a partition table
	for (int v = 2; v < FF_VOLUMES; v++) {
		int c = VolToPart[v].pd;
		if (!card_ok[c] || fs[c].volbase == 0) continue;
		char dn[3] = { '0' + v, ':', 0 };
		card_ok[v] = f_mount(&fs[v], dn, 1) == FR_OK;
		if (card_ok[v] && fs[v].volbase == fs[c].volbase) { f_unmount(dn); card_ok[v] = 0; }   // the card's first again
	}
	sd_mounted = card_ok[0] | card_ok[1];
	pick_home_card();
	POST = sd_mounted ? 0x02 : 0x42;
	if (sd_mounted) { next_cfg_load(); cfg_load(CFG_NAME); games_scan(); cur = game_find(last_bin, last_id); own_load(); }
	apply();

	if (!(sd_mounted && autoload && cur >= 0 && game_start(0))) menu_open();

	for (;;) {
		input_poll();
		serve_poll();
		POST = 0x80 | ((millis() >> 9) & 0x3F);
		if (serve_exited(status_msg, sizeof(status_msg))) {
			char why[34]; strlcpy_(why, status_msg, sizeof(why));
			game_stop();
			if (!osd_visible()) menu_open();
			strlcpy_(status_msg, why, sizeof(status_msg));
			draw_menu();
		}
		if (input_take_menu_toggle()) { if (!osd_visible()) menu_open(); else if (running) menu_close(); }
		if (input_take_reset() && cur >= 0) { if (game_start(net_on)) { if (osd_visible()) menu_close(); } else menu_open(); }
		if (osd_visible()) {
			joy_menu_poll();
			learn_poll();
			int k; while ((k = input_menu_key())) menu_key(k);
			static uint32_t scroll_next;
			if (scroll_on && osd_visible() && (int32_t)(millis() - scroll_next) >= 0) {
				scroll_next = millis() + 220;
				scroll_t++;
				draw_menu();
			}
		}
	}
}
