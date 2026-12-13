// NEXTDoom: General MIDI music, played with recordings of instruments from a
// DLS file (level 1, such as Windows' own gm.dls) by the core's wavetable
// synth (next/wavetable.v).  The menu's argument gm= names the file; without
// it, or if it can't be used, i_sound.c goes on to the AdLib.
//
// A song's instruments are read when it is registered, into memory taken once
// at the start (ARENA): 16-bit recordings where they fit, the largest ones 8
// bits (mu-law), and then at half their rate, where they don't.  The song
// itself is read as it plays (midi_stream.c), timed by opl_next.c's callbacks,
// and the envelopes are worked out 140 times a second.
// GPL-2.0 or later
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "doomtype.h"
#include "i_sound.h"
#include "m_misc.h"
#include "midifile.h"
#include "opl.h"
#include "w_wad.h"
#include "z_zone.h"
#include "ngame.h"
#include "port.h"

extern void *Z_TopMalloc(int size);             // z_zone.c

#define ARENA    (256 * 1024)
#define SCRATCH  (32 * 1024)        // ... of which, at its end, for an instrument while it is read
#define VOICES   32
#define PATCHES  40
#define REGIONS  224
#define WAVES    128
#define TRACKS   32
#define TICKS    140                // a second
#define SILENT   1045000            // 96 dB in 1/65536 of a halving
#define LARGE    (1400 * 1024)     // a level that gets the arena
#define MASTER   2600               // the whole's loudness, beside the AdLib's: halvings * 4096

typedef struct                      // times in DLS's cents: 1200 a doubling, 0 = 1 s
{
    short attack, decay, release, sustain;
    short vel_attack, key_decay;
} env_t;
typedef struct
{
    byte lo, hi, unity, group;
    boolean again;                  // a note may sound twice at a time
    byte wave;
    short fine, pan;
    int att;                        // 1/4096 of a halving
    unsigned int loop, end;         // loop: ~0 none
    env_t eg1, eg2;
    short eg2_pitch, lfo_freq, lfo_delay, lfo_pitch, wheel_pitch, lfo_att;
} region_t;
typedef struct { unsigned int at, n, bytes; int rate; int tune; byte form; } wave_t;     // form: 0 16 bits, 1 mu-law, 2 at half rate
typedef struct { short key; short first, count; unsigned int notes[4]; } patch_t;        // key: the program, + 128 for a drum kit
typedef struct
{
    patch_t patch[PATCHES];
    region_t region[REGIONS];
    wave_t wave[WAVES];
    unsigned short wave_id[WAVES];
    int patches, regions, waves;
} set_t;

typedef struct
{
    byte program, volume, expression, pan, wheel, sustain, rpn_lo, rpn_hi, range;
    short bend;
} chan_t;
typedef struct
{
    const region_t *r;              // 0: free
    byte ch, key, vel;
    byte stage, stage2;             // 0 attack, 1 decay, 2 release
    boolean held;                   // let go, but the pedal holds it
    boolean quick;
    unsigned int began;
    int a, att, sus, da, dd, dr;    // the volume's envelope: up to 65536, then the attenuation
    int b, sus2, ba, bd, br;        // the pitch's: 0 .. 65536
    unsigned int lfo, lfo_inc;
    int lfo_wait;
    int level;                      // as it was last worked out
} voice_t;

static int file = -1;
static unsigned int inst[256];      // where in the file: 128 programs, 128 drum kits
static unsigned int e2[257];        // 2^(i/256), 16.16
static unsigned short sq[128], panned[128];     // attenuations, 1/4096 of a halving
static unsigned int pool, pool_table, pool_count;
static byte *arena;
static set_t *set;
static boolean lent;                // the arena is in a level's hands
static chan_t chan[16];
static voice_t voice[VOICES];
static unsigned int age;
static int music_volume = 127;

static midi_file_t *song;
static midi_track_iter_t *track[TRACKS];
static int tracks, running;
static boolean looping, playing;
static unsigned int us_beat;

static void set_tempo(unsigned int us)
{
    if (!us) return;
    OPL_AdjustCallbacks((float) us_beat / us);      // (the events that wait are moved)
    us_beat = us;
}

