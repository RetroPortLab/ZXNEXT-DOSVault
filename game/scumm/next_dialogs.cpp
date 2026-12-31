// NEXTDOSVAULT: message boxes, on the game's own screen: in place of ScummVM's
// windows.  Any key or a click closes one; a question takes y and n (or the
// left and the right button).
// GPL-3.0 or later
#include "next_scumm.h"
#include "gui/message.h"
#include "gui/error.h"
#ifndef NEXT_OTHER_ENGINE                 // (0.96: the other engines' programs have only the message boxes)
#include "scumm/dialogs.h"
#include "scumm/scumm.h"
#endif
#include "common/events.h"
#include "common/textconsole.h"
#include "common/language.h"
#include "graphics/paletteman.h"
#include "../../fw/font.h"

enum { W = 320, H = 200, kLine = 10, kColumns = 38, kRows = 16 };

void nextText(byte *to, int x, int y, const char *s, int n, byte color) {
	for (; n > 0 && *s; --n, ++s, x += 8) {
		const byte c = *s;
		if (c < 32 || c > 127)
			continue;
		for (int cx = 0; cx < 8; ++cx)
			for (int cy = 0; cy < 8; ++cy)
				if ((charfont[c - 32][cx] >> cy & 1) && x + cx < W && y + cy < H)
					to[(y + cy) * W + x + cx] = color;
	}
}

// the palette's numbers nearest to white and to black
static void inkAndPaper(byte &ink, byte &paper) {
	byte pal[768];
	nextSystemPalette(pal);
	int best = -1, worst = 1 << 30;
	for (int i = 0; i < 256; ++i) {
		const int v = pal[i * 3] * 2 + pal[i * 3 + 1] * 3 + pal[i * 3 + 2];
		if (v > best) { best = v; ink = i; }
		if (v < worst) { worst = v; paper = i; }
	}
	if (best < 300) {                          // (a dark picture: one entry becomes white)
		static const byte white[3] = { 255, 255, 255 };
		ink = 255;
		if (paper == 255)
			paper = 0;
		g_system->getPaletteManager()->setPalette(white, 255, 1);
	}
}

static void drawBox(const Common::String &text, const byte *under) {
	struct { const char *s; int n; } line[kRows];
	int lines = 0, widest = 0;
	for (const char *s = text.c_str(); *s && lines < kRows;) {
		int n = 0, space = -1;
		while (s[n] && s[n] != '\n' && n < kColumns) {
			if (s[n] == ' ')
				space = n;
			++n;
		}
		if (n == kColumns && s[n] && s[n] != '\n' && s[n] != ' ' && space > 0)
			n = space;
		line[lines].s = s;
		line[lines++].n = n;
		widest = MAX(widest, n);
		s += n;
		if (*s == '\n' || *s == ' ')
			++s;
	}
	byte ink, paper;
	inkAndPaper(ink, paper);
	byte *to = nextScreen();
	memcpy(to, under, W * H);
	const int w = widest * 8 + 12, h = lines * kLine + 10, x0 = (W - w) / 2, y0 = (H - h) / 2;
	for (int y = 0; y < h; ++y)
		for (int x = 0; x < w; ++x)
			to[(y0 + y) * W + x0 + x] = x == 1 || y == 1 || x == w - 2 || y == h - 2 ? ink : paper;
	for (int i = 0; i < lines; ++i)
		nextText(to, x0 + (w - line[i].n * 8) / 2, y0 + 6 + i * kLine, line[i].s, line[i].n, ink);
	nextScreenDirty();
}

namespace GUI {

int Dialog::runModal() {
	byte *under = (byte *)malloc(W * H);
	if (!under)
		return -1;
	memcpy(under, nextScreen(), W * H);
	byte palette[768];
	nextSystemPalette(palette);
	Common::String shown;

	open();
	bool first = true;
	while (_open && !g_nextQuit) {
		const Common::String now = text();
		if (first || now != shown) {
			first = false;
			shown = now;
			drawBox(shown, under);
		}
		Common::Event e;
		while (_open && g_system->getEventManager()->pollEvent(e)) {
			if (e.type == Common::EVENT_KEYDOWN)
				handleKeyDown(e.kbd);
			else if (e.type == Common::EVENT_LBUTTONDOWN || e.type == Common::EVENT_RBUTTONDOWN)
				handleMouseDown(e.mouse.x, e.mouse.y, e.type == Common::EVENT_LBUTTONDOWN ? 1 : 2, 1);
		}
		if (_open)
			handleTickle();
		g_system->updateScreen();
		g_system->delayMillis(10);
	}

	memcpy(nextScreen(), under, W * H);
	free(under);
	g_system->getPaletteManager()->setPalette(palette, 0, 256);
	nextScreenDirty();
	g_system->updateScreen();
	return _result;
}

MessageDialog::MessageDialog(const Common::String &message, const Common::String &yes, const Common::String &no) : _message(message), _choice(!no.empty()) {
	if (_choice)
		_message += Common::String::format("\n\nY: %s   N: %s", yes.c_str(), no.c_str());
}
MessageDialog::MessageDialog(const Common::U32String &message, const Common::U32String &yes, const Common::U32String &no)
	: MessageDialog(message.encode(), yes.encode(), no.encode()) {}
void MessageDialog::handleKeyDown(Common::KeyState state) {
	const bool no = state.keycode == Common::KEYCODE_n || state.keycode == Common::KEYCODE_ESCAPE;
	if (_choice && !no && state.keycode != Common::KEYCODE_y && state.keycode != Common::KEYCODE_RETURN)
		return;
	setResult(_choice && no ? (int)kMessageCancel : (int)kMessageOK);
	close();
}
void MessageDialog::handleMouseDown(int, int, int button, int) {
	setResult(_choice && button == 2 ? (int)kMessageCancel : (int)kMessageOK);
	close();
}

TimedMessageDialog::TimedMessageDialog(const Common::U32String &message, uint32 duration) : MessageDialog(message), _duration(duration), _end(0) {}
void TimedMessageDialog::open() {
	MessageDialog::open();
	_end = NG_MS + _duration;
}
void TimedMessageDialog::handleTickle() {
	if ((int32)(NG_MS - _end) >= 0)
		close();
}

void displayErrorDialog(const Common::U32String &text) {
	MessageDialog dialog(text);
	dialog.runModal();
}

} // End of namespace GUI

