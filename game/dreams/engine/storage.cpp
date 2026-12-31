// Made from internal/port/storage.go of pinball-dreams-native (MIT, see LICENSE).
#include "ball.h"

// Keep the machine's file service as the single place for save overrides,
// read hooks and write isolation. A full table picture crosses several
// 64 KiB segments. Advance by 32 KiB in paragraphs after each full read.
bool Ball::readResource(u16 pathSeg, u16 path, u16 seg, u16 off) {
	Regs saved = regs();
	u16 ds = c.DS;
	Later later1([&]() {
		setRegs(saved);
		c.DS = ds;
	});
	c.DS = pathSeg;
	c.DX = path;
	c.AX = 0x3d00;
	c.Int(0x21);
	if (c.CF) {
		return false;
	}
	c.BX = c.AX;
	constexpr int chunk = 0x8000;
	for (; ; ) {
		c.DS = seg;
		c.DX = off;
		c.CX = chunk;
		c.SetAH(0x3f);
		c.Int(0x21);
		if (c.CF || (c.AX != chunk)) {
			break;
		}
		seg += (u16)(chunk / 16);
	}
	bool failed = c.CF;
	c.SetAH(0x3e);
	c.Int(0x21);
	c.CF = (c.CF || failed);
	return !c.CF;
}

void Ball::loadFile() {
	readResource(c.DS, c.DX, c.ES, c.DI);
}

void Ball::saveFile() {
	c.DS = c.AX;
	c.AX = 0x3c00;
	c.CX = 0;
	c.Int(0x21);
	if (c.CF) {
		return;
	}
	c.BX = c.AX;
	if (V::fileHandle != 0) {
		ww(V::fileHandle, c.BX);
	}
	c.CX = rw(V::writeSize);
	c.DX = c.DI;
	c.SetAH(0x40);
	c.Int(0x21);
	bool failed = c.CF;
	c.SetAH(0x3e);
	c.Int(0x21);
	c.CF = (c.CF || failed);
}

// four tables of four entries
void Ball::loadHighScores() {
	if (!readResource(DATA, V::scorePath, DATA, V::hiscoreTable)) {
		for (u16 i = 0; i < 0x90; i++) {
			wb((u16)(V::hiscoreTable + i), rb((u16)(V::scoreDefaults + i)));
		}
	}
}

void Ball::saveHighScores() {
	u16 ax = c.AX;
	u16 ds = c.DS;
	u16 di = c.DI;
	ww(V::writeSize, highScoreSize);
	c.AX = DATA;
	c.DX = V::scorePath;
	c.DI = V::hiscoreTable;
	saveFile();
	c.AX = ax;
	c.DS = ds;
	c.DI = di;
}

void Ball::loadOptions() {
	if (!readResource(DATA, V::optionsPath, DATA, V::options)) {
		{
			for (int i = 0; i < COUNT(options_Defaults); i++) {
				const auto x = options_Defaults[i];
				wb((u16)(V::options + (u16)(i)), x);
			}
		}
		// The original initializes its last option as a word.
		wb((u16)(V::options + (u16)(COUNT(options_Defaults))), 0);
	}
	// The menu stores a selector. Gameplay needs the actual ball count.
	if (rb(V::options) == 1) {
		wb(V::options, 3);
	} else {
		wb(V::options, 5);
	}
}

// Allocation is shared with the remaining table setup and cleanup code.
void Ball::allocMemory() {
	u16 bx = c.BX;
	c.BX = c.AX;
	c.SetAH(0x48);
	c.Int(0x21);
	if (c.CF) {
		c.AX = c.BX;
	}
	// largest available block
	c.BX = bx;
}

void Ball::freeMemory() {
	u16 ax = c.AX;
	u16 es = c.ES;
	c.ES = c.AX;
	c.SetAH(0x49);
	c.Int(0x21);
	c.AX = ax;
	c.ES = es;
}

void Ball::loadTableFiles() {
	u16 table = (u16)(rb(V::tableNumber));
	// The three 13-byte name slots share the selected table extension.
	for (u16 i = 0; i < 0x3; i++) {
		u8 x = rb((u16)((u16)(V::tableExtensions + (u16)(3 * table)) + i));
		for (u16 slot = 0; slot < 0x3; slot++) {
			wb((u16)((u16)((u16)(V::tablePaths + (u16)(13 * slot)) + 9) + i), x);
		}
	}
	// Ignition has only the lower detail layer. All PD2 tables use both.
	if (!readResource(DATA, V::tablePaths, CELLS, 0x960) || ((((table != 0) || dreams2)) && !readResource(DATA, (u16)(V::tablePaths + 13), CELLS, 0x47e0))) {
		call(N_fatal_error_exit);
		return;
	}
	c.AX = 0x2801;
	// 320 x 512 pixels plus one paragraph
	allocMemory();
	if (c.CF) {
		call(N_fatal_error_exit);
		return;
	}
	ww(V::tableBuffer, c.AX);
	// TABLE2M is one character shorter, so its path starts one byte later.
	if (!readResource(DATA, (u16)(V::tablePaths + 27), c.AX, 0)) {
		call(N_fatal_error_exit);
	}
}

