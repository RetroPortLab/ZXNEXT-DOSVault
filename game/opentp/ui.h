/* NEXTDOSVAULT: what is left of OpenTP's interface layer: the mouse and the
   typed text of one picture, in units of 640 x 400 (two for every dot). */
#ifndef OTP_UI_H
#define OTP_UI_H
#include <stdint.h>
#define UI_W 640
#define UI_H 400

typedef struct {
    int mx, my, down, pressed, released, rpressed, wheel;
    int hot_blocked;                 /* the mouse is on a part of a screen, not on the park */
    int clicks;                      /* buttons pressed in this picture (their sound) */
    int focus;                       /* a field takes the typed text */
    char typed[64]; int backspace;
} Ui;

static inline void ui_begin(Ui *u) { u->hot_blocked = 0; u->clicks = 0; }
static inline void ui_block(Ui *u, int x, int y, int w, int h)
{
    if (u->mx >= x && u->my >= y && u->mx < x + w && u->my < y + h) u->hot_blocked = 1;
}
#endif