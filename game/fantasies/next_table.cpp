// NEXTDOSVAULT: a table as it is played on the Next: the table's program written
// again (engine/table), its music (engine/audio), and the picture of it, 168 rows
// of the table over the 32 of the display.  After Pinball Fantasies Encore's
// engine/game/TableGame.cpp and engine/view/TableScreen.cpp.
// GPL-3.0 or later
#include "next_pinball.h"
#include <stdio.h>
#include "engine/data/BallSprite.h"
#include "engine/game/TableMusic.h"
#include "engine/table/Gameshow.h"
#include "engine/table/PartyLand.h"
#include "engine/table/SpeedDevils.h"
#include "engine/table/StonesNBones.h"

enum { ROWS = 168, HEIGHT = 576, TOP = HEIGHT - ROWS, LEAD = 62, DISPLAY = 32 };

static Engine *make(ByteView prg, int table)
{
	switch (table) {
	case 0: return isEarlierEdition(prg, 0) ? makePartyLandEarlier(prg).release() : new (next_alloc(sizeof(PartyLand))) PartyLand(prg);
	case 1: return isEarlierEdition(prg, 1) ? makeSpeedDevilsEarlier(prg).release() : new (next_alloc(sizeof(SpeedDevils))) SpeedDevils(prg);
	case 2: return new (next_alloc(sizeof(Gameshow))) Gameshow(prg);
	default: return new (next_alloc(sizeof(StonesNBones))) StonesNBones(prg);
	}
}

static Engine *e;
static TableMusic *tune;
static MusicDriver *music;
static uint8_t *picture;                    // the table, with the flippers as they stand
static BallSprite *ball;
static uint32_t us_engine, us_draw, us_show, us_worst;

// ------------------------------------------------------------ the picture
// cs:550e, cs:69aa: a flipper turns by lists of the groups of four dots that change
static void turn_flipper(u16 record, u16 was, u16 now)
{
	auto w = [&](u16 o) { return (u16)e->nativeW((u16)(record + o)); };
	const u16 lists = e->S(at::flipperPictures);
	const auto &video = e->videoMemory();
	const u8 *v0 = video[0].data(), *v1 = video[1].data(), *v2 = video[2].data(), *v3 = video[3].data();
	const u32 base = w(flipperRec::y) * 0x54 + (w(flipperRec::x) >> 2);
	const u16 stride = w(flipperRec::listSize);
	u16 list = now > was ? (u16)(was * stride + w(flipperRec::lists)) : (u16)(w(flipperRec::backLists) - was * stride);
	int steps = now > was ? now - was : was - now;
	while (steps > 0) {
		int left = steps > 9 ? 9 : steps;
		steps -= left;
		for (; left > 0; --left, list = (u16)(list + stride)) {
			const u16 count = e->farW(lists, (u16)(list + (left - 1) * 2));
			for (u16 i = 0; i < count; ++i) {
				const u16 entry = (u16)(list + 0x12 + i * 4);
				const u32 to = base + e->farW(lists, entry);
				const u16 from = e->farW(lists, (u16)(entry + 2));
				const u32 row = to / 0x54, column = to % 0x54;
				if (row >= HEIGHT || column >= 80) continue;
				*(uint32_t *)(picture + row * 320 + column * 4) = v0[from] | v1[from] << 8 | v2[from] << 16 | (uint32_t)v3[from] << 24;
			}
		}
	}
}

// Which of the two maps of what hides the ball the picture goes by.  The engine changes the
// ball over from the ramps to the table where its walls must change, which can be before the
// ball is out from under the ramp it leaves: the picture goes on as if on the ramps until the
// table's map hides no more of the ball than the ramps' does.
static bool drawn_ramps;
static int still_ramps, changed_x, changed_y;
enum { MAP_TABLE = 0x0100, MAP_RAMPS = 0x5F80 };
static u16 maps;
static inline bool hides(int map, int x, int y) { return e->farB(maps, (u16)(map + y * 42 + (x >> 3))) & 0x80 >> (x & 7); }
static void follow_layer()
{
	const Engine::Shown &s = e->shown();
	if (!s.ramps && drawn_ramps) {
		if (!still_ramps) { changed_x = s.ballX; changed_y = s.ballY; }
		const int dx = s.ballX - changed_x, dy = s.ballY - changed_y;
		if (still_ramps < 60 && dx * dx + dy * dy <= 48 * 48)
			for (int y = 0; y < ball->height; y++)
				for (int x = 0; x < ball->width; x++) {
					const int px = s.ballX + x, py = s.ballY + y;
					if (!ball->covers(x, y) || px < 0 || px >= 320 || py < 0 || py >= HEIGHT) continue;
					if (hides(MAP_TABLE, px, py) && !hides(MAP_RAMPS, px, py)) { still_ramps++; return; }
				}
	}
	drawn_ramps = s.ramps;
	still_ramps = 0;
}

