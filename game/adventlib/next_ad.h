// NEXTDOSVAULT: which version of a game is in a folder, from an engine's list
// of the versions it knows (ScummVM's "advanced detector" tables), without
// ScummVM's launcher
// GPL-3.0 or later
#ifndef NEXT_AD_H
#define NEXT_AD_H
#include "common/str.h"
#include "engines/advancedDetector.h"
// The entry of a table (entries of `stride` bytes, an ADGameDescription at
// `offset` in each, ended by one without a game id) whose files are all in the
// folder with the right sizes and sums; the one with the most files if there
// are several; nullptr if none.  The PC versions come before the others.
// The sums are of a file's first md5Bytes bytes (each engine has its own count).
const void *nextAdMatch(const void *table, uint stride, uint offset, const Common::String &folder, uint md5Bytes);
template<class T> const T *nextAdFind(const T *table, const Common::String &folder, uint md5Bytes = 5000) {
	return (const T *)nextAdMatch(table, sizeof(T), (const byte *)&table->desc - (const byte *)table, folder, md5Bytes);
}
#endif
