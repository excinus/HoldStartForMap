# HoldStartForMap

![Hold Start for Map: hold Start or Options](docs/banner.jpg)

A GTA VI mod for controller players. Hold **Start / Options** to open the map directly, as in Red Dead Redemption 2.
Tap it for the pause menu as usual.

It is handy if you set Back / Touchpad to change the camera view instead of opening the map.

**[Download the latest version](https://github.com/excinus/HoldStartForMap/releases/latest)**

- Works with Xbox, DualSense and DualShock controllers
- Adjustable hold time, applied while the game runs
- Uses game natives only: no hooks and no changes to game files

## Requirements

- GTA VI build 1.0.2.1 on a PC runner (see [Runners](#runners))
- [VISE](https://github.com/letilav0/VISE), the script extender that loads the mod

## Install

1. Install VISE in your runner, if it is not there already.
2. Download the zip from the [releases page](https://github.com/excinus/HoldStartForMap/releases/latest).
3. Copy `HoldStartForMap.asi` and `HoldStartForMap.ini` from the zip's `plugins` folder into the runner's `plugins` folder.
4. Start the game and hold Start / Options.

Use `plugins`, not `mods`: VISE has to load the file. To uninstall, delete both files.

## Settings

Edit `HoldStartForMap.ini` and save. Changes apply within about two seconds, with no restart.

| Key | Default | Meaning |
| --- | --- | --- |
| `enabled` | `1` | `0` gives Start its original behaviour |
| `hold_ms` | `500` | How long to hold, from 150 to 3000 ms |
| `keyboard` | `0` | `1` makes holding Esc open the map too |

The default of 500 ms is close to RDR2, estimated by counting frames in a gameplay clip.

## Runners

| Runner | Status |
| --- | --- |
| Vodka Continued 1.0.2 | Tested in game |
| Tequila Native 0.8.2 | Tested in game. Needs v1.0.1 or later |
| Larp More Better 0.9.1 | Not tested in game yet. Needs v1.0.1 or later |
| Tequila Classic, LARP, LarpCity, ReVIctory, Vesper | Not tested. Should work with game build 1.0.2.1 and VISE |

VISE's native Linux `.so` runtime is not supported.

## Good to know

- A tap opens the pause menu when you *release* the button, because the mod has to wait to tell a tap from a hold.
- Start is left alone in cutscenes, on black screens and while a VISE menu is open.
- If the controller cannot be read, Start keeps its original behaviour.

## Troubleshooting

**Holding Start does nothing.** Open `vise.log` and look for lines starting with `[HoldStartForMap]`.

- No such lines: VISE did not load the mod. Check that VISE is installed and that the `.asi` is in `plugins`.
- `controller: GameInput from ...`: the controller was found. Another mod that uses Start may be in the way.
- `cannot read the controller through GameInput`: update to v1.0.1 or later.
- `cannot read the controller (GameInput: ...)`: v1.0.1 could not reach your controller. Please report it.

Still stuck? [Open an issue](https://github.com/excinus/HoldStartForMap/issues) with those lines, your runner and its
version. Check the log for personal details, such as your Windows user name in folder paths, before you post it.

## How it works

The game opens the pause menu the moment Start goes down. When its `INPUT_FRONTEND_PAUSE` action reads pressed, the mod
disables that action until the button is released, and reads the button itself from the game's own GameInput device
(or XInput if there is none). It then calls `UIAPPS::_PUSH_UI_NAVIGATION` with `joaat("Map")` after a hold, or
`joaat("pause_menu")` after a tap.

## Build from source

You need CMake 3.24+, Ninja and a C++20 compiler for x64. Releases are built with MinGW-w64 GCC 15.

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build
```

The result is `build/HoldStartForMap.asi`. It creates its `.ini` the first time it runs.

## Credits

Made by excinus. See the [changelog](CHANGELOG.md) for what changed in each version.

`third_party/vise` holds headers from [VISE](https://github.com/letilav0/VISE) by letilav0, under the
[MIT licence](third_party/vise/LICENSE).

This is an unofficial fan project, not affiliated with Rockstar Games or Take-Two Interactive.
