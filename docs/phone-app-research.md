# Phone app: how the game's phone works, and the route for this mod

2026-12-29. GTA VI Xbox Series build 1.0.2.1. Research only: no mod code was written and nothing was run in the game.

Each finding is marked:

- **exe**: read in a decompile (or the bytes) of `game_scarlett_master.exe` on disk
- **published**: stated by another project, not repeated here
- **inferred**: our conclusion, needs an in-game test

Addresses are RVAs.

## Short answer

- A real tile on the home screen is possible without changing game files. ViceHook does it on this build (published).
- The game will not name or open an app it does not know. The mod has to supply the name, the screen and the input.
- Recommended for the screen: build it from the game's own UI widgets, as the ring on the minimap already is.
  Whether widgets added to the phone's tree show on the phone is the main thing to test first.
- Fallback: draw on the phone's picture through Direct3D 12, as ViceHook does. Known to work, but much more code.

## The home screen

The phone is run by a game script (`cellphone`). Each time it opens, the script fills a list of tiles and the UI shows it.

| What | Where | Source |
|---|---|---|
| Home object registered with the UI | `0x044CCEE0` | exe (function), published (role) |
| "This field changed" notice | `0x044CC9A0`, calls `0x01517F10` | exe (function), published (role) |
| List cleared, start of a fill | `0x044CC860`, calls `0x05A74BB0` | exe (function), published (role) |
| Make a script object | `0x007CD470` | exe (function), published (role) |
| Store into a script array | `0x03DFDBB0` | exe (bytes look like a function start; Ghidra has no function there) |
| Lock the first three take | `0x0AAD44E0` | exe |
| App list in the home object | `+0x28` (`+0x30` seen on one runner) | published |
| Tile: app id, label, icon key, flags | `+0x0`, `+0x4`, `+0x8`, `+0x10` | published |

To add a tile: wait for the fill to finish, make a tile and its wrapper of the same types as the last stock tile, append
them, then send the notice again. The objects live in the script's garbage-collected memory, so a write is only safe if
no collection ran in between. ViceHook checks the collection count before each write and gives up if it changed.

The two projects disagree on the number of stock tiles (ViceHook 10, VISE 14, in an array with room for 16), so the
code must read the count and room, and grow the array or skip the tile when it is full.

## Focus, open and back

- When a tile gets focus, `0x0233A700` sends event `0x984750E7` (`ITEM_FOCUSED`) with the tile's app id. (exe)
- Choosing a tile sends `0xB841988C` (`ITEM_SELECTED`); parameter `0xE15DE0A1` is "open the focused app". (event: exe,
  parameter: published)
- The script reads these through `0x044D1130`. (exe for the function) VISE hides the event from the script there when
  the tile is its own, so the game does nothing and the mod takes over. (published)
- `EXIT` closes the whole phone. After an `ACCEPT` that the script does not expect, no app opens until a restart.
  (published) The mod must never send either.

## Showing our own screen

| Route | For | Against |
|---|---|---|
| **A. The game's widgets** | Reuses the shape and text code of the ring. No graphics hooks. Follows the phone as it moves. | Not tried by anyone we found. |
| B. Draw with Direct3D 12 | Works in ViceHook on this build. | Three graphics hooks, own text and shapes. Runners replace the graphics layer, so more can break. |
| C. Borrow a stock app's screen | The game does navigation and Back. | Stock rows and layout, so not the draft. Risk of touching real settings. |
| D. Change the game's UI files | Native look. | Needs a separate mod loader and files built from each player's own game. |

Why A looks possible:

- The tile grid's class (`0x0631B7F0`) shares most of its functions, including the shared draw function `0x00591980`,
  with the containers the ring sits in. (exe)
- `0x0233A700` holds the way in: event object `+0x30`, then `+0x10`, is the focused tile's widget. Its parent is at
  `+0x70`, the same field the minimap code uses. Climbing it should reach the top of the phone's tree. (first part exe,
  last part inferred)
- The phone's screens are ordinary UI layouts drawn into a 512 x 1024 picture. (published) Widgets added to that tree
  should be drawn there too. (inferred)

## Still open: only the game can answer these

1. Do widgets added to the phone's tree show, in front of the tiles and clipped to the screen?
2. Does setting `enableInputs` (home object `+0x40`) to false stop the tiles moving behind our screen? If not, the
   direction input has to be held back elsewhere.
3. Where to read up, down, left, right, A and B while our screen is open, for both pad and keyboard, on Darner.
4. Does the tile appear on Darner? The published test was on VODKA.
5. Icon: the game's grey placeholder (`0x7F76BAFA77B67264`) works for a first version (published). Our own picture needs
   a texture the UI can find.

## With VISE or ViceHook installed

They hook some of the same functions. This mod checks the first bytes of a function before it hooks, so a function they
hooked first would look wrong and the phone part would not start. That must turn off the phone part only, never the
speedometer. The ini file stays as the other way to change every setting.

## Suggested order

1. The four settings in `Speedometer.ini` and the code behind them. No phone needed, unit-testable.
2. A small test build: tile, focus and one test widget on the phone. Answers 1, 2 and 4 in one game start.
3. The screen from the draft, with input and the battery warning. By route A, or by B if the test widget does not show.
4. Own icon, then a release that replaces the two downloads.

## Sources

- [ViceHook](https://github.com/0x000NULL/vicehook) (MIT), read at `13d50bc`: `src/flow.cpp`, `examples/phone-app`,
  `docs/research/phone-screen.md`
- [VISE](https://github.com/letilav0/VISE) (MIT), read at `e67b58c`: `docs/ui/phone.md`,
  `docs/re-deep/phone-3d-apps-1.0.2.1.md`, `docs/re-deep/ui-widget-trees-1.0.2.1.md`
- [GTA6-Local-Radio-Mod](https://github.com/hech765/GTA6-Local-Radio-Mod) (MIT): no phone code. Its text lookup and icon
  patterns are useful for the label and the icon.

Code or offsets taken from these need a line in `THIRD_PARTY_NOTICES.txt`.
