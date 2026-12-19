# Cartridge, controllers and Qt6 frontend

## NROM (mapper 0) cartridge

`Cartridge` in `include/cartridge.hpp` and `src/cartridge.cpp` implements a
CPU `Bus` for the cartridge address space and exposes a `PpuBus` adapter for
pattern/CHR memory. It loads iNES files with `loadFile()` or in-memory iNES
images with `loadData()`.

Supported mapper-0 behaviour:

- 16 KiB PRG-ROM (NROM-128): mirrored at `$8000-$BFFF` and `$C000-$FFFF`.
- 32 KiB PRG-ROM (NROM-256): first 16 KiB at `$8000-$BFFF`, last 16 KiB at
  `$C000-$FFFF`; larger images use the first and last 16 KiB windows.
- 8 KiB PRG-RAM at `$6000-$7FFF`, including a 512-byte trainer loaded at
  `$7000-$71FF` when the iNES trainer flag is set.
- 8 KiB CHR-ROM when the header declares CHR units, or internal 8 KiB
  CHR-RAM when CHR units is zero.
- Nametable mirroring from iNES flags 6 bit 0: 0 selects vertical
  arrangement (`PPU_MIRROR_VERTICAL`), 1 selects horizontal arrangement
  (`PPU_MIRROR_HORIZONTAL`).
- Header validation rejects missing `NES\x1A` magic, unsupported mappers
  (including NES 2.0 extended mapper bits), missing PRG-ROM and truncated
  files. `getError()` reports the reason.

Writes to PRG-ROM and CHR-ROM are ignored; PRG-RAM and CHR-RAM are writable.

## Standard controllers

`NesController` implements the NES-001 4021 shift-register behaviour used by
both controller ports:

- Button report bits are A, B, Select, Start, Up, Down, Left, Right
  (`CONTROLLER_A` through `CONTROLLER_RIGHT`).
- Writing bit 0 high to `$4016` strobes and continuously reloads both
  controllers; while high, reads return the A button state.
- Writing bit 0 low freezes the latched report. Each read of `$4016`
  (controller 1) or `$4017` (controller 2) returns the current bit on D0 and
  shifts the register. After eight reads further reads return 1.
- The unconnected upper data lines return the standard open-bus `$40` pattern,
  giving `$40` or `$41` values used by software such as Paperboy.

`NesBus::setControllerButtons(port, buttons)` sets the currently held buttons
and `getControllerButtons(port)` returns that state.

## Qt6 window

`src/main.cpp` builds the `mes_ultimate` executable. It requires Qt6 Widgets,
uses no display backend in the core library, and accepts a ROM path argument:

```sh
./build/mes_ultimate path/to/rom.nes
```

The window renders the PPU 256x240 framebuffer using a 64-entry NES RGB
palette, integer-scaled with nearest-neighbour sampling, and paces emulation
with the real-time NTSC master clock (21.477272 MHz). The current key mapping
is:

- Z: A
- X: B
- Shift: Select
- Enter: Start
- Arrow keys: Up, Down, Left, Right
- Escape: close the window

## Timing note

OAM DMA currently selects 513 versus 514 cycles from CPU parity. In the NES
the extra idle cycle is tied to the APU get/put cycle; that integration is
deferred to task 4.
