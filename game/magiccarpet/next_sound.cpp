// NEXTDOSVAULT: Magic Carpet's sound.  The engine asks a SoundBackend (sound.h)
// for its sound effects and its music:
// - the effects, 8-bit recordings at 11025 Hz, are mixed in the interrupt of
//   the core's sample queue, in stereo;
// - the music is the game's AdLib version: its songs (HMP) are stepped in the
//   timer's interrupt, 120 times a second, through the game's own AdLib driver
//   (opl_driver.cpp), whose register writes go to the core's OPL2.
// The mixer and the song player follow the Magic Carpet port's audio_mixer.cpp.
// GPL-3.0 or later
// NEXT: -O2
#include <stdlib.h>
#include <string.h>
extern "C" {
#include "ngame.h"
}
#include "next_mc.h"
#include "opl_driver.h"
#include "mcengine/sound.h"
#include "mcengine/input.h"
extern "C" {
#include "mcdata/hmp.h"
#include "mcdata/mcfile.h"
}

volatile uint32_t g_snd_us;

namespace {

inline uint32_t irq_off() { uint32_t s; __asm__ volatile("csrrci %0, mstatus, 8" : "=r"(s) :: "memory"); return s & 8; }
inline void irq_back(uint32_t s) { __asm__ volatile("csrs mstatus, %0" :: "r"(s) : "memory"); }
struct Lock { uint32_t s; Lock() : s(irq_off()) {} ~Lock() { irq_back(s); } };

// ------------------------------------------------------------ the effects
enum { kRate = 11025, kChunk = 64, kQueue = 352, kVoices = 32, kMaster = 0x60 };

struct Voice {
	const uint8_t *data;        // 0: free
	uint32_t len, at, frac, step;   // step: 16.16 of a sample
	int loops;                  // more passes; -1: for ever
	int16_t gl, gr;             // 0 .. 0x7fff, the master volume in
	uint16_t volume, pan, gen;
};
Voice _v[kVoices];
uint16_t _gen = 1;

void gains(Voice &v)
{
	// the far side falls to nothing, the near one stays
	const int l = 2 * (65535 - v.pan), r = 2 * v.pan + 2;
	v.gl = (int)((int64_t)v.volume * (l > 65536 ? 65536 : l) >> 16) * kMaster >> 8;
	v.gr = (int)((int64_t)v.volume * (r > 65536 ? 65536 : r) >> 16) * kMaster >> 8;
}
Voice *voice(int h)
{
	if (h < 0 || (h & 63) >= kVoices) return 0;
	Voice *v = &_v[h & 63];
	return v->data && v->gen == (uint16_t)(h >> 6) ? v : 0;
}

void mix(int32_t *lr, int n)
{
	memset(lr, 0, n * 2 * sizeof(int32_t));
	for (Voice &v : _v) {
		if (!v.data) continue;
		for (int i = 0; i < n; i++) {
			const int s = (int)v.data[v.at] - 128;
			lr[i * 2] += s * v.gl;
			lr[i * 2 + 1] += s * v.gr;
			v.frac += v.step;
			v.at += v.frac >> 16;
			v.frac &= 0xFFFF;
			if (v.at >= v.len) {
				if (!v.loops) { v.data = 0; break; }
				v.at %= v.len;
				if (v.loops > 0) v.loops--;
			}
		}
	}
}

void mixer_irq()
{
	static int32_t lr[kChunk * 2];
	mix(lr, kChunk);
	for (int i = 0; i < kChunk * 2; i += 2) {
		int l = lr[i] >> 7, r = lr[i + 1] >> 7;       // (8 bits x 15 bits of volume)
		l = l > 32767 ? 32767 : l < -32768 ? -32768 : l;
		r = r > 32767 ? 32767 : r < -32768 ? -32768 : r;
		ng_pcm(l, r);
	}
}

// ------------------------------------------------------------ the music
// The HMI song player of the game, with channel mapping off (the Magic Carpet
// port's MusicSequencer)
struct Writer : OplWriter { void opl_write(uint8_t reg, uint8_t val) override { ng_opl(reg, val); } };
Writer _writer;
HmiOplDriver *_opl;
uint8_t *_bytes;
mc_hmp_song _song;
bool _songOk, _active;
int _master = 0x7f, _left;
struct { bool on; uint32_t idx, counter; } _tr[MC_HMP_MAX_TRACKS];
uint32_t _acc;
enum { kTimerHz = 120 };

void send(uint8_t st, uint8_t d1, uint8_t d2) { const uint8_t ev[3] = { st, d1, d2 }; _opl->midi_event(ev); }

void rewind()
{
	_left = 0;
	for (uint32_t t = 0; t < MC_HMP_MAX_TRACKS; t++) {
		_tr[t].on = false; _tr[t].idx = _tr[t].counter = 0;
		if (t < _song.track_count && mc_hmp_track_plays(&_song, (int)t, MC_HMP_DEVICE_OPL2)) { _tr[t].on = true; _left++; }
	}
}
void resetChannels()
{
	for (uint32_t t = 0; t < _song.track_count; t++) {
		if (!mc_hmp_track_plays(&_song, (int)t, MC_HMP_DEVICE_OPL2)) continue;
		const uint8_t ch = _song.tracks[t].channel & 15;
		send(0xb0 | ch, 0x7b, 0);
		send(0xb0 | ch, 0x79, 0);
		send(0xe0 | ch, 0x40, 0x40);
		send(0xb0 | ch, 0x07, 0);
	}
}
void unload()
{
	if (_songOk) mc_hmp_free(&_song);
	_songOk = _active = false;
	free(_bytes);
	_bytes = 0;
}
void tick()
{
	if (!_songOk || !_active) return;
	for (uint32_t t = 0; t < _song.track_count; t++) {
		auto &k = _tr[t];
		if (!k.on) continue;
		const mc_hmp_track &ht = _song.tracks[t];
		k.counter++;
		while (k.idx < ht.event_count && ht.events[k.idx].delta <= k.counter) {
			const mc_hmp_event &e = ht.events[k.idx++];
			k.counter = 0;
			if (e.status == 0xff) {
				if (e.d1 != 0x2f) continue;
				k.idx = ht.event_count;
				break;
			}
			if (e.status >= 0xf0) continue;
			if ((e.status & 0xf0) == 0xb0 && e.d1 == 7) send(e.status, 7, (uint8_t)((_master * e.d2) >> 7));
			else send(e.status, e.d1, e.d2);
		}
		if (k.idx >= ht.event_count) {
			k.on = false;
			if (--_left <= 0) {
				_active = false;
				resetChannels();
				rewind();
				return;
			}
		}
	}
}
void music_irq()
{
	if (!_songOk || !_active) { _acc = 0; return; }
	for (_acc += _song.rate; _acc >= kTimerHz; _acc -= kTimerHz) tick();
}

// ------------------------------------------------------------ the fades' timers
int _rate[2];
uint32_t _fadeAcc[2], _fadeUs;

struct Backend : SoundBackend {
	int start(int, int, const uint8_t *data, uint32_t len, int rate, int volume, int pan, int loops, int flags) override {
		if (!data || !len || rate <= 0) return -1;
		Lock l;
		for (int i = 0; i < kVoices; i++) {
			Voice &v = _v[i];
			if (v.data) continue;
			v.len = len; v.at = v.frac = 0;
			v.step = ((uint32_t)rate << 16) / kRate;
			v.loops = (flags & 0x4000) ? loops : 0;
			v.volume = (flags & 0x100) ? (volume < 0 ? 0 : volume > 0x7fff ? 0x7fff : volume) : 0x7fff;
			v.pan = (flags & 0x200) ? (pan < 0 ? 0 : pan > 0xffff ? 0xffff : pan) : 0x7fff;
			gains(v);
			v.gen = _gen;
			_gen = (_gen + 1) & 0x7fff;
			if (!_gen) _gen = 1;
			v.data = data;
			return v.gen << 6 | i;
		}
		return -1;
	}
	void stop(int h) override { Lock l; if (Voice *v = voice(h)) v->data = 0; }
	void set_volume(int h, int volume) override {
		Lock l;
		if (Voice *v = voice(h)) { v->volume = volume < 0 ? 0 : volume > 0x7fff ? 0x7fff : volume; gains(*v); }
	}
	bool is_playing(int h) override { Lock l; return voice(h) != 0; }
	void flush() override { Lock l; for (Voice &v : _v) v.data = 0; }

