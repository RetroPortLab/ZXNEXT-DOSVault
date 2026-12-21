// NEXTDOSVAULT: Fade to Black's files (file.h), straight on the SD card through
// the control CPU (ngame.h): it stands in for f2bgl's file.cpp, which lists
// the data folder with opendir and keeps the saves with zlib.
//
// The card's FAT does not mind the letters' case, so a name is opened as it is:
// DATA/LEVEL1.OBJ and data/level1.obj are the same file.  The saves are kept
// as they are, not packed.
//
// The game's data folder: the menu's argument data= (a file in it), else
// /nextdosvault/fadeblack.
#include <stdio.h>
#include <stdarg.h>
#include "file.h"
#include "next_f2b.h"

struct File {
	int h;                  // ngame's handle
	uint32_t pos, size;
	bool write, failed;
	uint32_t bufAt, bufN;   // what buf holds: from bufAt, bufN bytes
	uint8_t buf[2048];      // (reads of a few bytes at a time are many)
};

bool g_isDemo = false;
bool g_hasPsx = false;
uint32_t g_level1ObjCrc;
const char *g_fileDataPath;
const char *g_fileSavePath;
static int _fileLanguage, _fileVoice;

static File *openPath(const char *path, bool write) {
	const int h = ng_open(path, write ? NG_WR : NG_RD);
	if (h < 0) {
		return 0;
	}
	File *fp = (File *)malloc(sizeof(File));
	if (!fp) {
		ng_close(h);
		return 0;
	}
	fp->h = h;
	fp->pos = 0;
	fp->size = write ? 0 : ng_size(h);
	fp->write = write;
	fp->failed = false;
	fp->bufAt = fp->bufN = 0;
	return fp;
}

static void makePath(char *path, int n, const char *fileName, int fileType, int fileLang, const char *prefix) {
	static const char *dataDirsTable[] = { "DATA", "DATA/SOUND", "TEXT", "VOICE", "DATA/DRIVERS", "INSTDATA" };
	static const char *langDirsTable[] = { "US", "FR", "GR", "SP", "IT" };
	int k = snprintf(path, n, "%s/%s", g_fileDataPath, prefix);
	if (fileType != kFileType_RUNTIME) {
		k += snprintf(path + k, n - k, "%s/", dataDirsTable[fileType]);
	}
	switch (fileLang) {
	case kFileLanguage_SP:
	case kFileLanguage_IT:
		if (fileType == kFileType_TEXT) {
			k += snprintf(path + k, n - k, "%s/", langDirsTable[fileLang]);
		}
		fileLang = _fileVoice;
		break;
	}
	if (fileType == kFileType_TEXT || fileType == kFileType_VOICE) {
		k += snprintf(path + k, n - k, "%s/", langDirsTable[fileLang]);
	}
	snprintf(path + k, n - k, "%s", fileName);
}

static File *openData(const char *fileName, int fileType) {
	char path[256];
	makePath(path, sizeof(path), fileName, fileType, _fileLanguage, "");
	File *fp = openPath(path, false);
	// on the CD-ROM, TEXT/ and VOICE/ are in DATA/; the installer put them beside it
	if (!fp && (fileType == kFileType_TEXT || fileType == kFileType_VOICE)) {
		makePath(path, sizeof(path), fileName, fileType, _fileLanguage, "DATA/");
		fp = openPath(path, false);
	}
	return fp;
}

static bool isSaveType(int fileType) {
	return fileType == kFileType_SAVE || fileType == kFileType_LOAD || fileType == kFileType_SCREENSHOT_SAVE || fileType == kFileType_SCREENSHOT_LOAD || fileType == kFileType_CONFIG;
}

bool fileExists(const char *fileName, int fileType) {
	File *fp;
	if (isSaveType(fileType)) {
		char path[256];
		snprintf(path, sizeof(path), "%s/%s", g_fileSavePath, fileName);
		fp = openPath(path, false);
	} else {
		if (g_isDemo) {
			if (fileType == kFileType_VOICE) {
				return false;
			} else if (fileType == kFileType_TEXT) {
				fileType = kFileType_DATA;
			}
		}
		fp = openData(fileName, fileType);
	}
	if (!fp) {
		return false;
	}
	fileClose(fp);
	return true;
}

