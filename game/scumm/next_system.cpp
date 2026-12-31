// NEXTDOSVAULT: the machine as ScummVM's engine sees it: the picture and its
// palette, the pointer, the keys, the pads and the time.
//
// The engine draws into _game (320 x 200, a byte a pixel).  updateScreen adds
// the pointer and shows it, only when something changed.
//
// The pointer is the mouse's; the cursor keys and a pad's directions move it
// too, the longer the faster.  Its buttons: SYMBOL SHIFT (Ctrl) left, GRAPH
// (Alt) right, and the keypad's 0 and full stop, which the pads' buttons send
// (header.inc).
// GPL-3.0 or later
#include "next_scumm.h"
#include "common/events.h"
#ifdef NEXT_ONLY_V7
#include "scumm/scumm.h"
#endif
#ifdef NEXT_OTHER_ENGINE
#include "backends/keymapper/keymapper.h"
#endif
#include "common/queue.h"
#include "common/rect.h"
#include "common/textconsole.h"
#include "common/savefile.h"
#include "common/timer.h"
#include "common/config-manager.h"
#include "graphics/paletteman.h"
#include "graphics/surface.h"
#include "graphics/pixelformat.h"
#include "backends/audiocd/audiocd.h"
#include "audio/audiostream.h"
#include "audio/decoders/wave.h"
#include "common/file.h"
#include "backends/fs/fs-factory.h"
#include "backends/fs/abstract-fs.h"
#include <stdarg.h>

enum { W = 320, H = 200, kCursorMax = 80 };

static byte _game[W * H] __attribute__((aligned(4)));
static byte _frame[W * H] __attribute__((aligned(32)));
static byte _palette[768];
static bool _dirty, _paletteDirty;
bool g_nextQuit;

byte *nextScreen() { return _game; }
byte *nextScratch() { return _frame; }      // 320 x 200 bytes, free between two updateScreen
void nextScreenDirty() { _dirty = true; }
void nextSystemPalette(byte *rgb768) { memcpy(rgb768, _palette, 768); }

void nextLog(const char *format, ...) {
	char t[200];
	va_list va;
	va_start(va, format);
	vsnprintf(t, sizeof(t), format, va);
	va_end(va);
	for (char *s = t; *s; ++s)
		if (*s == '\n' || *s == '\r')
			*s = s[1] ? ' ' : 0;
	ng_log(t);
}

// ------------------------------------------------------------ the pointer
static struct {
	byte pixels[kCursorMax * kCursorMax];
	int w, h, hotX, hotY;
	uint32 key;
	bool shown;
	int x, y;
	byte pal[3 * 16];                  // (Rebel Assault's menus: a pointer with its own colours)
	bool ownPal;
} _cursor;

static void cursorDraw(byte *to) {
	byte nearest[16];
	if (_cursor.ownPal)                   // (there is one palette: the nearest colours in it)
		for (int c = 0; c < 16; ++c) {
			int best = 0x7FFFFFFF;
			for (int i = 0; i < 256; ++i) {
				int far = 0;
				for (int k = 0; k < 3; ++k) {
					const int d = _palette[i * 3 + k] - _cursor.pal[c * 3 + k];
					far += d * d;
				}
				if (far < best) {
					best = far;
					nearest[c] = i;
				}
			}
		}
	const int x0 = _cursor.x - _cursor.hotX, y0 = _cursor.y - _cursor.hotY;
	for (int y = 0; y < _cursor.h; ++y) {
		if (y0 + y < 0 || y0 + y >= H)
			continue;
		const byte *s = _cursor.pixels + y * _cursor.w;
		byte *d = to + (y0 + y) * W + x0;
		for (int x = 0; x < _cursor.w; ++x)
			if (s[x] != _cursor.key && x0 + x >= 0 && x0 + x < W)
				d[x] = _cursor.ownPal ? nearest[s[x] & 15] : s[x];
	}
}

