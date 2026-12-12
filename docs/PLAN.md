# NEXTDoom: skeleton plan

Planning document, 12 Dec 2026. No source yet. Figures marked *measured* come from
an existing core's build reports; everything else is an estimate.

## Target for v0.1

Doom (shareware, Doom, Ultimate Doom or Freedoom WAD) playable from the SD card,
with OPL3 music, sound effects, pads and keyboard, and the standard menu.
Doom II, Heretic, Hexen and PWADs come after.

## Layout: two CPUs

- **PicoRV32** (host_soc.v, as in the other cores): SD card, FatFs, the menu, the pads
  and keyboard, the config file. It also serves files to the game: the game CPU asks
  for "read N bytes at offset X of file F into SRAM address A" through a mailbox.
- **VexRiscv** (RV32IM, I and D caches): the game only, running from the SRAM.

The menu therefore stays the same code as the other cores, and FatFs is not
needed twice. Cost: one more small CPU (PicoRV32 is 1,637 LUTs, *measured* in NEXTOric).

## What is reused

| Part | From | Change |
|---|---|---|
| hdmi/*.sv | NEXTOric (hdmi_tx.sv is identical in SNES, NES, Mac Plus, Mega CD, CDi and Oric) | none |
| host_soc.v, picorv32.v | NEXTOric | disk and tape registers out, game mailbox in |
| osd.v, next_io.v | NEXTOric | none |
| clocks | clocks_oric.v | new clk_sys / clk_mem / game CPU clocks |
| video | video_oric.v (scaler, 480p/720p, VGA) | 8-bit frame buffer with a palette, 320x200 |
| fw/ file list, menu table, sd.c | NEXTSNES 0.37 menu table, retries and CRC16 check | Doom pages |
| PS/2 mouse | NEXTMacPlus fw/input.c | sends game events |
| SRAM pads and timing | NEXTOric sequencer | see below |
| build_all, build.tcl, xdc | NEXTOric | names |

## SRAM

NEXTOric's sequencer does two 16-bit accesses per 24 MHz clock (96 MB/s peak).
Its slots are fixed: one for the cache, one for ROM and host. Doom's load is
different: the game CPU's caches fill whole lines in bursts. Proposal: keep the pad
timing exactly, and let the game CPU take every slot nothing else wants.
(Question for Tyke: this departs from the two-slot rule.)

Map, 4 MB (estimates):

| Use | Size |
|---|---|
| Game code, data, stack | about 0.5 MB |
| Draw buffer and other screens | about 0.25 MB |
| Sound effect cache, file buffers | about 0.25 MB |
| Zone memory | about 3 MB |

## Block RAM (50 tiles)

| Use | Tiles |
|---|---|
| Control firmware | 13 (*measured*, NEXTOric) |
| Shown frame, 320x200x8 | 16 |
| OSD, palette, line buffers | about 3 |
| Game CPU caches | about 6 |
| OPL, mixer, mailbox | about 3 |
| **Total** | **about 41** |

## LUTs (20,800)

| Part | LUTs |
|---|---|
| Control CPU and SoC | 1,911 (*measured*, NEXTOric) |
| Video, OSD, HDMI | 2,056 (*measured*, NEXTOric) |
| VexRiscv with caches | 3,000 to 4,500 |
| OPL3 (jtopl) | 2,000 to 3,500 |
| SRAM arbiter, mixer, mailbox | 1,000 to 1,500 |
| **Total** | **about 10,000 to 13,500** |

For comparison, the real-PC route did not fit: ao486's CPU alone came out at 24,747
LUTs and z386's at 19,303 to 21,964 (*measured*, Ideas folder).

## Order of work

1. Skeleton from NEXTOric: top, clocks, host SoC, OSD, video test pattern, menu.
2. Game CPU running a test program from SRAM, with a memory test and a speed figure.
3. Frame buffer and palette.
4. File mailbox; Doom's WAD reading over it. Doom on screen, no sound.
5. Pads, keyboard, mouse.
6. OPL music, then the sound effect mixer.
7. Save games, menu options, core.nxi, README, build_all_0.1.bat, release zip.

## To check

- jtopl: which of its modules is the full OPL3, its size, and what Doom's GENMIDI needs.
- Which ready-generated VexRiscv (pythondata-cpu-vexriscv) has suitable caches;
  otherwise one has to be generated with SpinalHDL.
- Licences when the sources are imported: Chocolate Doom is GPL-2.0, jtopl GPL-3.0,
  VexRiscv's ready-made package MIT (as GitHub lists them).
- Real zone use per game, on a PC build with the zone limited to 3 MB.
