// NEXTDOSVAULT: sound: the engine's mixer, the AdLib and the interrupts.
//
// The speech, the effects and the digital music come from files, and a file
// may not be read in an interrupt: the mixer runs in the main loop
// (nextSoundPump, called wherever the engine waits, draws or reads) and fills
// a ring that the sample queue's interrupt empties.  The music's sequencer
// (iMUSE) runs in the timer's interrupt and writes to the AdLib chip.
// GPL-3.0 or later
// NEXT: -O2
#include "next_scumm.h"
#include "audio/mixer.h"
#include "audio/audiostream.h"
#include "audio/timestamp.h"
#include "audio/fmopl.h"
#include "common/mutex.h"
#include "common/timer.h"
#include "common/textconsole.h"
#include "common/util.h"

volatile bool g_nextInIrq;

enum {
	kRate = 22050,
	kRing = 4096,                          // 186 ms
	kAhead = 3072,                         // kept mixed: 139 ms
	kQueue = 640,                          // kept in the Next's queue: 29 ms
	kIrqFrames = 256,
};

// ------------------------------------------------------------ one CPU, no threads: a lock is the interrupts off
class NextMutex : public Common::MutexInternal {
public:
	bool lock() override {
		const uint32_t s = irq_off();
		if (_depth++ == 0)
			_saved = s;
		return true;
	}
	bool unlock() override {
		if (_depth > 0 && --_depth == 0)
			irq_back(_saved);
		return true;
	}
private:
	static int _depth;                     // (of all of them)
	static uint32_t _saved;
};
int NextMutex::_depth;
uint32_t NextMutex::_saved;
Common::MutexInternal *nextMutexCreate() { return new NextMutex(); }

// ------------------------------------------------------------ the engine's timers, from the main loop
class NextTimers : public Common::TimerManager {
public:
	bool installTimerProc(TimerProc proc, int32 interval, void *refCon, const Common::String &) override {
		for (Slot &s : _slots) {
			if (!s.proc) {
				s.proc = proc;
				s.arg = refCon;
				s.us = interval;
				s.due = NG_US + interval;
				return true;
			}
		}
		return false;
	}
	void removeTimerProc(TimerProc proc) override {
		for (Slot &s : _slots)
			if (s.proc == proc)
				s.proc = nullptr;
	}
	void pump() {
		for (Slot &s : _slots) {
			for (int n = 0; n < 4 && s.proc && (int32)(NG_US - s.due) >= 0; ++n) {
				s.due += s.us;
				s.proc(s.arg);
			}
			if (s.proc && (int32)(NG_US - s.due) >= 0)
				s.due = NG_US + s.us;       // (too far behind)
		}
	}
private:
	struct Slot { TimerProc proc; void *arg; uint32 us, due; } _slots[4] = {};
};
static NextTimers *_timers;
Common::TimerManager *nextTimersCreate() { return _timers = new NextTimers(); }

// ------------------------------------------------------------ the mixer
namespace Audio {

class MixerImpl : public Mixer {               // (this name: SoundHandle's friend)
public:
	enum { kChannels = 16, kBuffer = 512 };

	bool isReady() const override { return true; }
	Common::Mutex &mutex() override { return _mutex; }

	void playStream(SoundType type, SoundHandle *handle, AudioStream *stream, int id, byte volume, int8 balance, DisposeAfterUse::Flag autofree, bool permanent, bool reverseStereo) override;
	void stopAll() override {
		for (Channel &c : _channels)
			if (c.stream && !c.permanent)
				end(c);
	}
	void stopID(int id) override {
		for (Channel &c : _channels)
			if (c.stream && c.id == id)
				end(c);
	}
	void stopHandle(SoundHandle h) override { if (Channel *c = find(h)) end(*c); }
	void pauseAll(bool p) override {
		for (Channel &c : _channels)
			if (c.stream)
				pause(c, p);
	}
	void pauseID(int id, bool p) override {
		for (Channel &c : _channels)
			if (c.stream && c.id == id) {
				pause(c, p);
				return;
			}
	}
	void pauseHandle(SoundHandle h, bool p) override { if (Channel *c = find(h)) pause(*c, p); }
	bool isSoundIDActive(int id) const override {
		for (const Channel &c : _channels)
			if (c.stream && c.id == id)
				return true;
		return false;
	}
	int getSoundID(SoundHandle h) const override { const Channel *c = find(h); return c ? c->id : 0; }
	bool isSoundHandleActive(SoundHandle h) const override { return find(h) != nullptr; }

