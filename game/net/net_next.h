// NEXTDOSVAULT: the network's own parts
#ifndef NET_NEXT_H
#define NET_NEXT_H
#include "doomtype.h"

// net_esp.c: the WiFi module can take a packet now
boolean NET_SendReady(void);

// net_wait.c: what is going on, before there is a game to look at
void net_screen(const char *title, const char *what);

// the rooms: the server runs a game of its own for each, on the ports PORT,
// PORT + 2 ...
#define NET_ROOMS 8
extern int net_room;                // the one we are in, from 1; 0: not known yet
extern int net_mission;             // the GameMission_t of the game we play

// net_esp.c: sends a question to a room's server and waits for the answer: its
// length, or 0
int net_ask(int room, const byte *question, int n, byte *answer, int max);

// net_wait.c: the rooms and who is in them, for the player to choose one
int net_choose_room(void);

#endif
