# FRUIT_NINJA_RP2350

Fruit Ninja game module for Waveshare RP2350-PiZero and GAME_ENGINE_RP2350.

## Game rules

- **Classic:** 60 seconds. Three missed fruits end the round. Hitting a bomb ends the round.
- **Arcade:** 60 seconds. Combos award bonus points. Hitting a bomb removes 10 points.
- **Zen:** No timer, bombs, or missed-fruit penalty.

## Paid mode selection

After the launcher confirms that a credit is available, the game displays a mode-selection screen.
Click CLASSIC, ARCADE, or ZEN to choose a mode, then click START. The selection remains open
until START is clicked, so the player can change modes without spending another credit.
The launcher spends the credit only after this confirmation.

GP26/GP27 are not used for mode selection. Mouse movement and left-button slicing during
gameplay continue to be provided by GAME_ENGINE_RP2350.

## Platform contract

- RP2350 only; C++17.
- Logical resolution: 320x240 RGB565, rendered one scanline at a time.
- The engine owns DVI, USB host, microSD, audio output, and package loading.
- This module exports `game_engine::fruit_ninja_native_game()`.
- GPKG is assets-only. Sprite IDs 1001–1004 are apple, orange, watermelon, and bomb;
  each source sprite is 64x64 RGB565 with magenta (0xF81F) transparency.
- `bind_assets()` validates the source sprites, downsamples them to a 48x48 RGB565 cache, and completes loading before DVI scanout. This saves 14 KiB of SRAM without changing the GPKG asset format.
- Paid demo selection uses the optional `NativeGameApi::demo_mouse_input` callback.

## Build integration

A compile-only check can be run from this repository with:

```powershell
cmake -S . -B build -DGAME_ENGINE_ROOT=D:/GAME_ENGINE_RP2350
cmake --build build --config Release
```

The parent project sets `GAME_ENGINE_ROOT` and adds this repository with FetchContent.
It pins a reviewed commit SHA and links either `fruit_ninja_rp2350` or
`fruit_ninja_rp2350_usb_host`.

The module still requires full RP2350 build and physical validation of the paid-credit,
mouse-selection, and gameplay flows.
