// NEXTDOSVAULT: stands in for the ScummVM header of this name
// GPL-3.0 or later
// A small message box on the game's own screen (next_dialogs.cpp).
#ifndef GUI_DIALOG_H
#define GUI_DIALOG_H
#include "common/scummsys.h"
#include "common/str.h"
#include "common/ustr.h"
#include "common/keyboard.h"

namespace GUI {

enum { kMessageOK = 1, kMessageCancel = 0, kMessageAlt = 2 };

class Dialog {
public:
	Dialog() {}
	virtual ~Dialog() {}
	virtual int runModal();
	virtual void open() { _open = true; _result = -1; }
	virtual void close() { _open = false; }

protected:
	virtual void handleTickle() {}
	virtual void handleMouseDown(int x, int y, int button, int clickCount) { setResult(0); close(); }
	virtual void handleKeyDown(Common::KeyState state) {}
	virtual Common::String text() const { return Common::String(); }

	void setResult(int result) { _result = result; }
	int getResult() const { return _result; }

private:
	bool _open = false;
	int _result = 0;
};

} // End of namespace GUI
#endif
