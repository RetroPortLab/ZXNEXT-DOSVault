# ZXNEXT-DOSVAULT v0.40

A machine for the classic DOS games whose source code has been released, for the ZX Spectrum Next (KS3, board Issue 5). So far: Doom, Heretic, Hexen, Strife, Wolfenstein 3D, Spear of Destiny, Duke Nukem 3D, Theme Park and Quake.

## What's new

**v0.40: names over heads**
- In internet games of Doom, Heretic, Hexen and Strife, each player's name now floats above their head when you can see them. Names aren't shown for players far away, behind a wall, or partly invisible.
- To turn them off (for example in a deathmatch), set **Names over heads** to off in the menu's **Internet game** page.

**v0.39: player names in internet games**
- In internet games of Doom, Heretic, Hexen and Strife, players now appear by the name they gave in **Your name**, instead of by their colour: "Playing: BOB, ALICE" when the game starts, "BOB killed ALICE" (or "ALICE died") when someone dies, "ALICE left the game", and in front of chat messages.
- A player who keeps the name "Player" still appears by their colour, so give yourself a name.
- Fixed: chat messages (T, type, Enter) were never sent, because Enter and Backspace didn't reach the chat line.

**v0.38: test items hidden**
- The test items are now out of the way: the **Pi link test** in the main menu, the **Hardware test** and **Pi memory test** programs in the games list, and **Show frame rate** in the Picture page. The two test programs (`hwtest.bin`, `pitest.bin`) are no longer in this zip. To bring the other items back, add a line `debug=1` to `NEXTDOSVault\nextdosvault.cfg` (change it back to `debug=0`, or delete the line, to hide them again).

**v0.37: a tidier SD card**
- The core's folder, `machines\NEXTDOSVault`, now holds only the core itself. The game programs are in `NEXTDOSVault\programs` and the Pi program is in `NEXTDOSVault`.
- Both folders are now spelt `NEXTDOSVault`.
- Coming from an earlier version: copy both folders from this zip over the old ones, then delete the `games` folder and `pilink.bin` from `machines\NEXTDOSVault`. Move any SoundFont (`.sf2`) from there to `NEXTDOSVault`. The core still finds the old layout.

**v0.36: Doom, Heretic, Hexen and Strife faster**
- The core's drawing helper (added for Quake) now also draws the walls, floors, ceilings and monsters of Doom, Heretic, Hexen and Strife, while the game works on the next part of the picture. About 10 to 20% more pictures a second (simulated).
- Floors and ceilings in Doom and Strife are drawn at full precision, as in the original DOS games, so a few of their pixels differ slightly from before.

**v0.35: Quake timedemo fixes**
- `timedemo` now closes the console while the demo runs, so the result is the game's real speed. Open the console again (EXTEND + C) to read the result.
- Demos read from the SD card in bigger pieces, so Quake waits less for the card.

**v0.34: Quake profiler, and a fix**
- Fixed: Quake could overwrite some of its own memory while drawing a picture. This may have caused rare odd behaviour or crashes.
- In Quake's console (EXTEND + C), type `prof 1` and then `timedemo demo1`. At the end of the demo Quake shows its six busiest places and saves the whole profile as prof.bin in Quake's saves folder, so we can see where the time goes on a real Next.

**v0.33: Quake a little faster**
- Quake is now built with the whole game optimised together. About 2 to 3% more pictures a second (simulated).

**v0.32: Quake faster again**
- Lit walls, monsters and water are drawn with less work. About 4% more pictures a second (simulated).

**v0.31: Quake waits less for the Pi**
- Quake now writes far less to the Pi's memory while you play, so it waits for the Pi much less often. Expect a few percent more pictures a second, most of all in big levels.
- `timedemo` now also shows how many pages went to and from the Pi during the demo, and how long Quake waited for it.

**v0.30: Quake faster, and a status check**
- In Quake's console (EXTEND + C), type `next` to see whether the span engine and the Pi memory are in use, how many pages went to and from the Pi, and how long Quake waited for it.
- Quake runs about 6% faster again (simulated), mostly from quicker rounding and timing maths.