// ------------------------------------------------------------ events
class NextEvents : public Common::EventManager {
public:
	bool pollEvent(Common::Event &event) override;
	void pushEvent(const Common::Event &event) override {
		if (event.type == Common::EVENT_QUIT)
			g_nextQuit = true;
		_queue.push(event);
	}
	void purgeMouseEvents() override { purge(true); }
	void purgeKeyboardEvents() override { purge(false); }
	Common::Point getMousePos() const override { return Common::Point(_cursor.x, _cursor.y); }
	int getButtonState() const override { return _buttons; }
	int getModifierState() const override { return _mods; }
	int shouldQuit() const override { return g_nextQuit; }
	int shouldReturnToLauncher() const override { return false; }
	void resetReturnToLauncher() override {}
	void resetQuit() override { g_nextQuit = false; }
	void clear();                          // what the player did so far is not wanted

#ifdef NEXT_OTHER_ENGINE                       // (0.96: named sets of keys, to switch off and on)
	Common::Keymapper *getKeymapper() override { return &_keymapper; }
	Common::Keymapper _keymapper;
#else
	Common::Keymapper *getKeymapper() override { return nullptr; }
#endif
	Common::Keymap *getGlobalKeymap() override { return nullptr; }

	void read();                           // what waits at the hardware
	void warp(int x, int y) { _cursor.x = CLIP(x, 0, W - 1); _cursor.y = CLIP(y, 0, H - 1); _fx = _fy = 0; }

private:
	Common::Queue<Common::Event> _queue;
	int _buttons = 0, _mouseButtons = 0, _keyButtons = 0, _mods = 0;
	uint _held = 0;                        // the directions held: up, down, left, right
	uint32 _heldMs = 0, _heldFor = 0;
	int _fx = 0, _fy = 0;                  // 1/256 pixel
	int _repeatCode = 0;
	uint32 _repeatAt = 0;

	void purge(bool mouse);
	void moved(int dx, int dy);
	void buttons(int now);
	void key(int code, bool down, bool repeat = false);
	void steer();
#ifdef NEXT_REBEL
	void action(Scumm::ScummAction what, bool down);
#endif
};

#ifdef NEXT_OTHER_ENGINE
uint32 (*g_nextKeyAction)(const Common::KeyState &key);
#endif
static NextEvents *_events;
static Common::EventObserver *_observer;       // (Rebel Assault looks at the events before the engine does)

void NextEvents::purge(bool mouse) {
	Common::Queue<Common::Event> keep;
	while (!_queue.empty()) {
		const Common::Event e = _queue.pop();
		const bool key = e.type == Common::EVENT_KEYDOWN || e.type == Common::EVENT_KEYUP;
		const bool mice = e.type >= Common::EVENT_MOUSEMOVE && e.type <= Common::EVENT_MBUTTONUP;
		if (mouse ? !mice : !key)
			keep.push(e);
	}
	while (!keep.empty())
		_queue.push(keep.pop());
}

void NextEvents::clear() {
	Common::Queue<Common::Event> keep;
	while (!_queue.empty()) {
		const Common::Event e = _queue.pop();
		if (e.type == Common::EVENT_LBUTTONUP || e.type == Common::EVENT_RBUTTONUP || e.type == Common::EVENT_CUSTOM_ENGINE_ACTION_END)
			keep.push(e);
	}
	while (!keep.empty())
		_queue.push(keep.pop());
}

#ifdef NEXT_REBEL
// Rebel Assault: the keys are what a game pad's cross and buttons are to ScummVM
void NextEvents::action(Scumm::ScummAction what, bool down) {
	Common::Event e;
	e.type = down ? Common::EVENT_CUSTOM_ENGINE_ACTION_START : Common::EVENT_CUSTOM_ENGINE_ACTION_END;
	e.customType = what;
	_queue.push(e);
}
#endif

void NextEvents::moved(int dx, int dy) {
	Common::Event e;
	e.type = Common::EVENT_MOUSEMOVE;
	e.mouse = getMousePos();
	// (one is enough: the engine looks only at where it is)
	e.relMouse = Common::Point(dx, dy);
	if (!_queue.empty() && _queue.back().type == Common::EVENT_MOUSEMOVE) {
		_queue.back().mouse = e.mouse;
		_queue.back().relMouse += e.relMouse;
	}
	else
		_queue.push(e);
}

