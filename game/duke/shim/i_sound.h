#ifndef SHIM_I_SOUND_H
#define SHIM_I_SOUND_H
typedef enum { SNDDEVICE_ADLIB = 2, SNDDEVICE_SB = 3, SNDDEVICE_GUS = 5, SNDDEVICE_GENMIDI = 8 } snddevice_t;
typedef struct
{
    const snddevice_t *sound_devices;
    int num_sound_devices;
    boolean (*Init)(void);
    void (*Shutdown)(void);
    void (*SetMusicVolume)(int volume);         // 0-127
    void (*PauseMusic)(void);
    void (*ResumeMusic)(void);
    void *(*RegisterSong)(void *data, int len);
    void (*UnRegisterSong)(void *handle);
    void (*PlaySong)(void *handle, boolean looping);
    void (*StopSong)(void);
    boolean (*MusicIsPlaying)(void);
    void (*Poll)(void);
} music_module_t;
#endif