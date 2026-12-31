# NEXTDOSVAULT: plan

(Called NEXTDoom up to v0.12. From v0.13 every game's folder is inside \nextdosvault on the SD
card, with the core's settings and log beside them: `VAULT` in fw/games.h.)

Written 12 Dec 2026 before any source; "As built" was added the same day with the
skeleton. Where the two differ, "As built" is right.

## SD card layout (v0.37)

- Tyke: the core's folder holds only the core, and both folders are spelt NEXTDOSVault. machines\NEXTDOSVault:
  core3.bit, core.cfg, core.nxi. NEXTDOSVault (fw/games.h VAULT): programs\*.bin (fw/games.c BIN_DIR; the old
  /machines/nextdosvault/games still read), pilink.bin (fw/pi.c; old place still read), settings, log, SoundFonts
  (still also read beside the core), a folder per game. FAT ignores case, so older paths in the game programs
  (GAME_DIR "/nextdosvault/doom") still work. build_all renames both folders on the card (ren, case only), removes
  the old games folder and pilink.bin beside the core and moves .sf2 files out. sdcard/machines/nextdosvault keeps
  its name in the repo (a case-only rename doesn't travel well to Windows).

## The span engine for the Doom family (v0.36)

- next/span_engine.v: registers 0x20 CMAP (byte address of a 256-byte colour map, 0 none), 0x24 MASK ([15:0] mask
  of S's whole part, [27:16] T's; reset all ones), 0x28 STRIDE (0 along; else bytes per pixel, one byte write each:
  columns). All three queued with the run. Texels then go through CMAP by a second SRAM read each (groups of up to
  4 pixels: 4 texel reads, 4 map reads, then one word write, or 4 byte writes for a column). Status bit 10.
  ra is now 4 bits (game_sys d_adr[3:0]). yosys: ~580 -> ~810 LUTs (+230), +1 DSP (DEST advance COUNT*STRIDE), no BRAM.
- game/port/span_doom.h/.c: sd_column (S = frac, MASK 127, STRIDE 320, CMAP dc_colormap) and sd_span (64x64 flat,
  WIDTH 64, MASK 63|63<<16, full-precision x/y as Doom 1.9 did). R_DrawColumn and R_DrawSpan of doom, heretic,
  hexen, strife queue runs; every other drawer, the end of R_RenderPlayerView (Strife: before R_DoubleView) and
  Z_Free (the engine may still read a purged texture) call sd_sync (wait + flush the data cache). "nospan" turns it off.
- tb_game spantest (RTL): every test 0 bytes differ, pin faults 0; 12800 pixels as columns 1711 us (12.8 clocks
  a pixel), as floors through the map ~1350 us (~10). ngemu calibrated: SP_COLPIX 13, SP_CPIX 10.
- ngemu, calibrated: Doom (Freedoom 2 demo1) 1703 -> 1917 pictures in 60 s (+13%); Heretic demo1 timedemo
  28.1 -> 33.9 fps (+20%); Strife 1820 -> 2002 (+10%). Heretic pictures identical (NG_SHOTEVERY=100 frame
  shots); Strife columns identical, floors differ in 50-600 pixels a picture (full precision vs Chocolate's
  packed 10 bits). Hexen not run: Mike's hexen.wad is 1.0, which the port refuses. The engine is the limit at
  times (CPU waited 2-5 s for queue room in 60 s): a faster column path would give more.
- spantest section 2c: random columns and floors with/without the map vs the CPU.

## Quake: what the Next's profile showed (v0.35)

- v0.34 on the Next (prof 1, timedemo typed in the console): 62.2 s, sim 53.2 s. Extra on the Next: memcpy
  +1.5 s and Draw_Character +1.3 s (the console stayed down over the demo: backdrop + text), ng_read +1.1 s
  (173 demo reads of 1 KB, ~7.6 ms each on the card), R_ClipEdge +0.9 s, the rest +0.2-0.4 s per renderer
  function (~8%: ngemu's memory timing is a little optimistic).
- Fixes: CL_TimeDemo_f puts key_dest to key_game when the console is down; the demo FILE gets a 16 KB
  buffer (next_demobuf, from the surface cache: 408 -> 392 KB): 579 -> 410 reads in the sim run.
  Sim 53.2 -> 53.6 s (in the noise; the sim reads cheaply). Stack low point unchanged (0x1C9040).

## Quake: a profiler on the Next (v0.34)

- Measured v0.33 (Vsync off): timedemo 59.8 s, 16.2 fps; sim 52.0 s. Pi during the demo: 6062 in, 618 out,
  waited 2.1 s (3.5%). So the ~13% gap is not the Pi.
- `prof 1` then a timedemo: the RISC-V timer (NG_TIMER 400 us, mie.MTIE) samples mepc (ngame's ng_irq_pc)
  into 8192 16-bit counts of 64 bytes (BSS, 16 KB: in the hunk the paged writes cost 3% of the demo) from the demo's first counted frame to its end; written to
  <saves>/prof.bin (8-word header: 'NQPF', 2, shift, bins, samples, outside, build hash, us) and the six
  busiest bins shown on the console. sim/hwprof.py quake.elf prof.bin [ngemu prof.txt sim_seconds] maps it to
  functions and lists the Next's extra time per function. Samples can't land in interrupts (sound ~2.5%)
  or while the pager holds the CPU (that counts on the stalled instruction). In ngemu it costs ~1.5% of the
  demo (52.4 -> 53.2 s) and its function shares match ngemu's own -P profile within ~0.4 s.
- Stack overrun found on the way (ngemu tracking the lowest sp): Quake's stack reached 0x1A7D70 in v0.33,
  ~55 KB under __bss_end (over the heap's stdio buffers and the end of BSS); moving BSS by 16 KB made
  demo1 fail ("Illegible server message"). Cause: LTO inlined R_EdgeDrawing (168 KB of edges/surfaces)
  into R_RenderView_ (64 KB warpbuffer), so they stayed live under R_AliasDrawModel (86 KB) and
  D_PolysetDraw (32 KB). Fix: R_EdgeDrawing noinline; warpbuffer static (next_warpbuffer, 64 KB taken from
  the surface cache, 472 -> 408 KB: no speed change measured, 52.4 s). Deepest now R_RenderView_ +
  R_EdgeDrawing + R_ScanEdges: sp 0x1C9040, heap top 0x1BA000: 61 KB spare.

## Quake: link-time optimisation (v0.33)

- game/quake/flags.txt -flto (build.py already passes -flto/-O to the link): full timedemo sim 53.3 -> 52.0 s
  (18.2 -> 18.6 fps). Pictures checked, e3m5 loads. -O3 for the whole game on top crashed at level load
  (misaligned load), not followed up.

## Quake: global reloads in the pixel loops (v0.32)

- Byte and short stores alias every global, so gcc reloaded globals in each pixel or line: vid.colormap in
  R_DrawSurfaceBlock8_mip0-3, seven steps in D_PolysetDrawSpans8, all of D_DrawTurbulent8Span and
  D_PolysetScanLeftEdge. NEXT versions use locals.
- R_DrawSurfaceBlock8: the colormap is copied to a 256-byte boundary (next_quake.c VID_Init) and the light
  rides in a pointer: (lp & ~0xFF) + texel. Steps use signed shifts; Quake's unsigned shift differs only above
  bit 27, which its 0xFF00 mask dropped, so the pixels are the same.
- Tried, no gain: span engine "go on" mode (COUNT bit 17, S/T kept from the last run; exact on ngemu
  spantest) and one divide for both span ends. Neither kept.
- Sim timedemo (12-60 s window): 17.29 -> 18.02 fps; full timedemo 55.8 -> 53.3 s.

## Quake: fewer writes to the Pi's memory (v0.31)

- Measured (v0.30, Vsync off): 14.7-14.8 fps; full-timedemo sim 17.1. Vsync on had held both v0.28 and v0.30 at
  13.1 (frames of 4 or 5 refreshes). `next` over ~9 min of demos: waited ~11% of the time, sim ~4%.
- ngemu: NG_PLRU=1 models pi_pager.v's tree pseudo-LRU (no change in counts); NG_DIRTYLOG=file logs the PC
  that first dirties each page. Dirtying in the timedemo: Cache_Check's LRU relinks 46%, edges'
  cachededgeoffset (R_RenderFace), surfaces' visframe and leaves' key (R_RecursiveWorldNode).
- Fixes: Cache_Check no longer relinks (zone.c); edgecache, surfvis, leafkey side arrays (model.h) in a
  128 KB SRAM arena (next_fast_alloc, reset in Mod_ClearAll; hunk if full) taken from the surface cache
  (600 -> 472 KB). The biggest id1 map, e3m5, needs about 101 KB. A heap array first: the heap is
  shared with the stack (R_EdgeDrawing's locals take ~230 KB), which crashed.
- timedemo prints "Pi: N pages in, M out, waited T s" for the demo (cl_demo.c, next_quake.c).
- Sim timedemo: pages out 1511 -> 435, waited 2.4 -> 1.3 s, 17.0 -> 17.4 fps.

## Quake: status command, rounding, float timers (v0.30)

- Console command `next` (next_quake.c): span engine state, Pi pager on/off, pages in/out, retries, and
  the time the pager held the CPU (its 32-bit clock count wraps at 44 s, so it is added up every picture).
- next_quake.h: floor/ceil as `fcvt.w.s` with rdn/rup (|x| < 2^23), not newlib's ceilf/floorf; fputest checks
  rup/rdn/rtz against the library on tb_game.
- cl_ftime (cl_main.c, client.h CL_FTIME): cl.time as a float for particle and dlight die times, which are
  floats; the comparisons with the double took soft-float calls.
- Simulated timedemo (12-60 s): 16.00 -> 17.02 fps. Not possible: a lit-surface mode in the span engine, as
  the textures and colormap are in the hunk, in the Pi's paged memory, which the engine cannot reach.

## Faster Quake: depth mode, span setup, simulator timing (v0.29)

- Hardware measured on v0.28 (timedemo demo1): 11.8 fps span 0, 13.1 fps span 1 (sim then said 13.8 / 16.2).
- ngemu's timing redone against the RTL CPU (tb_game.v with game/membench and game/fpubench): register
  scoreboards for int and FP, FPU latencies (add 9, mul 10, fma 15, fdiv 21 issuing 16, fsqrt 26), load +3,
  shift +2, mul +3, branch mispredict +3, jalr +3, IO writes in the background, LINE_COST 41. Now within about
  10% on each test; timedemo sim 15.3 / 13.5 against hardware 13.1 / 11.8 (sim still ~15% high, likely pager and
  Linux pauses on the Pi).
- span_engine.v depth mode: COUNT bit 16 writes 16-bit values s>>16 (no texture read), DEST moves 2 bytes a
  pixel, two pixels a word where aligned. Status bit 9 says the engine has it. Quake: D_DrawZSpans queues its
  runs; D_DrawSpansEngine queues the z run of each span with its texture runs (d_edge.c skips D_DrawZSpans then).
- D_DrawSpansEngine reworked: globals into locals, both end divides issued together, the next run's divide
  started before the current run is handed over. FloorDivMod (mathlib.c) in integers instead of doubles.
- tb_game spantest: depth runs give the same bytes as the CPU. Simulated timedemo 15.19 -> 16.44 fps (+8%).

## The span engine (v0.26)

- `next/span_engine.v` at 0xF000_0000 (game_sys), on sram_arb's fourth port (after host, data, code):
  `*dest++ = tex[(s>>16) + (t>>16)*width]; s += sstep; t += tstep` for COUNT pixels. Registers DEST TEX WIDTH
  S T SSTEP TSTEP COUNT; COUNT queues a run (16 deep, LUT RAM; a COUNT write with the queue full waits) and moves
  DEST on. Reads are one halfword (one SRAM access), writes one word with byte enables, posted. Status read:
  "SP", busy, room. Yosys: about 500 LUTs, 1 DSP, no block RAM.
- The CPU's data cache does not see the engine's writes: ngame.h `ng_span_finish()` waits for idle and flushes
  (0x500F). Quake: D_DrawSpansEngine (d_scan.c) gives the engine runs of 32 pixels (the CPU still works out
  the perspective at each end); r_main.c R_EdgeDrawing finishes; d_surf.c waits before a surface cache block
  is taken or redrawn (the engine may still read it). `nospan=1` (arg) draws with the CPU. v0.27: console cvar `span` (0/1, not saved) switches it while playing; simulated
  play at 15.3 fps with it, 13.8 without.
- tb_game.v with game/spantest: random runs, queued runs and a line of following runs give the same bytes as
  the CPU, also where the cache held the old picture; 6400 pixels in 413 us (about 6 clocks a pixel), the CPU
  917 us. ngemu models it (SP_RUN 3 + SP_PIX 6 clocks, SP_SHARE on line fills).
- Simulated (timedemo demo1): v0.25 14.3 fps, engine with 16-pixel runs 15.8, with 32-pixel runs 16.2. The
  engine was busy about 4% of the time and the CPU almost never waited for it: the CPU's own share (perspective
  and the register writes) is now the limit. 32-pixel runs showed no visible warping in the demo's pictures.

## Faster Quake: bigger CPU caches (v0.25)

- The game CPU's caches: 8 KB two-way for code and for data (were 4 KB, one way). `rtl/vexriscv/gen/README.md`
  says how; `pack_rams.py` makes each data cache way one RAMB36 with byte writes (SpinalHDL's four byte
  memories took four half-empty RAMB18) and puts the tags and the register file in LUT RAM, so the CPU takes
  4 block RAM tiles, one fewer than in v0.24. Yosys: about 5,500 LUTs for the CPU (v0.24 about 4,800). Vivado (Mike's build): 15,156 LUTs, 47/50 block RAM, 96 MHz slack +1.285 ns.
- Simulated (ngemu, timedemo demo1, 60 s of play): v0.24 9.7 pictures a second; data cache 8 KB two-way 11.5;
  both caches 8 KB two-way 14.0 (timedemo 14.4). 16 KB data cache: little more. The Next ran v0.24 at about
  12, so about 17 is expected. ngemu models the caches (NG_IC/NG_IW, NG_DC/NG_DW; default now the v0.25 ones).
- Quake's code: D_DrawSpans8 steps the perspective every 16 pixels (was 8) with the pixel loop unrolled;
  -O3 for d_scan.c, r_surf.c, d_polyse.c; Q_memcpy/Q_memset are the C library's; no "PackFile:" log lines.
  About 5%. A hot.txt (code order) gained nothing measurable but is kept.
- Tried and dropped: a 1 MB surface cache, taking the pool down to 64 sets: the pager then held the CPU 4
  times as long and the whole was slower (11.2 against 14.1).
- tb_game.v with the new CPU: fputest gives the same sums as v0.24's CPU, no pin faults.

## Quake, and the game CPU's FPU (v0.24)

- The game CPU is `rtl/vexriscv/VexRiscv_FullFpu.v`: the same LiteX "full" VexRiscv with VexRiscv's
  FpuPlugin, single precision (RV32IMF), its registers in LUT RAM, no block RAM. How it was made:
  `rtl/vexriscv/gen/README.md`. Yosys: the CPU from about 2,300 to 4,800 LUTs, 4 to 9 DSPs (not Vivado's
  figures). Games built for rv32im run as before.
- A game made for the FPU has `arch.txt` in its folder (`-march=rv32imf_zicsr -mabi=ilp32f`); crt0 turns the
  FPU on (mstatus.FS) and ng_main stops with "needs core 0.24" on an older core. Such a game needs a newlib for
  rv32imf/ilp32f: built in the cloud from Ubuntu's newlib-source, given to build.py as NG_NEWLIB. Quake's
  bin is committed. The trap handler saves no float registers: interrupt code must use none.
- `game/winquake/`: id's GPL WinQuake (C only, no x86 assembly), `game/quake/next_quake.c` its system,
  picture, sound and input. Changes in id's files are under `#ifdef NEXT`, and: renderer doubles made floats
  (r_bsp, r_edge, r_main, d_scan, d_polyse, FloorDivMod), as Quake ran its x87 at 24 bits anyway; the maths
  library's double functions become the float ones (next_quake.h); -fsingle-precision-constant, -fcommon.
- Memory (quake/game.ld): program, stack, C heap, surface cache (600 KB), z-buffer and picture in the SRAM's
  first 2 MB; the second 2 MB is the pager's pool (128 sets); the hunk is 32 MB at NG_PAGED. Without the Pi
  the hunk is that 2 MB, too small for most levels ("Quake needs the Pi").
- ngame.c: paths and file buffers outside the SRAM go by a bounce buffer, as the control CPU reaches only
  the SRAM (the Pi's memory is not).
- Files: `/nextdosvault/quake/id1/pak0.pak` (or pak0.pak in `quake`), saves and config.cfg in `saves/pak`.
- sim/ngemu.c builds on Linux too, runs RV32F, and has the pager's window with the measured times (0.2 ms
  a page in, 1 ms more for a dirty one; NG_PI=1, NG_PGHIST=1, NG_PGFROM=ms). game/fputest: the FPU's sums,
  for ngemu and tb_game.v. On tb_game.v with VexRiscv_FullFpu.v: add, sub, mul, div, sqrt, the
  conversions, compares, min/max, sign moves and float loads and stores give the same sums as ngemu, with
  the sample interrupt running and no pin faults. The fused multiply-adds (which gcc makes from a * b + c)
  are fused, but 7 in 300 differ from a true fused result in the last bit.
- Simulated, the full game's pak files: demo1 (E1M3) plays right, about 3 to 4 pictures a second at the
  full view, level loading about 8 s; the pager held the CPU 5% of the time in play. Profile: spans
  (D_DrawSpans8) 18%, surface building 19%, the rest spread. No music (CD audio).

## Rooms (v0.21)

- The server (netserver v0.3) runs a chocolate-server for each of 8 rooms, on UDP 2342, 2344 ...
  2356, behind one relay. VEC STRIKE's gateway on TCP 7777 is not touched.
- `net_esp.c`: `net_ask` opens a link to a room, sends a query packet and waits for the answer.
  `-room n` goes straight in; without it, or with 0, `net_wait.c`'s `net_choose_room` shows the
  list. Two rooms in a row without an answer end the looking. If only the first answers, it is
  a server with no rooms and the game joins it, as before.
- Simulated: Doom in room 1, Heretic in room 2 and Strife in room 3 at the same time, two
  players each, the Strife ones finding each other by the list. Servers: 2.3 MB of memory each
  in the test build.

## Internet play for Heretic, Hexen and Strife (v0.20)

- All four Chocolate games are linked with `game/net/` now (`game/nonet/` is left, unused). The
  server and the packets needed nothing: Chocolate Doom's server takes any of them.
- `-level` in each game's main: Heretic as Doom (E1M1 = 1 ... E5M9 = 45), Hexen as its own -warp, Strife
  the map's number. `-class` is Hexen's own. The menu always sends both.
- Header flags: GH_CLASS (the menu's "Hexen class" counts), GH_DM (Strife: only deathmatch). Deathmatch 2
  sends -deathmatch and -altdeath, as Heretic and Hexen don't know the second.
- `net_wait.c`: STCFN letters, or FONTA ones; room for eight names.
- Simulated through the live server with the real data: two players each in Heretic, Hexen and Strife
  for about 95 seconds, and eight in Strife for a minute, without a desync. Hexen's was with a v1.0 file and
  -v10override (which now means four players: v1.0 has the life gems of four). Not tried: Hexen v1.1
  data online, more than two in Hexen and Heretic, real Nexts.

## The WiFi module held in reset (v0.19)

- `esp_uart.v` holds the module's reset line (U8) low from power-on and whenever no game runs;
  `net_esp.c` lets it go, and waits for its "ready", when a game is joined. Made because v0.18 was
  reported not to come up on the Next after flashing: not confirmed as the cause. The Next's own
  flashing code, run in an emulator, writes v0.18's file without a fault.
- The line is driven low now; before v0.18 the pin was unused, with only the FPGA's pull-down on it.

## Internet play (v0.18)

- `next/esp_uart.v`: the WiFi module's serial line (ESP8266, AT commands, 115200 baud), one register of
  the game CPU at 0xC000003C, 2 KB each way. Reading it takes a byte out, also when only the flags
  are wanted. It also drives the module's reset line, U8, which is the expansion bus's: that pin was
  unused before, so the FPGA's own pull-down was on it. Pins from the official issue 5 core.
- `game/net/`: Chocolate Doom 3.1.1's client (not its server), `net_esp.c` in place of its UDP
  module, `net_wait.c` in place of its text-mode window. Only Doom is linked with it (`NET_PLAY`);
  the other three have `game/nonet/`. GH_NET in the header's flags tells the menu.
- BACKUPTICS must be 128 in a network game: the check value in each command is from that many tics
  ago. The windows are NET_WINDOW, 32.
- A packet to the module goes when the one before is out; what is made meanwhile goes with the next.
- The menu's page passes `player=` and Chocolate Doom's own arguments, and `-level`, 1 to 36.
- The control CPU has 56 KB now, 14 block RAMs.
- `sim/ngemu.c` has an ESP8266 with real UDP behind it. Two of them played through the server for 200
  seconds without a desync, also with 4% of the packets lost. Not tested: a real module, and a game
  with a PC.
- Server: `NEXTDOSVAULT\netserver`, on Fly.io.

## Vsync and brightness (v0.17)

- `ng_show` always waits for the vertical blank when NG_SET_VSYNC is set; without it the games wait
  only while they keep up. Simulated: 0 to 5 pictures a second fewer, in the busiest scenes.
- Brightness -4 .. 4 (NG_SET_BRIGHT): towards the square root or the square of each colour. The
  settings file has it as `light`, 0 .. 8; `brightness` was the old one.

## The sound (v0.16)

- `next/fx.v`: a small microprogrammed DSP, one multiplier; its program is `next/fx.hex`, made by
  `tools/fx_rom.py`. Reverb (8 lines and 4 diffusers at 24 kHz), chorus, bass and treble shelves,
  the menu's low-pass, mono and a limiter. `sim/fxsim.h` is the same in C, bit for bit.
- `jack_dac` (in fx.v) replaces the one-bit converter on the jack: 768,000 centred pulses a second,
  always the same number of edges. Simulated with edges that differ by 0.4 to 1 ns, the old one's
  noise is 46 to 63 dB under full scale, this one's 104 dB. Not measured on the board.
- Two jtopl2, one 0.25% faster; both get the same register writes.
- The synthesiser reads packed recordings (`game/port/pack.h`: 6, 5 or 4 bits a sample in words that
  stand alone), in place of the 8-bit mu-law ones: 9 dB less noise at the same size (median of
  TimGM6mb's samples).
- `game/lib/unhiss.h`: a low-pass that closes as an effect fades, in each game's mixer.
- The whole is 6 dB louder, ahead of the limiter.
- CORE_CFG2 has the new settings (fw/hw.h).
- Synthesis only: 11,814 LUTs (57%), 44 block RAMs, 19 DSPs, 0.39 ns to spare (estimate).

## Theme Park (v0.15)

From OpenTP (GPL 3, commit ae77346), a rewrite of the engine that reads the 1994 game's files.
- `game/opentp/`: its simulation and its original-style screens, with the remake's own interface,
  SDL and the high-resolution layouts taken out. `game.c` and `legacy_fb.inc` are cut down from its
  game.c and legacy files. The layout is still in units of 640 x 400, two to a dot.
  `game/themepark/`: the Next's main loop, input, settings, music and sounds.
- 30 steps a second; a step without a picture (`LF_skip`) when the drawing is late.
- Memory: to 3.8 MB of 4 with General MIDI, 3.5 MB without. One background and one screen's own
  sprites are in memory at a time.
- Music: the HMP songs, played 120 steps a second from the 140 Hz timer. AdLib: MUSIC0-0 with the
  game's INST.BNK and DRUM.BNK; General MIDI: MUSIC0-2 (`gm_wanted`, `gm_event` in
  port/i_gmmusic.c). A ride's song starts 0.4 s late there, as its instruments are read first.
  Sounds: SNDS0-0, 8 bits at 11 kHz.
- The firmware now also sends player 1's pad as it is (event type 3), before its keys; the other
  games ignore it.
- adv_check looked through all objects for each message; it counts them once a step now.
- Simulated with the real files: all the screens, building, lessons, films, saving, a year end, a
  full park for five minutes: 28 to 30 pictures a second at normal speed, 8 to 20 at the fastest.
- `arg=demo` (the simulator) starts in the demonstration park, SAVE/DEMO.GY.

## Each game's own controls and settings (v0.14)

- A game program's header carries its actions (game/lib/service.h, `actions[512]`, taken from `files`,
  which is 512 bytes now): "Jump=354;..." is a label, the key it sends (set 1, bit 7 extended) and its
  first button (0-7, 8-F with Strafe's held, - none). A new game needs no change in the firmware. A
  program without the list gets the eight common ones (fw/games.c, `game_own`).
- The firmware sends each action's own key, so the games no longer turn [ ] and Space into other
  keys while Strafe is held.
- Settings: `\nextdosvault\nextdosvault.cfg` for what is shared, and `<game folder>\<data file>.cfg`
  (doom2.cfg; wl6.cfg) for the first CFG_OWN lines of fw/main.c's table, the add-ons and the buttons
  (by name, "button Jump=X").
- Checked: sim/fwsim.py (mapping, pairs with Strafe, changing game, power off and on); in the games'
  simulation jump, look and weapon keys in Heretic, Hexen, Strife, Wolfenstein, and crouch in Duke, on
  made-up data.

## Duke Nukem 3D (v0.12)

From Chocolate Duke3D (GPL 2 game; Build engine under BUILDLIC, which must go with it, free and
over the internet only).
- `game/duke3d/`: its source, with our changes marked NEXTDOSVAULT; `Engine/src/draw.c` is written
  anew. `game/duke/`: the Next's own picture, input, sound, music and files.
- Memory: the program and its tables take 2.4 MB, about 1.3 MB is left for pictures and
  sounds (1.1 MB with General MIDI). Sounds are read when first heard; cutscenes are read from
  the card 64 KB at a time.
- Music: the songs are MIDI files with EMIDI controllers (`port/midi_stream.c` reads those now).
  The AdLib plays them after the game's own driver, with the instruments in the group file.
- No floats in the game, and no printf for them. 64-bit divisions go through `next_div`.
- CON names are found by a hash: it took 6 s to compile a small script before that.
- Simulated with a made-up group file only (pictures, rooms, scripts, sounds, songs): 24 to 34
  pictures a second in quiet places, 10 to 20 in crowded ones. Save, load, dying, level change,
  menus, cutscene and quitting tried. Not tried: the real file, its demos and its own scripts.

## Wolfenstein 3D and Spear of Destiny (v0.11)

From Intenseflow, the new name of Wolf4SDL, commit 73777a6a70 (GPL 2; `game/intenseflow/license-gpl.txt`).
- `game/intenseflow/`: its source, with our changes marked NEXTDOSVAULT. `game/wolf/`: the Next's
  own picture, input, sound and files, in place of id_vl, id_in, id_sd and datadir.
- One program for both games; the data file's extension chooses. All the art and the sounds
  (VSWAP, about 1.5 MB) are in memory at once.
- C++: `game/build.py` takes .cpp too, with no exceptions, RTTI or static constructors.
- Recorded effects are mixed at their own 7042 Hz; the core brings them to 48 kHz. The music and
  the AdLib effects run from the timer, 700 times a second. The PC speaker is a synth voice.
- The header's flag 2 names the saves' folder after the extension: vswap.wl6 and vswap.sod
  would share one otherwise.
- Simulated with made-up data files only (wl1, wl6, sod, sd2): about 60 pictures a second at
  the largest size; a level's end, an episode's end, game over, high scores, save and load.

## Hiss in silence (v0.10)

Tyke heard a hiss in the silence of v0.9 (by HDMI or the jack: not known yet). Measured:
- jtopl gives exact zeros until its first note, then rests at 0 to -2 after the notes end.
- `sigma_delta2` with an input of exact zero: no noise. With -1 and -2, and edges that differ
  by 1 to 3% of a clock (assumed, not measured): -61 to -52 dB, with a tone at 1.2 kHz.
  So `sound_doom.v` sends zeros after 50 ms within 32 steps of zero.
- Effects above 11 kHz were thinned out with no filter. `i_sfx.c` now filters them once, as
  they are read: in Freedoom's demo half as much above 4 kHz (2.9% to 1.45%). What moves
  by 3 steps of 8 bits or less is faded out: 7% of the effects' time.

## SoundFonts (v0.9)

Tyke asked to do away with gm.dls (13 Dec 2026): SoundFonts only, the DLS reader is gone.
Tyke supplied TimGM6mb.sf2 (Tim Brechbill; Debian lists it as GPL-2, though a KDE bug report
calls that uncertain). It is not in the repository or the zip.
- `next/wavetable.v`: each voice has a low-pass filter, two one-pole steps (register 6). Nearly
  every zone of that file uses one. All 32 voices with it: at most 792 of a sample's 1,000
  clocks in simulation; the same as the Python model to the last bit.
- `i_gmmusic.c`: presets, layers (up to 8 zones a note), velocity ranges, both envelopes with
  their holds, both LFOs, the filter with its envelope. Attenuation counts 0.4, as on the EMU
  chips and in FluidSynth. Not done: resonance, envelope delays, reverb and chorus,
  modulators, 24-bit samples, sample start offsets, fixed keys.
- Its recordings are larger than gm.dls's: Freedoom 2's songs need 136 to 1,080 KB as stored.
  They are made to fit 256 KB: first 8 bits, then 1/2, 1/4 or 1/8 of the rate, the large ones
  of a high rate first, and short loops only as far as they stay in tune.
- Menu: Sound, Instruments goes through the .sf2 files in \machines\nextdosvault (either
  card) and \doom; settings file: instruments=.
- Tested in sim/ngemu: Freedoom 2's 32 levels (MAP12 and MAP28 play the AdLib, as in v0.8).

## General MIDI (v0.8)

- `next/wavetable.v`: 32 voices at 48 kHz, 16-bit or mu-law recordings in the SRAM, a 4-tap
  filter between samples (`next/wavetable.hex`, made by `tools/wavetable_rom.py`), smoothed
  volumes. All 32 voices take at most about 700 of the 1,000 clocks a sample has at the
  steps music uses. Synthesised alone: 1,160 LUTs, half a block RAM, 2 DSPs.
- It reads through the control CPU's port of `sram_arb.v`, shared by `sram_share` on clk_sys,
  so the 96 MHz logic is as it was. Registers at 0xD0000000, what still sounds at 0xC0000038.
- `game/port/i_gmmusic.c`: reads a DLS level 1 file from the card (argument `gm=`), finds the
  notes a song plays, and loads only their recordings into 256 KB at the end of the zone.
  Too much for that: the largest become mu-law, then half rate. Of Freedoom 2's songs the
  heaviest is 452 KB as stored, and fits in 233 KB without halving any.
- A level too large for both (judged by its lumps, `gm_level`; or when Z_Malloc fails) gets
  the memory, and i_sound.c goes over to the AdLib in the middle of the song; the next level
  takes it again. In Freedoom 2: MAP12 and MAP28.
- gm.dls is Microsoft's and Roland's: never in the repository or the zip. The user copies it.
- Tested in sim/ngemu (its gm.raw is the synth's output, 32-bit stereo; NG_WTHEX names the
  filter's file): all 32 levels of Freedoom 2, the four games. The synth against a model of it
  in Python: the same to the last bit; in sim/tb_game.v the real CPU drives it.
- 3 to 5% fewer pictures a second than with the AdLib: less memory for the graphics.
- Not done: reverb, chorus, bank select (GS variations).

Found on the way: in v0.7, Doom ran out of memory when a very large level (Freedoom 2's MAP28)
followed another, as the new song and a border picture lay in the middle of the zone. Now the
old level goes first, then the song comes, and levels load from the bottom of the zone.

## The sound at 48 kHz (v0.7)

Tyke found v0.4's sound scratchy. The music chip runs at 49.7 kHz and the games' samples at
11 kHz; HDMI took whichever sample had arrived last. `next/resample.v` now works each output
sample out with a 16-tap filter (`next/resample.hex`, made by `tools/resample_rom.py`).
Measured on Freedoom's music (simulated chip) and effects, against the exact wave:

| Band | Sound | Added before | Added now |
|---|---|---|---|
| Music, 1 to 3 kHz | 102 dB | 81 dB | 41 dB |
| Music, 3 to 6 kHz | 95 dB | 83 dB | 41 dB |
| Effects, 1 to 4 kHz | 120 dB | 101 dB | 70 dB |
| Effects, 6 to 10 kHz (nothing belongs there) | none | 110 dB | 66 dB |

It takes about 560 LUTs and one DSP block (synthesised alone). No mix clipped in the demo.
`sim/tb_sound.v`: compile with -d SIMULATION, and resample.hex in the folder it runs in.

## Strife as built (v0.6)

Made from Chocolate Doom's src/strife with Doom's drawing changes merged in. Tested only in
sim/ngemu, on a stand-in strife1.wad and voices.wad made from Freedoom: not on Strife's own data.

- Program 618 KB. Free memory after loading a level: 780 to 1,590 KB (nine Freedoom-sized levels).
- Speed in simulation: 14 to 35 pictures a second.
- The screen fade never gave back its three 64 KB pictures (a memory leak in the source): fixed.
- Saved games are flat files, strfsavN.*, in /nextdosvault/strife/saves/strife1; slot 6 is the temporary one.
- Samples over 48 KB (voices) play through a 32 KB ring filled from the card, one at a time (all games).
- The strife0.wad demo is not supported: Chocolate Doom has no support for it.
- Firmware: programs are looked for on both cards; the home card is the one with more games' WADs.

## Hexen as built (v0.5)

- `game/chocolate/hexen`: changed only where marked NEXTDOSVAULT, the same changes as Heretic's
  (drawing loops, low detail, no whole pictures read for their sizes, the line and texture
  name tables). `game/port/hexen_none.c` stands for the 640 x 480 start-up picture and the CD.
- `[` (the pads' "weapon before") jumps, as there are four weapons at most.
- The log says how much memory each level leaves ("map 1: 1647 KB of memory free", the
  graphics it may throw away included). On the nine stand-in levels: 931 to 1763 KB.
- Simulated with made-up data only (Freedoom's levels put into Hexen's format, with small
  scripts), not with Hexen's own: start, three classes, jumping, items, saving and loading,
  going between levels and back, the ending, a Deathkings-shaped add-on, low detail, sizes.
  16 to 35 pictures a second. Not tried: moving walls (polyobjects), real scripts.

## The music chip (v0.4)

Our copy of jtopl was compared with Nuked OPL3 (Chocolate Doom's `opl/opl3.c`), one
feature at a time and with Doom's own music.  Put right, marked NEXTDOSVAULT in
`rtl/jtopl` (the download has these faults too, so a new copy needs them again):
- `jtopl_acc.v`: a test build's volumes for channels 1 to 3 (2 to 3 dB down) taken out.
- `jtopl_op.v`: the modulator's feedback was half of what it should be.
- `jtopl_eg_final.v`: KSL 1 and 2 (3 and 1.5 dB an octave) were the other way round.
- `jtopl_eg_step.v`, `jtopl_eg_pure.v`: attacks ran twice as fast.
- `next/sound_doom.v`: a write to an operator needs up to 88 of the chip's clocks
  before the next write; it had 75, and 125 of 1080 volumes were lost in simulation.
What still differs: the vibrato's phase at the start, and noisy instruments' detail.

## Heretic as built (v0.3)

- `game/chocolate/heretic`: changed only where marked NEXTDOSVAULT. The drawing loops are
  Doom's; the sectors' lines and the texture names are found quicker (a big level loaded
  in 3 s, not 13); the divide of 0 by 0 in R_PointToDist is mended;
  low detail is ours (half the width drawn, then doubled).
- `port_strafe_key`: with Strafe held the pads' weapon and Use buttons are the items'.
- Tested only with a stand-in WAD made from Freedoom (its levels and pictures under
  Heretic's names), not with Heretic's own data.

## Doom as built (v0.2)

- `game/chocolate`: Chocolate Doom, changed only where marked NEXTDOSVAULT (column, span,
  wall and post loops, FixedMul/FixedDiv, texture lists read without the whole patches).
  `game/port`: the Next's side of it. `game/doom`: the header, and what is Doom's own.
- One pool of memory: malloc is Doom's zone, 3.1 MB. Every Freedoom level fits, the
  largest with about 0.5 MB left for graphics.
- Music: MUS and MIDI are read from the lump as they play (`midi_stream.c`), in the 140 Hz
  timer interrupt. Effects: 16 channels at 11 kHz in the sample queue's interrupt.
- The C library with Vivado's GCC reads words at any address; the CPU can't.
  `game/lib/string.c` replaces those functions.
- `sim/ngemu.c` runs a game on the PC with the CPU's time estimated; `game/simtest` on
  `sim/tb_game.v` gave the same sums, and times about 8% longer. Freedoom's demo: 25 fps.
- To go faster: a second-level cache in the free block RAM (a miss costs 38 clocks).

## As built (v0.1 skeleton)

- **Clocks:** control CPU and sound 48 MHz, game CPU and SRAM 96 MHz, in phase.
- **Game CPU:** VexRiscv "Full" (RV32IM, 4 KB + 4 KB caches), ready-made Verilog.
- **SRAM (next/sram_arb.v):** NEXTOric's pin timing, but no fixed slots (agreed with
  Tyke). Whole cache lines; the control CPU goes first, then data, then code.
- **The contract** is next/game_sys.v's header (CONTRACT 1), with its C side in
  game/lib/ngame.h and the file requests in game/lib/service.h.
- **Music is OPL2, not OPL3.** jtopl has no OPL3 in it. Doom's music plays on an OPL2 as
  it did on an AdLib or a Sound Blaster: 9 voices, mono. The interface already
  has the OPL3's second bank, so an OPL3 can go in later without changing the games.
- **The control CPU sees the SRAM** at 0x2000_0000, so FatFs reads files straight into it.
- **Pause:** the menu stops the game's clocks and sound; games need not know.

Simulations (sim/): fwsim.py (the firmware with a card, pads and keys), tb_game.v (the
game CPU and SRAM pins), tb_video.v, tb_sound.v, tb_core.v (from power-on to a
running program).

### Size estimate (20,800 LUTs, 50 block RAMs)

| Part | LUTs | Block RAM | From |
|---|---|---|---|
| Control CPU and SoC | 2,000 | 13 | NEXTOric's, 1,911 measured |
| Video, OSD, HDMI | 2,100 | 18 | NEXTOric's, 2,056 measured |
| VexRiscv | 2,000 to 3,000 | 5 | estimate |
| OPL2 | 1,000 to 1,700 | 1 | estimate; the Mega CD's jt12, a bigger chip, 1,727 measured |
| SRAM arbiter, registers, queues | 700 to 1,000 | 1 | estimate |
| Mixer, filters, DACs, pads, keyboard | 400 | 0 | estimate |
| **Total** | **8,200 to 10,200 (39 to 49%)** | **about 38** | |

The risk is speed rather than size: VexRiscv and the SRAM arbiter at 96 MHz. The first
build's timing report decides it.
## Target for v0.1

Doom (shareware, Doom, Ultimate Doom or Freedoom WAD) playable from the SD card,
with OPL3 music, sound effects, pads and keyboard, and the standard menu.
Doom II, Heretic, Hexen and PWADs come after.

## One core, a firmware per game

From Tyke's notes (pc-games-next-notes.md, 12 Dec 2026): the hardware is a general
"PC game machine". Each game is its own program file on the SD card, and the menu
offers the games whose data files it finds. The bitstream holds nothing about Doom.

- **Game programs** are files on the SD card (proposed: \machines\nextdosvault\games\*.bin).
  The PicoRV32 loads one into the SRAM, then starts the VexRiscv. Adding a
  game, or fixing one, then needs no new Vivado build.
- **Finding games:** the menu checks for each game's known data files (DOOM.WAD,
  HERETIC.WAD, HEXEN.WAD, STRIFE1.WAD, *.WL6, ...) and lists only what is there.
- **The contract between the core and a game** is fixed early and versioned: 320x200x8
  frame and palette, vertical blank, OPL register writes, PCM channels, input
  events, file open/read/write/seek through the mailbox, a millisecond and a
  programmable timer, and the menu's settings. Every game uses the same small library.
- **Timer:** each game has its own tick and music rate, so the rate is set by the game.
- **Settings and saves** are kept per game. The menu shows common pages plus the few
  options the running game says it has.
- **Licences** are per game program, each with its own source and credits.

Order (Tyke's): Doom; then Doom II, Heretic, Hexen, Strife (same source tree); then
Wolfenstein 3D / Spear, Catacomb, Tyrian; then Rise of the Triad, Blake Stone,
Prince of Persia, Abuse. Duke Nukem 3D came first of these (v0.12), as it fits without the
pager. Quake, Hexen II, Shadow Warrior, Descent and System Shock need about 8 MB, so they wait for the Pi memory pager.
Not built now, but not shut out: the game CPU's memory path goes through
one arbiter, where a pager could be added.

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
2. Game CPU running a test program loaded from the SD card, with a memory test and a
   speed figure. This proves the game loader before any game is ported.
3. Frame buffer and palette.
4. File mailbox and the shared game library; Doom's WAD reading over it. Doom on
   screen, no sound.
5. Pads, keyboard, mouse.
6. OPL music, then the sound effect mixer.
7. Save games, menu options, core.nxi, README, build_all_<version>.bat, release zip.

## To check

- jtopl: which of its modules is the full OPL3, its size, and what Doom's GENMIDI needs.
- Which ready-generated VexRiscv (pythondata-cpu-vexriscv) has suitable caches;
  otherwise one has to be generated with SpinalHDL.
- Licences when the sources are imported: Chocolate Doom is GPL-2.0, jtopl GPL-3.0,
  VexRiscv's ready-made package MIT (as GitHub lists them).
- Each later game's licence before porting it (Wolfenstein 3D and Blake Stone especially;
  the notes list Build and Descent as non-commercial).
- Real memory use per game (the notes' figures are not measured), and Doom's zone use
 on a PC build with the zone limited to 3 MB.

## The Pi memory pager (from v0.22)

Mike asked for it on 14 Dec 2026, before Duke 3D netplay: the Next's Pi Zero
(512 MB) as a paged store behind the 4 MB SRAM, generic for every game, so
that Hexen and Duke can keep everything loaded and bigger games (Quake first)
become possible.

**v0.22, the link test.** `next/pi_link.v` (host registers 0x28-0x2F) has the
Pi's serial console (115200, to start the Pi's program as NEXTAmiga does) and
a 16-bit link on the accelerator header with NEXTAmiga's pins: AD on GPIO 0-13
and 26-27, MODE on 16-17, GAP on 18-20, REQ 23, ACK 24, READY 25. Three kinds
of run: the core reads words one handshake at a time, the Pi pushes words
with only a strobe (ACK toggles; the core takes AD as sampled before the
edge), the core writes words one handshake at a time. `pi/pilink.c` is the
Pi's side (Linux, real-time priority, `/dev/gpiomem`), on the card as
`/machines/nextdosvault/pilink.bin`, typed in as base64 by `fw/pi.c` (the
menu's **Pi link test**). Each run reports MB/s, wrong words and the longest
wait for one word (Linux's pauses). `sim/tb_pilink.v` checks the three runs
against a model of the Pi; `sim/fwsim.py` checks the login, the upload and the
page. The firmware needed a 15th block RAM (47/50).

Estimates before measuring: handshake 2-5 MB/s, push 8-15 MB/s.

**Then the pager**, shaped by the figures: 4 KB pages in the SRAM, a page
table in block RAM, LRU, the game CPU held on a miss while the page comes
from the Pi (push) and a changed one goes back (core writes).

**Measured on Mike's Next (v0.22, Linux on the Pi):** core reads 3.89 MB/s,
core writes 4.15, Pi pushes 21.33 (no gap), 8.14, 5.00, 2.86 (gaps 1, 2, 4);
Linux pauses the Pi's program for up to about 56 ms now and then. Mike chose to
keep Linux for now (a bare-metal Pi card later, if the pauses matter).

**v0.23, the pager.** `next/pi_pager.v`, in `game_sys` on clk_mem between the
game CPU's data bus and the SRAM: 64 MB of Pi memory at game address
0x0100_0000 (0x8100_0000 uncached). A pool in the SRAM (sets x 4 ways x 4 KB,
the game picks where and how big), tags in one block RAM, pseudo-LRU, a
one-page TLB so that hits cost nothing. On a miss the CPU is held; a changed
victim goes back to the Pi (core writes, with a checksum the Pi checks), then
the page comes in (Pi pushes, gap 2, checksum, up to 8 tries). Registers at
game 0xE000_0000; `ng_pager_on(pool, sets)` in `game/lib/ngame.h`. A game
whose header has flag 32 (GH_PAGER) has the firmware start the Pi program
first (`pi_up` in fw/pi.c). `game/pitest` is the **Pi memory test**.
`sim/tb_pager.v` checks it against a model of the Pi with a bad word thrown
in; `sim/tb_core.v` (now run with Verilator 5) still passes with the pager in
the path. About 900 LUTs and 1 block RAM (48/50).

## 0.38: test items behind debug=1
- `debug=1` in \NEXTDOSVault\nextdosvault.cfg shows the Pi link test (main page), the *test.bin / *bench.bin programs in the games list, and Show frame rate (Picture). Off by default; show_fps is ignored when off. Firmware only, no RTL change.
- 0.38: hwtest.bin and pitest.bin are no longer put in the release zip (build_all deletes them from the release folder); they still go on a card from the build.

## 0.39: player names in internet games
- `game/net/net_names.c`: the names the server sends in its waiting data (each player's `player=` from the menu's Your name), indexed by player number, used by the four Chocolate games: "Playing: A, B" at the first level (G_DoLoadLevel), kill messages in P_KillMobj ("A killed B", "B killed themself", "B died"; Strife's own frag message gets the names), "A left the game" (PlayerQuitGame; Heretic's was never shown, now through P_SetMessage) and the chat prefix. A name that is empty or "Player" falls back to the colour. Messages only: nothing in the game state or ticcmds changes, so no desync risk.
- Fixed: `port/i_input.c` gave data3 = 0 for Enter/Backspace/Esc, so Doom and Strife chat (which read data3) could never send. Now non-printing keys pass through, as in Chocolate Doom.
- Tested in sim/ngemu with two players through a local chocolate-server 3.1.1 (Freedoom 2): start message on both, "BOB: HI" chat seen by the other, "ALICE LEFT THE GAME" after the other dropped. Kill messages not seen in sim.
- Game programs only; no RTL change. Game bins built in the cloud with Ubuntu riscv64-unknown-elf-gcc 13.2 and newlib 4.4 built for rv32im (about 8 KB larger than the 0.38 bins from the other toolchain).

## 0.40: names over heads
- vissprite_t gets `nameplayer` (another player, 1 up; not MF_SHADOW; only with `names=1`, the menu's Names over heads, cfg `net_names`, default on). R_DrawSprite gives NET_TagSprite the middle column and the sprite's top (centeryfrac - texturemid*scale); it keeps it only if that point is inside the sprite's clip there (so a head behind a wall has no name) and scale >= 1/6. R_DrawMasked clears; HU_Drawer (Doom, Strife: hu_font) and CT_Drawer (Heretic, Hexen: MN_DrTextA) write the names above the heads, kept inside the view, after the view (span engine already synced). Nothing in the game state.
- Tested in sim/ngemu: two Doom players through a local chocolate-server, ALICE shown over her head while Bob turns past her. fwsim updated for the new menu row (ALL GOOD).

## 0.41: Fade to Black
- `game/fadeblack/`: Delphine's Fade to Black on Gregory Montoir's f2bgl 0.3.1 (github.com/cyxx/f2bgl, 0b84f41, used with his permission; his files in `fadeblack/f2bgl/`, changes marked NEXTDOSVAULT). Built for rv32imf (the FPU core, as Quake).
- Replaced: render.cpp by `next_render.cpp` (software, 320x200 8-bit: same GL matrices in floats, near-plane clipping, 16-bit depth buffer from 1/w, perspective-correct textures every 16 px, colour 0 see-through, GL_LIGHT0 Gouraud on flat polygons, linear fog 16-256, translucent flat colours as tint tables; light/fog tables of nearest palette colours, luma-sorted pruned search, made lazily per palette); main.cpp by `next_main.cpp` (20 ticks/s loop, keys, 22050 Hz mixer in the sample-queue interrupt, FP caller-saved registers kept around interrupts); file.cpp by `next_file.cpp` (ngame files, no zlib: saves unpacked); xmiplayer.cpp by `next_xmi.cpp` (XMI from AWE32.SNG to a one-track MIDI file, 60 ticks/beat at 120 bpm) + `next_music.c` (Duke's AdLib driver with Apogee GM timbres, or the GM SoundFont synth).
- f2bgl changes: mixer.cpp frees in mixBuf deferred (Mixer::reap in the main loop); util.cpp error() goes to ng_exit with its text; cutscene.cpp PC films only.
- Card: \NEXTDOSVault\fadeblack\DATA\PLAYER.INI (+ TEXT, VOICE); saves in the menu's saves folder. fw BINS_MAX 12 -> 16 (11 programs now).
- Not yet run with the game's data: the renderer was checked on the PC with a test scene (sim: the program starts and reports missing data).

## 0.98: Descent and Descent II
- `game/descent/` (both games; `game/descent2/` only has the second's lists): Parallax's source as kept by Chocolate Descent (github.com/InsanityBringer/ChocolateDescent, 03cfb6e; `engine/`, changes marked NEXTVAULT or NEXTDOSVAULT). Licence: Parallax's, non-commercial only; D1X's for the film player; MIT for Chocolate Descent's parts (`engine/copying.txt`, shipped as LICENSE.txt). D1X's asks that a modified version's source is public.
- `next_draw.cpp`: walls, flat and scaled pictures on the span engine (light per pixel: COUNT bit 19), pictures in 4 KB SRAM pages filled from the Pi's memory. See-through is 255 in Descent and 0 in the unit, so pictures and tables are kept turned round. `nounit=1` draws with the engine's own.
- `next_models.cpp`: robots' models laid out again with their words aligned. `next_sound.cpp`: 32 voices. `next_music.cpp`: HMP songs from the file. `next_files.cpp`: files.txt in saves lists what the game asks lists of (pilots, demos, missions chosen so far).
- Memory: 24 KB blocks and larger, and `NEXT_IN_PI` tables, are in the Pi's memory (GAME_FLAGS 33); pager pool 512 KB (32 sets).
- Esc in a game opens a menu (back, save, load, options, leave). No multiplayer, no CD music.
- Test args: level= demo= mission= win= god= diff= perf= nounit= (next_test.cpp).

## 0.99: Pinball Dreams
- `game/dreams/`: the first DOS edition's (1993) tables. `engine/` is pinball-dreams-native's Go program (github.com/voobrazimoe/pinball-dreams-native, MIT) turned into C++ by a small translator (files with a "Made from" line), with `machine.*` (registers, planes side by side), `sprites.cpp` and `records.cpp` written by hand. It works on the DOS program's memory; the data comes from the player's PD.EXE.
- `records.cpp`: the 1993 PD.EXE to the layout the engine expects (the 1995 Deluxe edition's). Sites of pointers: `sites.inc`. Deluxe's own PD.EXE is not taken.
- `next_table.cpp`: int 21h (files, memory), int 66h (sound driver, on Fantasies' MusicDriver), keys, 70.086 frames a second. `next_menu.cpp`: slides and menu.
- One change to the rules: booster points go to the score, as in 1993's program (Deluxe's adds them 4 bytes too far).
- Checked against the original PD.EXE in an emulator (Unicorn), same keys frame by frame: state, ball, scroll, score, seeds and sound calls the same in 4 tables, 19 runs, 820,000 frames (with the original's pauses before a ball: `slow=1`; without it a ball is served at once).
- Test args: table= slow=1 noslides=1 perf=1.

## 1.00: Command & Conquer: Red Alert
- `game/redalert/`: Vanilla Conquer 9103a8e's `redalert/` (GPL-3 with EA's additional terms) in `ra/`, changes marked NEXTVAULT; it shares `game/cnc/common/`, `next_main.cpp` and `next_net.cpp` with Command & Conquer, each game with its own `next_game.h`. The DOS picture (320x200, LORES).
- Memory: 700 KB of the SRAM is kept for blocks under 16 KB (KEEP), the others go to the Pi. The map's cells are 64 bytes, laid out 8x8 to a page, or big missions spent their time swapping pages.
- `next_align.c`, `next_trap.S`: misaligned loads and stores (packed classes) are done in the trap, from Magic Carpet's. Saves: a faster LCW_Comp and writes gathered in 4 KB.
- Speed in sim: most missions 17-21 turns a second (21 is full speed), the biggest (Allied 14, Soviet 12 and 14, ants 4) 8-12.
- Online: the lobby relay as game "RA1". Two players, same state in every turn compared.
- Command & Conquer: without SCORES.MIX it no longer stops at the start of a mission.
- Test args: scen= win= lose= seeall= money= nofilms=1 perf= sync= auto= netserver=.