#ifndef NEXT_OTHER_ENGINE
namespace Scumm {

enum { kDisplayMs = 1500 };

// the SCUMM texts have marks of their own, and lines that end with 1
static Common::String plain(const Common::U32String &t) {
	Common::String s = t.encode(Common::kASCII);
	for (uint i = 0; i < s.size(); ++i)
		if (s[i] == 1)
			s.setChar('\n', i);
	return s;
}

InfoDialog::InfoDialog(ScummEngine *scumm, const U32String &message) : _vm(scumm), _message(plain(message)) {}
InfoDialog::InfoDialog(ScummEngine *scumm, int res) : _vm(scumm) {
	_message = plain(queryResString(res));
	_message.trim();
}
void InfoDialog::setInfoText(const U32String &message) { _message = plain(message); }

void PauseDialog::handleKeyDown(Common::KeyState state) {
	if (state.ascii == ' ')
		close();
}

ConfirmDialog::ConfirmDialog(ScummEngine *scumm, int res) : InfoDialog(scumm, res), _yesKey('y'), _noKey('n') {
	// (the text ends with the key for yes in its language)
	if (!_message.empty() && _message.lastChar() != ')') {
		_yesKey = tolower((byte)_message.lastChar());
		_message.deleteLastChar();
	}
}
void ConfirmDialog::handleKeyDown(Common::KeyState state) {
	const int k = tolower(state.ascii);
	if (k == 'n' || k == _noKey || state.keycode == Common::KEYCODE_ESCAPE) {
		setResult(0);
		close();
	} else if (k == 'y' || k == _yesKey || state.keycode == Common::KEYCODE_RETURN) {
		setResult(1);
		close();
	}
}
void ConfirmDialog::handleMouseDown(int, int, int button, int) {
	setResult(button == 1);
	close();
}

ValueDisplayDialog::ValueDisplayDialog(const Common::U32String &label, int minVal, int maxVal, int val, uint16 incKey, uint16 decKey)
	: _label(label.encode()), _min(minVal), _max(maxVal), _value(val), _incKey(incKey), _decKey(decKey), _end(0) {}
void ValueDisplayDialog::open() {
	Dialog::open();
	setResult(_value);
	_end = NG_MS + kDisplayMs;
}
void ValueDisplayDialog::handleTickle() {
	if ((int32)(NG_MS - _end) >= 0)
		close();
}
void ValueDisplayDialog::handleKeyDown(Common::KeyState state) {
	if (state.ascii == _incKey || state.ascii == _decKey) {
		if (state.ascii == _incKey && _value < _max)
			++_value;
		else if (state.ascii == _decKey && _value > _min)
			--_value;
		setResult(_value);
		_end = NG_MS + kDisplayMs;
	} else {
		close();
	}
}
Common::String ValueDisplayDialog::text() const { return _label + Common::String::format("%d", _value); }

SubtitleSettingsDialog::SubtitleSettingsDialog(ScummEngine *scumm, int value) : InfoDialog(scumm, U32String()), _value(value), _end(0) {}
void SubtitleSettingsDialog::open() {
	InfoDialog::open();
	cycleValue();
}
void SubtitleSettingsDialog::cycleValue() {
	static const char *const what[] = { "Speech Only", "Speech and Subtitles", "Subtitles Only" };
	if (++_value > 2)
		_value = 0;
	_message = what[_value];
	setResult(_value);
	_end = NG_MS + kDisplayMs;
}
void SubtitleSettingsDialog::handleTickle() {
	if ((int32)(NG_MS - _end) >= 0)
		close();
}
void SubtitleSettingsDialog::handleKeyDown(Common::KeyState state) {
	if (state.keycode == Common::KEYCODE_t && state.hasFlags(Common::KBD_CTRL))
		cycleValue();
	else
		close();
}

void Indy3IQPointsDialog::handleKeyDown(Common::KeyState state) {
	if (state.ascii == 'i')
		close();
}

} // End of namespace Scumm
#endif
