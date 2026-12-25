# ZXNEXT-DOSVAULT v0.84

A machine for the classic DOS games whose source code has been released, for the ZX Spectrum Next (KS3, board Issue 5). So far: Doom, Heretic, Hexen, Strife, Wolfenstein 3D, Spear of Destiny, Duke Nukem 3D, Theme Park, Quake, Fade to Black, Tomb Raider, Magic Carpet, System Shock, the LucasArts adventures from Maniac Mansion to The Dig, and Rebel Assault 1 and 2.

New in 0.84: System Shock's films when you die and when you finish the game play properly (they stopped the game for want of memory). The full CD version has now been tried on all its levels, though not on a Next yet.

New in 0.83: all 15 chapters of Rebel Assault II run now (they stopped for want of memory), at full speed, and so do all 15 missions of the PC version of Rebel Assault. The Mega CD version of Rebel Assault has a folder of its own, `rebelcd`: move it there if you had it in `rebel1`. Tried in a simulator with the full games, not on a Next yet.

New in 0.82: System Shock (Looking Glass, 1994), a first version, with its music, sound effects and saved games. It does not need the Pi Zero.

New in 0.81: the Mega CD version of Star Wars: Rebel Assault (1993) works too. The missions run at full speed (15 pictures a second), long missions no longer run out of memory, the colours are right, and going on from the last chapter works. New in 0.80: Rebel Assault and Rebel Assault II (1995), without the Pi Zero. They have not been played on a Next yet.

New in 0.79: The Dig (LucasArts, 1995), with its films, speech and music. It does not need the Pi Zero.

New in 0.78: Full Throttle (LucasArts, 1995), with its films, speech and fights on the road. It does not need the Pi Zero.

New in 0.76: more LucasArts adventures: Maniac Mansion, Zak McKracken, Indiana Jones and the Last Crusade, Loom, Monkey Island 1 and 2, Day of the Tentacle and Sam & Max Hit the Road.

New in 0.75: Indiana Jones and the Fate of Atlantis (LucasArts, 1992), the first of the LucasArts adventures, with music, sound, speech from the CD version, and saved games. It does not need the Pi Zero.

