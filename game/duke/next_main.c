// NEXTDOSVAULT: the start, the files and the menu's settings for Duke Nukem 3D
// GPL-2.0 or later
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "next_duke.h"

const char *next_data = "/nextdosvault/duke3d/duke3d.grp";

__attribute__((used)) void abort(void) { ng_exit("abort"); }
__attribute__((used)) void __assert_func(const char *file, int line, const char *func, const char *what)
{
    static char t[100];
    const char *f = strrchr(file, '/');
    snprintf(t, sizeof(t), "%s line %d: %s", f ? f + 1 : file, line, what);
    ng_exit(t);
}

static char saves[200] = "/nextdosvault/duke3d";

// a name without a folder is a file that the game made itself
static const char *own_path(const char *name)
{
    static char p[300];
    if (name[0] == '/') return name;
    snprintf(p, sizeof(p), "%s/%s", saves, name);
    return p;
}
int next_open(const char *name, int flags, ...) { return open(own_path(name), flags, 0666); }
FILE *next_fopen(const char *name, const char *mode) { return fopen(own_path(name), mode); }

// ------------------------------------------------------------ interrupts
static void irq(uint32_t cause)
{
    if (cause == 7) { NG_TIMER_ACK = 1; opl_tick(); }
    else mixer_irq();
}
void port_irq_start(void)
{
    if (ng_irq) return;
    ng_irq = irq;
    __asm__ volatile("csrw 0xBC0, %0" :: "r"(1));       // of the outside ones, the sound's
    ng_irq_on((1 << 7) | (1 << 11));
}

int main(int argc, char **argv)
{
    static char *args[32] = { (char *) "duke3d" };
    int n = 1;
    const char *a;
    if ((a = ng_arg("data", 0))) next_data = a;
    if ((a = ng_arg("saves", 0))) snprintf(saves, sizeof(saves), "%s", a);
    for (int i = 0; (a = ng_arg("arg", i)) && n < 31; i++) args[n++] = (char *) a;      // (for tests)
    next_music_start();
    return duke_main(n, args);
}