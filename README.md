# Saved Resolution for GTA IV

Keeps your resolution when the list of resolutions in Windows changes.

**The problem.** You choose a resolution in the menu, and the game saves its position in the list from Windows in `SETTINGS.CFG`, for example 94. It does not save the size. The list changes, for example, when you connect another monitor, change your graphics card, or switch NVIDIA Image Scaling or DSR on or off. Then position 94 is another resolution. When the list is shorter than that, the game itself uses the first resolution, 800 x 600. [GTA IV RTX](https://github.com/xoxor4d/gta4-rtx) uses the position without a check, reads past the end of the list and stops at the start with the message "DxvkMemoryAllocator: Memory allocation failed".

**The fix.** We save the size and the refresh rate, and correct the position at the start of the game.

I made it for the way in which I play the game. My other mods for GTA IV are:

- [Radio Volume](https://github.com/Jorl17/gtaiv-radio-volume) changes the volume of the car radio with two keys.
- [No Fake F8](https://github.com/Jorl17/gtaiv-no-fake-f8) stops the game from pressing F8 by itself while you play with a controller.
- [Faithful Mood](https://github.com/Jorl17/gtaiv-rtx-faithful-mood) tries to recreate the mood of the original game with RTX graphics.

There is also [Saved Resolution for GTA San Andreas](https://github.com/Jorl17/gtasa-saved-resolution).

## What you need

- GTA IV Complete Edition **1.2.0.59**. With another version, the add-on does nothing.
- An [ASI loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader), for example the one of [Fusion Fix](https://fusionfix.io).
- [llvm-mingw](https://github.com/mstorsjo/llvm-mingw), to build the add-on. There is no finished file to download yet.

## Install

1. Download this repository and build the add-on, see [Build and tests](#build-and-tests). You get the file `AppRecipes.SavedResolution.asi`.
2. Close the game. Copy `AppRecipes.SavedResolution.asi` into the folder from which your [ASI loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader) loads, for example `plugins`.
3. Start the game. Then open `AppRecipes.SavedResolution.log`, which is in the same folder. The line `1.0.0 on.` means that the add-on works.

The first start saves the resolution that you have now. If your saved position is already too high for the list, we use the resolution of your desktop.

To remove the add-on, delete these files. You can also delete `AppRecipes.SavedResolution.ini`, see below.

If you start the game with `-width`, `-height` or `-refreshrate`, for example in `commandline.txt`, the game uses those values instead of the saved position.

## How it works

When the game writes `SETTINGS.CFG`, we save the size and the refresh rate in `AppRecipes.SavedResolution.ini`, in the same folder. At the start, we look for that resolution in the list and correct the position before the game uses it:

- When the list has the size, but not with the same refresh rate, we use the size with the highest one.
- When the list no longer has the size, we use the resolution of the desktop. If the game saves its settings after that, this resolution becomes your new one.
- When the list does not have the resolution of the desktop either, we use the first one, as the game does.
- When you have changed the resolution without this add-on, we keep your choice.

We do this each time the list is made and each time the game has read `SETTINGS.CFG`. GTA IV RTX makes the list itself, before the game does, to choose the size of the window, so the position is already right at that moment.

We do not change `SETTINGS.CFG` or your saves. The log contains every correction.

### Offsets in GTAIV.exe 1.2.0.59

Windows loads the game at a different address each time, so the offsets count from the start of the loaded file:

| Address | Name in the source | What it is |
|---|---|---|
| `0x4B8140` | `GET_MODE` | returns the resolution at the saved position. We compare its code to recognise the version |
| `0x4C462B` | `LIST_IS_MADE` | the end of the function that makes the list |
| `0x4B97FF` | `CLOSE_CALL` | closes `SETTINGS.CFG` after reading it |
| `0x4BE941` | `FOLDER_CALL` | chooses the folder before the game writes `SETTINGS.CFG` |
| `0xD60E80` | `POSITION` | the saved position |
| `0xD68BB0` | `MODES` | the pointer to the list |
| `0xD68BB4` | `MODE_COUNT` | the length of the list |
| `0xD68DD8` | `FOLDER` | the path of the folder of `SETTINGS.CFG` |

## Build and tests

Put the `bin` folder of [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) in `PATH` and run this in a shell such as [Git Bash](https://git-scm.com/downloads):

    sh build.sh

The test runs the code of your own `GTAIV.exe` that makes the list, reads and writes the settings and uses the position, with several lists, with and without the add-on, and also in the order of GTA IV RTX. It does not start the game and does not change your settings:

    test_saved_resolution.exe <GTAIV.exe>

## Licence

GNU General Public License, version 3, see [LICENSE](LICENSE). GTA IV belongs to Rockstar Games, and the other mods belong to their authors. This project has no connection to them.
