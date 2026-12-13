// NEXTDOSVAULT: songs for i_oplmusic.c, read as they play.  Chocolate Doom turns
// a MUS file into a MIDI file and that into a list of events; that takes ten
// times the song's size, so here a track is read from the lump itself, MUS
// (by mus2mid.c's rules) or MIDI.
// GPL-2.0 or later
#include <stdlib.h>
#include <string.h>
#include "doomtype.h"
#include "midifile.h"

#define TRACKS 32

struct midi_track_iter_s
{
    const byte *p, *start, *end;
    midi_event_t ev;                // the next event
    boolean ready;                  // ev and its time are read
    byte status;                    // MIDI: the running status
    boolean last;                   // MUS: the last event's end-of-group bit
    boolean pending;                // MUS: an event waits behind a new channel's "all notes off"
    signed char map[16];            // MUS: the MIDI channel of each
    byte velocity[16];
    byte meta[4];
    boolean own_prog, own_vol;      // EMIDI (below)
    const byte *loop;
    byte loop_status;
    int loops;
};

struct midi_file_s
{
    boolean mus;
    unsigned int division, tracks;
    const byte *start[TRACKS], *end[TRACKS];
};

static struct midi_file_s file;
static struct midi_track_iter_s iters[TRACKS];

static unsigned int be(const byte *p, int n) { unsigned int v = 0; while (n--) v = v << 8 | *p++; return v; }

midi_file_t *MIDI_FromMemory(const byte *d, int len)
{
    const byte *e = d + len;
    memset(&file, 0, sizeof(file));
    if (len > 16 && !memcmp(d, "MUS\x1a", 4))
    {
        file.mus = true;
        file.division = 70;
        file.tracks = 1;
        file.start[0] = d + (d[6] | d[7] << 8);
        file.end[0] = e;
        return file.start[0] < e ? &file : NULL;
    }
    if (len < 22 || memcmp(d, "MThd", 4)) return NULL;
    file.division = be(d + 12, 2);
    if (!file.division || file.division & 0x8000) return NULL;
    for (d += 14; d + 8 <= e && file.tracks < TRACKS; )
    {
        unsigned int n = be(d + 4, 4);
        if (n > (unsigned int) (e - d - 8)) n = e - d - 8;
        if (!memcmp(d, "MTrk", 4))
        {
            file.start[file.tracks] = d + 8;
            file.end[file.tracks++] = d + 8 + n;
        }
        d += 8 + n;
    }
    return file.tracks ? &file : NULL;
}
void MIDI_FreeFile(midi_file_t *f) {}
unsigned int MIDI_GetFileTimeDivision(midi_file_t *f) { return f->division; }
unsigned int MIDI_NumTracks(midi_file_t *f) { return f->tracks; }

static int get(midi_track_iter_t *t) { return t->p < t->end ? *t->p++ : 0; }
static unsigned int get_time(midi_track_iter_t *t)
{
    unsigned int v = 0, b, n = 0;
    do { b = get(t); v = v << 7 | (b & 127); } while (b & 128 && ++n < 5);
    return v;
}
static void set(midi_track_iter_t *t, midi_event_type_t type, int ch, int a, int b)
{
    t->ev.event_type = type;
    t->ev.data.channel.channel = ch;
    t->ev.data.channel.param1 = a;
    t->ev.data.channel.param2 = b;
}
static void set_end(midi_track_iter_t *t)
{
    t->ev.event_type = MIDI_EVENT_META;
    t->ev.data.meta.type = MIDI_META_END_OF_TRACK;
    t->ev.data.meta.length = 0;
}

static void next_mus(midi_track_iter_t *t)
{
    static const byte ctrl[15] = { 0, 0x20, 1, 7, 0x0A, 0x0B, 0x5B, 0x5D, 0x40, 0x43, 0x78, 0x7B, 0x7E, 0x7F, 0x79 };
    int d, ch, a, b;
    t->ev.delta_time = t->last && !t->pending ? get_time(t) : 0;
    if (t->p >= t->end) { set_end(t); return; }
    d = *t->p;
    ch = d & 15;
    if (ch == 15) ch = 9;
    else if (t->map[ch] < 0)
    {
        int max = -1;
        for (int i = 0; i < 16; i++) if (t->map[i] > max) max = t->map[i];
        t->map[ch] = max + 1 == 9 ? 10 : max + 1;
        set(t, MIDI_EVENT_CONTROLLER, t->map[ch] & 15, MIDI_CONTROLLER_ALL_NOTES_OFF, 0);
        t->pending = true;
        return;
    }
    else ch = t->map[ch] & 15;
    t->pending = false;
    t->p++;
    t->last = d >> 7;
    switch (d & 0x70)
    {
        case 0x00: a = get(t) & 127; set(t, MIDI_EVENT_NOTE_OFF, ch, a, 0); break;
        case 0x10:
            a = get(t);
            if (a & 128) t->velocity[ch] = get(t) & 127;
            set(t, MIDI_EVENT_NOTE_ON, ch, a & 127, t->velocity[ch]);
            break;
        case 0x20: a = get(t) * 64; set(t, MIDI_EVENT_PITCH_BEND, ch, a & 127, a >> 7 & 127); break;
        case 0x30: a = get(t); set(t, MIDI_EVENT_CONTROLLER, ch, a < 15 ? ctrl[a] : 0, 0); break;
        case 0x40:
            a = get(t);
            b = get(t);
            if (!a) set(t, MIDI_EVENT_PROGRAM_CHANGE, ch, b & 127, 0);
            else set(t, MIDI_EVENT_CONTROLLER, ch, a < 15 ? ctrl[a] : 0, b & 128 ? 127 : b);
            break;
        default: t->p = t->end; set_end(t);
    }
}

