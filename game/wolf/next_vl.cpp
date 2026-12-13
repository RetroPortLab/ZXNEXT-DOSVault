// NEXTDOSVAULT: the picture (this stands in for id_vl.cpp, and has the fizzle
// fade of id_vh.cpp).
//
// The game draws into one picture of 320 x 200 colour numbers, which goes to
// the screen as it is, so a change of the palette costs no drawing.  The
// screen keeps the picture before it until then: that is what the fizzle fade
// works on.
//
// Adapted from Wolf4SDL / Intenseflow (id Software, Moritz Kroll, Fabian
// Greffrath and others).  GPL-2.0 or later
#include "wl_def.h"
#include "next_wolf.h"

static byte pixels[320 * 200] __attribute__((aligned(32)));
static SDL_Surface surface = { 320, 200, 320, pixels };
SDL_Surface *const screenBuffer = &surface;

boolean  screenfaded;
unsigned bordercolor;
static SDL_Color palette1[256], palette2[256];
SDL_Color curpal[256];

#define RGB(r, g, b) {(r)*255/63, (g)*255/63, (b)*255/63, 255}
static const SDL_Color wolfpal[256] = {
    #include "wolfpal.inc"
};
static const SDL_Color sodpal[256] = {
    #include "sodpal.inc"
};
SDL_Color gamepal[256];     // the palette of the game version

static void send_palette(void)
{
    static byte rgb[768];
    for (int i = 0; i < 256; i++) { rgb[i * 3] = curpal[i].r; rgb[i * 3 + 1] = curpal[i].g; rgb[i * 3 + 2] = curpal[i].b; }
    ng_palette(rgb);
}

void VL_Shutdown(void) {}

void VL_SetVGAPlaneMode(void)
{
    memcpy(gamepal, gamelayout->spear ? sodpal : wolfpal, sizeof(gamepal));
    memcpy(curpal, gamepal, sizeof(curpal));
    send_palette();

    pixelangle = (short *) malloc(screenWidth * sizeof(short));
    CHECKMALLOCRESULT(pixelangle);
    wallheight = (int *) malloc(screenWidth * sizeof(int));
    CHECKMALLOCRESULT(wallheight);
}

// ------------------------------------------------------------ surfaces
SDL_Surface *next_surface(int w, int h)
{
    SDL_Surface *s = (SDL_Surface *) malloc(sizeof(SDL_Surface) + w * h);
    CHECKMALLOCRESULT(s);
    s->w = s->pitch = w;
    s->h = h;
    s->pixels = (uint8_t *) (s + 1);
    return s;
}

// ------------------------------------------------------------ to the screen
static void wait_blank(void)
{
    uint32_t t = NG_US;
    while (!(NG_VBLANK & 1) && NG_US - t < 25000) ;
}

// A game that keeps up with the screen waits for it; one that doesn't would
// lose more by the wait than the tear costs.
void VL_Flip(void)
{
    static uint32_t last;
    if (NG_US - last < 15000) wait_blank();
    last = NG_US;
    ng_show(pixels, 0);
}

void VL_SetPalette(SDL_Color *palette, bool forceupdate)
{
    memcpy(curpal, palette, sizeof(curpal));
    if (forceupdate) wait_blank();
    send_palette();
    if (forceupdate) ng_show(pixels, 0);
}
void VL_GetPalette(SDL_Color *palette) { memcpy(palette, curpal, sizeof(curpal)); }

void VL_ConvertPalette(byte *srcpal, SDL_Color *destpal, int numColors)
{
    for (int i = 0; i < numColors; i++)
    {
        destpal[i].r = *srcpal++ * 255 / 63;
        destpal[i].g = *srcpal++ * 255 / 63;
        destpal[i].b = *srcpal++ * 255 / 63;
    }
}

void VL_FillPalette(int red, int green, int blue)
{
    SDL_Color pal[256];
    for (int i = 0; i < 256; i++)
    {
        pal[i].r = red;
        pal[i].g = green;
        pal[i].b = blue;
        pal[i].a = 255;
    }
    VL_SetPalette(pal, true);
}

void VL_GetColor(int color, int *red, int *green, int *blue)
{
    *red = curpal[color].r;
    *green = curpal[color].g;
    *blue = curpal[color].b;
}

static byte between(int from, int to, int i, int steps) { return from + (to - from) * i / steps; }

void VL_FadeOut(int start, int end, int red, int green, int blue, int steps)
{
    red = red * 255 / 63;
    green = green * 255 / 63;
    blue = blue * 255 / 63;

    VL_GetPalette(palette1);
    memcpy(palette2, palette1, sizeof(palette2));
    for (int i = 0; i < steps; i++)
    {
        for (int j = start; j <= end; j++)
        {
            palette2[j].r = between(palette1[j].r, red, i, steps);
            palette2[j].g = between(palette1[j].g, green, i, steps);
            palette2[j].b = between(palette1[j].b, blue, i, steps);
        }
        VL_SetPalette(palette2, true);
    }
    VL_FillPalette(red, green, blue);
    screenfaded = true;
}

