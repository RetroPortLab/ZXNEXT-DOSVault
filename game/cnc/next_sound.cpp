// NEXTDOSVAULT: Command & Conquer's sound: a small mixer under the engine's
// OpenAL calls (shadow/al.h).  A source plays its queue of pieces one after the
// other; all are mixed at 22050 Hz in the interrupt of the core's sample queue.
// If the game is late with the next piece, the source waits for it.
// Also here: the interrupts, with the pointer and the keys at 60 a second.
// GPL-3.0 or later
// NEXT: -O2
#include "next_cnc.h"
#include "al.h"
#include "alc.h"
#include <stdlib.h>
#include <string.h>

enum { RATE = 22050, CHUNK = 64, LOW = 640, SOURCES = 8, BUFFERS = 24, PIECES = 4 };
struct buffer_t { uint8_t *data; int bytes, room; int rate; uint8_t wide, two, used; };
struct source_t {
	volatile uint8_t used, on, paused;
	volatile uint8_t n, done;               // pieces in the queue, and how many of them are played
	uint8_t q[PIECES];
	int pos;                                // in samples of the piece that plays
	uint32_t frac;
	int gain;                               // 0 .. 256
};
static buffer_t buffer[BUFFERS + 1];            // (from 1)
static source_t source[SOURCES + 1];
static volatile bool silent;
volatile uint32_t next_snd_us;
int next_alc;

static inline int sample(const buffer_t &b, int i)
{
	if (b.wide) { const int16_t *p = (const int16_t *) b.data; return b.two ? (p[i * 2] + p[i * 2 + 1]) >> 1 : p[i]; }
	return b.two ? (b.data[i * 2] + b.data[i * 2 + 1] - 256) << 7 : (b.data[i] - 128) << 8;
}
static void mixer(void)
{
	static int32_t mix[CHUNK];
	memset(mix, 0, sizeof mix);
	for (int k = 1; k <= SOURCES; k++) {
		source_t &s = source[k];
		if (!s.on || s.paused || silent) continue;
		int i = 0;
		while (i < CHUNK && s.done < s.n) {
			const buffer_t &b = buffer[s.q[s.done]];
			const int end = b.bytes >> (b.wide + b.two), g = s.gain;
			const uint32_t step = ((uint32_t) b.rate << 11) / (RATE >> 5);
			int pos = s.pos;
			uint32_t frac = s.frac;
			if (step == 65536 - 0 && b.wide && !b.two) {
				const int16_t *p = (const int16_t *) b.data;
				for (; i < CHUNK && pos < end; i++, pos++) mix[i] += p[pos] * g;
			} else {
				for (; i < CHUNK && pos < end; i++) {
					const int a = sample(b, pos), c = pos + 1 < end ? sample(b, pos + 1) : a;
					mix[i] += (a + (((c - a) * (int) (frac >> 8)) >> 8)) * g;
					frac += step;
					pos += frac >> 16;
					frac &= 0xFFFF;
				}
			}
			if (pos >= end) { pos = 0; s.done = s.done + 1; }
			s.pos = pos; s.frac = frac;
		}
	}
	for (int i = 0; i < CHUNK; i++) {
		int v = mix[i] >> 8;
		v = v > 32767 ? 32767 : v < -32768 ? -32768 : v;
		ng_pcm(v, v);
	}
}

