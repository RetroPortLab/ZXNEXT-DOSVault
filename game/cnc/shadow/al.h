// NEXTDOSVAULT: the few things of OpenAL that the engine's sound code
// (common/soundio_openal.cpp, common/vqaaudio_openal.cpp) uses, done by
// next_sound.cpp's mixer.
// GPL-3.0 or later
#ifndef NEXT_AL_H
#define NEXT_AL_H
typedef unsigned ALuint;
typedef int ALint, ALenum, ALsizei;
typedef float ALfloat;
enum { AL_NO_ERROR = 0, AL_INVALID_NAME = 0xA001, AL_INVALID_ENUM, AL_INVALID_VALUE, AL_INVALID_OPERATION, AL_OUT_OF_MEMORY,
	AL_FORMAT_MONO8 = 0x1100, AL_FORMAT_MONO16, AL_FORMAT_STEREO8, AL_FORMAT_STEREO16,
	AL_SOURCE_STATE = 0x1010, AL_PLAYING = 0x1012, AL_PAUSED, AL_STOPPED, AL_BUFFERS_QUEUED, AL_BUFFERS_PROCESSED, AL_GAIN = 0x100A };
void alGenSources(int n, ALuint *s);
void alDeleteSources(int n, const ALuint *s);
void alGenBuffers(int n, ALuint *b);
void alDeleteBuffers(int n, const ALuint *b);
void alBufferData(ALuint b, ALenum format, const void *data, ALsizei n, ALsizei rate);
void alSourceQueueBuffers(ALuint s, int n, const ALuint *b);
void alSourceUnqueueBuffers(ALuint s, int n, ALuint *b);
void alGetSourcei(ALuint s, ALenum what, ALint *v);
void alSourcef(ALuint s, ALenum what, float v);
void alSourcePlay(ALuint s);
void alSourceStop(ALuint s);
void alSourcePause(ALuint s);
bool alIsSource(ALuint s);
static inline ALenum alGetError() { return AL_NO_ERROR; }
#endif
