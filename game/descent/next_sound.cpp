// NEXTDOSVAULT: Descent's sounds, in place of Chocolate Descent's OpenAL: 32
// voices of 8 bits (11 or 22 kHz) played from where the engine keeps them, the
// Pi's memory, and the films' sound through a ring.  All are mixed at 22050 Hz
// in the interrupt of the core's sample queue.
// Also here: the interrupts, with the music and the keys 140 times a second.
// GPL-3.0 or later, with leave to be linked with the engine
// NEXT: -O2
#include "next_descent.h"
#include "platform/i_sound.h"
extern "C" {
#include "../port/port.h"
}

enum { RATE = 22050, CHUNK = 64, LOW = 640, RING = 32768 };
struct voice_t {
	const uint8_t *p;
	int n, from, to, pos, gl, gr;           // from, to: what is played again
	uint32_t frac, step;
	volatile uint8_t on;
	uint8_t loop;
	int volume, angle;
};
static voice_t voice[_MAX_VOICES];
volatile uint32_t next_snd_us;

// the films': two sides in a word
static uint32_t *ring;
static volatile uint32_t ring_in, ring_out;
static uint32_t ring_step, ring_frac;
static uint8_t film_wide, film_two;
static volatile bool film_waits;

// (a fight is more than there is room for: above three quarters, softer)
static int loud(int v)
{
	const int a = v < 0 ? -v : v;
	int o = 24576 + ((a - 24576) >> 2);
	if (o > 32767) o = 32767;
	return v < 0 ? -o : o;
}
static void mixer(void)
{
	static int32_t lr[CHUNK * 2];
	bool any = false;
	for (voice_t &v : voice) {
		if (!v.on) continue;
		if (!any) { memset(lr, 0, sizeof lr); any = true; }
		const uint8_t *p = v.p;
		const int gl = v.gl, gr = v.gr, end = v.loop ? v.to : v.n;
		const uint32_t step = v.step;
		uint32_t frac = v.frac;
		int pos = v.pos;
		int first = 0;
		if (!(gl | gr)) {
			// not heard: it only goes on
			const uint32_t f = frac + step * CHUNK;
			pos += f >> 16; frac = f & 0xFFFF;
			if (pos >= end) {
				if (!v.loop || v.to <= v.from) v.on = 0;
				else pos = v.from + (pos - v.from) % (v.to - v.from);
			}
			first = CHUNK * 2;
		} else if (step == 0x10000 && !frac && pos + CHUNK < end) {
			// our own rate, as Descent II's are
			const uint8_t *q = p + pos;
			for (int32_t *o = lr; o < lr + CHUNK * 2; o += 4, q += 2) {
				const int a = (q[0] - 128) << 6, b = (q[1] - 128) << 6;
				const int l0 = a * gl, r0 = a * gr, l1 = b * gl, r1 = b * gr;
				const int o0 = o[0] + l0, o1 = o[1] + r0, o2 = o[2] + l1, o3 = o[3] + r1;
				o[0] = o0; o[1] = o1; o[2] = o2; o[3] = o3;
			}
			pos += CHUNK;
			first = CHUNK * 2;
		} else if (step == 0x8000 && !(frac & 0x7FFF) && pos + CHUNK / 2 + 2 < end) {
			// half our rate, as Descent's own are: each sample, and halfway to the next
			const uint8_t *q = p + pos;
			int a = *q++ - 128;
			int32_t *o = lr;
			if (frac) { const int b = *q++ - 128, m = (a + b) << 5; o[0] += m * gl; o[1] += m * gr; o += 2; a = b; }
			for (int i = 0; i < (int) CHUNK / 2 - (frac != 0); i++, o += 4) {
				const int b = *q++ - 128;
				const int l0 = a * gl, r0 = a * gr, l1 = b * gl, r1 = b * gr;
				const int o0 = o[0] + (l0 << 6), o1 = o[1] + (r0 << 6), o2 = o[2] + ((l0 + l1) << 5), o3 = o[3] + ((r0 + r1) << 5);
				o[0] = o0; o[1] = o1; o[2] = o2; o[3] = o3;
				a = b;
			}
			if (frac) { a <<= 6; o[0] += a * gl; o[1] += a * gr; }
			pos += CHUNK / 2;
			first = CHUNK * 2;
		}
		for (int i = first; i < CHUNK * 2; i += 2) {
			if (pos >= end) {
				if (!v.loop || v.to <= v.from) { v.on = 0; break; }
				pos = v.from;
			}
			// a straight line from one sample to the next
			int a = p[pos] - 128, b = pos + 1 < end ? p[pos + 1] - 128 : a;
			a = (a << 6) + ((b - a) * (int) (frac >> 10));
			lr[i] += a * gl; lr[i + 1] += a * gr;
			frac += step;
			pos += frac >> 16;
			frac &= 0xFFFF;
		}
		v.pos = pos; v.frac = frac;
	}
	if (ring && !film_waits && ring_in != ring_out) {
		if (!any) { memset(lr, 0, sizeof lr); any = true; }
		uint32_t at = ring_out;
		for (int i = 0; i < CHUNK * 2 && at != ring_in; i += 2) {
			const uint32_t s = ring[at & (RING - 1)];
			lr[i] += (int16_t) s * 128; lr[i + 1] += ((int32_t) s >> 16) * 128;
			for (ring_frac += ring_step; ring_frac >= 65536 && at != ring_in; ring_frac -= 65536) at++;
		}
		ring_out = at;
	}
	if (!any) { for (int i = 0; i < CHUNK; i++) ng_pcm(0, 0); return; }
	for (int i = 0; i < CHUNK * 2; i += 2) {
		int l = lr[i] >> 7, r = lr[i + 1] >> 7;         // (6 bits below a step, 8 of volume: a full voice is half of all)
		if ((unsigned) (l + 24576) > 49152) l = loud(l);
		if ((unsigned) (r + 24576) > 49152) r = loud(r);
		ng_pcm(l, r);
	}
}

