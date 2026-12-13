/* NEXTDOSVAULT: Theme Park's music and sounds, what music.c is in OpenTP.
   The songs are HMI's HMP files in MUSICb-0.DAT, played on the AdLib with the
   game's own INST.BNK and DRUM.BNK; with a SoundFont named in the core's menu
   the General MIDI ones of MUSICb-2.DAT, on the wavetable synth
   (port/i_gmmusic.c).  The sounds are SNDSb-0.DAT, 8 bits at 11 kHz.
   b: 0 the game's, 1 the intro's.
   GPL-3.0 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "next_tp.h"
#include "music.h"
#include "../port/port.h"
#include "unhiss.h"
void OPL_InitRegisters(int opl3);
void *Z_TopMalloc(int size) { return malloc(size); }
int  gm_start(void);
void gm_silence(void);
void gm_wanted(int first, int key, const unsigned int notes[4]);
void gm_load(void);
void gm_event(int status, int a, int b);

typedef struct { uint8_t *dat; uint32_t len; int n; struct { uint32_t off, len; } e[64]; } Archive;
struct Music { char dir[220]; int bank, mode, gm, song, laps, vol, sfx, tempo, ready; Archive mus, snd; };
static Music M;

static uint32_t rd32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

/* ------------------------------------------------------------ files */
/* a table has 32 bytes an entry: name[18], place, ?, length, 0x5A; the first is empty */
static void archive(Archive *a, const char *what, int bank, int var)
{
    static uint8_t t[64 * 32];
    char p[260]; FILE *f; uint32_t end = 0;
    a->n = 0;
    snprintf(p, sizeof p, "%s/%s%d-%d.TAB", M.dir, what, bank, var);
    if (!(f = fopen(p, "rb"))) return;
    int n = fread(t, 32, 64, f); fclose(f);
    for (int i = 0; i < n; i++) { a->e[i].off = rd32(t + i * 32 + 18); a->e[i].len = i ? rd32(t + i * 32 + 26) : 0; }
    snprintf(p, sizeof p, "%s/%s%d-%d.DAT", M.dir, what, bank, var);
    if (!(f = fopen(p, "rb"))) return;
    fseek(f, 0, SEEK_END); end = ftell(f); fseek(f, 0, SEEK_SET);
    if (end > a->len) { free(a->dat); a->dat = malloc(end); a->len = a->dat ? end : 0; }
    if (!a->dat || fread(a->dat, 1, end, f) != end) { fclose(f); return; }
    fclose(f);
    for (int i = 0; i < n; i++) if (a->e[i].off > end || a->e[i].len > end - a->e[i].off) a->e[i].len = 0;
    a->n = n;
}

/* ------------------------------------------------------------ the AdLib
   An instrument in the BNK files is 30 bytes: 2, then 13 for each operator (ksl,
   multiple, feedback, attack, sustain, held, decay, release, level, tremolo,
   vibrato, scaled rates, additive), then the two waves.  A drum's fixed note is
   in the table of names */
typedef struct { uint8_t r20[2], r40[2], r60[2], r80[2], re0[2], rc0, note; } Timbre;
static Timbre timbre[256];                              /* 128 on: the drums */
static uint16_t fnum[32][12];
static uint8_t quiet[128];                              /* a level of 0 .. 127, in the chip's 3/4 dB down */
static const uint8_t op[9] = { 0, 1, 2, 8, 9, 10, 16, 17, 18 };
static struct { int8_t ch; uint8_t key, vel; int16_t timbre; uint16_t pitch; uint32_t since; } voice[9];
static struct { uint8_t prog, vol, expr; int16_t bend; } chan[16];
static uint32_t count;