// ------------------------------------------------------------ sums
static unsigned int ex2(int x)      // 2^(x/4096), 16.16
{
    int i = x >> 12, f = x >> 4 & 255;
    unsigned int m = e2[f] + ((e2[f + 1] - e2[f]) * (x & 15) >> 4);
    return i >= 15 ? 0xFFFFFFFFu : i >= 0 ? m << i : i < -24 ? 0 : m >> -i;
}
static int cents(int c) { return c * 13981 >> 12; }          // to 1/4096 of an octave
// how much of k a tick takes, for a time
static int per_tick(int k, int tc)
{
    uint64_t v;
    if (tc <= -20000) return 0x7FFFFFF;
    v = (uint64_t) (k / TICKS) * ex2(-cents(tc)) >> 16;
    return v > 0x7FFFFFF ? 0x7FFFFFF : v ? v : 1;
}

// ------------------------------------------------------------ the file
static unsigned int le32(const byte *p) { return p[0] | p[1] << 8 | p[2] << 16 | (unsigned int) p[3] << 24; }
static unsigned int le16(const byte *p) { return p[0] | p[1] << 8; }
static boolean is(const byte *p, const char *id) { return !memcmp(p, id, 4); }

static boolean open_dls(const char *name)
{
    byte b[24];
    unsigned int at = 12, size, n, lins = 0, lins_end = 0;
    file = ng_open(name, NG_RD);
    if (file < 0) return false;
    size = ng_size(file);
    if (ng_read(file, 0, b, 12) != 12 || !is(b, "RIFF") || !is(b + 8, "DLS ")) return false;
    pool = pool_table = 0;
    for (; at + 12 <= size && ng_read(file, at, b, 16) == 16; at += 8 + n + (n & 1))
    {
        n = le32(b + 4);
        if (n > size - at - 8) break;
        if (is(b, "LIST") && is(b + 8, "lins")) { lins = at + 12; lins_end = at + 8 + n; }
        if (is(b, "LIST") && is(b + 8, "wvpl")) pool = at + 12;
        if (is(b, "ptbl")) { pool_table = at + 8 + le32(b + 8); pool_count = le32(b + 12); }
    }
    if (!lins || !pool || !pool_table) return false;
    // where each instrument is, through a part of the list at a time
    {
        byte *buf = arena + ARENA - SCRATCH;
        unsigned int from = 0, have = 0;
        memset(inst, 0, sizeof(inst));
        for (at = lins; at + 36 <= lins_end; at += 8 + n + (n & 1))
        {
            const byte *p;
            unsigned int bank, prog;
            if (at < from || at + 36 > from + have)
            {
                from = at;
                have = lins_end - at < 16384 ? lins_end - at : 16384;
                if (ng_read(file, from, buf, have) != (int) have) return false;
            }
            p = buf + (at - from);
            n = le32(p + 4);
            if (!is(p, "LIST") || !is(p + 8, "ins ") || !is(p + 12, "insh")) continue;
            bank = le32(p + 24);
            prog = le32(p + 28) & 127;
            if (bank == 0) inst[prog] = at;
            else if (bank == 0x80000000u) inst[128 + prog] = at;
        }
    }
    return inst[0] && inst[128];
}

static void no_env(env_t *e) { e->attack = e->decay = e->release = -32768; e->sustain = 1000; e->vel_attack = e->key_decay = 0; }

// a list of articulations (lart)
static void read_art(region_t *r, const byte *p, const byte *e)
{
    no_env(&r->eg1);
    no_env(&r->eg2);
    r->pan = r->eg2_pitch = r->lfo_pitch = r->wheel_pitch = r->lfo_att = 0;
    r->lfo_freq = -851;
    r->lfo_delay = -32768;
    for (; p + 8 <= e; p += 8 + le32(p + 4) + (le32(p + 4) & 1))
    {
        if (!is(p, "art1")) continue;
        unsigned int n = le32(p + 12);
        for (const byte *c = p + 8 + le32(p + 8); n-- && c + 12 <= e; c += 12)
        {
            int v = (int) le32(c + 8) >> 16;
            switch (le16(c) << 24 | le16(c + 2) << 16 | le16(c + 4))
            {
                case 0x0000206: r->eg1.attack = v; break;
                case 0x0000207: r->eg1.decay = v; break;
                case 0x0000209: r->eg1.release = v; break;
                case 0x000020A: r->eg1.sustain = v; break;
                case 0x000030A: r->eg2.attack = v; break;
                case 0x000030B: r->eg2.decay = v; break;
                case 0x000030D: r->eg2.release = v; break;
                case 0x000030E: r->eg2.sustain = v; break;
                case 0x2000206: r->eg1.vel_attack = v; break;
                case 0x200030A: r->eg2.vel_attack = v; break;
                case 0x3000207: r->eg1.key_decay = v; break;
                case 0x300030B: r->eg2.key_decay = v; break;
                case 0x5000003: r->eg2_pitch = v; break;
                case 0x0000104: r->lfo_freq = v; break;
                case 0x0000105: r->lfo_delay = v; break;
                case 0x1000003: r->lfo_pitch = v; break;
                case 0x1810003: r->wheel_pitch = v; break;
                case 0x1000001: r->lfo_att = v; break;      // (1/10 dB)
                case 0x0000004: r->pan = v; break;
            }
        }
    }
}

