// NEXTDOSVAULT: what comes before the tables: the game's own slides and title the
// first time, and a menu for the Next's 320 x 200 made of the game's pictures and
// letters, out of the player's INTRO.PRG.
// GPL-3.0 or later
#include "next_pinball.h"
#include <stdio.h>

// ------------------------------------------------------------ a page in full colour, then in the 256 best for it
static uint16_t *page;                      // 320 x 200, 5 bits a gun; FRAME: the colour that beats
enum { FRAME = 0x8000 };
static uint8_t rgb[768];
static inline uint16_t pack(int r, int g, int b) { return (r >> 3) << 10 | (g >> 3) << 5 | b >> 3; }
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
static File intro;
static const uint8_t *found[20];
static int founds;
enum { LETTERS = 0, LOGO = 2, PRESENTS = 3, FRONTLINE = 4, BANNER1 = 7, CENTURY = 13, ILLUSIONS = 15 };
static bool take(int i, Picture &o, uint8_t *to = nullptr, int most = 9999)
{
	if (i >= founds) next_fail("INTRO.PRG is of another edition");
	return next_picture(found[i], intro.data + intro.size, o, to, most);
}
// w x h of a picture's upper left corner to a place on the page, each dot the middle of those it stands for
static void shrink(const Picture &p, int sx, int sy, int sw, int sh, int x, int y, int w, int h, int light, bool clear = false)
{
	for (int j = 0; j < h; j++)
		for (int i = 0; i < w; i++) {
			int r = 0, g = 0, b = 0, n = 0;
			for (int v = 0; v < 4; v++) {
				const uint8_t *row = p.pixels + (sy + (j * 4 + v) * sh / (h * 4)) * p.w + sx;
				for (int u = i * sw / w; u < (i + 1) * sw / w; u++) {
					if (row[u]) { const uint8_t *c = p.rgb + row[u] * 3; r += c[0]; g += c[1]; b += c[2]; }
					else if (!clear) { r += p.rgb[0]; g += p.rgb[1]; b += p.rgb[2]; }
					else n += 0;
					n++;
				}
			}
			if (!n) continue;
			if (clear && !(r | g | b)) continue;
			page[(y + j) * 320 + x + i] = pack(r / n * light >> 8, g / n * light >> 8, b / n * light >> 8);
		}
}
static Picture letters;
enum { LETTER_W = 10, LETTER_H = 14 };
static void text(int x, int y, const char *t, int light = 256)
{
	static const char order[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ.:->";
	for (; *t; t++, x += LETTER_W) {
		if (*t == ',') {                    // (the game's letters have none)
			for (int i = 0; i < 4; i++) page[(y + 11 + i) * 320 + x + 1 - i / 2] = page[(y + 11 + i) * 320 + x + 2 - i / 2] = pack(150 * light >> 8, 150 * light >> 8, 180 * light >> 8);
			x -= 5;
			continue;
		}
		const char *o = strchr(order, *t);
		if (!o || !*t) continue;
		const int i = o - order;
		shrink(letters, i % 20 * 32, i / 20 * 14, 20, 14, x, y, 10, 14, light, true);
	}
}
static int width(const char *t) { int w = 0; for (; *t; t++) w += *t == ',' ? LETTER_W - 5 : LETTER_W; return w; }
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
static int slide(int upper, int lower, int second, int seconds)
{
	static Picture o;
	void *mark = next_mark();
	uint8_t *tall = (uint8_t *)next_alloc(320 * 460);
	take(upper, o, tall, 200);
	int rows = o.h;
	if (lower) { take(lower, o, tall + second * 320, 200); rows = second + o.h; take(upper, o, tall, second); }
	memcpy(rgb, o.rgb, 768);
	if (lower && rows > 240) rows = 240;    // (what the original's screen showed)
	if (rows < 200) rows = 200;
	const int frames = seconds * 60, spare = rows - 200;
	int key = 0;
	for (int f = 0; f < frames && !key; f++) {
		// a slide is higher than the screen: it passes from its top to its foot
		int top = f < 60 ? 0 : f > frames - 90 ? spare : spare * (f - 60) / (frames - 150);
		memcpy(screen, tall + top * 320, 64000);
		palette(f < 32 ? f * 8 : frames - f < 32 ? (frames - f) * 8 : 256);
		beat();
		key = pressed();
	}
	next_release(mark);
	return key;
}
static int title()
{
	static Picture o;
	void *mark = next_mark();
	take(LOGO, o);
	const uint8_t *c = o.rgb + o.pixels[0] * 3;
	fill(pack(c[0], c[1], c[2]));
	shrink(o, 0, 0, 640, 178, 0, 34, 320, 89, 256);
	next_release(mark);
	const char *t = "PRESS ENTER";
	text(160 - width(t) / 2, 150, t, 200);
	page_show();
	int key = 0;
	for (int f = 0; !key && f < 40 * 60; f++) {
		if (f <= 32) palette(f * 8);
		beat();
		key = pressed();
	}
	return key;
}

// ------------------------------------------------------------ the menu

static void frame_round(int x, int y, int w, int h)
{
	for (int t = 1; t <= 2; t++) {
		for (int i = x - t; i < x + w + t; i++) if ((unsigned)i < 320) { if (y >= t) page[(y - t) * 320 + i] = FRAME; if (y + h + t - 1 < 200) page[(y + h + t - 1) * 320 + i] = FRAME; }
		for (int j = y - t; j < y + h + t; j++) if ((unsigned)j < 200) { if (x >= t) page[j * 320 + x - t] = FRAME; if (x + w + t - 1 < 320) page[j * 320 + x + w + t - 1] = FRAME; }
	}
}
static void score_text(const Score &s, char *to)
{
	int seen = 0;
	for (int d = 0; d < 12; d++) {
		if (s.digits[d] || d == 11) seen = 1;
		if (!seen) continue;
		*to++ = '0' + s.digits[d] % 10;
		if (d < 11 && d % 3 == 2) *to++ = ',';
	}
	*to = 0;
}
static Picture banner[4];
static void menu_page(int at, int table)    // at: 0-3 the tables, 4 options, 5 quit
{
	fill(0);
	for (int i = 0; i < 4; i++) {
		const int x = 10 + (i & 1) * 156, y = 5 + (i >> 1) * 68;
		shrink(banner[i], 0, 0, 432, 95, x, y, 144, 63, i == at ? 256 : 150);
		if (i == at) frame_round(x, y, 144, 63);
	}
	for (int i = 0; i < 4; i++) {
		char t[24];
		snprintf(t, 4, "%.3s", (const char *)best[table][i].name);
		for (char *c = t; *c; c++) if (*c == '*' || *c < ' ') *c = ' ';
		text(10, 140 + i * 15, t, 200);
		score_text(best[table][i], t);
		text(214 - width(t), 140 + i * 15, t, 256);
	}
	text(238, 148, "OPTIONS", at == 4 ? 256 : 130);
	text(238, 176, "QUIT", at == 5 ? 256 : 130);
	if (at == 4) frame_round(235, 146, 74, 18);
	if (at == 5) frame_round(235, 174, 46, 18);
}
static void beating(int f)                  // the frame's colour
{
	int k = f & 63;
	k = k < 32 ? k : 63 - k;
	rgb[765] = 150 + k * 3; rgb[766] = 90 + k * 5; rgb[767] = 40;
	palette(256);
}
static void options_page(int at)
{
	static const char *const what[] = { "BALLS", "ANGLE", "SCROLLING", "MUSIC", "COLOURS", "BACK" };
	const char *value[] = { settings.five == 1 ? "5" : "3", settings.angle == 1 ? "LOW" : settings.angle == 2 ? "HIGHER" : "HIGH",
		settings.scrolling == 0 ? "HARD" : settings.scrolling == 2 ? "SOFT" : "MEDIUM", settings.no_music == 1 ? "OFF" : "ON", settings.mono == 1 ? "GREY" : "ALL", "" };
	fill(pack(16, 16, 40));
	text(160 - 35, 12, "OPTIONS");
	for (int i = 0; i < 6; i++) {
		text(50, 46 + i * 23, what[i], i == at ? 256 : 150);
		text(200, 46 + i * 23, value[i], i == at ? 256 : 150);
		if (i == at) frame_round(44, 43 + i * 23, 232, 19);
	}
}
static void options()
{
	int at = 0, f = 0;
	for (bool again = true;; f++) {
		if (again) { options_page(at); page_show(); again = false; }
		beating(f);
		beat();
		const int k = pressed();
		if (!k) continue;
		again = true;
		if (k == K_ESC || (at == 5 && (k == K_ENTER || k == K_SPACE))) break;
		if (k == K_UP) at = (at + 5) % 6;
		else if (k == K_DOWN) at = (at + 1) % 6;
		else if (k == K_ENTER || k == K_SPACE || k == K_RIGHT || k == K_LEFT) {
			const int by = k == K_LEFT ? 2 : 1;
			// low, high, higher (kept as the DOS game's file has them: 1, 0, 2)
			static const uint8_t next[3] = { 2, 0, 1 }, before[3] = { 1, 2, 0 };
			if (at == 0) settings.five = settings.five != 1;
			if (at == 1) settings.angle = by == 1 ? next[settings.angle] : before[settings.angle];
			if (at == 2) settings.scrolling = (settings.scrolling + by) % 3;
			if (at == 3) settings.no_music = settings.no_music != 1;
			if (at == 4) settings.mono = settings.mono != 1;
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
	intro = next_load("intro.prg", 16);
	founds = 0;
	for (const uint8_t *p = intro.data, *end = intro.data + intro.size; founds < 20 && (p = next_find_picture(p, end)); p += 12) found[founds++] = p;
	File mod = next_load(opened ? "mod2.mod" : "intro.mod", 16);
	MusicDriver *music = new (next_alloc(sizeof(MusicDriver))) MusicDriver;
	if (music->load(ByteView(mod.data, mod.size))) { music->volume(0x100); music->start(); next_music = music; }
	take(LETTERS, letters);
	if (!opened) {
		opened = true;
		// (the original's five; a key goes to the title, and there to the menu)
		if (!slide(CENTURY, CENTURY + 1, 139, 7) && !slide(ILLUSIONS + 1, ILLUSIONS, 125, 8) && !slide(FRONTLINE, FRONTLINE + 1, 110, 8)) slide(PRESENTS, 0, 0, 3);
		if (title() == K_ESC) { }
	}
	for (int i = 0; i < 4; i++) take(BANNER1 + i, banner[i], nullptr, 95);
	int at = table, from = 0, chosen = -2;
	for (bool again = true; chosen == -2; from++) {
		if (again) { menu_page(at, table); page_show(); again = false; }
		beating(from);
		beat();
		int k = pressed();
		if (!k) continue;
		again = true;
		if (k >= 0x3B && k <= 0x3E) k -= 0x3B - 2;
		if (k >= 2 && k <= 5) { chosen = k - 2; continue; }
		if (k == K_UP) at = at < 2 ? (at ? 4 : 0) : at < 4 ? at - 2 : at == 4 ? 3 : 4;
		else if (k == K_DOWN) at = at < 2 ? at + 2 : at < 4 ? 4 : 5;
		else if (k == K_LEFT) at = at >= 4 ? 2 : at & 2;
		else if (k == K_RIGHT) at = at >= 4 ? at : at & 1 ? 4 : at | 1;
		else if (k == 0x18) at = 4, k = K_ENTER;            // O
		else if (k == K_ESC) at = at == 5 ? 5 : 5;
		if (at < 4) table = at;
		if (k == K_ENTER || k == K_SPACE) {
			if (at < 4) chosen = at;
			else if (at == 4) options();
			else chosen = -1;
		}
	}
	for (int l = 256; l > 0; l -= 16) { palette(l); if (next_music) music->volume(l); beat(); }
	{ Held held; next_music = nullptr; }
	next_release(mark);
	return chosen;
}
