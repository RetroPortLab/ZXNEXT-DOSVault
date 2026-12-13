// NEXTDOSVAULT: the picture
// GPL-2.0 or later
#include <string.h>
#include "doomtype.h"
#include "i_input.h"
#include "i_system.h"
#include "i_timer.h"
#include "i_video.h"
#include "m_config.h"
#include "v_diskicon.h"
#include "v_video.h"
#include "w_wad.h"
#include "z_zone.h"
#include "tables.h"
#include "ngame.h"
#include "port.h"

static pixel_t screen[SCREENWIDTH * SCREENHEIGHT] __attribute__((aligned(32)));
pixel_t *I_VideoBuffer = screen;
static byte palette[768];

boolean screenvisible = true, screensaver_mode;
int usegamma, vanilla_keyboard_mapping, usemouse = 1, png_screenshots;
int screen_width = 320, screen_height = 200, fullscreen = 1, aspect_ratio_correct, integer_scaling;
int smooth_pixel_scaling, vga_porch_flash, force_software_renderer;
char *video_driver = "", *window_position = "";
unsigned int joywait;

void I_InitGraphics(void)
{
    V_RestoreBuffer();
    memset(screen, 0, sizeof(screen));
    I_SetPalette(W_CacheLumpName("PLAYPAL", PU_CACHE));      // (Heretic leaves the first one to us)
}

void I_SetPalette(byte *p)
{
    for (int i = 0; i < 768; i++) palette[i] = gammatable[usegamma][p[i]];
    ng_palette(palette);
}

int I_GetPaletteIndex(int r, int g, int b)
{
    int best = 0, diff = INT_MAX;
    for (int i = 0; i < 256; i++)
    {
        int dr = r - palette[i * 3], dg = g - palette[i * 3 + 1], db = b - palette[i * 3 + 2];
        int d = dr * dr + dg * dg + db * db;
        if (d < diff) { best = i; diff = d; }
    }
    return best;
}

// The picture is copied to the screen in the vertical blank while the game
// keeps its full 35 pictures a second; slower than that the wait would cost
// more than the tear it hides.
void I_FinishUpdate(void)
{
    static int last;
    int tic = I_GetTime();
    if (tic - last <= 1) while (!(NG_VBLANK & 1) && I_GetTime() == tic) ;
    last = tic;
    ng_show(screen, 0);
}

void I_UpdateNoBlit(void) {}
void I_ReadScreen(pixel_t *scr) { memcpy(scr, screen, sizeof(screen)); }
void I_BeginRead(void) {}

void I_StartFrame(void)
{
    static uint32_t before;
    static int menu;
    uint32_t s = NG_SETTINGS;
    int m = port_in_menu();
    if (menu && !m) port_save_settings();
    menu = m;
    if (s != before) { port_settings(s, before); before = s; }
}

void I_BindVideoVariables(void)
{
    M_BindIntVariable("usegamma", &usegamma);
}

void I_GraphicsCheckCommandLine(void) {}
void I_ShutdownGraphics(void) {}
void I_SetWindowTitle(const char *title) {}
void I_InitWindowTitle(void) {}
void I_RegisterWindowIcon(const unsigned int *icon, int width, int height) {}
void I_InitWindowIcon(void) {}
void I_CheckIsScreensaver(void) {}
void I_SetGrabMouseCallback(grabmouse_callback_t func) {}
void I_DisplayFPSDots(boolean on) {}
void I_EnableLoadingDisk(int x, int y) {}
void I_GetWindowPosition(int *x, int *y, int w, int h) { *x = *y = 0; }
void V_EnableLoadingDisk(const char *lump, int x, int y) {}
void V_BeginRead(size_t n) {}
void V_DrawDiskIcon(void) {}
void V_RestoreDiskBackground(void) {}