static int find_wave(unsigned int id)
{
    for (int i = 0; i < set->waves; i++) if (set->wave_id[i] == id) return i;
    if (set->waves == WAVES) return -1;
    set->wave[set->waves].n = 0;
    set->wave_id[set->waves] = id;
    return set->waves++;
}

// the regions of an instrument that the song's notes need
static void read_patch(patch_t *pt)
{
    byte *buf = arena + ARENA - SCRATCH;
    unsigned int at = inst[pt->key], n;
    const byte *p, *e;
    region_t own;
    pt->first = set->regions;
    pt->count = 0;
    if (!at) at = inst[pt->key & 128];
    if (ng_read(file, at, buf, 8) != 8) return;
    n = le32(buf + 4);
    if (n > SCRATCH || ng_read(file, at + 8, buf, n) != (int) n) return;
    e = buf + n;
    read_art(&own, e, e);
    for (p = buf + 4; p + 12 <= e; p += 8 + le32(p + 4) + (le32(p + 4) & 1))
        if (is(p, "LIST") && is(p + 8, "lart")) read_art(&own, p + 12, p + 8 + le32(p + 4));
    for (p = buf + 4; p + 12 <= e; p += 8 + le32(p + 4) + (le32(p + 4) & 1))
    {
        if (!is(p, "LIST") || !is(p + 8, "lrgn")) continue;
        const byte *re = p + 8 + le32(p + 4);
        for (const byte *q = p + 12; q + 12 <= re; q += 8 + le32(q + 4) + (le32(q + 4) & 1))
        {
            const byte *qe = q + 8 + le32(q + 4);
            region_t *r = &set->region[set->regions];
            boolean used = false;
            int wave = -1;
            if (!is(q, "LIST") || set->regions == REGIONS) continue;
            *r = own;
            r->lo = 1;
            r->hi = 0;
            r->unity = 60;
            r->fine = 0;
            r->att = 0;
            r->loop = ~0u;
            r->end = ~0u;
            for (const byte *c = q + 12; c + 8 <= qe; c += 8 + le32(c + 4) + (le32(c + 4) & 1))
            {
                const byte *b = c + 8;
                if (is(c, "rgnh")) { r->lo = le16(b); r->hi = le16(b + 2); r->again = le16(b + 8) & 1; r->group = le16(b + 10); }
                if (is(c, "wlnk")) wave = le32(b + 8);
                if (is(c, "wsmp"))
                {
                    r->unity = le16(b + 4);
                    r->fine = (short) le16(b + 6);
                    r->att = -((int) le32(b + 8) / 963);
                    if (le32(b + 16))
                    {
                        const byte *l = b + le32(b);
                        r->loop = le32(l + 8);
                        r->end = r->loop + le32(l + 12);
                    }
                }
                if (is(c, "LIST") && is(b, "lart")) read_art(r, b + 4, c + 8 + le32(c + 4));
            }
            for (int k = r->lo; k <= r->hi && k < 128; k++) if (pt->notes[k >> 5] >> (k & 31) & 1) used = true;
            if (!used || wave < 0 || r->att > 16 * 4096 || (wave = find_wave(wave)) < 0) continue;
            r->wave = wave;
            set->regions++;
            pt->count++;
        }
    }
}