bool fileInit(int language, int voice, const char *dataPath, const char *savePath) {
	_fileLanguage = language;
	_fileVoice = voice;
	g_fileDataPath = dataPath;
	g_fileSavePath = savePath;
	bool ret = fileExists("player.ini", kFileType_DATA);
	if (!ret) {
		return false;
	}
	g_isDemo = fileExists("ddtitle.cin", kFileType_DATA);
	File *fp = fileOpen("level1.obj", 0, kFileType_DATA, true);
	if (fp) {
		g_level1ObjCrc = fileCrc32(fp);
		fileClose(fp);
	}
	return ret;
}

int fileLanguage() {
	return _fileLanguage;
}

int fileVoice() {
	return _fileVoice;
}

File *fileOpen(const char *fileName, int *fileSize, int fileType, bool errorIfNotFound) {
	if (isSaveType(fileType)) {
		char path[256];
		snprintf(path, sizeof(path), "%s/%s", g_fileSavePath, fileName);
		const bool write = !(fileType == kFileType_LOAD || fileType == kFileType_SCREENSHOT_LOAD);
		File *fp = openPath(path, write);
		if (fp && fileSize) {
			*fileSize = fp->size;
		}
		return fp;
	}
	if (g_isDemo) {
		if (fileType == kFileType_VOICE) {
			return 0;
		} else if (fileType == kFileType_TEXT) {
			fileType = kFileType_DATA;
		}
	}
	File *fp = openData(fileName, fileType);
	if (!fp) {
		if (errorIfNotFound) {
			error("Unable to open '%s'", fileName);
		} else {
			warning("Unable to open '%s'", fileName);
		}
		return 0;
	}
	if (fileSize) {
		*fileSize = fp->size;
	}
	return fp;
}

// (a file being written: buf holds what was written from bufAt, bufN bytes,
// not sent yet.  Each write is a request to the control CPU and the card, and
// a save is thousands of a few bytes each: minutes on the Next)
static void writeOut(File *fp) {
	if (fp->write && fp->bufN) {
		const uint32_t n = fp->bufN;
		fp->bufN = 0;
		const int r = ng_write(fp->h, fp->bufAt, fp->buf, n);
		if (r != (int)n) {
			error("I/O error writing %d bytes (%d)", (int)n, r);
		}
		if (fp->bufAt + n > fp->size) {
			fp->size = fp->bufAt + n;
		}
	}
}

void fileClose(File *fp) {
	if (fp) {
		writeOut(fp);
		ng_close(fp->h);
		free(fp);
	}
}

int fileRead(File *fp, void *buf, int size) {
	uint8_t *to = (uint8_t *)buf;
	int done = 0;
	if (fp->pos >= fp->size) {
		return 0;
	}
	if ((uint32_t)size > fp->size - fp->pos) {
		size = fp->size - fp->pos;
	}
	while (done < size) {
		const uint32_t at = fp->pos;
		if (at >= fp->bufAt && at < fp->bufAt + fp->bufN) {
			// from what was read before
			uint32_t k = fp->bufAt + fp->bufN - at;
			if (k > (uint32_t)(size - done)) {
				k = size - done;
			}
			memcpy(to + done, fp->buf + (at - fp->bufAt), k);
			done += k;
			fp->pos += k;
		} else if (size - done >= (int)sizeof(fp->buf) && (uint32_t)(to + done) < (uint32_t)NG_PAGED) {
			// (the control CPU writes into the SRAM: the Pi's memory takes it by the buffer)
			// a big read goes straight to its place
			const int r = ng_read(fp->h, at, to + done, size - done);
			if (r <= 0) {
				fp->failed = r < 0;
				break;
			}
			done += r;
			fp->pos += r;
		} else {
			const int r = ng_read(fp->h, at, fp->buf, sizeof(fp->buf));
			if (r <= 0) {
				fp->failed = r < 0;
				break;
			}
			fp->bufAt = at;
			fp->bufN = r;
		}
	}
	if (done != size && fp->failed) {
		error("I/O error on reading %d bytes", size);
	}
	return done;
}

