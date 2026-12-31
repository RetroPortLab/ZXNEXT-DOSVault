// NEXTDOSVAULT: between the parts of the Next's side of the SCUMM engine
// GPL-3.0 or later
#ifndef NEXT_SCUMM_H
#define NEXT_SCUMM_H
#include "common/scummsys.h"
#include "common/system.h"
#include "common/stream.h"
#include "common/str.h"

extern "C" {
#include "ngame.h"
#include "../port/port.h"
}

namespace Audio { class Mixer; }
namespace Common { class Archive; class SaveFileManager; class MutexInternal; class TimerManager; }

// next_system.cpp
OSystem *nextSystemCreate();
void nextSystemSaves(OSystem *s, const Common::String &folder);   // where the saved games and the settings go
void nextSystemPalette(byte *rgb768);          // the game's, as it is now
byte *nextScreen();                            // the game's picture, 320 x 200
void nextScreenDirty();
extern bool g_nextQuit;
// (0.96) an engine that takes its keys as ScummVM's keymapper's actions: the
// action a key stands for, or 0 (then the key goes to the engine as a key)
namespace Common { struct KeyState; }
extern uint32 (*g_nextKeyAction)(const Common::KeyState &key);

// next_files.cpp
Common::Archive *nextArchiveCreate(const Common::String &folder);
Common::SeekableReadStream *nextOpen(const Common::String &path);
Common::SeekableWriteStream *nextCreate(const Common::String &path);
Common::SaveFileManager *nextSavesCreate(const Common::String &folder);
#ifdef NEXT_OTHER_ENGINE
#include "common/str-array.h"
Common::StringArray nextDir(const Common::String &folder, bool folders);   // its files' or its folders' names (1.00)
#endif

// next_sound.cpp
Audio::Mixer *nextMixerCreate();
void nextSoundStart();                         // the interrupts
void nextSoundPump();                          // mixes what the sample queue will want next
extern volatile bool g_nextInIrq;
struct NextLock {                              // no interrupts while one lives
	uint32 _s;
	NextLock() : _s(irq_off()) {}
	~NextLock() { irq_back(_s); }
};
Common::MutexInternal *nextMutexCreate();
Common::TimerManager *nextTimersCreate();
void nextTimersPump();

// next_music.cpp
bool nextGmStart();                            // General MIDI: there is a SoundFont, and the memory for it
void nextGmPump();                             // reads the instruments the song has asked for

// next_detect.cpp
namespace Scumm { struct DetectorResult; }
bool nextDetect(const Common::String &folder, const Common::String &file, Scumm::DetectorResult &res);

// next_dialogs.cpp
void nextText(byte *to, int x, int y, const char *s, int n, byte color);       // 8 x 8 letters

void nextLog(const char *format, ...) __attribute__((format(printf, 1, 2)));

#endif
