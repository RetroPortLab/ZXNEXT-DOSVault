// NEXTDOSVAULT: the keyboard, the pads (which come as keys, as the menu's
// Controls page says) and the mouse (this stands in for id_in.cpp)
//
// Adapted from Wolf4SDL / Intenseflow (id Software, Moritz Kroll, Fabian
// Greffrath and others).  GPL-2.0 or later
#include "wl_def.h"
#include "next_wolf.h"

boolean MousePresent;
KeyTable<boolean> Keyboard;
volatile boolean Paused;
volatile char LastASCII;
ScanCode LastScan;
int JoyNumButtons;

// PC scan codes, set 1
#define UP SDLK_UP
#define DOWN SDLK_DOWN
#define LEFT SDLK_LEFT
#define RIGHT SDLK_RIGHT
static const int plain[0x59] = {
    0, SDLK_ESCAPE, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', SDLK_BACKSPACE, SDLK_TAB,
    'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', SDLK_RETURN, SDLK_LCTRL, 'a', 's',
    'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`', SDLK_LSHIFT, '\\', 'z', 'x', 'c', 'v',
    'b', 'n', 'm', ',', '.', '/', SDLK_LSHIFT, SDLK_KP_MULTIPLY, SDLK_LALT, ' ', SDLK_CAPSLOCK, SDLK_F1, SDLK_F2, SDLK_F3, SDLK_F4, SDLK_F5,
    SDLK_F6, SDLK_F7, SDLK_F8, SDLK_F9, SDLK_F10, SDLK_NUMLOCKCLEAR, SDLK_SCROLLLOCK, SDLK_HOME, UP, SDLK_PAGEUP, SDLK_KP_MINUS, LEFT, SDLK_KP_5, RIGHT, SDLK_KP_PLUS, SDLK_END,
    DOWN, SDLK_PAGEDOWN, SDLK_INSERT, SDLK_DELETE, 0, 0, '\\', SDLK_F11, SDLK_F12 };

static int extended(int c)
{
    switch (c)
    {
        case 0x1C: return SDLK_RETURN;
        case 0x1D: return SDLK_LCTRL;
        case 0x35: return '/';
        case 0x38: return SDLK_LALT;
        case 0x46: return SDLK_PAUSE;
        case 0x47: return SDLK_HOME;
        case 0x48: return UP;
        case 0x49: return SDLK_PAGEUP;
        case 0x4B: return LEFT;
        case 0x4D: return RIGHT;
        case 0x4F: return SDLK_END;
        case 0x50: return DOWN;
        case 0x51: return SDLK_PAGEDOWN;
        case 0x52: return SDLK_INSERT;
        case 0x53: return SDLK_DELETE;
    }
    return 0;
}

static char typed(int k)
{
    static const char from[] = "1234567890-=[]\\;'`,./", to[] = "!@#$%^&*()_+{}|:\"~<>?";
    static boolean caps;
    if (k == SDLK_CAPSLOCK) caps = !caps;
    if (k == SDLK_RETURN || k == SDLK_BACKSPACE || k == SDLK_TAB || k == SDLK_ESCAPE) return k;
    if (k < ' ' || k > 126) return 0;
    if (k >= 'a' && k <= 'z') return !Keyboard[SDLK_LSHIFT] != !caps ? k - 32 : k;
    if (Keyboard[SDLK_LSHIFT]) for (int i = 0; from[i]; i++) if (from[i] == k) return to[i];
    return k;
}

// W A S D walk as well as the arrows, and E opens, unless the player gave
// that letter something else to do
static int walks(int k)
{
    if (!ingame || menuactive || demoplayback) return 0;
    for (int i = 0; i < NUMBUTTONS; i++) if (buttonscan[i] == k) return 0;
    for (int i = 0; i < 4; i++) if (dirscan[i] == k) return 0;
    switch (k)
    {
        case 'w': return dirscan[di_north];
        case 's': return dirscan[di_south];
        case 'a': return buttonscan[bt_strafeleft];
        case 'd': return buttonscan[bt_straferight];
        case 'e': return buttonscan[bt_use];
    }
    return 0;
}

static int mouse_x, mouse_y, held, clicked;
static boolean fresh[512];              // pressed since the game last looked
#define SLOT(k) (((k) & 255) | ((k) & 0x40000000 ? 256 : 0))

static void key_event(int code, boolean down)
{
    static int walking[512];            // (the key a letter went down as)
    int k = code & 0x80 ? extended(code & 0x7F) : code < (int) lengthof(plain) ? plain[code] : 0;
    if (!k) return;
    int s = SLOT(k), w = down ? walks(k) : walking[s];
    if (down)
    {
        LastScan = k;
        char c = typed(k);
        if (c) LastASCII = c;
        if (k == SDLK_PAUSE) Paused = true;
        fresh[s] = true;
    }
    Keyboard[k] = down;
    if (w) Keyboard[w] = down;
    walking[s] = down ? w : 0;
}