	void muteSoundType(SoundType t, bool mute) override { _mute[t] = mute; volumes(); }
	bool isSoundTypeMuted(SoundType t) const override { return _mute[t]; }
	void setChannelVolume(SoundHandle h, byte v) override { if (Channel *c = find(h)) { c->volume = v; volumes(*c); } }
	byte getChannelVolume(SoundHandle h) const override { const Channel *c = find(h); return c ? c->volume : 0; }
	void setChannelBalance(SoundHandle h, int8 b) override { if (Channel *c = find(h)) { c->balance = b; volumes(*c); } }
	int8 getChannelBalance(SoundHandle h) const override { const Channel *c = find(h); return c ? c->balance : 0; }
	void setChannelFaderL(SoundHandle h, uint8 f) override { if (Channel *c = find(h)) { c->faderL = f; volumes(*c); } }
	uint8 getChannelFaderL(SoundHandle h) const override { const Channel *c = find(h); return c ? c->faderL : 0; }
	void setChannelFaderR(SoundHandle h, uint8 f) override { if (Channel *c = find(h)) { c->faderR = f; volumes(*c); } }
	uint8 getChannelFaderR(SoundHandle h) const override { const Channel *c = find(h); return c ? c->faderR : 0; }
	void setChannelRate(SoundHandle h, uint32 rate) override { if (Channel *c = find(h)) { c->rate = rate; setStep(*c); } }
	uint32 getChannelRate(SoundHandle h) const override { const Channel *c = find(h); return c ? c->rate : 0; }
	void resetChannelRate(SoundHandle h) override { if (Channel *c = find(h)) { c->rate = c->stream->getRate(); setStep(*c); } }
	uint32 getSoundElapsedTime(SoundHandle h) const override { return getElapsedTime(h).msecs(); }
	Timestamp getElapsedTime(SoundHandle h) const override;
	void loopChannel(SoundHandle) override {}  // (never asked for by these games)
	bool hasActiveChannelOfType(SoundType t) const override {
		for (const Channel &c : _channels)
			if (c.stream && c.type == t)
				return true;
		return false;
	}
	void setVolumeForSoundType(SoundType t, int v) override { _volume[t] = CLIP<int>(v, 0, kMaxMixerVolume); volumes(); }
	int getVolumeForSoundType(SoundType t) const override { return _volume[t]; }
	uint getOutputRate() const override { return kRate; }
	bool getOutputStereo() const override { return true; }
	uint getOutputBufSize() const override { return kAhead; }
	uint getOutputBytesPerSample() const override { return 2; }
	bool getClamping() const override { return true; }

	void mix(int16 *to, int frames);           // stereo

private:
	struct Channel {
		AudioStream *stream = nullptr;
		DisposeAfterUse::Flag autofree;
		bool permanent, stereo, swap;
		SoundType type;
		uint32 handle;
		int id, paused;
		byte volume;
		int8 balance;
		uint8 faderL, faderR;
		int l, r;                              // 0 .. 256
		uint32 rate, step, frac;               // 16.16 of the stream's frames a frame out
		uint32 played;                         // frames out
		int at, have;                          // in the buffer, frames
		int last[2], next[2];                  // it goes from last to next
		int16 buffer[kBuffer];
	};
	Channel _channels[kChannels];
	uint32 _seed = 0;
	Common::Mutex _mutex;
	bool _mute[4] = {};
	int _volume[4] = { kMaxMixerVolume, kMaxMixerVolume, kMaxMixerVolume, kMaxMixerVolume };

