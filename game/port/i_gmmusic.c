// NEXTDOSVAULT: General MIDI music, played with recordings of instruments from a
// SoundFont (.sf2) by the core's wavetable synth (next/wavetable.v).  The
// menu's argument gm= names the file; without it, or if it can't be used,
// i_sound.c goes on to the AdLib.
//
// A song's instruments are read when it is registered, into memory taken once
// at the start (ARENA): 16-bit recordings where they fit, the largest ones packed
// (pack.h), and then at 1/2 to 1/8 of their rate, where they don't.  The song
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
#include "pack.h"

extern void *Z_TopMalloc(int size);             // z_zone.c

#ifndef MAX
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#endif
#ifndef ARENA
#define ARENA    (256 * 1024)
#endif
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

typedef struct                      // times in cents: 1200 a doubling, 0 = 1 s
{
    short attack, hold, decay, release, sustain;
    short key_decay;                // ... for each 128 keys
} env_t;
typedef struct { short freq, delay, pitch; } lfo_t;
typedef struct
{
    byte lo, hi, unity, group;
    byte vlo, vhi, scale;           // velocities; cents a key
    byte wave;
    short fine, pan;
    int att;                        // 1/4096 of a halving
    unsigned int loop, end;         // loop: ~0 none (from read_waves on, as the synth wants them)
    unsigned int hist;              // the two samples before the loop, in a packed recording
    env_t eg1, eg2;
    lfo_t lfo[2];                   // the vibrato, which the wheel makes deeper, and the other
    short wheel_pitch, lfo_att, lfo_fc, eg2_pitch, eg2_fc;
    byte reverb, chorus;            // what the instrument adds, in 1/4
    short fc;                       // the low-pass filter, in cents above 8.2 Hz; 0: none
} region_t;
typedef struct { unsigned int at, n, bytes; int rate; int tune; byte form; } wave_t;
// what a recording can be made into, one after the other until all fit: how it is
// packed, and how often its rate is halved
#define FORMS 8
static const byte form_pack[FORMS] = { PACK_16, PACK_6, PACK_5, PACK_4, PACK_5, PACK_4, PACK_4, PACK_4 };
static const byte form_half[FORMS] = { 0, 0, 0, 0, 1, 1, 2, 3 };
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
    byte program, volume, expression, pan, wheel, sustain, rpn_lo, rpn_hi, range, reverb, chorus;
    short bend;
} chan_t;
typedef struct
{
    const region_t *r;              // 0: free
    byte ch, key, vel;
    byte stage, stage2;             // 0 attack, 1 decay, 2 release
    boolean held;                   // let go, but the pedal holds it
    boolean quick;
    unsigned int send;              // to the reverb and the chorus
    unsigned int began;
    int a, att, sus, da, dd, dr;    // the volume's envelope: up to 65536, then the attenuation
    int b, sus2, ba, bd, br;        // the pitch's: 0 .. 65536
    unsigned int lfo[2], lfo_inc[2];
    int lfo_wait[2], hold, hold2;
    int level;                      // as it was last worked out
} voice_t;

static int file = -1;
static unsigned int inst[256];      // where in the file: 128 programs, 128 drum kits
static unsigned int e2[257];        // 2^(i/256), 16.16
static unsigned short filter_k[162];            // the filter's number for each 75 cents from 1500
static unsigned short sq[128], panned[128];     // attenuations, 1/4096 of a halving
static byte *arena;
static set_t *set;
static boolean lent;                // the arena is in a level's hands
static chan_t chan[16];
static voice_t voice[VOICES];
static unsigned int age;
static int music_volume = 127;

extern int midi_once;              // midi_stream.c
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

// ------------------------------------------------------------ a SoundFont
enum { PHDR, PBAG, PMOD, PGEN, INST, IBAG, IMOD, IGEN, SHDR, SF_LISTS };
static const byte sf_size[SF_LISTS] = { 38, 4, 10, 4, 22, 4, 10, 4, 46 };
static struct { unsigned int at, n; } sf[SF_LISTS];
static unsigned int smpl, smpl_n;

