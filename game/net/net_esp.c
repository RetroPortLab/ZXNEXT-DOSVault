// NEXTDOSVAULT: the Next's WiFi module (an ESP8266 with Espressif's AT commands)
// as Chocolate Doom's network: one UDP link, to the server.
//
// The module remembers the WiFi network it was given in NextZXOS and joins it
// by itself.  The core holds it in reset until a game asks for it here.  It is
// used at the speed it is found at, and nothing is stored in it.  Once the link is open all the work is done in the timer's interrupt, 140
// times a second, or when somebody waits: bytes come in all the time, and the
// serial port's 2 KB last for 180 ms.
//
//   to send:  AT+CIPSEND=20 <cr><lf>,  then after its ">"  the 20 bytes;
//             "SEND OK" when they are gone
//   to us:    +IPD,20:  and the 20 bytes, between any two lines
//
// GPL-2.0 or later
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "doomtype.h"
#include "i_system.h"
#include "i_timer.h"
#include "m_argv.h"
#include "net_defs.h"
#include "net_io.h"
#include "net_packet.h"
#include "net_sdl.h"
#include "net_next.h"
#include "ngame.h"
#include "port.h"

#define PORT    2342                // a Chocolate Doom server's
#define PACKET  1024                // the longest one
#define E_BYTE  0x100
#define E_FULL  0x200
#define E_LOST  0x400
#define E_BUSY  0x800
#define E_SPEED(baud) (0x80000000u | ((48000000u + (baud) / 2) / (baud) - 1))
#define E_RESET 0xC0000000u

// ------------------------------------------------------------ queues of packets
// (a length of two bytes before each)
#define QUEUE 4096
typedef struct { byte b[QUEUE]; volatile unsigned in, out; } queue_t;       // (in and out only go up)
static queue_t to_us, to_esp;
#define AT(q, n) (q)->b[(n) & (QUEUE - 1)]

static boolean queue_put(queue_t *q, const byte *p, unsigned n)
{
    unsigned in = q->in;
    if (QUEUE - (in - q->out) < n + 2) return false;
    AT(q, in) = n; AT(q, in + 1) = n >> 8;
    for (unsigned i = 0; i < n; i++) AT(q, in + 2 + i) = p[i];
    q->in = in + 2 + n;
    return true;
}
static unsigned queue_next(const queue_t *q) { return q->in == q->out ? 0 : AT(q, q->out) | AT(q, q->out + 1) << 8; }

// ------------------------------------------------------------ what the module says
enum { R_NONE, R_OK, R_ERROR, R_READY };
static volatile int reply;          // to the last command
static volatile int status;         // AT+CIPSTATUS's: 2 an address, 3 a link, 4 the link ended, 5 no WiFi
static char  line[80];
static int   line_n;
static byte  in_p[PACKET];
static int   in_n, in_len;          // in_len: bytes of a packet still to come
static int   doubt;                 // some are missing, up to this many on: no packet is sure

// the link, once it is open
enum { S_SHUT, S_IDLE, S_ASKED, S_SENDING, S_OPENING };
static volatile int state;
static uint32_t state_t;
static int   errors;                // commands refused, one after another
static char  open_cmd[100];
static unsigned lost, sent, got;

// (a look at the register takes a byte out of it, so nothing but pump() may look;
// the 2 KB on the way out hold the longest packet and its command)
static void put(const char *s) { while (*s) NG_ESP = (byte) *s++; }
static void set_state(int s) { state = s; state_t = NG_MS; }

static boolean begins(const char *s) { return !strncmp(line, s, strlen(s)); }

static void line_end(void)
{
    line[line_n] = 0;
    line_n = 0;
    if (!line[0]) return;
    if (!strcmp(line, "OK"))
    {
        reply = R_OK;
        if (state == S_OPENING) { errors = 0; set_state(S_IDLE); }
    }
    else if (!strcmp(line, "SEND OK"))
    {
        errors = 0;
        sent++;
        if (state == S_SENDING) set_state(S_IDLE);
    }
    else if (!strcmp(line, "ERROR") || !strcmp(line, "FAIL") || !strcmp(line, "SEND FAIL") || begins("link is not") || begins("DNS Fail"))
    {
        reply = R_ERROR;
        if (state > S_IDLE) { errors++; set_state(S_IDLE); }
    }
    else if (begins("busy"))        // (it was still at something: again soon)
    {
        if (state == S_ASKED) set_state(S_IDLE);
    }
    else if (begins("STATUS:")) status = line[7] - '0';
    else if (!strcmp(line, "ready")) reply = R_READY;
    else if (!strcmp(line, "CLOSED") || begins("WIFI DISCONNECT")) errors += 3;
}

static void packet_send(void)
{
    unsigned n = queue_next(&to_esp);
    for (unsigned i = 0; i < n; i++) NG_ESP = AT(&to_esp, to_esp.out + 2 + i);
    to_esp.out += n + 2;
}

