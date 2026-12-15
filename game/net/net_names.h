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

#endif
