# ZXNEXT-DOSVAULT v1.02

A machine for the classic DOS games whose source code has been released, for the ZX Spectrum Next (KS3, board Issue 5). So far: Doom, Heretic, Hexen, Strife, Wolfenstein 3D, Spear of Destiny, Duke Nukem 3D, Theme Park, Quake, Fade to Black, Tomb Raider, Magic Carpet, System Shock, Dune II, Command & Conquer, Red Alert, Descent, Descent II, Pinball Dreams, Pinball Fantasies, the LucasArts adventures from Maniac Mansion to The Dig, Rebel Assault 1 and 2, Sierra's adventures from King's Quest to Space Quest 5, Beneath a Steel Sky, Simon the Sorcerer, Lure of the Temptress, DreamWeb and The Legend of Kyrandia.

## Installing

1. Download the zip from the [latest release](https://github.com/RetroPortLab/ZXNEXT-DOSVault/releases/latest), unzip it, and copy its `machines` and `NEXTDOSVault` folders to the root of your Next's SD card.
2. Copy the files of the games you own into their folders inside `NEXTDOSVault`. The lists below say what goes where.
3. Choose **NEXTDOSVAULT** from the Next's cores menu.

No game files come with this core. You need the original PC versions, not the remastered ones. To try it for free, get Freedoom from [freedoom.github.io](https://freedoom.github.io).

- **SD card:** FAT32 or exFAT.
- **Two SD cards:** `machines` goes on the card your Next starts from. `NEXTDOSVault` can be on either one. Your settings and saved games are kept in it.
- **Pi Zero:** the games marked **(Pi)** need the Pi Zero in the Next.
- **Add-ons:** they go in the same folder as their game, or in folders inside it.

### Doom and other shooters

| Game | Folder | Files |
| --- | --- | --- |
| Doom, Doom II, Final Doom, Freedoom | `doom` | `doom1.wad` (shareware), `doom.wad`, `doom2.wad`, `tnt.wad`, `plutonia.wad`, `freedoom1.wad`, `freedoom2.wad`: any you have |
| Heretic | `heretic` | `heretic.wad`, or `heretic1.wad` (shareware) |
| Hexen | `hexen` | `hexen.wad`, and `hexdd.wad` for Deathkings of the Dark Citadel |
| Strife | `strife` | `strife1.wad`, and `voices.wad` for speech |
| Wolfenstein 3D | `wolf3d` | all the `.wl6` files, or `.wl1` (shareware) |
| Spear of Destiny | `wolf3d` | all the `.sod`, `.sd1`, `.sd2` or `.sd3` files |
| Duke Nukem 3D | `duke3d` | `duke3d.grp` |
| Quake | `quake\id1` | `pak0.pak`, and `pak1.pak` for the full game. Make the `id1` folder yourself |
| Descent **(Pi)** | `descent` | `DESCENT.HOG` and `DESCENT.PIG`, from the full version |
| Descent II **(Pi)** | `descent2` | `DESCENT2.HOG`, `DESCENT2.HAM`, `DESCENT2.S11`, `DESCENT2.S22`, the six `.PIG` files, and the `.MVL` files for the films |

An add-on mission for Descent is a `.MSN` and a `.HOG` file, and for Descent II a `.MN2` and a `.HOG` file. Choose it as an add-on in the menu.

### Action, strategy and pinball

| Game | Folder | Files |
| --- | --- | --- |
| Theme Park | `themepark` | everything inside the game's `GAME` folder, so that `themepark\main.exe` is there |
| Fade to Black **(Pi)** | `fadeblack` | the `DATA` folder, `DELPHINE.INI` and `TRIGO.DAT`, and the `TEXT` and `VOICE` folders if you have them. The PC demo works too |
| Tomb Raider **(Pi)** | `tombraider` | the `DATA` folder, from the CD, GOG or Steam version. For the music, put `track_02.ogg` and so on in a folder named `audio` |
| Magic Carpet | `magiccarpet` | the whole game folder, so that `magiccarpet\carpet.exe` is there |
| System Shock | `systemshock` | the `data` folder, and the `sound` folder if there is one, from the CD version, the PC demo, or the `res` folder of the Enhanced Edition's original game. The floppy version doesn't work |
| Dune II | `dune2` | all the `.PAK` files from version 1.07, and `DUNE.CFG` if you have it |
| Pinball Dreams | `pinball\dreams` | the whole game folder of the 1993 PC version. The Deluxe version doesn't work |
| Pinball Fantasies | `pinball\fantasies` | `INTRO.PRG`, `INTRO.MOD`, `MOD2.MOD`, and `TABLE1` to `TABLE4`, both the `.PRG` and the `.MOD` of each |

To keep your old pinball scores, copy `HISCORES.PD1` (Dreams) and `TABLE1.HI` to `TABLE4.HI` (Fantasies) too.

### Command & Conquer (Pi)

From the 1995 PC version, on two CDs. With one CD you can play its side.

| Copy to | Files |
| --- | --- |
| `cnc` | from either CD: `CONQUER.MIX`, `DESERT.MIX`, `TEMPERAT.MIX`, `WINTER.MIX`, `SOUNDS.MIX`, `SCORES.MIX`, then `SPEECH.MIX` from its `AUD1` folder, and `LOCAL.MIX` and `TRANSIT.MIX` from its `INSTALL` folder |
| `cnc\gdi` | from the GDI CD: `GENERAL.MIX` and `MOVIES.MIX` |
| `cnc\nod` | from the Nod CD: `GENERAL.MIX` and `MOVIES.MIX` |

`MOVIES.MIX` is about 420 MB on each CD. You can leave it out, and play without the films.

**The Covert Operations** add-on: copy these from its CD.

| Copy to | Files |
| --- | --- |
| `cnc`, over the ones there | `CONQUER.MIX` and `SCORES.MIX`, then `LOCAL.MIX`, `SC-000.MIX` and `SC-001.MIX` from its `INSTALL` folder |
| `cnc\covertops` | `GENERAL.MIX` and `MOVIES.MIX` |

### Red Alert (Pi)

From the 1996 PC version, on two CDs.

| Copy to | Files |
| --- | --- |
| `redalert` | `REDALERT.MIX`, from either CD's `INSTALL` folder |
| `redalert\allied` | `MAIN.MIX` from the Allied CD (about 450 MB) |
| `redalert\soviet` | `MAIN.MIX` from the Soviet CD (about 500 MB) |

**Counterstrike and The Aftermath** add-ons:

| Copy to | Files |
| --- | --- |
| `redalert` | `EXPAND.MIX`, `EXPAND2.MIX` and `LORES1.MIX`, from a PC where the add-ons are installed |
| `redalert\counterstrike` | `MAIN.MIX` from the Counterstrike CD |
| `redalert\aftermath` | `MAIN.MIX` from The Aftermath CD |

### LucasArts adventures

Each game has its own folder inside `lucasarts`. If a folder isn't there, make it with the name shown.

| Game | Folder | Files |
| --- | --- | --- |
| Maniac Mansion | `maniac` | all the `.LFL` files |
| Zak McKracken | `zak` | all the `.LFL` files |
| Indiana Jones and the Last Crusade | `indy3` | all the `.LFL` files |
| Indiana Jones and the Fate of Atlantis | `atlantis` | `ATLANTIS.000`, `ATLANTIS.001`, and `MONSTER.SOU` for speech. The PC demo works too (`PLAYFATE.000`, `PLAYFATE.001`) |
| Loom | `loom` | all the `.LFL` files; for the CD version the `.LEC` files and `CDDA.SOU` too |
| Monkey Island 1, floppy version | `monkey1` | all the `.LFL` and `.LEC` files |
| Monkey Island 1, CD version | `monkey1` | `MONKEY.000`, `MONKEY.001`, and the CD's music as `track1.wav`, `track2.wav` and so on |
| Monkey Island 2 | `monkey2` | `MONKEY2.000`, `MONKEY2.001` |
| Day of the Tentacle | `tentacle` | `TENTACLE.000`, `TENTACLE.001`, and `MONSTER.SOU` for speech |
| Sam & Max Hit the Road | `samnmax` | `SAMNMAX.000`, `SAMNMAX.001`, and `MONSTER.SOU` for speech |
| Full Throttle | `throttle` | from the CD's `RESOURCE` folder: `FT.LA0`, `FT.LA1`, `MONSTER.SOU`, and the `DATA` and `VIDEO` folders. The PC demo works too (`FT.000`, `FT.001`, `MONSTER.SOU`, `DATA` and `VIDEO`) |
| The Dig | `dig` | from the CD's `DIG` folder: `DIG.LA0`, `DIG.LA1`, `DIGMUSIC.BUN`, `DIGVOICE.BUN`, and the `VIDEO` folder. The PC demo works too (`DIG.LA0`, `DIG.LA1`, `AUDIO` and `VIDEO`) |
| Rebel Assault | `rebel1` | everything on the CD, so that `rebel1\ASSAULT.EXE` is there |
| Rebel Assault II | `rebel2` | everything on both CDs, put together in the one folder, so that `rebel2\REBEL2.EXE` is there |

### Sierra and other adventures

Give each game a folder of its own, with any name you like, and copy every file of the installed game into it: `sierra\Space Quest 3`, for example. The menu lists the games it finds.

| Games | Put their folders in | In the menu |
| --- | --- | --- |
| Early Sierra games, with a `logdir` file: King's Quest 1 to 3, Space Quest 1 and 2, the first Leisure Suit Larry and Police Quest, and others | `sierra` | Sierra early adventures |
| Later Sierra games, with a `resource.map` file: King's Quest 4 to 6, Space Quest 1 VGA and 3 to 5, Leisure Suit Larry 1 VGA and 2 to 5, Police Quest 1 to 3, Quest for Glory 1 to 3, and others | `sierra` | Sierra adventures |
| Beneath a Steel Sky, Simon the Sorcerer 1 and 2, Elvira 1 and 2, Waxworks, Lure of the Temptress, DreamWeb | `adventures` | Adventures |
| The Legend of Kyrandia 1, 2 and 3. For the CD of 2 (The Hand of Fate), copy the files in its `HOF_CD` folder | `adventures` | Legend of Kyrandia |

Sierra's 640x480 games don't run: King's Quest 7, Space Quest 6, and the CD versions of Gabriel Knight and Leisure Suit Larry 6.

Leave the `sky.cpt`, `lure.dat` and `kyra.dat` files in the `adventures` folder where they are.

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

### Command & Conquer and Red Alert over the internet

For two to six players, each with a Next, a Pi Zero and their own game files. The Next's WiFi has to be set up once in NextZXOS, as above. Each of the two games has its own waiting room, so they aren't in the core's **Internet game** menu.

1. Start the game, and choose **Multiplayer game**, then **Internet game**. It looks for the WiFi and calls the server, which takes a few seconds. BREAK goes back.
2. Type your name, and choose your side and colour. If a colour is taken, you are given another.
3. One player chooses **New**, picks the map and the settings, and chooses **OK** when everybody is in the list. The others click that player's game in the list, then **Join**.

You can type messages to each other in the waiting room. In the game, EXTEND+1 to EXTEND+5 write to one player each, and EXTEND+6 to all: type the message and press Enter.

Everybody needs the same version of the game: either all with the add-ons' files copied over, or all without. Most of the maps were made for two to four players: when there are more, the others begin at a place chosen at random. With **AI players on** in Command & Conquer, one computer player joins in, if there is room for it; in Red Alert you choose how many. In Red Alert everybody needs a different name: you are given one like Player123 until you type your own.

The game goes on while you look at the options. To leave, choose **Abort mission** there: the computer takes your army over, and you are back in the waiting room. If someone's Next is switched off, the others wait for it for up to 50 seconds and then play on without it. Don't open the core's own menu (Start + Z) in an internet game: it stops the game for everybody. A game over the internet can't be saved.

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

**Dune II:** the cursor keys move the pointer, faster the longer you hold them; SYMBOL SHIFT is the left button and GRAPH the right one. A mouse works too. Move the pointer to the edge of the screen to scroll the map, or hold CAPS SHIFT and press the cursor keys. Click a unit or building to choose it; CAPS LOCK goes to the next one. A, M, R and G give the orders attack, move, retreat and guard. EXTEND+1 asks the Mentat, EXTEND+2 opens the options, where you save and load, and EXTEND+3 opens the building list. Space skips the films. On the pad, the D-pad moves the pointer, B and C are the left and right buttons, Z attacks, Y moves, X goes to the next unit, holding A scrolls the map with the D-pad, Start opens the options and Mode cancels; the buttons can be changed on the Controls page. The game is in the language chosen in its own setup program (kept in `DUNE.CFG`): English, French or German, and English without that file. The music plays on the AdLib, or on the General MIDI SoundFont if you have chosen one. Saved games are kept in `dune2\saves`.

**Command & Conquer:** the cursor keys move the pointer, faster the longer you hold them; SYMBOL SHIFT is the left button and GRAPH the right one. A mouse works too. Click a unit to choose it, or hold the left button and draw a box around several, then click where they should go or what they should attack; the right button lets them go. Move the pointer to the edge of the screen to scroll the map, or hold CAPS SHIFT and press the cursor keys. Click SIDEBAR at the top right for the building list, and "," and "." move through it. H goes to your base, S stops the chosen units, G guards, X scatters them, N goes to the next unit, E chooses all the units on the screen, and T and Y start repairing and selling. Hold C and press a number to make a team, and the number alone chooses it again. Hold C and click to fire on anything, or hold Z and click to drive over it. BREAK opens the options, where you save and load, and skips a film. On the pad, the D-pad moves the pointer, B and C are the left and right buttons, holding A scrolls the map with the D-pad and Start opens the options; the buttons can be changed on the Controls page. The game takes about 8 seconds to start. Against the computer, there are the two campaigns and the skirmish at Multiplayer game. Two to six Nexts can play each other at Multiplayer game > Internet game: see "Command & Conquer and Red Alert over the internet" above. Saved games are kept in `cnc\saves`; a save without a name is given one. EXTEND+9 with CAPS SHIFT shows the frame rate.

**Red Alert:** everything works as in Command & Conquer above: the pointer, choosing units, scrolling, the keys, the teams, the pad and the options. F also makes the chosen units keep their formation. The game takes about 20 seconds to start; BREAK skips the opening film, and any other. Choose the difficulty and then the side, Allied or Soviet. With the add-ons' files on the card, their missions are at Counterstrike and Aftermath in the menu. Against the computer there is also the skirmish at Multiplayer game, and two or more Nexts can play each other at Multiplayer game > Internet game. The biggest of the late missions run at about half speed. Saved games are kept in `redalert\saves`.

**Pinball Fantasies:** in the menu the cursor keys choose a table, the options or Quit, and Enter accepts; 1 to 4 go straight to a table. At a table, Enter starts a game, and pressed again before the first ball is lost it adds a player; 1 to 8 start a game for that many. CAPS SHIFT is the left flipper and SYMBOL SHIFT the right one, and the left and right cursor keys work them too. Hold cursor down to pull the plunger and let go to shoot. Space nudges the table: too much and it tilts. P pauses, and while paused A changes the table's angle, S how the screen follows the ball and M turns the music off and on; the up and down cursor keys look round the table. M works during play too. BREAK leaves the table: while nobody plays, or while paused, it asks first (Y or Enter for yes); while the ball waits on the plunger it gives the game up. For a best score, type your three initials. On the pad, A or left on the D-pad is the left flipper, C or right the right one, down or Z pulls the plunger, B nudges, Start starts and adds players, Mode pauses, Y is the music and X leaves; for your initials, up and down change the letter and B takes it. The buttons can be changed on the Controls page. Options and best scores are kept in `pinball\saves`.

**Pinball Dreams:** in the menu the cursor keys choose a table, the best scores, the options or Quit, and Enter accepts; 1 to 4 go straight to a table. The options are three or five balls, the table's angle and the music. At a table, Enter starts a game, and 1 to 8 start one for that many players. CAPS SHIFT is the left flipper and SYMBOL SHIFT the right one, and the left and right cursor keys work them too. Hold cursor down to pull the plunger and let go to shoot. Space nudges the table: too much and it tilts. P pauses, and any key goes on. M turns the music off and on. BREAK gives the game up, and while nobody plays it leaves the table: it asks first (Y or Enter for yes). For a best score, type your three initials. On the pad, A or left on the D-pad is the left flipper, C or right the right one, down or Z pulls the plunger, B nudges, Start starts a game, Mode pauses, Y is the music and X leaves; for your initials, left and right change the letter and B takes it. The buttons can be changed on the Controls page. Options and best scores are kept in `pinball\saves`.

**Descent and Descent II:** the cursor keys turn the ship and tip it up and down, A goes forwards and Z backwards, and Q and E bank. Hold GRAPH and press the cursor keys to slide sideways, up and down. SYMBOL SHIFT fires, Space fires a missile, F drops a flare and B a bomb. 1 to 5 choose a gun and 6 to 0 a missile. CAPS LOCK shows the map, R looks behind you, and EXTEND+3 changes the cockpit. In Descent II, S is the afterburner and H the headlight. A mouse works too. BREAK stops the game and opens a menu where you save, load, change the options and leave; a save without a name is given one. In the menus, SYMBOL SHIFT or Enter chooses. BREAK also skips a briefing or a film. On the pad, the D-pad turns, B fires, C fires a missile, Z goes forwards and Y backwards, holding X slides with the D-pad, A drops a flare, Mode shows the map and Start opens the menu; the buttons can be changed on the Controls page. The first time, the game asks for a pilot's name: press Enter to be called PILOT. An add-on mission is offered at New Game once you have chosen it in the core's menu. The games are for one player here: there are no network games. The music plays on the AdLib, or on the General MIDI SoundFont if you have chosen one; the CD's own music is not played. Pilots and saved games are kept in each game's `saves` folder. EXTEND+9 shows the frame rate.

**The LucasArts adventures:** the cursor keys move the pointer, faster the longer you hold them; SYMBOL SHIFT is the left button and GRAPH the right one. A mouse works too. "." skips a line of talk, BREAK skips a scene, Space pauses, and + and - change how fast the text goes. EXTEND+5 opens the game's own menu, where you save, load and leave the game: in most of them, to save, choose Save, click a line, type a name and press Enter. In The Dig, the small button at the bottom left of the screen, or the right button, opens what you carry. Maniac Mansion, Zak McKracken, Loom and Indiana Jones and the Last Crusade have a save screen of their own on the same keys. In Maniac Mansion and Zak McKracken, EXTEND+1, 2 and 3 change who you play. On the pad, the D-pad moves the pointer, and the buttons can be changed on the Controls page. Saved games are kept in `lucasarts\saves`. With General MIDI chosen on the Sound page the music plays on the SoundFont's instruments. In Full Throttle, hold the left button on something to get the skull, fist and boot, move to the one you want and let go; the right button shows what you carry. In the fights on the road the pointer steers, the left button hits and the right one changes weapon; CAPS SHIFT+V wins a fight for you, as in the original. BREAK skips a film.

**Sierra adventures, Beneath a Steel Sky, Simon the Sorcerer, Lure of the Temptress, DreamWeb, Legend of Kyrandia:** each of these menu entries opens a list of the games in its folder: the cursor keys choose, Enter plays and BREAK goes back. In the games the cursor keys move the pointer, SYMBOL SHIFT is the left button and GRAPH the right one, and a mouse works too. BREAK skips a scene. The Sierra games use their own keys: EXTEND+5 saves and EXTEND+7 restores (type a name, press Enter), and the bar at the top of the screen has the rest. The early Sierra games are typed to ("open door", Enter) and the cursor keys walk. In Beneath a Steel Sky EXTEND+5 opens the control panel, where you save and restore, and "." skips a line of talk. In Simon the Sorcerer the postcard in what you carry saves and restores. In Lure of the Temptress EXTEND+5 saves and EXTEND+7 restores: point at a line, click, type a name and press Enter; BREAK asks whether to leave. In the Kyrandia games the Options button at the bottom left has save, load and the settings. DreamWeb saves and loads from its own disk screen. Saved games are kept in a `saves` folder inside each game's own folder.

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
- King's Quest, Space Quest, Leisure Suit Larry, Police Quest, Quest for Glory and the other Sierra adventures by Sierra On-Line
- Beneath a Steel Sky and Lure of the Temptress by Revolution Software; Simon the Sorcerer by Adventure Soft; Elvira and Waxworks by Horror Soft; The Legend of Kyrandia by Westwood Studios; DreamWeb by Creative Reality
- ScummVM by the ScummVM team: its SCUMM engine runs the LucasArts adventures and Rebel Assault, its SCI and AGI engines Sierra's adventures, its Sky engine Beneath a Steel Sky, its AGOS engine Simon the Sorcerer, Elvira and Waxworks, its Lure engine Lure of the Temptress, its Kyra engine The Legend of Kyrandia and its DreamWeb engine DreamWeb
- Magic Carpet by Bullfrog Productions
- Magic-Carpet-port by jessperler88: the new program for Magic Carpet's files that this core runs
- System Shock by Looking Glass Technologies, and Night Dive Studios, who released its source code
- Shockolate by the Interrupt team (github.com/Interrupt/systemshock): the version of System Shock this core runs
- libADLMIDI by Vitaly Novichkov: the AdLib instruments for System Shock's music
- Dune II by Westwood Studios, published by Virgin Games. This is not an official release, and their owners have nothing to do with it
- OpenDUNE by the OpenDUNE team (github.com/OpenDUNE/OpenDUNE): the rebuilt program for Dune II's files that this core runs
- ScummVM's Westwood AdLib driver, by the ScummVM team: plays Dune II's AdLib music and effects
- Command & Conquer and Red Alert by Westwood Studios, whose source code Electronic Arts released in 2020. These are modified versions, not the original programs; they are not an official release, and Electronic Arts has not approved them and has nothing to do with them
- Vanilla Conquer by The Assembly Armada (github.com/TheAssemblyArmada/Vanilla-Conquer): the version of Command & Conquer and Red Alert this core runs
- Pinball Fantasies by Digital Illusions, published by 21st Century Entertainment. This is not an official release, and its owners have nothing to do with it
- Pinball Fantasies Encore by Pedro Catalão (github.com/pedrocatalao/pinball-fantasies-encore): the new program for Pinball Fantasies' files that this core runs
- Pinball Dreams by Digital Illusions, published by 21st Century Entertainment; PC version by Spidersoft. This is not an official release, and its owners have nothing to do with it
- Pinball Dreams Native by voobrazimoe (github.com/voobrazimoe/pinball-dreams-native): the new program for Pinball Dreams' tables that this core's was made from
- Descent and Descent II by Parallax Software, published by Interplay, whose source code Parallax released for non-commercial use. These are modified versions, not the original programs or an official release
- Chocolate Descent by SaladBadger and others (github.com/InsanityBringer/ChocolateDescent): the version of Descent and Descent II this core runs. Its film player comes from the D2X project
- Chocolate Doom by Simon Howard and others: the version of Doom, Heretic, Hexen and Strife this core runs
- VexRiscv processor by Charles Papon (SpinalHDL)
- JTOPL music chip by Jose Tejada (jotego)
- PicoRV32 by Claire Xenia Wolf
- FatFs by ChaN
- HDMI transmitter from hdl-util/hdmi by Sameer Puri
- On-screen menu from the MiSTer project
- Pi link: the Pi start-up and pin layout of NEXTAmiga (Retro Port Lab)
- Cores-screen picture: drawn for this core, with the Retro Port Lab logo

Licence: GPL v3. The Doom, Heretic, Hexen, Strife and Wolfenstein 3D programs: GPL v2 or later. The Duke Nukem 3D program: GPL v2 or later for the game, and Ken Silverman's licence (BUILDLIC.TXT) for its engine, which allows it to be given away over the internet only, free of charge. The Theme Park program: GPL v3. The Quake program: GPL v2. The Fade to Black program: f2bgl, used with the permission of its author, Gregory Montoir; the parts made for the Next, GPL v2 or later. The Tomb Raider program: OpenLara, BSD 2-clause licence (its LICENSE file is in `NEXTDOSVault\tombraider`); the parts made for the Next, GPL v2 or later. The Magic Carpet program: Magic-Carpet-port, GPL v3 or later. The System Shock program: Shockolate, GPL v3. The LucasArts, Sierra and other adventures programs: ScummVM, GPL v3 or later (sky.cpt, lure.dat and kyra.dat are ScummVM's too). The Dune II program: OpenDUNE, GPL v2, with ScummVM's AdLib driver, GPL v2 or later. The Command & Conquer and Red Alert programs: Vanilla Conquer, GPL v3 with Electronic Arts' additional terms (in `NEXTDOSVault\cnc\LICENSE.txt` and `NEXTDOSVault\redalert\LICENSE.txt`). The Pinball Fantasies program: Pinball Fantasies Encore, GPL v3 or later. The Pinball Dreams program: GPL v3 or later, with its tables' program from Pinball Dreams Native, MIT licence (in `NEXTDOSVault\pinball\dreams\LICENSE.txt`). The Descent and Descent II programs: Chocolate Descent, under Parallax Software's licence, which allows non-commercial use only (nobody may charge for them), with parts under the MIT and D1X licences (all in `NEXTDOSVault\descent\LICENSE.txt`).
