// NEXTDOSVAULT: a table of Pinball Dreams.  Its program (engine/) runs as in DOS and
// waits for the picture's return; here is what it asks for: files, memory, the sound
// driver of int 66h, the keys and the pictures shown, 70 a second as the VGA's.
// GPL-3.0 or later
#include "next_dreams.h"
#include "engine/ball.h"
#include <stdio.h>
#include <setjmp.h>

[[noreturn]] void fail(const char *why) { next_fail(why); }
static jmp_buf out;

// ------------------------------------------------------------ the sound driver
static MusicDriver *music;
static volatile int pending = -1;           // the place that the program has sent the music to
static u16 music_word(u16 at) { const u8 *p = memory + MUSIC * 16 + at; return p[0] | p[1] << 8; }
static int place() { return pending >= 0 ? pending : music->position(); }
class Guide : public encore::Conductor {
	int interrupt() override { const int p = pending; pending = -1; return p; }
	// the end of a tune: Ball::musicJump, but within the sound's interrupt
	u8 jump(u8 to) override
	{
		switch (memory[MUSIC * 16]) {
		case 5: ball.wb(V::musicAll, 0); return to;
		case 6: {
			const u16 now = place();
			memory[MUSIC * 16 + 1] = (u8)now; memory[MUSIC * 16 + 2] = 0;
			return (u8)now;
		}
		}
		return music_word(3) == 0 ? music_word(1) & 0x7F : to;
	}
};
static Guide *guide;
static void driver(CPU &c)
{
	u16 answer = 0;
	switch (c.AL()) {
	case 0x06: music->volume(min<u16>(c.CX, 256)); break;
	case 0x10: { Held held; answer = (u8)place(); pending = c.BX & 0x7F; break; }
	case 0x11: music->effect(c.CL(), c.BL(), c.BH(), c.DL()); break;
	case 0x12: {
		char name[14];
		for (int i = 0; i < 13; i++) name[i] = c.RB(c.DS, c.DX + i) | (c.RB(c.DS, c.DX + i) >= 'A' ? 32 : 0);
		name[13] = 0;
		{ Held held; next_music = nullptr; pending = -1; }
		File mod = next_load(name, 16);
		if (!music->load(encore::ByteView(mod.data, mod.size))) { answer = 1; break; }
		music->conductor = guide;
		music->volume(256);
		music->start();
		next_music = music;
		break;
	}
	}
	c.AX = answer;
}