static void byte_in(int c)
{
    if (doubt && !--doubt) { in_len = line_n = 0; return; }
    if (in_len)
    {
        if (in_n < PACKET) in_p[in_n] = c;
        in_n++;
        if (--in_len == 0 && state != S_SHUT)
        {
            if (!doubt && in_n <= PACKET && queue_put(&to_us, in_p, in_n)) got++; else lost++;
        }
        return;
    }
    if (c == '\n') { line_end(); return; }
    if (c == '\r' || (c == ' ' && !line_n)) return;
    if (c == '>' && !line_n)
    {
        if (state == S_ASKED) { packet_send(); set_state(S_SENDING); }
        return;
    }
    if (line_n < (int) sizeof(line) - 1) line[line_n++] = c;
    if (c == ':' && line_n > 5 && !memcmp(line, "+IPD,", 5))
    {
        line[line_n] = 0;
        line_n = 0;
        in_len = atoi(line + 5);    // (a sender's address may follow it)
        in_n = 0;
        if (in_len < 0 || in_len > 4096) in_len = 0;
    }
}

static uint32_t pump_in(void)
{
    uint32_t v;
    while ((v = NG_ESP) & E_BYTE)
    {
        if (v & E_LOST) doubt = 2100;       // (after what the serial port still holds)
        byte_in(v & 0xFF);
    }
    return v;
}

static void pump(void)
{
    uint32_t t;
    pump_in();
    if (state == S_SHUT) return;
    t = NG_MS - state_t;
    if (state == S_IDLE)
    {
        unsigned n = queue_next(&to_esp);
        if (errors >= 3)            // the link is gone: make it again, as the server knows it
        {
            if (t < 500) return;
            errors = 0;
            put(open_cmd);
            set_state(S_OPENING);
        }
        else if (n && t >= (errors ? 20u : 0))
        {
            char s[32];
            snprintf(s, sizeof(s), "AT+CIPSEND=%u\r\n", n);
            put(s);
            set_state(S_ASKED);
        }
    }
    else if (t > (state == S_OPENING ? 5000u : 1500u)) { errors++; set_state(S_IDLE); }       // (no word from it)
}

static void pump_now(void)
{
    uint32_t s = irq_off();
    pump();
    irq_back(s);
}

// ------------------------------------------------------------ getting it ready
static void wait_ms(uint32_t ms) { uint32_t t = NG_MS; while (NG_MS - t < ms) pump(); }

static int command(const char *s, uint32_t ms)
{
    uint32_t t = NG_MS;
    reply = R_NONE;
    put(s);
    put("\r\n");
    while (reply == R_NONE && NG_MS - t < ms) pump();
    return reply;
}

static boolean there(int tries) { while (tries--) if (command("AT", 250) == R_OK) return true; return false; }

// out of reset: it says "ready" in about half a second
static void start_module(void)
{
    uint32_t t;
    NG_ESP = E_RESET | 1;
    I_Sleep(100);
    reply = R_NONE;
    NG_ESP = E_RESET;
    t = NG_MS;
    while (reply != R_READY && NG_MS - t < 2000) pump();
    wait_ms(100);
    line_n = in_len = doubt = 0;
}

static boolean find_module(void)
{
    static const uint32_t speeds[] = { 1152000, 921600, 576000, 460800, 230400, 2000000, 57600, 38400, 19200, 9600, 115200 };
    NG_ESP = E_SPEED(115200);
    start_module();
    if (there(8)) return true;
    // it may wait for the rest of a packet, or pass everything on
    for (int i = 0; i < 1100; i++) { while (pump_in() & E_FULL) ; put("\r\n"); }
    wait_ms(1200);
    put("+++");
    wait_ms(1200);
    if (there(2)) return true;
    for (unsigned i = 0; i < arrlen(speeds); i++)
    {
        while (pump_in() & E_BUSY) ;
        NG_ESP = E_SPEED(speeds[i]);
        line_n = in_len = doubt = 0;
        if (there(2)) return true;
    }
    // start it afresh
    net_screen("Internet game", "Starting the WiFi module again");
    start_module();
    return there(8);
}

static void shut(void)
{
    uint32_t t = NG_MS;
    if (state == S_SHUT) return;
    while ((state != S_IDLE || queue_next(&to_esp)) && NG_MS - t < 500) pump_now();
    port_net_tick = NULL;
    state = S_SHUT;
    command("AT+CIPCLOSE", 500);
    printf("Network: %u packets sent, %u received, %u lost\n", sent, got, lost);
}