// The original puts a served ball beside the plunger in one frame; the picture has it
// roll out from under the apron over the few frames it waits there.
static bool was_hidden;
static int served_x, served_y, sliding, slide_from, slide_x;
static void follow_serve()
{
	enum { FRAMES = 5 };
	const Engine::Shown &s = e->shown();
	const bool hidden = e->B(at::ballHidden) == kSet;
	const int jump = s.ballX - served_x;
	if (was_hidden && !hidden && s.ballY == served_y && jump >= 8 && jump <= 24) { slide_from = -jump; sliding = 0; }
	if (sliding >= 0 && !e->isPaused()) ++sliding;
	if (sliding > FRAMES || hidden || s.ballY != served_y) sliding = -1;
	const int left = sliding < 0 ? 0 : FRAMES + 1 - sliding;
	slide_x = slide_from * left * left / ((FRAMES + 1) * (FRAMES + 1));
	was_hidden = hidden;
	if (hidden) { served_x = s.ballX; served_y = s.ballY; }
}

static void draw(int top)
{
	int from = top < 0 ? 0 : top, to = top + ROWS > HEIGHT ? HEIGHT : top + ROWS;
	if (from > top) memset(screen, 0, (from - top) * 320);
	memcpy(screen + (from - top) * 320, picture + from * 320, (to - from) * 320);
	if (to < top + ROWS) memset(screen + (to - top) * 320, 0, (top + ROWS - to) * 320);
	auto put = [&](int x, int row, uint8_t c) {
		const int y = row - top;
		if ((unsigned)x < 320 && (unsigned)y < ROWS) screen[y * 320 + x] = c;
	};
	{	// the plunger (cs:6600): its picture moves down as it is pulled
		const int width = e->kw(at::plungerWidthInsn, 1), rows = e->kw(at::plungerPulledRowsInsn, 1);
		const int place = e->kw(at::plungerVideoAtInsn, 1) - video::picture;
		const int row0 = place / 0x54, x0 = (place % 0x54) * 4;
		const int pull = (int8_t)((e->B(at::plungerPull) >> 1) - 3);
		const int down = pull < 0 ? 0 : pull, skip = pull < 0 ? -pull : 0;
		const u16 plunger = e->S(at::plungerPicture);
		for (int y = 0; y < rows - down; y++)
			for (int x = 0; x < width; x++) {
				const int i = (skip + y) * width + x;
				if (i < 230) put(x0 + x, row0 + down + y, e->farB(plunger, i));
			}
	}
	// the ball, but for what something on the table passes over (cs:95b0)
	const Engine::Shown &s = e->shown();
	const int map = drawn_ramps ? MAP_RAMPS : MAP_TABLE, bx = s.ballX + slide_x, by = s.ballY;
	if (by - top < ROWS && by + ball->height > top)
		for (int y = 0; y < ball->height; y++)
			for (int x = 0; x < ball->width; x++) {
				const int px = bx + x, py = by + y;
				if (!ball->covers(x, y) || (unsigned)px >= 320 || py < 0 || py >= HEIGHT + 4 || hides(map, px, py)) continue;
				put(px, py, ball->at(x, y));
			}
	// the display: a dot is a byte of the first or the third plane, every other column
	const auto &v = e->videoMemory();
	uint32_t *out = (uint32_t *)(screen + ROWS * 320);
	for (int y = 1; y <= DISPLAY; y++) {
		const u8 *a = v[0].data() + y * 0x54, *b = v[1].data() + y * 0x54, *c = v[2].data() + y * 0x54, *d = v[3].data() + y * 0x54;
		for (int x = 0; x < 80; x++) *out++ = a[x] | b[x] << 8 | c[x] << 16 | (uint32_t)d[x] << 24;
	}
}

