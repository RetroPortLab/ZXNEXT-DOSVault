// NEXTDOSVAULT: System Shock's music.  A score is a file of the Miles sound
// system (XMI) with up to a hundred short pieces; the game's musicai.c chooses
// what plays next, and which layers play above it, up to eight pieces at once.
// They are played here from the file as it is, 120 steps a second:
// - on the AdLib (OPL2), the scores of the sblaster folder, with the timbres of
//   next_timbres.h;
// - or, with a SoundFont named in the core's menu, those of the genmidi folder on
//   the wavetable synth (port/i_gmmusic.c).
// What Shockolate has in Xmi.c, MacTune.c and SDLSound.c.
// GPL-3.0 or later
// NEXT: -O2
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "ngame.h"
#include "../port/port.h"
#include "lg.h"
#include <SDL.h>
#include "error.h"
#include "rect.h"
#include "lgsndx.h"
#include "musicai.h"
#include "MacTune.h"
#include "Xmi.h"
#include "next_ss.h"
#include "next_timbres.h"

void OPL_InitRegisters(int opl3);
void *Z_TopMalloc(int size) { return malloc(size); }
int  gm_start(void);
void gm_silence(void);
void gm_wanted(int first, int key, const unsigned int notes[4]);
void gm_load(void);
void gm_event(int status, int a, int b);

static int gm;
unsigned int NumTracks;
char ChannelThread[16];
int NumUsedChannels;
uchar mlimbs_on = FALSE;
char mlimbs_status = 0;
bool gReadyToQueue;

// ------------------------------------------------------------ the AdLib
static uint16_t fnum[32][12];
static uint8_t quiet[128];                              // a level of 0 .. 127, in the chip's 3/4 dB down
static const uint8_t op[9] = { 0, 1, 2, 8, 9, 10, 16, 17, 18 };
static struct { int8_t ch; uint8_t key, vel; int16_t timbre; uint16_t pitch; uint32_t since; } voice[9];
static struct { uint8_t prog, vol, expr; int16_t bend; } chan[16];
static uint32_t count;

