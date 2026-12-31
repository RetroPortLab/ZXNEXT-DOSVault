// NEXTDOSVAULT: which version of a game is in a folder (next_ad.h)
// GPL-3.0 or later
#include "next_scumm.h"
#include "next_ad.h"
#include "common/md5.h"
#include "common/substream.h"

namespace {
struct Seen {                                  // a file looked at already
	Common::String name, md5;
	uint32 size;
	bool there;
};
}

const void *nextAdMatch(const void *table, uint stride, uint offset, const Common::String &folder, uint md5Bytes) {
	Common::Array<Seen> seen;
	const void *best = nullptr;
	int bestScore = 0;
	for (const byte *e = (const byte *)table; ; e += stride) {
		const ADGameDescription *d = (const ADGameDescription *)(e + offset);
		if (!d->gameId)
			break;
		int files = 0;
		bool all = true;
		for (const ADGameFileDescription *f = d->filesDescriptions; all && f->fileName; ++f) {
			uint i = 0;
			while (i < seen.size() && !seen[i].name.equalsIgnoreCase(f->fileName))
				++i;
			if (i == seen.size()) {
				Seen s;
				s.name = f->fileName;
				s.size = 0;
				Common::SeekableReadStream *in = nextOpen(folder + f->fileName);
				s.there = in != nullptr;
				if (in) {
					s.size = in->size();
					s.md5 = Common::computeStreamMD5AsString(*in, md5Bytes);
					delete in;
				}
				seen.push_back(s);
			}
			const Seen &s = seen[i];
			if (!s.there || (f->fileSize != AD_NO_SIZE && f->fileSize != s.size))
				all = false;
			// (sums of another kind, "t:..." and the like, are for other machines' files)
			else if (f->md5 && (strchr(f->md5, ':') || !s.md5.equalsIgnoreCase(f->md5)))
				all = false;
			++files;
		}
		if (!all || !files)
			continue;
		const int score = files * 4 + (d->platform == Common::kPlatformDOS ? 2 : d->platform == Common::kPlatformWindows ? 1 : 0);
		if (score > bestScore) {
			bestScore = score;
			best = e;
		}
	}
	return best;
}
