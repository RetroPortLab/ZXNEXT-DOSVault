// NEXTDOSVAULT: Command & Conquer's network: the Next's WiFi module (an ESP8266
// with Espressif's AT commands) and one UDP link, to the lobby relay on the
// server (netserver/lobby.py says how it talks).  The relay is like a local
// network for all who are there: the game's own screens find the others on it.
//
// The module joins the WiFi network it was given in NextZXOS by itself, and
// nothing is stored in it.  The core holds it in reset until it is wanted here.
// Once the link is open the work is done in the timer's interrupt, 240 times a
// second, and whenever the game looks for packets: bytes come in all the time,
// and the serial port's 2 KB last for 180 ms.
//
// The module needs a while for each datagram, so all the packets that wait
// go out together in one, whoever they are for.
//
// From game/net/net_esp.c.  GPL-3.0 or later
#include "next_cnc.h"
#include "function.h"                          // (the game's: td/ or ../redalert/ra/)
#define NEXT_GAME_NET
#include "next_game.h"
#include "common/wsproto.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HOST    "149.248.206.177"
#define PORT    2360
#define E_BYTE  0x100
#define E_FULL  0x200
#define E_LOST  0x400
#define E_BUSY  0x800
#define E_SPEED(baud) (0x80000000u | ((48000000u + (baud) / 2) / (baud) - 1))
#define E_RESET 0xC0000000u
enum { DATAGRAM = 1024, BOX = 1000, QUEUE = 8192, HEAD = 6, EVERYBODY = 0xFFFF, KEEP_ALIVE = 5000 };

WinsockInterfaceClass *PacketTransport;

// ------------------------------------------------------------ packets for the game
static uint8_t queue[QUEUE];                    // each: from whom (2), length (2), the bytes
static volatile unsigned q_in, q_out;           // (they only go up)
static inline uint8_t &at(unsigned n) { return queue[n % QUEUE]; }

// ------------------------------------------------------------ packets for others
static uint8_t box[BOX], out[BOX];              // what is being gathered, and what is on its way
static volatile int box_n, out_n;
static uint8_t token[4];
static bool known;                              // the relay has welcomed us
static uint16_t number;
static uint32_t last_out;
static unsigned lost, sent, got;

// ------------------------------------------------------------ what the module says
enum { R_NONE, R_OK, R_ERROR, R_READY };
static volatile int reply, status;              // to the last command; AT+CIPSTATUS's: 2 an address, 3 a link, 4 it ended, 5 no WiFi
static char line[80];
static int line_n;
static uint8_t in_p[DATAGRAM];
static int in_n, in_len;                        // in_len: bytes of a datagram still to come
static int doubt;                               // some bytes are missing, up to this many on: nothing is sure

enum { S_SHUT, S_IDLE, S_ASKED, S_SENDING, S_OPENING };
static volatile int state;
static uint32_t state_t;
static int errors;                              // commands refused, one after another
static char open_cmd[100];

static void put(const char *s) { while (*s) NG_ESP = (uint8_t) *s++; }
static void set_state(int s) { state = s; state_t = NG_MS; }
static bool begins(const char *s) { return !strncmp(line, s, strlen(s)); }
static unsigned word(const uint8_t *p) { return p[0] | p[1] << 8; }

static void line_end(void)
{
	line[line_n] = 0;
	line_n = 0;
	if (!line[0]) return;
	if (!strcmp(line, "OK")) {
		reply = R_OK;
		if (state == S_OPENING) { errors = 0; set_state(S_IDLE); }
	} else if (!strcmp(line, "SEND OK")) {
		errors = 0;
		sent++;
		if (state == S_SENDING) set_state(S_IDLE);
	} else if (!strcmp(line, "ERROR") || !strcmp(line, "FAIL") || !strcmp(line, "SEND FAIL") || begins("link is not") || begins("DNS Fail")) {
		reply = R_ERROR;
		if (state > S_IDLE) { errors++; set_state(S_IDLE); }
	} else if (begins("busy")) {                // (it was still at something: again soon)
		if (state == S_ASKED) set_state(S_IDLE);
	} else if (begins("STATUS:")) status = line[7] - '0';
	else if (!strcmp(line, "ready")) reply = R_READY;
	else if (!strcmp(line, "CLOSED") || begins("WIFI DISCONNECT")) errors += 3;
}

