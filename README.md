# FRUIT_NINJA_RP2350

Fruit Ninja game module for Waveshare RP2350-PiZero and GAME_ENGINE_RP2350.

## Game rules

- **Arcade only.** Classic and Zen modes are removed.
- Default round duration: 240 seconds; configurable from 60 to 1800 seconds.
- Slicing fruit increases score; combos award bonus points.
- Hitting a bomb removes 10 points. Score cannot become negative.
- Ticket quantity is calculated as integer `final_score / ticket_divider`.
- Default ticket divider: 5; configurable from 1 to 100.

## Paid start

After the launcher confirms that a credit is available, the game displays the Arcade attract screen.
Click START to begin. The selection remains open until START is clicked, so the player does not spend
another credit while waiting. The launcher spends the credit only after this confirmation.

Mouse movement and left-button slicing during gameplay continue to be provided by GAME_ENGINE_RP2350.

## Game settings and persistence

The existing launcher path **SETUP → GAME SETTINGS** forwards the settings event to the active game.
Fruit Ninja owns the settings screen and stores its configuration separately from other games:

- `0:/GAMES/FRUIT_NINJA.ini`
- `DurationSeconds=240`
- `TicketDivider=5`

The settings file is written with temporary-file verification and a backup/restore path. The engine
does not store Fruit Ninja's game-specific settings.

## Ticket dispenser contract

The game calculates the ticket quantity and calls the shared GAME_ENGINE ticket service.
The engine owns the GPIO driver, pulse counting, timeout/fault handling, motor stop, CONTINUE resume,
and payout completion.

- ENABLE: GP14
- PULSE: GP15
- CONTINUE: GP5

No ticket-dispenser GPIO driver is compiled into this game module.

## Platform contract

- RP2350 only; C++17.
- Logical resolution: 320x240 RGB565, rendered one scanline at a time.
- The engine owns DVI, USB host, microSD, audio output, package loading, and the shared ticket dispenser.
- This module exports `game_engine::fruit_ninja_native_game()`.
- GPKG is assets-only. Sprite IDs 1001–1004 are apple, orange, watermelon, and bomb;
  each source sprite is 64x64 RGB565 with magenta (0xF81F) transparency.
- `bind_assets()` validates the source sprites, downsamples them to a 48x48 RGB565 cache,
  and completes loading before DVI scanout. This saves 14 KiB of SRAM without changing the GPKG asset format.

## Build integration

A compile-only check can be run from this repository with:

```powershell
cmake -S . -B build -DGAME_ENGINE_ROOT=D:/GAME_ENGINE_RP2350
cmake --build build --config Release
```

The parent project sets `GAME_ENGINE_ROOT` and adds this repository with FetchContent.
It pins a reviewed commit SHA and links either `fruit_ninja_rp2350` or
`fruit_ninja_rp2350_usb_host`.

Full RP2350 firmware compilation and physical validation of game settings, mouse slicing,
ticket payout, and dispenser fault recovery remain required.
