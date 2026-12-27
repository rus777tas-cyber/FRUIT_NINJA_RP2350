# FRUIT_NINJA_RP2350

Fruit Ninja game module for Waveshare RP2350-PiZero and GAME_ENGINE_RP2350.

## Game rules (v1)

- **Classic:** 60 seconds. Three missed fruits end the round. Hitting a bomb ends the round.
- **Arcade:** 60 seconds. Combos award bonus points. Hitting a bomb removes 10 points.
- **Zen:** 90 seconds. No bombs and no missed-fruit penalty.

During DEMO, the engine's UP/DOWN button events select the mode (the HUD shows C/A/Z). USB mouse movement and left-button slicing are supplied by GAME_ENGINE_RP2350.

## Platform contract

- RP2350 only; C++17.
- Logical resolution: 320x240 RGB565, rendered one scanline at a time.
- The engine owns DVI, USB host, microSD, audio output, and package loading.
- This module exports `game_engine::fruit_ninja_native_game()`.
- GPKG is assets-only. Sprite IDs 1001–1004 are apple, orange, watermelon, and bomb;
  each sprite is 32x32 RGB565 with magenta (0xF81F) transparency.
- `bind_assets()` validates the complete sprite set and caches it in SRAM before DEMO.

## Build integration

A compile-only check can be run from this repository with:

```powershell
cmake -S . -B build -DGAME_ENGINE_ROOT=D:/GAME_ENGINE_RP2350
cmake --build build --config Release
```

The parent project sets `GAME_ENGINE_ROOT` and adds this repository with FetchContent.
It pins a reviewed commit SHA and links either `fruit_ninja_rp2350` or
`fruit_ninja_rp2350_usb_host`.

This is the initial gameplay implementation. Audio assets, polished sprite art,
automated tests, and engine registry integration are subsequent tasks.