static byte mulaw(int s)
{
    int sign = 0, e = 7;
    if (s < 0) { s = -s; sign = 0x80; }
    s = s > 32635 ? 32767 : s + 132;
    while (e && !(s & 0x80 << e)) e--;
    return ~(sign | e << 4 | (s >> (e + 3) & 15));
}

static unsigned int wave_bytes(const wave_t *w) { return w->form == 0 ? w->n * 2 : w->form == 1 ? w->n : w->n >> 1; }

// the recordings' places in the file, then how each fits, then the recordings
static boolean read_waves(void)
{
    byte *buf = arena + ARENA - SCRATCH;
    unsigned int room = ARENA - ((sizeof(set_t) + 3) & ~3u), total = 0, where, whole = 0;
    static unsigned int data[WAVES];
    int eights = 0, halves = 0;
    for (int i = 0; i < set->waves; i++)
    {
        wave_t *w = &set->wave[i];
        unsigned int at, need = 0;
        w->form = 0;
        w->n = 0;
        if (set->wave_id[i] >= pool_count || ng_read(file, pool_table + set->wave_id[i] * 4, buf, 4) != 4) continue;
        at = pool + le32(buf);
        if (ng_read(file, at, buf, 512) < 64 || !is(buf, "LIST")) continue;
        for (const byte *p = buf + 12; p + 8 <= buf + 512; p += 8 + le32(p + 4) + (le32(p + 4) & 1))
        {
            if (is(p, "fmt "))
            {
                if (le16(p + 8) != 1 || le16(p + 10) != 1 || le16(p + 22) != 16) break;      // (PCM, mono, 16 bits)
                w->rate = le32(p + 12);
            }
            if (is(p, "data")) { w->n = le32(p + 4) / 2; data[i] = at + (p + 8 - buf); break; }
        }
        // (nothing past a loop's end is ever heard)
        for (int j = 0; j < set->regions; j++) if (set->region[j].wave == i)
        {
            region_t *r = &set->region[j];
            if (r->end > w->n) r->end = w->n;
            if (r->loop != ~0u && r->loop + 2 > r->end) r->loop = ~0u;
            if (r->end > need) need = r->end;
        }
        w->n = need;
        if (w->n) w->tune = (int) lrintf(4096 * log2f(w->rate / 48000.0f));
        total += (wave_bytes(w) + 3) & ~3u;
    }
    whole = total;
    while (total > room - 4096)                         // (4 KB to read through)
    {
        int big = -1;
        for (int i = 0; i < set->waves; i++)
        {
            const wave_t *w = &set->wave[i];
            if (w->form < 2 && w->n && (big < 0 || w->form < set->wave[big].form ||
                (w->form == set->wave[big].form && w->n > set->wave[big].n))) big = i;
        }
        if (big < 0) return false;
        total -= (wave_bytes(&set->wave[big]) + 3) & ~3u;
        set->wave[big].form++;
        total += (wave_bytes(&set->wave[big]) + 3) & ~3u;
    }
    where = (sizeof(set_t) + 3) & ~3u;
    for (int i = 0; i < set->waves; i++)
    {
        wave_t *w = &set->wave[i];
        short *in = (short *) (arena + ARENA - 4096);
        if (!w->n) continue;
        w->at = (unsigned int) (arena + where);
        if (w->form == 0) { if (ng_read(file, data[i], arena + where, w->n * 2) != (int) w->n * 2) return false; }
        else for (unsigned int at = 0, to = where; at < w->n; at += 2048)
        {
            int n = w->n - at < 2048 ? w->n - at : 2048;
            if (ng_read(file, data[i] + at * 2, in, n * 2) != n * 2) return false;
            if (w->form == 1) for (int k = 0; k < n; k++) arena[to++] = mulaw(in[k]);
            else for (int k = 0; k + 1 < n; k += 2) arena[to++] = mulaw((in[k ? k - 1 : 0] + 2 * in[k] + in[k + 1]) / 4);
        }
        if (w->form == 1) eights++;
        if (w->form == 2)
        {
            halves++;
            w->tune -= 4096;
            for (int j = 0; j < set->regions; j++) if (set->region[j].wave == i)
            {
                region_t *r = &set->region[j];
                r->end >>= 1;
                if (r->loop != ~0u) r->loop >>= 1;
            }
        }
        where += (wave_bytes(w) + 3) & ~3u;
    }
    {
        char s[80];
        M_snprintf(s, sizeof(s), "gm: %d instruments, %d recordings, %u KB of %u (%d in 8 bits, %d halved)",
                   set->patches, set->waves, total >> 10, whole >> 10, eights + halves, halves);
        ng_log(s);
    }
    return true;
}

