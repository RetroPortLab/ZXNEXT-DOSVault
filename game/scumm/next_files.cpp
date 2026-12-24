// NEXTDOSVAULT: files.  The game's are on the SD card, read by request to the
// control CPU (game/lib/ngame.c): nothing reads one in an interrupt.
// GPL-3.0 or later
#include "next_scumm.h"
#include "common/archive.h"
#include "common/fs.h"
#include "common/savefile.h"
#include "common/textconsole.h"

// ------------------------------------------------------------ reading
// The engine reads many files a few bytes at a time: a buffer a file
class NextRead : public Common::SeekableReadStream {
public:
	NextRead(int h) : _h(h), _size(ng_size(h)), _pos(0), _at(0), _have(0), _eos(false), _err(false) {}
	~NextRead() override { ng_close(_h); }

	bool err() const override { return _err; }
	void clearErr() override { _err = _eos = false; }
	bool eos() const override { return _eos; }
	int64 pos() const override { return _pos; }
	int64 size() const override { return _size; }
	bool seek(int64 offset, int whence) override {
		if (whence == SEEK_CUR)
			offset += _pos;
		else if (whence == SEEK_END)
			offset += _size;
		if (offset < 0 || offset > _size)
			return false;
		_pos = offset;
		_eos = false;
		return true;
	}
	uint32 read(void *to, uint32 n) override;

private:
	enum { kBuffer = 2048, kPiece = 16384 };
	int _h;
	uint32 _size, _pos;
	uint32 _at, _have;                 // the buffer's place in the file
	bool _eos, _err;
	byte _buffer[kBuffer] __attribute__((aligned(4)));

	bool card(uint32 at, void *to, uint32 n);
};

bool NextRead::card(uint32 at, void *to, uint32 n) {
	if (g_nextInIrq) {
		_err = true;
		return false;
	}
	byte *d = (byte *)to;
	while (n) {                            // (in pieces: the sound goes on between them)
		const uint32 k = MIN<uint32>(n, kPiece);
		if (ng_read(_h, at, d, k) != (int)k) {
			_err = true;
			return false;
		}
		at += k;
		d += k;
		n -= k;
		if (n)
			nextSoundPump();
	}
	return true;
}

uint32 NextRead::read(void *to, uint32 n) {
	byte *d = (byte *)to;
	if (n > _size - _pos) {
		n = _size - _pos;
		_eos = true;
	}
	uint32 left = n;
	while (left) {
		if (_pos >= _at && _pos < _at + _have) {
			const uint32 k = MIN(left, _at + _have - _pos);
			memcpy(d, _buffer + (_pos - _at), k);
			d += k;
			_pos += k;
			left -= k;
		} else if (left >= kBuffer) {
			if (!card(_pos, d, left))
				return n - left;
			_pos += left;
			left = 0;
		} else {
			const uint32 at = _pos & ~511;     // (a sector of the card's)
			const uint32 k = MIN<uint32>(kBuffer, _size - at);
			_have = 0;
			if (!card(at, _buffer, k))
				return n - left;
			_at = at;
			_have = k;
		}
	}
	return n;
}

Common::SeekableReadStream *nextOpen(const Common::String &path) {
	if (g_nextInIrq)
		return nullptr;
	const int h = ng_open(path.c_str(), NG_RD);
	return h < 0 ? nullptr : new NextRead(h);
}

// ------------------------------------------------------------ writing
class NextWrite : public Common::SeekableWriteStream {
public:
	NextWrite(int h) : _h(h), _size(0), _pos(0), _at(0), _have(0), _err(false) {}
	~NextWrite() override { finalize(); }

	bool err() const override { return _err; }
	void clearErr() override { _err = false; }
	bool flush() override {
		if (_have && _h >= 0 && ng_write(_h, _at, _buffer, _have) != (int)_have)
			_err = true;
		_at += _have;
		_have = 0;
		return !_err;
	}
	void finalize() override {
		flush();
		if (_h >= 0)
			ng_close(_h);
		_h = -1;
	}
	int64 pos() const override { return _pos; }
	int64 size() const override { return _size; }
	bool seek(int64 offset, int whence) override {
		if (whence == SEEK_CUR)
			offset += _pos;
		else if (whence == SEEK_END)
			offset += _size;
		if (offset < 0 || offset > _size)
			return false;
		flush();
		_pos = _at = offset;
		return true;
	}
	uint32 write(const void *from, uint32 n) override {
		const byte *s = (const byte *)from;
		for (uint32 left = n; left;) {
			if (_have == sizeof(_buffer))
				flush();
			const uint32 k = MIN<uint32>(left, sizeof(_buffer) - _have);
			memcpy(_buffer + _have, s, k);
			_have += k;
			s += k;
			left -= k;
			_pos += k;
		}
		_size = MAX(_size, _pos);
		return _err ? 0 : n;
	}

private:
	int _h;
	uint32 _size, _pos, _at, _have;
	bool _err;
	byte _buffer[4096] __attribute__((aligned(4)));
};

Common::SeekableWriteStream *nextCreate(const Common::String &path) {
	const int h = ng_open(path.c_str(), NG_WR);
	return h < 0 ? nullptr : new NextWrite(h);
}