void VL_FadeIn(int start, int end, SDL_Color *palette, int steps)
{
    VL_GetPalette(palette1);
    memcpy(palette2, palette1, sizeof(palette2));
    for (int i = 0; i < steps; i++)
    {
        for (int j = start; j <= end; j++)
        {
            palette2[j].r = between(palette1[j].r, palette[j].r, i, steps);
            palette2[j].g = between(palette1[j].g, palette[j].g, i, steps);
            palette2[j].b = between(palette1[j].b, palette[j].b, i, steps);
        }
        VL_SetPalette(palette2, true);
    }
    VL_SetPalette(palette, true);
    screenfaded = false;
}

// ------------------------------------------------------------ the fizzle fade
// Every pixel once, in the order of a 17-bit shift register, from the new
// picture straight to the screen.  Returns true if aborted.
boolean FizzleFade(SDL_Surface *source, int x1, int y1, unsigned width, unsigned height, unsigned frames, boolean abortable)
{
    const unsigned pixperframe = width * height / frames;
    uint32_t rndval = 0, frame;
    volatile uint8_t *to = NG_FRAME + y1 * 320 + x1;
    const byte *from = source->pixels + y1 * 320 + x1;

    IN_StartAck();
    frame = GetTimeCount();
    do
    {
        IN_ProcessEvents();
        if (abortable && IN_CheckAck())
        {
            VL_Flip();
            return true;
        }
        for (unsigned p = 0; p < pixperframe; )
        {
            unsigned x = rndval >> 8, y = rndval & 255;
            rndval = (rndval >> 1) ^ (rndval & 1 ? 0 : 0x12000);
            if (x < width && y < height)
            {
                to[y * 320 + x] = from[y * 320 + x];
                p++;
            }
            if (!rndval)                    // the whole sequence
            {
                VL_Flip();
                return false;
            }
        }
        frame++;
        Delay(frame - GetTimeCount());      // don't go too fast
    } while (1);
}

// ------------------------------------------------------------ drawing
void VL_Plot(int x, int y, int color)
{
    assert((unsigned) x < screenWidth && (unsigned) y < screenHeight);
    pixels[y * 320 + x] = color;
}

byte VL_GetPixel(int x, int y)
{
    assert((unsigned) x < screenWidth && (unsigned) y < screenHeight);
    return pixels[y * 320 + x];
}

void VL_Hlin(unsigned x, unsigned y, unsigned width, int color)
{
    assert(x + width <= screenWidth && y < screenHeight);
    memset(pixels + y * 320 + x, color, width);
}

void VL_Vlin(int x, int y, int height, int color)
{
    assert((unsigned) x < screenWidth && y >= 0 && (unsigned) y + height <= screenHeight);
    for (byte *p = pixels + y * 320 + x; height-- > 0; p += 320) *p = color;
}

void VL_BarScaledCoord(int x, int y, int width, int height, int color)
{
    assert(x >= 0 && (unsigned) x + width <= screenWidth && y >= 0 && (unsigned) y + height <= screenHeight);
    for (byte *p = pixels + y * 320 + x; height-- > 0; p += 320) memset(p, color, width);
}

// a picture as the VGA had it: its every fourth pixel together, four times
void VL_MemToLatch(byte *source, int width, int height, SDL_Surface *dest, int x, int y)
{
    assert(x >= 0 && x + width <= dest->w && y >= 0 && y + height <= dest->h);
    for (int plane = 0; plane < 4; plane++)
        for (int j = 0; j < height; j++)
        {
            byte *p = dest->pixels + (y + j) * dest->pitch + x + plane;
            for (int i = 0; i < width >> 2; i++, p += 4) *p = *source++;
        }
}

void VL_MemToScreenScaledCoord(byte *source, int width, int height, int destx, int desty)
{
    VL_MemToLatch(source, width, height, &surface, destx, desty);
}

// a part of one: from (srcx, srcy) on
void VL_MemToScreenScaledCoord(byte *source, int origwidth, int origheight, int srcx, int srcy,
                               int destx, int desty, int width, int height)
{
    assert(destx >= 0 && (unsigned) destx + width <= screenWidth && desty >= 0 && (unsigned) desty + height <= screenHeight);
    for (int j = 0; j < height; j++)
        for (int i = 0; i < width; i++)
            pixels[(j + desty) * 320 + i + destx] = source[((j + srcy) * (origwidth >> 2) + ((i + srcx) >> 2))
                + ((i + srcx) & 3) * (origwidth >> 2) * origheight];
}

void VL_LatchToScreenScaledCoord(SDL_Surface *source, int xsrc, int ysrc, int width, int height, int xdest, int ydest)
{
    assert(xdest >= 0 && (unsigned) xdest + width <= screenWidth && ydest >= 0 && (unsigned) ydest + height <= screenHeight);
    for (int j = 0; j < height; j++)
        memcpy(pixels + (ydest + j) * 320 + xdest, source->pixels + (ysrc + j) * source->pitch + xsrc, width);
}