static void bank(const char *name, Timbre *to, int drums)
{
    static uint8_t b[5404]; char p[260];
    snprintf(p, sizeof p, "%s/%s", M.dir, name);
    FILE *f = fopen(p, "rb"); if (!f) return;
    uint32_t n = fread(b, 1, sizeof b, f); fclose(f);
    if (n < 28 || memcmp(b + 2, "ADLIB-", 6)) return;
    uint32_t cnt = b[10] | b[11] << 8, names = rd32(b + 12), data = rd32(b + 16);
    for (uint32_t i = 0; i < cnt && i < 128 && names + i * 12 + 12 <= n; i++) {
        const uint8_t *r = b + names + i * 12, *d = b + data + (r[0] | r[1] << 8) * 30;
        if (d + 30 > b + n || d < b) continue;
        for (int o = 0; o < 2; o++) {
            const uint8_t *q = d + 2 + o * 13;
            to[i].r20[o] = (q[9] & 1) << 7 | (q[10] & 1) << 6 | (q[5] & 1) << 5 | (q[11] & 1) << 4 | (q[1] & 15);
            to[i].r40[o] = (q[0] & 3) << 6 | (q[8] & 63);
            to[i].r60[o] = q[3] << 4 | (q[6] & 15);
            to[i].r80[o] = q[4] << 4 | (q[7] & 15);
            to[i].re0[o] = d[28 + o] & 3;
        }
        to[i].rc0 = (d[2 + 2] & 7) << 1 | (d[2 + 12] & 1);
        to[i].note = drums ? r[2] : 0;
    }
}

static void fm_volume(int v)
{
    const Timbre *t = &timbre[voice[v].timbre]; int c = voice[v].ch;
    int down = quiet[voice[v].vel] + quiet[chan[c].vol] + quiet[chan[c].expr];
    for (int o = t->rc0 & 1 ? 0 : 1; o < 2; o++) {
        int l = (t->r40[o] & 63) + down;
        ng_opl(0x40 + op[v] + o * 3, (t->r40[o] & 0xC0) | (l > 63 ? 63 : l));
    }
}
static void fm_pitch(int v, int on)
{
    int c = voice[v].ch, note = voice[v].key, b = chan[c].bend >> 7;      /* 1/32 of a half tone: 2 half tones are 8192 */
    if (c == 9) { if (timbre[voice[v].timbre].note) note = timbre[voice[v].timbre].note; }
    note += (b >> 5) - 12;
    note = note < 0 ? 0 : note > 95 ? 95 : note;
    voice[v].pitch = note / 12 << 10 | fnum[b & 31][note % 12];
    ng_opl(0xA0 + v, voice[v].pitch & 255);
    ng_opl(0xB0 + v, voice[v].pitch >> 8 | on);
}
static void fm_off(int v)
{
    ng_opl(0xB0 + v, voice[v].pitch >> 8);
    voice[v].ch = -1; voice[v].since = ++count;
}
static void fm_on(int c, int key, int vel)
{
    int n = c == 9 ? 128 + key : chan[c].prog, best = -1;
    const Timbre *t = &timbre[n];
    for (int v = 0; v < 9; v++) if (voice[v].ch < 0 && (best < 0 || voice[v].since < voice[best].since)) best = v;
    if (best < 0) {
        for (int v = 0; v < 9; v++) if (best < 0 || voice[v].since < voice[best].since) best = v;
        fm_off(best);
    }
    int v = best;
    if (voice[v].timbre != n) {
        voice[v].timbre = n;
        for (int o = 0; o < 2; o++) {
            int at = op[v] + o * 3;
            ng_opl(0x40 + at, 63);
            ng_opl(0x80 + at, 0xFF);                    /* (what still dies away ends) */
            ng_opl(0x20 + at, t->r20[o]);
            ng_opl(0x60 + at, t->r60[o]);
            ng_opl(0x80 + at, t->r80[o]);
            ng_opl(0xE0 + at, t->re0[o]);
            if (!o) ng_opl(0x40 + at, t->r40[0]);
        }
        ng_opl(0xC0 + v, t->rc0);
    }
    voice[v].ch = c; voice[v].key = key; voice[v].vel = vel; voice[v].since = ++count;
    fm_volume(v);
    fm_pitch(v, 0x20);
}
static void fm_event(int st, int a, int b)
{
    int c = st & 15;
    switch (st >> 4) {
    case 9: if (b) { fm_on(c, a, b); break; }           /* else as a note's end */
    case 8: {
        int best = -1;
        for (int v = 0; v < 9; v++) if (voice[v].ch == c && voice[v].key == a && (best < 0 || voice[v].since < voice[best].since)) best = v;
        if (best >= 0) fm_off(best);
        break;
    }
    case 11:
        if (a == 7) chan[c].vol = b; else if (a == 11) chan[c].expr = b;
        else if (a == 120 || a == 123) { for (int v = 0; v < 9; v++) if (voice[v].ch == c) fm_off(v); break; }
        else break;
        for (int v = 0; v < 9; v++) if (voice[v].ch == c) fm_volume(v);
        break;
    case 12: chan[c].prog = a; break;
    case 14:
        chan[c].bend = (b << 7 | a) - 8192;
        for (int v = 0; v < 9; v++) if (voice[v].ch == c) fm_pitch(v, 0x20);
        break;
    }
}
static void fm_start(void)
{
    static const uint16_t base[12] = { 0x157, 0x16B, 0x181, 0x198, 0x1B0, 0x1CA, 0x1E5, 0x202, 0x220, 0x241, 0x263, 0x287 };
    for (int d = 0; d < 32; d++) for (int n = 0; n < 12; n++)
        fnum[d][n] = base[n] + (((n < 11 ? base[n + 1] : base[0] * 2) - base[n]) * d >> 5);
    quiet[0] = 63;
    for (int i = 1; i < 128; i++) { int q = (int)(-26.6667f * log10f(i / 127.0f) + 0.5f); quiet[i] = q > 63 ? 63 : q; }
    bank("INST.BNK", timbre, 0);
    bank("DRUM.BNK", timbre + 128, 1);
    for (int v = 0; v < 9; v++) { voice[v].ch = voice[v].timbre = -1; voice[v].since = v; }
    count = 9;
    OPL_InitRegisters(0);
    ng_opl(0xBD, 0);
}

