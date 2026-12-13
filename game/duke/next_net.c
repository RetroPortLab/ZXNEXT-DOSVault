// NEXTDOSVAULT: one player, no network (this stands in for mmulti.c, and is not a
// part of Ken Silverman's original release)
// GPL-2.0 or later
#include "build.h"
#include "network.h"

extern short numplayers, myconnectindex, connecthead, connectpoint2[MAXPLAYERS];

void initmultiplayers(uint8_t a, uint8_t b, uint8_t c)
{
    numplayers = 1;
    myconnectindex = connecthead = 0;
    for (int i = 0; i < MAXPLAYERS; i++) connectpoint2[i] = -1;
}
void uninitmultiplayers(void) {}
void sendpacket(int32_t other, uint8_t *p, int32_t n) {}
short getpacket(short *other, uint8_t *p) { return 0; }
void setpackettimeout(int32_t a, int32_t b) {}
void sendlogon(void) {}
void sendlogoff(void) {}
int getoutputcirclesize(void) { return 0; }
void flushpackets(void) {}
void genericmultifunction(int32_t other, char *p, int32_t n, int32_t command) {}