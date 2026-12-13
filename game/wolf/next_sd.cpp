// NEXTDOSVAULT: the sound (this stands in for id_sd.cpp)
//
// The music and the AdLib effects go to the core's OPL2, from the timer's
// interrupt, 700 times a second as in DOS.  The recorded effects are mixed at
// their own rate in the sample queue's interrupt, straight from the game's
// pages in memory; the core brings them to the monitor's rate.  The PC
// speaker is a square wave in the wavetable synth.
//
// Adapted from Wolf4SDL / Intenseflow (Jason Blochowiak, id Software, Moritz
// Kroll, Fabian Greffrath and others).  GPL-2.0 or later
#include "wl_def.h"
#include "next_wolf.h"
#include "next_sd.h"
#include "unhiss.h"

#define RATE  7042
#define CHUNK 64                    // samples a turn
#define QUEUE 192                   // kept waiting: 27 ms

typedef struct { uint32_t startpage, length; } digiinfo;

globalsoundpos channelSoundPos[MIX_CHANNELS];

boolean AdLibPresent, SoundBlasterPresent, SoundPositioned;
SDMode  SoundMode;
SMMode  MusicMode;
SDSMode DigiMode;
int     DigiMap[LASTSOUND];
int     DigiChannel[STARTMUSIC - STARTDIGISOUNDS];
word    NumDigi;

static byte **SoundTable;
static boolean SD_Started, nextsoundpos, DigiPlaying;
static volatile soundnames SoundNumber;
static volatile word SoundPriority;
static int LeftPosition, RightPosition;
static digiinfo *DigiList;

// ------------------------------------------------------------ the recorded effects
// n: samples still to come, 0 when silent
static volatile struct { const byte *p; uint32_t n, age; int l, r; unhiss_t h; } chan[MIX_CHANNELS];
static uint32_t started;