	bool music_play(int, const uint8_t *song, uint32_t len) override {
		Lock l;
		unload();
		if (!song || !len) return false;
		_bytes = (uint8_t *)malloc(len);
		if (!_bytes) return false;
		memcpy(_bytes, song, len);
		if (!mc_hmp_parse(_bytes, len, &_song)) { free(_bytes); _bytes = 0; return false; }
		_songOk = true;
		rewind();
		_acc = 0;
		_active = true;
		return true;
	}
	void music_stop() override {
		Lock l;
		if (_songOk && _active) { resetChannels(); _active = false; rewind(); }
		unload();
		for (int ch = 0; ch < 16; ch++) { send(0xb0 | ch, 0x79, 0); send(0xb0 | ch, 0x7b, 0); }
		_opl->reset();
	}
	bool music_done() override { return !_active; }
	void music_set_volume(int v) override {
		Lock l;
		_master = v & 0xff;
		for (int ch = 0; ch < 16; ch++) send(0xb0 | ch, 7, (uint8_t)((_master * 0x7f) >> 7));
	}
	void music_set_layer_volume(int v) override { Lock l; for (int ch = 3; ch <= 5; ch++) send(0xb0 | ch, 7, v & 0x7f); }
	void music_timer(MusicTimer which, int hz) override { _rate[which] = hz > 0 ? hz : 0; _fadeAcc[which] = 0; }
};

// ------------------------------------------------------------ the interrupts
__attribute__((noinline)) void irqWork(uint32_t cause)
{
	const uint32_t t = NG_US;
	prof_sample();
	if (cause == 7) { NG_TIMER_ACK = 1; music_irq(); }
	else mixer_irq();
	g_snd_us += NG_US - t;
}

// The trap (game/lib/crt0.S) keeps the integer registers only: the floating
// point registers that a call may change are kept here
#define FREGS(op) \
	op " ft0, 0(%0)\n" op " ft1, 4(%0)\n" op " ft2, 8(%0)\n" op " ft3, 12(%0)\n" \
	op " ft4, 16(%0)\n" op " ft5, 20(%0)\n" op " ft6, 24(%0)\n" op " ft7, 28(%0)\n" \
	op " ft8, 32(%0)\n" op " ft9, 36(%0)\n" op " ft10, 40(%0)\n" op " ft11, 44(%0)\n" \
	op " fa0, 48(%0)\n" op " fa1, 52(%0)\n" op " fa2, 56(%0)\n" op " fa3, 60(%0)\n" \
	op " fa4, 64(%0)\n" op " fa5, 68(%0)\n" op " fa6, 72(%0)\n" op " fa7, 76(%0)\n"
void irq(uint32_t cause)
{
	uint32_t f[21];
	__asm__ volatile(FREGS("fsw") "frcsr t0\n sw t0, 80(%0)\n" :: "r"(f) : "t0", "memory");
	irqWork(cause);
	__asm__ volatile(FREGS("flw") "lw t0, 80(%0)\n fscsr t0\n" :: "r"(f) : "t0", "memory");
}

}  // namespace

