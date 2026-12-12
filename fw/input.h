#ifndef INPUT_H
#define INPUT_H

#include <stdint.h>

enum { MK_UP = 0x100, MK_DOWN, MK_LEFT, MK_RIGHT, MK_ENTER, MK_ESC, MK_BACK };

#define MISC_RGB15K      0x02   // 15 kHz RGB on the VGA connector (HDMI 480p)
#define MISC_DVI         0x04
#define MISC_REBOOT_NEXT 0x80

// what a pad button can do in a game: each is a key of the PC's keyboard
enum { ACT_FIRE, ACT_USE, ACT_RUN, ACT_STRAFE, ACT_PREV, ACT_NEXT, ACT_MAP, ACT_MENU, ACTS };
#define NO_BUTTON 0xFF

void input_init(void);
void input_poll(void);
void input_release_all(void);
int  input_menu_key(void);
void input_menu_push(int k);
int  input_take_menu_toggle(void);
int  input_take_reset(void);
int  input_pads_held(void);                   // Start + Z still held after opening the menu
void input_pad_setup(const uint8_t *act_btn, int swap);  // the button of each action: B C Z Y X A Start Mode; player 1 on the right
void input_pad_learn(int on);                 // the next pad button pressed is remembered
int  input_pad_learnt(void);                  // that button (0-7), or -1
void input_mouse_setup(int on, int speed);    // speed 1 .. 9, 5: as it comes

#endif