static boolean esp_init(void)
{
    static boolean done;
    uint32_t t = NG_MS;
    if (done) return true;
    done = true;
    net_screen("Internet game", "Looking for the WiFi module");
    if (!find_module()) I_Error("The WiFi module doesn't answer");
    command("ATE0", 500);
    command("AT+CIPSERVER=0", 500);             // (what may be left from before; refused if nothing is)
    command("AT+CIPCLOSE=5", 500);
    command("AT+CIPCLOSE", 500);
    command("AT+CIPMODE=0", 500);
    if (command("AT+CIPMUX=0", 1000) != R_OK) command("AT+CIPMUX=0", 1000);
    net_screen("Internet game", "Waiting for the WiFi");
    for (;;)
    {
        status = 0;
        command("AT+CIPSTATUS", 1000);
        if (status >= 2 && status <= 4) break;
        if (NG_MS - t > 30000) I_Error("No WiFi: set it up in NextZXOS");
        wait_ms(500);
    }
    return true;
}

// ------------------------------------------------------------ the module for net_io.c
static net_addr_t server;
int net_room, net_mission;
static char host[64];               // the server, and its first room's port
static int port;

static int open_link(int room, uint32_t ms)
{
    // (a port of our own: the server tells players behind one router apart by it)
    snprintf(open_cmd, sizeof(open_cmd), "AT+CIPSTART=\"UDP\",\"%s\",%d,%d,0", host, port + 2 * (room - 1), 20000 + (int) (NG_US % 30000));
    return command(open_cmd, ms);
}

// (before there is a link for the game: all of it is done here, not in the interrupt)
int net_ask(int room, const byte *question, int n, byte *answer, int max)
{
    uint32_t t;
    int len = 0;
    errors = 0;
    to_us.in = to_us.out = to_esp.in = to_esp.out = 0;
    if (open_link(room, 5000) == R_OK)
    {
        strcat(open_cmd, "\r\n");
        set_state(S_IDLE);
        for (int tries = 0; tries < 2 && !len; tries++)
        {
            queue_put(&to_esp, question, n);
            for (t = NG_MS; NG_MS - t < 600 && !(len = queue_next(&to_us)); ) pump();
        }
        if (len > max) len = max;
        for (int i = 0; i < len; i++) answer[i] = AT(&to_us, to_us.out + 2 + i);
        for (t = NG_MS; state != S_IDLE && NG_MS - t < 500; ) pump();
    }
    state = S_SHUT;
    command("AT+CIPCLOSE", 500);
    to_us.in = to_us.out = to_esp.in = to_esp.out = 0;
    return len;
}

static net_addr_t *esp_resolve(const char *name)
{
    const char *c = strchr(name, ':');
    int n = c ? c - name : (int) strlen(name), r;
    port = c ? atoi(c + 1) : PORT;
    if (state != S_SHUT) return &server;
    if (n < 1 || n >= (int) sizeof(host)) I_Error("The server's address is wrong");
    memcpy(host, name, n);
    host[n] = 0;
    if (port < 1 || port > 65535 || strspn(host, "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ.-_") != (unsigned) n) I_Error("The server's address is wrong");
    r = M_CheckParmWithArgs("-room", 1);
    net_room = r ? atoi(myargv[r + 1]) : 0;
    if (net_room < 1 || net_room > NET_ROOMS) net_room = net_choose_room();
    net_screen("Internet game", "Calling the server");
    r = open_link(net_room, 10000);
    if (r != R_OK) r = open_link(net_room, 10000);
    if (r != R_OK) I_Error("Can't find the server");
    strcat(open_cmd, "\r\n");
    server.module = &net_sdl_module;
    errors = 0;
    to_us.in = to_us.out = to_esp.in = to_esp.out = lost = 0;
    set_state(S_IDLE);
    port_net_tick = pump;
    port_irq_start();
    NG_TIMER = TICK_US;             // (the music's tick as well)
    return &server;
}

static void esp_send(net_addr_t *addr, net_packet_t *packet)
{
    // (no room: lost, as packets may be)
    if (packet->len && packet->len <= PACKET) queue_put(&to_esp, packet->data, packet->len);
    pump_now();
}

boolean NET_SendReady(void) { return state == S_IDLE && !queue_next(&to_esp); }

static boolean esp_recv(net_addr_t **addr, net_packet_t **packet)
{
    unsigned n;
    pump_now();
    if (!(n = queue_next(&to_us))) return false;
    *packet = NET_NewPacket(n);
    for (unsigned i = 0; i < n; i++) (*packet)->data[i] = AT(&to_us, to_us.out + 2 + i);
    (*packet)->len = n;
    to_us.out += n + 2;
    *addr = &server;
    NET_ReferenceAddress(&server);
    return true;
}

static void esp_name(net_addr_t *addr, char *to, int n) { snprintf(to, n, "the server"); }
static void esp_free(net_addr_t *addr) {}

net_module_t net_sdl_module = { esp_init, NULL, esp_send, esp_recv, esp_name, esp_free, esp_resolve };

// (run after the goodbye to the server, as the last one in is the first one called)
void NET_BindVariables(void) { I_AtExit(shut, true); }
