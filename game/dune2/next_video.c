/* NEXTDOSVAULT: the picture, the pointer, the keys and the pads for Dune II:
   what a video driver is in OpenDUNE (engine/video/video.h).
   GPL-2.0 or later

   The pointer is the mouse's.  The cursor keys and a pad's directions (they come
   as the same keys) move it too, faster the longer they are held; with CAPS SHIFT,
   or the pad's button for it, they move the view of the map instead.  The buttons
   are SYMBOL SHIFT and GRAPH, or the keypad's 0 and full stop (a pad's: header.inc) */
#include <string.h>
#include "types.h"
#include "next_dune.h"
#include "engine/video/video.h"
#include "engine/gfx.h"
#include "engine/input/input.h"
#include "engine/input/mouse.h"

#define SPARE_LINES 4                                   /* below the picture: the ground shakes */
static uint8_t frame[320 * (200 + SPARE_LINES)] __attribute__((aligned(32)));
static uint8_t rgb[768];
static int new_palette, repaint, offset;

/* ------------------------------------------------------------ the pointer */
static int mx, my, min_x, max_x = 319, min_y, max_y = 199, moved;
static uint8_t mouse_b, key_b;                          /* the buttons down: the mouse's, the keys' */
static uint8_t held;                                    /* the directions down: 1 left, 2 right, 4 up, 8 down */
static uint8_t shift;
static uint32_t held_ms, held_for, scroll_ms;
static int part_x, part_y;

static void pointer(void)
{
    int b = mouse_b | key_b;
    moved = 0;
    Mouse_EventHandler(mx, my, b & 1, (b & 2) != 0);
}
static void move(int dx, int dy)
{
    mx += dx; my += dy;
    if (mx > max_x) mx = max_x;
    if (mx < min_x) mx = min_x;
    if (my > max_y) my = max_y;
    if (my < min_y) my = min_y;
}
void Video_Mouse_SetPosition(uint16 x, uint16 y) { mx = x; my = y; moved = 1; }
void Video_Mouse_SetRegion(uint16 minX, uint16 maxX, uint16 minY, uint16 maxY)
{
    min_x = minX; max_x = maxX; min_y = minY; max_y = maxY;
    move(0, 0);
    moved = 1;
}

/* 60 pixels a second at first, 260 after half a second; or the map, a square at a time */
static void steer(void)
{
    uint32_t now = NG_MS, ms = now - held_ms;
    if (!held) return;
    if (shift) {
        static const uint8_t way[16] = { 0, 0x5C, 0x66, 0, 0x60, 0x5B, 0x65, 0x60, 0x62, 0x5D, 0x67, 0x62, 0, 0x5C, 0x66, 0 };
        held_ms = now; held_for = 0;
        if (now - scroll_ms < 90 || Input_IsInputAvailable()) return;
        scroll_ms = now;
        if (way[held]) { Input_HandleInput(way[held]); Input_HandleInput(way[held] | 0x800); }
        return;
    }
    if (!ms) return;
    held_ms = now;
    if (ms > 50) ms = 50;
    held_for += ms;
    int speed = held_for >= 550 ? 260 : held_for < 60 ? 60 : 60 + (held_for - 60) * 200 / 490;
    int step = speed * 256 * (int)ms / 1000;
    part_x += (held & 2 ? step : 0) - (held & 1 ? step : 0);
    part_y += (held & 8 ? step : 0) - (held & 4 ? step : 0);
    int dx = part_x / 256, dy = part_y / 256;
    part_x -= dx * 256; part_y -= dy * 256;
    if (dx || dy) { move(dx, dy); moved = 1; }
}

/* ------------------------------------------------------------ the keys */
static void key(int code, int down)
{
    int low = code & 0x7F, ext = code & 0x80, b = 0, d = 0;
    if (ext) switch (low) {
        case 0x4B: d = 1; break;
        case 0x4D: d = 2; break;
        case 0x48: d = 4; break;
        case 0x50: d = 8; break;
        case 0x2A: case 0x36: return;                   /* (a keyboard's own, around its cursor keys) */
    }
    if (d) {
        if (down) { if (!held) { held_ms = NG_MS; held_for = 0; part_x = part_y = 0; } held |= d; }
        else held &= ~d;
        return;
    }
    if (low == 0x1D || code == 0x52) b = 1;
    if (low == 0x38 || code == 0x53) b = 2;
    if (b) {
        if (down) key_b |= b; else key_b &= ~b;
        pointer();
        return;
    }
    if (low == 0x2A || low == 0x36) { shift = down; low = 0x36; }       /* (the engine knows the right one alone) */
    if (ext) Input_EventHandler(0xE0);
    Input_EventHandler(low | (down ? 0 : 0x80));
}

/* ------------------------------------------------------------ the driver */
bool Video_Init(int screen_magnification, VideoScaleFilter filter) { return true; }
void Video_Uninit(void) {}
void *Video_GetFrameBuffer(uint16 size) { return frame; }
void Video_SetOffset(uint16 to) { offset = to * 4; repaint = 1; }
void Video_SetPalette(void *palette, int from, int length)
{
    const uint8_t *p = palette;
    for (int i = from * 3; i < (from + length) * 3; i++) { int v = *p++ & 63; rgb[i] = v << 2 | v >> 4; }
    new_palette = 1;
}
void Video_Tick(void)
{
    static int busy;
    ng_event e;
    if (busy) return;
    busy = 1;
    while (ng_event_get(&e)) {
        if (e.type == NG_EV_KEY) key(e.code & 0xFF, e.down);
        else if (e.type == NG_EV_MOUSE) {
            move(e.dx, -e.dy);
            moved = 1;
            if (mouse_b != (e.buttons & 3)) { mouse_b = e.buttons & 3; pointer(); }
        }
    }
    steer();
    if (moved) pointer();
    if (new_palette) { new_palette = 0; ng_palette(rgb); }
    if (repaint || GFX_Screen_IsDirty(SCREEN_0)) {
        int at = offset > 320 * SPARE_LINES ? 320 * SPARE_LINES : offset;
        ng_show(frame + at, 0);
        GFX_Screen_SetClean(SCREEN_0);
        repaint = 0;
    }
    busy = 0;
}