void NextEvents::buttons(int now) {
	const int change = now ^ _buttons;
	_buttons = now;
	for (int b = 1; b <= 2; ++b) {
		if (!(change & b))
			continue;
		Common::Event e;
		e.type = b == 1 ? (now & b ? Common::EVENT_LBUTTONDOWN : Common::EVENT_LBUTTONUP)
			: (now & b ? Common::EVENT_RBUTTONDOWN : Common::EVENT_RBUTTONUP);
		e.mouse = getMousePos();
		_queue.push(e);
	}
}

static const char kLetters[2][0x3B] = {        // by scan code, without and with Shift
	"\0\0" "1234567890-=\0\0qwertyuiop[]\0\0asdfghjkl;'`\0\\zxcvbnm,./\0*\0 ",
	"\0\0" "!\"#$%^&*()_+\0\0QWERTYUIOP{}\0\0ASDFGHJKL:@~\0|ZXCVBNM<>?\0*\0 "
};

void NextEvents::key(int code, bool down, bool repeat) {
	using namespace Common;
	int mod = 0;
	switch (code) {
#ifdef NEXT_REBEL
	case 0xC8: action(Scumm::kScummActionInsaneUp, down); return;
	case 0xD0: action(Scumm::kScummActionInsaneDown, down); return;
	case 0xCB: action(Scumm::kScummActionInsaneLeft, down); return;
	case 0xCD: action(Scumm::kScummActionInsaneRight, down); return;
	case 0x52: case 0x1D: case 0x9D: action(Scumm::kScummActionInsaneAttack, down); return;
	case 0x53: case 0x38: case 0xB8: action(Scumm::kScummActionInsaneSwitch, down); return;
	case 0x01: action(Scumm::kScummActionInsaneSkip, down); return;
#else
	case 0xC8: case 0xD0: case 0xCB: case 0xCD: {
		const uint bit = code == 0xC8 ? 1 : code == 0xD0 ? 2 : code == 0xCB ? 4 : 8;
		if (down) {
			if (!_held) {
				_heldMs = NG_MS;
				_heldFor = 0;
			}
			_held |= bit;
		} else {
			_held &= ~bit;
		}
		return;
	}
	case 0x52: case 0x1D: case 0x9D:             // left button
		_keyButtons = down ? _keyButtons | 1 : _keyButtons & ~1;
		buttons(_mouseButtons | _keyButtons);
		return;
	case 0x53: case 0x38: case 0xB8:             // right button
		_keyButtons = down ? _keyButtons | 2 : _keyButtons & ~2;
		buttons(_mouseButtons | _keyButtons);
		return;
#endif
	case 0x2A: case 0x36: mod = KBD_SHIFT; break;
	}
	if (mod) {
		_mods = down ? _mods | mod : _mods & ~mod;
		return;
	}

	KeyState k;
	k.flags = _mods;
	if (code < 0x3A && kLetters[0][code]) {
		k.keycode = (KeyCode)(byte)kLetters[0][code];
		k.ascii = (byte)kLetters[_mods & KBD_SHIFT ? 1 : 0][code];
	} else if (code >= 0x3B && code <= 0x44) {
		k.keycode = (KeyCode)(KEYCODE_F1 + code - 0x3B);
		k.ascii = ASCII_F1 + code - 0x3B;
	} else {
		static const struct { byte scan; uint16 key; byte ascii; } others[] = {
			{ 0x01, KEYCODE_ESCAPE, 27 }, { 0x0E, KEYCODE_BACKSPACE, 8 }, { 0x0F, KEYCODE_TAB, 9 },
			{ 0x1C, KEYCODE_RETURN, 13 }, { 0x9C, KEYCODE_RETURN, 13 },
			{ 0x47, KEYCODE_KP7, '7' }, { 0x48, KEYCODE_KP8, '8' }, { 0x49, KEYCODE_KP9, '9' },
			{ 0x4B, KEYCODE_KP4, '4' }, { 0x4C, KEYCODE_KP5, '5' }, { 0x4D, KEYCODE_KP6, '6' },
			{ 0x4F, KEYCODE_KP1, '1' }, { 0x50, KEYCODE_KP2, '2' }, { 0x51, KEYCODE_KP3, '3' },
			{ 0x4A, KEYCODE_KP_MINUS, '-' }, { 0x4E, KEYCODE_KP_PLUS, '+' }, { 0xB5, KEYCODE_SLASH, '/' },
			{ 0xD3, KEYCODE_DELETE, 127 },
		};
		uint i = 0;
		while (i < ARRAYSIZE(others) && others[i].scan != code)
			++i;
		if (i == ARRAYSIZE(others))
			return;
		k.keycode = (KeyCode)others[i].key;
		k.ascii = others[i].ascii;
	}

	Event e;
#if defined(NEXT_ONLY_V7) && !defined(NEXT_REBEL)  // (Full Throttle's Shift+V: wins a fight on the road)
	if (code == 0x2F && (!down || _mods & KBD_SHIFT) && !repeat) {
		e.type = down ? EVENT_CUSTOM_ENGINE_ACTION_START : EVENT_CUSTOM_ENGINE_ACTION_END;
		e.customType = Scumm::kScummActionInsaneCheat;
		_queue.push(e);
	}
#endif
#ifdef NEXT_OTHER_ENGINE
	if (g_nextKeyAction && !repeat) {
		const uint32 action = g_nextKeyAction(k);
		if (action) {
			e.type = down ? EVENT_CUSTOM_ENGINE_ACTION_START : EVENT_CUSTOM_ENGINE_ACTION_END;
			e.customType = action;
			_queue.push(e);
			return;
		}
	}
#endif
	e.type = down ? EVENT_KEYDOWN : EVENT_KEYUP;
	e.kbd = k;
	e.kbdRepeat = repeat;
	_queue.push(e);

	// a letter or the backspace repeats while it is held
	if (down && !repeat && (k.ascii == 8 || (k.ascii > 32 && k.ascii < 127))) {
		_repeatCode = code;
		_repeatAt = NG_MS + 450;
	} else if (!down && code == _repeatCode) {
		_repeatCode = 0;
	}
}

