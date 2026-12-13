// NEXTDOSVAULT: what only Hexen asks for and this machine hasn't: a 640 x 480
// start-up picture, and a CD player
// GPL-2.0 or later
#include "doomtype.h"
#include "i_videohr.h"
#include "i_cdmus.h"

boolean I_SetVideoModeHR(void) { return false; }
void I_UnsetVideoModeHR(void) {}
void I_SetWindowTitleHR(const char *title) {}
void I_ClearScreenHR(void) {}
void I_SlamBlockHR(int x, int y, int w, int h, const byte *src) {}
void I_SlamHR(const byte *buffer) {}
void I_InitPaletteHR(void) {}
void I_SetPaletteHR(const byte *palette) {}
void I_FadeToPaletteHR(const byte *palette) {}
void I_BlackPaletteHR(void) {}
boolean I_CheckAbortHR(void) { return false; }

int cd_Error;
int I_CDMusInit(void) { return -1; }
void I_CDMusPrintStartup(void) {}
int I_CDMusPlay(int track) { return -1; }
int I_CDMusStop(void) { return -1; }
int I_CDMusResume(void) { return -1; }
int I_CDMusSetVolume(int volume) { return -1; }
int I_CDMusFirstTrack(void) { return 0; }
int I_CDMusLastTrack(void) { return 0; }
int I_CDMusTrackLength(int track) { return 0; }