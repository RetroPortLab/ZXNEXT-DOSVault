// NEXTDOSVAULT: Duke Nukem 3D's sound effects, for what the game has of the
// Apogee Sound System: 8 voices of VOC and WAV files, mixed at 22050 Hz in the
// sample queue's interrupt.  The panning is MULTIVOC.C's.
// GPL-2.0 or later
#include <string.h>
#include <math.h>
#include "duke3d.h"
#include "next_duke.h"
#include "unhiss.h"

#define RATE   22050
#define VOICES 8
#define CHUNK  128                  // samples a turn
#define QUEUE  704                  // kept waiting: 32 ms

// the places have 12 bits of fraction; end: 0 when silent
typedef struct
{
    const uint8_t *p;
    uint32_t pos, step, end, loop;  // loop: ~0 none
    int l, r, gain;
    unhiss_t h;
    uint8_t wide;                   // 16 bits a sample
} mixed_t;
static volatile mixed_t mixed[VOICES];
static struct { int handle, priority, angle, distance, left, right; uint32_t value, began; int used; } voice[VOICES];
static int handles, reversed, loudness = 255;
static void (*callback)(int32_t);

void mixer_irq(void)
{
    static int32_t mix[CHUNK * 2];
    static int one[CHUNK];          // a voice's samples, in 1/64 of a step of 8 bits
    int any = 0;
    for (int c = 0; c < VOICES; c++)
    {
        volatile mixed_t *v = &mixed[c];
        uint32_t pos = v->pos, step = v->step, end = v->end, loop = v->loop;
        const uint8_t *p = v->p;
        int l = v->l, r = v->r, n = 0, lo = 1 << 20, hi = -(1 << 20), g, to, dg;
        int32_t *m = mix;
        if (!end) continue;
        if (!any) memset(mix, 0, sizeof(mix));
        any = 1;
        while (n < CHUNK)
        {
            if (v->wide) for (; n < CHUNK && pos < end; pos += step) one[n++] = ((const int16_t *) p)[pos >> 12] >> 2;
            else for (; n < CHUNK && pos < end; pos += step)
            {
                const uint8_t *q = p + (pos >> 12);
                int a = q[0], s = ((a - 128) << 6) + ((q[1] - a) * (int) (pos >> 6 & 63));
                if (s < lo) lo = s;
                if (s > hi) hi = s;
                one[n++] = s;
            }
            if (pos < end) break;
            if (loop == ~0u) break;
            pos = loop + (pos - end) % (end - loop);
        }
        if (!v->wide) unhiss(one, n, &v->h, 128);
        // what moves by three steps of 8 bits or less is the recording's own hiss:
        // down to nothing, over a turn; nine steps and more are as they come
        to = v->wide ? 4096 : (hi - lo - 3 * 64) * 4096 / (6 * 64);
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

// ------------------------------------------------------------ recordings
typedef struct { const uint8_t *p; uint32_t n; int rate, wide; } wave_t;
static uint32_t le(const uint8_t *p, int n) { uint32_t v = 0; while (n--) v = v << 8 | p[n]; return v; }

// The sound of a VOC file can be in several blocks: where it lies they are made
// into one, the first time
static int read_voc(uint8_t *d, wave_t *w)
{
    uint8_t *b, *q;
    uint32_t n;
    int head = 0;
    if (memcmp(d, "Creative Voice File", 19)) return 0;
    memset(w, 0, sizeof(*w));
    for (b = d + le(d + 20, 2); ; b += 4 + n)
    {
        if (!b[0]) return 0;
        n = le(b + 1, 3);
        if (b[0] == 8) { w->rate = 256000000 / (65536 - (int) le(b + 4, 2)) / (b[7] ? 2 : 1); continue; }
        if (b[0] == 1)
        {
            if (b[5]) return 0;                 // (packed)
            if (!w->rate) w->rate = 1000000 / (256 - b[4]);
            head = 2;
        }
        else if (b[0] == 9)
        {
            if (b[9] != 1 || (b[8] != 8 && b[8] != 16)) return 0;
            w->rate = le(b + 4, 4);
            w->wide = b[8] == 16;
            head = 12;
        }
        if (head) break;
    }
    if (n <= (uint32_t) head || n > 2000000) return 0;
    q = b + 4 + n;
    if (q[0] == 2)
    {
        uint8_t *to = q;
        while (q[0] == 2)
        {
            uint32_t k = le(q + 1, 3);
            if (n + k > 2000000) break;
            memmove(to, q + 4, k);
            to += k;
            n += k;
            q += 4 + k;
        }
        *to = 0;
        b[1] = n; b[2] = n >> 8; b[3] = n >> 16;
    }
    w->p = b + 4 + head;
    w->n = n - head;
    return 1;
}

static int read_wav(uint8_t *d, wave_t *w)
{
    memset(w, 0, sizeof(*w));
    if (memcmp(d, "RIFF", 4) || memcmp(d + 8, "WAVE", 4)) return 0;
    for (uint32_t at = 12, size = le(d + 4, 4) + 8; at + 8 <= size; )
    {
        uint32_t n = le(d + at + 4, 4);
        if (!memcmp(d + at, "fmt ", 4))
        {
            if (le(d + at + 8, 2) != 1 || le(d + at + 10, 2) != 1) return 0;
            w->rate = le(d + at + 12, 4);
            w->wide = le(d + at + 22, 2) == 16;
        }
        else if (!memcmp(d + at, "data", 4))
        {
            if (!w->rate) return 0;
            w->p = d + at + 8;
            w->n = n < size - at - 8 ? n : size - at - 8;
            return w->n > 0;
        }
        at += 8 + n + (n & 1);
    }
    return 0;
}

// ------------------------------------------------------------ voices
static void set_volumes(int v)
{
    int l = voice[v].left * loudness / 255, r = voice[v].right * loudness / 255;
    mixed[v].l = reversed ? r : l;
    mixed[v].r = reversed ? l : r;
}

// 32 angles, to the right first; the distance is 0 .. 255
static void set_place(int v, int angle, int distance)
{
    int level, ramp, a;
    if (distance < 0) { distance = -distance; angle += 16; }
    level = distance > 255 ? 0 : 255 - distance;
    angle &= 31;
    a = angle & 15;
    if (a > 8) a = 16 - a;
    ramp = level - level * a / 8;
    voice[v].left = angle < 16 ? ramp : level;
    voice[v].right = angle < 16 ? level : ramp;
    set_volumes(v);
}

static void ended(int v)
{
    mixed[v].end = 0;
    if (!voice[v].used) return;
    voice[v].used = 0;
    if (callback) callback(voice[v].value);
}
void next_fx_done(void) { for (int v = 0; v < VOICES; v++) if (voice[v].used && !mixed[v].end) ended(v); }

static int find(int handle)
{
    for (int v = 0; v < VOICES; v++) if (voice[v].used && voice[v].handle == handle) return v;
    return -1;
}

// a free voice, or the least important one, the oldest of those; -1: all are
// more important
static int choose(int priority)
{
    int best = -1;
    for (int v = 0; v < VOICES; v++)
    {
        if (!voice[v].used || !mixed[v].end) return v;
        if (best < 0 || voice[v].priority < voice[best].priority
            || (voice[v].priority == voice[best].priority && voice[v].began < voice[best].began)) best = v;
    }
    return voice[best].priority <= priority ? best : -1;
}
int FX_VoiceAvailable(int priority) { return choose(priority) >= 0; }

static int play(const wave_t *w, int pitch, int priority, uint32_t value, uint32_t loop, uint32_t end)
{
    int v = choose(priority);
    uint32_t n = w->wide ? w->n / 2 : w->n, step, s;
    volatile mixed_t *m = &mixed[v];
    if (v < 0) return 0;
    ended(v);
    if (n > 0xFFFFE) n = 0xFFFFE;
    if (end && end < n) n = end;
    if (n < 2 || w->rate < 1000 || w->rate > 96000) return 0;
    step = (uint32_t) (w->rate * 4096.0f / RATE * exp2f(pitch / 1200.0f) + 0.5f);
    if (step < 16) step = 16;
    voice[v].used = 1;
    voice[v].handle = handles = (handles & 0x3FFFFFF) + 1;
    voice[v].priority = priority;
    voice[v].value = value;
    voice[v].began = NG_MS;
    s = irq_off();
    m->p = w->p;
    m->wide = w->wide;
    m->pos = 0;
    m->step = step;
    m->loop = loop + 16 < n ? loop << 12 : ~0u;
    m->gain = 4096;
    unhiss_start(&m->h);
    m->l = m->r = 0;
    m->end = n << 12;
    irq_back(s);
    return v + 1;
}

static int play_at(int v, int angle, int distance)
{
    if (!v--) return FX_Warning;
    set_place(v, angle, distance);
    return voice[v].handle;
}
static int play_loop(int v, int left, int right)
{
    if (!v--) return FX_Warning;
    voice[v].left = left & 255;
    voice[v].right = right & 255;
    set_volumes(v);
    return voice[v].handle;
}
int FX_PlayVOC3D(uint8_t *p, int32_t pitch, int32_t a, int32_t d, int32_t pr, uint32_t c) { wave_t w; return read_voc(p, &w) ? play_at(play(&w, pitch, pr, c, ~0u - 16, 0), a, d) : FX_Warning; }
int FX_PlayWAV3D(uint8_t *p, int pitch, int a, int d, int pr, uint32_t c) { wave_t w; return read_wav(p, &w) ? play_at(play(&w, pitch, pr, c, ~0u - 16, 0), a, d) : FX_Warning; }
int FX_PlayLoopedVOC(uint8_t *p, int32_t ls, int32_t le_, int32_t pitch, int32_t vol, int32_t l, int32_t r, int32_t pr, uint32_t c)
{
    wave_t w;
    return read_voc(p, &w) ? play_loop(play(&w, pitch, pr, c, ls < 0 ? ~0u - 16 : ls, ls < 0 ? 0 : le_), l, r) : FX_Warning;
}
int FX_PlayLoopedWAV(uint8_t *p, int32_t ls, int32_t le_, int32_t pitch, int32_t vol, int32_t l, int32_t r, int32_t pr, uint32_t c)
{
    wave_t w;
    return read_wav(p, &w) ? play_loop(play(&w, pitch, pr, c, ls < 0 ? ~0u - 16 : ls, ls < 0 ? 0 : le_), l, r) : FX_Warning;
}

int32_t FX_Pan3D(int h, int a, int d) { int v = find(h); if (v < 0) return FX_Warning; set_place(v, a, d); return FX_Ok; }
int32_t FX_StopSound(int h) { int v = find(h); if (v < 0) return FX_Warning; ended(v); return FX_Ok; }
int32_t FX_StopAllSounds(void) { for (int v = 0; v < VOICES; v++) ended(v); return FX_Ok; }

void FX_SetVolume(int v)
{
    loudness = v < 0 ? 0 : v > 255 ? 255 : v;
    for (int i = 0; i < VOICES; i++) set_volumes(i);
}
void FX_SetReverseStereo(int v) { reversed = v != 0; for (int i = 0; i < VOICES; i++) set_volumes(i); }
int FX_GetReverseStereo(void) { return reversed; }
void FX_SetReverb(int v) {}
void FX_SetReverbDelay(int v) {}
int FX_SetCallBack(void (*f)(int32_t)) { callback = f; return FX_Ok; }
char *FX_ErrorString(int n) { return "Sound"; }
int FX_SetupSoundBlaster(fx_blaster_config b, int *v, int *s, int *c) { *v = VOICES; *s = 8; *c = 2; return FX_Ok; }
int FX_Init(int card, int voices, int channels, int bits, unsigned rate)
{
    ng_pcm_rate(RATE);
    port_irq_start();
    NG_PCM_LOW = QUEUE;
    return FX_Ok;
}
int FX_Shutdown(void) { FX_StopAllSounds(); return FX_Ok; }