/* ------------------------------------------------------------ a song
   "HMIMIDIP": the number of tracks at 0x30, the steps a second at 0x38, the
   tracks from 0x308, each number, length, ? and then the events.  A time is 7
   bits a byte, the lowest first, and the last byte has bit 7 */
#define TRACKS 16
typedef struct { const uint8_t *p, *end; uint32_t due; uint8_t run; } Track;
static Track track[TRACKS];
static int tracks, left, rate;
static uint32_t now, part, pause_ms;                    /* steps; 1/14000 of one */
static volatile int playing;
static uint8_t cc7[16];
static int worn, worn_cnt, worn_bend, worn_step;

static void wait(Track *t)
{
    uint32_t d = 0; int sh = 0;
    while (t->p < t->end) { uint8_t b = *t->p++; d |= (uint32_t)(b & 127) << sh; sh += 7; if (b & 128) break; }
    t->due += d;
}
/* the next event: its status (0: the track's end) */
static int event(Track *t, int *a, int *b)
{
    for (;;) {
        if (t->p + 2 > t->end) return 0;
        int st = *t->p;
        if (st & 128) { t->p++; if (st < 0xF0) t->run = st; } else st = t->run;
        if (st < 0x80) return 0;
        if (st >= 0xF0) {
            if (st == 0xFF && *t->p++ == 0x2F) return 0;
            uint32_t n = 0; while (t->p < t->end) { uint8_t x = *t->p++; n = n << 7 | (x & 127); if (!(x & 128)) break; }
            if (n > (uint32_t)(t->end - t->p)) return 0;
            t->p += n; wait(t);
            continue;                                   /* (the files have none of these) */
        }
        *a = *t->p++ & 127;
        *b = (st & 0xE0) == 0xC0 ? 0 : *t->p++ & 127;
        return st;
    }
}
static int rewind_song(int n)
{
    const uint8_t *h = M.mus.dat + M.mus.e[n].off; uint32_t len = M.mus.e[n].len, at = 0x308;
    tracks = 0;
    if (n >= M.mus.n || len < 0x308 || memcmp(h, "HMIMIDIP", 8)) return 0;
    rate = rd32(h + 0x38); if (rate < 20 || rate > 1000) rate = 120;
    for (uint32_t k = rd32(h + 0x30); k && tracks < TRACKS && at + 12 <= len; k--) {
        uint32_t n = rd32(h + at + 4);
        if (n < 12 || n > len - at) break;
        Track *t = &track[tracks++];
        t->p = h + at + 12; t->end = h + at + n; t->due = 0; t->run = 0;
        wait(t);
        at += n;
    }
    left = tracks; now = part = 0;
    return tracks;
}
static void send(int st, int a, int b)
{
    if ((st & 0xF0) == 0xB0 && a == 7) { cc7[st & 15] = b; b = b * M.vol >> 7; if (M.gm) b = b * 112 >> 7; }
    if (M.gm) gm_event(st, a, b); else fm_event(st, a, b);
}
static void step(void)
{
    int a, b, st;
    for (int i = 0; i < tracks; i++) {
        Track *t = &track[i];
        while (t->p && t->due <= now) {
            if ((st = event(t, &a, &b))) { send(st, a, b); wait(t); }
            else { t->p = 0; left--; }
        }
    }
    now++;
    if (left > 0) return;
    M.laps++;
    /* the rides' songs go round; a fanfare, an ending ... are for once */
    if (M.song > 0x11) { playing = 0; M.song = 0; } else if (!rewind_song(M.song)) playing = 0;
}
void opl_tick(void);
void tp_music_irq(void)                                 /* 140 times a second */
{
    if (playing) for (part += rate * M.tempo; playing && part >= 14000; part -= 14000) step();
    opl_tick();
}
void port_irq_start(void) { tp_irq_start(); }

