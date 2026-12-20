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

### Bank-switch architecture

`Cartridge` does not copy banks when mapping memory. It keeps two pointer
tables:

- five 8 KiB PRG windows covering `$6000-$FFFF` (PRG-RAM at `$6000-$7FFF`
  plus the four 8 KiB PRG-ROM windows), each with a read pointer and an
  optional write pointer (null for ROM);
- eight 1 KiB CHR windows covering PPU `$0000-$1FFF`, also with read and
  optional write pointers (null for CHR-ROM).

`read()`, `write()`, `readChr()` and `writeChr()` are constant-time table
lookups and a byte access; they do not branch on the mapper. Mapping a bank
for a future mapper only replaces one or more pointers in these tables.
PRG-RAM and CHR-RAM are vectors so their sizes can be expanded when a future
mapper needs larger banked RAM, and the same PRG window mechanism can map
either ROM or RAM. This matches the bank granularities needed by MMC3
(8 KiB PRG, 1 KiB CHR, 8 KiB PRG-RAM) and MMC5 (8 KiB PRG windows for its
32/16/8 KiB modes, 1 KiB CHR windows for its 8/4/2/1 KiB modes, and banked
PRG-RAM), so multi-bank switches during a frame remain pointer updates.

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

`src/main.cpp` builds the `mes_ultimate` executable. It requires Qt6 Widgets
and Qt6 Multimedia (for audio output), uses no display/audio backend in the
core library, and accepts a ROM path argument:

```sh
./build/mes_ultimate path/to/rom.nes
```

The window renders the PPU 256x240 framebuffer using a 64-entry NES RGB
palette, integer-scaled with nearest-neighbour sampling, and paces emulation
with the real-time master clock (21.477272 MHz NTSC or 26.601712 MHz PAL).
The PPU divider is 4 on NTSC and 5 on PAL; the CPU, APU and DMA dividers are
12 and 16 respectively. The full 256x240 framebuffer is drawn, including
pixels hidden by CRT overscan in either region. Audio produced by the APU is
resampled to the output device rate (48 kHz mono when supported, otherwise a
supported preferred Int16 rate or stereo fallback) and played through
`QAudioSink`; the pipeline and latency handling are described in
`docs/apu_audio.md`. The current key mapping is:

- Z: A
- X: B
- Shift: Select
- Enter: Start
- Arrow keys: Up, Down, Left, Right
- P: temporary NTSC/PAL region toggle (switches video/CPU/APU timing)
- Escape: close the window

## Timing note

OAM DMA attempts its halt on the first cycle after the `$4014` write; CPU
write cycles make the halt fail and retry, and the normal 513/514-cycle
length follows from whether the halt needs an alignment cycle. The APU is
clocked at the CPU rate and uses the same GET/PUT parity for frame counter
steps and DMC DMA load/reload scheduling. DMC DMA has priority over OAM DMA
and collision handling is described in `docs/apu_audio.md`.
