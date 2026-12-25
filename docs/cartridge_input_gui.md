# Cartridge, controllers and Qt6 frontend

## Cartridge (mappers 0, 1, 2, 3, 4, 5, 7, 19, 71)

`CartridgeNes` in `include/nes/cartridge_nes.hpp` and `src/nes/cartridge_nes.cpp`
implements the common `Cartridge` interface (`include/cartridge.hpp`), a CPU
`Bus` for the cartridge address space, and a `PpuBus` adapter for
pattern/CHR memory. It loads iNES files with `loadFile()` or in-memory iNES
images with `loadData()`.

Mapper numbers use the standard iNES header fields (flags 6 bits 4-7 and
flags 7 bits 0-3). NES 2.0 extended mapper bits 8-11 are also folded into
the mapper number, but other NES 2.0 header fields are not implemented.
Implemented mappers are 0 (NROM), 1 (MMC1), 2 (UxROM), 3 (CNROM),
4 (MMC3), 5 (MMC5), 7 (AxROM), 19 (Namco 129/163) and 71 (Codemasters). Bank selects are masked to the physical
bank count, which is a power of two, so selecting bank 10 on an 8-bank ROM
selects bank 2.

NROM (mapper 0) behaviour:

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
- Header validation rejects missing `NES\x1A` magic, unsupported mappers,
  missing PRG-ROM and truncated files. `getError()` reports the reason.

Writes to PRG-ROM and CHR-ROM are ignored; PRG-RAM and CHR-RAM are writable.

Mapper-1 (MMC1) behaviour:

- Serial register at `$8000-$FFFF`: five writes with bit 7 clear shift in
  bits LSB first; the fifth write commits to the register selected by
  address bits 14-13 (control `$8000`, CHR bank 0 `$A000`, CHR bank 1
  `$C000`, PRG bank `$E000`). A write with bit 7 set resets the shift
  register and forces control bits 2-3 to 3 (PRG mode 3, fixed last bank),
  leaving mirroring and CHR mode unchanged. Writes to the shift register on
  consecutive CPU cycles after the first are ignored, except bit-7 resets.
- Control register: bits 0-1 select single-screen lower, single-screen
  upper, horizontal or vertical nametable mirroring; bits 2-3 select PRG
  mode (0/1: 32 KiB switch with bit 0 ignored, 2: fixed first 16 KiB plus
  switched `$C000`, 3: switched `$8000` plus fixed last 16 KiB); bit 4
  selects 4 KiB CHR banks (two independent registers) versus 8 KiB CHR
  banks (CHR bank 0 selects, low bit ignored).
- Power-up state uses control `$0C`: PRG mode 3 with bank 0 at `$8000` and
  the last bank fixed at `$C000`, single-screen lower mirroring, 8 KiB CHR
  mode.
- 512 KiB PRG-ROM boards use CHR bank 0 bit 4 as an outer 256 KiB PRG bank
  select, applying to both switched and fixed PRG windows.

Mapper-2 (UxROM) behaviour:

- 16 KiB switchable PRG bank at `$8000-$BFFF` and fixed last 16 KiB bank at
  `$C000-$FFFF`; writes to `$8000-$FFFF` select the switchable bank.
- CHR is fixed 8 KiB CHR-ROM or CHR-RAM; 8 KiB PRG-RAM at `$6000-$7FFF`.

Mapper-3 (CNROM) behaviour:

- 32 KiB PRG-ROM fixed at `$8000-$FFFF`; writes to `$8000-$FFFF` select an
  8 KiB CHR-ROM bank.
- Caveat: bus conflicts on CNROM boards are not modelled; the written value
  is used directly as the bank number.

Mapper-4 (MMC3) behaviour:

- Registers occupy even/odd address pairs in `$8000-$FFFF` (CPU A0 selects
  low/high). `$8000` even selects the bank register (bits 0-2), PRG mode
  (bit 6) and CHR A12 inversion (bit 7); `$8001` odd writes the selected
  register R0-R7. `$A000` even sets nametable arrangement (bit 0: 0
  horizontal, 1 vertical). `$A001` odd controls PRG-RAM enable (bit 7) and
  write protect (bit 6).
