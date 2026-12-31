// The four tables' program: rules, physics, panel and picture.  Everything it keeps is
// in the PC's memory (machine.h) at the places of layout.inc, as in the DOS game.
// The .cpp files with a "Made from" line were turned from Go into C++ by a program.
#pragma once
#include "machine.h"
#include "layout.inc"
#include "shared.inc"

constexpr u8 options_Defaults[] = {0x01, 0x01, 0x02, 0x01, 0x05, 0x04, 0x06, 0x40, 0x07, 0x02, 0x1A, 0x01, 0x01};
constexpr u16 dos_PSP = PSP;

struct HostState { bool Question, Initials, Pulling, Scored; u16 Pull; };

struct Ball {
	CPU c;
	HostState host, *Host;
	tableAudio audio;
	bool extendedKey, QuickServe;
	static constexpr bool dreams2 = false;      // (Pinball Dreams II's tables)
	void (*OnState)(u16);

	u8 rb(u16 a) { return memory[DATA * 16 + a]; }
	void wb(u16 a, u8 v) { memory[DATA * 16 + a] = v; }
	u16 rw(u16 a) { const u8 *p = memory + DATA * 16 + a; return p[0] | p[1] << 8; }
	void ww(u16 a, u16 v) { u8 *p = memory + DATA * 16 + a; p[0] = (u8)v; p[1] = v >> 8; }
	void copy8(u16 dst, u16 src) { for (int i = 0; i < 8; i += 2) ww(dst + i, rw(src + i)); }
	void call(u16 name) { c.Push(0); run(name); }
	void callAt(u16 address) { c.Push(0); run(address); }
	void run(u16 address);
#include "ball_methods.inc"
	void composeGroup(int x0, int y0, int x1, int y1, const u16 *slots, int n);
};
extern Ball ball;
const char *records(u8 *exe, u32 size);        // the program's data from PD.EXE; or why not
