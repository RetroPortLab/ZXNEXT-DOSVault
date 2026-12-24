// NEXTDOSVAULT: System Shock's sounds: what SDL_mixer did for Shockolate.
// - the effects are Creative Voice files (8 bits, mostly 11 kHz), which stay in
//   the engine's memory while they sound: digifx.c locks each, and it is let go
//   of here when it has ended;
// - the films' and the logs' voices come in blocks, into a ring that the mixer
//   plays (an SDL_AudioStream).
// All are mixed at 22050 Hz, in the interrupt of the core's sample queue.
// GPL-3.0 or later
// NEXT: -O2
#include <stdlib.h>
#include <string.h>
#include "ngame.h"
#include "../port/port.h"
#include "lg.h"
#include "error.h"
#include "res.h"
#include "lgsndx.h"
#include "movie.h"
#include "next_ss.h"

enum { RATE = 22050, CHUNK = 64, QUEUE = 704, RING = 3 * MOVIE_DEFAULT_BLOCKLEN + 1 };

volatile uint32_t next_snd_us;
SDL_AudioDeviceID device = 1;

typedef struct {
	const uint8_t *p, *end;         // what sounds of this part of the file; p 0: free
	const uint8_t *next, *file, *last;      // the part after it, the file's first part and its end
	uint32_t frac, step;            // 16.16 of a sample
	int loops, gl, gr;              // -1: for ever; 0 .. 256
	int ref;                        // the resource, to be let go of; 0: it was
} voice_t;
static volatile voice_t voice[SND_MAX_SAMPLES];
static snd_digi_parms parms[SND_MAX_SAMPLES];

struct SDL_AudioStream { uint32_t frac, step; volatile uint32_t in, out; uint8_t ring[RING]; };
static SDL_AudioStream *volatile stream;
static volatile int stream_off = 1;

// the next part of a Creative Voice file that sounds.  0: the end
static int part(volatile voice_t *v, const uint8_t *q)
{
	uint32_t step = v->step;
	while (q + 4 <= v->last && *q) {
		const int type = *q;
		uint32_t n = q[1] | q[2] << 8 | q[3] << 16;
		const uint8_t *d = q + 4;
		if (n > (uint32_t) (v->last - d)) n = v->last - d;
		q = d + n;
		if (type == 1 && n > 2) { step = ((1000000u / (256 - d[0])) << 11) / (RATE >> 5); d += 2; }
		else if (type == 9 && n > 12) { step = ((d[0] | d[1] << 8 | d[2] << 16) << 11) / (RATE >> 5); d += 12; }
		else if (type != 2 || !n) continue;
		v->step = step;
		v->next = q; v->end = q; v->p = d;
		return 1;
	}
	return 0;
}

static void mixer(void)
{
	static int32_t lr[CHUNK * 2];
	int any = 0;
	memset(lr, 0, sizeof lr);
	for (int c = 0; c < SND_MAX_SAMPLES; c++) {
		volatile voice_t *v = &voice[c];
		const uint8_t *p = v->p, *end = v->end;
		uint32_t frac = v->frac, step = v->step;
		const int gl = v->gl, gr = v->gr;
		if (!p) continue;
		any = 1;
		for (int i = 0; i < CHUNK * 2; i += 2) {
			while (p >= end) {
				if (part(v, v->next) || (v->loops && part(v, v->file) && (v->loops < 0 || v->loops--))) { p = v->p; end = v->end; step = v->step; continue; }
				p = 0;
				break;
			}
			if (!p) break;
			// a straight line from one sample to the next
			int a = p[0] - 128, b = p + 1 < end ? p[1] - 128 : a;
			a = (a << 6) + ((b - a) * (int) (frac >> 10));
			lr[i] += a * gl; lr[i + 1] += a * gr;
			frac += step;
			p += frac >> 16;
			frac &= 0xFFFF;
		}
		v->p = p; v->frac = frac;
	}
	SDL_AudioStream *s = stream;
	if (s && !stream_off && s->in != s->out) {
		uint32_t at = s->out, frac = s->frac;
		const uint32_t in = s->in;
		any = 1;
		for (int i = 0; i < CHUNK * 2 && at != in; i += 2) {
			uint32_t to = at + 1 == RING ? 0 : at + 1;
			int a = s->ring[at] - 128, b = to != in ? s->ring[to] - 128 : a;
			a = ((a << 6) + ((b - a) * (int) (frac >> 10))) * 256;
			lr[i] += a; lr[i + 1] += a;
			for (frac += s->step; frac >= 65536 && at != in; frac -= 65536) at = at + 1 == RING ? 0 : at + 1;
		}
		s->out = at; s->frac = frac;
	}
	if (!any) { for (int i = 0; i < CHUNK; i++) ng_pcm(0, 0); return; }
	for (int i = 0; i < CHUNK * 2; i += 2) {
		int l = lr[i] >> 7, r = lr[i + 1] >> 7;         // (6 bits below a step, 8 of volume: a full voice is half of all)
		l = l > 32767 ? 32767 : l < -32768 ? -32768 : l;
		r = r > 32767 ? 32767 : r < -32768 ? -32768 : r;
		ng_pcm(l, r);
	}
}