static void silence(void)
{
    uint32_t s = irq_off();
    playing = 0;
    if (M.gm) gm_silence(); else for (int v = 0; v < 9; v++) if (voice[v].ch >= 0) fm_off(v);
    for (int c = 0; c < 16; c++) { chan[c].vol = cc7[c] = 100; chan[c].expr = 127; chan[c].bend = 0; }
    worn = 0;
    irq_back(s);
}
/* which instruments a song plays, and their notes: all of the tracks are read
   side by side, as a program is the channel's, not the track's */
static void wanted(void)
{
    static unsigned int notes[32][4]; static uint8_t key[32]; uint8_t prog[16] = { 0 };
    int n = 0, a, b, st;
    memset(notes, 0, sizeof notes);
    while (left > 0) {
        Track *t = 0;
        for (int i = 0; i < tracks; i++) if (track[i].p && (!t || track[i].due < t->due)) t = &track[i];
        if (!t) break;
        if (!(st = event(t, &a, &b))) { t->p = 0; left--; continue; }
        if (st >> 4 == 12) prog[st & 15] = a;
        if (st >> 4 == 9 && b) {
            int k = prog[st & 15] + ((st & 15) == 9 ? 128 : 0), i;
            for (i = 0; i < n && key[i] != k; i++) ;
            if (i == n && n < 32) key[n++] = k;
            if (i < 32) notes[i][a >> 5] |= 1u << (a & 31);
        }
        wait(t);
    }
    for (int i = 0; i < n; i++) gm_wanted(!i, key[i], notes[i]);
    if (n) gm_load();
}
static void start(void)                                 /* (not while the timer may) */
{
    static int loaded = -1;
    M.ready = 1;
    if (!rewind_song(M.song)) return;
    if (M.gm && loaded != M.bank * 256 + M.song) { loaded = M.bank * 256 + M.song; wanted(); rewind_song(M.song); }
    for (int c = 0; c < 16; c++) send(0xB0 | c, 7, 100);
    playing = 1;
}

