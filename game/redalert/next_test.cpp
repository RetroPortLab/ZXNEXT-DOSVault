// NEXTDOSVAULT: Red Alert: the speed line (EXTEND + 9), and what the tests ask
// for: scen=SCG05EA (that mission at once; SCM01EA with ai=3: a skirmish), win=20
// or lose=20 (the mission ends so after 20 seconds), seeall=1 (no dark parts of
// the map), money=5000 (credits), nofilms=1.
// GPL-3.0 or later
#include "next_cnc.h"
#include "function.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern "C" char __heap_end[];
extern "C" void *_sbrk(ptrdiff_t n);
int next_perf;                                  // 1 on the picture, 2 in the log too
char next_perf_line[80];
uint32_t next_slept_us, next_draw_us;

// a test's mission, once: what the game's menu would have set
bool next_test_mission(void)
{
	static bool done;
	const char *a = done ? 0 : ng_arg("scen", 0);
	char name[16];
	done = true;
	if (!a || strlen(a) < 7) return false;
	snprintf(name, sizeof(name), "%.7s.INI", a);
	Scen.CDifficulty = Scen.Difficulty = DIFF_NORMAL;
	Scen.CarryOverMoney = 0;
	BuildLevel = 10;
	IsTanyaDead = SaveTanya = false;
	Whom = HOUSE_GOOD;
	Special.IsFromInstall = false;
	if (a[3] >= '2') Force_CD_Available(a[3] == '2' ? 2 : 3);       // (the add-ons' missions: 20 and up, 30 and up)
	else if (a[2] == 'U' || a[2] == 'u') Force_CD_Available(1);
	else Force_CD_Available(0);
	Scen.Set_Scenario_Name(name);
	Session.Type = GAME_NORMAL;
	return true;
}

extern "C" void next_misaligned_log(void);       // (next_align.c)
// each turn of the game's own loop
void next_auto_play(void);
void next_game_frame(void)
{
	static uint32_t t0, frames, pages, began;
	static int last = 0x7FFFFFFF;
	const uint32_t now = NG_MS;
	if (Frame < last) {                         // (another mission)
		began = now;
		if (ng_arg("seeall", 0)) Debug_Unshroud = true;
		if (ng_arg("money", 0)) PlayerPtr->Refund_Money(atoi(ng_arg("money", 0)));
	}
	last = Frame;
	next_auto_play();
	const char *a;
	if ((a = ng_arg("win", 0)) && now - began > (uint32_t) atoi(a) * 1000) PlayerPtr->Flag_To_Win();
	if ((a = ng_arg("lose", 0)) && now - began > (uint32_t) atoi(a) * 1000) PlayerPtr->Flag_To_Lose();
	if (!next_perf) return;
	frames++;
	if (now - t0 < 1000) return;
	const uint32_t in = NG_PG(3);
	const uint32_t all = (now - t0) * 1000 / frames;
	snprintf(next_perf_line, sizeof(next_perf_line), "FPS %u GAME %u SHOW %u SLEEP %u PAGES %u UNITS %d FREE %d",
		(unsigned) ((frames * 1000 + 500) / (now - t0)), (unsigned) ((all - next_slept_us / frames) / 1000), (unsigned) (next_draw_us / frames / 1000),
		(unsigned) (next_slept_us / frames / 1000), (unsigned) (in - pages), Units.Count() + Infantry.Count() + Buildings.Count() + Vessels.Count() + Aircraft.Count(),
		(int) (__heap_end - (char *) _sbrk(0)) >> 10);
	pages = in;
	if (next_perf & 2) { ng_log(next_perf_line); next_misaligned_log(); }
	t0 = now;
	frames = next_slept_us = next_draw_us = 0;
}