- PRG: R6 selects the 8 KiB bank mapped at `$8000` (or `$C000` when bit 6
  is set); R7 selects the 8 KiB bank at `$A000`; the second-last 8 KiB bank
  fills whichever of `$8000`/`$C000` is not selected by R6; the last 8 KiB
  bank is fixed at `$E000`. R6/R7 are 6-bit values; out-of-range selects
  wrap by bank masking.
- CHR: R0/R1 select 2 KiB banks (low register bit ignored) and R2-R5 select
  1 KiB banks. Bit 7 of `$8000` swaps the 2 KiB pair at `$0000-$0FFF` with
  the four 1 KiB banks at `$1000-$1FFF`. Both CHR-ROM and 8 KiB CHR-RAM are
  supported.
- Scanline IRQ: `$C000` even sets the reload value; `$C001` odd clears the
  counter and requests a reload; `$E000` even disables and acknowledges the
  IRQ; `$E001` odd enables it. The counter clocks on a rising edge of
  filtered PPU A12 after A12 has remained low for at least three CPU clock
  cycles (nine PPU dots NTSC, 9.6 PAL); PPU `$2006` second-write address
  changes, `$2007` accesses and their VRAM-address increments, nametable and
  pattern fetches, and the dummy tile `$FF` sprite pattern fetches performed
  for unused sprite slots are all observed. The implementation models
  the common Sharp MMC3B/C "normal" behaviour: reloading with value 0
  triggers an IRQ on every filtered clock. IRQ output is level-asserted and
  combined with the APU IRQ in the frontend.
- Caveat: MMC3 IRQ A12 timing is modelled at PPU fetch/dot granularity
  rather than sub-dot M2 filter timing, and the MMC3A/NEC alternate
  counter-zero behaviour and `$C001` consecutive-scanline glitch are not
  selected (plain mapper 4 uses normal behaviour).

Mapper-5 (MMC5) behaviour:

- PRG banking at `$5100` supports the four documented modes: a 32 KiB ROM
  window, two 16 KiB windows, one 16 KiB plus two 8 KiB windows, and four
  independent 8 KiB windows. `$5113` selects the 8 KiB PRG-RAM bank at
  `$6000-$7FFF`; `$5114-$5117` select the switchable windows. In
  `$5114-$5116`, bit 7 clear selects PRG-RAM and bit 7 set selects PRG-ROM;
  `$5117` always selects ROM and resets to `$FF`.
- `$5102`/`$5103` implement the two-write PRG-RAM protect sequence: RAM is
  writable only when `$5102` is 2 and `$5103` is 1. The same write
  protection applies to PRG-RAM mapped into `$8000-$DFFF`.
- CHR banking at `$5101` supports 8, 4, 2 and 1 KiB modes through
  `$5120-$512B`, with `$5130` supplying the upper CHR bank bits. With
  8x16 sprites enabled, `$5120-$5127` select sprite banks and
  `$5128-$512B` select background banks; `$2007` accesses use whichever
  register set was written last.
- 1 KiB of ExRAM at `$5C00-$5FFF` supports the four documented modes,
  including use as nametable RAM, extended background attributes and
  vertical split-screen data. `$5105` selects the nametable source for each
  quadrant (CIRAM A/B, ExRAM or fill mode); `$5106`/`$5107` provide fill
  tile and attribute values.
- Scanline IRQ: `$5203` sets the compare value, `$5204` bit 7 enables the
  IRQ and reading `$5204` acknowledges it. The in-frame flag and IRQ
  counter follow visible rendering and are cleared outside the rendered
  frame. A compare value of zero never matches.
- The 8x8 multiplier writes `$5205` (multiplicand) and `$5206`
  (multiplier) and reads a 16-bit product from the same registers.
- MMC5 audio implements two pulse channels at `$5000-$5007` with the APU
  duty/length/envelope units but no sweep, plus 8-bit PCM at `$5011`.
  `$5010` selects PCM read/write mode and enables the PCM IRQ; `$5015`
  enables pulse lengths and reports their status. Pulse and PCM output is
  mixed with the APU through the cartridge expansion-audio callback.
