/* NEXTDOSVAULT: Theme Park's music and sounds, as OpenTP's music.h (next_music.c
   in themepark/ plays them on the core's OPL chip, synth and sampled sound) */
#ifndef OTP_MUSIC_H
#define OTP_MUSIC_H
#include <stdint.h>

enum { MUSIC_OFF = 0, MUSIC_FM = 1, MUSIC_MIDI = 2 };
typedef struct Music Music;
enum { MUSIC_CAT_RIDE, MUSIC_CAT_EVENT, MUSIC_CAT_SFX, MUSIC_CAT_AMB, MUSIC_CAT_UI };

Music *music_new(const char *datadir);
void music_play(Music *m, int song);               /* 1 = RIDE1.HMP ... */
#define music_play_cat(m, song, cat) music_play(m, song)
void music_stop(Music *m);
void music_tempo(Music *m, int tempo);             /* 100: normal */
void music_worn(Music *m, int worn);               /* a worn ride's music wavers */
int  music_song(const Music *m);
int  music_laps(const Music *m);                   /* times the song has ended since music_play */
void music_set_volume(Music *m, int v);            /* 0 .. 127 */
int  music_volume(const Music *m);
int  music_mode(const Music *m);
void music_set_mode(Music *m, int mode);           /* MUSIC_OFF: no music */
void music_update(Music *m, int ms);

void music_sfx(Music *m, int id, int once);        /* once: not if it sounds already */
#define music_sfx_cat(m, id, once, cat) music_sfx(m, id, once)
#define music_sfx_at(m, id, once, pan, att) music_sfx(m, id, once)
void music_sfx_loop_open(Music *m, int id, int vol);
void music_sfx_loop(Music *m, int id, int vol);    /* repeats, its volume moves to vol (0 .. 127; 0: ends) */
void music_sfx_stop_all(Music *m);
void music_sfx_stop(Music *m, int id);
void music_set_bank(Music *m, int bank);           /* 0 the game's, 1 the intro's */
void music_sfx_enable(Music *m, int on);
int  music_sfx_enabled(const Music *m);
#endif