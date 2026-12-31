// NEXTDOSVAULT: stands in for the ScummVM header of this name
// GPL-3.0 or later
#ifndef BACKENDS_KEYMAPPER_KEYMAPPER_H
#define BACKENDS_KEYMAPPER_KEYMAPPER_H
#include "backends/keymapper/keymap.h"
#include "common/events.h"
namespace Common {
// the sets of keys the engine's program has made (nextKeymap)
class Keymapper {
public:
	Keymap *getKeymap(const String &id) {
		for (uint i = 0; i < _maps.size(); ++i)
			if (_maps[i]->getId() == id)
				return _maps[i];
		_maps.push_back(new Keymap(Keymap::kKeymapTypeGame, id));
		return _maps.back();
	}
	void setEnabledKeymapType(Keymap::KeymapType) {}
	void disableAllGameKeymaps() { for (uint i = 0; i < _maps.size(); ++i) _maps[i]->setEnabled(false); }
	const KeymapArray &getKeymaps() const { return _maps; }
private:
	KeymapArray _maps;
};
}
#endif