Music *music_new(const char *datadir)
{
    snprintf(M.dir, sizeof M.dir, "%s", datadir);
    M.mode = MUSIC_FM; M.vol = 127; M.sfx = 1; M.tempo = 100;
    M.gm = gm_start();                                  /* (the instruments' memory is taken while there is some) */
    if (!M.gm) fm_start();
    archive(&M.mus, "MUSIC", 0, M.gm ? 2 : 0);
    archive(&M.snd, "SNDS", 0, 0);
    ng_pcm_rate(22050);
    tp_irq_start();
    NG_PCM_LOW = 704;                                   /* kept waiting: 32 ms */
    NG_TIMER = TICK_US;
    silence();
    return &M;
}
void music_stop(Music *m) { if (!m->song) return; silence(); m->song = 0; }
void music_play(Music *m, int song)
{
    if (song == m->song) return;
    silence();
    m->song = song; m->tempo = 100; m->laps = 0; m->ready = 0; pause_ms = NG_MS;
    /* a ride's instruments are read from the card: not for one that only goes by */
    if (m->mode != MUSIC_OFF && song && !(m->gm && !m->bank && song <= 0x11)) start();
}
void music_update(Music *m, int ms)
{
    if (m->song && !m->ready && m->mode != MUSIC_OFF && NG_MS - pause_ms >= 400) start();
}
void music_tempo(Music *m, int tempo) { if (tempo > 0) m->tempo = tempo > 400 ? 400 : tempo; }
static void bend(int v) { uint32_t s = irq_off(); for (int c = 1; c < 9; c++) send(0xE0 | c, v & 127, v >> 7 & 127); irq_back(s); }
void music_worn(Music *m, int w)
{
    if (!m->song || !playing) return;
    if (!w) { if (worn) bend(0x2000); worn = 0; return; }
    if (!worn) { worn = 1; worn_bend = 0x2000; worn_cnt = 0; worn_step = -500; }
    if (++worn_cnt > 49) {
        worn_cnt = 0; worn_bend += worn_step;
        if (worn_bend > 11999 || worn_bend < 501) worn_step = -worn_step;
        bend(worn_bend);
    }
}
int  music_song(const Music *m) { return m->song; }
int  music_laps(const Music *m) { return m->laps; }
void music_set_volume(Music *m, int v)
{
    uint32_t s = irq_off();
    m->vol = v < 0 ? 0 : v > 127 ? 127 : v;
    if (playing) for (int c = 0; c < 16; c++) send(0xB0 | c, 7, cc7[c]);
    irq_back(s);
}
int  music_volume(const Music *m) { return m->vol; }
int  music_mode(const Music *m) { return m->mode; }
void music_set_mode(Music *m, int mode)
{
    if (mode == m->mode) return;
    silence();
    m->mode = mode;
    if (mode != MUSIC_OFF && m->song) start();
}

/* ------------------------------------------------------------ sounds */
#define CHANNELS 12
#define CHUNK    128                                    /* samples a turn */
typedef struct { const uint8_t *p; uint32_t pos, end; int id, loop, vol, target, gain; unhiss_t h; } Chan;
static Chan sc[CHANNELS];