static void mixer_irq(void)
{
    static int32_t mix[CHUNK * 2];
    static int one[CHUNK];              // in 1/64 of a step of 8 bits
    int any = 0;
    for (int c = 0; c < MIX_CHANNELS; c++)
    {
        uint32_t n = chan[c].n;
        const byte *p = chan[c].p;
        int l = chan[c].l, r = chan[c].r;
        int32_t *m = mix;
        if (!n) continue;
        if (!any) memset(mix, 0, sizeof(mix));
        any = 1;
        if (n > CHUNK) n = CHUNK;
        for (uint32_t i = 0; i < n; i++) one[i] = (*p++ - 128) << 6;
        unhiss(one, n, &chan[c].h, 128);
        for (uint32_t i = 0; i < n; i++)
        {
            *m++ += one[i] * l;
            *m++ += one[i] * r;
        }
        chan[c].p = p;
        if (!(chan[c].n -= n)) channelSoundPos[c].valid = 0;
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

// (the first two channels are the player's and the bosses' weapons')
int SD_GetChannelForDigi(int which)
{
    int best = 2;
    if (DigiChannel[which] != -1) return DigiChannel[which];
    for (int c = 2; c < MIX_CHANNELS; c++)
    {
        if (!chan[c].n) return c;
        if ((int32_t) (chan[c].age - chan[best].age) < 0) best = c;
    }
    return best;
}

void SD_SetPosition(int channel, int leftpos, int rightpos)
{
    if (leftpos < 0 || leftpos > 15 || rightpos < 0 || rightpos > 15 || (leftpos == 15 && rightpos == 15))
        Quit("SD_SetPosition: Illegal position");
    if (DigiMode != sds_SoundBlaster) return;
    chan[channel].l = ((15 - leftpos) << 4) + 15;
    chan[channel].r = ((15 - rightpos) << 4) + 15;
}

// nothing to convert, but a sound must lie in the page file
void SD_PrepareSound(int which)
{
    if (!DigiList) Quit("SD_PrepareSound(%i): DigiList not initialized!\n", which);
    if (PM_GetSound(DigiList[which].startpage) + DigiList[which].length > PM_GetEnd())
        Quit("SD_PrepareSound(%i): Sound reaches out of page file!\n", which);
}

int SD_PlayDigitized(word which, int leftpos, int rightpos)
{
    if (!DigiMode) return 0;
    if (which >= NumDigi) Quit("SD_PlayDigitized: bad sound number %i", which);

    int c = SD_GetChannelForDigi(which);
    const byte *p = PM_GetSound(DigiList[which].startpage);
    uint32_t q = irq_off();
    SD_SetPosition(c, leftpos, rightpos);
    DigiPlaying = true;
    chan[c].p = p;
    chan[c].age = ++started;
    unhiss_start(&chan[c].h);
    chan[c].n = DigiList[which].length;
    channelSoundPos[c].valid = 0;       // (the caller says where it is)
    irq_back(q);
    return c;
}

void SD_StopDigitized(void)
{
    uint32_t q = irq_off();
    DigiPlaying = false;
    SoundPositioned = false;
    for (int c = 0; c < MIX_CHANNELS; c++) { chan[c].n = 0; channelSoundPos[c].valid = 0; }
    irq_back(q);
}

void SD_SetDigiDevice(SDSMode mode)
{
    if (mode == DigiMode) return;
    SD_StopDigitized();
    DigiMode = mode;
}

static void SetupDigi(void)
{
    // Correct padding enforced by PM_Startup()
    word *soundInfoPage = (word *) (void *) PM_GetPage(ChunksInFile - 1);
    NumDigi = (word) (PM_GetPageSize(ChunksInFile - 1) / 4);
    DigiList = (digiinfo *) malloc(NumDigi * sizeof(digiinfo));
    CHECKMALLOCRESULT(DigiList);

    for (int i = 0; i < NumDigi; i++)
    {
        // Calculate the size of the digi from the sizes of the pages between
        // the start page and the start page of the next sound
        DigiList[i].startpage = soundInfoPage[i * 2];
        if ((int) DigiList[i].startpage + PMSoundStart >= ChunksInFile - 1)
        {
            NumDigi = i;
            break;
        }

        int lastPage = ChunksInFile - 1;
        if (i < NumDigi - 1)
        {
            lastPage = soundInfoPage[i * 2 + 2];
            if (lastPage == 0 || lastPage + PMSoundStart > ChunksInFile - 1) lastPage = ChunksInFile - 1;
            else lastPage += PMSoundStart;
        }

        int size = 0;
        for (int page = PMSoundStart + DigiList[i].startpage; page < lastPage; page++) size += PM_GetPageSize(page);

        // Don't include padding of sound info page, if padding was added
        if (lastPage == ChunksInFile - 1 && PMSoundInfoPagePadded) size--;

        // Patch lower 16-bit of size with size from sound info page.
        // The original VSWAP contains padding which is included in the page size,
        // but not included in the 16-bit size. So we use the more precise value.
        if ((size & 0xffff0000) != 0 && (size & 0xffff) < soundInfoPage[i * 2 + 1]) size -= 0x10000;
        DigiList[i].length = (size & 0xffff0000) | soundInfoPage[i * 2 + 1];
    }

    for (int i = 0; i < LASTSOUND; i++) DigiMap[i] = DigiChannel[i] = -1;
}

// ------------------------------------------------------------ the AdLib
static const byte *volatile alSound;
static byte     alBlock;
static longword alLengthLeft;
static Instrument alZeroInst;

// (a write waits while the chip's queue is full, and the interrupt writes too)
static void alOut(int reg, int val)
{
    uint32_t q = irq_off();
    ng_opl(reg, val);
    irq_back(q);
}

static void ALStopSound(void)
{
    uint32_t q = irq_off();
    alSound = 0;
    alOut(alFreqH + 0, 0);
    irq_back(q);
}

static void AlSetFXInst(Instrument *inst)
{
    const int m = 0, c = 3;             // modulator and carrier cell for channel 0
    alOut(m + alChar, inst->mChar);
    alOut(m + alScale, inst->mScale);
    alOut(m + alAttack, inst->mAttack);
    alOut(m + alSus, inst->mSus);
    alOut(m + alWave, inst->mWave);
    alOut(c + alChar, inst->cChar);
    alOut(c + alScale, inst->cScale);
    alOut(c + alAttack, inst->cAttack);
    alOut(c + alSus, inst->cSus);
    alOut(c + alWave, inst->cWave);
    alOut(alFeedCon, 0);
}

static void ALPlaySound(AdLibSound *sound)
{
    Instrument *inst = &sound->inst;
    if (!(inst->mSus | inst->cSus)) Quit("SDL_ALPlaySound() - Bad instrument");
    ALStopSound();
    uint32_t q = irq_off();
    alLengthLeft = sound->common.length;
    alBlock = ((sound->block & 7) << 2) | 0x20;
    AlSetFXInst(inst);
    alSound = sound->data;
    irq_back(q);
}

// ------------------------------------------------------------ the PC speaker
#define WAVE 32
static int16_t square[WAVE];
static const byte *volatile pcSound;
static longword pcLengthLeft;

static void pc_tone(int n)
{
    static int last;
    if (n == last) return;
    // the PC's timer counts down from n * 60, at 1193180 Hz
    uint32_t step = n ? (uint32_t) ((uint64_t) 1193180 * WAVE * 65536 / 48000 / (n * 60)) : 0;
    if (step > 0x7FFFF) step = 0x7FFFF;
    if (n) NG_WT(0, NG_WT_STEP) = step;
    NG_WT(0, NG_WT_VOL) = n ? 0x80008000 : 0;
    if (!last)
    {
        NG_WT(0, NG_WT_BASE) = (uint32_t) square;
        NG_WT(0, NG_WT_END) = WAVE;
        NG_WT(0, NG_WT_LOOP) = NG_WT_LOOPED;
        NG_WT(0, NG_WT_FILTER) = 0;
        NG_WT(0, NG_WT_ON) = 3;
    }
    if (!n) NG_WT(0, NG_WT_ON) = 0;
    last = n;
}

static void PCStopSound(void)
{
    uint32_t q = irq_off();
    pcSound = 0;
    pc_tone(0);
    irq_back(q);
}

static void PCPlaySound(PCSound *sound)
{
    uint32_t q = irq_off();
    pcLengthLeft = sound->common.length;
    pcSound = sound->data;
    irq_back(q);
}

// ------------------------------------------------------------ the music
static volatile boolean sqActive;
static word *sqHack;                    // the piece: {register and value, wait}, ...
static word *volatile sqHackPtr;
static int      sqHackLen, sqHackSeqLen;
static longword sqHackTime, alTimeCount;

// 700 times a second; the effects' turn is every fifth
static void music_irq(void)
{
    static int turn = 5;
    if (!--turn)
    {
        turn = 5;
        if (alSound)
        {
            if (*alSound)
            {
                ng_opl(alFreqL, *alSound);
                ng_opl(alFreqH, alBlock);
            }
            else ng_opl(alFreqH, 0);
            alSound = alSound + 1;
            if (!--alLengthLeft)
            {
                alSound = 0;
                SoundPriority = 0;
                ng_opl(alFreqH, 0);
            }
        }
        if (pcSound)
        {
            pc_tone(*pcSound);
            pcSound = pcSound + 1;
            if (!--pcLengthLeft)
            {
                pcSound = 0;
                SoundNumber = (soundnames) 0;
                SoundPriority = 0;
                pc_tone(0);
            }
        }
    }
    if (sqActive)
    {
        word *p = sqHackPtr;
        do
        {
            if (sqHackTime > alTimeCount) break;
            sqHackTime = alTimeCount + p[1];
            ng_opl(p[0] & 0xFF, p[0] >> 8);
            p += 2;
            sqHackLen -= 4;
        } while (sqHackLen > 0);
        alTimeCount++;
        if (sqHackLen <= 0)
        {
            p = sqHack;
            sqHackLen = sqHackSeqLen;
            sqHackTime = 0;
            alTimeCount = 0;
        }
        sqHackPtr = p;
    }
}

void SD_MusicOn(void) { if (sqHack) sqActive = true; }

// returns where the piece was, to go on from there
int SD_MusicOff(void)
{
    uint32_t q = irq_off();
    sqActive = false;
    if (MusicMode == smm_AdLib)
    {
        alOut(alEffects, 0);
        for (int i = 0; i < sqMaxTracks - 1; i++) alOut(alFreqH + i + 1, 0);
    }
    irq_back(q);
    return (int) (sqHackPtr - sqHack);
}

static boolean load_music(int chunk)
{
    int32_t len = CA_CacheAudioChunk(chunk);
    word *p = (word *) (void *) audiosegs[chunk];       // alignment is correct
    if (!p || len < 4) return false;
    if (*p)
    {
        // (its own length first; no more than there is)
        int32_t own = *p++;
        len -= 2;
        if (own < len) len = own;
    }
    sqHack = p;
    sqHackLen = sqHackSeqLen = len & ~3;
    sqHackPtr = p;
    sqHackTime = alTimeCount = 0;
    return len >= 4;
}

void SD_StartMusic(int chunk)
{
    SD_MusicOff();
    if (MusicMode == smm_AdLib && load_music(chunk)) SD_MusicOn();
}

void SD_ContinueMusic(int chunk, int startoffs)
{
    SD_MusicOff();
    if (MusicMode != smm_AdLib || !load_music(chunk)) return;
    if (startoffs * 2 >= sqHackLen) startoffs = 0;

    // fast forward to correct position
    // (needed to reconstruct the instruments)
    word *p = sqHackPtr;
    for (int i = 0; i < startoffs; i += 2, p += 2)
    {
        byte reg = p[0] & 0xFF, val = p[0] >> 8;
        if (reg >= 0xb1 && reg <= 0xb8) val &= 0xdf;    // disable play note flag
        else if (reg == 0xbd) val &= 0xe0;              // disable drum flags
        alOut(reg, val);
        sqHackLen -= 4;
    }
    sqHackPtr = p;
    SD_MusicOn();
}

void SD_FadeOutMusic(void) { if (MusicMode == smm_AdLib) SD_MusicOff(); }
boolean SD_MusicPlaying(void) { return MusicMode == smm_AdLib && sqActive; }

// ------------------------------------------------------------ the effects, whichever they are
static void SoundFinished(void)
{
    SoundNumber = (soundnames) 0;
    SoundPriority = 0;
}

static void ShutDevice(void)
{
    PCStopSound();
    ALStopSound();
    alOut(alEffects, 0);
    AlSetFXInst(&alZeroInst);
    SoundMode = sdm_Off;
}

boolean SD_SetSoundMode(SDMode mode)
{
    SD_StopSound();
    if (mode != sdm_Off && mode != sdm_PC && mode != sdm_AdLib) Quit("SD_SetSoundMode: Invalid sound mode %i", mode);
    SoundTable = &audiosegs[mode == sdm_PC ? STARTPCSOUNDS : STARTADLIBSOUNDS];
    if (mode != SoundMode)
    {
        ShutDevice();
        SoundMode = mode;
        SoundFinished();
    }
    return true;
}

boolean SD_SetMusicMode(SMMode mode)
{
    SD_FadeOutMusic();
    MusicMode = mode;
    return true;
}

static void irq(uint32_t cause)
{
    if (cause == 7) { NG_TIMER_ACK = 1; music_irq(); }
    else mixer_irq();
}

void SD_Startup(void)
{
    if (SD_Started) return;
    for (int i = 0; i < WAVE; i++) square[i] = i < WAVE / 2 ? 0x2000 : -0x2000;

    for (int r = 0x40; r <= 0x55; r++) ng_opl(r, 0x3F);
    for (int r = 0x60; r <= 0xF5; r++) ng_opl(r, 0);
    ng_opl(1, 0x20);                    // (the wave forms can be chosen)
    ng_opl(8, 0);
    AdLibPresent = true;
    SoundBlasterPresent = true;
    SD_SetSoundMode(sdm_Off);
    SD_SetMusicMode(smm_Off);
    SetupDigi();

    ng_irq = irq;
    ng_pcm_rate(RATE);
    NG_TIMER = 1000000 / 700;
    NG_PCM_LOW = QUEUE;
    __asm__ volatile("csrw 0xBC0, %0" :: "r"(1));       // of the outside interrupts, the sound's
    ng_irq_on((1 << 7) | (1 << 11));
    SD_Started = true;
}

void SD_Shutdown(void)
{
    if (!SD_Started) return;
    SD_MusicOff();
    SD_StopSound();
    irq_off();
    NG_PCM_LOW = 0;
    NG_TIMER = 0;
    SD_Started = false;
}

// Sets up a stereo imaging location for the next sound to be played. Each
// channel ranges from 0 to 15.
void SD_PositionSound(int leftvol, int rightvol)
{
    LeftPosition = leftvol;
    RightPosition = rightvol;
    nextsoundpos = true;
}

// Plays the sound on the appropriate hardware; returns its channel + 1 if it
// is a recorded one
boolean SD_PlaySound(soundnames sound)
{
    int lp = LeftPosition, rp = RightPosition;
    boolean ispos = nextsoundpos;
    LeftPosition = RightPosition = 0;
    nextsoundpos = false;

    if (sound == (soundnames) -1 || (DigiMode == sds_Off && SoundMode == sdm_Off)) return 0;

    void *p = SoundTable[sound];
    SoundCommon *s = (SoundCommon *) p;
    if (SoundMode != sdm_Off && !s) Quit("SD_PlaySound() - Uncached sound");

    if (DigiMode != sds_Off && DigiMap[sound] != -1)
    {
        int channel = SD_PlayDigitized(DigiMap[sound], lp, rp);
        SoundPositioned = ispos;
        return channel + 1;
    }

    if (SoundMode == sdm_Off) return 0;
    if (!s->length) Quit("SD_PlaySound() - Zero length sound");
    if (s->priority < SoundPriority) return 0;

    if (SoundMode == sdm_PC) PCPlaySound((PCSound *) p);
    else ALPlaySound((AdLibSound *) p);
    SoundNumber = sound;
    SoundPriority = s->priority;
    return 0;
}

// the number of the (not recorded) sound that's playing, or 0
word SD_SoundPlaying(void)
{
    boolean playing = SoundMode == sdm_PC ? pcSound != 0 : SoundMode == sdm_AdLib ? alSound != 0 : false;
    return playing ? SoundNumber : 0;
}

void SD_StopSound(void)
{
    if (DigiPlaying) SD_StopDigitized();
    if (SoundMode == sdm_PC) PCStopSound();
    else if (SoundMode == sdm_AdLib) ALStopSound();
    SoundPositioned = false;
    SoundFinished();
}

void SD_WaitSoundDone(void) { while (SD_SoundPlaying()) SDL_Delay(5); }
