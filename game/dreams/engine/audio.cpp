// Made from internal/port/audio.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

u16 Ball::moduleSlot() {
	return (u16)((u8)(rb(V::tableNumber) + 2));
}

u16 Ball::startOrder() {
	return c.RW(MUSIC, (u16)(startOrders + (u16)(2 * moduleSlot())));
}

// Both entries into the DOS install/exec path now use the built-in player.
// There is no drive change, SOUND.CFG lookup or child process.
void Ball::installSound() {
	wb(V::soundDriverActive, 0);
	c.CF = false;
}

void Ball::initSound() {
	Regs saved = regs();
	u16 ds = c.DS;
	u16 es = c.ES;
	Later later1([&]() {
		setRegs(saved);
		c.DS = ds;
		c.ES = es;
	});
	c.DS = MUSIC;
	c.ES = DATA;
	c.DX = c.RW(MUSIC, (u16)(moduleRecords + (u16)(4 * moduleSlot())));
	c.SetAL(0x12);
	c.Int(0x66);
	if (c.AL() != 0) {
		c.CF = true;
		return;
	}
	if ((s8)(rb(V::tableNumber)) >= 0) {
		playOrder(startOrder());
		waitVsync();
	}
	wb(V::fadeDirection, 0);
	// The frame clock already delivers the timer callback. Register only
	// the player's position-jump handler.
	c.ES = c.CS;
	c.DX = N_sound_driver_callback;
	c.SetAL(0x13);
	c.Int(0x66);
	wb(V::soundDriverActive, 1);
	c.CF = false;
}

void Ball::unloadSound() {
	if (rb(V::soundDriverActive) != 0) {
		wb(V::soundDriverActive, 0);
		ww(V::videoCallback, N_idle_video_callback);
	}
}

// playOrder returns the previous song position.
u16 Ball::playOrder(u16 order) {
	c.BX = order;
	c.SetAL(0x10);
	c.Int(0x66);
	return (u16)(c.AL());
}

void Ball::playModule() {
	u16 old = playOrder(startOrder());
	c.WW(MUSIC, returnOrder, old);
}

// A module jump returns its destination in AL. Two jingles have special
// endings: one starts a new track on the next tick, one restarts the module.
void Ball::musicJump() {
	u16 seg = MUSIC;
	switch (c.RB(seg, currentTrack)) {
	case 5:
	{
		wb(V::musicAll, 0);
	} break;
	case 6:
	{
		playModule();
		c.AX = c.RW(seg, returnOrder);
	} break;
	default:
	{
		if (c.RW(seg, musicStopped) == 0) {
			c.AX = c.RW(seg, returnOrder);
		}
	} break;
	}
}

// The driver clock is also the display clock. Present sprites and the
// palette before servicing sound, then signal the waiter even if muted.
void Ball::soundTimer() {
	if (audio.inTimer) {
		return;
	}
	audio.inTimer = true;
	Regs saved = regs();
	u16 ds = c.DS;
	u16 es = c.ES;
	Later later2([&]() {
		setRegs(saved);
		c.DS = ds;
		c.ES = es;
		audio.inTimer = false;
	});
	c.DS = DATA;
	c.ES = DATA;
	if (rb(V::gameRunning) != 0) {
		wb(V::spriteTickFlag, 0);
		c.Out(seq, 2);
		u8 mask = c.In((u16)(seq + 1));
		c.Out(graphics, 4);
		u8 read = c.In((u16)(graphics + 1));
		call(N_sprite_rects);
		c.ES = DATA;
		planes(mask, read);
	}
	c.DS = DATA;
	callAt(rw(V::videoCallback));
	if (rb(V::soundDriverActive) == 1) {
		serviceSound();
	}
	wb(V::soundTick, 0xff);
}

