// NEXTDOSVAULT: the OPL chip and its sequencer, for Chocolate Doom's
// i_oplmusic.c.  The callbacks run in the timer's interrupt, 140 times a
// second, which is a MUS file's own clock.
// GPL-2.0 or later
#include <string.h>
#include "doomtype.h"
#include "opl.h"
#include "ngame.h"
#include "port.h"

#define SLOTS   40                  // one for each track of a song

static struct { uint32_t due; opl_callback_t f; void *data; } slot[SLOTS];
static int      slots;
static uint32_t now, at;            // microseconds; at: the callback's own time while one runs
static boolean  paused;
void (*port_tick)(void);

void opl_tick(void)
{
    uint32_t end = now + TICK_US;
    if (paused) return;
    for (int n = 0; n < 2000; n++)
    {
        int first = -1;
        for (int i = 0; i < slots; i++)
            if ((int32_t) (slot[i].due - end) <= 0 && (first < 0 || (int32_t) (slot[i].due - slot[first].due) < 0)) first = i;
        if (first < 0) break;
        opl_callback_t f = slot[first].f;
        void *d = slot[first].data;
        at = slot[first].due;
        // (the order stays, for tracks due at the same time)
        slots--;
        memmove(&slot[first], &slot[first + 1], (slots - first) * sizeof(slot[0]));
        f(d);
    }
    now = at = end;
    if (port_tick) port_tick();
}

void OPL_SetCallback(uint64_t us, opl_callback_t f, void *data)
{
    uint32_t s = irq_off();
    if (slots < SLOTS)
    {
        slot[slots].due = at + (us > 0x40000000 ? 0x40000000 : (uint32_t) us);
        slot[slots].f = f;
        slot[slots++].data = data;
    }
    irq_back(s);
}
void OPL_AdjustCallbacks(float factor)
{
    for (int i = 0; i < slots; i++) slot[i].due = at + (int32_t) ((float) (int32_t) (slot[i].due - at) / factor);
}
void OPL_ClearCallbacks(void) { slots = 0; }

static uint32_t lock_s;
static int lock_n;
void OPL_Lock(void) { uint32_t s = irq_off(); if (!lock_n++) lock_s = s; }
void OPL_Unlock(void) { if (!--lock_n) irq_back(lock_s); }
void OPL_SetPaused(int p) { paused = p; }

void OPL_WriteRegister(int reg, int value) { ng_opl(reg, value); }
void OPL_InitRegisters(int opl3)
{
    for (int r = OPL_REGS_LEVEL; r <= OPL_REGS_LEVEL + OPL_NUM_OPERATORS; r++) ng_opl(r, 0x3f);
    for (int r = OPL_REGS_ATTACK; r <= OPL_REGS_WAVEFORM + OPL_NUM_OPERATORS; r++) ng_opl(r, 0);
    for (int r = 1; r < OPL_REGS_LEVEL; r++) ng_opl(r, 0);
    ng_opl(OPL_REG_TIMER_CTRL, 0x60);
    ng_opl(OPL_REG_TIMER_CTRL, 0x80);
    ng_opl(OPL_REG_WAVEFORM_ENABLE, 0x20);
    ng_opl(OPL_REG_FM_MODE, 0x40);
}
opl_init_result_t OPL_Init(unsigned int port)
{
    port_irq_start();
    NG_TIMER = TICK_US;
    return OPL_INIT_OPL2;
}
void OPL_Shutdown(void)
{
    NG_TIMER = 0;
    for (int v = 0; v < OPL_NUM_VOICES; v++) ng_opl(OPL_REGS_FREQ_2 + v, 0);
}
void OPL_SetSampleRate(unsigned int rate) {}