// ------------------------------------------------------------ voices
static void voice_off(int v) { NG_WT(v, NG_WT_ON) = 0; voice[v].r = NULL; }
static void all_off(void) { for (int v = 0; v < VOICES; v++) voice_off(v); }

static void voice_set(int v)        // its pitch and volumes to the synth
{
    voice_t *o = &voice[v];
    const region_t *r = o->r;
    const chan_t *c = &chan[o->ch];
    int tri = 0, pitch, att, pan, depth;
    unsigned int g;
    if (!o->lfo_wait) { tri = (int) (o->lfo >> 7 & 511) - 256; tri = (tri < 0 ? -tri : tri) - 128; }
    depth = r->lfo_pitch + r->wheel_pitch * c->wheel / 127;
    pitch = (o->key - r->unity) * 100 + r->fine + c->bend * c->range * 100 / 8192;
    pitch = cents(pitch) + (cents(depth) * tri >> 7) + (cents(r->eg2_pitch) * (o->b >> 8) >> 8);
    g = ex2(pitch + set->wave[r->wave].tune);
    NG_WT(v, NG_WT_STEP) = g > 0x7FFFF ? 0x7FFFF : g;
    att = MASTER + r->att + sq[o->vel] + sq[c->volume] + sq[c->expression] + sq[music_volume]
        + (o->att >> 4) - r->lfo_att * tri * 68 / 128;          // (1/10 dB is 68)
    o->level = att;
    pan = c->pan + r->pan * 127 / 1000;
    pan = pan < 0 ? 0 : pan > 127 ? 127 : pan;
    {
        int left = att + panned[pan], right = att + panned[127 - pan];
        unsigned int l = ex2(-(left < 0 ? 0 : left)), q = ex2(-(right < 0 ? 0 : right));
        if (l > 65535) l = 65535;
        if (q > 65535) q = 65535;
        if (o->stage == 0) { l = l * (unsigned int) (o->a >> 1) >> 15; q = q * (unsigned int) (o->a >> 1) >> 15; }
        NG_WT(v, NG_WT_VOL) = l << 16 | q;
    }
}

static void voice_release(int v, boolean quick)
{
    voice_t *o = &voice[v];
    if (o->stage == 0 && o->a < 65536)          // (from the attack's height, as an attenuation)
    {
        int a = o->a < 256 ? 256 : o->a, n = 0;
        while (a < 65536) { a += a >> 3; n++; }
        o->att = n * 11137;                     // log2(9/8)
    }
    o->stage = o->stage2 = 2;
    o->held = false;
    if (quick) { o->quick = true; o->dr = SILENT / 6; }
}

static int voice_find(void)
{
    int best = 0, score = -1;
    for (int v = 0; v < VOICES; v++)
    {
        int s;
        if (!voice[v].r) return v;
        s = voice[v].level + (voice[v].stage == 2 ? 20000 : 0) + (age - voice[v].began < 4096 ? age - voice[v].began : 4096);
        if (s > score) { score = s; best = v; }
    }
    return best;
}

