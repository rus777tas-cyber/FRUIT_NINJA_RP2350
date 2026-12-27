# FRUIT_NINJA_RP2350

Fruit Ninja game module for Waveshare RP2350-PiZero and GAME_ENGINE_RP2350.

## Target

- RP2350 only
- C11 / C++17 and CMake
- 320x240 logical RGB565 rendering through the engine scanline API
- USB mouse input supplied by GAME_ENGINE_RP2350
- Audio output supplied by GAME_ENGINE_RP2350 (PCM5102A I2S DAC)
- Game resources delivered in an assets-only `.gpkg` package

## Integration

This repository contains game code only. The parent GAME_ENGINE_RP2350 project owns
Pico SDK initialization, DVI, USB host, microSD access, audio output, and package
loading. The engine pins this repository to a reviewed commit with FetchContent.

The public integration point is `game_engine::fruit_ninja_native_game()`, which
returns the engine's `NativeGameApi`.

## Development status

Initial repository scaffold. Runtime implementation and package asset manifest are
being developed against the current GAME_ENGINE_RP2350 NativeGameApi.
