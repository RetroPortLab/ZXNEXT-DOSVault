// NEXTDOSVAULT: the players' names (each one's, from the menu's Network page,
// comes through the server) in the games' messages, in place of their colours.
// GPL-2.0 or later
#ifndef NET_NAMES_H
#define NET_NAMES_H

// player p's name, or colour when there is none (no internet game, or they kept "Player")
const char *NET_PlayerName(int p, const char *colour);
// "NAME: " before a player's chat line, or tag when there is no name
const char *NET_PlayerTag(int p, const char *tag);
// "BOB KILLED ALICE" and the like: killer -1 when no player did it
const char *NET_KillMessage(int victim, int killer, const char *const *colours);
// "PLAYING: BOB, ALICE" at the start of an internet game (NULL when no one has a name),
// once only
const char *NET_StartMessage(int players, const char *const *colours);

// names over the other players' heads (0.40), "names=0" from the menu turns them off.
// The renderer: NET_TagClear() before the sprites, NET_TagSprite() for each
// sprite of another player, with its clipping, as it is drawn (view coordinates;
// top is where the sprite's top is on the screen, scale its size, 1.0 = FRACUNIT).
// After the view: NET_DrawTags() writes each name above its head, and forgets them.
int  NET_TagWanted(void);
void NET_TagClear(void);
void NET_TagSprite(int p, int x, int top, int scale, const short *clipbot, const short *cliptop);
void NET_DrawTags(const char *const *colours, int (*width)(const char *), void (*write)(const char *, int, int),
                  int view_x, int view_y, int view_w, int view_h, int shift, int screen_w, int font_h);

#endif