**v0.29: Quake faster again**
- The v0.26 helper now also fills in Quake's depth picture (which tells it what is in front of what), and the game hands it work more quickly. Expect roughly 8% more pictures a second than in v0.28 (about 14 in `timedemo demo1` instead of 13).

**v0.28: Quake's console from the Next's keyboard**
- EXTEND + C on the Next's keyboard is the ` key, which opens and closes Quake's console.

**v0.27: see the Quake helper at work**
- In Quake's console (the ` key, left of 1 on a PC keyboard; EXTEND + C on the Next's from v0.28), type `span 0` to draw without the v0.26 helper and `span 1` to use it again, to compare the speed. `timedemo demo1` in the console plays the first demo as fast as it can and shows the pictures a second at the end.

**v0.26: Quake faster again**
- The core now has a helper that draws Quake's walls and floors while the game processor gets on with the rest of the picture. Expect roughly another 10 to 15% more pictures a second than in v0.25.

**v0.25: Quake faster**
- **Quake runs faster**: the game processor keeps more of the game close at hand, and Quake's drawing has been tuned. Expect roughly 40% more pictures a second than in v0.24. The other games gain a little too.

**v0.24: Quake, first test**
- **Quake runs**, from your own files (the shareware's or the full game's): see "Installing". It keeps its levels in the Pi Zero's memory, so it needs the Pi fitted; without the Pi only the smallest levels fit. This is its first test version: it is slow for now, a few pictures a second, and has no music yet (Quake's music was on its CD).
- The game processor can now do sums with fractions in hardware, which Quake needs. Nothing changes in the other games.

**v0.23: the Pi's memory, first test**
- Games can now use the Pi Zero's memory as extra memory: the core keeps the parts in use in the Next's own memory and fetches the rest from the Pi as needed. No game uses it yet; it is the groundwork for bigger games such as Quake.
- **Pi memory test**, in the games list (it needs the Pi fitted): it fills 16 MB of the Pi's memory, reads it all back and checks it, and shows how fast it went. Please run it once and send a photo of the results. It starts the Pi's program by itself, which takes a few seconds.
- The Pi link test has a small fix: one word in two million could come back wrong.

**v0.22: a test of the link to the Pi**
- **Pi link test**, in the main menu: if your Next has its Raspberry Pi Zero fitted, this measures how fast the core can pass data to and from the Pi. It is the first step towards using the Pi's memory to hold more of a game, which bigger games will need. It changes nothing in the games. Please run it once and send a photo of the results. It starts a small test program on the Pi by itself, which takes a few seconds; Esc stops it.

**v0.21: rooms**
- **Eight rooms for internet games**, so that eight groups can play at the same time. When you join, a list shows each room: empty, who is waiting and for which game, or playing. This is its first test version.

**v0.20: Heretic, Hexen and Strife over the internet**
- **Heretic, Hexen and Strife can be played with others over the internet**, the same way as Doom: up to four players in Heretic, eight in Hexen and Strife. This is its first test version.
- In Hexen, choose to be the fighter, the cleric or the mage in **Internet game**.

**v0.19: the WiFi stays off until you need it**
- The Next's WiFi module is off until you choose **Join the game**. Joining takes a few seconds longer, as the module has to start and find your network.

**v0.18: Doom over the internet**
- **Play Doom and Doom II with others over the internet**, up to four players, through the Next's WiFi: together against the monsters, or against each other. See "Playing over the internet" below. This is its first test version.
- It is made to work with PCs that run Chocolate Doom 3.1, too.

**v0.17: a darker picture, and vsync**
- **Brightness goes both ways:** from -4 (darker) to +4 (brighter), with 0 as the game draws it. If you had changed it before, please set it again.
- **Vsync**, in the Picture menu, for every game: no more tearing when the view moves. It can slow busy scenes a little, so it is off until you turn it on.

