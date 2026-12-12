# ZXNEXT-Doom v0.1

A machine for the classic DOS games whose source code has been released, for the ZX Spectrum Next (KS3, board Issue 5). Doom comes first.

## What's new

**v0.1: first test version**
- This version has **no games in it yet**. It is the machine the games will run on, with its menu and a hardware test.
- The hardware test tries the memory, the picture, the sound, the SD card, the keyboard, the pads and the mouse, and shows the results on the screen.
- Picture over HDMI (720p or 480p), VGA or 15 kHz RGB, with sound over HDMI and the Next's audio out.
- The Next's keyboard, a PS/2 keyboard, a PS/2 mouse and Mega Drive pads.

## Installing

1. Copy the `machines` and `doom` folders from this zip to the root of your Next's SD card.
2. Put your WAD files in the `doom` folder. They are not needed for this version.
3. Choose **NEXTDoom** from the Next's cores menu.

SD cards can be FAT32 or exFAT.

## The hardware test

1. Open **Game** in the menu and choose **Hardware test**.
2. The SRAM and Files lines should be green and say "good".
3. Press Fire on the pad, or any key: you should hear a note, and a falling sound that moves from left to right.
4. Keys, pad buttons and mouse movements show on the screen as you use them.

A photo of the screen is the best way to report what you see.

## Using it

**Open the menu:** F12 on a PS/2 keyboard, EXTEND + ENTER on the Next's keyboard, Start + Z on a Mega Drive pad, or the Drive button. A running game pauses while the menu is open.

**Main menu:**
- **Game:** the games found on your SD card. Enter starts one.
- **Add-on 1, Add-on 2:** extra levels for the game (`.wad` or `.deh` files). Press left to take one out.
- **Start the game**
- **Game options:** always run, screen size and detail.
- **Controls:** Mega Drive pads on or off, which port is player 1, and the pad button for each action (press Enter, then the button you want; left clears it). Default buttons puts them back. Mouse on or off, and its speed.
- **Picture:** HDMI at 720p or 480p, 4:3 or square pixels, scanlines, brightness, the VGA connector (as the Next is set up, 31 kHz, or 15 kHz RGB), and the frame rate.
- **Sound:** music and effects volume, stereo or mono, a low-pass filter for a softer sound, and HDMI sound on or off.
- **At start:** the last game, or this menu.

**The pad, unless you change it:** B fires, C opens doors, A runs, Y strafes, X and Z change weapon, Mode shows the map, Start opens the game's own menu.

**The Next's keyboard:** CAPS SHIFT is Shift, SYMBOL SHIFT is Ctrl, GRAPH is Alt, CAPS LOCK is Tab, EDIT and BREAK are Esc. EXTEND with a number is F1 to F10.

**The Next's buttons:** Drive opens the menu, NMI is Esc, Reset starts the game again (hold it for two seconds to go back to the Next).

## Credits

- Made for the ZX Spectrum Next by **Tyke** (Retro Port Lab)
- VexRiscv processor by Charles Papon (SpinalHDL)
- JTOPL music chip by Jose Tejada (jotego)
- PicoRV32 by Claire Xenia Wolf
- FatFs by ChaN
- HDMI transmitter from hdl-util/hdmi by Sameer Puri
- On-screen menu from the MiSTer project
- Cores-screen picture from [a photo of a Compaq Portable 486c](https://commons.wikimedia.org/wiki/File:Compaq_Portable_486c.jpg) by Uscleo on Wikimedia Commons, [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/): cut out, made smaller and reduced in colours. The picture is under the same licence.

Licence: GPL v3.
