// NEXTDOSVAULT: no Macintosh versions of the games here: a resource fork
// manager that never finds one (in place of ScummVM's common/macresman.cpp)
// GPL-3.0 or later
#include "common/scummsys.h"
#include "common/macresman.h"
namespace Common {
MacResManager::MacResManager() : _stream(nullptr), _mode(kResForkNone), _resForkOffset(-1), _resForkSize(0),
	_dataOffset(0), _dataLength(0), _mapOffset(0), _mapLength(0), _resLists(nullptr), _resTypes(nullptr) {}
MacResManager::~MacResManager() {}
bool MacResManager::open(const Path &) { return false; }
bool MacResManager::exists(const Path &) { return false; }
void MacResManager::listFiles(Array<Path> &, const Path &) {}
bool MacResManager::hasResFork() const { return false; }
SeekableReadStream *MacResManager::getResource(uint32, uint16) { return nullptr; }
SeekableReadStream *MacResManager::getResource(const String &) { return nullptr; }
String MacResManager::getResName(uint32, uint16) const { return String(); }
MacResIDArray MacResManager::getResIDArray(uint32) { return MacResIDArray(); }
MacResTagArray MacResManager::getResTagArray() { return MacResTagArray(); }
}
