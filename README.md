# Pico Cheat Menu

An in-game cheat menu for [Pico Loader](https://github.com/LNH-team/pico-loader) on the DSpico.

Press **L + R + Down + Select** (the default combination, which can be changed on the status screen) while a game is
running to open the menu. It lists every cheat of the game from `usrcheat.dat`, including folders and notes, and turns
cheats on and off without restarting the game. Its cheat search finds new cheats while you play: search the memory of
the game for your money or your lives, then change or lock the value you found.

## Features

- All cheats of the game from `usrcheat.dat`, with their folders and notes. In folders where only one cheat can be
  on, turning a cheat on turns the others off.
- The cheats chosen in the launcher are on from the start. Launcher cheats that are not in the database are listed as
  "Launcher cheat 1", "Launcher cheat 2" and so on.
- Works with any fork of Pico Loader that accepts cheats from the launcher (API version 3). The menu is added while
  the game starts: no ROM is patched and the loader does not need to be rebuilt.
- A cheat search that finds the address of any value of the game, also in games without cheats in `usrcheat.dat`. The
  values it finds can be changed once or locked, so that they keep their value.
- On a DSi or 3DS, games that support both modes can be started in DS mode or in DSi mode.
- The DNS server for the alternative online servers can be chosen before the game starts, without changing the settings
  of the console.
- The menus on the bottom screen can be controlled with the buttons and with the touch screen, in DS mode and in DSi
  mode.
- The game is paused while the menu is open, and its graphics are restored when the menu closes.

## Controls

| Button       | Action                                                                   |
|--------------|--------------------------------------------------------------------------|
| Up / Down    | Move through the list (hold to scroll)                                   |
| Left / Right | Page up / page down (hold to repeat)                                     |
| A            | Turn a cheat on or off / open a folder                                   |
| B            | Go back / close the menu                                                 |
| Select       | Show the description of the selected cheat (Select or B closes it); the   |
|              | directions scroll a long description                                     |
| Start        | Turn off all cheats (only those of the open folder, when inside one)     |
| R            | Open the cheat search                                                    |

The menu always opens on the bottom screen, where it can also be controlled with the touch screen:

| Touch                             | Action                                                              |
|-----------------------------------|---------------------------------------------------------------------|
| Tap a cheat or a folder           | Turn the cheat on or off / open the folder                          |
| Hold the pen on a cheat           | Show its description                                                |
| Move the pen up or down           | Scroll the list or the description, also with the bar at the right  |
| Tap a button at the bottom        | The same as the button of the console                               |

The changes are applied when the menu is closed. The bottom right corner of the menu shows the mode in which the
console really runs the game: DS or DSi.

## Cheat search

The cheat search finds where the game keeps a value, such as the money, the lives or the time, in the memory of the
game: up to 4 MB in DS mode and about 15.5 MB in DSi mode, where a search takes longer. A typical search for the money:

1. Open the menu and press **R**. Choose the **value size** (1, 2 or 4 bytes; most values use 2 or 4) and keep
   **Search for** on "Equal to value". Enter the amount of money you see in **Value** and choose **Start search**.
2. Close the menu, earn or spend some money, open the menu again and press **R**. Enter the new amount and choose
   **Search again**. Repeat until few results are left.
3. Choose **Show results**. On a result, **A** changes its value right away and **Start** locks it: a cheat then keeps
   writing the value while the game runs.

When the game does not show the value (a hidden counter or a health bar), search for "Unknown value" first, then
use "Changed", "Unchanged", "Increased" or "Decreased" after the value changed in the game.

Up to 16 values can be locked. The search and the locked values are kept while the game runs, also when the menu is
closed, and are cleared when a game is started. The search uses `/_pico/parasite/cheatsearch.bin`, which takes about
18 MB on the SD card and is created the first time. If the SD card has less than about 20 MB free, or its free space is
too fragmented, the menu works without the cheat search. Results are listed once at most 128 are left.

| Button       | Action in the cheat search                                               |
|--------------|--------------------------------------------------------------------------|
| Up / Down    | Move through the options or the results                                  |
| Left / Right | Change the size or the comparison / page up and down in the results      |
| A            | Select an option / edit the value of a result                            |
| Start        | Lock or unlock the selected result                                       |
| B            | Go back (R also returns from the options to the cheat list)              |

While a number is edited, Left and Right select a digit, Up and Down change it, A confirms and B cancels.

With the touch screen, a tap on an option selects it, and the left or the right half of the size and of the comparison
changes them. A tap on a result edits its value, and a tap at its right end, where "Locked" is shown, locks or unlocks
it. A tap on a digit selects it, and another tap adds one to it.

## Status screen

While a game starts, the top screen shows its icon and title, and the progress: the SD card, the real Pico Loader and
the cheat menu with the number of cheats of the game. The bottom screen shows what can be changed before the game
starts, and at the bottom the commit of the build (a `+` after it means that the build had changes that were not
committed) and the version of the parasite. Once the cheat menu is ready, the game starts after a five-second
countdown:

| Button        | Action                                                                  |
|---------------|-------------------------------------------------------------------------|
| A             | Start the game right away                                               |
| X             | Change the combination that opens the in-game menu                      |
| X (hold)      | Pause the countdown                                                     |
| Left / Right  | Start the game in DS mode or in DSi mode                                |
| Y             | Choose the DNS server for online play                                   |

Everything on the bottom screen can also be touched: "DS mode" and "DSi mode", the combination and the DNS server to
change them, the left part of the countdown to start the game, and its right part to pause it (touch it again to
continue). In the lists, a tap on a row selects it, and the buttons at the bottom work like those of the console.

### DS mode and DSi mode

On a DSi or 3DS, Pico Loader starts games with DSi features in DSi mode. With **Left** or **Right** such a game can be
started in DS mode instead, for example if a cheat was made for DS mode. The choice is saved for each game in
`/_pico/parasite/dsmode.bin`; deleting the file sets all games back to DSi mode.

Only games that support both modes can be changed: games for the DS always start in DS mode, and games for the DSi only
always start in DSi mode. On a DS, and when the launcher itself runs in DS mode, every game starts in DS mode.

### DNS server

The official servers of the Nintendo Wi-Fi Connection are closed, but there are alternative ones. A game finds them
through the DNS server of the Wi-Fi connection. Press **Y** on the status screen to choose it; the game waits while the
list is open. Up and Down move, **A** selects and **B** goes back.

| Server           | Address                                                                             |
|------------------|-------------------------------------------------------------------------------------|
| Kaeru WFC        | 178.62.43.212, recommended and used until another one is chosen                     |
| Wiimmfi          | 95.217.77.181                                                                       |
| AltWFC           | 172.104.88.237                                                                      |
| WiiLink WFC      | 5.161.56.11                                                                         |
| Custom           | An address of your own: Left and Right select a digit, Up and Down change it, A confirms |
| Console settings | The DNS servers that are set on the console                                         |

The address is used as primary and as secondary DNS server, for all games, until you choose another one. With the custom
address 0.0.0.0, the game gets the DNS servers from the router. The choice is saved in `/_pico/parasite/dns.bin`.

The settings of the console do not change: the game gets the DNS server only in its memory while it runs, for all
connections that are set up on the console. A connection must already be set up; without one that the game can use, the
status screen shows "No Wi-Fi connection". The place in the settings depends on the console and on the mode of the game:

| Console        | Games in DS mode (only open and WEP networks) | Games in DSi mode (also WPA and WPA2)          |
|----------------|-----------------------------------------------|------------------------------------------------|
| DS and DS Lite | Connections 1-3                               | -                                              |
| DSi            | Connections 1-3                               | Also the connections 4-6 (Advanced Setup)      |
| 3DS and 2DS    | Internet Settings > Nintendo DS Connections   | Also the connections 1-3 of the console itself |

The game gets the DNS server through the cheat list, so it is not available when the cheat menu is off, for example in
[games without cheats](#games-without-cheats). For these games, set the DNS server in the settings of the console.

### Changing the menu combination

Press **X** once on the status screen to change the combination that opens the in-game menu. Startup pauses
while the hotkey editor is open:

1. Release all buttons, then press the buttons to include. Each press adds or removes a button; you can select them
   individually or together, including **L + R + A + B**. Releasing them keeps the selection on screen.
2. Hold **Start alone for one second** to save. A short Start press adds or removes Start from the combination.
3. After saving, press **A** to continue starting the game.

To leave the editor without saving, press **X** again: the previous combination stays active and the main status screen
returns. X cannot be part of a combination, so it never changes the selection.

Hold **X alone for five seconds** in the editor to save the default **L + R + Down + Select** combination and return
to the main status screen. A countdown shows the remaining time; releasing X earlier leaves the editor without
saving, and pressing another button starts the countdown again. The game stays paused while the reset is saved and until
X is released.

Supported buttons are **A, B, L, R, Start, Select and the D-pad**. X, Y and the touch screen are not supported.
The touch screen can still be used in the editor: a tap on one of the lines at the bottom saves, exits or resets
right away.
The combination is saved globally in `/_pico/parasite/hotkey.bin` and takes effect for this game and future starts.
The status screen shows the current combination. Deleting the settings file restores the default; missing or invalid
settings also use the default. If saving fails, the editor reports it and keeps the previous combination active.
The editor is available when the in-game cheat menu can be installed.

### Messages

If the cheat menu is not available, the top screen tells why and the game starts without it:

| Message                                               | What to do                                                    |
|-------------------------------------------------------|---------------------------------------------------------------|
| Game not supported by the menu                        | The game's code cannot be hooked (for example, homebrew).     |
| Can't create /_pico/parasite/cheatsearch.bin          | The game has no cheats and the cheat search does not fit: free about 20 MB on the SD card. |
| Too many cheats for the menu                          | The cheats of the game do not fit in memory.                  |
| Not enough memory in this game for cheats: all cheats off | See [Games without cheats](#games-without-cheats).        |
| Can't write /_pico/parasite/cheatmenu.bin             | Free some space on the SD card, or delete the file to have it created again. |
| This Pico Loader version is not supported by the menu | Use a fork of Pico Loader with API version 3 in `_pico/loader/`. |
| Turned off by /_pico/parasite-transparent             | Delete that file to turn the menu back on.                    |

When the game has no cheats (it is not in `usrcheat.dat`, or the file is missing) the status screen shows
"Search only": the list of the menu is empty and **R** opens the cheat search.

Messages in red mean that the game cannot start at all: the launcher passed no DLDI driver, the SD card cannot be
read, or Pico Loader is missing from `_pico/loader/`.

`_picoboot.nds`, the boot file of the DSpico (usually Pico Launcher), is always started right away with the real
Pico Loader, without the status screen and without the cheat menu.

To turn the cheat menu off for all games, create an empty file named `parasite-transparent` in `_pico/`.

### Games without cheats

Pico Loader places the cheat list in the arm7 memory of the game. Some games use almost all of that memory, so any
cheat list, even a single small cheat without the menu, makes them crash at boot. For these games the parasite
starts the game without the menu, without the DNS server and without the cheats enabled in the launcher, and the status screen shows
"Not enough memory in this game for cheats". Known games:

- Animal Crossing: Wild World (all regions)

With `parasite-transparent`, the cheats of the launcher are passed to Pico Loader as they are, and these games
still crash if any cheat is enabled.

## Building

Requirements: Windows, [Docker Desktop](https://www.docker.com/products/docker-desktop/) (running) and Git.

```bash
git clone --recursive https://github.com/MattiaSt1/Pico-Cheat-Menu.git
```

Then run `Build.bat`. It builds everything inside a [BlocksDS](https://blocksds.github.io/docs/) container and leaves
only the `_pico` folder next to the script.

## Installation

1. Copy the `_pico` folder to the root of the SD card.
2. Put your own Pico Loader binaries (`picoLoader7.bin` and `picoLoader9.bin`) in `_pico/loader/`.
   The fork must support cheats passed by the launcher (API version 3).
3. Put the other Pico Loader files (`aplist.bin`, `savelist.bin`, `patchlist.bin`) and your `usrcheat.dat` in
   `_pico/`.

The parasite keeps all files that it creates in `_pico/parasite/`: the menu, the cheat search, the menu combination,
the DNS server and the games that start in DS mode. The folder can be deleted to reset the settings. Files that older versions created
directly in `_pico/` (`cheatmenu.bin`, `cheatsearch.bin`, `cheatmenu-hotkey.bin` and `cheatmenu-dsmode.bin`) are
deleted when a game starts, and their settings are not taken over.

## How it works

The binaries in `_pico/` are a "parasite" that takes the place of Pico Loader. The launcher boots it as if it were
Pico Loader; the parasite prepares the cheat menu and then boots the real Pico Loader from `_pico/loader/` with the
same parameters.

1. **Parasite, arm7 part** (`source/arm7`): mounts the SD card, loads the real Pico Loader, indexes the game's cheats
   in `usrcheat.dat`, writes the menu to `_pico/parasite/cheatmenu.bin` and builds the cheat list for Pico Loader. The
   list holds the enabled cheats, the resident part of the menu, the touch hook and the DNS hook.
2. **Parasite, arm9 part** (`source/arm9`): shows the status screen, checks that the real Pico Loader can run the
   menu and boots it, with the installer in place of the game's entry point. If DS mode was chosen for a game that also
   supports DSi mode, both parts first switch the console to DS mode (`DsMode.cpp` and `dsMode.cpp`), so that Pico
   Loader starts the game as on a DS.
3. **Installer** (`source/installer`): runs right before the game starts. It finds the cheat list in the game's
   memory and hooks the game's interrupt handler.
4. **Resident part** (`source/resident`): stays in memory with the cheat list. When the button combination is
   pressed, it swaps the menu from `_pico/parasite/cheatmenu.bin` into the memory of the game's code and back.
5. **Cheat menu** (`source/menu`): reads the cheats from `usrcheat.dat` on the SD card while the game is paused and
   writes the enabled cheats to the cheat list, which the cheat engine of Pico Loader runs. The cheat search
   (`cheatSearch.c`) keeps its state, its results and a snapshot of the memory in `_pico/parasite/cheatsearch.bin`,
   since the menu has very little memory of its own; a locked value becomes an Action Replay cheat in the cheat list.
6. **Touch hook** (`source/touchHook`): stays in memory with the cheat list, too. The cheat engine runs it on the arm7,
   the only processor that can read the touch screen. While the menu is open, it reads the touch screen once per frame,
   from the touch screen controller in DS mode and from the codec in DSi mode.
7. **DNS hook** (`source/dnsHook`): stays in memory and runs on the arm7 in the same way, where it
   takes the place of the function that receives the commands for the firmware flash. When the game reads the Wi-Fi
   settings, the hook answers from a copy with the chosen DNS server. When the game writes a page of them (for
   example its Nintendo WFC ID), the hook puts the DNS servers of the console back first, so that the chosen one never
   reaches the console.

The definitions shared by these parts are in `source/common`, mainly `ParasiteDefinitions.h`,
`CheatMenuDefinitions.h`, `TouchDefinitions.h` and `DnsHookDefinitions.h`.

## Credits and license

This project is based on [Pico Loader](https://github.com/LNH-team/pico-loader) by the LNH team and is an altered
version of it. It is released under the zlib license, see [LICENSE.txt](LICENSE.txt).
Third-party components and their licenses:

- [libtwl](https://github.com/Gericom/libtwl) (submodule)
- FatFs by ChaN
- The font of the status screen and the menu, [Rubik](https://github.com/googlefonts/rubik) (SIL Open Font License),
  see [source/licenses/rubik.txt](source/licenses/rubik.txt)
- TLSF, mini-printf and newlib, see [source/licenses](source/licenses)