- The MMC5 pulse envelope and length units are clocked at the fixed
  `CPU/7424` rate used by the MMC5 audio hardware, independently of the APU
  frame sequencer.
- Caveat: MMC5 CHR/ExRAM timing is modelled at PPU fetch granularity, and
  the debug CHR output selected by `$F000` values of `$3F` is not exposed.

Mapper-7 (AxROM) behaviour:

- 32 KiB switchable PRG-ROM bank at `$8000-$FFFF`; writes to `$8000-$FFFF`
  select the bank from bits 0-3 and nametable arrangement from bit 4
  (single-screen lower when clear, single-screen upper when set).
- CHR is fixed 8 KiB CHR-ROM or CHR-RAM.
- Caveat: bus conflicts on AMROM/AOROM boards are not modelled.

Mapper-71 (Codemasters) behaviour:

- 16 KiB switchable PRG-ROM bank at `$8000-$BFFF` and fixed last 16 KiB
  bank at `$C000-$FFFF`; writes to `$C000-$FFFF` select the bank from bits
  0-3. There is no PRG-RAM window.
- CHR is 8 KiB CHR-RAM (or fixed CHR-ROM if present in the header).
- Writes to `$9000-$9FFF` select 1-screen nametable mirroring from bit 4
  (single-screen lower when clear, upper when set), matching Fire Hawk;
  writes to `$8000-$8FFF` are ignored for mirroring compatibility.

Mapper-19 (Namco 129/163) behaviour:

- Three switchable 8 KiB PRG-ROM windows: `$E000-$E7FF` selects
  `$8000-$9FFF`, `$E800-$EFFF` selects `$A000-$BFFF` and `$F000-$F7FF`
  selects `$C000-$DFFF`; the last 8 KiB bank is fixed at `$E000-$FFFF`.
  The optional 8 KiB PRG-RAM at `$6000-$7FFF` is selected as one bank.
- `$F800-$FFFF` is both the external-RAM write-protect register and the
  internal sound-RAM address port. External RAM writes require the upper
  nibble to be `$4`; bits 0-3 protect the four 2 KiB regions individually.
  The same byte's bits 0-6 set the 128-byte internal RAM address and bit 7
  enables auto-increment on `$4800` accesses (incrementing stops at `$7F`).
- `$4800-$4FFF` reads/writes the 128-byte internal RAM data port. This RAM
  holds both the wavetable samples and the channel registers at `$40-$7F`.
- CHR/NT selection is written across `$8000-$DFFF`, one 1 KiB page per
  `$800` range. `$8000-$BFFF` selects the eight pattern-table pages;
  `$C000-$DFFF` selects the four nametable pages. Values `$00-$DF` select
  CHR-ROM (or CHR-RAM when the header declares no CHR-ROM); `$E0-$FF`
  select CIRAM for pattern pages unless `$E800` bits 6/7 enable the
  corresponding half's final 32 CHR banks. Nametable pages `$E0-$FF`
  always select CIRAM.
- Scanline IRQ: `$5000` and `$5800` directly access the 15-bit CPU-cycle
  up-counter, and `$5800` bit 7 enables the IRQ. The counter increments
  while enabled, stops at `$7FFF` and asserts the IRQ there. Writes to
  either counter register acknowledge a pending IRQ; reads do not. Pin 22
  reads as 0, matching commercial boards.
- Namco 163 audio implements up to eight wavetable channels. The channel
  registers occupy internal RAM `$40-$7F`, with `$7F` bits 4-6 selecting the
  enabled channel count and bits 0-3 the last channel's volume. One channel
  is updated every 15 CPU cycles. `$E000` bit 6 halts audio generation, and
  the mixed output is added to the APU through the expansion-audio callback.
- Caveat: only one CHR-ROM or CHR-RAM array is available from the iNES
  header, so boards that combine both behind mapper 19 are not represented.
  Expansion-audio loudness uses a fixed approximation near the documented
  submapper-4/5 levels because NES 2.0 submapper fields are not interpreted.

### Bank-switch architecture

`CartridgeNes` does not copy banks when mapping memory. It keeps two pointer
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
Mapper implementations also avoid branching in the per-access read/write
paths.