static void note_on(int ch, int key, int vel)
{
    int want = ch == 9 ? 128 + chan[ch].program : chan[ch].program, v;
    const patch_t *p = NULL;
    const region_t *r = NULL;
    const wave_t *w;
    voice_t *o;
    if (ch == 9 && !inst[want]) want = 128;
    for (int i = 0; i < set->patches; i++) if (set->patch[i].key == want) p = &set->patch[i];
    if (!p) return;
    for (int i = 0; i < p->count; i++)
    {
        const region_t *q = &set->region[p->first + i];
        if (key >= q->lo && key <= q->hi) { r = q; break; }
    }
    if (!r || !set->wave[r->wave].n) return;
    for (v = 0; v < VOICES; v++)
        if (voice[v].r && voice[v].ch == ch && !voice[v].quick &&
            ((voice[v].key == key && !r->again) || (r->group && voice[v].r->group == r->group))) voice_release(v, true);
    v = voice_find();
    o = &voice[v];
    w = &set->wave[r->wave];
    NG_WT(v, NG_WT_ON) = 0;
    memset(o, 0, sizeof(*o));
    o->r = r;
    o->ch = ch;
    o->key = key;
    o->vel = vel;
    o->began = age;
    o->da = per_tick(65536, r->eg1.attack + r->eg1.vel_attack * vel / 128);
    o->dd = per_tick(SILENT, r->eg1.decay + r->eg1.key_decay * key / 128);
    o->dr = per_tick(SILENT, r->eg1.release);
    o->sus = (1000 - r->eg1.sustain) * (SILENT / 1000);
    if (r->eg2_pitch)
    {
        o->ba = per_tick(65536, r->eg2.attack + r->eg2.vel_attack * vel / 128);
        o->bd = per_tick(65536, r->eg2.decay + r->eg2.key_decay * key / 128);
        o->br = per_tick(65536, r->eg2.release);
        o->sus2 = r->eg2.sustain * 65;
        if (o->ba >= 65536) { o->b = 65536; o->stage2 = 1; }
    }
    o->lfo = 384 << 7;                                      // (its middle, rising)
    o->lfo_inc = (uint64_t) 3827 * ex2(cents(r->lfo_freq)) >> 16;
    o->lfo_wait = r->lfo_delay <= -20000 ? 0 : ex2(cents(r->lfo_delay)) / (65536 / TICKS);
    o->a = o->da >= 65536 ? 65536 : o->da;                  // (a short attack: at once)
    if (o->a >= 65536) o->stage = 1;
    NG_WT(v, NG_WT_BASE) = w->at | (w->form ? NG_WT_MULAW : 0);
    NG_WT(v, NG_WT_END) = r->end;
    NG_WT(v, NG_WT_LOOP) = r->loop == ~0u ? 0 : r->loop | NG_WT_LOOPED;
    voice_set(v);
    NG_WT(v, NG_WT_ON) = 3;
}

static void note_off(int ch, int key)
{
    for (int v = 0; v < VOICES; v++)
        if (voice[v].r && voice[v].ch == ch && voice[v].key == key && voice[v].stage != 2 && !voice[v].held)
        {
            if (chan[ch].sustain) voice[v].held = true;
            else voice_release(v, false);
        }
}

// opl_next.c, after the events of each tick
static void gm_tick(void)
{
    unsigned int busy = NG_WT_BUSY;
    age++;
    for (int v = 0; v < VOICES; v++)
    {
        voice_t *o = &voice[v];
        if (!o->r) continue;
        if (o->began + 1 != age)
        {
            if (!(busy >> v & 1)) { voice_off(v); continue; }
            switch (o->stage)
            {
                case 0: if ((o->a += o->da) >= 65536) { o->a = 65536; o->stage = 1; } break;
                case 1: if (o->att < o->sus && (o->att += o->dd) > o->sus) o->att = o->sus; break;
                case 2: o->att += o->dr; break;
            }
            if (o->att >= SILENT) { voice_off(v); continue; }
            if (o->r->eg2_pitch) switch (o->stage2)
            {
                case 0: if ((o->b += o->ba) >= 65536) { o->b = 65536; o->stage2 = 1; } break;
                case 1: if (o->b > o->sus2 && (o->b -= o->bd) < o->sus2) o->b = o->sus2; break;
                case 2: if ((o->b -= o->br) < 0) o->b = 0; break;
            }
            if (o->lfo_wait) o->lfo_wait--; else o->lfo += o->lfo_inc;
        }
        voice_set(v);
    }
}

// ------------------------------------------------------------ the song
static void chan_reset(chan_t *c)
{
    memset(c, 0, sizeof(*c));
    c->volume = 100;
    c->expression = 127;
    c->pan = 64;
    c->range = 2;
    c->rpn_lo = c->rpn_hi = 127;
}

