// NEXTDoom: the keyboard, the pads (which come as keys, as the menu's
// Controls page says) and the mouse
// GPL-2.0 or later
#include "doomtype.h"
#include "doomkeys.h"
#include "d_event.h"
#include "i_input.h"
#include "i_joystick.h"
#include "i_video.h"
#include "m_config.h"
#include "m_controls.h"
#include "ngame.h"
#include "port.h"

float mouse_acceleration = 2.0;
int mouse_threshold = 10;
static boolean text_input;
static boolean shift;

// PC scan codes, set 1
static const byte plain[0x59] = {
    0, KEY_ESCAPE, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', KEY_BACKSPACE, KEY_TAB,
    'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', KEY_ENTER, KEY_RCTRL, 'a', 's',
    'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`', KEY_RSHIFT, '\\', 'z', 'x', 'c', 'v',
    'b', 'n', 'm', ',', '.', '/', KEY_RSHIFT, '*', KEY_RALT, ' ', KEY_CAPSLOCK, KEY_F1, KEY_F2, KEY_F3, KEY_F4, KEY_F5,
    KEY_F6, KEY_F7, KEY_F8, KEY_F9, KEY_F10, KEY_NUMLOCK, KEY_SCRLCK, KEYP_7, KEYP_8, KEYP_9, KEYP_MINUS, KEYP_4, KEYP_5, KEYP_6, KEYP_PLUS, KEYP_1,
    KEYP_2, KEYP_3, KEYP_0, KEY_DEL, 0, 0, '\\', KEY_F11, KEY_F12 };

static int extended(int c)
{
    switch (c)
    {
        case 0x1C: return KEY_ENTER;
        case 0x1D: return KEY_RCTRL;
        case 0x35: return '/';
        case 0x38: return KEY_RALT;
        case 0x47: return KEY_HOME;
        case 0x48: return KEY_UPARROW;
        case 0x49: return KEY_PGUP;
        case 0x4B: return KEY_LEFTARROW;
        case 0x4D: return KEY_RIGHTARROW;
        case 0x4F: return KEY_END;
        case 0x50: return KEY_DOWNARROW;
        case 0x51: return KEY_PGDN;
        case 0x52: return KEY_INS;
        case 0x53: return KEY_DEL;
    }
    return 0;
}

static int typed(int k)
{
    static const char from[] = "1234567890-=[]\\;'`,./", to[] = "!@#$%^&*()_+{}|:\"~<>?";
    if (k < ' ' || k > 126) return 0;
    if (!shift) return k;
    if (k >= 'a' && k <= 'z') return k - 32;
    for (int i = 0; from[i]; i++) if (from[i] == k) return to[i];
    return k;
}

static void post_key(int k, boolean down)
{
    event_t e = { down ? ev_keydown : ev_keyup, k, down ? k : 0, down && text_input ? typed(k) : 0 };
    D_PostEvent(&e);
}

static void key_event(int code, boolean down)
{
    static byte walking[256];        // (the key a letter went down as)
    static byte sent[256];           // (and what a key was with Strafe held)
    static boolean strafe;
    int k = code & 0x80 ? extended(code & 0x7F) : code < (int) sizeof(plain) ? plain[code] : 0;
    int w = 0;
    if (!k) return;
    if (k == KEY_RSHIFT) shift = down;

    // Fire and Use work the game's menu: choose, or yes; back, or no
    if (down && port_in_menu() && (k == KEY_RCTRL || (k == ' ' && !port_typing())))
    {
        event_t e = { ev_joystick, 1 << (k == ' ' ? joybuse : joybfire) };
        D_PostEvent(&e);
        return;
    }

    if (k == key_strafe) strafe = down;
    if (down) sent[k] = strafe && port_in_level() && !port_in_menu() && !port_typing() ? port_strafe_key(k) : k;
    if (sent[k]) k = sent[k];            // (the same key goes up as went down)

    // W A S D walk as well as the arrows, and E opens
    if (down && port_in_level() && !port_in_menu() && !port_typing()) switch (k)
    {
        case 'w': w = key_up; break;
        case 's': w = key_down; break;
        case 'a': w = key_strafeleft; break;
        case 'd': w = key_straferight; break;
        case 'e': w = key_use; break;
    }
    if (!down) w = walking[k];
    walking[k] = down ? w : 0;
    post_key(k, down);
    if (w)
    {
        event_t e = { down ? ev_keydown : ev_keyup, w };    // (data2 0: not typed)
        D_PostEvent(&e);
    }
}

static int accelerate(int v)
{
    int a = v < 0 ? -v : v;
    if (a > mouse_threshold) a = (a - mouse_threshold) * 2 + mouse_threshold;
    return v < 0 ? -a : a;
}

void I_StartTic(void)
{
    static int mx, my, held;
    ng_event n;
    boolean moved = false;
    while (ng_event_get(&n))
    {
        if (n.type == NG_EV_KEY) key_event(n.code, n.down);
        else if (n.type == NG_EV_MOUSE)
        {
            mx += n.dx;
            my += n.dy;
            if (n.buttons != held && usemouse)
            {
                // (a click between two tics counts too)
                event_t e = { ev_mouse, n.buttons };
                D_PostEvent(&e);
            }
            held = n.buttons;
            moved = true;
        }
    }
    if (moved)
    {
        event_t e = { ev_mouse, held, accelerate(mx), accelerate(my) };
        if (usemouse) D_PostEvent(&e);
        mx = my = 0;
    }
}

void I_ReadMouse(void) {}
void I_StartTextInput(int x1, int y1, int x2, int y2) { text_input = true; }
void I_StopTextInput(void) { text_input = false; }
void I_BindInputVariables(void)
{
    M_BindIntVariable("use_mouse", &usemouse);
    M_BindIntVariable("mouse_threshold", &mouse_threshold);
}
