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
#include "d_mode.h"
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

// ------------------------------------------------------------ the rooms
enum { ROOM_ASKING, ROOM_NONE, ROOM_EMPTY, ROOM_WAITING, ROOM_PLAYING };
typedef struct { byte is, players, max, mission; } room_t;

static void draw_rooms(const room_t *room, int at, const char *foot)
{
    static const char *const games[] = { "Doom", "Doom II", "TNT", "Plutonia", "Chex Quest", "Hacx", "Heretic", "Hexen", "Strife", "Doom II" };
    char s[64];
    clear("Choose a room");
    for (int i = 0; i < NET_ROOMS; i++)
    {
        const room_t *r = &room[i];
        const char *g = r->mission < arrlen(games) ? games[r->mission] : "another game";
        int y = 44 + i * 12;
        if (i == at) text(52, y, ">");
        snprintf(s, sizeof(s), "%d.", i + 1);
        text(64, y, s);
        if (r->is == ROOM_ASKING) strcpy(s, "...");
        else if (r->is == ROOM_NONE) strcpy(s, "no answer");
        else if (r->is == ROOM_EMPTY) strcpy(s, "empty");
        else if (r->is == ROOM_WAITING) snprintf(s, sizeof(s), "%s: %d of %d waiting", g, r->players, r->max);
        else snprintf(s, sizeof(s), "%s: %d playing", g, r->players);
        text(84, y, s);
    }
    text(-1, 150, foot);
    if (at >= 0) { text(-1, 164, "Fire or Enter: go in   Right: look again"); text(-1, 180, "Esc, or Start on the pad: leave"); }
    ng_show(I_VideoBuffer, 0);
}

// a Chocolate Doom server's answer to a query: its version, what it is doing,
// the players, the most there can be, the mode and the mission of their game
static void ask_room(int i, room_t *r)
{
    static const byte question[2] = { 0, NET_PACKET_TYPE_QUERY };
    byte a[200];
    int n = net_ask(i + 1, question, 2, a, sizeof(a)), p = 2;
    r->is = ROOM_NONE;
    while (p < n && a[p]) p++;
    p++;
    if (n < 2 || a[1] != NET_PACKET_TYPE_QUERY_RESPONSE || p + 5 > n) return;
    r->players = a[p + 1];
    r->max = a[p + 2];
    r->mission = a[p + 4];
    r->is = a[p] ? ROOM_PLAYING : r->players ? ROOM_WAITING : ROOM_EMPTY;
}

// where to go in: where others wait to play the same game, or an empty one
static int best_room(const room_t *room)
{
    for (int i = 0; i < NET_ROOMS; i++)
        if (room[i].is == ROOM_WAITING && room[i].mission == net_mission && room[i].players < room[i].max) return i;
    for (int i = 0; i < NET_ROOMS; i++) if (room[i].is == ROOM_EMPTY) return i;
    return 0;
}

int net_choose_room(void)
{
    room_t room[NET_ROOMS];
    const char *foot = "";
    int at, n, none;
    ng_event e;
look:
    memset(room, 0, sizeof(room));
    for (int i = n = none = 0; i < NET_ROOMS; i++)
    {
        if (none >= 2) { room[i].is = ROOM_NONE; continue; }       // (a server with fewer of them)
        draw_rooms(room, -1, "Looking who is there");
        ask_room(i, &room[i]);
        if (room[i].is == ROOM_NONE) none++; else none = 0, n++;
    }
    if (!n) I_Error("No response from server");
    if (n == 1 && room[0].is != ROOM_NONE) return 1;               // (one with no rooms at all)
    at = best_room(room);
    while (ng_event_get(&e)) ;
    for (;;)
    {
        draw_rooms(room, at, foot);
        foot = "";
        do { while (!ng_event_get(&e)) ; } while (e.type != NG_EV_KEY || !e.down);
        switch (e.code)
        {
            case 0x01: I_Quit();
            case 0xC8: case 0x48: case 0x11: at = (at + NET_ROOMS - 1) % NET_ROOMS; break;
            case 0xD0: case 0x50: case 0x1F: at = (at + 1) % NET_ROOMS; break;
            case 0xCD: case 0x4D: case 0x20: goto look;
            case 0x1C: case 0x9C: case 0x1D: case 0x9D: case 0x39:
                if (room[at].is == ROOM_NONE) foot = "That room doesn't answer";
                else if (room[at].is == ROOM_PLAYING) foot = "They are playing: choose another";
                else if (room[at].is == ROOM_WAITING && room[at].mission != net_mission) foot = "They want to play another game";
                else if (room[at].is == ROOM_WAITING && room[at].players >= room[at].max) foot = "That room is full";
                else return at + 1;
        }
    }
}

static void draw(boolean starting)
{
    net_waitdata_t *d = &net_client_wait_data;
    boolean first = net_client_received_wait_data && d->is_controller;
    char s[64];
    snprintf(s, sizeof(s), "Internet game: room %d", net_room);
    clear(s);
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
