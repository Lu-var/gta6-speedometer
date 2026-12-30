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

VISE puts a jump over the first five bytes of the natives "field changed" (`0x044CC9A0`), "register object" and "next
event" (`0x044CCBA0`), and leaves the rest of the code as it was. A hook on top of that jump keeps both working, so the
phone part accepts exactly that. VISE also checks the bytes of `0x01517F10`, `0x007CD470` and `0x01B96760` when it
starts, so with `vise_core.dll` loaded the phone part waits until VISE has its hooks. Anything else unexpected must turn
off the phone part only, never the speedometer. The ini file stays as the other way to change every setting.

VISE's log from a real start confirms the home object: list fields at `+0x28` and `+0x30` from its first field.

## First in-game test (2026-12-29, Darner with VISE 1.2.1)

The hooks installed next to VISE's, focus and select events arrived (14 tiles, Settings last at index 13), nothing
crashed, and no tile was added: the test never recognised the app list. Two assumptions taken from ViceHook look wrong
here. This is from VISE's log and source; the second test build logs what is really there.

- The list is not always a new object. The home object stays at one address and the game clears and refills its list, so
  the list can be old. A pointer to a new object stored in an old one needs its card set (`0x0ABCE1E8`, `0x0ABCE1F8`).
- The word at `+8` of the list's data is its length, which is just the number of tiles (14). The room (16) is at `+0xC`.
  The length has to grow with the count.

The script reports each tile it adds with the native `0x044CC7C0` (hash `0xBDA2D65CB47B15BE`), argument: the address of
the list field. VISE does not hook it.

## Second in-game test (2026-12-29, Darner with VISE 1.2.1, keyboard)

- The tile works. The appended native reported the list at `+0x28`; it was young this time, length 16, room 16, 14 tiles.
  The home object was old. Tile 15 was added, took the focus (index 14) and was opened several times, also after another
  app had been opened and closed. The phone was opened once.
- The test shape was not added, so whether our widgets show on the phone is still open. The test wanted a phone text with
  a font at `+0x1A8` to copy. The game's text code (`0x022B8990`) reads 0 there as its default font `0x0A971D5E`, and a
  point size of -1 as 36, so a text without a font is fine.
- `_enableInputs` = 0 stops select and back, but not the arrows: the focus still moved between tiles. So holding the home
  screen still needs more, for example hiding the home screen's widget while ours is up (untested).
- `GetAsyncKeyState` sees the arrows, Space and Esc while the phone is open. No controller was connected to test.
- Events are sent from changing threads (14440, 6988), focus was first reported on 10144: UI work moves between threads,
  so code here must not expect one fixed UI thread.
- The tree, from the top: `06310BD0` (name C44A10D7, 512x1024) > `0619F590` (A84317F8, overlay, 3 children) >
  `06310470` (6C263A04, the home screen and everything in it) and two empty screens of class `0631A9A0`. Our panel belongs
  in A84317F8, beside 6C263A04. The home screen inside is laid out at 864x1536 and scaled to 512x1024.

The third test touches widgets only in `0x00CAC2C0`, a UI manager's update that runs once a frame (VISE changes UI pages
there too). The lock `0x0AAD44E0` is the scripts' own, used by thousands of natives; it is not known to guard widgets.

## Third in-game test (2026-12-29, same setup)

- Our own shapes and texts do show on the phone. Route A works.
- Hiding the home screen's parts also stops the arrows: no tile took the focus while they were hidden. Shown again, the
  home screen worked as before. Together with `_enableInputs` = 0 that holds the home screen completely.
- Closing and reopening the phone, and a controller, are still untested.

## The app (0.5.0, confirmed in game on Darner 2026-12-29)

- `phone_app` holds the menu's rules, `app_drawing` paints it, `phone_screen` owns the widgets, `phone_keys` reads the
  buttons (`dualsense` those of a DualSense, as a HID device, because XInput does not see it), `phone.cpp` has
  the hooks and connects them to the settings.
- The app is eight shape widgets of 864x1536 in the panel `868F11DD`: the background under the dock `EE381AE0`, the rest
  over it. The dock's parts are hidden while it is open, except the status bar `9B251AB2`.
- All letters are painted shapes, because a game text takes its colour from a palette, by name. No game text is made.
- Each shape has its own copy of the shape class table. Its first entry, the destructor, tells the mod exactly when the
  game deletes the widget, so nothing is touched after that.
- The icon is a shape in the tile's own content `36D4C0D8`. The name under the tiles is written into the game's label
  `0D970E0D` > `AAFEF3FD` while our tile has the focus, as the game has no text for our app.

## The order it was built in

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
