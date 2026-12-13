// NEXTDOSVAULT: the picture, the keys, the mouse and the time for the Build
// engine (this stands in for display.c)
//
// The engine draws into one picture of 320 x 200 colour numbers, which goes
// to the screen as it is.
//
// After Ryan C. Gordon's SDL driver for BUILD.  This file is not a part of Ken
// Silverman's original release.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "platform.h"
#include "build.h"
#include "display.h"
#include "fixedPoint_math.h"
#include "engine.h"
#include "draw.h"
#include "cache.h"
#include "next_duke.h"

int32_t xres, yres, bytesperline, imageSize, maxpages;
uint8_t *frameplace, *frameoffset;
uint8_t *screen, vesachecked;
int32_t buffermode, origbuffermode, linearmode;
uint8_t permanentupdate, vgacompatible;
int32_t total_render_time = 1, total_rendered_frames;
uint8_t lastPalette[768];

static uint8_t pixels[320 * 200] __attribute__((aligned(32)));

// ------------------------------------------------------------ the mode
void getvalidvesamodes(void)
{
    validmodecnt = 1;
    validmode[0] = 0;
    validmodexdim[0] = 320;
    validmodeydim[0] = 200;
    vidoption = 1;
}

int32_t _setgamemode(uint8_t davidoption, int32_t daxdim, int32_t daydim)
{
    static int32_t look1[200 * 4], look2[200 * 4];
    getvalidvesamodes();
    setupmouse();
    xdim = xres = 320;
    ydim = yres = 200;
    bytesperline = 320;
    vesachecked = vgacompatible = linearmode = 1;
    activepage = visualpage = 0;
    frameoffset = frameplace = pixels;
    horizlookup = look1;
    horizlookup2 = look2;
    for (int i = 0; i <= ydim; i++) ylookup[i] = i * 320;
    horizycent = (ydim * 4) >> 1;
    oxyaspect = oxdimen = oviewingrange = -1;       // (drawrooms works all out again)
    setBytesPerLine(bytesperline);
    setview(0, 0, xdim - 1, ydim - 1);
    setbrightness(curbrightness, palette);
    if (searchx < 0) { searchx = halfxdimen; searchy = ydimen >> 1; }
    qsetmode = 200;
    return 0;
}

void _platform_init(int argc, char **argv, const char *title, const char *icon) { _argc = argc; _argv = argv; }
void setvmode(int mode) {}
void _uninitengine(void) {}
void *_getVideoBase(void) { return pixels; }
void _updateScreenRect(int32_t x, int32_t y, int32_t w, int32_t h) { ng_show(pixels, 0); }

// A game that keeps up with the screen waits for it; one that doesn't would
// lose more by the wait than the tear costs.
void _nextpage(void)
{
    static uint32_t last;
    _handle_events();
    if (NG_US - last < 15000) { uint32_t t = NG_US; while (!(NG_VBLANK & 1) && NG_US - t < 25000) ; }
    last = NG_US;
    ng_show(pixels, 0);
    total_rendered_frames++;
}

// 4 bytes a colour: blue, green, red (0 .. 63), nothing
int VBE_setPalette(uint8_t *p)
{
    static uint8_t rgb[768];
    for (int i = 0; i < 256; i++, p += 4)
        for (int c = 0; c < 3; c++)
        {
            int v = p[2 - c] & 63;
            rgb[i * 3 + c] = v << 2 | v >> 4;
        }
    ng_palette(rgb);
    return 1;
}
int VBE_getPalette(int32_t start, int32_t num, uint8_t *to) { return 1; }

int screencapture(char *filename, uint8_t inverseit) { return 0; }
uint8_t readpixel(uint8_t *at) { return *at; }
void drawpixel(uint8_t *at, uint8_t pixel) { *at = pixel; }

// (the editor's 16-colour screen)
void setcolor16(uint8_t col) {}
void drawpixel16(int32_t offset) {}
void fillscreen16(int32_t offset, int32_t color, int32_t blocksize) {}
void drawline16(int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint8_t c) {}
void clear2dscreen(void) {}

// ------------------------------------------------------------ keys and mouse
static int lastkey, mouse_x, mouse_y, held, clicked;
static uint8_t fresh[256];              // pressed since the game last looked
uint8_t _readlastkeyhit(void) { return lastkey; }
static void key_byte(int b) { lastkey = b; keyhandler(); }
static void key_send(int c, int down)
{
    if (c & 0x80) key_byte(0xE0);
    key_byte((c & 0x7F) | (down ? 0 : 0x80));
}

void _handle_events(void)
{
    static ng_event kept;
    static int waiting;
    ng_event n;
    next_fx_done();
    memset(fresh, 0, sizeof(fresh));
    while (waiting || ng_event_get(&n))
    {
        if (waiting) { n = kept; waiting = 0; }
        if (n.type == NG_EV_KEY)
        {
            // a key pressed and let go between two looks counts too: it goes
            // up at the next one
            int c = n.code & 0xFF;
            if (!n.down && fresh[c]) { kept = n; waiting = 1; return; }
            if (n.down) fresh[c] = 1;
            if (c == 0xC6) { key_byte(0x59 | (n.down ? 0 : 0x80)); continue; }      // Pause
            next_key(c, n.down, key_send);
        }
        else if (n.type == NG_EV_MOUSE)
        {
            mouse_x += n.dx;
            mouse_y -= n.dy;
            clicked |= n.buttons & ~held;
            held = n.buttons;
        }
    }
}

int setupmouse(void) { mouse_x = mouse_y = 0; moustat = 1; return 1; }
void readmousexy(short *x, short *y)
{
    if (x) *x = mouse_x << 2;
    if (y) *y = mouse_y << 2;
    mouse_x = mouse_y = 0;
}
void readmousebstatus(short *b)
{
    if (b) *b = held | clicked;
    clicked = 0;
}

void _idle(void) { _handle_events(); }
void initkeys(void) {}
void uninitkeys(void) {}

// the pads come as keys, as the menu's Controls page says
void _joystick_init(void) {}
void _joystick_deinit(void) {}
int _joystick_update(void) { return 0; }
int _joystick_axis(int axis) { return 0; }
int _joystick_hat(int hat) { return -1; }
int _joystick_button(int button) { return 0; }

// ------------------------------------------------------------ the time
static int ticspersec;
static uint32_t lastsample;
static void (*usertimer)(void);

void (*installusertimercallback(void (*f)(void)))(void)
{
    void (*old)(void) = usertimer;
    usertimer = f;
    return old;
}

static uint32_t tics(void) { return (uint64_t) NG_MS * ticspersec / 1000; }
int inittimer(int n)
{
    if (ticspersec) return 0;
    ticspersec = n;
    lastsample = tics();
    usertimer = NULL;
    return 0;
}
void uninittimer(void) { ticspersec = 0; }
int gettimerfreq(void) { return ticspersec; }
uint32_t getticks(void) { return NG_MS; }

void sampletimer(void)
{
    if (!ticspersec) return;
    int n = tics() - lastsample;
    if (n <= 0) return;
    totalclock += n;
    lastsample += n;
    if (usertimer) while (n--) usertimer();
}