	Channel *find(SoundHandle h) {
		Channel &c = _channels[h._val % kChannels];
		return c.stream && c.handle == h._val ? &c : nullptr;
	}
	const Channel *find(SoundHandle h) const { return const_cast<MixerImpl *>(this)->find(h); }
	void end(Channel &c) {
		AudioStream *s = c.stream;
		c.stream = nullptr;
		if (c.autofree == DisposeAfterUse::YES)
			delete s;
	}
	void pause(Channel &c, bool p) {
		if (p)
			++c.paused;
		else if (c.paused > 0)
			--c.paused;
	}
	void setStep(Channel &c) { c.step = ((uint64)c.rate << 16) / kRate; }
	void volumes(Channel &c) {
		const int v = _mute[c.type] ? 0 : _volume[c.type] * c.volume;     // 0 .. 256 * 255
		int l = v, r = v;
		if (c.balance < 0)
			r = v * (127 + c.balance) / 127;
		else if (c.balance > 0)
			l = v * (127 - c.balance) / 127;
		c.l = l / 255 * c.faderL / 255;
		c.r = r / 255 * c.faderR / 255;
	}
	void volumes() {
		for (Channel &c : _channels)
			if (c.stream)
				volumes(c);
	}
	bool step(Channel &c);
};

void MixerImpl::playStream(SoundType type, SoundHandle *handle, AudioStream *stream, int id, byte volume, int8 balance, DisposeAfterUse::Flag autofree, bool permanent, bool reverseStereo) {
	if (!stream)
		return;
	int n = -1;
	for (int i = 0; i < kChannels; ++i) {
		// (one of this number plays already)
		if (id != -1 && _channels[i].stream && _channels[i].id == id) {
			if (autofree == DisposeAfterUse::YES)
				delete stream;
			return;
		}
		if (n < 0 && !_channels[i].stream)
			n = i;
	}
	if (n < 0) {
		warning("The mixer has no channel left");
		if (autofree == DisposeAfterUse::YES)
			delete stream;
		return;
	}
	Channel &c = _channels[n];
	c.stream = stream;
	c.autofree = autofree;
	c.permanent = permanent;
	c.stereo = stream->isStereo();
	c.swap = reverseStereo;
	c.type = type;
	c.id = id;
	c.paused = 0;
	c.volume = volume;
	c.balance = balance;
	c.faderL = c.faderR = 255;
	c.rate = stream->getRate();
	c.frac = 0x10000;
	c.played = 0;
	c.at = c.have = 0;
	c.last[0] = c.last[1] = c.next[0] = c.next[1] = 0;
	setStep(c);
	volumes(c);
	c.handle = n + _seed * kChannels;
	_seed = (_seed + 1) & 0x7FFFFFF;
	if (handle)
		handle->_val = c.handle;
}

Timestamp MixerImpl::getElapsedTime(SoundHandle h) const {
	Timestamp t(0, kRate);
	const Channel *c = find(h);
	return c ? t.addFrames(c->played) : t;
}

// the stream's next frame; false: it has none now
bool MixerImpl::step(Channel &c) {
	if (c.at == c.have) {
		const int n = c.stream->readBuffer(c.buffer, kBuffer);
		c.at = 0;
		c.have = n <= 0 ? 0 : c.stereo ? n / 2 : n;
		if (!c.have)
			return false;
	}
	c.last[0] = c.next[0];
	c.last[1] = c.next[1];
	if (c.stereo) {
		c.next[0] = c.buffer[c.at * 2];
		c.next[1] = c.buffer[c.at * 2 + 1];
	} else {
		c.next[0] = c.next[1] = c.buffer[c.at];
	}
	++c.at;
	return true;
}

void MixerImpl::mix(int16 *to, int frames) {
	static int sum[1024 * 2];
	assert(frames <= 1024);
	bool any = false;
	for (Channel &c : _channels) {
		if (!c.stream || c.paused)
			continue;
		if (c.at == c.have && c.stream->endOfStream()) {
			end(c);
			continue;
		}
		if (!any)
			memset(sum, 0, frames * 2 * sizeof(int));
		any = true;
		int *s = sum;
		uint32 frac = c.frac;
		const int l = c.swap ? c.r : c.l, r = c.swap ? c.l : c.r;
		int i = 0;
		for (; i < frames; ++i, s += 2) {
			while (frac >= 0x10000) {
				if (!step(c))
					goto out;
				frac -= 0x10000;
			}
			const int f = frac >> 2;           // (14 bits: it stays in an int)
			const int a = c.last[0] + ((c.next[0] - c.last[0]) * f >> 14);
			const int b = c.stereo ? c.last[1] + ((c.next[1] - c.last[1]) * f >> 14) : a;
			s[0] += a * l >> 8;
			s[1] += b * r >> 8;
			frac += c.step;
		}
	out:
		c.frac = frac;
		c.played += i;
	}
	if (!any) {
		memset(to, 0, frames * 4);
		return;
	}
	for (int i = 0; i < frames * 2; ++i)
		to[i] = CLIP(sum[i], -32768, 32767);
}

} // End of namespace Audio