New in 0.74: Magic Carpet is a little faster again (the land's corner sums and the radar take less time). New in 0.73: a faster drawing unit. Tomb Raider, Fade to Black and Magic Carpet draw their pictures sooner.

New in 0.72: Magic Carpet (Bullfrog, 1994). It is a first version: it plays, with music and sound, at 16 to 20 pictures a second (the core's drawing unit draws the sky and, from 0.72, the land and most objects), and the long films (the introduction and the ones between levels) are left out because they are too big for the Next's memory. It does not need the Pi Zero.

New in 0.67: the core is ready for core updates: it now carries its version number where the Next's firmware can read it. With a future Next firmware update the Next can tell when the core on your SD card is newer than the installed one and offer to update it.

## Installing

1. Copy the `machines` and `NEXTDOSVault` folders from this zip to the root of your Next's SD card.
2. Each game has its own folder inside `NEXTDOSVault`. Put your Doom WAD files in the `doom` folder, with their usual names: `doom1.wad` (shareware), `doom.wad`, `doom2.wad`, `tnt.wad`, `plutonia.wad`, `freedoom1.wad`, `freedoom2.wad`. Heretic's (`heretic.wad`, or `heretic1.wad` for the shareware) goes in the `heretic` folder, and Hexen's (`hexen.wad`) in the `hexen` folder. Strife's two files (`strife1.wad`, and `voices.wad` for the speech) go in the `strife` folder. Wolfenstein 3D's files go in the `wolf3d` folder: all the ones ending in `.wl6` (or `.wl1` for the shareware), and Spear of Destiny's ending in `.sod`, `.sd1`, `.sd2` or `.sd3`. Duke Nukem 3D's file, `duke3d.grp`, goes in the `duke3d` folder. Theme Park's files go in the `themepark` folder: copy everything that is inside the game's `GAME` folder, so that `main.exe` and the `DATA` folder are in `themepark`. Quake's files go in the `quake` folder, inside a folder named `id1`: `id1/pak0.pak` (the shareware's or the full game's) and `id1/pak1.pak` (the full game's). Fade to Black's files go in the `fadeblack` folder: copy the `DATA` folder from the CD (or from the game's folder on a PC where it is installed) with `DELPHINE.INI` and `TRIGO.DAT` from beside it, and the `TEXT` and `VOICE` folders if they are beside it too, so that `fadeblack\DATA\PLAYER.INI` is there. The PC demo's files work too. Fade to Black needs the Pi Zero in the Next (its levels are bigger than the Next's memory): the core starts the Pi's program for it. Tomb Raider's files go in the `tombraider` folder: copy the `DATA` folder from the CD (or from the game's folder: the GOG and Steam versions too), so that `tombraider\DATA\GYM.PHD` is there. The music, if you have it as `track_02.ogg` and so on, goes in a folder named `audio` inside `tombraider`. Tomb Raider also needs the Pi Zero in the Next. Magic Carpet's files go in the `magiccarpet` folder: copy the game's folder from the CD or from a PC where it is installed, so that `magiccarpet\carpet.exe` is there with the `data` and `levels` folders beside it (and `intro` and `movie` if you have them). The core reads what it needs from your own `carpet.exe`, so the game will not start without it. System Shock's files go in the `systemshock` folder: copy the `data` folder, and the `sound` folder if there is one, from the CD version or from the original game's files in the Enhanced Edition (where they are inside its `res` folder), so that `systemshock\data\gamescr.res` is there. The floppy version's files are older and do not work. The PC demo's files work too. The LucasArts adventures go in the `lucasarts` folder, a folder for each game. For Indiana Jones and the Fate of Atlantis (the PC version, in English or another language), copy `ATLANTIS.000` and `ATLANTIS.001`, and `MONSTER.SOU` for the speech if you have the CD, GOG or Steam version, to `lucasarts\atlantis`. The PC demo works too (`PLAYFATE.000` and `PLAYFATE.001`, in the same folder). The others work the same way, each in its own folder inside `lucasarts`:

   | Game | Folder | Files |
   | --- | --- | --- |
   | Maniac Mansion | `maniac` | all the `.LFL` files |
   | Zak McKracken | `zak` | all the `.LFL` files |
   | Indiana Jones and the Last Crusade | `indy3` | all the `.LFL` files |
   | Loom | `loom` | all the `.LFL` files; for the CD version the `.LEC` files and `CDDA.SOU` too |
   | Monkey Island 1, floppy version | `monkey1` | all the `.LFL` and `.LEC` files |
   | Monkey Island 1, CD version | `monkey1` | `MONKEY.000`, `MONKEY.001`, and the CD's music as `track1.wav`, `track2.wav` and so on |
   | Monkey Island 2 | `monkey2` | `MONKEY2.000`, `MONKEY2.001` |
   | Day of the Tentacle | `tentacle` | `TENTACLE.000`, `TENTACLE.001`, and `MONSTER.SOU` for speech |
   | Sam & Max Hit the Road | `samnmax` | `SAMNMAX.000`, `SAMNMAX.001`, and `MONSTER.SOU` for speech |
   | Full Throttle | `throttle` | `FT.LA0`, `FT.LA1`, `MONSTER.SOU`, and the `DATA` and `VIDEO` folders (all in the `RESOURCE` folder of the CD). The PC demo works too (`FT.000`, `FT.001`, `MONSTER.SOU`, `DATA` and `VIDEO`) |
   | The Dig | `dig` | `DIG.LA0`, `DIG.LA1`, `DIGMUSIC.BUN`, `DIGVOICE.BUN`, and the `VIDEO` folder (all in the `DIG` folder of the CD). The PC demo works too (`DIG.LA0`, `DIG.LA1`, `AUDIO` and `VIDEO`) |
   | Rebel Assault | `rebel1` | everything on the CD: `ASSAULT.EXE` with the folders beside it (`OPEN`, `SYS`, `LVL1` to `LVL15`, `CUT1` and so on) |
   | Rebel Assault, Mega CD version | `rebelcd` | everything on the CD: `SUB_AP.BIN` and `MAI_AP.BIN` with the folders beside them (`OPEN`, `SYS`, `LVL1` and so on) |
   | Rebel Assault II | `rebel2` | everything on both CDs, put together in the one folder: `REBEL2.EXE` with the folders beside it (`OPEN`, `SYSTM` and the levels' folders) |

   These are the original PC versions, not the remastered ones. Add-ons go with their game, or in folders inside its folder.
3. Choose **NEXTDOSVAULT** from the Next's cores menu.

If you use two SD cards, the `machines` folder goes on the card your Next starts from, and the `NEXTDOSVault` folder can be on either card. Saved games and settings are kept in it.

SD cards can be FAT32 or exFAT. No game files come with this core. Freedoom is a free set of levels from [freedoom.github.io](https://freedoom.github.io).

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

**Fade to Black:** the cursor keys move Conrad, SYMBOL SHIFT shoots, GRAPH draws and puts away the gun, CAPS SHIFT walks (and steps sideways with the gun out), Space opens doors, presses switches and talks, Enter reloads, J jumps, I shows what you carry, CAPS LOCK changes the group of things and U uses the chosen one; 1 to 5 use the things in the first places. EDIT or BREAK opens the game's own menu, where you save and load. EXTEND + 1 turns the fog off and on, and EXTEND + 2 the shading. On the pad, B shoots, C opens and talks, Z draws the gun, Y jumps, X walks, A reloads, Mode shows what you carry and Start opens the game's menu. The music plays on the AdLib, or on the General MIDI SoundFont if you have chosen one. The core now draws most of the 3D picture itself, whole triangles at a time (walls and floors too), which makes the game faster. The drawing unit itself is quicker too (it keeps the memory busy and doesn't read the same thing twice), which also helps Tomb Raider and the Doom family. The Pi Zero now does Fade to Black's 3D maths too (where every corner of the picture lands on the screen, the light on it, and getting each triangle ready for the drawing unit) while the Next gets on with the game, so busy scenes run about twice as fast. If the Pi can't do it, the Next does it as before. New in 0.54: the drawing unit now also draws the pictures with see-through parts (the panel in the corner, the backdrop, flat objects), and the small, thin or very near triangles the Next used to draw itself, and the game carries on with its work while the unit draws, so Fade to Black runs faster again. The core, the Pi's program (`pilink.bin`) and the game must all be from 0.54 for the whole gain. New in 0.56: a fault that could freeze the machine while the Pi's memory was in use is fixed (when the Pi and the game reached the memory at the same moment, a write could go to the wrong place). New in 0.64: saving a game no longer freezes it (the save is written to the card in large pieces, not thousands of tiny ones). New in 0.66: a save's picture no longer comes out blank late in a game. For more speed still, set Game options > Detail to Low in the menu (the picture is drawn half as wide). EXTEND + 3 shows the speed line (PI is the time spent waiting for the Pi), and EXTEND + 4 starts and stops the profiler (saves\prof.bin). To save time the back of each 3D object is not drawn: if part of something ever goes missing, EXTEND + 5 draws the backs again (and turns it back off).

**Tomb Raider:** the cursor keys move Lara, SYMBOL SHIFT is action (grab, use, shoot), GRAPH or J jumps, CAPS SHIFT walks, Space draws and puts away the guns, A rolls, C looks around, EDIT or BREAK opens the inventory (save and load there) and Enter chooses in it. 5 saves quickly and 9 loads. On the pad, B is action, C jumps, Z rolls, Y looks, X walks, A draws the guns, Start opens the inventory and Mode is Enter. The films between levels are left out for now (too slow). The CD music no longer slows the game down. The core's drawing unit now draws most of Tomb Raider's walls, floors and objects whole triangles at a time, which makes it much faster. New in 0.58: this now works when you start from the title screen too (before, the level's pictures could end up in the Pi's memory, where the drawing unit can't use them, so the game was much slower), and the pink spots on Lara are gone. New in 0.59: the Pi Zero now does Tomb Raider's 3D maths too (where every corner lands on the screen, its light, and getting each triangle ready for the drawing unit) while the Next feeds the drawing unit, so the game runs faster again. It needs the Pi's program from 0.59 (`pilink.bin`, which build_all copies to the card); with an older one the Next does the maths itself as before. New in 0.60: the Pi's answers are shorter and come in fewer, bigger batches, and small, evenly lit triangles are drawn more simply, so Tomb Raider is a little faster again (it needs the Pi's program, `pilink.bin`, from 0.60; with an older one the Next does the maths). EXTEND+3 shows the frame rate and where the time goes along the top of the screen, in Tomb Raider and in Fade to Black.

**Magic Carpet:** in the menus the cursor keys move the pointer, SYMBOL SHIFT (or Enter) clicks and GRAPH is the right button; a mouse works too. The first time, choose your language and press Enter, and Enter again on the sound page. Flying: the cursor keys steer the carpet, W goes faster and S slower, A and D slide left and right, SYMBOL SHIFT or Z casts the left hand's spell and GRAPH or X the right hand's, Enter opens the spell book and map, Space flies you back after you are killed, P pauses and BREAK leaves the level. On the pad, the D-pad steers, B and C cast the left and right spells, A goes faster and X slower, Y opens the spell book and map, Z is Space, Mode pauses and Start leaves; the buttons can be changed on the Controls page. Saved games are kept in `magiccarpet\saves`. EXTEND+9 shows the frame rate along the top of the screen.

**System Shock:** the cursor keys move the pointer, SYMBOL SHIFT is the left button and GRAPH the right one; a mouse works too. Double-click a thing to use it or a door's button to open it, and use the right button to fire. W and S walk forward and back, A and D slide left and right, Z and C turn, Q and E lean left and right, X straightens up, R and V look up and down, T, G and B stand, crouch and lie down, and Space jumps. K makes the cursor keys walk instead, and K again gives you the pointer back. F looks around with the mouse, 2 shows the full-screen view, and BREAK opens the options, where you save and load. On the pad, the D-pad moves the pointer (Mode makes it walk instead), B and C are the left and right buttons, A walks forward and X back, Y and Z turn left and right, and Start opens the options; the buttons can be changed on the Controls page. Saved games are kept in `systemshock\saves`. EXTEND+9 with CAPS SHIFT shows the frame rate.

**The LucasArts adventures:** the cursor keys move the pointer, faster the longer you hold them; SYMBOL SHIFT is the left button and GRAPH the right one. A mouse works too. "." skips a line of talk, BREAK skips a scene, Space pauses, and + and - change how fast the text goes. EXTEND+5 opens the game's own menu, where you save, load and leave the game: in most of them, to save, choose Save, click a line, type a name and press Enter. In The Dig, the small button at the bottom left of the screen, or the right button, opens what you carry. Maniac Mansion, Zak McKracken, Loom and Indiana Jones and the Last Crusade have a save screen of their own on the same keys. In Maniac Mansion and Zak McKracken, EXTEND+1, 2 and 3 change who you play. On the pad, the D-pad moves the pointer, and the buttons can be changed on the Controls page. Saved games are kept in `lucasarts\saves`. With General MIDI chosen on the Sound page the music plays on the SoundFont's instruments. In Full Throttle, hold the left button on something to get the skull, fist and boot, move to the one you want and let go; the right button shows what you carry. In the fights on the road the pointer steers, the left button hits and the right one changes weapon; CAPS SHIFT+V wins a fight for you, as in the original. BREAK skips a film.

**Rebel Assault 1 and 2:** the cursor keys steer the ship or the sight, SYMBOL SHIFT fires, and GRAPH is the second button (in Rebel Assault II, take cover). In the menus the cursor keys choose, Enter or SYMBOL SHIFT accepts and BREAK goes back. BREAK also skips a film. In Rebel Assault II, Space pauses. On the pad, the D-pad steers, B fires and C is the second button; the buttons can be changed on the Controls page. A mouse works too. Rebel Assault keeps the last chapter you reached: EXTEND+5 goes on from it. Rebel Assault II starts with a new pilot: type a name on the keyboard and press Enter. It keeps your pilots' progress by itself. Both are kept in `lucasarts\saves`.

**Pi Zero memory:** 0.61 tried sending the Next's pages to the Pi in one quick stream, but on a real Next the Pi misread too many of them (Tomb Raider's textures came out scrambled), so from 0.63 the pages go a word at a time again, as before. New in 0.65: when Tomb Raider hands the Pi a batch of work, only the part of the last page that holds it is sent, not the whole page, so the Next spends much less time waiting on the link and Tomb Raider runs faster (about 15% in busy views). The core, the Pi's program (`pilink.bin`) and the game must all be from 0.65 for this; with any older one, whole pages go as before.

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
- Fade to Black by Delphine Software
- f2bgl by Gregory Montoir: the new program for Fade to Black's files that this core runs, used with his permission
- Tomb Raider by Core Design
- OpenLara by Timur Gagiev (XProger): the new program for Tomb Raider's files that this core runs
- Indiana Jones and the Fate of Atlantis, Indiana Jones and the Last Crusade, The Secret of Monkey Island, Monkey Island 2, Day of the Tentacle, Sam & Max Hit the Road, Full Throttle, The Dig, Rebel Assault, Rebel Assault II, Loom, Maniac Mansion and Zak McKracken by Lucasfilm Games and LucasArts
- ScummVM by the ScummVM team: its SCUMM engine runs the LucasArts adventures and Rebel Assault
- Magic Carpet by Bullfrog Productions
- Magic-Carpet-port by jessperler88: the new program for Magic Carpet's files that this core runs
- System Shock by Looking Glass Technologies, and Night Dive Studios, who released its source code
- Shockolate by the Interrupt team (github.com/Interrupt/systemshock): the version of System Shock this core runs
- libADLMIDI by Vitaly Novichkov: the AdLib instruments for System Shock's music
- Chocolate Doom by Simon Howard and others: the version of Doom, Heretic, Hexen and Strife this core runs
- VexRiscv processor by Charles Papon (SpinalHDL)
- JTOPL music chip by Jose Tejada (jotego)
- PicoRV32 by Claire Xenia Wolf
- FatFs by ChaN
- HDMI transmitter from hdl-util/hdmi by Sameer Puri
- On-screen menu from the MiSTer project
- Pi link: the Pi start-up and pin layout of NEXTAmiga (Retro Port Lab)
- Cores-screen picture: drawn for this core, with the Retro Port Lab logo

Licence: GPL v3. The Doom, Heretic, Hexen, Strife and Wolfenstein 3D programs: GPL v2 or later. The Duke Nukem 3D program: GPL v2 or later for the game, and Ken Silverman's licence (BUILDLIC.TXT) for its engine, which allows it to be given away over the internet only, free of charge. The Theme Park program: GPL v3. The Quake program: GPL v2. The Fade to Black program: f2bgl, used with the permission of its author, Gregory Montoir; the parts made for the Next, GPL v2 or later. The Tomb Raider program: OpenLara, BSD 2-clause licence (its LICENSE file is in `NEXTDOSVault\tombraider`); the parts made for the Next, GPL v2 or later. The Magic Carpet program: Magic-Carpet-port, GPL v3 or later. The System Shock program: Shockolate, GPL v3. The LucasArts adventures program: ScummVM, GPL v3 or later.
