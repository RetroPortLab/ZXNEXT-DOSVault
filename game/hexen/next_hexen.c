// NEXTDOSVAULT: what is Hexen's own in the port
// GPL-2.0 or later
#include "h2def.h"
#include "doomkeys.h"
#include "ct_chat.h"
#include "m_controls.h"
#include "r_local.h"
#include "ngame.h"
#include "port.h"

extern boolean FileMenuKeySteal;

int port_in_menu(void)  { return MenuActive || askforquit; }
int port_typing(void)   { return FileMenuKeySteal || chatmodeon; }
int port_in_level(void) { return gamestate == GS_LEVEL && !demoplayback; }

// [ and ] are the pads' weapon buttons, so the items are on ; and ' (, and . sidestep)
void port_keys(void)
{
    key_invleft = ';';
    key_invright = '\'';
}

// with Strafe held the weapon buttons choose an item, and Use uses it;
// without it "weapon before" jumps (there are four weapons at most, so "weapon
// after" reaches them all)
int port_game_key(int k, int strafe)
{
    if (!strafe) return k == '[' ? key_jump : k;
    switch (k)
    {
        case '[': return key_invleft;
        case ']': return key_invright;
        case ' ': return key_useartifact;
    }
    return k;
}

// the NEXTDOSVAULT menu's game options; what is left to the game there stays as
// the game's own menu has it
void port_settings(uint32_t now, uint32_t before)
{
    uint32_t changed = now ^ before;
    int size = NG_SET_SIZE(now);

    joybspeed = now & NG_SET_RUN ? 29 : 2;       // (29: Chocolate Doom's "always run")
    if ((changed & NG_SET_SIZE(~0u) << 8) && size) screenblocks = size;
    if (changed & NG_SET_LOWDETAIL) detailLevel = now & NG_SET_LOWDETAIL ? 1 : 0;
    if (changed & (NG_SET_SIZE(~0u) << 8 | NG_SET_LOWDETAIL)) R_SetViewSize(screenblocks, detailLevel);
}