static void controller(int ch, int a, int b)
{
    chan_t *c = &chan[ch];
    switch (a)
    {
        case 1: c->wheel = b; break;
        case 6: if (!c->rpn_lo && !c->rpn_hi) c->range = b > 24 ? 24 : b; break;
        case 7: c->volume = b; break;
        case 10: c->pan = b; break;
        case 11: c->expression = b; break;
        case 64:
            c->sustain = b >= 64;
            if (!c->sustain) for (int v = 0; v < VOICES; v++) if (voice[v].r && voice[v].ch == ch && voice[v].held) voice_release(v, false);
            break;
        case 98: case 99: c->rpn_lo = c->rpn_hi = 127; break;
        case 100: c->rpn_lo = b; break;
        case 101: c->rpn_hi = b; break;
        case 120: for (int v = 0; v < VOICES; v++) if (voice[v].r && voice[v].ch == ch) voice_release(v, true); break;
        case 121: c->wheel = 0; c->expression = 127; c->bend = 0; controller(ch, 64, 0); c->rpn_lo = c->rpn_hi = 127; break;
        case 123: for (int v = 0; v < VOICES; v++) if (voice[v].r && voice[v].ch == ch && voice[v].stage != 2) voice_release(v, false); break;
    }
}

static void schedule(int t);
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
        case MIDI_EVENT_PROGRAM_CHANGE: chan[c->channel].program = c->param1; break;
        case MIDI_EVENT_PITCH_BEND: chan[c->channel].bend = (c->param2 << 7 | c->param1) - 8192; break;
        case MIDI_EVENT_META:
            if (e->data.meta.type == MIDI_META_SET_TEMPO && e->data.meta.length == 3)
                set_tempo(e->data.meta.data[0] << 16 | e->data.meta.data[1] << 8 | e->data.meta.data[2]);
            if (e->data.meta.type == MIDI_META_END_OF_TRACK)
            {
                if (--running <= 0)
                {
                    if (looping) OPL_SetCallback(5000, restart, NULL); else playing = false;
                }
                return;
            }
            break;
        default: break;
    }
    schedule(t);
}

// (each track's next event is timed by the tempo of the moment; a change of
// tempo moves the waiting ones)
static void schedule(int t)
{
    unsigned int n = MIDI_GetDeltaTime(track[t]);
    OPL_SetCallback((uint64_t) n * us_beat / MIDI_GetFileTimeDivision(song), track_event, (void *) t);
}

// which notes of which instruments the song plays.  Twice through: a loop goes
// on with the programs the end left
static void scan(void)
{
    static unsigned int due[TRACKS];
    byte program[16] = { 0 };
    set->patches = 0;
    for (int pass = 0; pass < 2; pass++)
    {
        int left = tracks;
        for (int t = 0; t < tracks; t++) { MIDI_RestartIterator(track[t]); due[t] = MIDI_GetDeltaTime(track[t]); }
        while (left)
        {
            int t = -1;
            midi_event_t *e;
            for (int i = 0; i < tracks; i++) if (due[i] != ~0u && (t < 0 || due[i] < due[t])) t = i;
            if (t < 0) break;
            MIDI_GetNextEvent(track[t], &e);
            if (e->event_type == MIDI_EVENT_META && e->data.meta.type == MIDI_META_END_OF_TRACK) { due[t] = ~0u; left--; continue; }
            if (e->event_type == MIDI_EVENT_PROGRAM_CHANGE) program[e->data.channel.channel] = e->data.channel.param1;
            if (e->event_type == MIDI_EVENT_NOTE_ON && e->data.channel.param2)
            {
                int ch = e->data.channel.channel, key = e->data.channel.param1, want = ch == 9 ? 128 + program[ch] : program[ch], i;
                if (ch == 9 && !inst[want]) want = 128;
                for (i = 0; i < set->patches && set->patch[i].key != want; i++) ;
                if (i == set->patches && i < PATCHES)
                {
                    memset(&set->patch[i], 0, sizeof(patch_t));
                    set->patch[i].key = want;
                    set->patches++;
                }
                if (i < PATCHES) set->patch[i].notes[key >> 5] |= 1u << (key & 31);
            }
            due[t] += MIDI_GetDeltaTime(track[t]);
        }
    }
}

// ------------------------------------------------------------ the music module
static void GM_StopSong(void)
{
    OPL_Lock();
    OPL_ClearCallbacks();
    playing = false;
    all_off();
    OPL_Unlock();
}

