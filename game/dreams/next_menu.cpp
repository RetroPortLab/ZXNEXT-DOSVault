// NEXTDOSVAULT: what comes before the tables: the game's own slides the first time,
// and a menu of its pictures and letters, out of the player's files (SELECT.VGA,
// HIGHSCOR.VGA, their colours in PD.EXE; the slides', in PDPCINTR.EXE).
// GPL-3.0 or later
#include "next_dreams.h"
#include <stdio.h>

// ------------------------------------------------------------ a page in full colour, then in the 256 best for it
static uint16_t *page;                      // 320 x 200, 5 bits a gun; FRAME: the colour that beats
enum { FRAME = 0x8000 };
static uint8_t rgb[768];
static constexpr uint16_t pack(int r, int g, int b) { return (r >> 3) << 10 | (g >> 3) << 5 | b >> 3; }
static void page_show()
{
	void *mark = next_mark();
	uint16_t *count = (uint16_t *)next_alloc(0x8000 * 2);
	uint8_t *place = (uint8_t *)next_alloc(0x8000);
	uint16_t *used = (uint16_t *)next_alloc(0x8000 * 2);
	int n = 0;
	for (int i = 0; i < 64000; i++) if (!(page[i] & FRAME) && !count[page[i]]++) used[n++] = page[i];
	const int keep = n < 254 ? n : 254;
	for (int k = 0; k < keep; k++) {        // the most used come first, each with a place of its own
		int best = k;
		if (n > keep) for (int i = k + 1; i < n; i++) if (count[used[i]] > count[used[best]]) best = i;
		uint16_t c = used[best]; used[best] = used[k]; used[k] = c;
		place[c] = k + 1;
		const int r = c >> 10, g = c >> 5 & 31, b = c & 31;
		uint8_t *p = rgb + (k + 1) * 3;
		p[0] = r << 3 | r >> 2; p[1] = g << 3 | g >> 2; p[2] = b << 3 | b >> 2;
	}
	for (int i = keep; i < n; i++) {        // the others go to the nearest of them
		const int c = used[i], r = c >> 10, g = c >> 5 & 31, b = c & 31;
		int near = 0, least = 1 << 30;
		for (int k = 0; k < keep; k++) {
			const int o = used[k], dr = (o >> 10) - r, dg = (o >> 5 & 31) - g, db = (o & 31) - b, d = dr * dr * 2 + dg * dg * 4 + db * db;
			if (d < least) { least = d; near = k + 1; }
		}
		place[c] = near;
	}
	for (int i = 0; i < 64000; i++) screen[i] = page[i] & FRAME ? 255 : place[page[i]];
	rgb[0] = rgb[1] = rgb[2] = 0;
	next_release(mark);
}
static void palette(int level)              // of 256
{
	static uint8_t p[768];
	for (int i = 0; i < 768; i++) p[i] = rgb[i] * level >> 8;
	ng_palette(p);
}

