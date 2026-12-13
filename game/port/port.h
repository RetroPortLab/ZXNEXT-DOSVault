// NEXTDOSVAULT: between the parts of the port
#ifndef PORT_H
#define PORT_H
#include <stdint.h>

// the game CPU's interrupts (the music and the mixer run in them)
static inline uint32_t irq_off(void) { uint32_t s; __asm__ volatile("csrrci %0, mstatus, 8" : "=r"(s) :: "memory"); return s & 8; }
static inline void irq_back(uint32_t s) { __asm__ volatile("csrs mstatus, %0" :: "r"(s) : "memory"); }

void port_irq_start(void);          // the interrupt handler in place, interrupts on
void mixer_irq(void);               // i_sfx.c: the sample queue runs low
void port_save_settings(void);      // m_config.c: if they changed
#define TICK_US 7143                // opl_next.c: its tick, 140 times a second
void opl_tick(void);
extern void (*port_tick)(void);     // also called then (i_gmmusic.c)

// what differs between the games (game/<name>/*.c)
int  port_in_menu(void);            // the game's own menu is up
int  port_typing(void);             // the player types a text
int  port_in_level(void);           // keys W A S D walk
void port_keys(void);               // the game's own keys, before its settings are read
int  port_game_key(int k, int strafe);       // a key pressed in a level (Strafe held or not): what it is then
void port_settings(uint32_t now, uint32_t before);      // the menu's settings word changed

#endif