// a timbre: 20 60 80 E0 of the modulator, of the carrier, 40 40, C0, note
static void fm_volume(int v)
{
	const uint8_t *t = timbres[voice[v].timbre];
	const int c = voice[v].ch;
	int up = 63 - quiet[voice[v].vel] - quiet[chan[c].vol] - quiet[chan[c].expr];
	if (up < 0) up = 0;
	for (int o = t[10] & 1 ? 0 : 1; o < 2; o++)
		ng_opl(0x40 + op[v] + o * 3, (t[8 + o] & 0xC0) | (63 - up * (63 - (t[8 + o] & 63)) / 63));
}
static void fm_pitch(int v, int on)
{
	const int c = voice[v].ch, fixed = timbres[voice[v].timbre][11], b = chan[c].bend >> 7;      // 1/32 of a half tone: 2 half tones are 8192
	int note = voice[v].key;
	if (fixed) note = c == 9 ? fixed : note + fixed;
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
	const uint8_t *t = timbres[n];
	int v = -1;
	if ((t[8] & t[9]) == 0xFF) return;                  // (a drum there is none of)
	for (int i = 0; i < 9; i++) if (voice[i].ch < 0 && (v < 0 || voice[i].since < voice[v].since)) v = i;
	if (v < 0) {
		for (int i = 0; i < 9; i++) if (v < 0 || voice[i].since < voice[v].since) v = i;
		fm_off(v);
	}
	if (voice[v].timbre != n) {
		voice[v].timbre = n;
		for (int o = 0; o < 2; o++) {
			const int at = op[v] + o * 3;
			ng_opl(0x40 + at, 63);
			ng_opl(0x80 + at, 0xFF);                    // (what still dies away ends)
			ng_opl(0x20 + at, t[o * 4]);
			ng_opl(0x60 + at, t[o * 4 + 1]);
			ng_opl(0x80 + at, t[o * 4 + 2]);
			ng_opl(0xE0 + at, t[o * 4 + 3] & 3);
			if (!o) ng_opl(0x40 + at, t[8]);
		}
		ng_opl(0xC0 + v, t[10] & 15);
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
	for (int i = 1; i < 128; i++) quiet[i] = (int) (-5.7708f * logf(i / 127.0f) + 0.5f);     // (libADLMIDI's "generic" loudness)
	for (int v = 0; v < 9; v++) { voice[v].ch = voice[v].timbre = -1; voice[v].since = v; }
	count = 9;
	OPL_InitRegisters(0);
	ng_opl(0xBD, 0);
}

// ------------------------------------------------------------ the score
enum { TRACKS = 200, NOTES = 48, EARLY = 12 };          // EARLY: steps before its end that a piece counts as done
typedef struct { uint32_t at, end, steps; uint16_t used; } track_t;
static uint8_t *score;
static track_t track[TRACKS];
static struct { int on, next, wait; const uint8_t *p, *end; uint32_t left; int delay; char map[16]; } th[NUM_THREADS];
static struct { int8_t ch; uint8_t key; int16_t thread; int32_t left; } note[NOTES];
static uint8_t cc7[16];
static uint32_t part;
extern uchar curr_vol_lev;

static uint32_t be32(const uint8_t *p) { return (uint32_t) p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

static uint32_t vlq(const uint8_t **p, const uint8_t *end)
{
	uint32_t n = 0;
	for (int i = 0; i < 4 && *p < end; i++) { const uint8_t b = *(*p)++; n = n << 7 | (b & 127); if (!(b & 128)) break; }
	return n;
}
static uint32_t pause_(const uint8_t **p, const uint8_t *end)
{
	uint32_t n = 0;
	while (*p < end && !(**p & 0x80)) n += *(*p)++;
	return n;
}
// an event: its status (0: the end), its values, a note's length
static int event(const uint8_t **p, const uint8_t *end, int *a, int *b, uint32_t *len)
{
	while (*p < end) {
		const int st = *(*p)++;
		if (st < 0x80) return 0;
		if (st >= 0xF0) {
			if (st == 0xFF && *p < end && *(*p)++ == 0x2F) return 0;
			const uint32_t n = vlq(p, end);
			if (n > (uint32_t) (end - *p)) return 0;
			*p += n;
			return 0xF0;
		}
		if (*p + 2 > end) return 0;
		*a = *(*p)++ & 127;
		*b = (st & 0xE0) == 0xC0 ? 0 : *(*p)++ & 127;
		*len = st >> 4 == 9 ? vlq(p, end) : 0;
		return st;
	}
	return 0;
}

static void out(int st, int a, int b)
{
	if (st >> 4 == 11 && a == 7) { cc7[st & 15] = b; b = b * curr_vol_lev / 100; }
	if (gm) gm_event(st, a, b); else fm_event(st, a, b);
}

// (the interrupt's; for the rest, with it held off)
static void thread_off(int i)
{
	for (int n = 0; n < NOTES; n++) if (note[n].left > 0 && note[n].thread == i) { out(0x80 | note[n].ch, note[n].key, 0); note[n].left = 0; }
	for (int c = 0; c < 16; c++) if (ChannelThread[c] == i) { ChannelThread[c] = -1; NumUsedChannels--; }
	th[i].on = 0;
}
static void thread_on(int i, int t)
{
	int num = 0;
	for (int c = 0; c < 16; c++) if (c != 9 && track[t].used >> c & 1) num++;
	if (NumUsedChannels + num > 15) return;
	NumUsedChannels += num;
	memset(th[i].map, 0, 16);
	th[i].map[9] = 9;
	for (int c = 0; c < 16; c++) if (c != 9 && track[t].used >> c & 1) {
		int d = 0;
		while (d < 15 && (d == 9 || ChannelThread[d] != -1)) d++;
		th[i].map[c] = d;
		ChannelThread[d] = i;
		out(0xB0 | d, 7, 127);
		if (!gm) fm_event(0xB0 | d, 121, 0);
	}
	th[i].p = score + track[t].at; th[i].end = score + track[t].end;
	th[i].left = track[t].steps;
	th[i].delay = pause_(&th[i].p, th[i].end);
	th[i].on = 1;
}
static void step(void)
{
	int a, b;
	uint32_t len;
	for (int n = 0; n < NOTES; n++) if (note[n].left > 0 && !--note[n].left) out(0x80 | note[n].ch, note[n].key, 0);
	for (int i = 0; i < NUM_THREADS; i++) {
		if (!th[i].on) {
			if (th[i].next >= 0 && --th[i].wait <= 0) { const int t = th[i].next; th[i].next = -1; thread_on(i, t); }
			if (!th[i].on) continue;
		}
		if (th[i].left) th[i].left--;
		while (th[i].on && th[i].delay <= 0) {
			const int st = event(&th[i].p, th[i].end, &a, &b, &len);
			if (!st) {
				thread_off(i);
				// (what was asked for in the meantime goes on without a gap)
				if (th[i].next >= 0 && th[i].wait <= 0) { const int t = th[i].next; th[i].next = -1; thread_on(i, t); }
				if (th[i].on) continue;
				break;
			}
			if (st < 0xF0) {
				const int c = th[i].map[st & 15];
				if (st >> 4 == 9 && b) {
					int free = -1;
					for (int n = 0; n < NOTES; n++) {
						// (the same key again: its first end would cut the second short)
						if (note[n].left > 0 && note[n].ch == c && note[n].key == a) { out(0x80 | c, a, 0); note[n].left = 0; }
						if (note[n].left <= 0) free = n;
					}
					if (free >= 0) {
						note[free].ch = c; note[free].key = a; note[free].thread = i; note[free].left = len ? len : 1;
						out(0x90 | c, a, b);
					}
				} else if (st >> 4 != 8 && !(st >> 4 == 11 && a >= 110 && a < 120)) out((st & 0xF0) | c, a, b);
			}
			th[i].delay = pause_(&th[i].p, th[i].end);
		}
		th[i].delay--;
	}
}
void next_music_irq(void)
{
	if (score) for (part += 120; part >= 140; part -= 140) step();
	opl_tick();
}

// ------------------------------------------------------------ for musicai.c
int IsPlaying(int i)
{
	return th[i].next >= 0 || (th[i].on && th[i].left > EARLY);
}
void StartTrack(int i, unsigned int t)
{
	if (t >= NumTracks || i < 0 || i >= NUM_THREADS) return;
	const uint32_t s = irq_off();
	// a layer starts with the piece under it
	th[i].wait = th[i].on ? 0 : i && th[0].on && th[0].left <= EARLY ? th[0].left + 1 : i && th[0].next >= 0 && !th[0].on ? th[0].wait : 0;
	th[i].next = t;
	irq_back(s);
}
void StopTrack(int i)
{
	const uint32_t s = irq_off();
	th[i].next = -1;
	thread_off(i);
	irq_back(s);
}
void StopTheMusic(void)
{
	const uint32_t s = irq_off();
	for (int i = 0; i < NUM_THREADS; i++) { th[i].next = -1; thread_off(i); }
	if (gm) gm_silence(); else for (int v = 0; v < 9; v++) if (voice[v].ch >= 0) fm_off(v);
	for (int c = 0; c < 16; c++) { chan[c].vol = cc7[c] = 127; chan[c].expr = 127; chan[c].bend = 0; }
	irq_back(s);
}
static void forget(void)
{
	StopTheMusic();
	uint8_t *p = score;
	score = 0;
	NumTracks = 0;
	free(p);
}

// a score's pieces; the notes of each instrument in all of them, for the synth
static int read_score(const char *name)
{
	static unsigned int notes[40][4];
	static uint8_t key[40];
	int keys = 0;
	uint32_t size, at;
	uint8_t *d;
	FILE *f = next_fopen(name, "rb");
	if (!f) return 0;
	fseek(f, 0, SEEK_END);
	size = ftell(f);
	if (size < 32 || !(d = malloc(size + 4))) { fclose(f); return 0; }
	if (next_read_at(f, 0, d, size) != size) { fclose(f); free(d); return 0; }
	fclose(f);
	memset(notes, 0, sizeof notes);
	NumTracks = 0;
	for (at = 0; at + 12 <= size && NumTracks < TRACKS; ) {
		const uint32_t n = be32(d + at + 4);
		if (!memcmp(d + at, "FORM", 4) || !memcmp(d + at, "CAT ", 4)) { at += 12; continue; }     // (into it)
		if (!memcmp(d + at, "EVNT", 4)) {
			track_t *t = &track[NumTracks++];
			uint8_t prog[16] = { 0 };
			int a, b, st;
			uint32_t len;
			t->at = at + 8;
			t->end = n > size - t->at ? size : t->at + n;
			t->steps = 0; t->used = 0;
			const uint8_t *p = d + t->at, *end = d + t->end;
			for (t->steps = pause_(&p, end); (st = event(&p, end, &a, &b, &len)); t->steps += pause_(&p, end)) {
				if (st >= 0xF0) continue;
				t->used |= 1 << (st & 15);
				if (st >> 4 == 12) prog[st & 15] = a;
				if (st >> 4 == 9 && b && gm) {
					const int k = (st & 15) == 9 ? 128 : prog[st & 15];
					int i;
					for (i = 0; i < keys && key[i] != k; i++) ;
					if (i == keys && keys < 40) key[keys++] = k;
					if (i < 40) notes[i][a >> 5] |= 1u << (a & 31);
				}
			}
		}
		at += 8 + ((n + 1) & ~1u);
	}
	if (gm && keys) {
		for (int i = 0; i < keys; i++) gm_wanted(!i, key[i], notes[i]);
		gm_load();
	}
	score = d;
	return NumTracks;
}

int MacTuneLoadTheme(char *base, int id)
{
	extern uchar track_table[8][4], transition_table[9], layering_table[32][10], key_table[22][2];
	static const char *const folder[2] = { "sblaster", "genmidi" };
	const int theme = !strncmp(base, "thm", 3);
	char name[48], song[16];
	forget();
	if (theme) snprintf(song, sizeof song, "thm%i", id); else snprintf(song, sizeof song, "%s", base);
	for (int k = 0; k < 2; k++) {
		snprintf(name, sizeof name, "res/sound/%s/%s.xmi", folder[gm ^ k], song);
		if (read_score(name)) break;
	}
	if (theme) {
		snprintf(name, sizeof name, "res/sound/thm%i.bin", id);
		FILE *f = next_fopen(name, "rb");
		if (f) {
			fread(track_table, sizeof track_table, 1, f);
			fread(transition_table, sizeof transition_table, 1, f);
			fread(layering_table, sizeof layering_table, 1, f);
			fread(key_table, sizeof key_table, 1, f);
			fclose(f);
		}
	}
	return OK;
}
void MacTuneKillCurrentTheme(void) { StopTheMusic(); }
int  MacTuneInit(void) { return 0; }
void MacTuneShutdown(void) {}
void MacTuneStartCurrentTheme(void) { if (!IsPlaying(0)) StartTrack(0, 1 + current_request[0].pieceID); }
void MacTuneQueueTune(int tune) {}
void MacTuneUpdateVolume(void)
{
	const uint32_t s = irq_off();
	for (int c = 0; c < 16; c++) if (c == 9 || ChannelThread[c] != -1) out(0xB0 | c, 7, cc7[c]);
	irq_back(s);
}

void next_music_start(void)
{
	memset(ChannelThread, -1, sizeof ChannelThread);
	for (int i = 0; i < NUM_THREADS; i++) th[i].next = -1;
	gm = gm_start();                                    // (the instruments' memory is taken while there is some)
	if (!gm) fm_start();
	port_irq_start();
	NG_TIMER = TICK_US;
	StopTheMusic();
}

// (the options' choice of a MIDI device: there is one)
void ReloadDecXMI(void) {}
unsigned int GetOutputCountXMI(void) { return 1; }
void GetOutputNameXMI(const unsigned int i, char *to, const unsigned int n) { if (n) snprintf(to, n, "%s", gm ? "SoundFont" : "AdLib"); }