// ------------------------------------------------------------ DOS: files and memory
static struct { int file; const u8 *bytes; u32 at, size; bool used, write; char name[14]; } files[4];
static struct { u16 seg, size; bool used; } blocks[8];
static int block_count;
static u8 optns[13];
static void dos(CPU &c)
{
	const u32 to = c.DS * 16 + c.DX;
	auto &f = files[(c.BX - 5) & 3];
	c.CF = false;
	switch (c.AH()) {
	case 0x3D: case 0x3C: {
		int i = 0;
		while (i < 3 && files[i].used) i++;
		auto &n = files[i];
		n = {};
		n.file = -1;
		for (int k = 0; k < 13; k++) { u8 b = memory[to + k]; n.name[k] = b >= 'A' && b <= 'Z' ? b + 32 : b; if (!b) break; }
		n.write = c.AH() == 0x3C;
		if (n.write) ;
		else if (!strcmp(n.name, "ddpcoptn.bin")) { n.bytes = optns; n.size = sizeof optns; }
		else if (!strcmp(n.name, "hiscores.pd1")) {
			if (!best[0][0][0]) { c.AX = 2; c.CF = true; return; }  // (none yet: the program has its own)
			n.bytes = best[0][0]; n.size = sizeof best;
		} else {
			n.file = next_open(n.name);
			if (n.file < 0) {
				static char why[40];
				snprintf(why, sizeof why, "%s is missing", n.name);
				next_fail(why);
			}
			n.size = ng_size(n.file);
		}
		n.used = true;
		c.AX = i + 5;
		return;
	}
	case 0x3F: {
		u32 n = min<u32>(c.CX, f.size - f.at);
		if (to + n > MEMORY) fail("a file is too long");
		if (f.bytes) memcpy(memory + to, f.bytes + f.at, n);
		else if (n && ng_read(f.file, f.at, memory + to, n) != (int)n) fail("a file could not be read");
		f.at += n;
		c.AX = n;
		return;
	}
	case 0x40:
		if (!strcmp(f.name, "hiscores.pd1") && c.CX == sizeof best && memcmp(best, memory + to, sizeof best)) {
			memcpy(best, memory + to, sizeof best);
			next_save_best();
		}
		c.AX = c.CX;
		return;
	case 0x3E: if (f.file >= 0) ng_close(f.file); f.used = false; return;
	case 0x48:
		for (int i = 0; i < block_count; i++) {
			auto &b = blocks[i];
			if (b.used || b.size < c.BX) continue;
			if (b.size > c.BX && block_count < 8) {
				for (int k = block_count++; k > i + 1; k--) blocks[k] = blocks[k - 1];
				blocks[i + 1] = {(u16)(b.seg + c.BX), (u16)(b.size - c.BX), false};
				b.size = c.BX;
			}
			b.used = true;
			c.AX = b.seg;
			return;
		}
		c.AX = 8; c.BX = 0; c.CF = true;
		for (int i = 0; i < block_count; i++) if (!blocks[i].used && blocks[i].size > c.BX) c.BX = blocks[i].size;
		return;
	case 0x49:
		for (int i = 0; i < block_count; i++) if (blocks[i].seg == c.ES) blocks[i].used = false;
		for (int i = 0; i + 1 < block_count; )
			if (!blocks[i].used && !blocks[i + 1].used) {
				blocks[i].size += blocks[i + 1].size;
				for (int k = i + 1; k < block_count - 1; k++) blocks[k] = blocks[k + 1];
				block_count--;
			} else i++;
		return;
	case 0x35: c.ES = 0xF000; c.BX = 0x1000; return;
	case 0x25: case 0x4A: return;
	case 0x4C: longjmp(out, 1);
	}
	fail("DOS is asked for something unknown");
}
void CPU::Int(int n)
{
	if (n == 0x10) { if (AX == 0x13) card.mode(); }
	else if (n == 0x66) driver(*this);
	else dos(*this);
}

// ------------------------------------------------------------ keys
static u8 mapped[256], held[256];           // what each key down stands for; how long it still counts as down
static bool is_down[256];
static u16 state;
static void on_state(u16 s) { state = s; }
static void key(int code, bool down)
{
	if (code == 0x43) { if (down) next_perf ^= 1; return; }     // EXTEND + 9
	is_down[code] = down;
	if (!down) return;
	const HostState &h = *ball.Host;
	int to = code;
	bool flipper = false;
	if (h.Question) {                       // Enter or Space is yes as well (a pad has no Y)
		if (code == K_ENTER || code == K_SPACE) to = 0x15;
		else if (code == K_ESC) to = 0x31;
	} else if (h.Initials) {
		if (code == K_ENTER) to = K_SPACE;
		else if (code == K_LEFT || code == K_DOWN) to = K_LSHIFT;
		else if (code == K_RIGHT || code == K_UP) to = K_RSHIFT;
	} else {
		// the keys by the space bar on the Next, and a pad's sides: the flippers
		if (code == K_CTRL || code == K_RIGHT) to = K_RSHIFT;
		else if (code == K_LEFT) to = K_LSHIFT;
		else if (state == 2 || state == 7) {
			if (code == K_ENTER) to = 0x3B;
			else if (code >= 2 && code <= 9) to = code + 0x3B - 2;   // 1 to 8: a game for that many
		} else if (code == K_M && state != 8) {
			const u8 on = ball.rb(V::musicEnabled) == 1 ? 2 : 1;
			ball.wb(V::musicEnabled, on);
			settings.music = on;
			if (on == 2) ball.playModule();
			else ball.wb(V::musicRequest, state == 3 ? 1 : 0);
			to = 0;
		}
		flipper = to == K_LSHIFT || to == K_RSHIFT || to == K_DOWN;
	}
	mapped[code] = to;
	held[code] = flipper ? 1 : 8;
}
static void keys()
{
	int code; bool down;
	while (next_key(code, down)) key(code & 0xFF, down);
	u8 now[32] = {};
	for (int i = 1; i < 256; i++) {
		if (!is_down[i] && !held[i]) continue;
		if (held[i]) held[i]--;
		const u8 to = mapped[i];
		if (to) now[to >> 3] |= 1 << (to & 7);
	}
	memcpy(memory + DATA * 16 + V::keyState, now, 32);
}