// ------------------------------------------------------------ the interrupts
static __attribute__((noinline)) void work(uint32_t cause)
{
	const uint32_t t = NG_US;
	if (cause == 7) { NG_TIMER_ACK = 1; next_input_poll(); next_music_irq(); }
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
void next_interrupts_start(void)
{
	ng_pcm_rate(RATE);
	ng_irq = irq;
	__asm__ volatile("csrw 0xBC0, %0" :: "r"(1));   // of the outside interrupts, the sound's
	ng_irq_on(1 << 11 | 1 << 7);
	NG_PCM_LOW = LOW;                               // kept waiting: 29 ms
	NG_TIMER = TICK_US;
}

// ------------------------------------------------------------ the engine's calls
int plat_init_audio() { return 0; }
void plat_close_audio() { for (voice_t &v : voice) v.on = 0; }
int plat_get_new_sound_handle()
{
	for (int i = 0; i < _MAX_VOICES; i++) if (!voice[i].on) return i;
	return _ERR_NO_SLOTS;
}
void plat_set_sound_data(int k, unsigned char *data, int length, int rate)
{
	if (k < 0 || k >= _MAX_VOICES) return;
	voice_t &v = voice[k];
	v.on = 0;
	v.p = data; v.n = length; v.from = 0; v.to = length; v.pos = 0; v.frac = 0;
	v.step = (uint32_t) (((uint64_t) rate << 16) / RATE);
}
static void set_gains(voice_t &v)
{
	const int g = v.volume < 0 ? 0 : v.volume > 32767 ? 256 : v.volume >> 7;
	const int a = v.angle < 0 ? 0 : v.angle > 65535 ? 256 : v.angle >> 8;       // 0 the left, 256 the right
	v.gl = g * (a < 128 ? 128 : 256 - a) >> 7;
	v.gr = g * (a > 128 ? 128 : a) >> 7;
}
void plat_set_sound_position(int k, int volume, int angle)
{
	if (k < 0 || k >= _MAX_VOICES) return;
	voice[k].volume = volume; voice[k].angle = angle;
	set_gains(voice[k]);
}
void plat_set_sound_angle(int k, int angle) { if (k >= 0 && k < _MAX_VOICES) { voice[k].angle = angle; set_gains(voice[k]); } }
void plat_set_sound_volume(int k, int volume) { if (k >= 0 && k < _MAX_VOICES) { voice[k].volume = volume; set_gains(voice[k]); } }
void plat_set_sound_loop_points(int k, int start, int end)
{
	if (k < 0 || k >= _MAX_VOICES) return;
	voice_t &v = voice[k];
	v.from = start < 0 || start >= v.n ? 0 : start;
	v.to = end < 0 || end > v.n ? v.n : end;
}
void plat_start_sound(int k, int loop)
{
	if (k < 0 || k >= _MAX_VOICES) return;
	voice[k].loop = loop != 0;
	__asm__ volatile("" ::: "memory");
	voice[k].on = voice[k].p && voice[k].n > 0;
}
void plat_stop_sound(int k) { if (k >= 0 && k < _MAX_VOICES) voice[k].on = 0; }
int plat_check_if_sound_playing(int k) { return k >= 0 && k < _MAX_VOICES && voice[k].on; }
int plat_check_if_sound_finished(int k) { return k >= 0 && k < _MAX_VOICES && !voice[k].on; }

// ------------------------------------------------------------ the films' sound
void mvesnd_init_audio(int format, int rate, int stereo)
{
	mvesnd_close();
	ring_in = ring_out = 0; ring_frac = 0;
	film_wide = format == MVESND_S16LSB; film_two = stereo != 0;
	ring_step = (uint32_t) (((uint64_t) rate << 16) / RATE);
	film_waits = false;
	ring = (uint32_t *) malloc(RING * 4);                   // (the Pi's memory)
}
void mvesnd_queue_audio_buffer(int len, short *data)
{
	if (!ring) return;
	const int n = len >> (film_wide + film_two);
	const uint8_t *b = (const uint8_t *) data;
	uint32_t in = ring_in;
	for (int i = 0; i < n && in - ring_out < RING - 1; i++) {
		int l, r;
		if (film_wide) { l = data[i << film_two]; r = film_two ? data[i * 2 + 1] : l; }
		else { l = (b[i << film_two] - 128) << 8; r = film_two ? (b[i * 2 + 1] - 128) << 8 : l; }
		ring[in++ & (RING - 1)] = (uint32_t) r << 16 | (l & 0xFFFF);
	}
	ring_in = in;
}
void mvesnd_close()
{
	const uint32_t s = next_irq_off();
	uint32_t *p = ring;
	ring = nullptr;
	next_irq_back(s);
	free(p);
}
void mvesnd_pause() { film_waits = true; }
void mvesnd_resume() { film_waits = false; }
void port_irq_start(void) {}                     // (for port/i_gmmusic.c: they run already)
