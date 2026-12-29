# FRUIT_NINJA_RP2350

Fruit Ninja game module for Waveshare RP2350-PiZero and GAME_ENGINE_RP2350.

## Arcade rules

- One game mode: **Arcade**. Classic and Zen are not part of this game.
- Round duration: **60 seconds**.
- Fruit slices award points; consecutive slices within the combo window award bonus points.
- Slicing a bomb subtracts **10 points**. The round continues.
- DEMO has no mode selection. UP/DOWN events are ignored by this module.

USB mouse movement and left-button slicing are supplied by GAME_ENGINE_RP2350.

## Platform contract

- RP2350 only; C++17.
- Logical resolution: 320x240 RGB565, rendered one scanline at a time.
- The engine owns DVI, USB host, microSD, audio output, and package loading.
- This module exports `game_engine::fruit_ninja_native_game()`.
- GPKG is assets-only. Sprite IDs 1001–1004 are apple, orange, watermelon, and bomb;
  each sprite is 64x64 RGB565 with magenta (0xF81F) transparency.
- Sprite ID 1005 is a 160x120 RGB565 title screen, doubled to 320x240 and shown only while waiting in DEMO.
- `bind_assets()` validates the complete sprite set and caches it in SRAM before DEMO.
- Runtime effects use fixed-size arrays; no heap allocation or full-screen framebuffer is used.

## Build integration

A compile-only check can be run from this repository with:

```powershell
cmake -S . -B build -DGAME_ENGINE_ROOT=D:/GAME_ENGINE_RP2350
cmake --build build --config Release
```

The parent project sets `GAME_ENGINE_ROOT` and adds this repository with FetchContent.
It pins a reviewed commit SHA and links either `fruit_ninja_rp2350` or
`fruit_ninja_rp2350_usb_host`.

## Artwork and package generation

The source artwork is `assets/fruit_ninja_sprites.png`: a 2x2 sheet of 32x32 pixel-art sprites
(apple, orange, watermelon, bomb) on the required magenta transparency key.
The waiting-screen artwork is stored as a base64-encoded PNG at `assets/fruit_ninja_title.png.b64`, exactly 160x120 pixels. It contains no credits, timer, or card prompt; those remain owned by the shell.

Build the native asset-only package with Python and Pillow:

```powershell
python -m pip install Pillow
python tools/build_gpkg.py --sheet assets/fruit_ninja_sprites.png --title assets/fruit_ninja_title.png.b64 --output FRUIT_NINJA.gpkg
```

The generated GPKG contains sprite IDs 1001–1004 in RGB565, 64x64, nearest-neighbor upscaled from the source sheet, with transparency
color `0xF81F`, plus the opaque 160x120 title-screen image as sprite ID 1005. The native game caches it in a 38,400-byte RGB565 buffer and draws it only during DEMO. It uses the native game ID and metadata expected by the shell.

The renderer exposes fruit-specific cut surfaces, a brighter orchard backdrop, and a fixed
Arcade HUD. Runtime drawing remains scanline-based with fixed-size arrays.