// ------------------------------------------------------------ the interrupts
static __attribute__((noinline)) void work(uint32_t cause)
{
	const uint32_t t = NG_US;
	if (cause == 7) { NG_TIMER_ACK = 1; next_music_irq(); }
	else mixer();
	next_snd_us += NG_US - t;
}
// The trap keeps the integer registers only: the floating point registers that
// a call may change are kept here
#define FREGS(op) \
	op " ft0, 0(%0)\n" op " ft1, 4(%0)\n" op " ft2, 8(%0)\n" op " ft3, 12(%0)\n" \
	op " ft4, 16(%0)\n" op " ft5, 20(%0)\n" op " ft6, 24(%0)\n" op " ft7, 28(%0)\n" \
	op " ft8, 32(%0)\n" op " ft9, 36(%0)\n" op " ft10, 40(%0)\n" op " ft11, 44(%0)\n" \
	op " fa0, 48(%0)\n" op " fa1, 52(%0)\n" op " fa2, 56(%0)\n" op " fa3, 60(%0)\n" \
	op " fa4, 64(%0)\n" op " fa5, 68(%0)\n" op " fa6, 72(%0)\n" op " fa7, 76(%0)\n"
static void irq(uint32_t cause)
{
	uint32_t f[21];
	__asm__ volatile(FREGS("fsw") "frcsr t0\n sw t0, 80(%0)\n" :: "r"(f) : "t0", "memory");
	work(cause);
	__asm__ volatile(FREGS("flw") "lw t0, 80(%0)\n fscsr t0\n" :: "r"(f) : "t0", "memory");
}
void port_irq_start(void)
{
	if (ng_irq) return;
	ng_irq = irq;
	__asm__ volatile("csrw 0xBC0, %0" :: "r"(1));       // of the outside interrupts, the sound's
	ng_irq_on((1 << 7) | (1 << 11));
}

void next_sound_start(void)
{
	ng_pcm_rate(RATE);
	port_irq_start();
	NG_PCM_LOW = QUEUE;                                 // kept waiting: 32 ms
}

// ------------------------------------------------------------ the effects
void next_sound_poll(void)
{
	for (int c = 0; c < SND_MAX_SAMPLES; c++) if (!voice[c].p && voice[c].ref) {
		const int ref = voice[c].ref;
		voice[c].ref = 0;
		ResUnlock(ref);
	}
}
static void gains(int c)
{
	int vol = parms[c].vol * 128 / 100, pan = 2 * parms[c].pan;
	if (vol > 128) vol = 128;
	if (vol < 0) vol = 0;
	if (pan > 254) pan = 254;
	voice[c].gl = (254 - pan) * vol >> 7;
	voice[c].gr = pan * vol >> 7;
}
int snd_sample_play(int snd_ref, int len, uchar *smp, struct snd_digi_parms *dprm)
{
	voice_t v;
	int c;
	next_sound_poll();
	for (c = 0; c < SND_MAX_SAMPLES && voice[c].p; c++) ;
	if (c == SND_MAX_SAMPLES || len < 32 || memcmp(smp, "Creative Voice File", 19)) return SND_PERROR;
	memset(&v, 0, sizeof v);
	v.file = smp + (smp[20] | smp[21] << 8);
	v.last = smp + len;
	v.loops = dprm->loops > 0 ? dprm->loops - 1 : -1;
	v.ref = snd_ref;
	if (v.file >= v.last || !part(&v, v.file)) return SND_PERROR;
	parms[c] = *dprm;
	const uint8_t *p = v.p;
	v.p = 0;
	voice[c] = v;
	gains(c);
	voice[c].p = p;
	return c;
}
void snd_end_sample(int c) { if (c >= 0 && c < SND_MAX_SAMPLES) { voice[c].p = 0; next_sound_poll(); } }
bool snd_sample_playing(int c) { return c >= 0 && c < SND_MAX_SAMPLES && voice[c].p != 0; }
snd_digi_parms *snd_sample_parms(int c) { return &parms[c]; }
void snd_sample_reload_parms(snd_digi_parms *sdp)
{
	if (sdp >= parms && sdp < parms + SND_MAX_SAMPLES) gains(sdp - parms);
}
void snd_kill_all_samples(void)
{
	for (int c = 0; c < SND_MAX_SAMPLES; c++) voice[c].p = 0;
	next_sound_poll();
	if (stream) SDL_AudioStreamClear(stream);
}
int snd_start_digital(void) { return OK; }
int snd_stop_digital(void) { return 1; }
void snd_startup(void) {}

// ------------------------------------------------------------ the voices
SDL_AudioStream *SDL_NewAudioStream(int sfmt, int sch, int srate, int dfmt, int dch, int drate)
{
	SDL_AudioStream *s = calloc(1, sizeof *s);
	if (!s) return 0;
	s->step = ((uint32_t) srate << 11) / (RATE >> 5);
	stream_off = 1;
	return stream = s;
}
int SDL_AudioStreamAvailable(SDL_AudioStream *s) { const int n = s->in - s->out; return n < 0 ? n + RING : n; }
int next_stream_room(SDL_AudioStream *s) { return RING - 1 - SDL_AudioStreamAvailable(s); }
int SDL_AudioStreamPut(SDL_AudioStream *s, const void *from, int n)
{
	const uint8_t *p = from;
	if (n > next_stream_room(s)) n = next_stream_room(s);
	while (n > 0) {
		uint32_t in = s->in, k = RING - in;
		if (k > (uint32_t) n) k = n;
		memcpy(s->ring + in, p, k);
		p += k; n -= k;
		__asm__ volatile("" ::: "memory");
		s->in = in + k == RING ? 0 : in + k;
	}
	return 0;
}
void SDL_AudioStreamClear(SDL_AudioStream *s) { const uint32_t i = irq_off(); s->in = s->out = 0; irq_back(i); }
void SDL_FreeAudioStream(SDL_AudioStream *s) { if (stream == s) stream = 0; free(s); }
void SDL_PauseAudioDevice(SDL_AudioDeviceID d, int on) { stream_off = on; }
