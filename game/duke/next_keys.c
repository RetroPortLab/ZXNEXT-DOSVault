// NEXTDOSVAULT: what the pads' buttons (which come as keys) do in Duke Nukem 3D,
// and the core's menu's settings
// GPL-2.0 or later
#include <string.h>
#include "duke3d.h"
#include "console.h"
#include "next_duke.h"

extern int current_menu;

static int in_menu(void)  { return (ps[myconnectindex].gm & MODE_MENU) != 0; }
static int typing(void)
{
    return CONSOLE_IsActive() || (ps[myconnectindex].gm & MODE_TYPE)
        || (in_menu() && ((current_menu >= 360 && current_menu <= 369) || current_menu == 10001));
}
static int choosing_key(void) { return in_menu() && (current_menu == 703 || current_menu == 704); }

// A key pressed: what the game gets in its place (PC scan codes, | 0x80 for
// the extended ones).  In menus Fire accepts and Use goes back.  In a level
// [ jumps, as in Hexen; with Strafe held it crouches, till it is pressed
// again, and the others work the things carried.
enum { CTRL = 0x1D, ALT = 0x38, SPACE = 0x39, ENTER = 0x1C, ESC = 0x01, BEFORE = 0x1A, AFTER = 0x1B, JUMP = 0x35, CROUCH = 0x2C,
       ITEM_AFTER = 0x28 };
void next_key(int code, int down, void (*send)(int code, int down))
{
    static uint8_t was[256], crouched;
    static int strafe;
    int k = code;
    if (code == ALT) strafe = down;
    if (!down) { if (was[code]) send(was[code], 0); was[code] = 0; return; }
    if (typing()) { if ((k & 0x7F) == CTRL) k = ENTER; }
    else if (in_menu() && !choosing_key())
    {
        if ((k & 0x7F) == CTRL) k = ENTER;
        else if (k == SPACE) k = ESC;
    }
    else if (ps[myconnectindex].gm & MODE_GAME)
    {
        if (k == BEFORE)
        {
            if (crouched) { crouched = 0; send(CROUCH, 0); return; }
            if (strafe) { crouched = 1; send(CROUCH, 1); return; }
            k = JUMP;
        }
        else if (strafe && k == AFTER) k = ITEM_AFTER;
        else if (strafe && k == SPACE) k = ENTER;
    }
    was[code] = k;
    send(k, 1);
}

// ------------------------------------------------------------ the menu's settings
// size 3 .. 11 there: 10 is the whole width above the status bar, 11 the
// whole screen with a small one
static uint32_t before;
static int ready;
static int size_of(int n) { return n >= 11 ? 4 : n == 10 ? 8 : 8 + (10 - n) * 8; }
static void set(uint32_t now, uint32_t changed)
{
    before = now;
    if (changed & NG_SET_RUN) ud.auto_run = (now & NG_SET_RUN) != 0;
    if (changed & NG_SET_LOWDETAIL) ud.shadows = ud.detail = !(now & NG_SET_LOWDETAIL);
    if ((changed & 0xF00) && NG_SET_SIZE(now)) { ud.screen_size = size_of(NG_SET_SIZE(now)); ud.extended_screen_size = 0; }
}
// the game's own are read: the core's menu has the last word on these
void next_first_settings(void) { set(NG_SETTINGS, ~0u); ready = 1; }

// changes made in the game's own menu are kept when it is left, as a Next is
// switched off, not quit
static uint32_t sum(void)
{
    uint32_t s = 0;
    int32_t v[] = { FXVolume, MusicVolume, SoundToggle, MusicToggle, VoiceToggle, AmbienceToggle, ReverseStereo, ud.screen_size,
        ud.brightness, ud.shadows, ud.detail, ud.screen_tilting, ud.fta_on, ud.crosshair, ud.auto_aim, ud.hideweapon, ud.showweapons,
        ud.weaponautoswitch, ud.showcinematics, ud.mouseflip, ud.lockout, mouseSensitivity_X, mouseSensitivity_Y, ps[0].aim_mode, ud.tickrate };
    for (unsigned i = 0; i < sizeof(v) / sizeof(v[0]); i++) s = s * 31 + v[i];
    for (unsigned i = 0; i < sizeof(KeyMapping); i++) s = s * 31 + ((uint8_t *) KeyMapping)[i];
    for (int i = 0; i < MAXMOUSEBUTTONS; i++) s = s * 31 + MouseMapping[i];
    return s;
}

void next_settings(void)
{
    static uint32_t kept;
    static int menu;
    uint32_t now = NG_SETTINGS, changed = now ^ before;
    int m = in_menu();
    if (!ready) return;
    if (m && !menu) kept = sum();
    if (!m && menu && sum() != kept) CONFIG_WriteSetup();
    menu = m;
    if (!changed) return;
    set(now, changed);
    if ((changed & 0xF00) && (ps[myconnectindex].gm & MODE_GAME) && !m) vscrn();
}