**v0.16: a fuller, cleaner sound**
- **AdLib music in stereo:** two AdLib chips play together, very slightly out of tune with each other, for a wide, full sound.
- **Reverb and chorus**, so that music and effects no longer sound flat and dry, and **bass and treble** controls. They work in every game.
- **Less hiss:** a new way of driving the Next's audio out, and sound effects whose hiss is taken away as they fade.
- **Better General MIDI:** the instruments keep more of their quality in memory, and have the reverb and chorus each song asks for.
- Everything is about twice as loud as before: turn your speakers or headphones down the first time.

**v0.15: Theme Park**
- **Theme Park runs**, from your own files of the 1994 DOS version: building and running your park, the lessons, staff, stock, research, the stock market, pay talks, year-end awards, films, saved games, the sound effects and the music (AdLib or General MIDI). This is its first test version.
- Play it with a mouse, or with the pad alone: the directions move the pointer.

**v0.14: each game has its own controls and settings**
- **Every game has its own list of things the pad's buttons can do**, all of them yours to choose: jumping in Hexen, Strife and Duke Nukem 3D, crouching and the jetpack in Duke Nukem 3D, carried items, flying, looking up and down, quick save and more. See "Choosing the pad's buttons" below.
- An action can also be two buttons together: hold Strafe and press another.
- **Each game remembers its own settings:** its buttons, add-ons, always run, screen size, detail, mouse, brightness, volumes and kind of music. They start afresh in this version, so set them again if you had changed them.
- In Duke Nukem 3D, crouching on the pad now lasts as long as you hold the buttons.
- A new picture in the cores menu.

**v0.13: a new name, NEXTDOSVAULT**
- NEXTDoom is now **NEXTDOSVAULT**, as it has grown well past Doom.
- All the games' folders are now together in one folder on the SD card, `nextdosvault`. If you used an earlier version, see "Moving from NEXTDoom" below.

**v0.12: Duke Nukem 3D**
- **Duke Nukem 3D runs**, from your own file, with its music (AdLib or General MIDI), sound effects, cutscenes and saved games. This is its first test version. It is the heaviest game so far and slows down in busy places: a smaller screen size or low detail, in Game options, makes it quicker.

**v0.11: Wolfenstein 3D and Spear of Destiny**
- **Wolfenstein 3D and Spear of Destiny run**, from your own files: the shareware or the full game, and Spear's mission disks, with their AdLib music, sound effects, saved games and high scores. This is their first test version.

**v0.10: quieter silence**
- The core now sends complete silence when nothing is playing, to take away a faint hiss on the audio jack.
- Sound effects are cleaner: less false treble, and less noise as they fade away.

**v0.9: General MIDI music**
- **Choose how the music sounds:** AdLib, as before, or General MIDI, played with recordings of real instruments. It works in Doom, Heretic, Hexen and Strife, and needs a SoundFont on the SD card: see "General MIDI music" below. This is its first test version.
- Doom no longer stops with an "out of memory" message when one very large level follows another.

**v0.7: cleaner sound**
- The scratchy edge on the music and the sound effects is taken out, in every game.

**v0.6: Strife**
- **Strife runs**, from your own WAD files, with its conversations, spoken voices, music, sound effects and saved games. This is its first test version.
- The core and its `games` folder can stay on one SD card while your WAD files are on the other.

**v0.5: Hexen**
- **Hexen runs**, from your own WAD file (version 1.1, or the 4-level demo), with its three classes, music, sound effects, saved games and add-ons. This is its first test version.
- Games with add-ons start several seconds sooner.

**v0.4: the music put right**
- The music now sounds as it does on a real AdLib: instruments have their proper tone, and notes no longer come out too quiet or too loud.

**v0.3: Heretic**
- **Heretic runs**, from your own WAD file: the shareware, the full game or Shadow of the Serpent Riders, with its music, sound effects, saved games and add-ons. This is its first test version.
- Carried items work from the pad: hold Strafe and use the weapon buttons to choose one, and the Use button to use it.

