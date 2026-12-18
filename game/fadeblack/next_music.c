// NEXTDOSVAULT: Fade to Black's music.  The game's songs are XMI files
// (AWE32.SNG, the General MIDI set); next_xmi.cpp makes each into a MIDI file
// in memory, which plays on the AdLib with Apogee's General MIDI timbres
// (duke/gmtimbre.c), or, when the core's menu names a SoundFont, on the
// wavetable synth (port/i_gmmusic.c).
//
// The AdLib's part is Duke Nukem 3D's (duke/next_music.c), after what James
// R. Dose's AL_MIDI.C did for the original (Apogee Sound System, GPL 2).
// GPL-2.0 or later
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "next_f2b.h"
#include "doomtype.h"
#include "i_sound.h"
#include "midifile.h"
#include "opl.h"

extern const music_module_t music_gm_module;
extern int midi_card;
static int gm, total = 255;

// ------------------------------------------------------------ the AdLib
typedef struct
{
    uint8_t savek[2], level[2], env1[2], env2[2], wave[2], feedback;
    int8_t transpose, velocity;
} timbre_t;
extern timbre_t ADLIB_TimbreBank[256];          // gmtimbre.c

typedef struct { short channel, timbre; uint8_t key, velocity; uint16_t pitch; uint32_t since; } voice_t;
typedef struct { uint8_t timbre, volume; short rpn; short semis, hundreds; int offset, detune; } chan_t;
static voice_t voice[9];                        // channel -1: free, since when
static chan_t chan[16];
static uint32_t count;
static const uint8_t op[9] = { 0, 1, 2, 8, 9, 10, 16, 17, 18 };         // the first of its two; the other is 3 on
static uint16_t fnum[32][12];

static void set_volume(int v)
{
    const voice_t *o = &voice[v];
    const timbre_t *t = &ADLIB_TimbreBank[o->timbre];
    int vel = o->velocity + t->velocity, vol = chan[o->channel].volume * total / 255, a, b;
    if (vel > 127) vel = 127;
    a = vol * ((63 - (t->level[1] & 63)) * (vel + 128)) >> 15;
    ng_opl(0x40 + op[v] + 3, ((a ^ 63) & 63) | (t->level[1] & 0xC0));
    if (t->feedback & 1)                        // (an additive timbre; from a, as the original has it)
    {
        b = vol * a >> 15;
        ng_opl(0x40 + op[v], ((b ^ 63) & 63) | (t->level[0] & 0xC0));
    }
}

static void set_timbre(int v)
{
    int n = voice[v].channel == 9 ? voice[v].key + 128 : chan[voice[v].channel].timbre;
    const timbre_t *t = &ADLIB_TimbreBank[n];
    if (voice[v].timbre == n) return;
    voice[v].timbre = n;
    ng_opl(0xA0 + v, 0);
    ng_opl(0xB0 + v, 0);
    for (int i = 0; i < 2; i++)
    {
        int at = op[v] + i * 3;
        if (i) { ng_opl(0xC0 + v, t->feedback); ng_opl(0x40 + at, 63); }
        ng_opl(0x80 + at, 0xFF);                // (a fast release first)
        ng_opl(0x60 + at, t->env1[i]);
        ng_opl(0x80 + at, t->env2[i]);
        ng_opl(0x20 + at, t->savek[i]);
        ng_opl(0xE0 + at, t->wave[i]);
        if (!i) ng_opl(0x40 + at, t->level[0]);
    }
}

static void set_pitch(int v, int on)
{
    voice_t *o = &voice[v];
    const chan_t *c = &chan[o->channel];
    int note = o->channel == 9 ? ADLIB_TimbreBank[o->key + 128].transpose : o->key + ADLIB_TimbreBank[c->timbre].transpose;
    note += c->offset - 12;
    note = note < 0 ? 0 : note > 95 ? 95 : note;
    o->pitch = note / 12 << 10 | fnum[c->detune][note % 12];
    ng_opl(0xA0 + v, o->pitch & 255);
    ng_opl(0xB0 + v, o->pitch >> 8 | on);
}

static void voice_off(int v)
{
    ng_opl(0xB0 + v, voice[v].pitch >> 8);
    voice[v].channel = -1;
    voice[v].since = ++count;
}
static int voice_of(int ch, int key)            // the oldest
{
    int best = -1;
    for (int v = 0; v < 9; v++)
        if (voice[v].channel == ch && (key < 0 || voice[v].key == key) && (best < 0 || voice[v].since < voice[best].since)) best = v;
    return best;
}

static void note_off(int ch, int key) { int v = voice_of(ch, key); if (v >= 0) voice_off(v); }
static void note_on(int ch, int key, int vel)
{
    int v = voice_of(-1, -1);
    if (v < 0)
    {
        if ((v = voice_of(9, -1)) < 0) return;
        voice_off(v);
    }
    voice[v].channel = ch;
    voice[v].key = key;
    voice[v].velocity = vel;
    voice[v].since = ++count;
    set_timbre(v);
    set_volume(v);
    set_pitch(v, 0x20);
}

static void chan_reset(chan_t *c)
{
    memset(c, 0, sizeof(*c));
    c->volume = 90;
    c->semis = 2;
    c->rpn = -1;
}
static void all_off(void) { for (int v = 0; v < 9; v++) if (voice[v].channel >= 0) voice_off(v); }
static void volumes(void) { for (int v = 0; v < 9; v++) if (voice[v].channel >= 0) set_volume(v); }

