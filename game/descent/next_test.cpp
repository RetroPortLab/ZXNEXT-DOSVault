// NEXTDOSVAULT: Descent: the speed line (EXTEND + 9), and what the tests ask for.
//   level=N       straight into a level (D1: 28, -1..-3 the secret ones)
//   demo=name     play a demo
//   god=1         nothing hurts
//   diff=N        0 .. 4
//   mission=NAME  an add-on mission (level=N in it)
//   win=N         N seconds in, the reactor is gone and the ship is in the exit
// GPL-3.0 or later, with leave to be linked with the engine
#include "next_descent.h"
#ifdef BUILD_DESCENT2
#include "main_d2/inferno.h"
#include "main_d2/player.h"
#include "main_d2/gameseq.h"
#include "main_d2/newdemo.h"
#include "main_d2/game.h"
#include "main_d2/mission.h"
#include "main_d2/menu.h"
#include "main_d2/wall.h"
#include "main_d2/switch.h"
#include "main_d2/object.h"
#include "main_d2/gameseg.h"
#include "main_d2/endlevel.h"
#include "main_d2/cntrlcen.h"
#else
#include "main_d1/inferno.h"
#include "main_d1/player.h"
#include "main_d1/gameseq.h"
#include "main_d1/newdemo.h"
#include "main_d1/game.h"
#include "main_d1/mission.h"
#include "main_d1/menu.h"
#include "main_d1/wall.h"
#include "main_d1/switch.h"
#include "main_d1/object.h"
#include "main_d1/gameseg.h"
#include "main_d1/endlevel.h"
#include "main_d1/fuelcen.h"
#endif
extern "C" char __heap_end[];
extern "C" void *_sbrk(ptrdiff_t n);
extern uint32_t next_slept_us;
void compute_center_point_on_side(vms_vector *, segment *, int);
static char line[80];

static uint16_t glyph(char c)                   // 3 x 5, from the top row
{
	static const uint16_t digits[] = {0x7B6F, 0x2C97, 0x73E7, 0x73CF, 0x5BC9, 0x79CF, 0x79EF, 0x7249, 0x7BEF, 0x7BCF};
	if (c >= '0' && c <= '9') return digits[c - '0'];
	switch (c) {
	case 'A': return 0x2BED; case 'D': return 0x6B6E; case 'E': return 0x79E7; case 'F': return 0x79E4; case 'G': return 0x796F; case 'H': return 0x5BED;
	case 'I': return 0x7497; case 'L': return 0x4927; case 'M': return 0x5FED; case 'N': return 0x6B6D; case 'O': return 0x7B6F;
	case 'P': return 0x7BE4; case 'R': return 0x7BAD; case 'S': return 0x79CF; case 'T': return 0x7492; case 'U': return 0x5B6F; case 'W': return 0x5B7D;
	}
	return 0;
}
static void draw(void)
{
	const char *s = line;
	for (int x = 2; *s && x < 316; s++, x += 4) {
		const uint16_t g = glyph(*s);
		for (int i = 0; i < 15; i++) NG_FRAME[(193 + i / 3) * 320 + x + i % 3] = g >> (14 - i) & 1 ? 254 : 0;
	}
}
static uint32_t win_at;
static void win(void)
{
	if (!win_at || Function_mode != FMODE_GAME || (int32_t) (NG_MS - win_at) < 0) return;
	win_at = 0;
	for (int i = 0; i < Num_walls; i++) {
		const int t = Walls[i].trigger;
		if (t < 0 || t >= Num_triggers) continue;
#ifdef BUILD_DESCENT2
		if (Triggers[t].type != TT_EXIT) continue;
		Control_center_destroyed = 1;
#else
		if (!(Triggers[t].flags & TRIGGER_EXIT)) continue;
		Fuelcen_control_center_destroyed = 1;
#endif
		segment *const s = &Segments[Walls[i].segnum];
		vms_vector at, side, way;
		compute_segment_center(&at, s);
		compute_center_point_on_side(&side, s, Walls[i].sidenum);
		vm_vec_sub(&way, &side, &at);
		vm_vector_2_matrix(&ConsoleObject->orient, &way, NULL, NULL);
		ConsoleObject->pos = at;
		vm_vec_sub(&ConsoleObject->last_pos, &at, &way);
		obj_relink(ConsoleObject - Objects, Walls[i].segnum);
		ng_log("test: into the exit");
		start_endlevel_sequence();
		return;
	}
	ng_log("test: no exit here");
}
void next_frame(void)
{
	win();
	static uint32_t t0, frames, pages;
	const uint32_t now = NG_MS;
	if (!next_perf) return;
	frames++;
	if (now - t0 >= 1000) {
		const uint32_t in = NG_PG(3), all = (now - t0) * 1000 / frames;
		snprintf(line, sizeof line, "FPS %u GAME %u SHOW %u WAIT %u SOUND %u PAGES %u FREE %d",
			(unsigned) ((frames * 1000 + 500) / (now - t0)), (unsigned) ((all - next_slept_us / frames) / 1000), (unsigned) (next_draw_us / frames / 1000),
			(unsigned) (next_slept_us / frames / 1000), (unsigned) (next_snd_us / frames / 1000), (unsigned) ((in - pages) / frames), (int) (__heap_end - (char *) _sbrk(0)) >> 10);
		pages = in;
		if (next_perf & 2) ng_log(line);
		t0 = now;
		frames = next_slept_us = next_draw_us = next_snd_us = 0;
	}
	draw();
}

int next_test_on;
bool next_test_start(void)
{
	const char *a;
	if (!next_test_on) return false;
	next_test_on = 0;
	if ((a = ng_arg("win", 0))) win_at = NG_MS + atoi(a) * 1000;
	next_no_unit = ng_arg("nounit", 0) != 0;
	if ((a = ng_arg("diff", 0))) Difficulty_level = Player_default_difficulty = atoi(a);
	if ((a = ng_arg("mission", 0))) load_mission_by_name((char *) a);
	if ((a = ng_arg("demo", 0))) newdemo_start_playback((char *) a);
	else {
		next_test_on = 1;                       // (no briefing)
		StartNewGame(atoi(ng_arg("level", 0)));
		next_test_on = 0;
		if (ng_arg("god", 0)) Players[Player_num].flags |= PLAYER_FLAGS_INVULNERABLE, Players[Player_num].invulnerable_time = 0x7fffffff - 0x7fffff;
	}
	return true;
}
#ifdef BUILD_DESCENT2
// (films of 15 bits a pixel: the game has none)
void decodeFrame16(uint8_t *, uint8_t *, int, uint8_t *, int) {}
#endif