**v0.2: Doom**
- **Doom runs**, from your own WAD files: Doom (shareware or full), The Ultimate Doom, Doom II, Final Doom, Freedoom and others made like them.
- Music on the AdLib-style music chip, and stereo sound effects.
- Pads, keyboard and mouse. Saved games are kept on the SD card.
- Extra levels and mods: up to two add-ons (`.wad` or `.deh`) at a time. Mods made for the original Doom should work; ones that need a newer Doom program won't.

**v0.1: first test version**
- The machine the games run on, with its menu and a hardware test.
- The hardware test tries the memory, the picture, the sound, the SD card, the keyboard, the pads and the mouse, and shows the results on the screen.
- Picture over HDMI (720p or 480p), VGA or 15 kHz RGB, with sound over HDMI and the Next's audio out.
- The Next's keyboard, a PS/2 keyboard, a PS/2 mouse and Mega Drive pads.

## Installing

1. Copy the `machines` and `NEXTDOSVault` folders from this zip to the root of your Next's SD card.
2. Each game has its own folder inside `NEXTDOSVault`. Put your Doom WAD files in the `doom` folder, with their usual names: `doom1.wad` (shareware), `doom.wad`, `doom2.wad`, `tnt.wad`, `plutonia.wad`, `freedoom1.wad`, `freedoom2.wad`. Heretic's (`heretic.wad`, or `heretic1.wad` for the shareware) goes in the `heretic` folder, and Hexen's (`hexen.wad`) in the `hexen` folder. Strife's two files (`strife1.wad`, and `voices.wad` for the speech) go in the `strife` folder. Wolfenstein 3D's files go in the `wolf3d` folder: all the ones ending in `.wl6` (or `.wl1` for the shareware), and Spear of Destiny's ending in `.sod`, `.sd1`, `.sd2` or `.sd3`. Duke Nukem 3D's file, `duke3d.grp`, goes in the `duke3d` folder. Theme Park's files go in the `themepark` folder: copy everything that is inside the game's `GAME` folder, so that `main.exe` and the `DATA` folder are in `themepark`. Quake's files go in the `quake` folder, inside a folder named `id1`: `id1/pak0.pak` (the shareware's or the full game's) and `id1/pak1.pak` (the full game's). Add-ons go with their game, or in folders inside its folder.
3. Choose **NEXTDOSVAULT** from the Next's cores menu.

If you use two SD cards, the `machines` folder goes on the card your Next starts from, and the `NEXTDOSVault` folder can be on either card. Saved games and settings are kept in it.

