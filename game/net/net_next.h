// NEXTDOSVAULT: the network's own parts
#ifndef NET_NEXT_H
#define NET_NEXT_H
#include "doomtype.h"

// net_esp.c: the WiFi module can take a packet now
boolean NET_SendReady(void);

// net_wait.c: what is going on, before there is a game to look at
void net_screen(const char *title, const char *what);

#endif
