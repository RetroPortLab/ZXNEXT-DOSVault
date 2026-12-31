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

**Open the menu:** EXTEND + ENTER on the Next's keyboard, F12 on a PS/2 keyboard, Start + Z on a Mega Drive pad, or the Next's Drive button. Go to **Game** and press Enter on the one you want to play. A running game pauses while the menu is open, unless others are playing in it.

Click a heading below to open it.

### The core

<details>
<summary><b>The menu</b></summary>

| Menu | What is in it |
| --- | --- |
| **Game** | The games found on your SD card. Enter starts one |
| **Add-on 1, Add-on 2** | Extra levels for the game. Press left to take one out |
| **Start the game** | Starts the chosen game, or starts it again |
| **Game options** | Always run, screen size and detail. Low detail is faster |
| **Controls** | Mega Drive pads on or off, which port is player 1, the pad's buttons, mouse on or off, and its speed |
| **Picture** | HDMI at 720p or 480p, 4:3 or square pixels, scanlines (at 720p), brightness, vsync, and the VGA connector: as the Next is set up, 31 kHz, or 15 kHz RGB. The VGA connector is off while HDMI is at 720p |
| **Sound** | AdLib or General MIDI music, its instruments, music and effects volume, wide or original AdLib, reverb, chorus, bass, treble, low-pass filter, stereo or mono, and HDMI sound on or off |
| **Internet game** | Play with others: see [Playing over the internet](#playing-over-the-internet) |
| **At start** | Start with the last game, or with this menu |

- **Vsync** stops the picture tearing, and can slow busy scenes a little.
- For the dry sound of the old cards, set **Reverb** and **Chorus** to off.
- Brightness, the volumes, AdLib or General MIDI, add-ons, the mouse, the game options and the pad's buttons are kept separately for each game. The rest is shared by all of them.

</details>

<details>
<summary><b>The keyboard and the Next's buttons</b></summary>

The game lists below use the names of the Next's keys. On a PS/2 keyboard:

| Next | PS/2 keyboard |
| --- | --- |
| CAPS SHIFT | Shift |
| SYMBOL SHIFT | Ctrl |
| GRAPH | Alt |
| CAPS LOCK | Tab |
| BREAK or EDIT | Esc |
| DELETE | Backspace |
| EXTEND + 1 to 0 | F1 to F10 |
| EXTEND + V, B, N, M | / \ [ ] |
| EXTEND + C | `` ` `` |

| The Next's buttons | |
| --- | --- |
| Drive | opens the menu |
| NMI | Esc |
| Reset | starts the game again. Hold it for two seconds to go back to the Next |

</details>

<details>
<summary><b>Changing the pad's buttons</b></summary>

1. Choose the game in **Game**, then open the menu again and go to **Controls**, then **Buttons**. It lists everything that game can do.
2. Go to an action, press Enter, then press the pad button you want. If another action had that button, the two change places.
3. In games with a Strafe button, you can use two buttons together: hold Strafe and press the other one. The list shows it as, for example, Y+X.
4. Left takes the button off an action. **Default buttons**, at the end of the list, puts them all back for this game.

The game lists below show the buttons as they are before you change them. The D-pad does the same as the cursor keys.

</details>

### Doom and other shooters

In the menus of Doom, Heretic, Hexen and Strife, up and down choose, Fire or Enter accepts (and means yes to a question), Use goes back (and means no), and Start or BREAK closes. Saving with the pad names the saved game after its level.

<details>
<summary><b>Doom, Doom II, Final Doom, Freedoom</b></summary>

| | Keyboard | Pad |
| --- | --- | --- |
| Move | cursor keys, or W A S D | D-pad |
| Fire | SYMBOL SHIFT, or left mouse button | B |
| Open doors, use | Space or E | C |
| Run | CAPS SHIFT | A |
| Strafe (hold) | GRAPH | Y |
| Weapons | 1 to 7 | X and Z |
| Map | CAPS LOCK | Mode |
| Game's menu | BREAK | Start |

</details>

<details>
<summary><b>Heretic</b></summary>

As in Doom, and:

| | Keyboard | Pad |
| --- | --- | --- |
| Choose a thing you carry | ; and ' | Y + X, Y + Z |
| Use it | Enter | Y + C |
| Fly up, down | Page Up, Insert | |
| Look up, down | Page Down, Delete | |
| Level out again | Home, End | |

The keys for flying and looking are on a PS/2 keyboard. You can give them pad buttons in **Buttons**.

</details>

<details>
<summary><b>Hexen</b></summary>

As in Heretic, but on the pad X jumps and Z goes to the next weapon. On the keyboard, / jumps.

For Deathkings of the Dark Citadel, choose Hexen as the game and `hexdd.wad` as an add-on.

</details>

<details>
<summary><b>Strife</b></summary>

As in Doom, and:

| | Keyboard | Pad |
| --- | --- | --- |
| Talk to people | Space or E, then up, down and Enter | C |
| Jump | / | X |
| Weapons | 1 to 7 | Z for the next |
| Choose a thing you carry | ; and ' | Y + X, Y + Z |
| Use it | Enter | Y + C |
| Drop it | DELETE | |
| Your mission | O | Y + Mode |
| What you carry, your keys | Z, K | |

A new game asks for a name: Fire takes the one offered.

</details>

<details>
<summary><b>Wolfenstein 3D and Spear of Destiny</b></summary>

| | Keyboard | Pad |
| --- | --- | --- |
| Move | cursor keys, or W A S D | D-pad |
| Fire | SYMBOL SHIFT | B |
| Open doors, push walls | Space or E | C |
| Run | CAPS SHIFT | A |
| Strafe (hold) | GRAPH | Y |
| Weapons | 1 to 4, or [ and ] | X and Z |
| Save, load | EXTEND + 2, EXTEND + 3 | |
| Game's menu | BREAK | Start |

In the game's own menus, Fire or Use accepts and Start goes back. The music is always AdLib.

</details>

<details>
<summary><b>Duke Nukem 3D</b></summary>

| | Keyboard | Pad |
| --- | --- | --- |
| Move | cursor keys, or W A S D | D-pad |
| Fire | SYMBOL SHIFT, or left mouse button | B |
| Open doors, press switches | Space or E, or middle mouse button | C |
| Run | CAPS SHIFT | A |
| Strafe (hold) | GRAPH | Y |
| Jump | / or Q, or right mouse button | X |
| Crouch | Z | Y + X (hold) |
| Weapons | 1 to 0, or P and ] | Z for the next |
| Choose a thing you carry | ; and ' | Y + Z |
| Use it | Enter | Y + C |
| Look up, down | Page Up, Page Down | |
| Map | CAPS LOCK | Mode |
| Save, load | EXTEND + 2, EXTEND + 3 | |
| Game's menu | BREAK | Start |

</details>

<details>
<summary><b>Quake</b></summary>

| | Keyboard | Pad |
| --- | --- | --- |
| Move | cursor keys | D-pad |
| Fire | SYMBOL SHIFT, or left mouse button | B |
| Jump | Space | C |
| Run | CAPS SHIFT | A |
| Strafe (hold) | GRAPH | Y |
| Step sideways | , and . | |
| Weapons | 1 to 8, or [ and / | X and Z |
| Look up, down | A, Z, or the mouse | |
| Swim up, down | D, C | |
| Smaller, bigger view | - and = | |
| Quick save, load | EXTEND + 6, EXTEND + 9 | |
| Console | EXTEND + C | |
| Game's menu | BREAK | Start |

The right mouse button walks forward. A smaller view is quicker.

</details>

<details>
<summary><b>Descent and Descent II</b></summary>

| | Keyboard | Pad |
| --- | --- | --- |
| Turn, tip up and down | cursor keys, or the mouse | D-pad |
| Forwards, backwards | A, Z | Z, Y |
| Slide (hold) | GRAPH + cursor keys | X + D-pad |
| Bank | Q and E | |
| Fire | SYMBOL SHIFT | B |
| Fire a missile | Space | C |
| Choose a gun, a missile | 1 to 5, 6 to 0 | |
| Flare, bomb | F, B | A for a flare |
| Map | CAPS LOCK | Mode |
| Look behind | R | |
| Change the cockpit | EXTEND + 3 | |
| Afterburner, headlight (Descent II) | S, H | |
| Menu: save, load, options, leave | BREAK | Start |

- In the menus, SYMBOL SHIFT or Enter chooses. BREAK skips a briefing or a film.
- The first time, the game asks for a pilot's name: press Enter to be called PILOT.
- An add-on mission is offered at New Game, once you have chosen it in the core's menu.
- The games are for one player here. The CD's own music is not played.
- Pilots and saved games are kept in each game's `saves` folder.

</details>

### Action, strategy and pinball

<details>
<summary><b>Theme Park</b></summary>

A mouse is best, but a pad is enough.

| | Keyboard | Pad |
| --- | --- | --- |
| Move the pointer | mouse | D-pad, faster the longer you hold it |
| Left, right button | keypad 0 and full stop, or the mouse | B, C |
| Move the view | cursor keys | |
| Open and close the park | O | Z |
| Time slower, faster | - and + | Y, X |
| Pause | P | |
| Shops, rides, staff | EXTEND + 5, 6, 7 | |
| Save, load | GRAPH + S, GRAPH + L | |
| Cancel, Enter | BREAK, Enter | A, Start |

Click at the very top of the screen for the game's own menu, which has ten places for saved games.

</details>

<details>
<summary><b>Fade to Black</b></summary>

| | Keyboard | Pad |
| --- | --- | --- |
| Move Conrad | cursor keys | D-pad |
| Draw, put away the gun | GRAPH | Z |
| Shoot | SYMBOL SHIFT | B |
| Reload | Enter | A |
| Open, press, talk | Space | C |
| Jump | J | Y |
| Walk (steps sideways with the gun out) | CAPS SHIFT | X |
| What you carry | I | Mode |
| Change the group, use the chosen thing | CAPS LOCK, U | |
| Use things 1 to 5 | 1 to 5 | |
| Fog, shading on or off | EXTEND + 1, EXTEND + 2 | |
| Game's menu: save and load | BREAK | Start |

For more speed, set **Game options**, then **Detail**, to low in the core's menu.

</details>

<details>
<summary><b>Tomb Raider</b></summary>

| | Keyboard | Pad |
| --- | --- | --- |
| Move Lara | cursor keys | D-pad |
| Action: grab, use, shoot | SYMBOL SHIFT | B |
| Jump | GRAPH or J | C |
| Walk | CAPS SHIFT | X |
| Draw, put away the guns | Space | A |
| Roll | A | Z |
| Look around | C | Y |
| Inventory: save and load | BREAK | Start |
| Choose in the inventory | Enter | Mode |
| Quick save, load | 5, 9 | |

The films between levels are not shown.

</details>

<details>
<summary><b>Magic Carpet</b></summary>

| | Keyboard | Pad |
| --- | --- | --- |
| Steer | cursor keys | D-pad |
| Faster, slower | W, S | A, X |
| Slide left, right | A, D | |
| Left hand's spell | SYMBOL SHIFT or Z | B |
| Right hand's spell | GRAPH or X | C |
| Spell book and map | Enter | Y |
| Fly again after you are killed | Space | Z |
| Pause | P | Mode |
| Leave the level | BREAK | Start |

- In the menus the cursor keys or a mouse move the pointer, SYMBOL SHIFT or Enter clicks, and GRAPH is the right button.
- The first time, choose your language and press Enter, then Enter again on the sound page.
- Saved games are kept in `magiccarpet\saves`.

</details>

<details>
<summary><b>System Shock</b></summary>

| | Keyboard | Pad |
| --- | --- | --- |
| Move the pointer | cursor keys, or the mouse | D-pad |
| Left, right button | SYMBOL SHIFT, GRAPH | B, C |
| Walk forward, back | W, S | A, X |
| Turn left, right | Z, C | Y, Z |
| Slide left, right | A, D | |
| Lean left, right, straighten up | Q, E, X | |
| Look up, down | R, V | |
| Stand, crouch, lie down | T, G, B | |
| Jump | Space | |
| Cursor keys or D-pad: walk or point | K | Mode |
| Look around with the mouse | F | |
| Full-screen view | 2 | |
| Options: save and load | BREAK | Start |

Double-click a thing to use it, or a door's button to open it. The right button fires. Saved games are kept in `systemshock\saves`.

</details>

<details>
<summary><b>Dune II</b></summary>

| | Keyboard | Pad |
| --- | --- | --- |
| Move the pointer | cursor keys, or the mouse | D-pad |
| Left, right button | SYMBOL SHIFT, GRAPH | B, C |
| Scroll the map | CAPS SHIFT + cursor keys | A + D-pad |
| Next unit | CAPS LOCK | X |
| Attack, move | A, M | Z, Y |
| Retreat, guard | R, G | |
| Mentat | EXTEND + 1 | |
| Options: save and load | EXTEND + 2 | Start |
| Building list | EXTEND + 3 | |
| Cancel | BREAK | Mode |

- Moving the pointer to the edge of the screen scrolls the map too. Space skips the films.
- The game is in the language chosen in its own setup program: English, French or German.
- Saved games are kept in `dune2\saves`.

</details>

<details>
<summary><b>Command & Conquer</b></summary>

| | Keyboard | Pad |
| --- | --- | --- |
| Move the pointer | cursor keys, or the mouse | D-pad |
| Left, right button | SYMBOL SHIFT, GRAPH | B, C |
| Scroll the map | CAPS SHIFT + cursor keys | A + D-pad |
| Go to your base | H | Mode |
| Stop | S | Z |
| Next unit | N | X |
| All units on the screen | E | Y |
| Guard, scatter | G, X | |
| Repair, sell | T, Y | |
| Move through the building list | , and . | |
| Make a team, choose it again | C + a number, the number | |
| Fire on anything (hold) | C + click | |
| Drive over it (hold) | Z + click | |
| Options: save and load | BREAK | Start |

- Click a unit to choose it, or hold the left button and draw a box around several. Then click where they should go or what they should attack. The right button lets them go.
- Moving the pointer to the edge of the screen scrolls the map too.
- Click SIDEBAR at the top right for the building list.
- BREAK skips a film.
- There are the two campaigns, the skirmish at Multiplayer game, and [games over the internet](#command--conquer-and-red-alert-over-the-internet).
- Saved games are kept in `cnc\saves`. A save without a name is given one.

</details>

<details>
<summary><b>Red Alert</b></summary>

Everything works as in Command & Conquer above. F also makes the chosen units keep their formation.

- The game takes about 20 seconds to start. BREAK skips a film.
- Choose the difficulty and then the side, Allied or Soviet.
- With the add-ons' files on the card, their missions are at Counterstrike and Aftermath in the menu.
- Saved games are kept in `redalert\saves`.

</details>

<details>
<summary><b>Pinball Dreams</b></summary>

| | Keyboard | Pad |
| --- | --- | --- |
| Left flipper | CAPS SHIFT, or cursor left | A, or left |
| Right flipper | SYMBOL SHIFT, or cursor right | C, or right |
| Plunger: hold, then let go | cursor down | Z, or down |
| Nudge the table | Space | B |
| Start a game | Enter, or 1 to 8 for that many players | Start |
| Pause | P | Mode |
| Music on or off | M | Y |
| Give up, leave the table | BREAK | X |

- In the menu, the cursor keys choose a table, the best scores, the options or Quit, and Enter accepts. 1 to 4 go straight to a table.
- The options are three or five balls, the table's angle and the music.
- Nudge too much and the table tilts.
- For a best score, type your three initials. On the pad, left and right change the letter and B takes it.
- Options and best scores are kept in `pinball\saves`.

</details>

<details>
<summary><b>Pinball Fantasies</b></summary>

The controls are the same as in Pinball Dreams, with these differences:

- Enter or Start, pressed again before the first ball is lost, adds a player.
- While paused, A changes the table's angle, S how the screen follows the ball, and the up and down cursor keys look round the table.
- For your initials on the pad, up and down change the letter and B takes it.

</details>

### Adventures

In all of these the cursor keys or a mouse move the pointer, faster the longer you hold a key.

| | Keyboard | Pad |
| --- | --- | --- |
| Left, right button | SYMBOL SHIFT, GRAPH | B, C |
| Skip a scene or film | BREAK | A |
| Skip a line of talk (not in every game) | . | X |
| Pause | | Start |

<details>
<summary><b>LucasArts adventures</b></summary>

| | Keyboard |
| --- | --- |
| Game's menu: save, load, leave | EXTEND + 5 |
| Pause | Space |
| Text slower, faster | - and + |
| Change who you play (Maniac Mansion, Zak McKracken) | EXTEND + 1, 2, 3 |

- **To save,** in most of them: choose Save, click a line, type a name and press Enter.
- **The Dig:** the right button, or the small button at the bottom left of the screen, opens what you carry.
- **Full Throttle:** hold the left button on something to get the skull, fist and boot, move to the one you want and let go. The right button shows what you carry. In the fights on the road the pointer steers, the left button hits and the right one changes weapon. CAPS SHIFT + V wins a fight for you.
- Saved games are kept in `lucasarts\saves`.

</details>

<details>
<summary><b>Rebel Assault 1 and 2</b></summary>

The cursor keys or D-pad steer the ship or the sight. The left button fires, and the right one is the second button: in Rebel Assault II it takes cover. In the menus the cursor keys choose, Enter accepts and BREAK goes back.

- **Rebel Assault** keeps the last chapter you reached: EXTEND + 5 goes on from it.
- **Rebel Assault II** starts with a new pilot: type a name on the keyboard and press Enter. It keeps your pilots' progress by itself. Space pauses.
- Both are kept in `lucasarts\saves`.

</details>

<details>
<summary><b>Sierra adventures</b></summary>

The two Sierra entries in the menu each open a list of the games in your `sierra` folder: the cursor keys choose, Enter plays and BREAK goes back.

- EXTEND + 5 saves and EXTEND + 7 loads: type a name and press Enter.
- The bar at the top of the screen has the rest.
- In the early games you type what to do ("open door", then Enter), and the cursor keys walk.
- Saved games are kept in a `saves` folder inside each game's own folder.

</details>

<details>
<summary><b>Beneath a Steel Sky, Simon the Sorcerer, Lure of the Temptress, DreamWeb, The Legend of Kyrandia</b></summary>

**Adventures** and **Legend of Kyrandia** in the menu each open a list of the games found: the cursor keys choose, Enter plays and BREAK goes back.

| Game | To save and load |
| --- | --- |
| Beneath a Steel Sky | EXTEND + 5 opens the control panel |
| Simon the Sorcerer | use the postcard you carry |
| Lure of the Temptress | EXTEND + 5 saves and EXTEND + 7 loads: click a line, type a name and press Enter. BREAK asks whether to leave |
| DreamWeb | use its own disk screen |
| The Legend of Kyrandia | the Options button at the bottom left |

Saved games are kept in a `saves` folder inside each game's own folder.

</details>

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
