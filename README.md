
<img width="2559" height="1439" alt="image" src="https://github.com/user-attachments/assets/7938ea3c-9ab5-4b21-be6b-bf0b5957a9af" />


# GTA 6 Speedometer

A speed ring in **mph** or **km/h** in the bottom right corner of the minimap while you drive. The bar turns pink
when you go over the road's speed limit.

> **This mod is vibecoded.** The code was made with AI (Claude). I test it in my own game, but not on every
> runner and setup, so expect a bug here and there. Use it at your own risk, and please
> [open an issue](../../issues) if something looks wrong.

There are five versions. Pick one:

| Download | Units | Speed limit sign | Settings app on the in-game phone |
| --- | --- | --- | --- |
| `SpeedometerPhoneApp.zip` | mph or km/h, you switch | yes, you can turn it off | yes |
| `SpeedometerMphLimit.zip` | mph | yes | no |
| `SpeedometerMph.zip` | mph | no | no |
| `SpeedometerKmhLimit.zip` | km/h | yes | no |
| `SpeedometerKmh.zip` | km/h | no | no |

These downloads are for Windows. On Linux, **only the version with the phone app is supported**, and you build it
yourself: see [Linux with PengVIn](#linux-with-pengvin).

The speed limit sign slides out when you are within 5 mph (8 km/h) of the limit or over it. You can also keep it
out all the time or turn it off.

## Install

### Windows

1. Close the game.
2. Download one of the five zips from the [latest release](../../releases/latest) and open it.
3. Copy the `.asi` file into your runner's `mods` folder:

   | Runner | Folder |
   | --- | --- |
   | Darner | `%LOCALAPPDATA%\darner\mods` |
   | Vodka Continued | in the launcher: **Mods > Folders > Open folder** |
   | Larp More Better | the `mods` folder next to `larp-launcher.exe` (make it if it is missing) |

4. Start the game and get in a car.

Use only one version at a time. When you change to another version, delete the old `.asi` file first. If two are
installed, only one of them works.

**To remove a Windows version,** delete the `.asi` file. Your saves are never touched.

### Linux with PengVIn

**Only the version with the phone app supports Linux.** The other four versions are for Windows only.

PengVIn uses a separate native package instead of the Windows `.asi` files. Build it with
`tools/build-linux.sh`, then copy the generated `build-linux/speedometer/` folder into the mods directory configured
in PengVIn. Enable **Speedometer** in the launcher. On Linux, settings are available in PengVIn's Mods menu and
through the in-game phone app.

Linux support requires PengVIn mod ABI 1.6 or newer. It currently uses the phone-app edition with mph/km/h switching,
the road-limit sign, and PengVIn settings. The native Linux package is tested against GTA VI build 1.0.2.1.
To remove it, disable Speedometer in PengVIn and delete its `speedometer/` folder from the configured mods directory.

## Does it work with my runner?

You need the Xbox Series X version of the game, build **1.0.2.1**. On any other build the mod does
nothing.

| Runner | Status |
| --- | --- |
| Darner | Works. The version with the phone app (0.6.0) was tested in game. The other four are the same speedometer without the app; the km/h ones and the ones without the sign were not tested in game as separate files yet. |
| Vodka Continued 1.1.4 | Made to work, both Native and Legacy. Checked against its source code, not tested in game yet. |
| Larp More Better 0.9.1 | Made to work from 0.3.2. Checked against its source code, not tested in game yet. |
| VODKA (the original) | Should work the same way as Vodka Continued's Legacy mode. Not tested in game. |
| PengVIn | Works, but only the version with the phone app. Linux native-mod port included and tested in game (speedometer, limit sign and phone settings). Requires the PengVIn mod ABI 1.6 or newer. |

If nothing shows up, check `Speedometer\Speedometer.log` (Windows) or `mods/.pengvin/logs/speedometer.log` (PengVIn). It says why.

## Good to know

- Planes and helicopters keep the game's own altimeter, so the speed is not shown there.
- The ring is full at 120 mph (193 km/h).
- Off the road there is no speed limit, so there is no sign and the bar stays teal.

## Settings

### On the in-game phone

Available in `SpeedometerPhone` on Windows and in the Linux PengVIn package. Open your phone and go to the last app,
**Speedometer**, after Settings. You can change the units, when the speed limit sign shows, the simplified
speedometer and how often the speed updates. Changes work at once and are saved.

Use the arrows or the d-pad to move, Space, Enter, left click or A to choose, and Backspace, Esc, right click or B to
go back. The battery warning is only for show: the mod does not touch your phone's battery.

If the app cannot be added, the speedometer still works and the log says why.

### In a file (every Windows version)

The first run creates `Speedometer\Speedometer.ini` in the `mods` folder. Saving the file changes the
speedometer while you play. The Linux PengVIn build exposes the two number-size settings in its host
configuration panel instead.

| Setting | Values | What it does |
| --- | --- | --- |
| `Units` | `mph` (normal), `kmh` | Changes the speed and the limit sign. Limits are converted exactly, so 70 mph shows as 113. Only in `SpeedometerPhone`; the other versions keep their own units. |
| `LimitPopup` | `dynamic` (normal), `always`, `off` | `dynamic` slides the speed limit sign out near or over the limit, `always` keeps it out whenever the road has a limit, `off` never shows it. The bar turns pink over the limit either way. `1` and `0` from older versions still work, as `dynamic` and `off`. Only in the versions with the sign. |
| `Simple` | `0` (normal), `1` | `1` shows only the speed as text, like "57 mph", without the ring and the sign. |
| `UpdateRate` | `instant` (normal), `1s`, `2s` | How often the speed changes. |
| `MarginRight`, `MarginBottom` | `-1` (normal), `0` to `4000` | Distance from the minimap's edge in the game's UI units. |
| `NumberPoints` | `40` (normal), `8` to `100` | Font size for one- and two-digit speeds, in UI points. |
| `WideNumberPoints` | `32` (normal), `8` to `100` | Font size for three-digit speeds, in UI points. |

If you already have the file from an older version, the new settings are added to it and yours are kept.

## How it works

The first time you drive, the mod adds three widgets of the game's own kinds to the minimap's frame:
a shape that the mod paints, and two texts that copy the font of the minimap's altimeter text. After
that it only shows, hides and updates them. The game's own widgets are not changed.

The speed limit is the one the game stores for the road you are on. In mph it is rounded to the nearest 5. Junctions have
no limit of their own, so the last one is kept for 3 seconds.

If the ring cannot be added or never appears, the mod writes "57 mph" into the idle altimeter text
instead. It hooks two functions for the speedometer and, in `SpeedometerPhone`, seven for the phone app, and refuses to start if any function it uses does not hold the code
it expects.

## Build it yourself

### Windows

You need the Visual Studio 2022 Build Tools (C++) and CMake 3.28 or newer.

    powershell -ExecutionPolicy Bypass -File tools\build.ps1 -Config Release

The five `.asi` files end up in `build\Release`. `tools\package.ps1` packs them into zips in `dist`.

### Linux (PengVIn)

You need GCC 13 or newer. The PengVIn mod API header is vendored under `third_party/pengvin-mod/`.

    sh tools/build-linux.sh

The package is written to `build-linux/speedometer/`.

## Credits

The idea of using the idle altimeter text, the player-vehicle pointer and the velocity offsets come
from [nvianin/GTA-VI-Minimap-Speedometer](https://github.com/nvianin/GTA-VI-Minimap-Speedometer)
(MIT). How an app is added to the phone comes from
[ViceHook](https://github.com/0x000NULL/vicehook) and [VISE](https://github.com/letilav0/VISE) (both MIT). The phone
app's letters are from [Liberation Sans](https://github.com/liberationfonts/liberation-fonts) (SIL OFL 1.1). See
`THIRD_PARTY_NOTICES.txt`.

This is an unofficial fan project, not affiliated with Rockstar Games or Take-Two Interactive. It
contains no game files.
