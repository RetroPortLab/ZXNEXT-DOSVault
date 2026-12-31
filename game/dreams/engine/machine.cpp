// NEXT: -O2
// The registers' sums, the video card and the calls between the program's routines.
// After pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

u8 *memory;
Card card;
Ball ball;

u8 CPU::Shl8(u8 a, u8 n) {
	n &= 31;
	if (n == 0) return a;
	const u32 r = n > 8 ? 0 : (u32)a << n;
	CF = r & 0x100;
	OF = (bool)(r & 0x80) != CF;
	szp8((u8)r);
	return (u8)r;
}
void CPU::Daa() {
	const u8 al = AL();
	const bool cf = CF;
	CF = false;
	if ((al & 15) > 9 || AF) { CF = cf || al > 0xF9; SetAL(AL() + 6); AF = true; }
	else AF = false;
	if (al > 0x99 || cf) { SetAL(AL() + 0x60); CF = true; }
	szp8(AL());
}
void CPU::Das() {
	const u8 al = AL();
	const bool cf = CF;
	CF = false;
	if ((al & 15) > 9 || AF) { CF = cf || al < 6; SetAL(AL() - 6); AF = true; }
	else AF = false;
	if (al > 0x99 || cf) { SetAL(AL() - 0x60); CF = true; }
	szp8(AL());
}
void CPU::Call(u16 address) { ball.run(address); }

// a routine by its place in the DOS program, which the tables' records hold too
void Ball::run(u16 address) {
	switch (address) {
#include "dispatch.inc"
	case N_light_animate: lightAnimate(); break;
	default: fail("a routine that is not there");
	}
	c.Ret = c.Pop();
	if (address == N_keyboard_interrupt_handler || address == N_sound_timer_callback || address == N_sound_driver_callback) c.Pop();
	if (address == N_keyboard_interrupt_handler) c.SetFlags(c.Pop());
}

// ---- the card
void Card::mode() {
	static const u8 s[] = {3, 1, 15, 0, 14}, g[] = {0, 0, 0, 0, 0, 0x40, 5, 15, 255};
	static const u8 t[] = {0x5F, 0x4F, 0x50, 0x82, 0x54, 0x80, 0xBF, 0x1F, 0x00, 0x41, 0, 0, 0, 0, 0, 0,
		0x9C, 0x8E, 0x8F, 0x28, 0x40, 0x96, 0xB9, 0xA3, 0xFF};
	memcpy(seq, s, sizeof s);
	memcpy(gc, g, sizeof g);
	memcpy(crtc, t, sizeof t);
	memset(planes, 0, 0x40000);
}
u8 Card::read(u16 off) {
	latches = ((u32 *)planes)[off];
	return latch[gc[4] & 3];
}
void Card::write(u16 off, u8 v) {
	u32 &to = ((u32 *)planes)[off];
	const u8 mask = seq[2];
	if ((gc[5] & 3) == 1) {
		if ((mask & 15) == 15) { to = latches; return; }
		for (int p = 0; p < 4; p++) if (mask >> p & 1) planes[off * 4 + p] = latch[p];
		return;
	}
	if ((mask & 15) == 15) { to = v * 0x01010101u; return; }
	for (int p = 0; p < 4; p++) if (mask >> p & 1) planes[off * 4 + p] = v;
}
u8 Card::in(u16 port) {
	switch (port) {
	case 0x3C4: return seq_at;
	case 0x3C5: return seq[seq_at];
	case 0x3CE: return gc_at;
	case 0x3CF: return gc[gc_at];
	case 0x3D4: return crtc_at;
	case 0x3D5: return crtc[crtc_at];
	case 0x3DA: { static u8 r; return r ^= 9; }
	}
	return 0;
}
void Card::out(u16 port, u8 v) {
	switch (port) {
	case 0x3C4: seq_at = v & 7; break;
	case 0x3C5: seq[seq_at] = v; break;
	case 0x3CE: gc_at = v & 15; break;
	case 0x3CF: gc[gc_at] = v; break;
	case 0x3D4: crtc_at = v & 31; break;
	case 0x3D5: crtc[crtc_at] = v; break;
	case 0x3C8: dac_at = v * 3; break;
	case 0x3C9:
		if (dac[dac_at] != (v & 63)) { dac[dac_at] = v & 63; dac_new = true; }
		if (++dac_at == 768) dac_at = 0;
		break;
	}
}
