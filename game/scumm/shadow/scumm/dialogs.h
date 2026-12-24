// NEXTDOSVAULT: stands in for ScummVM's engines/scumm/dialogs.h: the same
// boxes, on the small Dialog of gui/dialog.h (next_dialogs.cpp)
// GPL-3.0 or later (from ScummVM)
#ifndef SCUMM_DIALOGS_H
#define SCUMM_DIALOGS_H
#include "common/str.h"
#include "common/ustr.h"
#include "common/keyboard.h"
#include "common/language.h"
#include "gui/dialog.h"
#include "common/config-manager.h"

namespace Scumm {

struct ResString {
	int num;
	char string[80];
};

class ScummEngine;

// A message from the game or its program; any key (its ASCII code is the
// result) or a click (0) closes it
class InfoDialog : public GUI::Dialog {
protected:
	typedef Common::String String;
	typedef Common::U32String U32String;

	ScummEngine *_vm;
	String _message;

public:
	InfoDialog(ScummEngine *scumm, const U32String &message);
	InfoDialog(ScummEngine *scumm, int res);          // (from the game's resources)

	void setInfoText(const U32String &message);
	const char *getPlainEngineString(int stringno, bool forceHardcodedString = false);

protected:
	void handleKeyDown(Common::KeyState state) override {
		setResult(state.ascii);
		close();
	}
	String text() const override { return _message; }

	const U32String queryResString(int stringno);
	const ResString &getStaticResString(Common::Language lang, int stringno);
};

class PauseDialog : public InfoDialog {
public:
	PauseDialog(ScummEngine *scumm, int res) : InfoDialog(scumm, res) {}
	void handleKeyDown(Common::KeyState state) override;
};

class ConfirmDialog : public InfoDialog {
public:
	ConfirmDialog(ScummEngine *scumm, int res);
	void handleKeyDown(Common::KeyState state) override;
	void handleMouseDown(int x, int y, int button, int clickCount) override;

protected:
	char _yesKey, _noKey;
};

// The music volume or the text speed, for a moment
class ValueDisplayDialog : public GUI::Dialog {
public:
	ValueDisplayDialog(const Common::U32String &label, int minVal, int maxVal, int val, uint16 incKey, uint16 decKey);
	void open() override;

protected:
	void handleTickle() override;
	void handleKeyDown(Common::KeyState state) override;
	void handleMouseDown(int x, int y, int button, int clickCount) override { close(); }
	Common::String text() const override;

	Common::String _label;
	int _min, _max, _value;
	uint16 _incKey, _decKey;
	uint32 _end;
};

class SubtitleSettingsDialog : public InfoDialog {
public:
	SubtitleSettingsDialog(ScummEngine *scumm, int value);
	void open() override;

protected:
	void handleTickle() override;
	void handleKeyDown(Common::KeyState state) override;
	void handleMouseDown(int x, int y, int button, int clickCount) override { close(); }
	void cycleValue();

	int _value;
	uint32 _end;
};

class Indy3IQPointsDialog : public InfoDialog {
public:
	Indy3IQPointsDialog(ScummEngine *scumm, char *text) : InfoDialog(scumm, U32String(text)) {}
	void handleKeyDown(Common::KeyState state) override;
};

// (Loom's FM-Towns version asks)
class LoomTownsDifficultyDialog : public GUI::Dialog {
public:
	int runModal() override { return 0; }
	int getSelectedDifficulty() const { return 1; }
};

} // End of namespace Scumm
#endif