// One request per tick, in priority order. A fade blocks both music
// queues and sample playback until its final tick.
void Ball::serviceSound() {
	if (rb(V::fadeDirection) != 0) {
		fadeSound();
	} else if (rb(V::musicAll) != noRequest) {
		if (rb(V::musicEnabled) == 1) {
			playTrack();
		} else {
			wb(V::musicAll, noRequest);
			playModule();
		}
	} else if (rb(V::musicRequest) != noRequest) {
		if (rb(V::musicEnabled) == 1) {
			playMusic();
		} else {
			wb(V::musicRequest, noRequest);
			playModule();
		}
	} else if (rb(V::effectRequest) != noRequest) {
		playSample();
	}
}

void Ball::rampSound() {
	u16 ax = c.AX;
	u16 cx = c.CX;
	soundVolume(audio.ramp);
	audio.ramp -= 12;
	if ((s16)(audio.ramp) < 0) {
		audio.ramp = 256;
	}
	c.AX = ax;
	c.CX = cx;
}

void Ball::fadeSound() {
	u8 dir = rb(V::fadeDirection);
	if ((dir != 1) && (dir != 2)) {
		return;
	}
	u8 left = (u8)(rb(V::fadeDelay) - 1);
	wb(V::fadeDelay, left);
	u16 vol = rw(V::soundVolume);
	if (dir == 1) {
		vol += 16;
		if ((left != 0) && ((vol & 256) == 0)) {
			ww(V::soundVolume, vol);
			soundVolume((vol & 511));
			return;
		}
	} else {
		vol -= 16;
		if ((left != 0) && ((s16)(vol) >= 0)) {
			ww(V::soundVolume, (vol & 511));
			soundVolume((vol & 511));
			return;
		}
	}
	// The last tick resets the envelope without sending another volume.
	wb(V::fadeDirection, 0);
	wb(V::fadeDelay, 16);
	if (dir == 1) {
		ww(V::soundVolume, 256);
	} else {
		ww(V::soundVolume, 1);
		playModule();
	}
}

void Ball::playTrack() {
	u8 req = rb(V::musicAll);
	wb(V::musicAll, noRequest);
	if (req == 0x80) {
		wb(V::fadeDirection, 2);
		return;
	}
	u16 seg = MUSIC;
	u8 order = c.RB(seg, (u16)((u16)((u16)(moduleRecords + (u16)(4 * moduleSlot())) + 2) + (u16)(req)));
	playOrder((u16)(order));
	c.WW(seg, returnOrder, 0xffff);
	c.WW(seg, musicStopped, 1);
}

void Ball::playMusic() {
	u16 seg = MUSIC;
	u8 req = rb(V::musicRequest);
	wb(V::musicRequest, noRequest);
	if ((req & 0x80) != 0) {
		playModule();
		audio.inJingle = false;
		c.WW(seg, musicStopped, 1);
		return;
	}
	c.WW(seg, musicStopped, 0);
	u16 list = c.RW(seg, (u16)(trackLists + (u16)(2 * (u16)(rb(V::tableNumber)))));
	u16 order = (u16)(c.RB(seg, (u16)(list + (u16)(req))));
	c.WB(seg, currentTrack, req);
	if (req < 2) {
		soundVolume(255);
		c.WW(seg, returnOrder, order);
		playOrder(order);
		audio.inJingle = false;
		return;
	}
	// A second jingle must not replace the first one's return position.
	u16 old = playOrder(order);
	if (!audio.inJingle) {
		c.WW(seg, returnOrder, old);
		audio.inJingle = true;
	}
}

void Ball::playSample() {
	u8 req = rb(V::effectRequest);
	wb(V::effectRequest, noRequest);
	if ((req & 0x80) != 0) {
		return;
	}
	u16 seg = MUSIC;
	u16 list = c.RW(seg, (u16)(sampleLists + (u16)(2 * (u16)(rb(V::tableNumber)))));
	u16 off = (u16)(list + (u16)(4 * (u16)(req)));
	c.BX = c.RW(seg, off);
	// note and volume
	c.SetCL(c.RB(seg, (u16)(off + 2)));
	// sample
	c.SetDL(c.RB(seg, (u16)(off + 3)));
	// channel
	c.SetAL(0x11);
	c.Int(0x66);
}

