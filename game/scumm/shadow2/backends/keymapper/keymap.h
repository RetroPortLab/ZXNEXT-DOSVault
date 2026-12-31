// NEXTDOSVAULT: stands in for the ScummVM header of this name
// GPL-3.0 or later
// (no keymapper: a set of keys can only be switched off and on, and the
// engine's program says what its keys do: g_nextKeyAction)
#ifndef BACKENDS_KEYMAPPER_KEYMAP_H
#define BACKENDS_KEYMAPPER_KEYMAP_H
#include "common/scummsys.h"
#include "common/str.h"
#include "common/array.h"
namespace Common {
class Keymap {
public:
	enum KeymapType { kKeymapTypeGlobal, kKeymapTypeGui, kKeymapTypeGame };
	Keymap(KeymapType, const String &id, const String & = String()) : _id(id), _enabled(true) {}
	void setEnabled(bool on) { _enabled = on; }
	bool isEnabled() const { return _enabled; }
	const String &getId() const { return _id; }
private:
	String _id;
	bool _enabled;
};
typedef Array<Keymap *> KeymapArray;
}
#endif
