constexpr int recordSize = 0x98;
// The host supplies the player (dos.Sound). The table owns the request
// queues, fades and return position after a jingle. Only the latter position
// and the track flags are shared with other parts of the game.
struct tableAudio {
	bool inTimer;
	bool inJingle;
	u16 ramp;
};
// Offsets in the music data shared by both table formats. The first two
// module slots are reserved, whereas track and sample lists start at table 0.
constexpr int currentTrack = 0;
constexpr int returnOrder = 1;
constexpr int musicStopped = 3;
constexpr int moduleRecords = 5;
constexpr int trackLists = 0x3a6;
constexpr int startOrders = 0x3ae;
constexpr int sampleLists = 0x3ba;
constexpr int noRequest = 0xff;
// Speeds are 1/1024 pixel per substep. During a bounce they are 24 bits
// wide (a sign byte above the word) so that adding the flipper surface
// speed cannot overflow before the clamp.
constexpr int maxSpeed = 0x0C80;
// fixed is a sine or cosine as the game keeps it: a magnitude (0 to 7FFFh,
// or the special 1 for a whole turn's quarter) and the angle byte, whose
// top bit is the sign.
struct Fixed {
	u16 mag;
	u8 sign;
};
// cell is a collision cell found by lookup.
struct Cell {
	u8 kind;
	u8 angle;
};
// udiv is the game's fixed-point division: |n| shifted left by shift bits,
// divided by |d|. It returns the low 16 bits of the quotient and the
// remainder, and the registers the original leaves behind.
struct divResult {
	u16 q;
	u16 r;
	u16 ax;
	u16 dx;
	bool cf;
};
// Flipper records: speed (word), angle (word, 0 down to 370h up), target
// frame (byte), drawn frame (byte).
constexpr int flipperStep = 0x37;
constexpr int flipperFrames = 16;
constexpr int flipperUp = -9;
constexpr int flipperDown = 6;
constexpr int flipperMaxUp = -0x73;
constexpr int statePlaying = 5;
constexpr int statePaused = 8;
constexpr int scanPause = 3;
constexpr int pauseMask = 2;
constexpr int lostBelow = 0x40;
constexpr int endOfList = 0xFFFF;
constexpr int playfieldBase = 0x780;
constexpr int planeStride = 80;
constexpr int fieldHeight = 512;
constexpr int spriteBase = 0xa820;
constexpr int frameStride = 384;
constexpr int panelRefresh = 0x348;
constexpr int armGate = 1;
constexpr int armEvent = 2;
// The four draw records hold the ball, left and right flippers, and
// plunger. Horizontal coordinates in the compositor count VGA bytes
// (four pixels), vertical coordinates count rows.
constexpr int spriteVisible = 1;
constexpr int spriteMoved = 2;
constexpr int spriteDrawn = 4;
constexpr int spriteDone = 64;
constexpr int spriteClean = 128;
constexpr int workPlane = 0xbb10;
constexpr int highScoreSize = ((4 * 4) * 9);
// regs and setRegs save and restore the general registers (pusha/popa).
struct Regs {
	u16 ax;
	u16 bx;
	u16 cx;
	u16 dx;
	u16 si;
	u16 di;
	u16 bp;
};
// The table displays use four VGA planes. Preserve the selected register
// as well as the value: the remaining callers use the indexed ports.
constexpr int seq = 0x3c4;
constexpr int graphics = 0x3ce;
constexpr int crtc = 0x3d4;
constexpr int videoRAM = 0xa000;
u8 signByte(u16 v);
u16 clamp(u8 hi, u16 lo);
Two<u8, u16> add24(u8 hi, u16 lo, u16 w);
Two<u8, u16> sub24(u8 hi, u16 lo, u16 w);
u16 quarter(u16 v);
u16 mulFixed(u16 d, Fixed f);
bool parity(u8 v);
divResult udiv(u16 n, u16 d, u8 shift);
u16 boolBit(bool v);
Two<u16, u16> pixels(u16 hi, u16 lo);
u8 sideMask(u8 code, u8 dir);
Two<u8, u8> pixelStep(u16 pos, u16 speed);
u16 bit(bool b);
