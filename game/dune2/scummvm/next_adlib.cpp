// NEXTDOSVAULT: Dune II's .ADL files on the core's AdLib, through ScummVM's
// driver for them (adlib.cpp): 120 bytes that name the programs, then the driver's data.
// GPL-2.0 or later
#include "pc_base.h"
#include "next_dune.h"

using Kyra::PCSoundDriver;
static PCSoundDriver *driver;
static const uint8 *tracks;

struct Locked { uint32_t s; Locked() : s(irq_off()) { } ~Locked() { irq_back(s); } };

extern "C" void OPL_InitRegisters(int opl3);
void next_adl_init(void)
{
	OPL_InitRegisters(0);
	driver = PCSoundDriver::createAdLib(0, 3);
	driver->initDriver();
	driver->setMusicVolume(255);
	port_irq_start();
	NG_TIMER = 1000000 / 72;
}
void next_adl_irq(void) { if (driver) driver->callback(); }
void next_adl_data(uint8_t *file, uint32_t size)
{
	Locked l;
	driver->stopAllChannels();
	if (size < 1200) file = 0;
	tracks = file;
	driver->setSoundData(file ? file + 120 : 0, file ? size - 120 : 0);
}
void next_adl_play(int sound, int volume)
{
	Locked l;
	if (tracks && sound >= 0 && sound < 120 && tracks[sound] != 0xFF) driver->startSound(tracks[sound], volume);
}
void next_adl_stop_music(void) { Locked l; driver->stopAllChannels(); }
int next_adl_music_plays(void)
{
	Locked l;
	if (driver->isWaiting() || driver->isChannelPlaying(9)) return 1;
	for (int c = 0; c < 6; c++) if (driver->isChannelPlaying(c)) return 1;
	return 0;
}
