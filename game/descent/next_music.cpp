// NEXTDOSVAULT: Descent's songs: HMP files (HMI's MIDI), played from the file as
// it is, 120 steps a second:
// - on the AdLib (OPL2), with the game's own instruments (melodic.bnk and the
//   others) and, where there is one, the version made for the AdLib (.hmq);
// - or, with a SoundFont named in the core's menu, on the wavetable synth
//   (port/i_gmmusic.c).
// What Chocolate Descent has in s_midi.cpp and s_sequencer.cpp.
// GPL-3.0 or later, with leave to be linked with the engine
// NEXT: -O2
#include "next_descent.h"
#include "platform/s_midi.h"
#include "cfile/cfile.h"
#include <math.h>
extern "C" {
#include "../port/port.h"
void OPL_InitRegisters(int opl3);
void *Z_TopMalloc(int size) { return next_sram_alloc(size); }
int  gm_start(void);
void gm_silence(void);
void gm_wanted(int first, int key, const unsigned int notes[4]);
void gm_load(void);
void gm_event(int status, int a, int b);
}

static bool gm;

// ------------------------------------------------------------ the AdLib
struct timbre_t { uint8_t r20[2], r40[2], r60[2], r80[2], rE0[2], rC0, note; };
static timbre_t timbre[256];                            // 128: the drums, by key
static char bank[2][16];
static uint16_t fnum[32][12];
static uint8_t quiet[128];                              // a level of 0 .. 127, in the chip's 3/4 dB down
static const uint8_t op[9] = { 0, 1, 2, 8, 9, 10, 16, 17, 18 };
static struct { int8_t ch; uint8_t key, vel; int16_t t; uint16_t pitch; uint32_t since; } voice[9];
static struct { uint8_t prog, vol, expr; int16_t bend; } chan[16];
static uint32_t count;
static int volume = 127;                                // the options' music slider

