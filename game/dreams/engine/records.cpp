// The table program's data, out of the player's own PD.EXE.  The engine expects it as in
// the Deluxe edition's (1995); the first DOS edition (1993), the only one taken here, has
// the same records 0x14F bytes further on, and other places for the routines and lists
// that they name.
// The places are from internal/assets of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"
#include "sites.inc"

static u16 word(const u8 *p) { return p[0] | p[1] << 8; }
static void put(u8 *p, u16 v) { p[0] = (u8)v; p[1] = v >> 8; }

const char *records(u8 *exe, u32 size) {
	if (size < 0x1000 || exe[0] != 'M' || exe[1] != 'Z') return "PD.EXE is not a program";
	const u32 head = word(exe + 8) * 16;
	const u8 *image = exe + head;
	const u32 length = size - head;
	u8 *to = memory + LOADED * 16, *x = memory + DATA * 16;
	auto is = [&](u32 at, const char *text) {
		const u32 n = strlen(text);
		if (at + n > length) return false;
		for (u32 i = 0; i < n; i++) if ((image[at + i] | 32) != text[i]) return false;
		return true;
	};
	if (length > 0x17000 && is(0x7A60 + 0x1F6, "flippers.spr")) {
		const u8 *d = image + 0x7A60;
		constexpr int moved = 0x14F, calls = 291, lists = 0x5AA;
		auto less = [&](const u16 *at, int n, int by) { for (int i = 0; i < n; i++) put(x + at[i], word(x + at[i]) - by); };
		memcpy(to + 0x5700, image + 0x13F00, 0x34D0);
		memcpy(x + 0xA7, d + 0xA7 + moved, 0x7CE7 - 0xA7);
		memcpy(x + 0x7CE7, d + 0x7CE6 + moved, 0x8095 - 0x7CE7);     // (an even place for the sprites)
		memcpy(x + 0x8095, d + 0x8334, 0x27);   // the names of the tables' files
		less(linkSites, COUNT(linkSites), moved);
		less(textSites, COUNT(textSites), moved);
		less(callSites, COUNT(callSites), calls);
		less(specialSites, COUNT(specialSites), calls);
		less(spriteSites, COUNT(spriteSites), lists);
		constexpr u16 queue = 0x65A1, physics = 0x81BA, ball_at = 0x7D0C;
		for (int i = 0; i < 8; i++) put(x + queue - 128 + 2 * i, word(x + queue - 128 + 2 * i) - lists);
		for (int i = 0; i < 3; i++) put(x + queue + 2 * i, word(x + queue + 2 * i) - lists);
		for (int i = 0; i < 8; i++) put(x + queue + 0x4A + 8 * i, word(x + queue + 0x4A + 8 * i) - moved);
		for (int i = 0; i < 2; i++) {           // the ball's and the plunger's pictures
			put(x + ball_at + 96 * i, word(x + ball_at + 96 * i) - moved + 1);
			put(x + ball_at + 96 * i + 2, DATA);
		}
		memcpy(x + 0x80BC, "HISCORES.PD1", 13);
		memcpy(x + 0x80D3, d + 0x8368, 12);     // the tables' file types
		memcpy(x + physics, d + 0x844F, 0xB8);
		u8 *p = x + physics + 0x64;             // the flippers' shapes, both layers, the sine
		put(p, word(p) - moved);
		put(p + 2, DATA);
		put(p + 4, 0x960); put(p + 6, CELLS);
		put(p + 8, 0x47E0); put(p + 10, CELLS);
		put(p + 14, LAMPS);
		memcpy(x + 0x8285, d + 0x851A, 0x25);   // the letters of a name
		memcpy(x + 0x82FD, d + 0x8592, 144);    // the first best scores
		memcpy(x + 0x845E, "DDPCOPTN.BIN", 13);
		x[0x844F] = 16; x[0x8450] = 1;          // the sound as after a fade
		memcpy(memory + MUSIC * 16, image + 0x11AB0, 0x3C2);
	} else return "PD.EXE is not the first DOS edition's (1993)";

	static const u16 states[] = {N_state_quit, N_state_load_table, N_state_attract, N_state_serve_ball, N_state_ball_held, N_state_play,
		N_state_ball_lost, N_state_game_over, N_state_pause, N_state_tilt, N_exit_program, N_state_reload, N_state_unused_0C,
		N_state_reload, N_state_reload, N_state_reload, N_state_reload};
	for (int i = 0; i < COUNT(states); i++) put(x + V::stateTable + 2 * i, states[i]);
	for (int i = 0; i < 8; i++) put(x + V::hitHandlers + 2 * i, N_bounce_and_restep);
	return nullptr;
}
