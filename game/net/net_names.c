// NEXTDOSVAULT: the players' names in the games' messages (see net_names.h).
// The server sends everyone's name while the game waits to start, in the order
// of the players' numbers.
// GPL-2.0 or later
#include <stdio.h>
#include <stdlib.h>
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

// ------------------------------------------------------------ names over heads (0.40)
#include <ctype.h>
#include "ngame.h"

#define TAGS 8
static struct { short x, y; byte p; } tags[TAGS];
static int tags_n, wanted = -1;

int NET_TagWanted(void)
{
    if (wanted < 0)
    {
        const char *a = ng_arg("names", 0);
        wanted = !a || atoi(a) != 0;
    }
    return wanted && net_client_received_wait_data;
}

void NET_TagClear(void)
{
    tags_n = 0;
}

void NET_TagSprite(int p, int x, int top, int scale, const short *clipbot, const short *cliptop)
{
    int y = top + 2;            // (a little into the head: is it to be seen?)

    // too far away for a name, or the head behind something
    if (tags_n >= TAGS || scale < (1 << 16) / 6) return;
    if (clipbot[x] != -2 && y >= clipbot[x]) return;
    if (cliptop[x] != -2 && y <= cliptop[x]) return;
    tags[tags_n].x = x;
    tags[tags_n].y = top;
    tags[tags_n].p = p;
    tags_n++;
}

void NET_DrawTags(const char *const *colours, int (*width)(const char *), void (*write)(const char *, int, int),
                  int view_x, int view_y, int view_w, int view_h, int shift, int screen_w, int font_h)
{
    char up[SHOWN];

    for (int i = 0; i < tags_n; i++)
    {
        const char *n = NET_PlayerName(tags[i].p, colours[tags[i].p]);
        int w, x, y, k;

        for (k = 0; n[k] && k < SHOWN - 1; k++) up[k] = toupper((unsigned char) n[k]);
        up[k] = 0;
        w = width(up);
        x = view_x + (tags[i].x << shift) - w / 2;
        y = view_y + tags[i].y - font_h - 2;
        // (kept in the view: the games stop on a patch off the screen)
        if (x < view_x) x = view_x;
        if (x + w > view_x + view_w) x = view_x + view_w - w;
        if (x < 0 || x + w > screen_w) continue;
        if (y < view_y) y = view_y;
        if (y + font_h > view_y + view_h) continue;
        write(up, x, y);
    }
    tags_n = 0;
}