static Audio::MixerImpl *_mixer;
Audio::Mixer *nextMixerCreate() { return _mixer = new Audio::MixerImpl(); }

// ------------------------------------------------------------ the ring
static int16 _ring[kRing * 2] __attribute__((aligned(4)));
static volatile uint32 _ringIn, _ringOut;
static bool _soundOn;

static void pcmIrq() {
	uint32 out = _ringOut;
	const uint32 in = _ringIn;
	for (int i = 0; i < kIrqFrames; ++i) {
		if (out != in) {
			const int16 *f = _ring + (out % kRing) * 2;
			ng_pcm(f[0], f[1]);
			++out;
		} else {
			ng_pcm(0, 0);
		}
	}
	_ringOut = out;
}

void nextSoundPump() {
	static bool inside;                        // (a stream reads a file, and that calls this)
	if (inside || !_soundOn || g_nextInIrq)
		return;
	inside = true;
	for (;;) {
		const uint32 in = _ringIn;
		const int32 room = kAhead - (int32)(in - _ringOut);
		if (room < 256)
			break;
		const uint32 at = in % kRing;
		const int n = MIN<uint32>(MIN<int32>(room, 1024), kRing - at);
		_mixer->mix(_ring + at * 2, n);
		_ringIn = in + n;
	}
	_timers->pump();
#ifndef NEXT_ONLY_V7
	nextGmPump();
#endif
	inside = false;
}

// ------------------------------------------------------------ the AdLib
// The engine's own driver (audio/adlib.cpp) writes to it, and has its callback
// called by the timer: iMUSE's clock
static class NextOpl *_opl;

class NextOpl : public OPL::OPL {
public:
	~NextOpl() override { stop(); reset(); if (_opl == this) _opl = nullptr; }
	bool init() override { reset(); return true; }
	void reset() override {
		for (int r = 0x40; r < 0x56; ++r)
			ng_opl(r, 0x3F);
		for (int r = 0x60; r < 0xF6; ++r)
			ng_opl(r, 0);
		for (int r = 1; r < 0x40; ++r)
			ng_opl(r, 0);
		ng_opl(1, 0x20);
	}
	void write(int a, int v) override {
		if (a & 1)
			writeReg(_index, v);
		else
			_index = v;
	}
	void writeReg(int r, int v) override { ng_opl(r & 0xFF, v & 0xFF); }
	void setCallbackFrequency(int hz) override { NG_TIMER = 1000000 / hz; }
	void tick() {
		if (_callback && _callback->isValid())
			(*_callback)();
	}

protected:
	void startCallbacks(int hz) override {
		NextLock l;
		_opl = this;
		setCallbackFrequency(hz);
	}
	void stopCallbacks() override {
		NextLock l;
		if (_opl == this)
			_opl = nullptr;
	}

private:
	int _index = 0;
};

