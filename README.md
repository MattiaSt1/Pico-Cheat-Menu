# Pico Cheat Menu

An in-game cheat menu for [Pico Loader](https://github.com/LNH-team/pico-loader) on the DSpico. Press
**L + R + Down + Select** during a game to turn its cheats on and off, or to search for new ones.

## Features

- All cheats of the game from `usrcheat.dat`, with their folders and descriptions.
- A cheat search that finds a value of the game, such as your money, and changes or locks it. You can save what you find
  as a cheat of your own.
- Before a game starts: DS or DSi mode, the buttons that open the menu, the language of the game, the DNS server for
  online play and more, chosen with the buttons or with the touch screen.
- Works with any fork of Pico Loader that accepts cheats from the launcher (API version 3). No ROM is changed.

## Installation

1. Copy the `_pico` folder to the root of the SD card.
2. Put your own Pico Loader (`picoLoader7.bin` and `picoLoader9.bin`) in `_pico/loader/`.
3. Put the other Pico Loader files (`aplist.bin`, `savelist.bin`, `patchlist.bin`) and your `usrcheat.dat` in `_pico/`.

Keep about 40 MB free on the SD card for the cheat search. With only 20 MB, it works without **Undo**.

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
| L            | Go back to Pico Launcher                                |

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
| Select       | Show the description of the cheat, or edit your own   |
| X            | Turn off all cheats, or those of the open folder      |
| R            | Open **More Options**                                 |

**More Options** has an icon for each of these. The top of the screen shows the name of the selected one:

- **Cheat Search**: see below.
- **Game Settings**: shows the settings that the game uses. You can change them before the game starts.
- **Restart Game** and **Pico Launcher**: leave the game, so save first.

On all other screens you only need the directional buttons, **A** to choose and **B** to go back.

The corner of the menu shows whether the game runs in DS or DSi mode. It is green while a DS game runs at 134 MHz, and
red while a game with DSi features runs in DS mode on a DSi or 3DS, or at only 67 MHz in DSi mode.

The line below the list shows the memory for active cheats in this game: **Used**, **Free** and **Max**, in bytes. If it
turns yellow, some cheats do not fit and are skipped.

### Cheat search

1. Open the menu, press **R** and choose **Cheat Search**. Enter the number that you see in the game as **Value** and
   choose **Search**.
2. Close the menu and make the number change in the game, for example by spending money. Then open the cheat search
   again, enter the new number and choose **Search again**. Repeat this until few results are left.
3. Choose **Results** and then a result, to change its value, lock it or save it as a cheat.

If you made a mistake, for example a wrong number, choose **Undo** to go back one search, or **Reset** to start again.
Only one step can be undone.

If nothing is found, try another **Size**. If the game does not show the number, set **Look for** to "Unknown
value" first, then to "Increased", "Decreased", "Changed" or "Unchanged". Locked values are lost when the game restarts.

### My cheats

Choose **Save as a cheat** on a result, type a name on the keyboard and choose **Save**. **Exit** or **B** leaves
without a change. The cheat keeps the value at the number that it has now, and it is on right away if the value was
locked.

Your cheats are in the folder **My cheats** at the top of the list, up to 15 for each game. **A** turns them on or off,
and **Select** changes the name or the value, or deletes the cheat. They stay on when you restart the game from the
menu, but they are off when you start it from the launcher.

Some games keep a value in another place each time, so a saved cheat may stop working or cause problems. If that
happens, turn it off and delete it. A cheat that was found in DS mode does not work in DSi mode, and the other way
around.

Your cheats are saved in `_pico/parasite/mycheats.bin`.

## Problems

If the menu is not available, the top screen shows the reason before the game starts:

- **Game not supported by the menu**: this happens with homebrew, for example.
- **Can't create** or **Can't write** a file: free some space on the SD card.
- **Not enough memory in this game for cheats**: the game would crash with any cheat, so it starts without them, even
  if the menu is turned off. This happens with Animal Crossing: Wild World.
- **Not enough memory in this game for the menu**: this happens with a few small games. Cheats that are on in the
  launcher still work.
- **This Pico Loader version is not supported by the menu**: use a fork with API version 3.

If the menu works, but `usrcheat.dat` has a problem, the top screen shows that instead:

- **Some cheats in usrcheat.dat are damaged**: the other cheats of the game still work.
- **Can't read the cheats in usrcheat.dat**: replace the file with a good copy.
- **usrcheat.dat is too fragmented**: delete the file from the SD card and copy it there again.

To reset all settings, delete the folder `_pico/parasite/`. This also deletes your own cheats.

## Settings

Press **R** before a game starts, or touch the gear. **Up** and **Down** select a setting, **Left** and **Right**
change it, and **A** opens the list of its values. **B** or **R** saves and goes back. The settings already apply to the
game that starts.

**Select** changes between the settings of **This game** and those of **All games**. A setting of this game that is on
"Auto" uses the one of all games. Settings that have no effect on the game are gray, for example in homebrew.
Holding **R** for three seconds resets the settings that are open.

- **In-game menu**: turn it off to start games without the menu. The other settings still apply.
- **After a restart**: what happens when you restart a game from the menu or with its own buttons (often
  **L + R + Start + Select**). The game starts again right away, or the menu before the game is shown first.
- **Game language**: the language that the game starts in. The list of a game only has its languages, or all of its
  region if it is not known which ones the game has. "Console" is the language of the console.
- **CPU**: the processor speed for games in DS mode on a DSi or 3DS. **Console** is the default and uses the same speed
  as without Pico Cheat Menu, which is 67 MHz in DS mode. **134 MHz** can make slow games smoother; choose **67 MHz**,
  the speed of a DS, if a game has problems. The setting cannot be changed on a DS or DS Lite, which always runs at 67
  MHz, or for a game that starts in DSi mode, which runs at 134 MHz unless the game changes it.
- **Wi-Fi**: the internet connections of DS games on a DSi or 3DS. **Console**, the default, changes nothing: DS games
  only connect to open and WEP networks (on a 3DS, set them up in Internet Settings > Nintendo DS Connections). With
  **DSi / 3DS**, they also use the normal connections of the console, with WPA or WPA2: on a DSi those of the advanced
  setup (4 to 6), on a 3DS connections 1 to 3. The game shows them as its first connections. The network must use 2.4
  GHz, and WPA3 alone does not work. **DS** is the same as Console. The setting cannot be changed on a DS or DS Lite, or
  for a game that starts in DSi mode, which already uses the normal connections.
- **DNS**: the server for online play. Kaeru WFC is used until you choose another one, "Custom" is an address of your
  own for all games and "Console settings" changes nothing. Choose "Custom" in the list to enter its address. The
  settings of the console stay as they are, but a Wi-Fi connection must already be set up there.

You can also change the settings with any text editor. Those of all games are in `_pico/parasite/settings.txt`:

| Setting           | In the file  | Values                                                                       |
|-------------------|--------------|------------------------------------------------------------------------------|
| In-game menu      | `parasite`   | `on` or `off`                                                                |
| After a restart   | `soft reset` | `game` or `menu`                                                             |
| Game language     | `language`   | `console`, `japanese`, `english`, `french`, `german`, `italian` or `spanish` |
| CPU               | `cpu`        | `console`, `134 MHz` or `67 MHz`                                             |
| Wi-Fi             | `wifi`       | `console`, `dsi` or `ds`                                                     |
| DNS               | `dns`        | `kaeru`, `wiimmfi`, `altwfc`, `wiilink`, `custom` or `console`               |
| Address of Custom | `custom dns` | an address such as `178.62.43.212`, used while `dns` is `custom`             |
| Only in the file  | `menu`       | `auto` or `DS force`                                                         |

With `menu: DS force`, a DSi or 3DS starts the menu before the game, and then the game, in DS mode. After you change it
back to `auto`, DSi mode is back once the console was turned off and on.

The settings of a single game are in a file in `_pico/parasite/games/`, which starts with the name of the ROM. They have
the same names and values, and also `auto`.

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
- The Wi-Fi driver, from [gen4-wpa](https://github.com/adlerjohn/gen4-wpa) by John Adler (Apache License 2.0) and
  [DSWiFi](https://github.com/blocksds/dswifi) (MIT), see
  [source/licenses/apache-2.0.txt](source/licenses/apache-2.0.txt) and
  [source/licenses/dswifi.txt](source/licenses/dswifi.txt)
- TLSF, mini-printf and newlib, see [source/licenses](source/licenses)