// the pointer goes on while a direction is held: 40 pixels a second at first,
// 260 after half a second
void NextEvents::steer() {
	if (!_held)
		return;
	const uint32 now = NG_MS;
	uint32 ms = now - _heldMs;
	if (!ms)
		return;
	_heldMs = now;
	if (ms > 50)
		ms = 50;
	_heldFor += ms;
	const int perSecond = _heldFor >= 550 ? 260 : _heldFor < 60 ? 60 : 60 + (_heldFor - 60) * 200 / 490;
	const int step = perSecond * 256 * (int)ms / 1000;
	_fx += (_held & 8 ? step : 0) - (_held & 4 ? step : 0);
	_fy += (_held & 2 ? step : 0) - (_held & 1 ? step : 0);
	const int dx = _fx / 256, dy = _fy / 256;
	if (!dx && !dy)
		return;
	_fx -= dx * 256;
	_fy -= dy * 256;
	_cursor.x = CLIP(_cursor.x + dx, 0, W - 1);
	_cursor.y = CLIP(_cursor.y + dy, 0, H - 1);
	moved(dx, dy);
}

void NextEvents::read() {
	ng_event e;
	steer();
	while (ng_event_get(&e)) {
		if (e.type == NG_EV_KEY) {
			key(e.code & 0xFF, e.down != 0);
		} else if (e.type == NG_EV_MOUSE) {
			if (e.dx || e.dy) {
				_cursor.x = CLIP(_cursor.x + e.dx, 0, W - 1);
				_cursor.y = CLIP(_cursor.y - e.dy, 0, H - 1);
				moved(e.dx, -e.dy);
			}
			_mouseButtons = e.buttons & 3;
			buttons(_mouseButtons | _keyButtons);
		}
	}
	if (_repeatCode && (int32)(NG_MS - _repeatAt) >= 0) {
		_repeatAt = NG_MS + 60;
		key(_repeatCode, true, true);
	}
}

bool NextEvents::pollEvent(Common::Event &event) {
	nextSoundPump();
	read();
	while (!_queue.empty()) {
		event = _queue.pop();
		if (!_observer || !_observer->notifyEvent(event))
			return true;
	}
	return false;
}

Common::EventManager::~EventManager() {}

