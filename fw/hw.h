// NEXTDOSVAULT control processor: hardware registers (see next/host_soc.v)
#ifndef HW_H
#define HW_H

#include <stdint.h>

#define REG(n) (*(volatile uint32_t *)(0x10000000u + ((n) << 2)))

#define HOST_CTRL   REG(0x00)   // bit2 OSD
#define HOST_UIO  1
#define HOST_FPGA 2
#define HOST_OSD  4
#define HOST_DATA   REG(0x01)   // write: an OSD byte/word
#define SPI_DATA    REG(0x02)   // write: send byte; read: [8] busy, [7:0] rx
#define SPI_CTRL    REG(0x03)   // [0] SD CS (1 = deselect), [1] card, [2] flash (CS, clock and MISO), [15:8] divider
#define PS2_KBD     REG(0x04)   // read: [8] valid, [7:0] byte (pops)
#define PS2_MOUSE   REG(0x05)
#define KEYB_LO     REG(0x06)   // Next membrane matrix bits 0..31
#define KEYB_HI     REG(0x07)   // bits 32..55
#define PS2_LINES   REG(0x0A)   // write [3:2] data low, [1:0] clk low; read [3:2] data, [1:0] clk
#define UART        REG(0x0B)   // write byte / read [0] busy
#define MISC        REG(0x0C)   // [1] 15 kHz RGB on VGA, [2] DVI (no HDMI audio), [7] reboot to the Next
#define INPUTS      REG(0x0D)   // [5:0] joy L, [13:8] joy R, [18:16] buttons
#define MS_TIMER    REG(0x0E)   // milliseconds since power-on
#define POST        REG(0x12)   // status code
#define SPI_BURST   REG(0x18)   // write: receive N bytes (0xFF out); read: next 32-bit word, first byte in [7:0]
#define JOY_RAW     REG(0x1A)   // [5:0] joy L, [10:6] L: Z Y X A Start, [16:11] joy R, [21:17] R: Z Y X A Start, [22] L Mode, [23] R Mode
#define VIDEO       REG(0x1B)   // [1:0] scanlines, [3] 4:3, [14] 720p
#define CORE_CFG    REG(0x1C)
#define CORE_CFG2   REG(0x1D)   // [7:0] music volume, [15:8] effects volume (128: as it comes), [16] two AdLib chips, [18:17] reverb,
                                // [20:19] chorus, [24:21] bass, [28:25] treble (0 .. 8, 4: as it comes)
#define SPI_CRC     REG(0x1F)   // read: [0] the last burst (data + its 2 CRC bytes) failed CRC16
#define GAME_EVENT  REG(0x20)   // write: an input event (game/lib/ngame.c unpacks it); read: [0] no room
#define GAME_SET    REG(0x21)   // the settings word the game reads (ngame.h's NG_SET_*)
#define GAME_RQ     REG(0x22)   // read: [31] a request waits, [21:0] its address; write: it is done
#define GAME_SHOWN  REG(0x23)   // [15:0] pictures finished

// the Pi on the accelerator header (next/pi_link.v)
#define PI_CON      REG(0x28)   // write: a byte to the Pi's console; read: [8] still sending, [9] the Pi's serial line is high
#define PI_RX       REG(0x29)   // read: [8] a byte came from the console, [7:0] it (pops)
#define PI_CTRL     REG(0x2A)   // write: [0] the console, [1] the link may arm, [7:4] [11:8] [15:12] timing;
                                // read: [0] serial line high, [1] armed, [2] a run is going, [3] the last run timed out
#define PI_RUN      REG(0x2B)   // write: a test run: [1:0] mode, [4:2] gap, [31:8] words
#define PI_CLK      REG(0x2C)   // its clocks (48 MHz)
#define PI_DONE     REG(0x2D)   // its words
#define PI_LONG     REG(0x2E)   // the longest wait for one word, clocks
#define PI_ERR      REG(0x2F)   // [31:16] wrong words the Pi saw, [15:0] the core

#define SRAM        0x20000000u // the 4 MB SRAM, in this CPU's memory (data only)
#define SRAM_SIZE   0x400000u

#define BTN_DRIVE  (1u << 16)   // "Drive" / DivMMC button
#define BTN_NMI    (1u << 17)   // NMI / Multiface button
#define BTN_RESET  (1u << 18)

// core_cfg (next/doomnext_core.v)
#define CC_RUN        (1u << 0)
#define CC_PAUSE      (1u << 1)
#define CC_MONO       (1u << 2)
#define CC_MDPAD      (1u << 17)
#define CC_LOWPASS(m) ((uint32_t)(m) << 19)

static inline uint32_t millis(void) { return MS_TIMER; }
void delay_ms(uint32_t ms);

#endif
