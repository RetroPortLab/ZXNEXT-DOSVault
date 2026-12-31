/* NEXTDOSVAULT: the start, the interrupts and the folders for Dune II (OpenDUNE)
   GPL-2.0 or later */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "next_dune.h"

const char g_opendune_revision[] = "NEXTDOSVAULT";
const char g_opendune_build_date[] = "";
const uint8_t g_opendune_revision_modified = 2;

/* (there is no clock: only the game's dice begin with it) */
struct timeval;
int _gettimeofday(struct timeval *t, void *zone)
{
    uint32_t us = NG_US;
    long long s = us; memcpy(t, &s, sizeof s); ((uint32_t *)t)[2] = 0;
    return 0;
}

__attribute__((used)) void abort(void) { ng_exit("abort"); }

/* ------------------------------------------------------------ interrupts */
static void irq(uint32_t cause)
{
    static uint32_t part;
    if (cause != 7) { next_dsp_irq(); return; }
    NG_TIMER_ACK = 1;
    if (next_music == 1) { next_adl_irq(); return; }
    /* the sequencer is made for 120 steps a second, the synth's envelopes for 140 */
    extern void MPU_Interrupt(void);
    if ((part += 120) >= 140) { part -= 140; MPU_Interrupt(); }
    opl_tick();
}
void port_irq_start(void)
{
    if (ng_irq) return;
    ng_irq = irq;
    __asm__ volatile("csrw 0xBC0, %0" :: "r"(1));       /* of the outside ones, the sound's */
    ng_irq_on((1 << 7) | (1 << 11));
}

/* ------------------------------------------------------------ the menu's arguments */
void next_paths(char *data, char *saves, int n)
{
    const char *a = ng_arg("data", 0);
    snprintf(data, n, "%s", a ? a : "/nextdosvault/dune2/dune.pak");
    char *s = strrchr(data, '/');
    if (s) *s = 0;
    a = ng_arg("saves", 0);
    snprintf(saves, n, "%s", a ? a : data);
}
const char *next_option(const char *key)
{
    const char *a; size_t k = strlen(key);
    for (int i = 0; (a = ng_arg("arg", i)); i++) if (!strncmp(a, key, k) && a[k] == '=') return a + k + 1;
    return 0;
}
void next_perf(void)
{
    static int on = -1, turns, slow; static uint32_t last, from, worst;
    extern void *_sbrk(int);
    uint32_t now = NG_US, us = now - last;
    if (on < 0) { on = next_option("perf") != 0; from = last = now; return; }
    if (!on) return;
    last = now; turns++;
    if (us > worst) worst = us;
    if (us > 33333) slow++;
    if (now - from >= 5000000) {
        char t[80];
        snprintf(t, sizeof t, "%u turns/s, longest %u ms, %d over 33, memory to %u KB", (unsigned)(turns / 5), (unsigned)(worst / 1000), slow, (unsigned)_sbrk(0) >> 10);
        ng_log(t);
        from = now; turns = slow = 0; worst = 0;
    }
}