static void fm_volume(int v)
{
	const timbre_t &t = timbre[voice[v].t];
	const int c = voice[v].ch;
	int up = 63 - quiet[voice[v].vel] - quiet[chan[c].vol] - quiet[chan[c].expr] - quiet[volume];
	if (up < 0) up = 0;
	for (int o = t.rC0 & 1 ? 0 : 1; o < 2; o++)
		ng_opl(0x40 + op[v] + o * 3, (t.r40[o] & 0xC0) | (63 - up * (63 - (t.r40[o] & 63)) / 63));
}
static void fm_pitch(int v, int on)
{
	const int c = voice[v].ch, b = chan[c].bend >> 7;   // 1/32 of a half tone: 2 half tones are 8192
	int note = c == 9 ? timbre[voice[v].t].note : voice[v].key;
	note += (b >> 5) - 12;
	note = note < 0 ? 0 : note > 95 ? 95 : note;
	voice[v].pitch = note / 12 << 10 | fnum[b & 31][note % 12];
	ng_opl(0xA0 + v, voice[v].pitch & 255);
	ng_opl(0xB0 + v, voice[v].pitch >> 8 | on);
}
static void fm_off(int v)
{
	ng_opl(0xB0 + v, voice[v].pitch >> 8);
	voice[v].ch = -1; voice[v].since = ++count;
}
static void fm_on(int c, int key, int vel)
{
	const int n = c == 9 ? 128 + key : chan[c].prog;
	const timbre_t &t = timbre[n];
	int v = -1;
	if ((t.r40[0] & t.r40[1] & 63) == 63) return;       // (a drum there is none of)
	for (int i = 0; i < 9; i++) if (voice[i].ch < 0 && (v < 0 || voice[i].since < voice[v].since)) v = i;
	if (v < 0) {
		for (int i = 0; i < 9; i++) if (v < 0 || voice[i].since < voice[v].since) v = i;
		fm_off(v);
	}
	if (voice[v].t != n) {
		voice[v].t = n;
		for (int o = 0; o < 2; o++) {
			const int at = op[v] + o * 3;
			ng_opl(0x40 + at, 63);
			ng_opl(0x80 + at, 0xFF);                    // (what still dies away ends)
			ng_opl(0x20 + at, t.r20[o]);
			ng_opl(0x60 + at, t.r60[o]);
			ng_opl(0x80 + at, t.r80[o]);
			ng_opl(0xE0 + at, t.rE0[o]);
			if (!o) ng_opl(0x40 + at, t.r40[0]);
		}
		ng_opl(0xC0 + v, t.rC0);
	}
	voice[v].ch = c; voice[v].key = key; voice[v].vel = vel; voice[v].since = ++count;
	fm_volume(v);
	fm_pitch(v, 0x20);
}
static void fm_event(int st, int a, int b)
{
	const int c = st & 15;
	int best = -1;
	switch (st >> 4) {
	case 9: if (b) { fm_on(c, a, b); break; }           // else as a note's end
	case 8:
		for (int v = 0; v < 9; v++) if (voice[v].ch == c && voice[v].key == a && (best < 0 || voice[v].since < voice[best].since)) best = v;
		if (best >= 0) fm_off(best);
		break;
	case 11:
		if (a == 7) chan[c].vol = b; else if (a == 11) chan[c].expr = b;
		else if (a == 121) { chan[c].expr = 127; chan[c].bend = 0; }
		else if (a == 120 || a == 123) { for (int v = 0; v < 9; v++) if (voice[v].ch == c) fm_off(v); break; }
		else break;
		for (int v = 0; v < 9; v++) if (voice[v].ch == c) fm_volume(v);
		break;
	case 12: chan[c].prog = a; break;
	case 14:
		chan[c].bend = (b << 7 | a) - 8192;
		for (int v = 0; v < 9; v++) if (voice[v].ch == c) fm_pitch(v, 0x20);
		break;
	}
}
static void fm_start(void)
{
	static const uint16_t base[12] = { 0x157, 0x16B, 0x181, 0x198, 0x1B0, 0x1CA, 0x1E5, 0x202, 0x220, 0x241, 0x263, 0x287 };
	for (int d = 0; d < 32; d++) for (int n = 0; n < 12; n++)
		fnum[d][n] = base[n] + (((n < 11 ? base[n + 1] : base[0] * 2) - base[n]) * d >> 5);
	quiet[0] = 63;
	for (int i = 1; i < 128; i++) quiet[i] = (int) (-5.7708f * logf(i / 127.0f) + 0.5f);     // (as System Shock's)
	for (int v = 0; v < 9; v++) { voice[v].ch = voice[v].t = -1; voice[v].since = v; }
	count = 9;
	OPL_InitRegisters(0);
	ng_opl(0xBD, 0);
}
// AdLib's instrument bank: names of 12 bytes (a drum's note where AdLib had a
// flag), instruments of 30
static bool read_bank(int k, const char *name)
{
	static uint8_t d[30 * 128];
	uint8_t h[28];
	char s[16];
	int n = 0;
	while (n < 15 && name[n] > ' ') s[n] = name[n], n++;
	s[n] = 0;
	if (!strcmp(s, bank[k])) return true;
	CFILE *f = cfopen(s, "rb");
	if (!f) return false;
	bool ok = cfilelength(f) >= 28 + 128 * 42 && cfread(h, 28, 1, f) == 1;
	const int names = h[12] | h[13] << 8, data = h[16] | h[17] << 8;
	if (ok) {
		cfseek(f, names, SEEK_SET);
		ok = cfread(d, 12 * 128, 1, f) == 1;
		for (int i = 0; ok && i < 128; i++) timbre[k * 128 + i].note = d[i * 12 + 2];
		cfseek(f, data, SEEK_SET);
		ok = ok && cfread(d, 30 * 128, 1, f) == 1;
	}
	cfclose(f);
	if (!ok) return false;
	for (int i = 0; i < 128; i++) {
		timbre_t &t = timbre[k * 128 + i];
		const uint8_t *r = d + i * 30;
		for (int o = 0; o < 2; o++) {
			const uint8_t *q = r + 2 + o * 13;          // ksl multiple feedback attack sustain held decay release level tremolo vibrato ksr connection
			t.r20[o] = (q[9] & 1) << 7 | (q[10] & 1) << 6 | (q[5] & 1) << 5 | (q[11] & 1) << 4 | (q[1] & 15);
			t.r40[o] = (q[0] & 3) << 6 | (q[8] & 63);
			t.r60[o] = (q[3] & 15) << 4 | (q[6] & 15);
			t.r80[o] = (q[4] & 15) << 4 | (q[7] & 15);
			t.rE0[o] = r[28 + o] & 3;
		}
		t.rC0 = (r[4] & 7) << 1 | (r[14] & 1);
	}
	strcpy(bank[k], s);
	for (int v = 0; v < 9; v++) voice[v].t = -1;
	return true;
}
int next_music_banks(const char *melodic, const char *drum)
{
	bool a = read_bank(0, melodic), b = read_bank(1, drum);
	if (!a) a = read_bank(0, "melodic.bnk");
	if (!b) b = read_bank(1, "drum.bnk");
	return a && b;
}