SD cards can be FAT32 or exFAT. No game files come with this core. Freedoom is a free set of levels from [freedoom.github.io](https://freedoom.github.io).

## Moving from NEXTDoom

1. Copy the new `machines` and `NEXTDOSVault` folders to the SD card.
2. Move the files from your old `doom`, `heretic`, `hexen`, `strife`, `wolf3d` and `duke3d` folders into the folders of the same names inside `NEXTDOSVault`. Take the `saves` folders too, and your saved games come with them.
3. If you use a SoundFont, move it from `machines\nextdoom` to `NEXTDOSVault`.
4. Delete `machines\nextdoom`, or both will be in the cores menu.

The settings in the core's own menu start afresh, so set your pad buttons and music again if you had changed them.

## General MIDI music

The instruments come from a General MIDI SoundFont, a `.sf2` file such as TimGM6mb.

1. Copy the file to the `NEXTDOSVault` folder on your SD card.
2. On the Next, open the menu, then **Sound**, and set **Music** to **General MIDI**.
3. If you have copied more than one SoundFont, choose one at **Instruments**.
4. Start the game again: the choice counts from a game's next start.

If the file isn't there, the menu says so and the music stays AdLib. A few very large levels need all the memory for themselves: the AdLib plays the music in those.

## Playing over the internet

For Doom, Doom II, Final Doom, Freedoom and the others in the `doom` folder, and for Heretic, Hexen and Strife. Doom and Heretic are for up to four players, Hexen and Strife for up to eight.

**Once:** join your WiFi network in NextZXOS, with its WiFi setup. The Next's WiFi module remembers the network, and this core uses it. The core never asks for your WiFi password.

**To play:**
1. Every player needs the same game file, the same version of it, and the same add-ons.
2. Choose the game in **Game**, then open the menu and go to **Internet game**.
3. **Server** is the game server's address, filled in already. To use another one, press Enter on it, type the address, and press Enter. Give **Your name** the same way (up to 12 letters): the others see it in the waiting room, in the game's messages and over your head (**Names over heads** turns that off). With a pad, up and down change the last letter, left takes it out and right adds one.
4. Choose **Join the game**. A list shows the server's rooms: go to one with up and down, and go in with Fire or Enter. Right looks again. It starts you on a room where others wait to play the same game, or else on an empty one. To play with friends, agree on a room's number first.
   If you always use the same room, set **Room** to its number and the list is left out.
   The next screen shows who is there.
5. The first player in a room is player 1, and starts the game with Fire or Enter when everybody is there. Player 1's **Game** (co-operative, deathmatch, or deathmatch 2, where things you take come back), **Skill** and **Level** count for everybody.

**In Hexen,** each player also chooses a **Hexen class**. It needs version 1.1 of `hexen.wad`, as it does for one player.

**Strife** is always a deathmatch with others, as it was on the PC.

**Heretic and Hexen** have one kind of deathmatch, so deathmatch 2 is the same there.

**Chat:** press T, type a message and press Enter: everyone sees it with your name in front.

Esc, or Start on the pad, leaves the waiting screen. The core's menu doesn't pause an internet game, as the others play on.

Each room has one game at a time, and nobody can join once it has started. If you reset the Next or choose another game while playing, the server takes up to half a minute to notice: wait that long before you join again.

**On a PC:** Chocolate Doom 3.1, started with `-connect 149.248.206.177` and the same game file. That is room 1; room 2 is `149.248.206.177:2344`, room 3 is `:2346`, and so on up to room 8 at `:2356`. Heretic, Hexen and Strife have their own programs in it: Chocolate Heretic, Chocolate Hexen and Chocolate Strife.

**If it doesn't work,** the menu's bottom line says why:
- "The WiFi module doesn't answer": switch the Next off and on, and try again.
- "No WiFi: set it up in NextZXOS": the module isn't on a network.
- "Can't find the server" or "No response from server": check the address in **Server**.
- "A game is on there: try later": others are playing, or your own last game hasn't ended there yet.

## The hardware test
(Not in the zip any more: only if you have `hwtest.bin` in `NEXTDOSVault\programs`, and `debug=1` in `nextdosvault.cfg`.)
1. Open **Game** in the menu and choose **Hardware test**.
2. The SRAM and Files lines should be green and say "good".
3. Press Fire on the pad, or any key: you should hear a note, and a falling sound that moves from left to right.
4. Keys, pad buttons and mouse movements show on the screen as you use them.

A photo of the screen is the best way to report what you see.

## Using it

**Open the menu:** F12 on a PS/2 keyboard, EXTEND + ENTER on the Next's keyboard, Start + Z on a Mega Drive pad, or the Drive button. A running game pauses while the menu is open, unless others are playing in it.

**Main menu:**
- **Game:** the games found on your SD card. Enter starts one.
- **Add-on 1, Add-on 2:** extra levels for the game (`.wad` or `.deh` files). Press left to take one out.
- **Start the game**
- **Game options:** always run, screen size and detail.
- **Controls:** Mega Drive pads on or off, which port is player 1, and **Buttons**, the pad's buttons for the chosen game. Mouse on or off, and its speed.
- **Picture:** HDMI at 720p or 480p, 4:3 or square pixels, scanlines, brightness from -4 to +4, vsync (stops the picture tearing, and can slow busy scenes a little), the VGA connector (as the Next is set up, 31 kHz, or 15 kHz RGB), and the frame rate.
- **Sound:** the music as AdLib or General MIDI, and its instruments, music and effects volume, then the sound's colour. **AdLib** is wide stereo, or as it was on one chip. **Reverb** and **Chorus** are off, light, medium or strong: set both to off for the dry sound of the old cards. **Bass** and **Treble** go from -8 to +8 dB. Below them are a low-pass filter for a softer sound, stereo or mono, and HDMI sound on or off.
- **Internet game:** play Doom, Heretic, Hexen or Strife with others: see "Playing over the internet" above.
- **Pi link test:** measures the link to the Next's Raspberry Pi Zero (see "What's new"). Each line is one kind of transfer: its speed in MB a second, how many words came across wrong (this should be 0), and the longest wait for a single word.
- **Pi memory test** (in the games list): stores 16 MB in the Pi's memory and reads it back through the Next's memory. It shows the speed of writing and reading, the pages fetched from and sent to the Pi, and whether every word came back right. Open the menu to leave it.
- **At start:** the last game, or this menu.

Brightness, the volumes, AdLib or General MIDI, add-ons, the mouse and everything in Game options and Buttons are kept separately for each game. The rest is shared by all of them.

**Choosing the pad's buttons:**
1. Choose the game in **Game**, then open the menu again and go to **Controls**, then **Buttons**. It lists everything that game can do.
2. Go to an action, press Enter, then press the pad button you want. If another action had that button, the two change places.
3. For two buttons together, hold the Strafe button and press the other one. The list shows it as, for example, Y+X.
4. Left takes the button off an action. **Default buttons**, at the end of the list, puts them all back for this game.

**The pad, unless you change it:** B fires, C opens doors, A runs, Y strafes, X and Z change weapon, Mode shows the map, Start opens the game's own menu.

**In the games' own menus:** up and down choose, Fire or Enter accepts (and means yes to a question), the Use button goes back (and means no), Start or Esc closes. Saving with the pad names the saved game after its level.

**Keyboard and mouse in Doom:** the cursor keys or W A S D move, Ctrl fires, Space or E opens doors, Shift runs, Alt strafes, 1 to 7 choose a weapon, Tab shows the map. The left mouse button fires.

**Heretic:** the same, and for the things you carry: ; and ' choose one and Enter uses it. On the pad, hold Strafe (Y) and press X or Z to choose, and C to use. Page Up and Insert fly up and down, Page Down and Delete look up and down, and Home and End level out again.

**Hexen:** the same as Heretic, and / jumps. On the pad, X jumps and Z goes to the next weapon. Deathkings of the Dark Citadel (`hexdd.wad`) goes in the `hexen` folder: choose Hexen as the game and `hexdd.wad` as an add-on.

**Strife:** Space or E talks to people, and up, down and Enter choose what to say. / jumps, ; and ' choose a thing you carry, Enter uses it and Backspace drops it. O shows your mission, Z what you carry and K your keys. On the pad, X jumps, Z goes to the next weapon and C talks; hold Strafe (Y) and press X or Z to choose a thing you carry, C to use it, or Mode to see your mission. A new game asks for a name: Fire takes the one offered.

**Wolfenstein 3D and Spear of Destiny:** the cursor keys or W A S D move, Ctrl fires, Space or E opens doors and pushes walls, Shift runs, Alt strafes, 1 to 4 or [ and ] choose a weapon. F2 saves, F3 loads. On the pad the buttons are the same as in Doom; in these games' own menus Fire or the Use button accepts, and Start goes back. Their music is always AdLib. Their own Sound menu can switch the effects to the PC speaker.

**Duke Nukem 3D:** the cursor keys or W A S D move, Ctrl fires, Space or E opens doors and presses switches, Shift runs, Alt strafes, / or Q jumps, Z crouches, 1 to 0 choose a weapon, and P and ] go to the one before and after. ; and ' choose a thing you carry and Enter uses it. Page Up and Page Down look up and down, Tab shows the map, F2 saves and F3 loads. The mouse fires with the left button, jumps with the right one and opens with the middle one. On the pad, X jumps and Z goes to the next weapon; hold Strafe (Y) and press X to crouch for as long as you hold them, Z to choose a thing you carry, or C to use it.