// ------------------------------------------------------------ a frame
static uint32_t due, fraction, since, frames, shown, spent, worst, last;
static void show()
{
	const u32 start = (card.crtc[12] << 8 | card.crtc[13]) * 4;
	const u32 field = 176 * 320, over = start + field > 0x40000 ? start + field - 0x40000 : 0;
	memcpy(screen, card.planes + start, field - over);
	if (over) memcpy(screen + field - over, card.planes, over);
	memcpy(screen + field, card.planes, 24 * 320);
	if (card.dac_new) {
		static u8 rgb[768];
		card.dac_new = false;
		for (int i = 0; i < 768; i++) rgb[i] = card.dac[i] << 2 | card.dac[i] >> 4;
		ng_palette(rgb);
	}
	ng_show(screen, 1);
}
static void next_frame()
{
	const uint32_t now = NG_US;
	const uint32_t took = now - last;
	spent += took;
	if (took > worst) worst = took;
	keys();
	frames++;
	due += 14268;                           // 70.086 a second
	if ((fraction += 3) >= 10) { fraction -= 10; due++; }
	if ((int32_t)(now - due) > 150000) due = now;      // (after a file)
	if ((int32_t)(now - due) < 0 || frames % 4 == 0) {
		show();
		shown++;
		while ((int32_t)(NG_US - due) < 0) ;
	}
	last = NG_US;
	if (last - since >= 4000000) {
		if (next_perf) next_logf("%u frames %u shown/s, engine %u.%u ms (longest %u), state %u ball %d,%d", (unsigned)frames / 4, (unsigned)shown / 4,
			(unsigned)(spent / frames / 1000), (unsigned)(spent / frames / 100 % 10), (unsigned)worst / 1000, state,
			(s16)ball.rw(V::screenX), (s16)ball.rw(V::screenY));
		since = last; frames = shown = spent = worst = 0;
	}
}
void CPU::Hook(u16 address)
{
	if (address == N_wait_vsync) { if (ball.rb(V::soundDriverActive) == 0) next_frame(); return; }
	if (ball.rb(V::soundTick) != 0) return;
	next_frame();
	Push(CS);
	Push(address);
	Call(N_sound_timer_callback);
}

void next_play(int table)
{
	void *mark = next_mark();
	memory = (u8 *)next_alloc(MEMORY);
	{
		void *here = next_mark();
		File exe = next_load("pd.exe", 16);
		if (const char *why = records(exe.data, exe.size)) next_fail(why);
		next_release(here);
	}
	memset(&card, 0, sizeof card);
	card.planes = (u8 *)next_alloc(0x40000);
	card.dac_new = true;
	music = new (next_alloc(sizeof(MusicDriver))) MusicDriver;
	guide = new (next_alloc(sizeof(Guide))) Guide;
	pending = -1;
	memset(files, 0, sizeof files);
	block_count = 1;
	blocks[0] = {(u16)(LOADED + 0x1B0C), 0, false};
	blocks[0].size = 0xA000 - blocks[0].seg;
	const u8 options[13] = {(u8)(settings.five ? 2 : 1), settings.music, 2, settings.angle, 5, 4, 6, 0x40, 7, 2, 0x1A, 1, 1};
	memcpy(optns, options, 13);

	memset(&ball, 0, sizeof ball);
	ball.Host = &ball.host;
	ball.QuickServe = !next_option("slow");
	ball.OnState = on_state;
	state = 1;
	ball.c.SS = LOADED + 0x550; ball.c.SP = 0x200; ball.c.CS = LOADED; ball.c.DS = ball.c.ES = PSP;
	u8 *const tail = memory + PSP * 16 + 0x80;
	tail[0] = 2; tail[1] = ' '; tail[2] = '0' + table; tail[3] = 13;
	memset(mapped, 0, sizeof mapped); memset(held, 0, sizeof held); memset(is_down, 0, sizeof is_down);
	due = since = last = NG_US;
	frames = shown = spent = worst = fraction = 0;
	const u8 was = settings.music;
	if (!setjmp(out)) ball.startTable();
	{ Held held_; next_music = nullptr; }
	for (auto &f : files) if (f.used && f.file >= 0) ng_close(f.file);
	if (settings.music != was) next_save_settings();
	next_logf("table %d left", table + 1);
	next_release(mark);
}
