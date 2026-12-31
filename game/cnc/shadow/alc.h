// NEXTDOSVAULT: see al.h
#ifndef NEXT_ALC_H
#define NEXT_ALC_H
#include "al.h"
typedef int ALCdevice, ALCcontext, ALCenum;
extern int next_alc;
static inline ALCdevice *alcOpenDevice(const char *) { return &next_alc; }
static inline ALCcontext *alcCreateContext(ALCdevice *, const int *) { return &next_alc; }
static inline bool alcMakeContextCurrent(ALCcontext *) { return true; }
static inline void alcCloseDevice(ALCdevice *) {}
static inline void alcDestroyContext(ALCcontext *) {}
static inline ALCdevice *alcGetContextsDevice(ALCcontext *) { return &next_alc; }
void alcSuspendContext(ALCcontext *);
void alcProcessContext(ALCcontext *);
#endif
