// NEXTDOSVAULT: the system under Chocolate Doom
// GPL-2.0 or later
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <sys/stat.h>
#include "doomtype.h"
#include "i_system.h"
#include "i_timer.h"
#include "i_endoom.h"
#include "i_joystick.h"
#include "m_argv.h"
#include "m_controls.h"
#include "m_misc.h"
#include "z_zone.h"
#include "ngame.h"
#include "port.h"

// ------------------------------------------------------------ memory
extern char __heap_start[], __heap_end[];
byte *I_ZoneBase(int *size)
{
    *size = (__heap_end - __heap_start) & ~15;
    return (byte *) __heap_start;
}

// ------------------------------------------------------------ time
static uint32_t tic_base;
int I_GetTimeMS(void) { return NG_MS; }
int I_GetTime(void) { return (NG_MS - tic_base) * TICRATE / 1000; }
void I_Sleep(int ms) { uint32_t t = NG_MS; while (NG_MS - t < (uint32_t) ms) ; }
void I_WaitVBL(int count) { I_Sleep((count * 1000) / 70); }
void I_InitTimer(void) { tic_base = NG_MS; }

// ------------------------------------------------------------ the end
typedef struct exit_s { atexit_func_t func; boolean on_error; struct exit_s *next; } exit_t;
static exit_t *exit_funcs;

void I_AtExit(atexit_func_t func, boolean run_on_error)
{
    exit_t *e = malloc(sizeof(*e));
    e->func = func;
    e->on_error = run_on_error;
    e->next = exit_funcs;
    exit_funcs = e;
}

static void run_exits(boolean error)
{
    while (exit_funcs)
    {
        exit_t *e = exit_funcs;
        exit_funcs = e->next;                // (an error in one doesn't run it again)
        if (!error || e->on_error) e->func();
    }
}

void I_Quit(void)
{
    run_exits(false);
    fflush(stdout);
    irq_off();
    ng_exit(0);
}

void I_Error(const char *error, ...)
{
    static char msg[256];
    static boolean already;
    char *m = msg;
    va_list a;
    va_start(a, error);
    M_vsnprintf(msg, sizeof(msg), error, a);
    va_end(a);
    if (!already)
    {
        already = true;
        run_exits(true);
    }
    irq_off();
    // (the menu shows one short line; the log has more of it)
    while (*m == '\n') m++;
    for (char *c = m; *c; c++) if (*c == '\n') *c = ' ';
    ng_exit(m);
}

void __attribute__((used)) abort(void) { I_Error("abort"); }
void __attribute__((used)) __assert_func(const char *file, int line, const char *func, const char *what) { I_Error("%s line %d: %s", file, line, what); }

// ------------------------------------------------------------ the rest
void I_Init(void) {}
boolean I_ConsoleStdout(void) { return true; }
ticcmd_t *I_BaseTiccmd(void) { static ticcmd_t none; return &none; }
void I_Tactile(int on, int off, int total) {}
void I_BindVariables(void) {}
void I_Endoom(byte *data) {}
void I_PrintBanner(const char *text) { printf("%s\n", text); }
void I_PrintDivider(void) {}
void I_PrintStartupBanner(const char *game) { printf("%s\n", game); }
void *I_Realloc(void *ptr, size_t size) { return realloc(ptr, size); }

// what a null pointer found in a DOS PC's memory (some demos depend on it)
boolean I_GetMemoryValue(unsigned int offset, void *value, int size)
{
    static const unsigned char dos[10] = { 0x57, 0x92, 0x19, 0x00, 0xF4, 0x06, 0x70, 0x00, 0x16, 0x00 };
    if (offset + size > sizeof(dos)) return false;
    memcpy(value, dos + offset, size);
    return true;
}

int use_analog, joystick_turn_sensitivity, joystick_move_sensitivity, joystick_look_sensitivity;
void I_InitJoystick(void) {}
void I_ShutdownJoystick(void) {}
void I_UpdateJoystick(void) {}
void I_BindJoystickVariables(void) {}

// ------------------------------------------------------------ interrupts
void (*port_net_tick)(void);
static void irq(uint32_t cause)
{
    if (cause == 7) { NG_TIMER_ACK = 1; opl_tick(); if (port_net_tick) port_net_tick(); }
    else mixer_irq();
}

void port_irq_start(void)
{
    if (ng_irq) return;
    ng_irq = irq;
    __asm__ volatile("csrw 0xBC0, %0" :: "r"(1));       // of the outside ones, the sound's
    ng_irq_on((1 << 7) | (1 << 11));
}

// ------------------------------------------------------------ files
int mkdir(const char *path, mode_t mode) { errno = EEXIST; return -1; }     // (the menu makes the folders)

// there is no rename on the card's side: copied, then the first one deleted
int rename(const char *from, const char *to)
{
    int a = ng_open(from, NG_RD), b, n;
    uint32_t at = 0, size;
    byte *buf;
    if (a < 0) { errno = ENOENT; return -1; }
    size = ng_size(a);
    b = ng_open(to, NG_WR);
    if (b < 0) { ng_close(a); errno = EIO; return -1; }
    buf = Z_Malloc(16384, PU_STATIC, 0);
    while (at < size)
    {
        n = ng_read(a, at, buf, size - at < 16384 ? size - at : 16384);
        if (n <= 0 || ng_write(b, at, buf, n) != n) break;
        at += n;
    }
    Z_Free(buf);
    ng_close(a);
    ng_close(b);
    if (at != size) { errno = EIO; return -1; }
    ng_delete(from);
    return 0;
}

// ------------------------------------------------------------ the start
extern void D_DoomMain(void);

static boolean is_deh(const char *s)
{
    size_t n = strlen(s);
    return n > 4 && !strcasecmp(s + n - 4, ".deh");
}

int main(int argc, char **argv)
{
    static char *args[48] = { "game" };
    int n = 1;
    const char *a;
    if ((a = ng_arg("data", 0))) { args[n++] = "-iwad"; args[n++] = (char *) a; }
    // the add-ons: levels and graphics, then changes to the program
    for (int deh = 0; deh < 2; deh++)
    {
        boolean first = true;
        for (int i = 0; (a = ng_arg("addon", i)) && n < 20; i++)
        {
            if (is_deh(a) != deh) continue;
            if (first) args[n++] = deh ? "-deh" : "-merge";
            first = false;
            args[n++] = (char *) a;
        }
    }
    args[n++] = "-dehlump";
    for (int i = 0; (a = ng_arg("arg", i)) && n < 47; i++) args[n++] = (char *) a;      // (a network game's, and for tests)
    key_prevweapon = '[';        // (what the pads' weapon buttons send)
    key_nextweapon = ']';
    port_keys();
    myargc = n;
    myargv = args;
    D_DoomMain();
    return 0;
}