static void hello(void)
{
	memset(out, 0, 16);
	out[0] = 0xCC; memcpy(out + 2, NEXT_NET_NAME, 3);
	out[5] = number; out[6] = number >> 8;      // (the number we had, if the relay was started afresh: the others know us by it)
	out_n = 16;
}

static void datagram(const uint8_t *p, int n)
{
	if (n < 2 || p[0] != 0xCC) return;
	if (p[1] == 0 && n == 8) {
		memcpy(token, p + 2, 4);
		number = word(p + 6);
		known = true;
	} else if (p[1] == 3) known = false;        // (the relay was started afresh)
	else if (p[1] == 1) {
		got++;
		for (int i = 2; i + 4 <= n; ) {
			const int length = word(p + i + 2) + 4;
			if (i + length > n) break;
			if (QUEUE - (q_in - q_out) < (unsigned) length) { lost++; break; }
			for (int k = 0; k < length; k++) at(q_in + k) = p[i + k];
			q_in = q_in + length;
			i += length;
		}
	}
}

static void byte_in(int c)
{
	if (doubt && !--doubt) { in_len = line_n = 0; return; }
	if (in_len) {
		if (in_n < DATAGRAM) in_p[in_n] = c;
		in_n++;
		if (--in_len == 0 && state != S_SHUT) { if (!doubt && in_n <= DATAGRAM) datagram(in_p, in_n); else lost++; }
		return;
	}
	if (c == '\n') { line_end(); return; }
	if (c == '\r' || (c == ' ' && !line_n)) return;
	if (c == '>' && !line_n) {
		if (state != S_ASKED) return;
		for (int i = 0; i < out_n; i++) NG_ESP = out[i];
		out_n = 0;
		last_out = NG_MS;
		set_state(S_SENDING);
		return;
	}
	if (line_n < (int) sizeof(line) - 1) line[line_n++] = c;
	if (c == ':' && line_n > 5 && !memcmp(line, "+IPD,", 5)) {
		line[line_n] = 0;
		line_n = 0;
		in_len = atoi(line + 5);                // (a sender's address may follow it)
		in_n = 0;
		if (in_len < 0 || in_len > 4096) in_len = 0;
	}
}

static uint32_t pump_in(void)
{
	uint32_t v;
	while ((v = NG_ESP) & E_BYTE) {
		if (v & E_LOST) doubt = 2100;           // (after what the serial port still holds)
		byte_in(v & 0xFF);
	}
	return v;
}

static void pump(void)                          // (with interrupts off, or from one)
{
	pump_in();
	if (state == S_SHUT) return;
	const uint32_t t = NG_MS - state_t;
	if (state != S_IDLE) {
		if (t > (state == S_OPENING ? 5000u : 1500u)) { errors++; set_state(S_IDLE); }      // (no word from it)
		return;
	}
	if (errors >= 3) {                          // the link is gone: make it again, as the relay knows it
		if (t < 500) return;
		errors = 0;
		put(open_cmd);
		set_state(S_OPENING);
		return;
	}
	if (!out_n) {
		if (!known) { if (NG_MS - last_out < 1000) return; hello(); }
		else if (box_n || NG_MS - last_out > KEEP_ALIVE) {
			out[0] = 0xCC; out[1] = 1;
			memcpy(out + 2, token, 4);
			memcpy(out + HEAD, box, box_n);
			out_n = HEAD + box_n;
			box_n = 0;
		} else return;
	}
	if (t < (errors ? 20u : 0)) return;
	char s[32];
	snprintf(s, sizeof(s), "AT+CIPSEND=%d\r\n", out_n);
	put(s);
	set_state(S_ASKED);
}
static void pump_now(void) { const uint32_t s = next_irq_off(); pump(); next_irq_back(s); }
void next_net_poll(void) { if (state != S_SHUT) pump(); }