// a record of a list, through a part of the list at a time (each list that is
// read has its own 4 KB of the scratch memory)
#define PART 4096
static unsigned int part_from[SF_LISTS], part_have[SF_LISTS];
static void parts_forget(void) { memset(part_have, 0, sizeof(part_have)); }
static const byte *record(int list, unsigned int i)
{
    static const byte place[SF_LISTS] = { 0, 1, 0, 2, 3, 4, 0, 5, 6 };
    static const byte none[46];
    byte *b = arena + ARENA - SCRATCH + place[list] * PART;
    unsigned int at = i * sf_size[list];
    if (i >= sf[list].n) return none;
    if (!part_have[list] || at < part_from[list] || at + sf_size[list] > part_from[list] + part_have[list])
    {
        unsigned int all = sf[list].n * sf_size[list] - at;
        if (all > PART) all = PART;
        part_have[list] = 0;
        if (ng_read(file, sf[list].at + at, b, all) != (int) all) return none;
        part_from[list] = at;
        part_have[list] = all;
    }
    return b + at - part_from[list];
}

static boolean open_file(const char *name)
{
    static const char names[SF_LISTS][5] = { "phdr", "pbag", "pmod", "pgen", "inst", "ibag", "imod", "igen", "shdr" };
    byte b[16];
    unsigned int at = 12, n, size;
    file = ng_open(name, NG_RD);
    if (file < 0) return false;
    size = ng_size(file);
    if (ng_read(file, 0, b, 12) != 12 || !is(b, "RIFF") || !is(b + 8, "sfbk")) return false;
    memset(sf, 0, sizeof(sf));
    smpl = 0;
    parts_forget();
    // (the lists sdta and pdta are gone into, the others passed over)
    for (; at + 8 <= size && ng_read(file, at, b, 12) >= 8; at += 8 + n + (n & 1))
    {
        n = le32(b + 4);
        if (is(b, "LIST") && (is(b + 8, "sdta") || is(b + 8, "pdta"))) { n = 4; continue; }
        if (n > size - at - 8) break;
        if (is(b, "smpl")) { smpl = at + 8; smpl_n = n / 2; }
        for (int i = 0; i < SF_LISTS; i++) if (is(b, names[i])) { sf[i].at = at + 8; sf[i].n = n / sf_size[i]; }
    }
    if (!smpl || !sf[PHDR].n || !sf[PBAG].n || !sf[PGEN].n || !sf[INST].n || !sf[IBAG].n || !sf[IGEN].n || !sf[SHDR].n) return false;
    memset(inst, 0, sizeof(inst));
    for (unsigned int i = 0; i + 1 < sf[PHDR].n; i++)
    {
        const byte *p = record(PHDR, i);
        unsigned int prog = le16(p + 20) & 127, bank = le16(p + 22);
        if (bank == 0) inst[prog] = i + 1;
        else if (bank == 128) inst[128 + prog] = i + 1;
    }
    return inst[0] && inst[128];
}

// what a zone says, over what is in g
#define GENS 61
enum { G_INST = 41, G_KEYS = 43, G_VELS = 44, G_SAMPLE = 53, G_MODES = 54, G_SCALE = 56, G_GROUP = 57, G_ROOT = 58 };
static void zone(int bags, int gens, unsigned int z, short *g)
{
    unsigned int i = le16(record(bags, z)), e = le16(record(bags, z + 1));
    for (; i < e; i++)
    {
        const byte *p = record(gens, i);
        if (le16(p) < GENS) g[le16(p)] = (short) le16(p + 2);
    }
}

