// Made from internal/port/pause.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

// Pause, the quit question and the high score entry. In PD.EXE the pause
// and the quit question wait for keys in a loop without frames, and the
// high score entry waits the same way for the sound driver to take its
// jingle. On DOS the timer interrupt and the keyboard interrupt end those
// loops; here nothing would, and the host would hang. As in the Fantasies
// frontend, the game keeps running frames while it waits: these ports
// wait a frame (wait_vsync) in each turn of those loops and otherwise do
// what the original does.
void Ball::soundVolume(u16 cx) {
	c.SetAL(6);
	c.CX = cx;
	c.Int(0x66);
}

// statePause (game state 8, entered by ball_frame on P): the music goes
// quiet and the pause text stays until a key is pressed; Esc asks to
// quit.
void Ball::statePause() {
	call(N_clear_keyboard_state);
	soundVolume(1);
	for (; ; ) {
		c.DI = V::pauseText;
		call(N_show_text);
		if (keyBit(0x200)) {
			call(N_confirm_quit);
			if (c.CF) {
				call(N_sound_driver_unload);
				ww(V::gameState, 0);
				return;
			}
		}
		// the original misses the extended keys (80h up): the right Ctrl
		// and Down, by default a flipper and the plunger
		u16 codes = 0x10;
		if (QuickServe) {
			codes = 32;
		}
		bool any = false;
		for (u16 i = 0x0; i < codes; i += 2) {
			if (rw((u16)(V::keyState + i)) != 0) {
				any = true;
			}
		}
		if (any) {
			break;
		}
		call(N_wait_vsync);
	}
	call(N_clear_keyboard_state);
	ww(V::gameState, 5);
	soundVolume(0x100);
}

// confirmQuit shows the quit question and waits for Y (CF set) or N (CF
// clear, the text is cleared and the quit request dropped).
void Ball::confirmQuit() {
	Host->Question = true;
	Later later1([&]() {
		Host->Question = false;
	});
	c.DI = V::quitText;
	call(N_show_text);
	for (; ; ) {
		if (keyBit(0x2002)) {
			call(N_clear_keyboard_state);
			c.CF = true;
			return;
		}
		if (keyBit(0x206)) {
			call(N_clear_keyboard_state);
			c.DI = V::blankText;
			call(N_show_text);
			wb(V::quitRequest, 0);
			c.CF = false;
			return;
		}
		call(N_wait_vsync);
	}
}