// (no keymapper: only Rebel Assault looks at the events before the engine does)
namespace Common {
EventDispatcher::EventDispatcher() {}
EventDispatcher::~EventDispatcher() {}
void EventDispatcher::registerObserver(EventObserver *obs, uint, bool, bool) { _observer = obs; }
void EventDispatcher::unregisterObserver(EventObserver *obs) {
	if (_observer == obs)
		_observer = nullptr;
}
void EventDispatcher::clearEvents() { _events->clear(); }
EventObserver::~EventObserver() {}
}

// ------------------------------------------------------------ no CD music
// (Monkey Island's CD version: its music as track1.wav ... beside the game, as
// ScummVM names them; Loom's is in a file of its own, cdda.sou, that the engine
// plays by itself)
class NextCd : public AudioCDManager {
public:
	NextCd() {
		memset(&_status, 0, sizeof(_status));
		_status.volume = Audio::Mixer::kMaxChannelVolume;
	}
	bool open() override { return true; }
	void close() override { stop(); }
	bool play(int track, int numLoops, int startFrame, int duration, bool, Audio::Mixer::SoundType type) override {
		stop();
		_status.track = track;
		_status.numLoops = numLoops;
		_status.start = startFrame;
		_status.duration = duration;
		if (!numLoops && !startFrame)
			return false;
		Common::File *f = file(track);
		if (!f)
			return false;
		Audio::SeekableAudioStream *s = Audio::makeWAVStream(f, DisposeAfterUse::YES);
		if (!s)
			return false;
		const Audio::Timestamp start(0, startFrame, 75), end = duration ? Audio::Timestamp(0, startFrame + duration, 75) : s->getLength();
		g_system->getMixer()->playStream(type, &_handle, Audio::makeLoopingAudioStream(s, start, end, numLoops < 1 ? numLoops + 1 : numLoops),
			-1, _status.volume, _status.balance);
		return true;
	}
	bool playAbsolute(int, int, int, bool, Audio::Mixer::SoundType, const char *) override { return false; }
	bool isPlaying() const override { return g_system->getMixer()->isSoundHandleActive(_handle); }
	void setVolume(byte v) override {
		_status.volume = v;
		g_system->getMixer()->setChannelVolume(_handle, v);
	}
	void setBalance(int8 b) override {
		_status.balance = b;
		g_system->getMixer()->setChannelBalance(_handle, b);
	}
	void stop() override { g_system->getMixer()->stopHandle(_handle); }
	void update() override {}
	Status getStatus() const override {
		Status s = _status;
		s.playing = isPlaying();
		return s;
	}
	bool existExtractedCDAudioFiles(uint track) override {
		Common::File *f = file(track);
		delete f;
		return f != nullptr;
	}
	bool isDataAndCDAudioReadFromSameCD() override { return false; }

private:
	Status _status;
	Audio::SoundHandle _handle;

	static Common::File *file(int track) {
		static const char *const names[] = { "track%d.wav", "track%02d.wav" };
		for (const char *name : names) {
			Common::File *f = new Common::File();
			if (f->open(Common::Path(Common::String::format(name, track))))
				return f;
			delete f;
		}
		return nullptr;
	}
};

// ------------------------------------------------------------ no folders to look through
class NextNode : public AbstractFSNode {
public:
	NextNode(const Common::String &path) : _path(path) {}
	AbstractFSNode *getChild(const Common::String &name) const override { return new NextNode(_path + "/" + name); }
	AbstractFSNode *getParent() const override { return new NextNode(""); }
	bool exists() const override { return false; }
	bool getChildren(AbstractFSList &, ListMode, bool) const override { return false; }
	Common::U32String getDisplayName() const override { return Common::U32String(_path); }
	Common::String getName() const override { return _path; }
	Common::String getPath() const override { return _path; }
	bool isDirectory() const override { return false; }
	bool isReadable() const override { return false; }
	bool isWritable() const override { return false; }
	Common::SeekableReadStream *createReadStream() override { return nullptr; }
	Common::SeekableWriteStream *createWriteStream(bool) override { return nullptr; }
	bool createDirectory() override { return false; }
private:
	Common::String _path;
};
Common::SeekableReadStream *AbstractFSNode::createReadStreamForAltStream(Common::AltStreamType) { return nullptr; }