static void controller(int ch, int a, int b)
{
    chan_t *c = &chan[ch];
    switch (a)
    {
        case 6: if (!c->rpn) c->semis = b; break;
        case 38: if (!c->rpn) c->hundreds = b; break;
        case 7: c->volume = b; for (int v = 0; v < 9; v++) if (voice[v].channel == ch) set_volume(v); break;
        case 100: c->rpn = (c->rpn & 0x7F00) | b; break;
        case 101: c->rpn = (c->rpn & 0xFF) | b << 8; break;
        case 120: case 123: for (int v = 0; v < 9; v++) if (voice[v].channel == ch) voice_off(v); break;
        case 121: c->volume = 90; c->offset = c->detune = 0; break;
    }
}

static void bend(int ch, int lsb, int msb)      // in 1/32 of a semitone
{
    chan_t *c = &chan[ch];
    int all = (lsb + (msb << 7) - 8192) * (c->semis * 100 + c->hundreds) / (8192 * 100 / 32);
    c->offset = all >> 5;
    c->detune = all & 31;
    for (int v = 0; v < 9; v++) if (voice[v].channel == ch) set_pitch(v, 0x20);
}

// ------------------------------------------------------------ a song on it
static midi_file_t *song;
static midi_track_iter_t *track[32];
static int tracks, running;
static unsigned int us_beat;

static void track_event(void *arg);
static void schedule(int t)
{
    OPL_SetCallback((uint64_t) MIDI_GetDeltaTime(track[t]) * us_beat / MIDI_GetFileTimeDivision(song), track_event, (void *) t);
}
static void restart(void *none)
{
    running = tracks;
    us_beat = 500000;
    for (int t = 0; t < tracks; t++) { MIDI_RestartIterator(track[t]); schedule(t); }
}
static void track_event(void *arg)
{
    int t = (int) arg;
    midi_event_t *e;
    const midi_channel_event_data_t *c;
    if (!MIDI_GetNextEvent(track[t], &e)) return;
    c = &e->data.channel;
    switch (e->event_type)
    {
        case MIDI_EVENT_NOTE_ON: if (c->param2) { note_on(c->channel, c->param1, c->param2); break; }       // else as a note off
        case MIDI_EVENT_NOTE_OFF: note_off(c->channel, c->param1); break;
        case MIDI_EVENT_CONTROLLER: controller(c->channel, c->param1, c->param2); break;
        case MIDI_EVENT_PROGRAM_CHANGE: chan[c->channel].timbre = c->param1; break;
        case MIDI_EVENT_PITCH_BEND: bend(c->channel, c->param1, c->param2); break;
        case MIDI_EVENT_META:
            if (e->data.meta.type == MIDI_META_SET_TEMPO && e->data.meta.length == 3)
            {
                unsigned int us = e->data.meta.data[0] << 16 | e->data.meta.data[1] << 8 | e->data.meta.data[2];
                if (us) { OPL_AdjustCallbacks((float) us_beat / us); us_beat = us; }
            }
            if (e->data.meta.type == MIDI_META_END_OF_TRACK)
            {
                if (--running <= 0) OPL_SetCallback(5000, restart, NULL);
                return;
            }
            break;
        default: break;
    }
    schedule(t);
}

static void adlib_stop(void)
{
    OPL_Lock();
    OPL_ClearCallbacks();
    all_off();
    OPL_Unlock();
}
static void adlib_play(const uint8_t *d, int len)
{
    adlib_stop();
    song = MIDI_FromMemory(d, len);
    if (!song) return;
    tracks = MIDI_NumTracks(song);
    for (int t = 0; t < tracks; t++) track[t] = MIDI_IterateTrack(song, t);
    OPL_Lock();
    for (int i = 0; i < 16; i++) chan_reset(&chan[i]);
    OPL_SetPaused(0);
    restart(NULL);
    OPL_Unlock();
}

// before the game: the synth's memory is taken while there is some
void f2b_music_start(void)
{
    static const uint16_t base[12] = { 0x157, 0x16B, 0x181, 0x198, 0x1B0, 0x1CA, 0x1E5, 0x202, 0x220, 0x241, 0x263, 0x287 };
    gm = music_gm_module.Init();
    midi_card = -1;
    if (gm) return;
    for (int d = 0; d < 32; d++) for (int n = 0; n < 12; n++)
        fnum[d][n] = base[n] + (((n < 11 ? base[n + 1] : base[0] * 2) - base[n]) * d >> 5);
    for (int v = 0; v < 9; v++) { voice[v].channel = voice[v].timbre = -1; voice[v].since = v; }
    count = 9;
    OPL_Init(0x388);
    OPL_InitRegisters(0);
    ng_opl(0xBD, 0);
}
void *Z_TopMalloc(int size) { return malloc(size); }

// ------------------------------------------------------------ what the game calls
static uint8_t *data;                           // the song, a MIDI file

void f2b_music_stop(void)
{
    if (gm) music_gm_module.StopSong(); else adlib_stop();
    free(data);
    data = NULL;
}

// d: a MIDI file made with malloc, kept until the next song
void f2b_music_play(uint8_t *d, int n)
{
    f2b_music_stop();
    data = d;
    if (gm)
    {
        void *h = music_gm_module.RegisterSong(data, n);
        if (h) music_gm_module.PlaySong(h, 1);
    }
    else adlib_play(data, n);
}

// 0-255
void f2b_music_volume(int v)
{
    v = v < 0 ? 0 : v > 255 ? 255 : v;
    if (gm) music_gm_module.SetMusicVolume(v >> 1);
    else { uint32_t s = irq_off(); total = v; volumes(); irq_back(s); }
}