static void colours(int level)              // level: of 256, as the table fades away
{
	static uint8_t last[768], rgb[768];
	static int last_level;
	const auto &dac = e->colours();
	if (level == last_level && !memcmp(last, dac.data(), 768)) return;
	memcpy(last, dac.data(), 768);
	last_level = level;
	for (int i = 0; i < 768; i++) { int c = last[i] & 63; c = c << 2 | c >> 4; rgb[i] = c * level >> 8; }
	ng_palette(rgb);
}

// ------------------------------------------------------------ where the screen looks
static struct { int raw, pos; bool has_said, up; int said; u16 before; } cam;
static bool key_up, key_down;
static int clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
struct Sight { bool waiting; int ball_y; u16 follow, shown; };
static Sight look()
{
	return { e->B(at::attract) == kSet, e->ballParked() ? 525 : e->W(at::ballY).s(), e->W(at::lookAtSoft), e->W(at::screenTop) };
}
static void follow(const Sight &s)
{
	int target = clamp(s.ball_y - LEAD, 0, TOP);
	if (cam.has_said) target = clamp(cam.said, 0, TOP);
	else if (s.follow != kNone) {
		// the Gameshow's wheel, or the bottom of the table when a ball is lost
		const int row = (int16_t)s.follow;
		target = row == 0x10E ? 290 : row >= 0x171 ? TOP : clamp(row, 0, TOP);
	}
	const int speed = settings.scrolling == 0 ? 20 : settings.scrolling == 1 ? 11 : 9;
	int delta = target - (cam.raw >> 4);
	cam.raw += delta * speed >> 2;
	delta = target - (cam.raw >> 4);
	if (delta <= -LEAD + 6) cam.raw += (delta + LEAD - 6) << 4;
	else if (delta >= ROWS - LEAD - 20) cam.raw += (delta - (ROWS - LEAD - 20)) << 4;
	cam.pos = clamp(cam.raw >> 4, 0, TOP);
}
static void aim(const Sight &s)
{
	const u16 said = e->W(at::lookAt);
	if (e->isPaused()) {
		if (!e->asksToQuit() && key_up != key_down) {
			cam.pos = clamp(cam.pos + (key_down ? 4 : -4), 0, TOP);
			cam.raw = cam.pos << 4;
		}
		return;
	}
	if (s.waiting) {
		if (cam.pos <= 0) cam.up = false;
		else if (cam.pos >= TOP) cam.up = true;
		cam.pos += cam.up ? -1 : 1;
		cam.raw = cam.pos << 4;
		cam.has_said = false;
		cam.before = said;
		return;
	}
	follow(s);
	// Party Land takes the screen up from where it is after its holes (ds:3383, counted from
	// where the table's own screen was): this one goes up by as much from where it is
	const u16 before = cam.before;
	cam.before = said;
	if (said == kNone) { cam.has_said = false; return; }
	if (before == kNone || !cam.has_said) cam.said = cam.pos + (int16_t)said - (int16_t)s.shown;
	else cam.said += (int16_t)said - (int16_t)before;
	cam.has_said = true;
	cam.pos = clamp(cam.said, 0, TOP);
	cam.raw = cam.pos << 4;
}