uint8_t fileReadByte(File *fp) {
	uint8_t b = 0;
	fileRead(fp, &b, 1);
	return b;
}

uint16_t fileReadUint16LE(File *fp) {
	uint8_t buf[2] = { 0, 0 };
	fileRead(fp, buf, 2);
	return READ_LE_UINT16(buf);
}

uint32_t fileReadUint32LE(File *fp) {
	uint8_t buf[4] = { 0, 0, 0, 0 };
	fileRead(fp, buf, 4);
	return READ_LE_UINT32(buf);
}

uint32_t fileGetPos(File *fp) {
	return fp->pos;
}

void fileSetPos(File *fp, uint32_t pos, int origin) {
	writeOut(fp);
	if (origin == kFilePosition_CUR) {
		fp->pos += pos;
	} else {
		fp->pos = pos;
	}
}

int fileEof(File *fp) {
	return fp->pos >= fp->size;
}

static const uint32_t *crcTable() {
	static uint32_t t[256];
	if (!t[1]) {
		for (uint32_t i = 0; i < 256; ++i) {
			uint32_t c = i;
			for (int k = 0; k < 8; ++k) {
				c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
			}
			t[i] = c;
		}
	}
	return t;
}

uint32_t fileCrc32(File *fp) {
	// zlib's crc32: the whole file, from its start
	const uint32_t *t = crcTable();
	const uint32_t pos = fp->pos;
	uint32_t crc = 0xFFFFFFFFu;
	uint8_t *buf = (uint8_t *)malloc(4096);
	if (!buf) {
		return 0;
	}
	for (uint32_t at = 0; at < fp->size; ) {
		const int r = ng_read(fp->h, at, buf, 4096);
		if (r <= 0) {
			break;
		}
		for (int i = 0; i < r; ++i) {
			crc = t[(crc ^ buf[i]) & 255] ^ (crc >> 8);
		}
		at += r;
	}
	free(buf);
	fp->pos = pos;
	return crc ^ 0xFFFFFFFFu;
}

void fileWrite(File *fp, const void *buf, int size) {
	if (fp->write) {
		if (fp->bufN && (fp->pos != fp->bufAt + fp->bufN || fp->bufN + size > sizeof(fp->buf))) {
			writeOut(fp);
		}
		if (size < (int)sizeof(fp->buf)) {
			if (!fp->bufN) {
				fp->bufAt = fp->pos;
			}
			memcpy(fp->buf + fp->bufN, buf, size);
			fp->bufN += size;
			fp->pos += size;
			if (fp->pos > fp->size) {
				fp->size = fp->pos;
			}
			return;
		}
	}
	const int r = ng_write(fp->h, fp->pos, buf, size);
	if (r != size) {
		error("I/O error writing %d bytes (%d)", size, r);
	}
	fp->pos += size;
	if (fp->pos > fp->size) {
		fp->size = fp->pos;
	}
	fp->bufN = 0;
}

void fileWriteByte(File *fp, uint8_t value) {
	fileWrite(fp, &value, 1);
}

void fileWriteUint16LE(File *fp, uint16_t value) {
	const uint8_t buf[2] = { (uint8_t)value, (uint8_t)(value >> 8) };
	fileWrite(fp, buf, 2);
}

void fileWriteUint32LE(File *fp, uint32_t value) {
	const uint8_t buf[4] = { (uint8_t)value, (uint8_t)(value >> 8), (uint8_t)(value >> 16), (uint8_t)(value >> 24) };
	fileWrite(fp, buf, 4);
}

void fileWriteLine(File *fp, const char *s, ...) {
	char buf[256];
	va_list va;
	va_start(va, s);
	vsnprintf(buf, sizeof(buf), s, va);
	va_end(va);
	fileWrite(fp, buf, strlen(buf));
}

int fileSize(File *fp) {
	return fp->size;
}

// (the PlayStation's data is not looked for)
bool fileInitPsx(const char *dataPath) {
	return false;
}

File *fileOpenPsx(const char *filename, int fileType, int levelNum) {
	return 0;
}
