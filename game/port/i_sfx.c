// NEXTDOSVAULT: the sound effects, mixed at 11025 Hz in the sample queue's interrupt
// GPL-2.0 or later
#include <math.h>
#include <string.h>
#include "doomtype.h"
#include "deh_str.h"
#include "i_sound.h"
#include "m_misc.h"
#include "w_wad.h"
#include "z_zone.h"
#include "ngame.h"
#include "unhiss.h"
#include "port.h"

#define RATE     11025
#define CHANNELS 16
#define CHUNK    128                // samples a turn
#define QUEUE    384                // kept waiting: 35 ms

// p: the samples, of which those before "have" are there (pos, have and end
// with 12 bits of fraction); end: 0 when silent
typedef struct { const byte *p; uint32_t pos, step, end, have, mask; int l, r, gain; int lump; unhiss_t h; } chan_t;
static volatile chan_t chan[CHANNELS];

// a long sample (Strife's voices are up to half a minute) is read from the
// card as it plays, one at a time, into a ring that holds 3 seconds
#define LONG 49152
#define RING 32768
#define PART 8192
static struct { byte *ring; int chan; wad_file_t *wad; uint32_t at, have, n; } st = { NULL, -1 };
static boolean use_prefix;

void mixer_irq(void)
{
    static int32_t mix[CHUNK * 2];
    static int one[CHUNK];          // a channel's samples, in 1/64 of a step of 8 bits
    int any = 0;
    for (int c = 0; c < CHANNELS; c++)
    {
        volatile chan_t *v = &chan[c];
        uint32_t pos = v->pos, step = v->step, end = v->end, have = v->have, mask = v->mask;
        const byte *p = v->p;
        int l = v->l, r = v->r, n = 0, lo = 1 << 20, hi = -(1 << 20), g, to, dg;
        int32_t *m = mix;
        if (!end) continue;
        if (!any) memset(mix, 0, sizeof(mix));
        any = 1;
        for (; n < CHUNK && pos < have; pos += step)
        {
            int s = p[pos >> 12 & mask], f = pos >> 6 & 63;
            s = ((s - 128) << 6) + (f && pos + 4096 < have ? (p[((pos >> 12) + 1) & mask] - s) * f : 0);
            if (s < lo) lo = s;
            if (s > hi) hi = s;
            one[n++] = s;
        }
        unhiss(one, n, &v->h, 128);
        // what moves by three steps of 8 bits or less is the recording's own hiss:
        // down to nothing, over a turn; nine steps and more are as they come
        to = (hi - lo - 3 * 64) * 4096 / (6 * 64);
        to = to < 0 ? 0 : to > 4096 ? 4096 : to;
        g = v->gain;
        dg = to > g ? (to - g + 31) >> 5 : -((g - to) >> 7);
        if (g == 4096 && !dg) for (int i = 0; i < n; i++) { *m++ += one[i] * l; *m++ += one[i] * r; }
        else if (g | to) for (int i = 0; i < n; i++)
        {
            int s = one[i] * g >> 12;
            *m++ += s * l;
            *m++ += s * r;
            g += dg;
            if (dg > 0 && g > to) g = to;
        }
        v->gain = dg > 0 ? g : to;
        v->pos = pos;
        if (pos >= end) v->end = 0;
    }
    if (any) for (int i = 0; i < CHUNK * 2; i += 2)
    {
        int l = mix[i] >> 7, r = mix[i + 1] >> 7;
        if (l > 32767) l = 32767; else if (l < -32768) l = -32768;
        if (r > 32767) r = 32767; else if (r < -32768) r = -32768;
        ng_pcm(l, r);
    }
    else for (int i = 0; i < CHUNK; i++) ng_pcm(0, 0);
}

// a sound's lump stays in memory while any channel plays it
static void let_go(int c)
{
    int lump = chan[c].lump;
    chan[c].lump = -1;
    if (lump < 0) return;
    for (int i = 0; i < CHANNELS; i++) if (chan[i].lump == lump) return;
    W_ReleaseLumpNum(lump);
}

// the ring filled as far as it goes
static void st_fill(void)
{
    while (st.chan >= 0 && st.have < st.n)
    {
        uint32_t played = chan[st.chan].pos >> 12, at = st.have & (RING - 1), n = st.n - st.have;
        if (n > PART) n = PART;
        if (n > RING - at) n = RING - at;
        if (st.have + n > played + RING) return;
        if (W_Read(st.wad, st.at + st.have, st.ring + at, n) != n) st.n = st.have + n;     // (a bad card: what there is)
        st.have += n;
        chan[st.chan].have = st.have << 12;
    }
}

static void Sfx_Stop(int c)
{
    if (c < 0 || c >= CHANNELS) return;
    chan[c].end = 0;
    if (st.chan == c) st.chan = -1;
    let_go(c);
}

static void Sfx_Params(int c, int vol, int sep)
{
    if (c < 0 || c >= CHANNELS) return;
    chan[c].l = ((254 - sep) * vol) / 127;
    chan[c].r = (sep * vol) / 127;
}