// ------------------------------------------------------------ keys
static int pause_frames;
static char offered;                        // the pad's letter for a best score's initials
static bool offer_again;                    // one was taken: the same is offered for the next
static void send(int code, bool down)
{
	if (code & 0x80) e->key(0xE0);
	e->key((code & 0x7F) | (down ? 0 : 0x80));
}
static void option_key(int code)            // while paused
{
	switch (code) {
	case K_A: {
		const int a = e->angle() == 1 ? 2 : e->angle() == 2 ? 0 : 1;
		e->setAngle(a);
		e->write(a == 0 ? "ANGLE LOW" : a == 2 ? "ANGLE HIGHER" : "ANGLE HIGH");
		settings.angle = a == 0 ? 1 : a == 2 ? 2 : 0;
		break;
	}
	case K_S:
		settings.scrolling = (settings.scrolling + 1) % 3;
		e->setScrolling(settings.scrolling);
		e->write(settings.scrolling == 0 ? "SCROLLING HARD" : settings.scrolling == 2 ? "SCROLLING SOFT" : "SCROLLING MEDIUM");
		break;
	case K_M:
		e->toggleMusic();
		e->write(e->musicIsOff() ? "MUSIC OFF" : "MUSIC ON");
		settings.no_music = e->musicIsOff();
		break;
	default: return;
	}
	pause_frames = 0;
	next_save_settings();
}
static void key(int code, bool down)
{
	static const uint8_t letters[27] = "\x1E\x30\x2E\x20\x12\x21\x22\x23\x17\x24\x25\x26\x32\x31\x18\x19\x10\x13\x1F\x14\x16\x2F\x11\x2D\x15\x2C";
	if (code == K_UP) key_up = down;
	if (code == K_DOWN) key_down = down;
	if (code == 0x43) { if (down) next_perf ^= 1; return; }     // EXTEND + 9
	// a pad types the initials of a best score: up and down change the letter, a button takes it
	if (e->typesInitials()) {
		if (down && (code == K_UP || code == K_DOWN)) {
			offered = !offered ? 'A' : code == K_UP ? (offered == 'Z' ? 'A' : offered + 1) : offered == 'A' ? 'Z' : offered - 1;
			e->offerInitial(offered);
			return;
		}
		if (offered && (code == K_SPACE || code == K_ENTER)) {
			if (down) { send(letters[offered - 'A'], true); offer_again = true; }
			return;
		}
	} else offered = 0;
	if (e->isPaused() && !e->asksToQuit() && code != K_P && code != K_ESC) { if (down) option_key(code); return; }
	// asked whether to leave, Enter or Space is yes as well (a pad has no Y)
	if (down && (e->asksToQuit() || e->CB(at::quitAsked) == kSet)) {
		if (code == K_ENTER || code == K_SPACE) code = 0x15;
		else if (code == K_ESC) code = 0x31;
	}
	if (code >= 2 && code <= 9) code += 0x3B - 2;                   // 1 to 8: a game for that many
	// the keys by the space bar on the Next, and a pad's sides: the flippers
	if (code == K_CTRL || code == K_RIGHT) code = K_RSHIFT;
	else if (code == K_LEFT) code = K_LSHIFT;
	send(code, down);
}

// ------------------------------------------------------------ one frame
static int leaving;                         // the table being left: how bright it still is, of 256
static bool was_paused;
static uint8_t shown_before[4][33 * 0x54];
static void frame()
{
	tune->take();
	if (e->exited()) {                      // cs:3a11: its picture and its music fade away
		leaving -= 2;
		if (leaving >= 0 && !(leaving & 15)) music->volume(leaving);
		return;
	}
	const Sight s = look();
	for (int p = 0; p < 4; p++) memcpy(shown_before[p], e->videoMemory()[p].data(), sizeof shown_before[p]);
	e->frame();
	// left from the waiting table's question: the question is what is shown as the table fades
	if (e->exited() && e->CB(at::quit) == kSet)
		for (int p = 0; p < 4; p++) memcpy(e->videoMemory()[p].data(), shown_before[p], sizeof shown_before[p]);
	if (offer_again) { offer_again = false; if (e->typesInitials()) e->offerInitial(offered); }
	tune->give();
	if (!e->exited()) e->showAsNow();
	follow_layer();
	follow_serve();
	aim(s);
	if (e->isPaused()) {
		if (!e->asksToQuit()) {
			if (!was_paused) pause_frames = 0;
			++pause_frames;
			if (pause_frames == 120) e->write("P TO UNPAUSE");
			else if (pause_frames == 240) e->write("ASM FOR OPTIONS");
			else if (pause_frames == 360) { e->write("GAME PAUSED"); pause_frames = 0; }
		}
		was_paused = true;
	} else was_paused = false;
}

static void read_best(Score *to)
{
	const u16 at = e->kw(at::bestScoresInsn, 1);
	for (int i = 0; i < 64; i++) ((uint8_t *)to)[i] = e->nativeB(at + i);
	for (int i = 0; i < 4; i++) to[i].none = 0;
}

