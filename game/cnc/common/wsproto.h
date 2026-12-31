// NEXTDOSVAULT: Command & Conquer: the network under the game's own (td/ipxmgr.cpp),
// in place of Westwood's and Vanilla Conquer's WinsockInterfaceClass: the Next's
// WiFi module and the lobby relay on a server (next_net.cpp).  A player's
// address is the number the relay gave them, in the first two bytes of the node.
// GPL-3.0 or later
#ifndef WSPROTO_H
#define WSPROTO_H
#include "ipxaddr.h"

typedef enum tProtocolEnum { PROTOCOL_NONE, PROTOCOL_IPX, PROTOCOL_UDP } ProtocolEnum;

class WinsockInterfaceClass
{
public:
	virtual ~WinsockInterfaceClass(void) {}
	bool Init(void) { return true; }
	virtual int Read(void *, int &, void *, int &) { return 0; }
	virtual void WriteTo(void *, int, void *) {}
	virtual void Broadcast(void *, int) {}
	virtual bool Start_Listening(void) { return true; }
	virtual void Stop_Listening(void) {}
	virtual void Discard_In_Buffers(void) {}
	virtual void Discard_Out_Buffers(void) {}
	virtual bool Open_Socket(int) { return false; }
	virtual void Close_Socket(void) {}
	ProtocolEnum Get_Protocol(void) { return PROTOCOL_UDP; }
};

class UDPInterfaceClass : public WinsockInterfaceClass
{
public:
	~UDPInterfaceClass(void) { Close_Socket(); }
	int Read(void *buffer, int &length, void *address, int &address_length);
	void WriteTo(void *buffer, int length, void *address);
	void Broadcast(void *buffer, int length);
	void Discard_In_Buffers(void);
	bool Open_Socket(int);                  // to the lobby, saying what goes on; false: told why not
	void Close_Socket(void);
};

extern WinsockInterfaceClass *PacketTransport;
#endif