namespace Audio {
void Chip::start(TimerCallback *callback, int timerFrequency) {
	_callback.reset(callback);
	startCallbacks(timerFrequency);
}
void Chip::stop() {
	stopCallbacks();
	_callback.reset();
}
}
namespace OPL {
bool OPL::_hasInstance;
OPL::OPL() : _rhythmMode(false) { _hasInstance = true; }
OPL *Config::create(OplType type) { return type == kOpl2 ? new NextOpl() : nullptr; }
Config::DriverId Config::detect(OplType type) { return type == kOpl2 ? 1 : -1; }
}

// ------------------------------------------------------------ the interrupts
// The trap (game/lib/crt0.S) keeps the integer registers only: the program's
// floating point registers, those a call may change, are kept here
#define FREGS(op) \
	op " ft0, 0(%0)\n" op " ft1, 4(%0)\n" op " ft2, 8(%0)\n" op " ft3, 12(%0)\n" \
	op " ft4, 16(%0)\n" op " ft5, 20(%0)\n" op " ft6, 24(%0)\n" op " ft7, 28(%0)\n" \
	op " ft8, 32(%0)\n" op " ft9, 36(%0)\n" op " ft10, 40(%0)\n" op " ft11, 44(%0)\n" \
	op " fa0, 48(%0)\n" op " fa1, 52(%0)\n" op " fa2, 56(%0)\n" op " fa3, 60(%0)\n" \
	op " fa4, 64(%0)\n" op " fa5, 68(%0)\n" op " fa6, 72(%0)\n" op " fa7, 76(%0)\n"

void nextGmTick();

static __attribute__((noinline)) void timerWork() {
	if (_opl)
		_opl->tick();
#ifndef NEXT_ONLY_V7                            // (Full Throttle's music is digital)
	nextGmTick();
#endif
}

static void irq(uint32_t cause) {
	g_nextInIrq = true;
	if (cause == 7) {
		uint32_t f[21];
		NG_TIMER_ACK = 1;
		__asm__ volatile(FREGS("fsw") "frcsr t0\n sw t0, 80(%0)\n" :: "r"(f) : "t0", "memory");
		timerWork();
		__asm__ volatile(FREGS("flw") "lw t0, 80(%0)\n fscsr t0\n" :: "r"(f) : "t0", "memory");
	} else {
		pcmIrq();
	}
	g_nextInIrq = false;
}

void nextSoundStart() {
	if (_soundOn)
		return;
	_soundOn = true;
	ng_pcm_rate(kRate);
	ng_irq = irq;
	NG_TIMER = 1000000 / OPL::OPL::kDefaultCallbackFrequency;
	__asm__ volatile("csrw 0xBC0, %0" :: "r"(1));       // of the outside ones, the sound's
	ng_irq_on((1 << 7) | (1 << 11));
	NG_PCM_LOW = kQueue;
}

// (i_gmmusic.c asks for them too)
void port_irq_start(void) { nextSoundStart(); }

// malloc is called in the interrupts too (iMUSE)
extern "C" {
struct _reent;
static int _mallocDepth;
static uint32_t _mallocSaved;
void __malloc_lock(struct _reent *) {
	const uint32_t s = irq_off();
	if (_mallocDepth++ == 0)
		_mallocSaved = s;
}
void __malloc_unlock(struct _reent *) {
	if (--_mallocDepth == 0)
		irq_back(_mallocSaved);
}
}