**Theme Park:** a mouse is best, but a pad is enough. On the pad, the directions move the pointer (faster the longer you hold them), B is the left mouse button, C the right one, A cancels, Start is Enter, Z opens and closes the park, and Y and X make time go slower and faster. On the keyboard, the cursor keys move the view, the keypad's 0 and full stop are the mouse's buttons, O opens and closes the park, P pauses, + and - change the speed, and F5, F6 and F7 list the shops, rides and staff. Click at the very top of the screen for the game's own menu, which has ten places for saved games, or use Alt + S to save and Alt + L to load. At the fastest speed a full park is drawn less smoothly.

**Quake:** the cursor keys move, Ctrl fires, Space jumps, Shift runs, Alt strafes, , and . step sideways, A and Z look up and down, D and C swim up and down, 1 to 8 choose a weapon, / and [ go to the next and the one before. The mouse looks around, fires with the left button and walks forward with the right one. - and = make the view smaller and bigger: smaller is quicker. Esc opens the game's own menu; F6 saves and F9 loads quickly; ` (EXTEND + C on the Next's keyboard) opens the console. On the pad, B fires, C jumps, A runs, Y strafes, Z goes to the next weapon and X to the one before.

**The Next's keyboard:** CAPS SHIFT is Shift, SYMBOL SHIFT is Ctrl, GRAPH is Alt, CAPS LOCK is Tab, EDIT and BREAK are Esc. EXTEND with a number is F1 to F10. EXTEND with V, B, N and M gives / \ [ and ], and EXTEND with C gives ` (which opens Quake's console).