static uint16_t glyph(char c)                   // 3 x 5, from the top row
{
	static const uint16_t digits[] = {0x7B6F, 0x2C97, 0x73E7, 0x73CF, 0x5BC9, 0x79CF, 0x79EF, 0x7249, 0x7BEF, 0x7BCF};
	if (c >= '0' && c <= '9') return digits[c - '0'];
	switch (c) {
	case 'A': return 0x2BED; case 'E': return 0x79E7; case 'F': return 0x79E4; case 'G': return 0x796F; case 'H': return 0x5BED;
	case 'I': return 0x7497; case 'L': return 0x4927; case 'M': return 0x5FED; case 'N': return 0x6B6D; case 'O': return 0x7B6F;
	case 'P': return 0x7BE4; case 'R': return 0x7BAD; case 'S': return 0x79CF; case 'T': return 0x7492; case 'U': return 0x5B6F; case 'W': return 0x5B7D;
	}
	return 0;
}
void next_perf_draw(void)                       // (onto the shown picture)
{
	const int n = strlen(next_perf_line);
	for (int i = 0; i < n * 4 + 3 && i < 320; i++) for (int y = 191; y < 200; y++) NG_FRAME[y * 320 + i] = 12;
	for (int i = 0; i < n; i++) {
		const uint16_t b = glyph(next_perf_line[i]);
		for (int r = 0; r < 5; r++) for (int c = 0; c < 3; c++) if (b >> (14 - r * 3 - c) & 1) NG_FRAME[(193 + r) * 320 + 2 + i * 4 + c] = 15;
	}
}

// sync=1: what every machine of a network game must have alike, each turn (and
// each object of the turns from syncat=N on, 8 of them)
void next_sync_log(uint32_t crc)
{
	static int on = -1, from;
	if (on < 0) { on = ng_arg("sync", 0) != 0; const char *a = ng_arg("syncat", 0); from = a ? atoi(a) : 0x7FFFFFF0; }
	if (!on) return;
	uint32_t h[3] = { 0, 0, 0 };
	auto add = [](uint32_t &c, uint32_t v) { c = (c << 1 | c >> 31) + v; };
	for (int i = 0; i < Infantry.Count(); i++) { InfantryClass *p = Infantry.Ptr(i); add(h[0], p->Coord + p->PrimaryFacing.Current()); }
	for (int i = 0; i < Units.Count(); i++) { UnitClass *p = Units.Ptr(i); add(h[1], p->Coord + p->PrimaryFacing.Current() + p->SecondaryFacing.Current()); }
	for (int i = 0; i < Buildings.Count(); i++) { BuildingClass *p = Buildings.Ptr(i); add(h[2], p->Coord + p->PrimaryFacing.Current()); }
	next_logf("S %d crc %08x seed %08x inf %08x unit %08x bld %08x logic %d", (int) Frame, (unsigned) crc, (unsigned) Scen.RandomNumber.Seed,
		(unsigned) h[0], (unsigned) h[1], (unsigned) h[2], Logic.Count());
	if (Frame >= from && Frame < from + 8) for (int i = 0; i < Logic.Count(); i++) {
		ObjectClass *o = Logic[i];
		next_logf("O %d %d: %d %08x owner %d str %d", (int) Frame, i, (int) o->What_Am_I(), (unsigned) o->Coord, (int) o->Owner(), (int) o->Strength);
	}
}

