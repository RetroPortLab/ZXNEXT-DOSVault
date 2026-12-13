// NEXTDOSVAULT: next/fx.v on the PC, to the last bit (its settings as the menu gives them)
// GPL-3.0
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct { int vm, vs, mono, lp, rev, cho, bass, treble; } fxset_t;
static uint64_t fx_rom[512]; static int32_t fx_r[64], fx_dr[8192], fx_dc[1024], fx_gain = 65536; static int fx_odd, fx_pr, fx_pc; static uint32_t fx_lfo;
static void fx_load(const char *f) { FILE *h = fopen(f, "r"); unsigned long long v; for (int i = 0; i < 512 && h && fscanf(h, "%llx", &v) == 1; i++) fx_rom[i] = v; if (!h) { puts("no fx.hex"); exit(1); } fclose(h); }
static int fx_par(int n, const fxset_t *s)
{
	static const int sh[9] = { -39446, -32690, -24185, -13479, 0, 16970, 38331, 65226, 99082 };
	int tri = fx_lfo & 0x8000 ? ~fx_lfo & 0x7FFF : fx_lfo & 0x7FFF;
	switch (n) {
	case 0: return s->vm << 9; case 1: return s->vs << 9; case 2: return s->mono ? 65536 : 131071; case 3: return s->mono ? 65536 : 0;
	case 4: return s->rev == 3 ? 63600 : s->rev == 2 ? 58400 : 52400; case 5: return s->rev == 3 ? 45900 : s->rev == 2 ? 29500 : s->rev ? 16400 : 0;
	case 6: return s->cho == 3 ? 65536 : s->cho == 2 ? 45900 : s->cho ? 26200 : 0; case 7: return sh[s->bass]; case 8: return sh[s->treble];
	case 9: return !s->lp ? 65536 : s->lp & 1 ? 54050 : 38270; case 10: return fx_gain;
	case 11: return (tri & 255) << 8; case 12: return 65536 - ((tri & 255) << 8); case 13: return (~tri & 255) << 8; case 14: return 65536 - ((~tri & 255) << 8);
	}
	return 0;
}
// in: opl l r, synth l r, its reverb and chorus, effects l r; out 16.4
static void fx_run(const int *in, const fxset_t *s, int *out)
{
	int64_t acc = 0; int32_t m[260], wait[8][2], ol = 0; int or_ = 0;
	fx_odd ^= 1; fx_pc = (fx_pc - 1) & 1023; if (!fx_odd) fx_pr = (fx_pr - 1) & 8191; fx_lfo = (fx_lfo + 1) & 0xFFFF;
	if (fx_gain != 65536) fx_gain++;
	int tri = fx_lfo & 0x8000 ? ~fx_lfo & 0x7FFF : fx_lfo & 0x7FFF;
	(void)wait; (void)or_; memset(m, 0, sizeof(m));
	for (int i = 0; i < 256; i++) {
		uint64_t q = fx_rom[fx_odd << 8 | i]; int a = q >> 36 & 0x3FFF, w = q >> 50 & 1 ? tri >> 8 : q >> 51 & 1 ? ~tri >> 8 & 127 : 0;
		int at = a & 8192 ? (fx_pc + (a & 1023) + w) & 1023 : (fx_pr + a) & 8191;
		m[i + 2] = (a & 8192 ? fx_dc[at] : fx_dr[at]) * 16;
		int k = q >> 25 & 3, r = q >> 19 & 63; int64_t x = k & 2 ? in[r & 7] * 64 : k ? m[i] : fx_r[r];
		int c = q >> 18 & 1 ? fx_par(q & 15, s) : (int)((q & 0x3FFFF) ^ 0x20000) - 0x20000;
		acc = (q >> 27 & 1 ? 0 : acc) + x * c;
		int64_t y = (acc + 32768) >> 16; y = y > 0xFFFFFF ? 0xFFFFFF : y < -0x1000000 ? -0x1000000 : y;
		if (q >> 28 & 1) fx_r[q >> 29 & 63] = (int32_t)y;
		if (q >> 35 & 1) { int64_t d = (y < 0 ? y + 15 : y) >> 4; d = d > 131071 ? 131071 : d < -131072 ? -131072 : d; if (a & 8192) fx_dc[at] = (int)d; else fx_dr[at] = (int)d; }
		if (q >> 52 & 3) {
			int64_t v = (y + 2) >> 2; v = v > 524287 ? 524287 : v < -524288 ? -524288 : v;
			if (q >> 52 & 1) ol = (int)v; else { out[0] = ol; out[1] = (int)v; }
			if ((y < 0 ? -y : y) >> 6 > 31000) fx_gain -= fx_gain >> 5;
		}
	}
}