void tp_mixer_irq(void)
{
    static int32_t mix[CHUNK]; static int one[CHUNK];
    int any = 0;
    for (int c = 0; c < CHANNELS; c++) {
        Chan *v = &sc[c];
        if (!v->id) continue;
        if (v->vol != v->target) {                      /* 0 to full in half a second */
            int d = v->target - v->vol;
            v->vol += d > 3 ? 3 : d < -3 ? -3 : d;
            if (v->vol <= 0 && v->target <= 0) { v->id = 0; continue; }
        }
        if (!any) memset(mix, 0, sizeof mix);
        any = 1;
        uint32_t pos = v->pos, end = v->end; const uint8_t *p = v->p; int n = 0, lo = 1 << 20, hi = -(1 << 20);
        while (n < CHUNK) {
            for (; n < CHUNK && pos < end; pos++) {     /* 11025 to 22050: each, and one between it and the next */
                int s = (pos & 1 ? p[pos >> 1] + p[(pos >> 1) + 1] - 256 : 2 * p[pos >> 1] - 256) << 5;
                if (s < lo) lo = s;
                if (s > hi) hi = s;
                one[n++] = s;
            }
            if (pos < end) break;
            if (!v->loop) break;
            pos = 0;
        }
        unhiss(one, n, &v->h, 40);                  /* (between samples there is a straight line here: fewer bends) */
        /* what moves by three steps of 8 bits or less is the recording's own hiss: down to
           nothing, over a turn; nine steps and more are as they come (as duke/next_fx.c) */
        int to = (hi - lo - 3 * 64) * 4096 / (6 * 64), g = v->gain, dg, l = v->vol;
        to = to < 0 ? 0 : to > 4096 ? 4096 : to;
        dg = to > g ? (to - g + 31) >> 5 : -((g - to) >> 7);
        if (g == 4096 && !dg) for (int i = 0; i < n; i++) mix[i] += one[i] * l;
        else if (g | to) for (int i = 0; i < n; i++) {
            mix[i] += (one[i] * g >> 12) * l;
            g += dg;
            if (dg > 0 && g > to) g = to;
        }
        v->gain = dg > 0 ? g : to;
        v->pos = pos;
        if (pos >= end) v->id = 0;
    }
    if (any) for (int i = 0; i < CHUNK; i++) {
        int l = mix[i] >> 7;
        if (l > 32767) l = 32767; else if (l < -32768) l = -32768;
        ng_pcm(l, l);
    }
    else for (int i = 0; i < CHUNK; i++) ng_pcm(0, 0);
}
static void play(int id, int once, int loop, int vol, int target)
{
    if (!M.sfx || id <= 0 || id >= M.snd.n || M.snd.e[id].len < 20) return;
    uint32_t s = irq_off(); int at = -1;
    for (int c = 0; c < CHANNELS; c++) {
        if (sc[c].id == id && once) { irq_back(s); return; }
        if (!sc[c].id && at < 0) at = c;
    }
    if (at >= 0) {                                      /* 16 bytes after its samples are not sound */
        Chan *c = &sc[at];
        c->p = M.snd.dat + M.snd.e[id].off; c->pos = 0; c->end = (M.snd.e[id].len - 17) * 2;
        c->loop = loop; c->vol = vol; c->target = target; c->gain = 4096; unhiss_start(&c->h); c->id = id;
    }
    irq_back(s);
}
void music_sfx(Music *m, int id, int once) { play(id, once, 0, 255, 255); }
static Chan *looping(int id) { for (int c = 0; c < CHANNELS; c++) if (sc[c].id == id && sc[c].loop) return &sc[c]; return 0; }
void music_sfx_loop(Music *m, int id, int vol)
{
    uint32_t s = irq_off(); Chan *c = looping(id);
    if (c) c->target = vol * 2;
    irq_back(s);
    if (!c && vol > 0) play(id, 0, 1, 0, vol * 2);
}
void music_sfx_loop_open(Music *m, int id, int vol)
{
    uint32_t s = irq_off(); Chan *c = looping(id); int v = vol * 2;
    if (c) c->target = v > c->vol ? v : c->vol;
    irq_back(s);
    if (!c) play(id, 0, 1, 130, v > 130 ? v : 130);
}
void music_sfx_stop(Music *m, int id) { uint32_t s = irq_off(); for (int c = 0; c < CHANNELS; c++) if (sc[c].id == id) sc[c].id = 0; irq_back(s); }
void music_sfx_stop_all(Music *m) { uint32_t s = irq_off(); for (int c = 0; c < CHANNELS; c++) sc[c].id = 0; irq_back(s); }
void music_sfx_enable(Music *m, int on) { if (!on) music_sfx_stop_all(m); m->sfx = on; }
int  music_sfx_enabled(const Music *m) { return m->sfx; }

void music_set_bank(Music *m, int bank)
{
    if (bank == m->bank) return;
    silence(); m->song = 0;
    music_sfx_stop_all(m);
    m->bank = bank;
    archive(&m->mus, "MUSIC", bank, m->gm ? 2 : 0);
    archive(&m->snd, "SNDS", bank, 0);
}