void snd_poll(void)
{
	const uint32_t now = NG_US, us = now - _fadeUs;
	_fadeUs = now;
	for (int w = 0; w < 2; w++) {
		const int rate = _rate[w];
		if (!rate) { _fadeAcc[w] = 0; continue; }
		_fadeAcc[w] += (us > 200000 ? 200000 : us) * rate;
		for (int n = 0; _fadeAcc[w] >= 1000000u && _rate[w] == rate && n < 64; n++) {
			_fadeAcc[w] -= 1000000u;
			music_fade_tick((MusicTimer)w);
		}
	}
}

void snd_start(const char *game_dir)
{
	static Backend backend;
	char p[200];
	mc_blob inst = {}, drum = {};
	_opl = new HmiOplDriver(&_writer);
	g_sound_quality = ng_arg("snd", 0) ? atoi(ng_arg("snd", 0)) : 3;     // the 11025 Hz recordings: 3 the small set, 0 all
	g_sound_available = g_sound_on = 1;
	mc_path_join(p, sizeof(p), game_dir, "data/inst.bnk");
	const int a = mc_read_unpacked(p, &inst);
	mc_path_join(p, sizeof(p), game_dir, "data/drum.bnk");
	if (a && mc_read_unpacked(p, &drum) && inst.len && drum.len) {
		_opl->init(0x388);
		_opl->set_timbre_bank(inst.data, inst.len);
		_opl->set_timbre_bank(drum.data, drum.len);
		g_music_device = 0;               // the AdLib songs (music<set>-0)
		g_music_available = g_music_on = 1;
	}
	mc_blob_free(&inst);
	mc_blob_free(&drum);
	sound_set_backend(&backend);
	_fadeUs = NG_US;

	ng_pcm_rate(kRate);
	ng_irq = irq;
	NG_TIMER = 1000000 / kTimerHz;
	__asm__ volatile("csrw 0xBC0, %0" :: "r"(1));       // of the outside interrupts, the sound's
	ng_irq_on((1 << 7) | (1 << 11));
	NG_PCM_LOW = kQueue;
}