void next_play(int table)
{
	void *mark = next_mark();
	char name[24];
	snprintf(name, sizeof name, "table%d.mod", table + 1);
	File mod = next_load(name, 16);
	snprintf(name, sizeof name, "table%d.prg", table + 1);
	File prg = next_load(name, 0x10000);
	const uint8_t *end = prg.data + prg.size;

	// the table's picture: the first four pictures 320 across, 144 rows each
	picture = (uint8_t *)next_alloc(320 * HEIGHT);
	const uint8_t *p = prg.data;
	for (int strip = 0; strip < 4; ) {
		static Picture o;
		p = next_find_picture(p, end);
		if (!p) next_fail("this table's file has no picture");
		if (next_picture(p, end, o, picture + strip * 144 * 320, 144) && o.w == 320) strip++;
		p += 12;
	}
	const ByteView bytes(prg.data, prg.size);
	const uint32_t header = rd16le(bytes, 8) * 16;
	ball = new (next_alloc(sizeof(BallSprite))) BallSprite(BallSprite::decode(ByteView(prg.data + header + 0x100, 0x10000)));
	e = make(bytes, table);
	music = new (next_alloc(sizeof(MusicDriver))) MusicDriver;
	if (!music->load(ByteView(mod.data, mod.size))) next_fail("the table's music is not a module");
	music->holdOnStop = true;
	tune = new (next_alloc(sizeof(TableMusic))) TableMusic(*e, *music);
	music->conductor = tune;
	e->sound = tune;
	e->pollCallsMusic = false;
	e->refuseFewerPlayers = true;
	e->servesAlike = true;
	e->keysFirst = true;
	e->stepsTogether = true;
	e->wholeGains = true;
	e->amended = true;
	const char *seed = next_option("seed");
	uint32_t s = NG_US;
	if (seed) for (s = 0; *seed; seed++) s = s * 10 + *seed - '0';
	e->seedChance(s);
	e->onFlipperDrawn = [](u16 record, u16 was, u16 now) { turn_flipper(record, was, now); };

	Engine::Options o;
	o.fiveBalls = settings.five == 1;
	o.lowAngle = settings.angle == 1;
	o.scrolling = settings.scrolling;
	o.musicOff = settings.no_music == 1;
	o.highResolution = false;
	o.mono = settings.mono == 1;
	e->start(o, ByteView((uint8_t *)best[table], 64));
	if (settings.angle == 2) e->setAngle(2);
	maps = e->S(at::coverGround);
	cam = {};
	cam.pos = TOP; cam.raw = TOP << 4; cam.up = true; cam.before = kNone;
	drawn_ramps = was_hidden = was_paused = key_up = key_down = false;
	still_ramps = 0; sliding = -1; slide_x = 0; offered = 0;
	leaving = 0x100;
	read_best(best[table]);
	tune->give();
	next_music = music;
	next_logf("table %d%s: %u KB free", table + 1, e->earlier() ? " (earlier edition)" : "", (unsigned)((uint8_t *)__builtin_frame_address(0) - (uint8_t *)next_mark()) >> 10);

	uint32_t due = NG_US, since = NG_US, frames = 0, shown = 0;
	while (leaving > 0) {
		// the table's own time: 60 frames of it a second, as many as are due
		uint32_t now = NG_US;
		int n = 0;
		if (now - due > 200000) due = now - 16667;          // (after the menu, or a file)
		for (; (int32_t)(NG_US - due) >= 0 && n < 4; n++, frames++) {
			due += 16667;
			int code; bool down;
			while (next_key(code, down)) key(code, down);
			frame();
		}
		uint32_t t1 = NG_US;
		us_engine += t1 - now;
		if (t1 - now > us_worst) us_worst = t1 - now;
		if (!n) continue;
		const int lift = e->W(at::nudgeLift).s();
		draw(cam.pos + lift);
		uint32_t t2 = NG_US;
		us_draw += t2 - t1;
		colours(leaving < 0 ? 0 : leaving > 256 ? 256 : leaving);
		ng_show(screen, 1);
		shown++;
		us_show += NG_US - t2;
		if (NG_US - since >= 4000000) {
			if (next_perf) next_logf("%u frames %u shown/s, engine %u.%u ms (longest %u), draw %u.%u ms", (unsigned)frames / 4, (unsigned)shown / 4,
				(unsigned)(us_engine / frames / 1000), (unsigned)(us_engine / frames / 100 % 10), (unsigned)us_worst / 1000, (unsigned)(us_draw / shown / 1000), (unsigned)(us_draw / shown / 100 % 10));
			since = NG_US; frames = shown = us_engine = us_draw = us_show = us_worst = 0;
		}
		Score now_best[4];
		if (e->B(at::attract) == kSet || e->exited()) {     // (not in the middle of the game's own typing)
			read_best(now_best);
			if (memcmp(now_best, best[table], sizeof now_best)) { memcpy(best[table], now_best, sizeof now_best); next_save_best(table); }
		}
	}
	if (e->musicIsOff() != (settings.no_music == 1)) { settings.no_music = e->musicIsOff(); next_save_settings(); }
	{ Held held; next_music = nullptr; }
	next_release(mark);
}
