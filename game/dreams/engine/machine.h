// The little of a DOS PC that the table program is written for: its registers, its
// memory, the video card and the driver calls.  After internal/x86, internal/vga and
// internal/dos of pinball-dreams-native (MIT, see LICENSE), made for the Next.
#pragma once
#include <stdint.h>
#include <string.h>

typedef uint8_t u8; typedef int8_t s8; typedef uint16_t u16; typedef int16_t s16; typedef uint32_t u32; typedef int32_t s32;
template <class A, class B> struct Two { A a; B b; };
template <class A, class B, class C> struct Three { A a; B b; C c; };
template <class T, int N> struct Arr { T v[N]; constexpr const T &operator[](int i) const { return v[i]; } T &operator[](int i) { return v[i]; } };
template <class T, int N> constexpr int COUNT(const T (&)[N]) { return N; }
template <class T, int N> constexpr int COUNT(const Arr<T, N> &) { return N; }
template <class T> constexpr T min(T a, T b) { return b < a ? b : a; }
template <class T> constexpr T max(T a, T b) { return a < b ? b : a; }
template <class F> struct Later { F f; Later(F g) : f(g) {} ~Later() { f(); } };       // Go's defer
#define nil nullptr
[[noreturn]] void fail(const char *why);

constexpr u16 PSP = 0x100, LOADED = 0x110;     // where DOS put the program: paragraphs
constexpr u16 DATA = LOADED + 0x8BD, CELLS = LOADED + 0x12A6, LAMPS = LOADED + 0x570, MUSIC = LOADED + 0x1268, SAVE = MUSIC;
constexpr u32 MEMORY = 0xA0000;
extern u8 *memory;                              // MEMORY bytes of it

// The video card without its chained mode: four planes of 64 KB, here side by side
// (byte o of plane p at o * 4 + p), so that a row of the picture is in one piece.
struct Card {
	u8 *planes;                                 // 256 KB
	u8 seq[8], gc[16], crtc[32], attr[32], seq_at, gc_at, crtc_at;
	u8 dac[768];
	int dac_at;
	bool dac_new;
	union { u8 latch[4]; u32 latches; };
	void mode();
	u8 read(u16 off);
	void write(u16 off, u8 v);
	u8 in(u16 port);
	void out(u16 port, u8 v);
};
extern Card card;

struct CPU {
	u16 AX, BX, CX, DX, SI, DI, BP, SP, CS, DS, ES, SS, Ret;
	bool CF, ZF, SF, OF, AF, PF, DF, IF;

	u8 AL() const { return (u8)AX; }
	u8 AH() const { return AX >> 8; }
	u8 BL() const { return (u8)BX; }
	u8 BH() const { return BX >> 8; }
	u8 CL() const { return (u8)CX; }
	u8 CH() const { return CX >> 8; }
	u8 DL() const { return (u8)DX; }
	u8 DH() const { return DX >> 8; }
	void SetAL(u8 v) { AX = (AX & 0xFF00) | v; }
	void SetAH(u8 v) { AX = (AX & 0xFF) | v << 8; }
	void SetBL(u8 v) { BX = (BX & 0xFF00) | v; }
	void SetCL(u8 v) { CX = (CX & 0xFF00) | v; }
	void SetDL(u8 v) { DX = (DX & 0xFF00) | v; }

	u8 RB(u16 seg, u16 off) { return seg == 0xA000 ? card.read(off) : memory[seg * 16 + off]; }
	u16 RW(u16 seg, u16 off) { u8 l = RB(seg, off); return l | RB(seg, off + 1) << 8; }
	void WB(u16 seg, u16 off, u8 v) { if (seg == 0xA000) card.write(off, v); else memory[seg * 16 + off] = v; }
	void WW(u16 seg, u16 off, u16 v) { WB(seg, off, (u8)v); WB(seg, off + 1, v >> 8); }
	void Push(u16 v) { SP -= 2; WW(SS, SP, v); }
	u16 Pop() { u16 v = RW(SS, SP); SP += 2; return v; }
	void Call(u16 address);
	bool Resume(u16 next) { return Ret != next; }
	void Int(int n);
	u8 In(u16 port) { return card.in(port); }
	void Out(u16 port, u8 v) { card.out(port, v); }
	void Hook(u16 address);

	static bool parity(u8 v) { v ^= v >> 4; v ^= v >> 2; v ^= v >> 1; return !(v & 1); }
	void szp8(u8 r) { ZF = r == 0; SF = r >> 7; PF = parity(r); }
	void szp16(u16 r) { ZF = r == 0; SF = r >> 15; PF = parity((u8)r); }
	u8 Add8(u8 a, u8 b, bool carry) { u32 w = a + b + carry; u8 r = (u8)w; CF = w > 0xFF; OF = ((a ^ r) & (b ^ r)) >> 7 & 1; AF = (a ^ b ^ r) & 0x10; szp8(r); return r; }
	u8 Sub8(u8 a, u8 b, bool borrow) { u32 w = (u32)a - b - borrow; u8 r = (u8)w; CF = w > 0xFF; OF = ((a ^ b) & (a ^ r)) >> 7 & 1; AF = (a ^ b ^ r) & 0x10; szp8(r); return r; }
	u16 Add16(u16 a, u16 b, bool carry) { u32 w = a + b + carry; u16 r = (u16)w; CF = w > 0xFFFF; OF = ((a ^ r) & (b ^ r)) >> 15 & 1; AF = (a ^ b ^ r) & 0x10; szp16(r); return r; }
	u16 Sub16(u16 a, u16 b, bool borrow) { u32 w = (u32)a - b - borrow; u16 r = (u16)w; CF = w > 0xFFFF; OF = ((a ^ b) & (a ^ r)) >> 15 & 1; AF = (a ^ b ^ r) & 0x10; szp16(r); return r; }
	u8 Inc8(u8 a) { bool cf = CF; u8 r = Add8(a, 1, false); CF = cf; return r; }
	u16 Dec16(u16 a) { bool cf = CF; u16 r = Sub16(a, 1, false); CF = cf; return r; }
	u8 Logic8(u8 r) { CF = OF = AF = false; szp8(r); return r; }
	u16 Logic16(u16 r) { CF = OF = AF = false; szp16(r); return r; }
	u8 Shl8(u8 a, u8 n);
	void Daa();
	void Das();
	void Movsw() { WW(ES, DI, RW(DS, SI)); SI += DF ? -2 : 2; DI += DF ? -2 : 2; }
	u16 Flags() const { return 2 | CF | PF << 2 | AF << 4 | ZF << 6 | SF << 7 | IF << 9 | DF << 10 | OF << 11; }
	void SetFlags(u16 f) { CF = f & 1; PF = f & 4; AF = f & 0x10; ZF = f & 0x40; SF = f & 0x80; IF = f & 0x200; DF = f & 0x400; OF = f & 0x800; }
};
