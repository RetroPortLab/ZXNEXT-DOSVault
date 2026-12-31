/* NEXTDOSVAULT: Dune II's recorded voices, and its music and sounds on the
   core's wavetable synth.
   GPL-2.0 or later

   With a SoundFont named in the core's menu the .C55 files play, General MIDI
   more or less, through the engine's own sequencer (engine/audio/mt32mpu.c) and
   port/i_gmmusic.c; without one the .ADL files, on the AdLib (next_adlib.cpp) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "types.h"
#include "next_dune.h"
#include "engine/audio/dsp.h"
#include "engine/audio/midi.h"
#include "unhiss.h"
void *Z_TopMalloc(int size) { return malloc(size); }
int  gm_start(void);
void gm_silence(void);
void gm_wanted(int first, int key, const unsigned int notes[4]);
void gm_load(void);
void gm_event(int status, int a, int b);

int next_music;
int next_music_start(int have_gm, int have_adlib)
{
    next_music = have_gm && gm_start() ? 2 : have_adlib ? 1 : 0;
    if (next_music == 1) next_adl_init();
    return next_music;
}

/* ------------------------------------------------------------ General MIDI */
bool midi_init(void) { return true; }
void midi_uninit(void) {}
void midi_reset(void) { gm_silence(); }
uint16 midi_send_string(const uint8 *data, uint16 len) { return len; }
void midi_send(uint32 data) { gm_event(data & 255, data >> 8 & 127, data >> 16 & 127); }

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

/* the notes of a sequence: what the instruments are read for */
#define KEYS 40
static unsigned int notes[KEYS][4];
static uint8_t key[KEYS];
static int keys;
static void sequence(const uint8_t *p, const uint8_t *end)
{
    /* (as MPU_Init() leaves the channels) */
    uint8_t prog[16] = { 0, 68, 48, 95, 78, 41, 3, 110, 122 };
    while (p + 2 < end) {
        int st = *p, ch = st & 15, n;
        if (st < 0x80) { p++; continue; }               /* a wait */
        switch (st >> 4) {
        case 8: case 9: {
            int k = ch == 9 ? 128 + prog[9] : prog[ch], i;
            for (i = 0; i < keys && key[i] != k; i++) ;
            if (i == keys && keys < KEYS) { key[keys] = k; memset(notes[keys++], 0, sizeof notes[0]); }
            if (i < KEYS) notes[i][p[1] >> 5 & 3] |= 1u << (p[1] & 31);
            p += 3;
            while (p < end && *p++ & 0x80) ;            /* its length */
            break;
        }
        case 12: prog[ch] = p[1] & 127; p += 2; break;
        case 13: p += 2; break;
        case 15:
            if (st == 0xFF) { if (p[1] == 0x2F) return; p++; }
            p++;
            for (n = 0; p < end; ) { int b = *p++; n = n << 7 | (b & 127); if (!(b & 0x80)) break; }
            p += n;
            break;
        default: p += 3;
        }
    }
}
/* the file's parts: FORM XDIR, then CAT XMID with a FORM XMID a sequence, or that alone */
static void parts(const uint8_t *p, const uint8_t *end)
{
    while (p + 12 <= end) {
        uint32_t n = be32(p + 4);
        if (n > (uint32_t)(end - p) - 8) n = end - p - 8;
        if (!memcmp(p, "CAT ", 4) || !memcmp(p, "FORM", 4)) parts(p + 12, p + 8 + n);
        else if (!memcmp(p, "EVNT", 4)) sequence(p + 8, p + 8 + n);
        p += 8 + n + (n & 1);
    }
}
void next_gm_file(const uint8_t *file, uint32_t size)
{
    keys = 0;
    parts(file, file + size);
    for (int i = 0; i < keys; i++) gm_wanted(!i, key[i], notes[i]);
    if (keys) gm_load();
}

/* ------------------------------------------------------------ the voices: one at a time, 8 bits */
#define RATE  22050
#define CHUNK 128
static uint8_t *voice;
static uint32_t voice_room;
static volatile uint32_t voice_n;                       /* samples; 0: quiet */
static uint32_t at, part, step;
static unhiss_t hiss;

void next_dsp_irq(void)
{
    static int x[CHUNK];
    int n = 0;
    if (voice_n) {
        uint32_t a = at, f = part, end = voice_n;
        for (; n < CHUNK && a < end; n++) {
            int s = voice[a] - 128, t = a + 1 < end ? voice[a + 1] - 128 : 0;
            x[n] = (s << 6) + ((t - s) * (int)(f >> 6) >> 4);
            f += step; a += f >> 16; f &= 0xFFFF;
        }
        at = a; part = f;
        if (a >= end) voice_n = 0;
        unhiss(x, n, &hiss, 40);
        for (int i = 0; i < n; i++) { int s = x[i] * 3; ng_pcm(s, s); }
    }
    for (; n < CHUNK; n++) ng_pcm(0, 0);
}
void DSP_Stop(void) { voice_n = 0; }
uint8 DSP_GetStatus(void) { return voice_n ? 2 : 0; }
void DSP_Uninit(void) { DSP_Stop(); }
bool DSP_Init(void)
{
    ng_pcm_rate(RATE);
    port_irq_start();
    NG_PCM_LOW = 640;                                   /* kept waiting: 29 ms */
    return true;
}
void DSP_Play(const uint8 *data)
{
    uint32_t n;
    DSP_Stop();
    data += data[20] | data[21] << 8;
    if (*data != 1) return;                             /* (a VOC file's block of samples) */
    n = data[1] | data[2] << 8 | data[3] << 16;
    if (n <= 2) return;
    n -= 2;
    if (voice_room < n) {
        free(voice);
        voice = malloc(n);
        voice_room = voice ? n : 0;
        if (!voice) return;
    }
    memcpy(voice, data + 6, n);
    at = part = 0;
    step = (1000000u / (256 - data[4]) << 13) / (RATE >> 3);
    unhiss_start(&hiss);
    __asm__ volatile("" ::: "memory");
    voice_n = n;
}