Cartridge reads that hit no mapped PRG-ROM/PRG-RAM window, disabled
PRG-RAM (such as MMC1/MMC3 PRG-RAM disable), or unimplemented mapper/ExRAM
registers return the CPU open-bus value passed to `readWithOpenBus()` rather
than zero. The plain `CartridgeNes::read()` helper uses zero as its open-bus
value for standalone unit tests. Unmapped PPU pattern/CHR reads return the
low byte of the PPU address, matching the PPU video-memory bus open bus.
`readNametable()` mappers that return false fall back to the PPU's internal
CIRAM, which is always present.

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
- The controller port drives only bits 4-0: bit 0 carries the shift-register
  bit and bits 1-4 read 0. Bits 7-5 repeat the previous CPU open-bus value;
  a normal `LDA $4016` has read the operand high byte `$40` last, producing
  `$40`/`$41` values used by software such as Paperboy.

`NesBus::setControllerButtons(port, buttons)` sets the currently held buttons
and `getControllerButtons(port)` returns that state.

## Qt6 window

The frontend is split into a console-agnostic `MainWindow` (`src/main.cpp`)
and NES-specific backend `NesSystem` (`include/nes/nes_system.hpp`,
`src/nes/nes_system.cpp`). `MainWindow` talks to the backend through the
common `Emulator` interface (`include/emulator.hpp`), which provides ROM
loading, resolution, audio samples, master-clock stepping, frame rendering,
input, and region selection. `NesSystem` owns the NES components, wiring,
clock rates, region switching, IRQ combining, palette rendering, and
controller mapping. Common interfaces `Hardware`, `MasterClock`, `Bus`,
`Cartridge`, and `Emulator` live in `include/`/`src/`; NES-specific code lives
under `include/nes/` and `src/nes/`.

`src/main.cpp` builds the `mes_ultimate` executable together with
`src/video_widget.cpp`, `src/settings_window.cpp`, `src/tools_window.cpp`, and
the Designer-compatible forms `ui/mainwindow.ui`, `ui/settingswindow.ui` and
`ui/toolswindow.ui` (processed by CMake `AUTOUIC`). It requires Qt6 Widgets
and Qt6 Multimedia (for audio output) and uses no display/audio backend in the
core library. Command-line arguments are not used; launch the window without
arguments:

```sh
./build/mes_ultimate
```

The main window has a standard menu bar with `Load ROM` (file dialog),
`Select Console` (switches between NES and Atari 2600 backends; the menu
title shows the active console), `Settings`, `Tools` and `Reset`. `Settings`
opens a separate window with a sidebar (`Video`, `Audio`, `Input`, `Options`);
the Video page selects the NTSC/PAL region. The Audio, Input and Options
entries are placeholders for now. `Tools > Debugger` opens a Tools window with
a `Debugger` sidebar button; the debugger is currently Atari 2600 only (NES is
TODO) and pauses main emulation while visible. `Reset` resets the active
console. The window title shows a live FPS counter.

The window renders the framebuffer at the resolution reported by the active
emulator (256x240 for NES) with the region-specific palette and PPUMASK
emphasis bits described in `docs/palette.md`, integer-scaled with
nearest-neighbour sampling. Emulation is paced with the real-time master clock
(21.477272 MHz NTSC or 26.601712 MHz PAL) when the backend reports that it
uses a master clock; otherwise the frontend uses the backend's `runFrame()`
path. The NES PPU divider is 4 on NTSC and 5 on PAL; the CPU, APU and DMA
dividers are 12 and 16 respectively. The CPU runs with decimal mode disabled
(`setDecimalEnabled(false)`), matching the NES 2A03/2A07; the D status flag
remains readable and writable. The full 256x240 framebuffer is drawn, including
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
- Escape: close the window

## Timing note

OAM DMA attempts its halt on the first cycle after the `$4014` write; CPU
write cycles make the halt fail and retry, and the normal 513/514-cycle
length follows from whether the halt needs an alignment cycle. The APU is
clocked at the CPU rate and uses the same GET/PUT parity for frame counter
steps and DMC DMA load/reload scheduling. DMC DMA has priority over OAM DMA
and collision handling is described in `docs/apu_audio.md`.