void IN_ProcessEvents()
{
    static ng_event kept;
    static boolean waiting;
    ng_event n;
    next_settings();
    memset(fresh, 0, sizeof(fresh));
    while (waiting || ng_event_get(&n))
    {
        if (waiting) { n = kept; waiting = false; }
        if (n.type == NG_EV_KEY)
        {
            // a key pressed and let go between two looks counts too: it goes
            // up at the next one
            int k = n.code & 0x80 ? extended(n.code & 0x7F) : n.code < lengthof(plain) ? plain[n.code] : 0;
            if (!n.down && fresh[SLOT(k)]) { kept = n; waiting = true; return; }
            key_event(n.code, n.down);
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

void IN_WaitAndProcessEvents()
{
    SDL_Delay(5);
    IN_ProcessEvents();
}

// 1 left, 2 right, 4 middle
int IN_MouseButtons(void)
{
    int b = held | clicked;
    clicked = 0;
    return b;
}

uint32_t SDL_GetRelativeMouseState(int *x, int *y)
{
    int b = IN_MouseButtons();
    if (x) *x = mouse_x;
    if (y) *y = mouse_y;
    mouse_x = mouse_y = 0;
    return (b & 1) | (b & 2) << 1 | (b & 4) >> 1;
}

// ------------------------------------------------------------ the pads come as keys
void IN_UpdateGrab(void) {}
void IN_GetJoyDelta(int *dx, int *dy) { *dx = *dy = 0; }
void IN_GetJoyFineDelta(int *dx, int *dy) { *dx = *dy = 0; }
int IN_JoyButtons() { return 0; }
boolean IN_JoyPresent() { return false; }

// ------------------------------------------------------------ as the game has it
static boolean IN_Started;
static const Direction DirTable[] =
{
    dir_NorthWest, dir_North, dir_NorthEast,
    dir_West,      dir_None,  dir_East,
    dir_SouthWest, dir_South, dir_SouthEast
};

void IN_Startup(void)
{
    if (IN_Started) return;
    IN_ClearKeysDown();
    MousePresent = true;
    IN_Started = true;
}
void IN_Shutdown(void) { IN_Started = false; }

void IN_ClearKeysDown(void)
{
    LastScan = sc_None;
    LastASCII = key_None;
    Keyboard.clear();
}

void IN_ReadControl(int player, ControlInfo *info)
{
    int mx = 0, my = 0;
    IN_ProcessEvents();

    if (Keyboard[sc_Home]) mx = -1, my = -1;
    else if (Keyboard[sc_PgUp]) mx = 1, my = -1;
    else if (Keyboard[sc_End]) mx = -1, my = 1;
    else if (Keyboard[sc_PgDn]) mx = 1, my = 1;
    if (Keyboard[sc_UpArrow]) my = -1;
    else if (Keyboard[sc_DownArrow]) my = 1;
    if (Keyboard[sc_LeftArrow]) mx = -1;
    else if (Keyboard[sc_RightArrow]) mx = 1;

    info->x = mx * 127;
    info->xaxis = (Motion) mx;
    info->y = my * 127;
    info->yaxis = (Motion) my;
    info->button0 = Keyboard[sc_Control];
    info->button1 = Keyboard[sc_Alt];
    info->button2 = info->button3 = false;
    info->dir = DirTable[(my + 1) * 3 + mx + 1];
}

ScanCode IN_WaitForKey(void)
{
    ScanCode result;
    while ((result = LastScan) == 0) IN_WaitAndProcessEvents();
    LastScan = 0;
    return result;
}

char IN_WaitForASCII(void)
{
    char result;
    while ((result = LastASCII) == 0) IN_WaitAndProcessEvents();
    LastASCII = '\0';
    return result;
}

static int ack_held;                    // the mouse's buttons that were down already

void IN_StartAck(void)
{
    IN_ProcessEvents();
    IN_ClearKeysDown();
    ack_held = IN_MouseButtons();
}

boolean IN_CheckAck(void)
{
    IN_ProcessEvents();
    if (LastScan) return true;
    int b = IN_MouseButtons();
    if (b & ~ack_held)
    {
        while (held) IN_WaitAndProcessEvents();
        return true;
    }
    ack_held &= b;
    return false;
}

void IN_Ack(void)
{
    IN_StartAck();
    do IN_WaitAndProcessEvents(); while (!IN_CheckAck());
}

boolean IN_UserInput(longword delay)
{
    longword lasttime = GetTimeCount();
    IN_StartAck();
    do
    {
        if (IN_CheckAck()) return true;
        SDL_Delay(5);
    } while (GetTimeCount() - lasttime < delay);
    return false;
}
