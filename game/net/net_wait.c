// NEXTDOSVAULT: the screens before an internet game: how the connection goes, and
// who is there.  In the game's own small letters, which the WAD always has
// (Doom's and Strife's are STCFN033 ..., Heretic's and Hexen's FONTA01 ...).
// GPL-2.0 or later
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include "doomtype.h"
#include "i_swap.h"
#include "i_system.h"
#include "i_timer.h"
#include "i_video.h"
#include "net_client.h"
#include "net_gui.h"
#include "net_next.h"
#include "v_patch.h"
#include "v_video.h"
#include "w_wad.h"
#include "z_zone.h"
#include "ngame.h"

static patch_t *letter(int c)
{
    char name[9];
    c = toupper(c);
    if (c <= ' ' || c > '_') return NULL;
    snprintf(name, sizeof(name), "STCFN%03d", c);
    if (W_CheckNumForName(name) < 0 && c <= 'Z') snprintf(name, sizeof(name), "FONTA%02d", c - ' ');
    return W_CheckNumForName(name) < 0 ? NULL : W_CacheLumpName(name, PU_CACHE);
}

static int text_width(const char *s)
{
    int w = 0;
    for (; *s; s++) { patch_t *p = letter(*s); w += p ? SHORT(p->width) : 4; }
    return w;
}

static void text(int x, int y, const char *s)
{
    if (x < 0) x = (SCREENWIDTH - text_width(s)) / 2;
    if (x < 0) x = 0;
    for (; *s; s++)
    {
        patch_t *p = letter(*s);
        int w = p ? SHORT(p->width) : 4;
        if (x + w > SCREENWIDTH) break;
        if (p) V_DrawPatch(x, y, p);
        x += w;
    }
}

static void clear(const char *title)
{
    static boolean ready;
    if (!ready) { ready = true; I_InitGraphics(); }
    memset(I_VideoBuffer, 0, SCREENWIDTH * SCREENHEIGHT);
    text(-1, 24, title);
}

void net_screen(const char *title, const char *what)
{
    clear(title);
    text(-1, 96, what);
    ng_show(I_VideoBuffer, 0);
}

static void draw(boolean starting)
{
    net_waitdata_t *d = &net_client_wait_data;
    boolean first = net_client_received_wait_data && d->is_controller;
    char s[64];
    clear("Internet game");
    if (!net_client_received_wait_data) { text(-1, 96, "Waiting for the server"); ng_show(I_VideoBuffer, 0); return; }
    snprintf(s, sizeof(s), "%d of %d players are here", d->num_players, d->max_players);
    text(-1, 44, s);
    for (int i = 0; i < d->num_players && i < NET_MAXPLAYERS; i++)
    {
        d->player_names[i][MAXPLAYERNAME - 1] = 0;
        snprintf(s, sizeof(s), "%d. %s%s", i + 1, d->player_names[i], i == d->consoleplayer ? "  (you)" : "");
        text(90, d->max_players > 4 ? 57 + i * 9 : 64 + i * 11, s);
    }
    if (net_local_is_freedoom != (unsigned) d->is_freedoom || memcmp(net_local_wad_sha1sum, d->wad_sha1sum, sizeof(sha1_digest_t)))
        text(-1, 132, "Your WAD files differ from player 1's!");
    else if (memcmp(net_local_deh_sha1sum, d->deh_sha1sum, sizeof(sha1_digest_t)))
        text(-1, 132, "Your DEH add-ons differ from player 1's!");
    if (starting) text(-1, 156, "The game starts");
    else if (first)
    {
        text(-1, 150, "Fire or Enter: start the game");
        text(-1, 161, "when everybody is here");
    }
    else text(-1, 156, "Player 1 starts the game");
    text(-1, 180, "Esc, or Start on the pad: leave");
    ng_show(I_VideoBuffer, 0);
}

void NET_WaitForLaunch(void)
{
    uint32_t drawn = NG_MS - 1000;
    boolean launched = false;
    ng_event e;
    while (ng_event_get(&e)) ;
    while (net_waiting_for_launch)
    {
        while (ng_event_get(&e))
        {
            int c = e.code;
            if (e.type != NG_EV_KEY || !e.down) continue;
            if (c == 0x01) I_Quit();
            // Enter (either one), Ctrl, which is Fire, or Space
            if ((c & 0x7F) != 0x1C && (c & 0x7F) != 0x1D && c != 0x39) continue;
            if (launched || !net_client_received_wait_data || !net_client_wait_data.is_controller) continue;
            NET_CL_LaunchGame();
            launched = true;
        }
        if (NG_MS - drawn >= 250) { drawn = NG_MS; draw(launched); }
        NET_CL_Run();
        if (!net_client_connected) I_Error("Lost the connection to the server");
        I_Sleep(2);
    }
    draw(true);
}
