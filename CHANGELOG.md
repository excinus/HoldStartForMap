# Changelog

## 1.0.1 - 2026-12-30

- Fixed: holding Start did nothing on Tequila Native, with `cannot read the controller through GameInput` in `vise.log`.
  Tequila Native leaves `GameInput.dll` out of the game's import table; the plugin now finds the original import slot.
- Fixed the same problem for runners that provide GameInput from `larp_hal.dll`, such as Larp More Better 0.9.1.
- Added XInput as a fallback for Xbox controllers.
- The controller is connected when the game starts, so the first press already counts on every runner.
- `vise.log` now says how the controller was found, or why it was not.

## 1.0.0 - 2026-12-26

- First release.