// ------------------------------------------------------------ the song
enum { TRACKS = 32 };
struct place_t { uint32_t at; int wait; };              // wait: steps before the event there
struct track_t { uint32_t end; place_t now, begin, loop; bool on, has_loop; };
static track_t track[TRACKS];
static const uint8_t *volatile song;
static int tracks;
static bool looping;
static uint8_t cc7[16];

static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t) p[3] << 24; }
static int pause_(const uint8_t *d, uint32_t *at, uint32_t end)
{
	int n = 0;
	for (int k = 0; *at < end && k < 28; k += 7) { const uint8_t b = d[(*at)++]; n |= (b & 127) << k; if (b & 128) break; }
	return n;
}
// an event: its status, 0xFF one that says nothing, 0 the end
static int event(const uint8_t *d, uint32_t *at, uint32_t end, int *a, int *b)
{
	if (*at + 2 > end) return 0;
	const int st = d[(*at)++];
	if (st == 0xFF) {
		if (d[*at] == 0x2F) return 0;
		*at += 2 + d[*at + 1];
		return *at < end ? 0xFF : 0;
	}
	if (st < 0x80 || st >= 0xF0) return 0;
	*a = d[(*at)++] & 127;
	*b = (st & 0xE0) == 0xC0 ? 0 : d[(*at)++];
	return st;
}
static void out(int st, int a, int b)
{
	if (gm) {
		if (st >> 4 == 11 && a == 7) { cc7[st & 15] = b; b = b * volume / 127; }
		gm_event(st, a, b & 127);
	} else fm_event(st, a, b & 127);
}
static void quieten(void)
{
	if (gm) gm_silence();
	else for (int v = 0; v < 9; v++) if (voice[v].ch >= 0) fm_off(v);
	for (int c = 0; c < 16; c++) { chan[c].vol = cc7[c] = chan[c].expr = 127; chan[c].bend = 0; }
	if (gm) for (int c = 0; c < 16; c++) out(0xB0 | c, 7, 127);
}
static void step(void)
{
	const uint8_t *d = song;
	bool any = false, again = false;
	for (int i = 0; i < tracks; i++) {
		track_t &t = track[i];
		while (t.on && t.now.wait <= 0) {
			int a, b;
			const int st = event(d, &t.now.at, t.end, &a, &b);
			if (!st) { t.on = false; break; }
			if (st >> 4 == 11 && a >= 103 && a < 120) again |= a == 111;    // (marks of HMI's player; 111: back to the loop's start)
			else if (st != 0xFF) out(st, a, b);
			t.now.wait = pause_(d, &t.now.at, t.end);
		}
		t.now.wait--;
		any |= t.on;
	}
	if (any && !(again && looping)) return;
	if (!looping) { song = nullptr; return; }
	for (int c = 0; c < 16; c++) out(0xB0 | c, 123, 0);
	for (int i = 0; i < tracks; i++) {
		track_t &t = track[i];
		t.now = any && t.has_loop ? t.loop : t.begin;
		if (!any) t.on = t.now.at < t.end;
		else if (!t.has_loop) t.on = false;             // (it played once, before the loop)
		else t.on = true;
	}
}
void next_music_irq(void)
{
	static uint32_t part;
	for (part += 120; part >= 140; part -= 140) if (song) step();
	opl_tick();
}

