# Pico Cheat Menu

An in-game cheat menu for [Pico Loader](https://github.com/LNH-team/pico-loader) on the DSpico. Press
**L + R + Down + Select** during a game to turn its cheats on and off, or to search for new ones.

## Features

- All cheats of the game from `usrcheat.dat`, with their folders and descriptions.
- A cheat search that finds a value of the game, such as your money, and changes or locks it.
- Before a game starts: DS or DSi mode, the DNS server for online play, the buttons that open the menu and the settings,
  chosen with the buttons or with the touch screen.
- Works with any fork of Pico Loader that accepts cheats from the launcher (API version 3). No ROM is changed.

## Installation

1. Copy the `_pico` folder to the root of the SD card.
2. Put your own Pico Loader (`picoLoader7.bin` and `picoLoader9.bin`) in `_pico/loader/`.
3. Put the other Pico Loader files (`aplist.bin`, `savelist.bin`, `patchlist.bin`) and your `usrcheat.dat` in `_pico/`.

Keep about 20 MB free on the SD card for the cheat search.

## Before the game starts

The game starts after five seconds. Until then:

| Button       | Action                                                  |
|--------------|---------------------------------------------------------|
| Up / Down    | Select an option                                        |
| Left / Right | Change the selected option                              |
| A            | Use the selected option; at first, this starts the game |
| X            | Pause or continue the countdown                         |
| Start        | Change the buttons that open the menu                   |
| Select       | Change between DS mode and DSi mode                     |
| R            | Open the settings                                       |

- **DS or DSi mode**: only on a DSi or 3DS, for games that support both. The choice is saved for each game.
- **Buttons that open the menu**: press the buttons to add or remove them, then hold **Start** for one second to save.
  **X** goes back without saving, and holding it for three seconds restores the default. X and Y cannot be used.

## In the game

The game is paused while the menu is open. Your changes apply when you close it.

| Button       | Action                                                |
|--------------|-------------------------------------------------------|
| Up / Down    | Move through the list                                 |
| Left / Right | Previous or next page                                 |
| A            | Turn a cheat on or off, or open a folder              |
| B            | Go back, or close the menu                            |
| Select       | Show the description of the cheat                     |
| Start        | Turn off all cheats, or only those of the open folder |
| R            | Open the cheat search                                 |
| L            | Restart the game, or hold it to go to Pico Launcher   |

Hold **L** for two seconds to go back to Pico Launcher.

The line below the list shows the memory for active cheats in this game: **Used**, **Free** and **Max**, in bytes. If it
turns yellow, some cheats do not fit and are skipped.

### Cheat search

1. Open the menu, press **R**, enter the number that you see in the game as **Value** and choose **Start search**.
2. Close the menu and make the number change in the game, for example by spending money. Then open the menu, press
   **R**, enter the new number and choose **Search again**. Repeat this until few results are left.
3. Choose **Show results**. On a result, **A** changes the value and **Start** locks it.

If nothing is found, try another **Value size**. If the game does not show the number, set **Search for** to "Unknown
value" first, then to "Increased", "Decreased", "Changed" or "Unchanged". Locked values are lost when the game restarts.

## Problems

If the menu is not available, the top screen shows the reason before the game starts:

- **Game not supported by the menu**: this happens with homebrew, for example.
- **Can't create** or **Can't write** a file: free some space on the SD card.
- **Not enough memory in this game for cheats**: the game would crash with any cheat, so it starts without them. This
  happens with Animal Crossing: Wild World.
- **Not enough memory in this game for the menu**: this happens with a few small games. Cheats that are on in the
  launcher still work.
- **This Pico Loader version is not supported by the menu**: use a fork with API version 3.

If the menu works, but `usrcheat.dat` has a problem, the top screen shows that instead:

- **Some cheats in usrcheat.dat are damaged**: the other cheats of the game still work.
- **Can't read the cheats in usrcheat.dat**: replace the file with a good copy.
- **usrcheat.dat is too fragmented**: delete the file from the SD card and copy it there again.

Games without enough memory crash if the menu is turned off in the settings while a cheat is on in the launcher. To reset
all settings, delete the folder `_pico/parasite/`.

## Settings

Press **R** before a game starts, or touch the gear. **Up** and **Down** select a setting, **Left**, **Right** and **A**
change it, and **B** or **R** saves and goes back. Holding **R** for three seconds resets all settings to default. The
settings are for all games and already apply to the game that starts.

- **In-game menu**: turn it off to start games without the menu and without the DNS server.
- **CPU boost**: runs DS games with the faster processor speed of the DSi (134 MHz instead of 67 MHz) on a DSi or 3DS,
  which can make slow games smoother. If a game has problems, choose "Off for this game": the other games keep the boost.
  While a DS game runs with the boost, the "DS" in the corner of the menu in the game is green.
- **Game mode**: "Always DS mode" starts the menu before the game, and then the game, in DS mode on a DSi or 3DS too.
  After you choose "Auto" again, DSi mode is back once the console was turned off and on.
- **After a restart**: what happens when you restart a game from the menu or with its own buttons (often
  **L + R + Start + Select**). The game starts again right away, or the menu before the game is shown first.
- **DNS**: the online server for all games. Kaeru WFC is used until you choose another one, "Custom" is an address of
  your own and "Console settings" changes nothing. **A** opens the list of servers, where you can enter the address of
  "Custom". The settings of the console stay as they are, but a Wi-Fi connection must already be set up there. Games in
  DS mode only connect to open and WEP networks (on a 3DS, set them up in Internet Settings > Nintendo DS Connections).

You can also change the settings with any text editor, in the file `_pico/parasite/settings.txt`:

| Setting           | In the file  | Values                                                            |
|-------------------|--------------|-------------------------------------------------------------------|
| In-game menu      | `parasite`   | `on` or `off`                                                     |
| CPU boost         | `cpu boost`  | `on` or `off`                                                     |
| Game mode         | `menu`       | `auto` or `DS force`                                              |
| After a restart   | `soft reset` | `game` or `menu`                                                  |
| DNS               | `dns`        | `kaeru`, `wiimmfi`, `altwfc`, `wiilink`, `custom` or `console`    |
| Address of Custom | `custom dns` | an address such as `178.62.43.212`, used while `dns` is `custom`  |

A setting that is missing or not valid goes back to its default, and the others stay as they are.

## Building

You need Windows, Git and [Docker Desktop](https://www.docker.com/products/docker-desktop/), which must be running.

```bash
git clone --recursive https://github.com/MattiaSt1/Pico-Cheat-Menu.git
```

Then run `Build.bat`. It creates the `_pico` folder.

The files in `_pico/` take the place of Pico Loader: they prepare the menu and then start your own Pico Loader from
`_pico/loader/`. The comments at the top of the source files explain how each part works.

## Credits and license

This project is based on [Pico Loader](https://github.com/LNH-team/pico-loader) by the LNH team and is an altered
version of it. It is released under the zlib license, see [LICENSE.txt](LICENSE.txt).
Third-party components and their licenses:

- [libtwl](https://github.com/Gericom/libtwl) (submodule)
- FatFs by ChaN
- The font of the status screen and the menu, [Rubik](https://github.com/googlefonts/rubik) (SIL Open Font License),
  see [source/licenses/rubik.txt](source/licenses/rubik.txt)
- TLSF, mini-printf and newlib, see [source/licenses](source/licenses)
