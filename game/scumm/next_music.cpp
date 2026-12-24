// NEXTDOSVAULT: General MIDI: a MIDI driver for ScummVM on the core's wavetable
// synth (game/port/i_gmmusic.c), with the SoundFont named in the core's menu.
//
// The synth plays from recordings in memory, read from the card beforehand: only
// those of the notes that will be played.  So a song is looked through when it
// starts (nextGmScan, from iMUSE's startSound).  iMUSE changes songs as they
// play (other programs, transposed parts): a note that is still missing is
// silent, asked for, and there the next time.  Files can't be read in the
// interrupt, where the events come from: nextGmPump does it.
// GPL-3.0 or later
#include "next_scumm.h"
#include "audio/mididrv.h"

extern "C" {
int  gm_start(void);
void gm_silence(void);
void gm_wanted(int first, int key, const unsigned int notes[4]);
void gm_load(void);
void gm_event(int status, int a, int b);
void opl_tick(void);

// what i_gmmusic.c and opl_next.c ask of Chocolate Doom (a song file's
// functions are not used: iMUSE has its own)
void *Z_TopMalloc(int size) { return malloc(size); }
}

enum { kPatches = 40, kDrums = 128, kNear = 3 };

struct Patch { uint8 key; unsigned int notes[4]; };        // key: the program, or kDrums + the kit
static Patch _want[kPatches];                              // all there are, or will be after the next load
static int _wants;
static volatile bool _asked;                               // more than there are
static volatile bool _loading;                             // the synth's tables are being changed
static uint32 _askedAt;
static bool _started, _tried;

bool nextGmStart() {
	if (!_tried) {
		_tried = true;
		_started = ng_arg("gm", 0) && gm_start();
	}
	return _started;
}

// a note, and those beside it, as a recording serves several; true: it was there
static bool want(int key, int note, bool nearby) {
	int i = 0;
	while (i < _wants && _want[i].key != key)
		++i;
	if (i == _wants) {
		if (_wants == kPatches)
			return true;                       // (no room: the synth does without)
		memset(&_want[i], 0, sizeof(Patch));
		_want[i].key = key;
		++_wants;
	}
	unsigned int *n = _want[i].notes;
	if (n[note >> 5] >> (note & 31) & 1)
		return true;
	const int d = nearby && key < kDrums ? kNear : 0;
	for (int k = MAX(0, note - d); k <= MIN(127, note + d); ++k)
		n[k >> 5] |= 1u << (k & 31);
	return false;
}

class NextGm : public MidiDriver {
public:
	int open() override {
		_open = true;
		return 0;
	}
	bool isOpen() const override { return _open; }
	void close() override {
		_open = false;
		_proc = nullptr;
		gm_silence();
	}
	void send(uint32 b) override;
	void setTimerCallback(void *param, Common::TimerManager::TimerProc proc) override {
		NextLock l;
		_param = param;
		_proc = proc;
	}
	uint32 getBaseTempo() override { return TICK_US; }
	MidiChannel *allocateChannel() override { return nullptr; }
	MidiChannel *getPercussionChannel() override { return nullptr; }

	void tick() {
		if (_proc)
			_proc(_param);
	}

private:
	bool _open = false;
	Common::TimerManager::TimerProc _proc = nullptr;
	void *_param = nullptr;
	uint8 _program[16] = {};
};
static NextGm *_driver;

void NextGm::send(uint32 b) {
	NextLock l;
	const int status = b & 0xFF, a = b >> 8 & 127, v = b >> 16 & 127, ch = status & 15;
	switch (status >> 4) {
	case 12:
		_program[ch] = a;
		break;
	case 9:
		if (v && !want(ch == 9 ? kDrums : _program[ch], a, true) && !_asked) {
			_asked = true;
			_askedAt = NG_MS;
		}
		break;
	}
	if (!_loading)
		gm_event(status, a, v);
}

MidiDriver *nextGmCreate() { return _driver = new NextGm(); }

// the timer's interrupt, 140 times a second.  The song waits while its instruments load
void nextGmTick() {
	if (!_started || _loading)
		return;
	if (_driver)
		_driver->tick();
	opl_tick();
}

static void load() {
	_loading = true;
	_asked = false;
	for (int i = 0; i < _wants; ++i)
		gm_wanted(i == 0, _want[i].key, _want[i].notes);
	gm_load();
	_loading = false;
}

void nextGmPump() {
	// (a little later: a chord asks for more than one)
	if (_asked && NG_MS - _askedAt > 60)
		load();
}

// ------------------------------------------------------------ a song's instruments
static uint32 number(const byte *&p, const byte *end) {
	uint32 n = 0;
	while (p < end) {
		const byte b = *p++;
		n = n << 7 | (b & 127);
		if (!(b & 128))
			break;
	}
	return n;
}

// a track of a MIDI file; new: notes that were not there
static bool track(const byte *p, const byte *end, bool mt32) {
	int program[16] = {};
	byte run = 0;
	bool more = false;
	while (p < end) {
		number(p, end);
		if (p >= end)
			break;
		byte st = *p;
		if (st & 128) {
			++p;
			if (st < 0xF0)
				run = st;
		} else {
			st = run;
		}
		const int ch = st & 15;
		if (st >= 0xF0) {
			if (st == 0xFF && p < end && *p++ == 0x2F)
				break;
			const uint32 n = number(p, end);
			if (n > (uint32)(end - p))
				break;
			// iMUSE's own: a part, in half bytes, its program the last of them
			if (st == 0xF0 && n >= 19 && p[0] == 0x7D && p[1] == 0) {
				const int flags = p[3 + 4 * 2] << 4 | (p[4 + 4 * 2] & 15);
				program[p[2] & 15] = flags & 0x80 ? kDrums : (p[3 + 7 * 2] << 4 | (p[4 + 7 * 2] & 15)) & 127;
			}
			p += n;
			continue;
		}
		if (st < 0x80 || p + 1 >= end)
			break;
		const int a = p[0] & 127, v = p[1] & 127;
		p += (st & 0xE0) == 0xC0 ? 1 : 2;
		if (st >> 4 == 12) {
			program[ch] = a;
		} else if (st >> 4 == 9 && v) {
			const int prog = ch == 9 || program[ch] >= kDrums ? (int)kDrums : mt32 ? MidiDriver::_mt32ToGm[program[ch]] : program[ch];
			if (!want(prog, a, false))
				more = true;
		}
	}
	return more;
}

// others: another song plays, whose instruments stay
void nextGmScan(const byte *p, uint32 size, bool mt32, bool others) {
	if (!_started || !_driver)
		return;
	const byte *end = p + size;
	{
		NextLock l;
		if (!others && _wants > kPatches / 2)
			_wants = 0;
	}
	bool more = false;
	for (; p + 8 <= end; ++p) {
		if (READ_BE_UINT32(p) != MKTAG('M', 'T', 'r', 'k'))
			continue;
		const uint32 n = MIN<uint32>(READ_BE_UINT32(p + 4), end - p - 8);
		p += 8;
		if (track(p, p + n, mt32))
			more = true;
		p += n - 1;
	}
	if (more || !_wants)
		load();
}