class NextFs : public FilesystemFactory {
public:
	AbstractFSNode *makeCurrentDirectoryFileNode() const override { return new NextNode(""); }
	AbstractFSNode *makeFileNodePath(const Common::String &path) const override { return new NextNode(path); }
	AbstractFSNode *makeRootFileNode() const override { return new NextNode("/"); }
};

// ------------------------------------------------------------ the system
class NextSystem : public OSystem, public PaletteManager {
public:
	NextSystem() {
		g_system = this;                           // (the mixer makes a mutex)
		_eventManager = _events = new NextEvents();
		_timerManager = nextTimersCreate();
		_audiocdManager = new NextCd();
		_fsFactory = new NextFs();
		_mixer = nextMixerCreate();
		_surface.init(W, H, W, _game, Graphics::PixelFormat::createFormatCLUT8());
		_cursor.x = W / 2;
		_cursor.y = H / 2;
	}
	void setSaves(const Common::String &folder) {
		_savefileManager = nextSavesCreate(folder);
		_ini = folder + "scummvm.ini";
	}
	Common::SeekableReadStream *createConfigReadStream() override { return nextOpen(_ini); }
	Common::WriteStream *createConfigWriteStream() override { return nextCreate(_ini); }

#ifdef NEXT_REBEL
	bool hasFeature(Feature f) override { return f == kFeatureCursorPalette; }
	void setFeatureState(Feature f, bool on) override {
		if (f == kFeatureCursorPalette)
			_cursor.ownPal = on;
	}
	void setCursorPalette(const byte *colors, uint start, uint num) override {
		if (start + num > 16)
			return;
		memcpy(_cursor.pal + start * 3, colors, num * 3);
		_cursor.ownPal = true;
	}
#else
	bool hasFeature(Feature) override { return false; }
	void setFeatureState(Feature, bool) override {}
#endif
	bool getFeatureState(Feature) override { return false; }

	void initSize(uint width, uint height, const Graphics::PixelFormat *) override {
		if (width != W || height != H)
			error("The game wants a picture of %d x %d, the Next's is 320 x 200", width, height);
		fillScreen(0);
	}
	int16 getWidth() override { return W; }
	int16 getHeight() override { return H; }

	PaletteManager *getPaletteManager() override { return this; }
	void setPalette(const byte *colors, uint start, uint num) override {
		assert(start + num <= 256);
		if (memcmp(_palette + start * 3, colors, num * 3)) {
			memcpy(_palette + start * 3, colors, num * 3);
			_paletteDirty = true;
		}
	}
	void grabPalette(byte *colors, uint start, uint num) const override { memcpy(colors, _palette + start * 3, num * 3); }

	void copyRectToScreen(const void *buf, int pitch, int x, int y, int w, int h) override {
		assert(x >= 0 && y >= 0 && w > 0 && h > 0 && x + w <= W && y + h <= H);
		const byte *s = (const byte *)buf;
		byte *d = _game + y * W + x;
		for (; h > 0; --h, s += pitch, d += W)
			memcpy(d, s, w);
		_dirty = true;
	}
	Graphics::Surface *lockScreen() override { return &_surface; }
	void unlockScreen() override { _dirty = true; }
	void fillScreen(uint32 col) override { memset(_game, col, sizeof(_game)); _dirty = true; }
	void fillScreen(const Common::Rect &r, uint32 col) override {
		for (int y = r.top; y < r.bottom; ++y)
			memset(_game + y * W + r.left, col, r.width());
		_dirty = true;
	}
	void updateScreen() override;
	void setShakePos(int x, int y) override {
		if (x != _shakeX || y != _shakeY) {
			_shakeX = x;
			_shakeY = y;
			_dirty = true;
		}
	}

	void showOverlay(bool) override {}
	void hideOverlay() override {}
	bool isOverlayVisible() const override { return false; }
	Graphics::PixelFormat getOverlayFormat() const override { return Graphics::PixelFormat::createFormatCLUT8(); }
	void clearOverlay() override {}
	void grabOverlay(Graphics::Surface &) override {}
	void copyRectToOverlay(const void *, int, int, int, int, int) override {}
	int16 getOverlayHeight() const override { return H; }
	int16 getOverlayWidth() const override { return W; }

