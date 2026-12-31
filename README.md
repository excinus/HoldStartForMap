# HoldStartForMap

By excinus · v1.0.1

Hold **Start / Options** to open the map directly, as in Red Dead Redemption 2. Tap it for the pause menu as usual.
The default hold time, 500 ms, matches what a frame count of an RDR2 clip suggests. Made for controller players who set Back / Touchpad to change the camera view instead of opening the map.

Tested with GTA VI build 1.0.2.1, VISE 0.9.10 and Vodka Continued 1.0.2.

## Install

Copy `HoldStartForMap.asi` and `HoldStartForMap.ini` into the runner's `plugins` folder and start the game.
It needs VISE. The `mods` folder will not work: the plugin has to be loaded by VISE.
To uninstall, delete both files.

## Settings

`HoldStartForMap.ini`; changes apply within about two seconds while the game runs.

| Key | Default | Meaning |
| --- | --- | --- |
| `enabled` | `1` | `0` gives Start its original behaviour |
| `hold_ms` | `500` | How long to hold, 150 to 3000 ms |
| `keyboard` | `0` | `1` makes holding Esc open the map too |

## Good to know

- A tap opens the pause menu when you *release* the button, since the plugin has to wait to tell a tap from a hold.
- Start is left alone in cutscenes, on black screens and while a VISE menu is open.
- If the controller cannot be read, Start keeps its original behaviour and `vise.log` says so.

## Other runners

| Runner | State |
| --- | --- |
| Vodka Continued | Tested in game |
| Tequila Native 0.8.2 | Tested in game with v1.0.1; v1.0.0 does not work there |
| Larp More Better 0.9.1+ | Fixed in v1.0.1; the controller lookup passes on its game file, not yet tested in game |
| Tequila Classic, LARP, LarpCity, ReVIctory, Vesper and others | Not tested; should work with game build 1.0.2.1 and VISE |

`vise.log` shows how the controller was found, for example `controller: GameInput from the game's import table`. If
holding Start does nothing, include the `[HoldStartForMap]` lines from that file in your report. It will not run without
VISE, and VISE's native Linux `.so` runtime is not supported.

## How it works

When the game's `INPUT_FRONTEND_PAUSE` action reads pressed, the plugin disables it until the button is released and
reads the button from the game's own GameInput device, which covers Xbox, DualSense and DualShock pads. XInput stands in
for it with Xbox pads if there is none. It then calls
`UIAPPS::_PUSH_UI_NAVIGATION` with `joaat("Map")` or `joaat("pause_menu")`. Natives only: no hooks, no game offsets.

## Build

CMake 3.24+ and a C++20 compiler for x64 (built with MinGW-w64 GCC 15):

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build
```

`third_party/vise` holds headers from [VISE](https://github.com/letilav0/VISE) (MIT, licence included).
