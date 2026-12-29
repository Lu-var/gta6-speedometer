# GTA 6 Speedometer

A speed ring in **mph** in the bottom right corner of the minimap while you drive. The bar turns pink
when you go over the road's speed limit.

There are two versions. Pick one:

| Download | What you get |
| --- | --- |
| `SpeedometerLimit.zip` | the speed ring, and a speed limit sign that slides out when you are within 5 mph of the limit or over it |
| `Speedometer.zip` | the speed ring only |

## Install

1. Close the game.
2. Download one of the two zips from the [latest release](../../releases/latest) and open it.
3. Copy the `.asi` file into your runner's `mods` folder:

   | Runner | Folder |
   | --- | --- |
   | Darner | `%LOCALAPPDATA%\darner\mods` |
   | Vodka Continued | in the launcher: **Mods > Folders > Open folder** |
   | Larp More Better | the `mods` folder next to `larp-launcher.exe` (make it if it is missing) |

4. Start the game and get in a car.

Use only one of the two versions at a time.

**To remove it,** delete the `.asi` file. Your saves are never touched.

## Does it work with my runner?

You need the Xbox Series X version of the game, build **1.0.2.1**. On any other build the mod does
nothing.

| Runner | Status |
| --- | --- |
| Darner | Works. Version 0.3.0 was tested in game; later versions only change the start-up checks. |
| Vodka Continued 1.1.4 | Made to work, both Native and Legacy. Checked against its source code, not tested in game yet. |
| Larp More Better 0.9.1 | Made to work from 0.3.2. Checked against its source code, not tested in game yet. |
| VODKA (the original) | Should work the same way as Vodka Continued's Legacy mode. Not tested in game. |
| PengVIn | Does not work. PengVIn runs on Linux and this is a Windows mod. |

If nothing shows up, open `Speedometer\Speedometer.log` in the `mods` folder. It says why.

## Good to know

- Planes and helicopters keep the game's own altimeter, so the speed is not shown there.
- The ring is full at 120 mph.
- Off the road there is no speed limit, so there is no sign and the bar stays teal.

## Move it

The first run creates `Speedometer\Speedometer.ini` in the `mods` folder:

    [Speedometer]
    MarginRight=-1
    MarginBottom=-1

`-1` is the normal place. Any other number is a distance from the minimap's edge in the game's UI
units. Saving the file moves the speedometer while you play.

## How it works

The first time you drive, the mod adds three widgets of the game's own kinds to the minimap's frame:
a shape that the mod paints, and two texts that copy the font of the minimap's altimeter text. After
that it only shows, hides and updates them. The game's own widgets are not changed.

The speed limit is the one the game stores for the road you are on, rounded to 5 mph. Junctions have
no limit of their own, so the last one is kept for 3 seconds.

If the ring cannot be added or never appears, the mod writes "57 mph" into the idle altimeter text
instead. It hooks two functions, and refuses to start if any function it uses does not hold the code
it expects.

## Build it yourself

You need the Visual Studio 2022 Build Tools (C++) and CMake 3.28 or newer.

    powershell -ExecutionPolicy Bypass -File tools\build.ps1 -Config Release

The two `.asi` files end up in `build\Release`.

## Credits

The idea of using the idle altimeter text, the player-vehicle pointer and the velocity offsets come
from [nvianin/GTA-VI-Minimap-Speedometer](https://github.com/nvianin/GTA-VI-Minimap-Speedometer)
(MIT). See `THIRD_PARTY_NOTICES.txt`.

This is an unofficial fan project, not affiliated with Rockstar Games or Take-Two Interactive. It
contains no game files.