// ------------------------------------------------------------ the pictures
struct Picture { uint8_t *pixels, rgb[768]; };
static void colours(Picture &o, const uint8_t *six, int count)
{
	memset(o.rgb, 0, sizeof o.rgb);
	for (int i = 0; i < count * 3; i++) o.rgb[i] = (six[i] & 63) << 2 | (six[i] & 63) >> 4;
}
static void take(const char *name, Picture &o)
{
	File f = next_load(name, 0);
	if (f.size != 64000) next_fail("a picture of the game's is of another edition");
	o.pixels = f.data;
}
static void put(const Picture &p, int y, int h, int light)
{
	uint16_t of[256];
	for (int i = 0; i < 256; i++) of[i] = pack(p.rgb[i * 3] * light >> 8, p.rgb[i * 3 + 1] * light >> 8, p.rgb[i * 3 + 2] * light >> 8);
	for (int i = y * 320; i < (y + h) * 320; i++) page[i] = of[p.pixels[i]];
}
static const uint8_t *letters;              // 320 across, 8 x 10 each
static void text(int x, int y, const char *t, uint16_t colour)
{
	static const char order[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ-/";
	for (; *t; t++, x += 8) {
		const char *o = strchr(order, *t);
		if (!o) continue;
		for (int j = 0; j < 10; j++) for (int i = 0; i < 8; i++)
			if (letters[j * 320 + (o - order) * 8 + i]) page[(y + j) * 320 + x + i] = colour;
	}
}
static int width(const char *t) { return strlen(t) * 8; }
static void fill(uint16_t c) { for (int i = 0; i < 64000; i++) page[i] = c; }

// ------------------------------------------------------------ waiting for the next frame, and keys
static uint32_t due;
static void beat()
{
	ng_show(screen, 1);
	due += 16667;
	if ((int32_t)(NG_US - due) > 100000) due = NG_US;
	while ((int32_t)(NG_US - due) < 0) ;
}
static int pressed()                        // a key that went down, or 0
{
	int code; bool down;
	while (next_key(code, down)) if (down) return code;
	return 0;
}

// ------------------------------------------------------------ the slides
static int slide(const char *name, const uint8_t *six, int count, int frames)
{
	static Picture o;
	void *mark = next_mark();
	take(name, o);
	colours(o, six, count);
	memcpy(rgb, o.rgb, 768);
	memcpy(screen, o.pixels, 64000);
	next_release(mark);
	int key = 0;
	for (int f = 0; f < frames + 32 && !key; f++) {
		palette(f < 16 ? f * 16 : frames + 32 - f < 16 ? (frames + 32 - f) * 16 : 256);
		beat();
		key = pressed();
	}
	return key;
}
static void slides()
{
	void *mark = next_mark();
	File f = next_load("pdpcintr.exe", 0);
	if (f.size < 0x200 + 0x2FE0) return next_release(mark);
	const uint8_t *image = f.data + 0x200;
	if (!slide("company.vga", image + 0x27A0, 64, 120) && !slide("spider.vga", image + 0x2860, 256, 150) &&
	    !slide("presents.vga", image + 0x2B60, 256, 60) && !slide("digital.vga", image + 0x2E60, 64, 120))
		slide("pinball.vga", image + 0x2F20, 64, 700);
	next_release(mark);
}

// ------------------------------------------------------------ the menu
enum { SCORES = 4, OPTIONS, QUIT };
static void frame_round(int x, int y, int w, int h)
{
	for (int t = 1; t <= 2; t++) {
		for (int i = x - t; i < x + w + t; i++) if ((unsigned)i < 320) { if (y >= t) page[(y - t) * 320 + i] = FRAME; if (y + h + t - 1 < 200) page[(y + h + t - 1) * 320 + i] = FRAME; }
		for (int j = y - t; j < y + h + t; j++) if ((unsigned)j < 200) { if (x >= t) page[j * 320 + x - t] = FRAME; if (x + w + t - 1 < 320) page[j * 320 + x + w + t - 1] = FRAME; }
	}
}
static Picture tables, board;
static constexpr uint16_t WHITE = pack(255, 255, 255), GREY = pack(120, 120, 130), GOLD = pack(255, 200, 60);
static void menu_page(int at)
{
	static const char *const what[] = { "HI-SCORES", "OPTIONS", "QUIT" };
	static const int x[] = { 30, 144, 246 };
	fill(0);
	for (int i = 0; i < 4; i++) put(tables, i * 45, 44, i == at ? 256 : 110);
	for (int i = 0; i < 3; i++) {
		text(x[i], 186, what[i], at == SCORES + i ? WHITE : GREY);
		if (at == SCORES + i) frame_round(x[i] - 3, 184, width(what[i]) + 5, 13);
	}
	if (at < 4) frame_round(2, at * 45 + 2, 316, 40);
}
static void beating(int f)                  // the frame's colour
{
	int k = f & 63;
	k = k < 32 ? k : 63 - k;
	rgb[765] = 150 + k * 3; rgb[766] = 90 + k * 5; rgb[767] = 40;
	palette(256);
}
static void scores()
{
	static const struct { short x, y; } where[4] = { { 31, 63 }, { 191, 63 }, { 31, 127 }, { 191, 127 } };
	put(board, 0, 180, 256);
	for (int i = 180 * 320; i < 64000; i++) page[i] = 0;
	for (int t = 0; t < 4; t++) for (int r = 0; r < 4; r++) {
		const uint8_t *b = best[t][r];
		char s[16];
		for (int i = 0; i < 3; i++) s[i] = b[i] < 'a' ? b[i] : ' ';
		s[3] = 0;
		text(where[t].x, where[t].y + r * 11, s, WHITE);
		int seen = 0;
		for (int d = 0; d < 12; d++) {
			const int v = b[3 + d / 2] >> (d & 1 ? 0 : 4) & 15;
			if (v || d == 11) seen = 1;
			s[d] = seen ? '0' + v : ' ';
		}
		s[12] = 0;
		text(where[t].x + 26, where[t].y + r * 11, s, GOLD);
	}
	page_show();
	palette(256);
	do beat(); while (!pressed());
}
static void options()
{
	static const char *const what[] = { "BALLS", "TABLE ANGLE", "MUSIC", "BACK" };
	int at = 0, f = 0;
	for (bool again = true;; f++) {
		if (again) {
			const char *value[] = { settings.five ? "5" : "3", settings.angle == 1 ? "LOW" : "HIGH", settings.music == 1 ? "ON" : "OFF", "" };
			fill(pack(24, 24, 64));
			text(160 - 28, 14, "OPTIONS", GOLD);
			for (int i = 0; i < 4; i++) {
				text(50, 56 + i * 28, what[i], i == at ? WHITE : GREY);
				text(210, 56 + i * 28, value[i], i == at ? WHITE : GREY);
				if (i == at) frame_round(44, 51 + i * 28, 232, 20);
			}
			page_show();
			again = false;
		}
		beating(f);
		beat();
		const int k = pressed();
		if (!k) continue;
		again = true;
		const bool take = k == K_ENTER || k == K_SPACE;
		if (k == K_ESC || (at == 3 && take)) break;
		if (k == K_UP) at = (at + 3) % 4;
		else if (k == K_DOWN) at = (at + 1) % 4;
		else if (take || k == K_RIGHT || k == K_LEFT) {
			if (at == 0) settings.five ^= 1;
			if (at == 1) settings.angle ^= 3;
			if (at == 2) settings.music ^= 3;
		}
	}
	next_save_settings();
}

int next_menu(int table)
{
	static bool opened;
	void *mark = next_mark();
	due = NG_US;
	page = (uint16_t *)next_alloc(320 * 200 * 2);
	const bool first = !opened && next_option("noslides") == nullptr;
	opened = true;
	MusicDriver *music = new (next_alloc(sizeof(MusicDriver))) MusicDriver;
	void *tune = next_mark();
	auto play = [&](const char *name) {
		{ Held held; next_music = nullptr; }
		next_release(tune);
		File mod = next_load(name, 16);
		if (music->load(encore::ByteView(mod.data, mod.size))) { music->volume(256); music->start(); next_music = music; }
	};
	if (first) { play("intro.mod"); slides(); }
	play("select.mod");
	{
		File exe = next_load("pd.exe", 0);
		if (exe.size < 0x400 + 0x173D0 || memcmp(exe.data + 0x400 + 0xFDBB, "hiscores", 8)) next_fail("PD.EXE is not the first DOS edition's (1993)");
		uint8_t *const g = exe.data + 0x400 + 0x13F00;
		uint8_t *copy = (uint8_t *)next_alloc(3200);
		memcpy(copy, g + 3200, 3200);
		letters = copy;
		if (!best[0][0][0]) memcpy(best, exe.data + 0x400 + 0xFFF2, sizeof best);     // (the first best scores)
		colours(tables, g + 0x2E50, 256);
		colours(board, g + 0x3150, 256);
		take("select.vga", tables);
		take("highscor.vga", board);
	}
	int at = table, last = table, chosen = -2;
	for (int f = 0; chosen == -2; f++) {
		static bool again;
		if (!f) again = true;
		if (again) { menu_page(at); page_show(); again = false; }
		beating(f);
		beat();
		int k = pressed();
		if (!k) continue;
		again = true;
		if (k >= 0x3B && k <= 0x3E) k -= 0x3B - 2;
		if (k >= 2 && k <= 5) { chosen = k - 2; continue; }
		if (k == K_UP) at = at > 4 ? last : at == 4 ? 3 : at ? at - 1 : SCORES;
		else if (k == K_DOWN) at = at < 4 ? at + 1 : 0;
		else if (k == K_LEFT) at = at < 4 ? at : at == SCORES ? QUIT : at - 1;
		else if (k == K_RIGHT) at = at < 4 ? at : at == QUIT ? SCORES : at + 1;
		else if (k == K_ESC) at = QUIT;
		if (at < 4) last = at;
		if (k == K_ENTER || k == K_SPACE) {
			if (at < 4) chosen = at;
			else if (at == SCORES) scores();
			else if (at == OPTIONS) options();
			else chosen = -1;
		}
	}
	for (int l = 256; l > 0; l -= 16) { palette(l); if (next_music) music->volume(l); beat(); }
	{ Held held; next_music = nullptr; }
	next_release(mark);
	return chosen;
}