// ------------------------------------------------------------ the game's folder
class NextArchive : public Common::Archive {
public:
	NextArchive(const Common::String &folder) : _folder(folder) {}

	bool hasFile(const Common::Path &path) const override {
		Common::SeekableReadStream *s = createReadStreamForMember(path);
		delete s;
		return s != nullptr;
	}
	int listMembers(Common::ArchiveMemberList &) const override { return 0; }
	int listMatchingMembers(Common::ArchiveMemberList &, const Common::Path &, bool) const override { return 0; }
	const Common::ArchiveMemberPtr getMember(const Common::Path &path) const override {
		if (!hasFile(path))
			return Common::ArchiveMemberPtr();
		return Common::ArchiveMemberPtr(new Common::GenericArchiveMember(path, *this));
	}
	Common::SeekableReadStream *createReadStreamForMember(const Common::Path &path) const override {
		const Common::String name = path.toString('/');
		Common::SeekableReadStream *s = nextOpen(_folder + name);
#ifdef ENABLE_SCUMM_7_8                         // (the films are in folders of their own)
		if (!s && !strchr(name.c_str(), '/')) {
			s = nextOpen(_folder + "data/" + name);
			if (!s)
				s = nextOpen(_folder + "video/" + name);
		}
#endif
		return s;
	}

private:
	Common::String _folder;
};

Common::Archive *nextArchiveCreate(const Common::String &folder) { return new NextArchive(folder); }

// ------------------------------------------------------------ saved games
namespace Common {
OutSaveFile::OutSaveFile(WriteStream *w) : _wrapped(w) {}
OutSaveFile::~OutSaveFile() { delete _wrapped; }
bool OutSaveFile::err() const { return _wrapped->err(); }
void OutSaveFile::clearErr() { _wrapped->clearErr(); }
void OutSaveFile::finalize() { _wrapped->finalize(); }
bool OutSaveFile::flush() { return _wrapped->flush(); }
uint32 OutSaveFile::write(const void *dataPtr, uint32 dataSize) { return _wrapped->write(dataPtr, dataSize); }
int64 OutSaveFile::pos() const { return _wrapped->pos(); }
bool OutSaveFile::seek(int64 offset, int whence) { return ((SeekableWriteStream *)_wrapped)->seek(offset, whence); }
int64 OutSaveFile::size() const { return ((SeekableWriteStream *)_wrapped)->size(); }
String SaveFileManager::popErrorDesc() { String err = _errorDesc; clearError(); return err; }
bool SaveFileManager::renameSavefile(const String &, const String &, bool) { return false; }
bool SaveFileManager::copySavefile(const String &, const String &, bool) { return false; }
}

class NextSaves : public Common::SaveFileManager {
public:
	NextSaves(const Common::String &folder) : _folder(folder), _looked(false) {}

	Common::OutSaveFile *openForSaving(const Common::String &name, bool) override {
		Common::SeekableWriteStream *w = nextCreate(_folder + name);
		if (!w) {
			setError(Common::kCreatingFileFailed, name);
			return nullptr;
		}
		const int n = slot(name);
		if (n >= 0)
			_there[n] = true;
		return new Common::OutSaveFile(w);
	}
	Common::InSaveFile *openForLoading(const Common::String &name) override { return nextOpen(_folder + name); }
	Common::InSaveFile *openRawFile(const Common::String &name) override { return nextOpen(_folder + name); }
	bool removeSavefile(const Common::String &name) override {
		const int n = slot(name);
		if (n >= 0)
			_there[n] = false;
		return ng_delete((_folder + name).c_str()) >= 0;
	}
	// (there is no way to list a folder: the engine only asks for a game's
	// slots, "name.s*", so each is looked for, once)
	Common::StringArray listSavefiles(const Common::String &pattern) override;
	void updateSavefilesList(Common::StringArray &) override {}
	bool exists(const Common::String &name) override {
		const int h = ng_open((_folder + name).c_str(), NG_RD);
		if (h < 0)
			return false;
		ng_close(h);
		return true;
	}

private:
	Common::String _folder;
	bool _looked, _there[100] = {};

	static int slot(const Common::String &name) {
		const int l = name.size();
		if (l < 4 || name[l - 4] != '.' || name[l - 3] != 's' || !Common::isDigit(name[l - 2]) || !Common::isDigit(name[l - 1]))
			return -1;
		return (name[l - 2] - '0') * 10 + name[l - 1] - '0';
	}
};

Common::StringArray NextSaves::listSavefiles(const Common::String &pattern) {
	Common::StringArray found;
	Common::String base = pattern.c_str();        // (ends in a 0 that the string counts)
	while (!base.empty() && (base.lastChar() == '*' || base.lastChar() == '?'))
		base.deleteLastChar();
	if (!base.hasSuffix(".s")) {                    // (another file, such as Atlantis's IQ points)
		if (base == pattern.c_str() && exists(base))
			found.push_back(base);
		return found;
	}
	for (int i = 0; i < 100; ++i) {
		const Common::String name = Common::String::format("%s%02d", base.c_str(), i);
		if (!_looked) {
			_there[i] = exists(name);
			nextSoundPump();
		}
		if (_there[i])
			found.push_back(name);
	}
	_looked = true;
	return found;
}

Common::SaveFileManager *nextSavesCreate(const Common::String &folder) { return new NextSaves(folder); }
