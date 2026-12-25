# Agent memory

This directory (`agent/`) is the agent-owned working area. It is not the
official documentation; `docs/` holds maintained subsystem docs, and the
root `INSTALL.md`/`USAGE.md` are human-owned.

## Persistence convention

- `agent/INSTALL.md` and `agent/USAGE.md`: drafts kept in sync with the
  current implementation; humans copy relevant parts into the official files.
- `agent/MEMORY.md`: this file. Running notes, decisions, open tasks and
  design ideas that should survive across sessions. Update it when a new
  longer-lived decision or pending task appears instead of relying on `tmp/`.

## Current notes / open items

- Cartridge (`src/nes/cartridge_nes.cpp`, `CartridgeNes`) implements the common
  `Cartridge` interface; more mappers are planned.
- New emulators, menus and extras are planned. Main window menubar,
  Settings window and Tools window exist in Designer-compatible
  `ui/mainwindow.ui`, `ui/settingswindow.ui` and `ui/toolswindow.ui`;
  Audio/Input/Options remain TODO. Tools contains the Atari-only debugger
  (NES debugger TODO); Reset resets NES or Atari.
- Removed stale references to `tmp/task*` from `docs/`.
- Keep `agent/INSTALL.md` / `agent/USAGE.md` updated as the feature set grows.
- NES palettes are hardcoded in `src/nes/nes_palette.cpp` (pally MIT-0 data:
  2C02G U NTSC, 2C07 PAL, 8 emphasis sets each); see `docs/palette.md`.
- NES-specific core sources/headers live in `src/nes/` and `include/nes/`;
  `hardware`, `masterclock`, `bus`, `cartridge` and `emulator` remain common
  at `src/`/`include/`.
- Frontend `MainWindow` uses common `Emulator` interface; `NesSystem` owns all
  NES components, wiring, region switching, IRQ combining and clock rates.
  Command-line arguments are ignored; region is set from Settings > Video.
- Tests split: `test_cartridge` covers cartridge/mappers, `test_misc` covers
  controller/bus/PPU-CHR integration.
- Atari 2600 backend added under `src/atari2600/` and `include/atari2600/`:
  `Cpu6507`, `Tia`, `Riot6532`, `AtariBus`, `CartridgeAtari`,
  `AtariSystem`, hardcoded TIA palettes; `Select Console` switches between
  NES and Atari 2600; `test_atari2600` added; see `docs/atari2600.md`.
  Current Atari mappers: 2K, 4K, F8, F6, F4, FA, F0, FE, 3F, E0, E7.
  Open items: FE/E0/E7 auto-detection heuristics, exact TIA
  timing/horizontal position quirks, HMOVE outside HBlank, TIA audio pattern
  details, paddle UI input, hardcoded palette choice, RIOT IRQ enable output
  not modeled (6507 has no IRQ pin), and RIOT timer read/underflow
  cycle-coincidence race not modeled. River Raid boots/renders and is
  playable enough on this branch.