	bool showMouse(bool visible) override {
		const bool was = _cursor.shown;
		_cursor.shown = visible;
		if (was != visible)
			_dirty = true;
		return was;
	}
	void warpMouse(int x, int y) override { _events->warp(x, y); }
	void setMouseCursor(const void *buf, uint w, uint h, int hotspotX, int hotspotY, uint32 keycolor, const Graphics::PixelFormat *, const byte *mask, frac_t, frac_t) override {
		w = MIN<uint>(w, kCursorMax);
		h = MIN<uint>(h, kCursorMax);
		_cursor.w = w;
		_cursor.h = h;
		_cursor.hotX = hotspotX;
		_cursor.hotY = hotspotY;
		_cursor.key = keycolor;
		if (buf)
			memcpy(_cursor.pixels, buf, w * h);
		_dirty = true;
	}

	uint32 getMillis(bool) override { return NG_MS; }
	void delayMillis(uint msecs) override {
		const uint32 t0 = NG_MS;
		do {
			nextSoundPump();
		} while (NG_MS - t0 < msecs);
	}
	void getTimeAndDate(TimeDate &td, bool) const override {      // (the Next need not have a clock)
		memset(&td, 0, sizeof(td));
		td.tm_mday = 1;
		td.tm_year = 126;
	}
	Common::MutexInternal *createMutex() override { return nextMutexCreate(); }
	Audio::Mixer *getMixer() override { return _mixer; }
	void quit() override { ng_exit(0); }
	void displayMessageOnOSD(const Common::U32String &msg) override { nextLog("%s", msg.encode().c_str()); }
	void displayActivityIconOnOSD(const Graphics::Surface *) override {}
	void logMessage(LogMessageType::Type type, const char *message) override {
		if (type != LogMessageType::kDebug)
			nextLog("%s", message);
	}
	void messageBox(LogMessageType::Type, const char *message) override {
		static char t[160];
		Common::strlcpy(t, message, sizeof(t));
		ng_exit(t);
	}
	void fatalError() override { ng_exit("The game stopped"); }

private:
	Audio::Mixer *_mixer;
	Common::String _ini;
	Graphics::Surface _surface;
	int _shakeX = 0, _shakeY = 0;
	int _shownX = -1, _shownY = -1;
	uint32 _shownAt = 0;
};

void NextSystem::updateScreen() {
#ifdef NEXT_OTHER_ENGINE                        // (a test, mem=1: the memory that is free, as it shrinks)
	{
		extern int nextHeapFreeNow();
		static int least = 0x7FFFFFFF;
		static const bool on = ng_arg("mem", 0) != nullptr;
		if (on && nextHeapFreeNow() < least - 16384)
			nextLog("memory: %d KB free", (least = nextHeapFreeNow()) >> 10);
	}
#endif
	nextSoundPump();
	_events->read();
	const bool moved = _cursor.shown && (_cursor.x != _shownX || _cursor.y != _shownY);
	if (!_dirty && !_paletteDirty && !moved)
		return;
	// (the pointer alone, or a fade: no more than one a picture of the monitor)
	const uint32 blank = NG_VBLANK >> 1;
	if (!_dirty && blank == _shownAt)
		return;
	_shownAt = blank;
	byte *shown = _frame;

	if (_paletteDirty) {
		_paletteDirty = false;
		ng_palette(_palette);
		if (!_dirty && !moved)
			return;
	}
	if (_shakeX || _shakeY) {
		memset(_frame, 0, sizeof(_frame));
		for (int y = 0; y < H; ++y) {
			const int to = y + _shakeY;
			if (to < 0 || to >= H)
				continue;
			const int x = MAX(0, _shakeX), from = MAX(0, -_shakeX);
			memcpy(_frame + to * W + x, _game + y * W + from, W - x - from);
		}
	} else if (_cursor.shown) {
		memcpy(_frame, _game, sizeof(_frame));
	} else {
		shown = _game;
	}
	if (_cursor.shown)
		cursorDraw(_frame);
	_shownX = _cursor.x;
	_shownY = _cursor.y;
	_dirty = false;
	ng_show(shown, 0);
}

OSystem *nextSystemCreate() { return new NextSystem(); }
void nextSystemSaves(OSystem *s, const Common::String &folder) { ((NextSystem *)s)->setSaves(folder); }
