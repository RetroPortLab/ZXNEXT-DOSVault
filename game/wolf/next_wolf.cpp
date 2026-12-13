// NEXTDOSVAULT: the start, the time, the files and the menu's settings for
// Wolfenstein 3D (and datadir.cpp's part: the game's files are where the menu
// found the first of them)
// GPL-2.0 or later
#include <errno.h>
#include <sys/stat.h>
#include "wl_def.h"
#include "next_wolf.h"

// ------------------------------------------------------------ time
uint32_t SDL_GetTicks(void) { return NG_MS; }
void SDL_Delay(uint32_t ms) { uint32_t t = NG_MS; while (NG_MS - t < ms) ; }

// ------------------------------------------------------------ files
const char *datadirs[MAXDATADIRS];
int numdatadirs;
const char *datadir = "/nextdosvault/wolf3d";
static char missing[80];

char *DataFilePath(const char *name, const char *ext)
{
    size_t n = strlen(datadir) + strlen(name) + strlen(ext) + 2;
    char *p = (char *) malloc(n);
    CHECKMALLOCRESULT(p);
    snprintf(p, n, "%s/%s%s", datadir, name, ext);
    return p;
}

void BuildDataDirList(void) { datadirs[0] = datadir; numdatadirs = 1; }

static bool hasfile(const char *name, const char *ext)
{
    char *p = DataFilePath(name, ext);
    int h = ng_open(p, NG_RD);
    if (h >= 0) ng_close(h);
    else if (!missing[0]) snprintf(missing, sizeof(missing), "%s", p);
    free(p);
    return h >= 0;
}

bool DataSetComplete(const char *dir, const char *ext, const char *graphext)
{
    static const char *const extfiles[] = { "vswap.", "maphead." };
    static const char *const graphfiles[] = { "vgahead.", "vgagraph.", "vgadict.", "audiohed.", "audiot." };
    missing[0] = 0;
    if (!hasfile("maptemp.", ext))
    {
        missing[0] = 0;
        if (!hasfile("gamemaps.", ext)) return false;
    }
    missing[0] = 0;
    for (size_t i = 0; i < lengthof(extfiles); i++) if (!hasfile(extfiles[i], ext)) return false;
    for (size_t i = 0; i < lengthof(graphfiles); i++) if (!hasfile(graphfiles[i], graphext)) return false;
    return true;
}

// (for the message when they are not all there)
char *DataDirListString(void) { return missing; }

void SetupConfigDir(void) {}
const char *ConfigFilePath(void)
{
    static char path[300];
    snprintf(path, sizeof(path), "%s/%s", configdir, "wolf3d.cfg");
    return path;
}

extern "C" int stat(const char *path, struct stat *s)
{
    int h = ng_open(path, NG_RD);
    memset(s, 0, sizeof(*s));
    if (h < 0) { errno = ENOENT; return -1; }
    s->st_mode = S_IFREG;
    s->st_size = ng_size(h);
    ng_close(h);
    return 0;
}

extern "C" __attribute__((used)) void __assert_func(const char *file, int line, const char *func, const char *what)
{
    const char *f = strrchr(file, '/');
    Quit("%s line %d: %s", f ? f + 1 : file, line, what);
    for (;;) ;
}
extern "C" __attribute__((used)) void abort(void) { ng_exit("abort"); }

// ------------------------------------------------------------ the menu's settings
// size 3 .. 11 there: 10 is the whole width above the status bar, 11 the
// whole screen, and the game has two steps for each of the others
bool next_redraw;
static void set_size(int size)
{
    int v = size >= 11 ? 21 : size * 2;
    if (v == viewsize) return;
    NewViewSize(v);
    next_redraw = true;         // (by PlayLoop, if a level is on)
}

extern SDL_Color curpal[256];
static uint32_t before;
static boolean ready;

void next_settings(void)
{
    uint32_t now = NG_SETTINGS, changed = now ^ before;
    if (!ready || !changed) return;
    before = now;
    if (changed & NG_SET_RUN) always_run = (now & NG_SET_RUN) != 0;
    if (changed & 0x47) VL_SetPalette(curpal, false);      // (the brightness)
    if ((changed & 0xF00) && NG_SET_SIZE(now)) set_size(NG_SET_SIZE(now));
}

// the game's settings are read: the core's menu has the last word on these
void next_first_settings(void)
{
    before = NG_SETTINGS;
    always_run = (before & NG_SET_RUN) != 0;
    if (NG_SET_SIZE(before)) viewsize = NG_SET_SIZE(before) >= 11 ? 21 : NG_SET_SIZE(before) * 2;
    ready = true;
}

// ------------------------------------------------------------ the start
extern "C" int main(int, char **)
{
    static char *args[32] = { (char *) "game" };
    static char ext[5];
    int n = 1;
    const char *a, *dot;
    if ((a = ng_arg("dir", 0))) datadir = a;
    snprintf(configdir, sizeof(configdir), "%s", (a = ng_arg("saves", 0)) ? a : datadir);
    if ((a = ng_arg("data", 0)) && (dot = strrchr(a, '.')))
    {
        for (int i = 0; i < 3 && dot[i + 1]; i++) ext[i] = tolower((unsigned char) dot[i + 1]);
        if (!strncmp(ext, "sd", 2) && ext[2] >= '1' && ext[2] <= '3')
        {
            args[n++] = (char *) "--mission";
            args[n++] = ext + 2;
        }
        else
        {
            args[n++] = (char *) "--game";
            args[n++] = ext;
        }
    }
    for (int i = 0; (a = ng_arg("arg", i)) && n < 31; i++) args[n++] = (char *) a;      // (for tests)
    return wolf_main(n, args);
}