// ------------------------------------------------------------ the interrupts
static __attribute__((noinline)) void work(uint32_t cause)
{
	static unsigned ticks;
	const uint32_t t = NG_US;
	if (cause == 7) {
		NG_TIMER_ACK = 1;
		next_net_poll();
		if (++ticks & 3) return;
		next_input_poll();
		next_pointer_draw();
	} else mixer();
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
void next_interrupts_start(void)
{
	ng_pcm_rate(RATE);
	ng_irq = irq;
	__asm__ volatile("csrw 0xBC0, %0" :: "r"(1));   // of the outside interrupts, the sound's
	ng_irq_on(1 << 11 | 1 << 7);
	NG_PCM_LOW = LOW;                               // kept waiting: 29 ms
	NG_TIMER = 4167;                                // 240 times a second: the network's; the pointer's is every 4th
}

// ------------------------------------------------------------ OpenAL
void alGenSources(int n, ALuint *s)
{
	while (n--) {
		int k = 1;
		while (k <= SOURCES && source[k].used) k++;
		if (k > SOURCES) { *s++ = 0; continue; }
		source_t &t = source[k];
		t.on = t.paused = t.n = t.done = 0; t.pos = 0; t.frac = 0; t.gain = 256;
		t.used = 1;
		*s++ = k;
	}
}
void alDeleteSources(int n, const ALuint *s) { while (n--) { source_t &t = source[*s++]; t.on = 0; t.used = 0; t.n = t.done = 0; } }
void alGenBuffers(int n, ALuint *b)
{
	while (n--) {
		int k = 1;
		while (k <= BUFFERS && buffer[k].used) k++;
		if (k > BUFFERS) { *b++ = 0; continue; }
		buffer[k].used = 1; buffer[k].bytes = 0;
		*b++ = k;
	}
}
void alDeleteBuffers(int n, const ALuint *b)
{
	while (n--) {
		buffer_t &t = buffer[*b++];
		const uint32_t s = next_irq_off();
		for (int k = 1; k <= SOURCES; k++) for (int i = 0; i < source[k].n; i++) if (&buffer[source[k].q[i]] == &t) source[k].on = source[k].n = source[k].done = 0;
		next_irq_back(s);
		free(t.data);
		memset(&t, 0, sizeof t);
	}
}
void alBufferData(ALuint b, ALenum format, const void *data, ALsizei n, ALsizei rate)
{
	buffer_t &t = buffer[b];
	if (!b) return;
	if (t.room < n) { free(t.data); t.data = (uint8_t *) malloc(n); t.room = t.data ? n : 0; }
	if (!t.data) n = 0;
	memcpy(t.data, data, n);
	t.bytes = n; t.rate = rate;
	t.wide = format == AL_FORMAT_MONO16 || format == AL_FORMAT_STEREO16;
	t.two = format == AL_FORMAT_STEREO8 || format == AL_FORMAT_STEREO16;
}
void alSourceQueueBuffers(ALuint k, int n, const ALuint *b)
{
	source_t &s = source[k];
	while (n--) {
		if (s.n < PIECES) s.q[s.n] = *b;
		b++;
		__asm__ volatile("" ::: "memory");
		if (s.n < PIECES) s.n = s.n + 1;
	}
}
void alSourceUnqueueBuffers(ALuint k, int n, ALuint *b)
{
	source_t &s = source[k];
	while (n--) {
		const uint32_t i = next_irq_off();
		if (s.n) {
			*b++ = s.q[0];
			if (!s.done) { s.pos = 0; s.frac = 0; } else s.done = s.done - 1;
			s.n = s.n - 1;
			for (int j = 0; j < s.n; j++) s.q[j] = s.q[j + 1];
		}
		next_irq_back(i);
	}
}
void alGetSourcei(ALuint k, ALenum what, ALint *v)
{
	const source_t &s = source[k];
	switch (what) {
	case AL_SOURCE_STATE: *v = s.on && s.done < s.n ? (s.paused ? AL_PAUSED : AL_PLAYING) : AL_STOPPED; break;
	case AL_BUFFERS_QUEUED: *v = s.n; break;
	case AL_BUFFERS_PROCESSED: *v = s.done; break;
	}
}
void alSourcef(ALuint k, ALenum, float v) { source[k].gain = v < 0 ? 0 : v > 1 ? 256 : (int) (v * 256); }
void alSourcePlay(ALuint k) { source[k].paused = 0; source[k].on = 1; }
void alSourceStop(ALuint k) { const uint32_t s = next_irq_off(); source[k].on = source[k].paused = 0; source[k].done = source[k].n; source[k].pos = 0; source[k].frac = 0; next_irq_back(s); }
void alSourcePause(ALuint k) { source[k].paused = 1; }
bool alIsSource(ALuint k) { return k >= 1 && k <= SOURCES && source[k].used; }
void alcSuspendContext(ALCcontext *) { silent = true; }
void alcProcessContext(ALCcontext *) { silent = false; }
