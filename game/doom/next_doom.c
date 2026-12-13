// NEXTDOSVAULT: what is Doom's own in the port
// GPL-2.0 or later
#include "doomdef.h"
#include "doomstat.h"
#include "hu_stuff.h"
#include "m_controls.h"
#include "m_menu.h"
#include "r_main.h"
#include "ngame.h"
#include "port.h"

extern int messageToPrint, saveStringEnter, detailLevel, screenblocks, screenSize;
extern boolean chat_on;

int port_in_menu(void)  { return menuactive || messageToPrint; }
int port_typing(void)   { return saveStringEnter || chat_on; }
int port_in_level(void) { return gamestate == GS_LEVEL && !demoplayback; }

void port_keys(void) {}
int port_game_key(int k, int strafe) { return k; }

// the NEXTDOSVAULT menu's game options; what is left to the game there stays as
// the game's own menu has it
void port_settings(uint32_t now, uint32_t before)
{
    uint32_t changed = now ^ before;
    int size = NG_SET_SIZE(now), detail = now & NG_SET_LOWDETAIL ? 1 : 0;

    joybspeed = now & NG_SET_RUN ? 29 : 2;       // (29: Chocolate Doom's "always run")
    if ((changed & NG_SET_SIZE(~0u) << 8) && size)
    {
        screenblocks = size;
        screenSize = size - 3;
    }
    if (changed & NG_SET_LOWDETAIL) detailLevel = detail;
    if (changed & (NG_SET_SIZE(~0u) << 8 | NG_SET_LOWDETAIL)) R_SetViewSize(screenblocks, detailLevel);
}