static void *GM_RegisterSong(void *data, int len)
{
    GM_StopSong();
    port_tick = gm_tick;
    song = MIDI_FromMemory(data, len);
    if (!song) return NULL;
    tracks = MIDI_NumTracks(song);
    for (int t = 0; t < tracks; t++) track[t] = MIDI_IterateTrack(song, t);
    scan();
    set->regions = set->waves = 0;
    for (int i = 0; i < set->patches; i++) read_patch(&set->patch[i]);
    if (!read_waves()) { set->patches = 0; ng_log("gm: the instruments can't be read"); }
    return song;
}
static void GM_UnRegisterSong(void *handle) { GM_StopSong(); }

static void GM_PlaySong(void *handle, boolean loop)
{
    if (!handle) return;
    GM_StopSong();
    OPL_Lock();
    for (int i = 0; i < 16; i++) chan_reset(&chan[i]);
    looping = loop;
    playing = true;
    OPL_SetPaused(0);
    restart(NULL);
    OPL_Unlock();
}

static void GM_PauseSong(void)
{
    OPL_Lock();
    all_off();
    OPL_SetPaused(1);
    OPL_Unlock();
}
static void GM_ResumeSong(void) { OPL_SetPaused(0); }
static boolean GM_MusicIsPlaying(void) { return playing; }
static void GM_SetMusicVolume(int v) { music_volume = v < 0 ? 0 : v > 127 ? 127 : v; }

static void GM_ShutdownMusic(void)
{
    GM_StopSong();
    port_tick = NULL;
    NG_TIMER = 0;
    ng_close(file);
}

static boolean GM_InitMusic(void)
{
    const char *name = ng_arg("gm", 0);
    if (!name) return false;
    if (!(arena = Z_TopMalloc(ARENA))) return false;
    set = (set_t *) arena;
    if (!open_dls(name))
    {
        ng_log("gm: not a file of instruments this can use; the AdLib instead");
        if (file >= 0) ng_close(file);
        Z_Free(arena);
        arena = NULL;
        return false;
    }
    for (int i = 0; i < 257; i++) e2[i] = (unsigned int) lrintf(65536 * exp2f(i / 256.0f));
    sq[0] = 65535;
    for (int i = 1; i < 128; i++) sq[i] = (unsigned short) lrintf(-8192 * log2f(i / 127.0f));
    // (left for a place; right for 127 less it: as loud together anywhere)
    for (int i = 0; i < 128; i++) panned[i] = i == 127 ? 65535 : (unsigned short) lrintf(-4096 * log2f(cosf(i * 1.5707963f / 127)));
    all_off();
    port_irq_start();
    port_tick = gm_tick;
    NG_TIMER = TICK_US;
    return true;
}

// a level has no room (z_zone.c): the memory goes back, and i_sound.c goes on
// with the AdLib
boolean gm_ready(void) { return arena != NULL; }
boolean gm_give_back(void)
{
    if (!arena) return false;
    GM_StopSong();
    Z_Free(arena);
    arena = NULL;
    lent = true;
    ng_log("gm: this level needs the instruments' memory; the AdLib plays");
    return true;
}
// the games' P_SetupLevel: a very large level has the memory from the start, as
// it would find it in pieces later
void gm_level(int lump)
{
    // about what each of a map's lumps makes in memory, in 1/8 of its size:
    // things, lines, sides, vertexes, segs, subsectors, nodes, sectors, reject, blockmap
    static const byte eighths[10] = { 120, 48, 7, 16, 22, 16, 15, 40, 8, 10 };
    unsigned int n = 0;
    if (!arena) return;
    for (int i = 0; i < 10 && lump + 1 + i < numlumps; i++) n += W_LumpLength(lump + 1 + i) * eighths[i] / 8;
    if (n > LARGE) gm_give_back();
}
void gm_take_again(void)            // the level before is gone
{
    if (!lent) return;
    arena = Z_TopMalloc(ARENA);
    set = (set_t *) arena;
    if (arena) { set->patches = 0; lent = false; }
}

static const snddevice_t gm_devices[] = { SNDDEVICE_ADLIB, SNDDEVICE_SB, SNDDEVICE_GENMIDI, SNDDEVICE_GUS };
const music_module_t music_gm_module =
{
    gm_devices, arrlen(gm_devices),
    GM_InitMusic, GM_ShutdownMusic, GM_SetMusicVolume, GM_PauseSong, GM_ResumeSong,
    GM_RegisterSong, GM_UnRegisterSong, GM_PlaySong, GM_StopSong, GM_MusicIsPlaying, NULL,
};