**The Next's buttons:** Drive opens the menu, NMI is Esc, Reset starts the game again (hold it for two seconds to go back to the Next).

## Credits

- Made for the ZX Spectrum Next by **Tyke** (Retro Port Lab)
- Doom by id Software, who released its source code
- Heretic and Hexen by Raven Software, who released their source code
- Strife by Rogue Entertainment; its program was rebuilt for Chocolate Doom by James Haley and Samuel Villarreal
- Wolfenstein 3D and Spear of Destiny by id Software, who released their source code
- Wolf4SDL by Moritz "Ripper" Kroll, and its continuation Intenseflow by Fabian Greffrath and others: the version of Wolfenstein 3D and Spear of Destiny this core runs
- Duke Nukem 3D by 3D Realms, who released its source code
- Chocolate Duke3D by Fabien Sanglard, and the people whose work it is built on: the version of Duke Nukem 3D this core runs
- "Build Engine & Tools" Copyright (c) 1993-1997 Ken Silverman. Ken Silverman's official web site: http://www.advsys.net/ken. See the included license file BUILDLIC.TXT for license info. Duke Nukem 3D runs on a modified version of this engine
- Theme Park by Bullfrog Productions
- OpenTP by arthurbleme34: the new program for Theme Park's files that this core runs
- Quake by id Software, who released its source code (WinQuake, GPL v2): the version of Quake this core runs
- Chocolate Doom by Simon Howard and others: the version of Doom, Heretic, Hexen and Strife this core runs
- VexRiscv processor by Charles Papon (SpinalHDL)
- JTOPL music chip by Jose Tejada (jotego)
- PicoRV32 by Claire Xenia Wolf
- FatFs by ChaN
- HDMI transmitter from hdl-util/hdmi by Sameer Puri
- On-screen menu from the MiSTer project
- Pi link: the Pi start-up and pin layout of NEXTAmiga (Retro Port Lab)
- Cores-screen picture: drawn for this core, with the Retro Port Lab logo

Licence: GPL v3. The Doom, Heretic, Hexen, Strife and Wolfenstein 3D programs: GPL v2 or later. The Duke Nukem 3D program: GPL v2 or later for the game, and Ken Silverman's licence (BUILDLIC.TXT) for its engine, which allows it to be given away over the internet only, free of charge. The Theme Park program: GPL v3. The Quake program: GPL v2.