static void send_to(int whom, const void *p, int n)
{
	const uint32_t s = next_irq_off();
	if (state == S_SHUT || !known || HEAD + box_n + 4 + n > BOX) lost++;    // (packets may be lost: the game sends them again)
	else {
		uint8_t *b = box + box_n;
		b[0] = whom; b[1] = whom >> 8; b[2] = n; b[3] = n >> 8;
		memcpy(b + 4, p, n);
		box_n = box_n + 4 + n;
	}
	pump();
	next_irq_back(s);
}

// ------------------------------------------------------------ getting it ready
static bool given_up;
static bool waiting(void)                       // false: the player wants to go
{
	static uint32_t called;
	pump_now();
	if (NG_MS - called >= 50) {
		called = NG_MS;
		Call_Back();
		while (Keyboard->Check()) if ((Keyboard->Get() & 0xFF) == VK_ESCAPE) given_up = true;
	}
	return !given_up;
}
static void wait_ms(uint32_t ms) { const uint32_t t = NG_MS; while (NG_MS - t < ms && waiting()) ; }

static int command(const char *s, uint32_t ms)
{
	const uint32_t t = NG_MS;
	reply = R_NONE;
	put(s);
	put("\r\n");
	while (reply == R_NONE && NG_MS - t < ms && waiting()) ;
	return reply;
}
static bool there(int tries) { while (tries-- && !given_up) if (command("AT", 250) == R_OK) return true; return false; }

static void start_module(void)                  // out of reset: it says "ready" in about half a second
{
	NG_ESP = E_RESET | 1;
	wait_ms(100);
	reply = R_NONE;
	NG_ESP = E_RESET;
	const uint32_t t = NG_MS;
	while (reply != R_READY && NG_MS - t < 2000 && waiting()) ;
	wait_ms(100);
	line_n = in_len = doubt = 0;
}

static bool find_module(void)
{
	static const uint32_t speeds[] = { 1152000, 921600, 576000, 460800, 230400, 2000000, 57600, 38400, 19200, 9600, 115200 };
	NG_ESP = E_SPEED(115200);
	start_module();
	if (there(8)) return true;
	// it may wait for the rest of a packet, or pass everything on
	for (int i = 0; i < 1100 && waiting(); i++) { while (pump_in() & E_FULL) ; put("\r\n"); }
	wait_ms(1200);
	put("+++");
	wait_ms(1200);
	if (there(2)) return true;
	for (unsigned i = 0; i < sizeof(speeds) / sizeof(speeds[0]) && !given_up; i++) {
		while (pump_in() & E_BUSY) ;
		NG_ESP = E_SPEED(speeds[i]);
		line_n = in_len = doubt = 0;
		if (there(2)) return true;
	}
	if (given_up) return false;
	start_module();                             // afresh
	return there(8);
}

