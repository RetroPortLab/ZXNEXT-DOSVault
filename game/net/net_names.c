// NEXTDOSVAULT: the players' names in the games' messages (see net_names.h).
// The server sends everyone's name while the game waits to start, in the order
// of the players' numbers.
// GPL-2.0 or later
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "doomtype.h"
#include "net_client.h"
#include "net_names.h"

#define SHOWN 16                     // letters shown of a name (the menu takes 12)

static char name[NET_MAXPLAYERS][SHOWN], tag[NET_MAXPLAYERS][SHOWN + 4];
static char kill_msg[64], start_msg[80];

const char *NET_PlayerName(int p, const char *colour)
{
    const char *s;
    char *d;
    int n = 0;

    if (!net_client_received_wait_data || p < 0 || p >= NET_MAXPLAYERS
     || p >= net_client_wait_data.num_players)
    {
        return colour;
    }

    s = net_client_wait_data.player_names[p];
    d = name[p];
    while (*s == ' ') s++;
    // (only what the fonts have, and no % for the games' printfs)
    for (; *s && n < SHOWN - 1 && s < net_client_wait_data.player_names[p] + MAXPLAYERNAME; s++)
    {
        if (*s >= ' ' && *s < 127 && *s != '%') d[n++] = *s;
    }
    while (n && d[n - 1] == ' ') n--;
    d[n] = 0;
    return !n || !strcasecmp(d, "player") ? colour : d;
}

const char *NET_PlayerTag(int p, const char *t)
{
    const char *n = NET_PlayerName(p, NULL);

    if (n == NULL) return t;
    snprintf(tag[p], sizeof(tag[p]), "%s: ", n);
    return tag[p];
}

const char *NET_KillMessage(int victim, int killer, const char *const *colours)
{
    const char *v = NET_PlayerName(victim, colours[victim]);

    if (killer < 0)
        snprintf(kill_msg, sizeof(kill_msg), "%s died", v);
    else if (killer == victim)
        snprintf(kill_msg, sizeof(kill_msg), "%s killed themself", v);
    else
        snprintf(kill_msg, sizeof(kill_msg), "%s killed %s", NET_PlayerName(killer, colours[killer]), v);
    return kill_msg;
}

const char *NET_StartMessage(int players, const char *const *colours)
{
    static boolean shown;
    int named = 0, n;

    if (shown || !net_client_received_wait_data) return NULL;
    shown = true;
    if (players > net_client_wait_data.num_players) players = net_client_wait_data.num_players;
    strcpy(start_msg, "Playing:");
    for (int i = 0; i < players; i++)
    {
        if (NET_PlayerName(i, NULL)) named++;
        n = strlen(start_msg);
        snprintf(start_msg + n, sizeof(start_msg) - n, "%s %s", i ? "," : "", NET_PlayerName(i, colours[i]));
    }
    return named ? start_msg : NULL;
}