// A recording of a higher rate, made into one at 11025 Hz where it lies, once,
// as it is read from the card: through a 12-tap filter, as every second sample
// of one at 22050 Hz by itself folds what lies above 5.5 kHz back as hiss.  (At
// 44100 Hz pairs are added first.)  d: the lump
#define TAPS 12
static void to_rate(byte *d, int rate, int n)
{
    static short h[16][TAPS];
    static int made;                        // the rate the filter is for
    int wide = rate >= 3 * RATE ? 2 : 1, off = 5 * wide, count, step = (int) ((int64_t) rate * 65536 / RATE);
    byte *x = d + 8 + 16, first[96];
    if (made != rate) for (int f = 0; f < 16; f++)
    {
        float a[TAPS], sum = 0, cut = 5000.0f * wide / rate;
        for (int k = 0; k < TAPS; k++)
        {
            float u = k - 5 - f / 16.0f, w = cosf(u * 3.1415927f / 13);
            a[k] = (u > -0.01f && u < 0.01f ? 2 * cut : sinf(2 * 3.1415927f * cut * u) / (3.1415927f * u)) * w * w;
            sum += a[k];
        }
        for (int k = 0; k < TAPS; k++) h[f][k] = (short) lrintf(a[k] / sum * 4096);
    }
    made = rate;
    count = (int) ((int64_t) (n - 32) * 65536 / step);
    memcpy(first, x - 16, sizeof(first));   // (written over before all of it is read)
    for (int i = 0; i < count; i++)
    {
        uint32_t pos = (uint32_t) ((uint64_t) i * step >> 12);      // 4 bits of fraction
        const byte *p = ((int) (pos >> 4) < 60 ? first + 16 : x) + (pos >> 4) - off;
        const short *c = h[wide == 2 ? 0 : pos & 15];
        int s = 0;
        if (wide == 1) for (int k = 0; k < TAPS; k++) s += p[k] * c[k];
        else { for (int k = 0; k < TAPS; k++) s += (p[2 * k] + p[2 * k + 1]) * c[k]; s >>= 1; }
        s = (s + 2048) >> 12;
        x[i] = s < 0 ? 0 : s > 255 ? 255 : s;
    }
    memset(x + count, 128, 16);
    count += 32;
    d[2] = RATE & 255; d[3] = RATE >> 8;
    d[4] = count; d[5] = count >> 8; d[6] = count >> 16; d[7] = count >> 24;
}

static int Sfx_Start(sfxinfo_t *s, int c, int vol, int sep, int pitch)
{
    const byte *d;
    byte head[8];
    boolean is_long;
    int lump = s->lumpnum, len, n, rate;
    uint32_t step, q;
    if (c < 0 || c >= CHANNELS) return -1;
    Sfx_Stop(c);
    if (lump < 0) return -1;
    len = W_LumpLength(lump);
    if (len < 8 + 49) return -1;
    is_long = len > LONG && st.chan < 0;
    if (is_long) { W_ReadLumpStart(lump, head, 8); d = head; }
    else { d = W_CacheLumpNum(lump, PU_STATIC); chan[c].lump = lump; }
    rate = d[2] | d[3] << 8;
    n = d[4] | d[5] << 8 | d[6] << 16 | d[7] << 24;
    if (d[0] != 3 || d[1] != 0 || n > len - 8 || n <= 48) { let_go(c); return -1; }
    if (!is_long && rate > RATE * 5 / 4 && n > 256)
    {
        to_rate((byte *) d, rate, n);
        rate = RATE;
        n = d[4] | d[5] << 8 | d[6] << 16 | d[7] << 24;
    }
    step = rate == RATE ? 4096 : rate * 4096 / RATE;
    if (snd_pitchshift && pitch != NORM_PITCH) step = step * (pitch + 128) / (NORM_PITCH + 128);
    Sfx_Params(c, vol, sep);
    // (the first and last 16 samples are padding)
    q = irq_off();
    chan[c].p = d + 8 + 16;
    chan[c].mask = ~0u;
    chan[c].pos = 0;
    chan[c].step = step;
    chan[c].have = is_long ? 0 : (uint32_t) (n - 32) << 12;
    if (is_long)
    {
        if (!st.ring) st.ring = Z_Malloc(RING, PU_STATIC, 0);
        chan[c].p = st.ring;
        chan[c].mask = RING - 1;
        st.wad = lumpinfo[lump]->wad_file;
        st.at = lumpinfo[lump]->position + 8 + 16;
        st.have = 0;
        st.n = n - 32;
        st.chan = c;
    }
    chan[c].gain = 4096;
    unhiss_start(&chan[c].h);
    chan[c].end = (uint32_t) (n - 32) << 12;
    irq_back(q);
    if (is_long) st_fill();
    return c;
}

static boolean Sfx_Playing(int c) { return c >= 0 && c < CHANNELS && chan[c].end != 0; }
static void Sfx_Update(void)
{
    for (int c = 0; c < CHANNELS; c++) if (!chan[c].end && chan[c].lump >= 0) let_go(c);
    if (st.chan >= 0 && !chan[st.chan].end) st.chan = -1;
    st_fill();
}

// (a sound that isn't in the WAD is silent; it doesn't stop the game)
static int Sfx_Lump(sfxinfo_t *s)
{
    char name[9];
    if (s->link) s = s->link;
    if (use_prefix) M_snprintf(name, sizeof(name), "ds%s", DEH_String(s->name));
    else M_StringCopy(name, DEH_String(s->name), sizeof(name));
    return W_CheckNumForName(name);
}

static boolean Sfx_Init(GameMission_t mission)
{
    use_prefix = mission == doom || mission == strife;
    for (int c = 0; c < CHANNELS; c++) chan[c].lump = -1;
    ng_pcm_rate(RATE);
    port_irq_start();
    NG_PCM_LOW = QUEUE;
    return true;
}
static void Sfx_Shutdown(void) { NG_PCM_LOW = 0; }

static const snddevice_t devices[] = { SNDDEVICE_SB };
const sound_module_t sound_next_module = {
    devices, 1, Sfx_Init, Sfx_Shutdown, Sfx_Lump, Sfx_Update, Sfx_Params, Sfx_Start, Sfx_Stop, Sfx_Playing, NULL };