static void next_midi(midi_track_iter_t *t)
{
    int s, a, b;
    t->ev.delta_time = get_time(t);
    if (t->p >= t->end) { set_end(t); return; }
    s = *t->p & 128 ? *t->p++ : t->status;
    if (s == 0xFF || s == 0xF0 || s == 0xF7)
    {
        unsigned int type = s == 0xFF ? get(t) : 0, n = get_time(t);
        t->ev.event_type = s;
        t->ev.data.meta.type = type;
        t->ev.data.meta.length = n;
        t->ev.data.meta.data = t->meta;
        for (int i = 0; i < 4; i++) t->meta[i] = t->p + i < t->end ? t->p[i] : 0;
        t->p = n > (unsigned int) (t->end - t->p) ? t->end : t->p + n;
        if (s == 0xFF && type == MIDI_META_END_OF_TRACK) t->p = t->end;
        return;
    }
    t->status = s;
    a = get(t) & 127;
    b = (s & 0xE0) == 0xC0 ? 0 : get(t) & 127;
    set(t, s & 0xF0, s & 15, a, b);
}

// EMIDI: the controllers of Apogee's and 3D Realms' songs.  A track may be for
// certain sound cards only, have its own programs and volumes, and loop.
int midi_card = -1;                 // which card this is (EMIDI_DEVICE_...); -1: no EMIDI
int midi_once;                      // set while a song is gone through: no loops
static void emidi(midi_track_iter_t *t)
{
    int ch = t->ev.data.channel.channel, a = t->ev.data.channel.param1, b = t->ev.data.channel.param2;
    if (t->ev.event_type == MIDI_EVENT_PROGRAM_CHANGE && t->own_prog) set(t, MIDI_EVENT_CONTROLLER, ch, 127, 0);
    if (t->ev.event_type != MIDI_EVENT_CONTROLLER) return;
    switch (a)
    {
        case MIDI_CONTROLLER_VOLUME_MSB: if (t->own_vol) set(t, MIDI_EVENT_CONTROLLER, ch, 127, 0); break;
        case EMIDI_CONTROLLER_PROGRAM_CHANGE: set(t, MIDI_EVENT_PROGRAM_CHANGE, ch, b, 0); break;
        case EMIDI_CONTROLLER_VOLUME: set(t, MIDI_EVENT_CONTROLLER, ch, MIDI_CONTROLLER_VOLUME_MSB, b); break;
        case EMIDI_CONTROLLER_LOOP_BEGIN:
            t->loop = t->p;
            t->loop_status = t->status;
            t->loops = b ? b : -1;
            break;
        case EMIDI_CONTROLLER_LOOP_END:
            if (b != EMIDI_LOOP_FLAG || !t->loop || !t->loops || midi_once) break;
            if (t->loops > 0) t->loops--;
            t->p = t->loop;
            t->status = t->loop_status;
            break;
    }
}
// which of this a track uses, and whether it is for this card
static boolean emidi_look(midi_track_iter_t *t)
{
    boolean in = true, found = false;
    t->own_prog = t->own_vol = false;
    MIDI_RestartIterator(t);
    for (;;)
    {
        int a, b;
        next_midi(t);
        if (t->ev.event_type == MIDI_EVENT_META && t->ev.data.meta.type == MIDI_META_END_OF_TRACK) break;
        if (t->ev.event_type != MIDI_EVENT_CONTROLLER) continue;
        a = t->ev.data.channel.param1;
        b = t->ev.data.channel.param2;
        if (a == EMIDI_CONTROLLER_PROGRAM_CHANGE) t->own_prog = true;
        if (a == EMIDI_CONTROLLER_VOLUME) t->own_vol = true;
        if (a == EMIDI_CONTROLLER_TRACK_DESIGNATION)
        {
            if (b == EMIDI_DEVICE_ALL || b == midi_card) in = found = true;
            else if (!found) { found = true; in = false; }
        }
        if (a == EMIDI_CONTROLLER_TRACK_EXCLUSION && (b == EMIDI_DEVICE_ALL || b == midi_card)) in = false;
    }
    return in;
}

static void ready(midi_track_iter_t *t)
{
    if (t->ready) return;
    if (file.mus) next_mus(t);
    else { next_midi(t); if (midi_card >= 0) emidi(t); }
    t->ready = true;
}

void MIDI_RestartIterator(midi_track_iter_t *t)
{
    t->p = t->start;
    t->ready = t->last = t->pending = false;
    t->status = 0;
    t->loop = NULL;
    memset(t->map, -1, sizeof(t->map));
    memset(t->velocity, 127, sizeof(t->velocity));
}
midi_track_iter_t *MIDI_IterateTrack(midi_file_t *f, unsigned int n)
{
    midi_track_iter_t *t = &iters[n];
    t->start = f->start[n];
    t->end = f->end[n];
    if (midi_card >= 0 && !f->mus && !emidi_look(t)) t->start = t->end;
    MIDI_RestartIterator(t);
    return t;
}
void MIDI_FreeIterator(midi_track_iter_t *t) {}
unsigned int MIDI_GetDeltaTime(midi_track_iter_t *t) { ready(t); return t->ev.delta_time; }
int MIDI_GetNextEvent(midi_track_iter_t *t, midi_event_t **e)
{
    ready(t);
    *e = &t->ev;
    t->ready = false;
    return 1;
}