static int within(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static int find_wave(unsigned int id);

static void sf_region(patch_t *pt, const short *g, const short *pg)
{
    #define V(i) (g[i] + pg[i])
    #define SHORT(v) ((short) within(v, -32000, 32000))
    region_t *r = &set->region[set->regions];
    const byte *s = record(SHDR, g[G_SAMPLE]);
    unsigned int start = le32(s + 20), end = le32(s + 24);
    boolean used = false;
    int wave;
    if (set->regions == REGIONS || (unsigned) g[G_SAMPLE] + 1 >= sf[SHDR].n || le16(s + 44) & 0x8000 || end <= start || end > smpl_n) return;
    memset(r, 0, sizeof(*r));
    r->lo = MAX(g[G_KEYS] & 255, pg[G_KEYS] & 255);
    r->hi = MIN(g[G_KEYS] >> 8 & 127, pg[G_KEYS] >> 8 & 127);
    r->vlo = MAX(g[G_VELS] & 255, pg[G_VELS] & 255);
    r->vhi = MIN(g[G_VELS] >> 8 & 127, pg[G_VELS] >> 8 & 127);
    for (int k = r->lo; k <= r->hi; k++) if (pt->notes[k >> 5] >> (k & 31) & 1) used = true;
    if (!used || r->vlo > r->vhi || (wave = find_wave(g[G_SAMPLE])) < 0) return;
    r->wave = wave;
    r->unity = g[G_ROOT] >= 0 ? g[G_ROOT] : s[40] < 128 ? s[40] : 60;
    r->scale = within(V(G_SCALE), 0, 255);
    r->fine = SHORT(V(51) * 100 + V(52) + (signed char) s[41]);
    r->group = g[G_GROUP];
    r->att = within(V(48), 0, 1440) * 27;           // (0.1 dB, of which the EMU chips and FluidSynth take 0.4)
    r->pan = SHORT(V(17));
    r->loop = ~0u;
    r->end = end - start + g[1] + g[12] * 32768;
    if (g[G_MODES] & 1)
    {
        r->loop = le32(s + 28) - start + g[2] + g[45] * 32768;
        r->end = le32(s + 32) - start + g[3] + g[50] * 32768;
    }
    if (r->end > end - start) r->end = end - start;
    r->eg1.attack = SHORT(V(34));
    r->eg1.hold = SHORT(V(35));
    r->eg1.decay = SHORT(V(36) + 60 * V(40));       // (the keys count from 60)
    r->eg1.key_decay = SHORT(V(40) * -128);
    r->eg1.sustain = 1000 - within(V(37), 0, 960) * 1000 / 960;
    r->eg1.release = SHORT(V(38));
    r->eg2.attack = SHORT(V(26));
    r->eg2.hold = SHORT(V(27));
    r->eg2.decay = SHORT(V(28) + 60 * V(32));
    r->eg2.key_decay = SHORT(V(32) * -128);
    r->eg2.sustain = 1000 - within(V(29), 0, 1000);
    r->eg2.release = SHORT(V(30));
    r->eg2_pitch = SHORT(V(7));
    r->eg2_fc = SHORT(V(11));
    r->lfo[0].delay = SHORT(V(23));
    r->lfo[0].freq = SHORT(V(24));
    r->lfo[0].pitch = SHORT(V(6));
    r->wheel_pitch = 50;
    r->lfo[1].delay = SHORT(V(21));
    r->lfo[1].freq = SHORT(V(22));
    r->lfo[1].pitch = SHORT(V(5));
    r->lfo_att = SHORT(V(13));
    r->lfo_fc = SHORT(V(10));
    r->reverb = (within(V(16), 0, 1000) + 125) / 250;
    r->chorus = (within(V(15), 0, 1000) + 125) / 250;
    r->fc = within(V(8), 1500, 13500);
    if (r->fc == 13500 && r->eg2_fc >= 0 && !r->lfo_fc) r->fc = 0;
    set->regions++;
    pt->count++;
}

// the zones of a preset that the song's notes need.  A preset's own numbers are
// added to its instruments'
static void read_sf_patch(patch_t *pt)
{
    static const byte times[] = { 21, 23, 25, 26, 27, 28, 30, 33, 34, 35, 36, 38 };
    static short pall[GENS], pg[GENS], iall[GENS], g[GENS];
    unsigned int q = inst[pt->key], z, ze;
    pt->first = set->regions;
    pt->count = 0;
    if (!q) q = inst[pt->key & 128];
    z = le16(record(PHDR, q - 1) + 24);
    ze = le16(record(PHDR, q) + 24);
    memset(pall, 0, sizeof(pall));
    pall[G_KEYS] = pall[G_VELS] = 0x7F00;
    for (unsigned int i = z; i < ze; i++)
    {
        unsigned int y, ye;
        memcpy(pg, pall, sizeof(pg));
        pg[G_INST] = -1;
        zone(PBAG, PGEN, i, pg);
        if (pg[G_INST] < 0) { if (i == z) memcpy(pall, pg, sizeof(pg)); continue; }
        y = le16(record(INST, pg[G_INST]) + 20);
        ye = le16(record(INST, pg[G_INST] + 1) + 20);
        memset(iall, 0, sizeof(iall));
        for (unsigned int k = 0; k < sizeof(times); k++) iall[times[k]] = -12000;
        iall[8] = 13500;
        iall[G_KEYS] = iall[G_VELS] = 0x7F00;
        iall[G_SCALE] = 100;
        iall[G_ROOT] = -1;
        for (unsigned int k = y; k < ye; k++)
        {
            memcpy(g, iall, sizeof(g));
            g[G_SAMPLE] = -1;
            zone(IBAG, IGEN, k, g);
            if (g[G_SAMPLE] >= 0) sf_region(pt, g, pg);
            else if (k == y) memcpy(iall, g, sizeof(g));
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

static unsigned int wave_bytes(const wave_t *w)
{
    int p = form_pack[w->form];
    return p ? ((w->n >> form_half[w->form]) + pack_count[p] - 1) / pack_count[p] * 4 : w->n * 2;
}

// every second sample, through a filter (what lies above the new rate's half
// would come back as hiss).  z: the six samples before
static int halve(short *d, int n, short *z)
{
    short x[6 + 64];
    int out = 0;
    for (int at = 0; at + 1 < n; at += 64)
    {
        int m = n - at < 64 ? n - at : 64;
        memcpy(x, z, 12);
        memcpy(x + 6, d + at, m * 2);
        for (int i = 0; i + 1 < m; i += 2)
        {
            int s = (16 * x[i + 3] + 9 * (x[i + 2] + x[i + 4]) - x[i] - x[i + 6] + 16) >> 5;
            d[out++] = s > 32767 ? 32767 : s < -32768 ? -32768 : s;
        }
        memcpy(z, x + m, 12);
    }
    return out;
}

// a packed recording, read and made
static boolean read_packed(int i, unsigned int data, byte *to, short *in)
{
    wave_t *w = &set->wave[i];
    int p = form_pack[w->form], half = form_half[w->form], count = pack_count[p], h[2] = { 0, 0 }, kept = 0;
    unsigned int *out = (unsigned int *) to, word = 0, words = wave_bytes(w) / 4, next = ~0u;
    short z[3][6];
    memset(z, 0, sizeof(z));
    for (int j = 0; j < set->regions; j++) if (set->region[j].wave == i)
    {
        // a loop begins at a word's start: both its ends move back as far
        region_t *r = &set->region[j];
        r->end >>= half;
        if (r->loop == ~0u) continue;
        r->loop >>= half;
        r->end -= r->loop % count;
        r->loop /= count;
        if (r->loop < next) next = r->loop;
    }
    for (unsigned int at = 0; word < words; )
    {
        int n = w->n - at < 1920 ? w->n - at : 1920, k = 0;
        if (n > 0 && ng_read(file, data + at * 2, in + kept, n * 2) != n * 2) return false;
        at += n;
        for (int q = 0; q < half; q++) n = halve(in + kept, n, z[q]);
        n += kept;
        for (; word < words && (n - k >= count || (at >= w->n && n > k)); k += count)
        {
            if (word == next)
            {
                next = ~0u;
                for (int j = 0; j < set->regions; j++) if (set->region[j].wave == i && set->region[j].loop != ~0u)
                {
                    region_t *r = &set->region[j];
                    if (r->loop == word) r->hist = (unsigned int) h[1] << 16 | (h[0] & 0xFFFF);
                    else if (r->loop > word && r->loop < next) next = r->loop;
                }
            }
            out[word++] = pack_word(in + k, n - k, p, h);
        }
        kept = n > k ? n - k : 0;
        for (int q = 0; q < kept; q++) in[q] = in[k + q];
        if (at >= w->n && !kept) break;
    }
    while (word < words) out[word++] = 0;
    for (int j = 0; j < set->regions; j++) if (set->region[j].wave == i)
    {
        region_t *r = &set->region[j];
        unsigned int e = MAX(r->end, 1) - 1;
        r->end = e / count << 3 | e % count;
        if (r->loop != ~0u) r->loop <<= 3;
    }
    w->tune -= 4096 * half;
    return true;
}

// the recordings' places in the file, then how each fits, then the recordings
static boolean read_waves(void)
{
    unsigned int room = ARENA - ((sizeof(set_t) + 3) & ~3u), total = 0, where, whole = 0;
    static unsigned int data[WAVES];
    int packed = 0, halves = 0;
    static byte most[WAVES];            // the last form a short loop stays in tune in
    for (int i = 0; i < set->waves; i++)
    {
        wave_t *w = &set->wave[i];
        unsigned int need = 0;
        const byte *s;
        w->form = 0;
        w->n = 0;
        s = record(SHDR, set->wave_id[i]);
        w->rate = within(le32(s + 36), 400, 96000);
        w->n = le32(s + 24) - le32(s + 20);
        data[i] = smpl + le32(s + 20) * 2;
        // (nothing past a loop's end is ever heard)
        for (int j = 0; j < set->regions; j++) if (set->region[j].wave == i)
        {
            region_t *r = &set->region[j];
            if (r->end > w->n) r->end = w->n;
            if (r->loop != ~0u && r->loop + 2 > r->end) r->loop = ~0u;
            if (r->end > need) need = r->end;
        }
        w->n = need;
        most[i] = 3;                    // (how often it can be halved, then the form)
        for (int j = 0; j < set->regions; j++) if (set->region[j].wave == i && set->region[j].loop != ~0u)
        {
            unsigned int l = set->region[j].end - set->region[j].loop;
            while (most[i] && ((l & ((1 << most[i]) - 1)) * 1000 > l || l >> most[i] < 8)) most[i]--;
        }
        most[i] = most[i] ? most[i] + 4 : 3;
        if (w->n) w->tune = (int) lrintf(4096 * log2f(w->rate / 48000.0f));
        total += (wave_bytes(w) + 3) & ~3u;
    }
    whole = total;
    while (total > room - 4096)                         // (4 KB to read through)
    {
        // the largest packed; when all are, the largest into fewer bits; then those that are large and
        // have a high rate lose half of it
        int big = -1;
        uint64_t best = 0;
        for (int any = 0; any < 2 && big < 0; any++) for (int i = 0; i < set->waves; i++)
        {
            const wave_t *w = &set->wave[i];
            uint64_t s = (uint64_t) wave_bytes(w) * (w->rate >> form_half[w->form]);
            if (w->form < PACK_4) s = (uint64_t) wave_bytes(w) << 41;
            if (w->form < (any ? FORMS - 1 : most[i]) && s > best) { big = i; best = s; }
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
        if (w->form == PACK_16)
        {
            if (ng_read(file, data[i], arena + where, w->n * 2) != (int) w->n * 2) return false;
            for (int j = 0; j < set->regions; j++) if (set->region[j].wave == i && set->region[j].end) set->region[j].end--;
        }
        else if (!read_packed(i, data[i], arena + where, in)) return false;
        if (w->form) packed++;
        if (form_half[w->form]) halves++;
        where += (wave_bytes(w) + 3) & ~3u;
    }
    {
        char s[96];
        M_snprintf(s, sizeof(s), "gm: %d instruments, %d zones, %d recordings, %u KB of %u (%d packed, %d halved)",
                   set->patches, set->regions, set->waves, total >> 10, whole >> 10, packed, halves);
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
    int tri[2] = { 0, 0 }, pitch, att, pan, depth;
    unsigned int g;
    for (int i = 0; i < 2; i++) if (!o->lfo_wait[i])
    {
        int t = (int) (o->lfo[i] >> 7 & 511) - 256;
        tri[i] = (t < 0 ? -t : t) - 128;
    }
    depth = r->lfo[0].pitch + r->wheel_pitch * c->wheel / 127;
    pitch = (o->key - r->unity) * r->scale + r->fine + c->bend * c->range * 100 / 8192;
    pitch = cents(pitch) + ((cents(depth) * tri[0] + cents(r->lfo[1].pitch) * tri[1]) >> 7) + (cents(r->eg2_pitch) * (o->b >> 8) >> 8);
    g = ex2(pitch + set->wave[r->wave].tune);
    NG_WT(v, NG_WT_STEP) = g > 0x7FFFF ? 0x7FFFF : g;
    if (r->fc)
    {
        int f = r->fc + (r->eg2_fc * (o->b >> 8) >> 8) + (r->lfo_fc * tri[1] >> 7);
        f = within(f - 1500, 0, 12000) * 256 / 75;
        NG_WT(v, NG_WT_FILTER) = o->send | (filter_k[f >> 8] + ((filter_k[(f >> 8) + 1] - filter_k[f >> 8]) * (f & 255) >> 8));
    }
    att = MASTER + r->att + sq[o->vel] + sq[c->volume] + sq[c->expression] + sq[music_volume]
        + (o->att >> 4) - r->lfo_att * tri[1] * 68 / 128;          // (1/10 dB is 68)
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

static int ticks(int tc) { return tc <= -20000 ? 0 : ex2(cents(tc)) / (65536 / TICKS); }

static void region_on(const region_t *r, int ch, int key, int vel);
static void note_on(int ch, int key, int vel)
{
    int want = ch == 9 ? 128 + chan[ch].program : chan[ch].program, v;
    const patch_t *p = NULL;
    const region_t *r[8];
    int n = 0;
    if (ch == 9 && !inst[want]) want = 128;
    for (int i = 0; i < set->patches; i++) if (set->patch[i].key == want) p = &set->patch[i];
    if (!p) return;
    for (int i = 0; i < p->count && n < 8; i++)      // (a note may be several at once)
    {
        const region_t *q = &set->region[p->first + i];
        if (key >= q->lo && key <= q->hi && vel >= q->vlo && vel <= q->vhi && set->wave[q->wave].n) r[n++] = q;
    }
    for (v = 0; n && v < VOICES; v++) if (voice[v].r && voice[v].ch == ch && !voice[v].quick)
    {
        boolean quick = false;
        for (int i = 0; i < n; i++) if (r[i]->group && voice[v].r->group == r[i]->group) quick = true;
        if (quick) voice_release(v, true);
        else if (voice[v].key == key && voice[v].stage != 2) voice_release(v, false);
    }
    for (int i = 0; i < n; i++) region_on(r[i], ch, key, vel);
}

// how much of a note goes to the reverb and the chorus (next/fx.v): what the song
// says; where it says nothing, little of the low ones, and the chorus for what is
// seldom heard without: electric pianos, organs, guitars, strings, choirs, pads
static unsigned int sends(const region_t *r, int ch, int key)
{
    const chan_t *c = &chan[ch];
    int p = c->program, e = c->reverb, h = c->chorus;
    e = !e ? 0 : e < 24 ? 1 : e < 88 ? 2 : 3;
    if (e > 1 && (ch == 9 ? key <= 36 : p >= 32 && p < 40)) e = 1;
    if (h == 255) h = ch == 9 ? 0 : p == 4 || p == 5 || (p >= 24 && p < 29) || (p >= 48 && p < 55) || (p >= 88 && p < 96) ? 2
        : (p >= 16 && p < 24) || p == 29 || p == 30 || (p >= 80 && p < 88) ? 1 : 0;
    else h = !h ? 0 : h < 24 ? 1 : h < 88 ? 2 : 3;
    return NG_WT_REVERB(MIN(e + r->reverb / 2, 3)) | NG_WT_CHORUS(MIN(h + r->chorus / 2, 3));
}

static void region_on(const region_t *r, int ch, int key, int vel)
{
    const wave_t *w;
    voice_t *o;
    int v = voice_find();
    o = &voice[v];
    w = &set->wave[r->wave];
    NG_WT(v, NG_WT_ON) = 0;
    memset(o, 0, sizeof(*o));
    o->r = r;
    o->ch = ch;
    o->key = key;
    o->vel = vel;
    o->began = age;
    o->da = per_tick(65536, r->eg1.attack);
    o->dd = per_tick(SILENT, r->eg1.decay + r->eg1.key_decay * key / 128);
    o->dr = per_tick(SILENT, r->eg1.release);
    o->sus = (1000 - r->eg1.sustain) * (SILENT / 1000);
    o->hold = ticks(r->eg1.hold);
    if (r->eg2_pitch || r->eg2_fc)
    {
        o->hold2 = ticks(r->eg2.hold);
        o->ba = per_tick(65536, r->eg2.attack);
        o->bd = per_tick(65536, r->eg2.decay + r->eg2.key_decay * key / 128);
        o->br = per_tick(65536, r->eg2.release);
        o->sus2 = r->eg2.sustain * 65;
        if (o->ba >= 65536) { o->b = 65536; o->stage2 = 1; }
    }
    for (int i = 0; i < 2; i++)
    {
        o->lfo[i] = 384 << 7;                               // (its middle, rising)
        o->lfo_inc[i] = (uint64_t) 3827 * ex2(cents(r->lfo[i].freq)) >> 16;
        o->lfo_wait[i] = ticks(r->lfo[i].delay);
    }
    o->a = o->da >= 65536 ? 65536 : o->da;                  // (a short attack: at once)
    if (o->a >= 65536) o->stage = 1;
    NG_WT(v, NG_WT_BASE) = w->at | NG_WT_PACKED(form_pack[w->form]);
    NG_WT(v, NG_WT_END) = r->end;
    NG_WT(v, NG_WT_LOOP) = r->loop == ~0u ? 0 : r->loop | NG_WT_LOOPED;
    if (w->form) NG_WT(v, NG_WT_HIST) = r->hist;
    o->send = sends(r, ch, key);
    if (!r->fc) NG_WT(v, NG_WT_FILTER) = o->send;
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
                case 1: if (o->hold) o->hold--; else if (o->att < o->sus && (o->att += o->dd) > o->sus) o->att = o->sus; break;
                case 2: o->att += o->dr; break;
            }
            if (o->att >= SILENT) { voice_off(v); continue; }
            if (o->r->eg2_pitch || o->r->eg2_fc) switch (o->stage2)
            {
                case 0: if ((o->b += o->ba) >= 65536) { o->b = 65536; o->stage2 = 1; } break;
                case 1: if (o->hold2) o->hold2--; else if (o->b > o->sus2 && (o->b -= o->bd) < o->sus2) o->b = o->sus2; break;
                case 2: if ((o->b -= o->br) < 0) o->b = 0; break;
            }
            for (int i = 0; i < 2; i++) if (o->lfo_wait[i]) o->lfo_wait[i]--; else o->lfo[i] += o->lfo_inc[i];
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
    c->reverb = 40;
    c->chorus = 255;                // (not said)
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
        case 91: c->reverb = b; break;
        case 93: c->chorus = b; break;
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
    midi_once = 1;
    for (int t = 0; t < tracks; t++) track[t] = MIDI_IterateTrack(song, t);
    scan();
    midi_once = 0;
    set->regions = set->waves = 0;
    parts_forget();
    for (int i = 0; i < set->patches; i++) read_sf_patch(&set->patch[i]);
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
    if (!open_file(name))
    {
        ng_log("gm: not a SoundFont this can use; the AdLib instead");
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
    // two one-pole steps that are 3 dB down together at the frequency
    for (int i = 0; i < 162; i++)
    {
        const float a = 0.41421356f;
        float s = sinf(3.1415927f / 48000 * 8.1757989f * exp2f((1500 + (i > 160 ? 160 : i) * 75) / 1200.0f)), e = 2 * s * s;
        filter_k[i] = (unsigned short) lrintf(65536 * (sqrtf(e * (2 * a + e)) - e) / a);
    }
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

// ------------------------------------------------------------ for a game that
// has a sequencer of its own (themepark/next_music.c): the instruments a song
// wants, then its events, from the timer's interrupt
boolean gm_start(void) { return GM_InitMusic(); }
void gm_silence(void)
{
    OPL_Lock();
    all_off();
    for (int i = 0; i < 16; i++) chan_reset(&chan[i]);
    OPL_Unlock();
}
// key: the program, 128 + the kit for drums; notes: a bit for each key played
void gm_wanted(int first, int key, const unsigned int notes[4])
{
    patch_t *p;
    if (first) { gm_silence(); set->patches = 0; }
    if (key >= 128 && !inst[key]) key = 128;
    for (int i = 0; i < set->patches; i++) if (set->patch[i].key == key)
    {
        for (int k = 0; k < 4; k++) set->patch[i].notes[k] |= notes[k];
        return;
    }
    if (set->patches >= PATCHES) return;
    p = &set->patch[set->patches++];
    memset(p, 0, sizeof(*p));
    p->key = key;
    memcpy(p->notes, notes, sizeof(p->notes));
}
void gm_load(void)
{
    set->regions = set->waves = 0;
    parts_forget();
    for (int i = 0; i < set->patches; i++) read_sf_patch(&set->patch[i]);
    if (!read_waves()) { set->patches = 0; ng_log("gm: the instruments can't be read"); }
}
void gm_event(int status, int a, int b)
{
    int ch = status & 15;
    switch (status >> 4)
    {
        case 9: if (b) { note_on(ch, a, b); break; }            // else as a note off
        case 8: note_off(ch, a); break;
        case 11: controller(ch, a, b); break;
        case 12: chan[ch].program = a; break;
        case 14: chan[ch].bend = (b << 7 | a) - 8192; break;
    }
}
