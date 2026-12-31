/* NEXTDOSVAULT: the engine's music calls; game/descent/next_music.cpp has them
 * (Chocolate Descent's own sequencer and synths are not here) */
#pragma once
#include "misc/types.h"
int S_InitMusic(int device);
void S_ShutdownMusic();
uint16_t S_StartSong(int length, uint8_t *data, bool loop, uint32_t *handle);
uint16_t S_StopSong();
void music_set_volume(int volume);
// (the devices of the original's setup; next_music.cpp picks its own)
#define _MIDI_GEN 0xA001
#define _MIDI_FM 0xA002
#define _MIDI_OPL3 0xA009
int next_music_device(void);
int next_music_banks(const char *melodic, const char *drum);