static const char *connect(void)                // 0, or what is wrong
{
	static bool ready;                          // (it answers, at this speed)
	const uint32_t t = NG_MS;
	if (!ready) {
		next_net_show("Looking for the WiFi module");
		if (!find_module()) return "The WiFi module doesn't answer";
		ready = true;
		command("ATE0", 500);
		command("AT+CIPSERVER=0", 500);         // (what may be left from before; refused if nothing is)
		command("AT+CIPCLOSE=5", 500);
		command("AT+CIPCLOSE", 500);
		command("AT+CIPMODE=0", 500);
		if (command("AT+CIPMUX=0", 1000) != R_OK) command("AT+CIPMUX=0", 1000);
	}
	next_net_show("Waiting for the WiFi");
	for (;;) {
		status = 0;
		command("AT+CIPSTATUS", 1000);
		if (status >= 2 && status <= 4) break;
		if (given_up || NG_MS - t > 30000) return "No WiFi: set it up in NextZXOS";
		wait_ms(500);
	}
	next_net_show("Calling the server");
	const char *host = ng_arg("netserver", 0);  // (a test's: address:port)
	char name[64];
	int port = PORT;
	snprintf(name, sizeof(name), "%s", host ? host : HOST);
	if (char *c = strchr(name, ':')) { *c = 0; port = atoi(c + 1); }
	// (a port of our own: the relay tells players behind one router apart by it)
	snprintf(open_cmd, sizeof(open_cmd), "AT+CIPSTART=\"UDP\",\"%s\",%d,%d,0", name, port, 20000 + (int) (NG_US % 30000));
	if (command(open_cmd, 10000) != R_OK && command(open_cmd, 10000) != R_OK) return "Can't find the server";
	strcat(open_cmd, "\r\n");
	const uint32_t s = next_irq_off();
	errors = 0;
	number = 0;
	known = false;
	q_in = q_out = 0;
	box_n = out_n = 0;
	lost = sent = got = 0;
	last_out = NG_MS - 1000;
	set_state(S_IDLE);
	next_irq_back(s);
	const uint32_t t1 = NG_MS;
	while (!known && NG_MS - t1 < 8000 && waiting()) ;
	return known ? 0 : "The server doesn't answer";
}

static void shut(void)
{
	if (state == S_SHUT) return;
	const uint32_t t = NG_MS;
	while ((state != S_IDLE || box_n || out_n) && NG_MS - t < 500) pump_now();
	if (known && state == S_IDLE) {             // goodbye
		const uint32_t s = next_irq_off();
		out[0] = 0xCC; out[1] = 2;
		memcpy(out + 2, token, 4);
		out_n = 6;
		next_irq_back(s);
		do pump_now(); while ((state != S_IDLE || out_n) && NG_MS - t < 1000);
	}
	const uint32_t s = next_irq_off();
	state = S_SHUT;
	known = false;
	next_irq_back(s);
	given_up = false;
	reply = R_NONE;
	put("AT+CIPCLOSE\r\n");
	const uint32_t t1 = NG_MS;
	while (reply == R_NONE && NG_MS - t1 < 500) pump_now();
	next_logf("network: %u datagrams sent, %u received, %u lost", sent, got, lost);
}

// ------------------------------------------------------------ the game's side
bool UDPInterfaceClass::Open_Socket(int)
{
	if (state != S_SHUT) return true;
	given_up = false;
	Keyboard->Clear();
	const char *wrong = connect();
	if (!wrong) return true;
	const bool asked = given_up;
	next_logf("network: %s", asked ? "left" : wrong);
	shut();
	given_up = false;
	if (!asked) WWMessageBox().Process(wrong);
	return false;
}
void UDPInterfaceClass::Close_Socket(void) { shut(); }

int UDPInterfaceClass::Read(void *buffer, int &length, void *address, int &)
{
	pump_now();
	while (q_in != q_out) {
		const unsigned o = q_out;
		const int from = at(o) | at(o + 1) << 8, n = at(o + 2) | at(o + 3) << 8;
		const bool fits = n <= length;
		if (fits) for (int i = 0; i < n; i++) ((uint8_t *) buffer)[i] = at(o + 4 + i);
		q_out = o + 4 + n;
		if (!fits) continue;
		uint8_t *a = (uint8_t *) address;
		memset(a, 0, sizeof(IPXAddressClass));
		a[4] = from; a[5] = from >> 8;          // (after the network's four)
		return length = n;
	}
	return 0;
}
void UDPInterfaceClass::WriteTo(void *buffer, int length, void *address)
{
	const uint8_t *a = (const uint8_t *) address;
	send_to(a[4] | a[5] << 8, buffer, length);
}
void UDPInterfaceClass::Broadcast(void *buffer, int length) { send_to(EVERYBODY, buffer, length); }
void UDPInterfaceClass::Discard_In_Buffers(void) { const uint32_t s = next_irq_off(); q_out = q_in; next_irq_back(s); }