// auto=N: this machine's player plays by himself (N: a number to start from), with
// the orders a player gives: deploys, builds, places, trains, moves and attacks
void next_auto_play(void)
{
	static uint32_t r, next;
	static bool asked;
	if (!asked) { const char *a = ng_arg("auto", 0); asked = true; r = a ? atoi(a) : 0; }
	if (!r || NG_MS < next || Frame < 30) return;
	next = NG_MS + 250;
	auto rnd = [](int n) { r = r * 1103515245u + 12345u; return (int) ((r >> 16) % n); };
	HouseClass *me = PlayerPtr;
	const HousesType house = me->Class->House;
	switch (rnd(5)) {
	case 0: {                                   // a building: put it down, or start one
		FactoryClass *f = me->Fetch_Factory(RTTI_BUILDINGTYPE);
		if (f && f->Has_Completed()) {
			TechnoClass *o = f->Get_Object();
			if (!o) break;
			const BuildingTypeClass *t = (const BuildingTypeClass *) &o->Class_Of();
			for (int tries = 0; tries < 60 && Buildings.Count(); tries++) {
				BuildingClass *b = Buildings.Ptr(rnd(Buildings.Count()));
				if ((HouseClass *) b->House != me) continue;
				const CELL c = XY_Cell(Cell_X(Coord_Cell(b->Coord)) + rnd(9) - 4, Cell_Y(Coord_Cell(b->Coord)) + rnd(9) - 4);
				if (!t->Legal_Placement(c) || !Map.Passes_Proximity_Check(t, house, t->Occupy_List(true), c)) continue;
				OutList.Add(EventClass(EventClass::PLACE, RTTI_BUILDING, c));
				break;
			}
		} else if (!f) for (int tries = 0; tries < 20; tries++) {
			const StructType s = (StructType) (tries < 3 ? tries == 0 ? STRUCT_POWER : tries == 1 ? STRUCT_REFINERY : STRUCT_BARRACKS : rnd(STRUCT_COUNT));
			if (tries < 3 && rnd(3)) continue;
			if (me->Can_Build(&BuildingTypeClass::As_Reference(s), house)) { OutList.Add(EventClass(EventClass::PRODUCE, RTTI_BUILDINGTYPE, (int) s)); break; }
		}
		break;
	}
	case 1: {                                   // soldiers, or a vehicle
		const bool men = rnd(2);
		FactoryClass *f = me->Fetch_Factory(men ? RTTI_INFANTRYTYPE : RTTI_UNITTYPE);
		if (f && f->Has_Completed()) { OutList.Add(EventClass(EventClass::PLACE, men ? RTTI_INFANTRY : RTTI_UNIT, (CELL) -1)); break; }
		if (!f) for (int tries = 0; tries < 20; tries++) {
			const int k = rnd(men ? (int) INFANTRY_COUNT : (int) UNIT_COUNT);
			if (men ? !me->Can_Build(&InfantryTypeClass::As_Reference((InfantryType) k), house) : !me->Can_Build(&UnitTypeClass::As_Reference((UnitType) k), house)) continue;
			OutList.Add(EventClass(EventClass::PRODUCE, men ? RTTI_INFANTRYTYPE : RTTI_UNITTYPE, k));
			break;
		}
		break;
	}
	default: {                                  // an order for somebody
		const bool men = rnd(2);
		const int n = men ? Infantry.Count() : Units.Count();
		for (int tries = 0; n && tries < 10; tries++) {
			FootClass *u = men ? (FootClass *) Infantry.Ptr(rnd(n)) : (FootClass *) Units.Ptr(rnd(n));
			if ((HouseClass *) u->House != me || u->IsInLimbo) continue;
			if (u->What_Am_I() == RTTI_UNIT && *(UnitClass *) u == UNIT_HARVESTER) continue;
			if (u->What_Am_I() == RTTI_UNIT && *(UnitClass *) u == UNIT_MCV && rnd(3)) { Queue_Mission(u->As_Target(), MISSION_UNLOAD, TARGET_NONE, TARGET_NONE); break; }
			ObjectClass *o = rnd(2) ? Logic[rnd(Logic.Count())] : 0;
			if (o && o->Is_Techno() && (HouseClass *) ((TechnoClass *) o)->House != me) Queue_Mission(u->As_Target(), MISSION_ATTACK, o->As_Target(), TARGET_NONE);
			else {
				const CELL c = Coord_Cell(u->Coord), to = XY_Cell(Cell_X(c) + rnd(31) - 15, Cell_Y(c) + rnd(31) - 15);
				if (Map.In_Radar(to)) Queue_Mission(u->As_Target(), MISSION_MOVE, TARGET_NONE, As_Target(to));
			}
			break;
		}
	}
	}
}
bool next_no_films(void) { return ng_arg("nofilms", 0) != 0; }