uint16_t S_StartSong(int length, uint8_t *d, bool loop, uint32_t *handle)
{
	static unsigned int notes[40][4];
	static uint8_t key[40];
	int keys = 0, n = 0;
	S_StopSong();
	if (length < 800 || memcmp(d, "HMIMIDIP", 8)) return 1;
	memset(notes, 0, sizeof notes);
	uint32_t at = 776;
	for (int i = le32(d + 48); i > 0 && n < TRACKS && at + 12 < (uint32_t) length; i--) {
		const uint32_t size = le32(d + at + 4);
		track_t &t = track[n];
		uint32_t p = at + 12;
		int a, b, st, prog[16] = { 0 };
		t.end = at + size > (uint32_t) length ? length : at + size;
		t.begin.wait = pause_(d, &p, t.end); t.begin.at = p;
		t.now = t.begin; t.on = true; t.has_loop = false;
		while ((st = event(d, &p, t.end, &a, &b))) {
			if (st >> 4 == 12) prog[st & 15] = a;
			if (st >> 4 == 9 && b && gm) {
				const int k = (st & 15) == 9 ? 128 : prog[st & 15];
				int j = 0;
				while (j < keys && key[j] != k) j++;
				if (j == keys && keys < 40) key[keys++] = k;
				if (j < 40) notes[j][a >> 5] |= 1u << (a & 31);
			}
			const int wait = pause_(d, &p, t.end);
			if (st >> 4 == 11 && (a == 108 || a == 110) && !t.has_loop) { t.loop.at = p; t.loop.wait = wait; t.has_loop = true; }
		}
		at += size;
		n++;
	}
	if (gm && keys) {
		for (int i = 0; i < keys; i++) gm_wanted(!i, key[i], notes[i]);
		gm_load();
	}
	const uint32_t s = next_irq_off();
	quieten();
	tracks = n; looping = loop;
	song = n ? d : nullptr;
	next_irq_back(s);
	*handle = 0;
	return 0;
}
uint16_t S_StopSong()
{
	const uint32_t s = next_irq_off();
	song = nullptr;
	quieten();
	next_irq_back(s);
	return 0;
}
int S_InitMusic(int) { return 0; }
void S_ShutdownMusic() { S_StopSong(); }
void music_set_volume(int v)
{
	const uint32_t s = next_irq_off();
	volume = v < 0 ? 0 : v > 127 ? 127 : v;
	if (gm) for (int c = 0; c < 16; c++) gm_event(0xB0 | c, 7, cc7[c] * volume / 127);
	else for (int i = 0; i < 9; i++) if (voice[i].ch >= 0) fm_volume(i);
	next_irq_back(s);
}
int next_music_device(void)
{
	static bool started;
	if (!started) {
		started = true;
		const uint32_t s = next_irq_off();
		gm = gm_start();                                // (the instruments' memory is taken while there is some)
		if (!gm) fm_start();
		quieten();
		next_irq_back(s);
	}
	return gm ? _MIDI_GEN : _MIDI_FM;
}

// ------------------------------------------------------------ the CD's and recorded music: there is none
#include "main_shared/hqmusic.h"
bool PlayHQSong(const char *, bool) { return false; }
void StopHQSong() {}
void RBAInit() {}
bool RBAEnabled() { return false; }
void RBAStop() {}
int RBAGetNumberOfTracks() { return 0; }
int RBAGetTrackNum() { return 0; }
int RBAPlayTrack(int) { return 0; }
int RBAPlayTracks(int, int) { return 0; }
bool RBAPeekPlayStatus() { return false; }
