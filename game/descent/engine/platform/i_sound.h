#pragma once


#include "s_midi.h"

//-----------------------------------------------------------------------------
// Constants
//-----------------------------------------------------------------------------

//Number of possible sound channels
#define _MAX_VOICES 32

//Id of a bad handle
#define _ERR_NO_SLOTS 0xFFFE

//-----------------------------------------------------------------------------
// Init and shutdown
//-----------------------------------------------------------------------------

//Initalizes the audio library. Returns 0 on success, 1 on failure.
int plat_init_audio();

//Shutdown the audio library
void plat_close_audio();

//-----------------------------------------------------------------------------
// Handles and data
//-----------------------------------------------------------------------------

//Gets a handle to refer to this sound
int plat_get_new_sound_handle();

//Provide the PCM data for this sound effect
void plat_set_sound_data(int handle, unsigned char* data, int length, int sampleRate);

void plat_set_sound_position(int handle, int volume, int angle);

void plat_set_sound_angle(int handle, int angle);

void plat_set_sound_volume(int handle, int volume);

void plat_set_sound_loop_points(int handle, int start, int end);

//-----------------------------------------------------------------------------
// Emitting noise at player
//-----------------------------------------------------------------------------

void plat_start_sound(int handle, int loop);
void plat_stop_sound(int handle);

int plat_check_if_sound_playing(int handle);

int plat_check_if_sound_finished(int handle);

//-----------------------------------------------------------------------------
// Emitting pleasing rythmic sequences at player
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
// Emitting recordings of pleasing rythmic sequences at player
//-----------------------------------------------------------------------------


//-----------------------------------------------------------------------------
// Emitting buffered movie sound at player
//-----------------------------------------------------------------------------

#define MVESND_S16LSB 1
#define MVESND_U8 2

void mvesnd_init_audio(int format, int samplerate, int stereo);
void mvesnd_queue_audio_buffer(int len, short* data);
void mvesnd_close();

void mvesnd_pause();
void mvesnd_resume();
