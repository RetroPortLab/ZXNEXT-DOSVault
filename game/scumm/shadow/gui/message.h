// NEXTDOSVAULT: stands in for the ScummVM header of this name
// GPL-3.0 or later
#ifndef GUI_MESSAGE_H
#define GUI_MESSAGE_H
#include "gui/dialog.h"

namespace GUI {

// A message, with a yes key (Enter, y, a click) and, if it has a second
// button, a no key (Escape, n, the right button)
class MessageDialog : public Dialog {
public:
	MessageDialog(const Common::U32String &message, const Common::U32String &yes = Common::U32String("OK"), const Common::U32String &no = Common::U32String());
	MessageDialog(const Common::String &message, const Common::String &yes = "OK", const Common::String &no = Common::String());

protected:
	void handleKeyDown(Common::KeyState state) override;
	void handleMouseDown(int x, int y, int button, int clickCount) override;
	Common::String text() const override { return _message; }

	Common::String _message;
	bool _choice;
};

class TimedMessageDialog : public MessageDialog {
public:
	TimedMessageDialog(const Common::U32String &message, uint32 duration);
	void open() override;

protected:
	void handleTickle() override;
	uint32 _duration, _end;
};

} // End of namespace GUI
#endif
