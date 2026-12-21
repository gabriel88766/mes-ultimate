# NES PPU, CPU bus and OAM DMA

The NTSC/PAL NES PPU logic is implemented in `include/nes/ppu_nes.hpp` and
`src/nes/ppu_nes.cpp`. The CPU memory map and OAM DMA controller live in
`include/nes/nes_bus.hpp`, `src/nes/nes_bus.cpp`, `include/nes/oam_dma.hpp` and
`src/nes/oam_dma.cpp`. No display backend is included; a rendered 256x240
framebuffer and lookup helpers are kept for logic tests.

## Clocking and frame timing

- `PpuNes` is a `Hardware` component: use divider 4 on the NTSC master clock
  (21.477272 MHz, three PPU dots per CPU cycle) and divider 5 on the PAL
  master clock (26.601712 MHz, giving 341 dots of five master clocks each).
  Give the CPU, APU, cartridge and DMA divider 12 on NTSC or 16 on PAL.
- Frames contain 262 scanlines of 341 dots on NTSC and 312 scanlines of 341
  dots on PAL. Reset starts at scanline 0, dot 0.
- VBlank is set at scanline 241, dot 1 in both regions. It is cleared,
  together with the sprite 0 hit and overflow flags, at pre-render dot 1
  (scanline 261 on NTSC, scanline 311 on PAL). PAL therefore has 70
  scanlines of vertical blanking after the set, while NTSC has 20.
- On odd NTSC frames, when rendering is enabled at pre-render dot 339, dot
  340 is skipped and the frame is one tick shorter (the NTSC even/odd flag
  toggles every frame regardless of rendering state). PAL has no short line:
  every PAL frame is 312 * 341 dots long, and the even/odd flag is still
  tracked.
- `setPal(true/false)` selects PAL (2C07) or NTSC (2C02) timing.
  `isPal()` and `getScanlinesPerFrame()` expose the active configuration.
  Calling `setPal()` with the current region is a no-op. A region change
  restarts the frame at scanline 0, dot 0 and clears VBlank/sprite flags (and
  deasserts NMI) so that a scanline from the previous region (for example
  PAL scanlines 262-311, which do not exist on NTSC) can never leave the
  sequencer outside the new frame range. Region switches are intended for
  configuration or the temporary frontend toggle, not mid-frame software
  tricks.
- On PAL, while rendering is enabled (either background or sprites), OAM is
  forcibly refreshed during scanlines 265 through 310: the OAM address
  advances once every two dots except at dot 0. This models the 2C07 long
  vblank OAM refresh, so OAM writes/DMA during the later part of PAL vblank
  see the moving OAM address, while OAM does not decay during the remaining
  vertical blanking when rendering stays enabled.
- Register writes to `$2000`, `$2001`, `$2005` and `$2006` are ignored while
  the PPU reset warmup is active. Warmup ends at pre-render dot 1 (scanline
  261 NTSC / 311 PAL). `$2002`, `$2003`, `$2004` and `$2007` work
  immediately.

## Rendering and framebuffer

- The 256x240 framebuffer stores 6-bit palette indexes (`getPixelColor()`)
  with greyscale masking applied; the frontend converts them to RGB with the
  region-specific tables and PPUMASK emphasis bits described in
  `docs/palette.md`.
- The 256x240 framebuffer is always drawn in full for both regions,
  including the rows and columns that would be hidden by CRT overscan. PAL
  overscan/border blanking is not applied to the framebuffer; adding an
  optional overscan mask is left as a separate display feature.
- The PAL picture still renders 240 active lines (nominally 239 plus the
  top border line in analog PAL video) into the same 256x240 buffer, using
  the standard background/sprite pipeline. PAL-specific pixel/aspect and
  chroma phase details are outside the logical framebuffer model.

## Registers and PPU memory

- `$2000` PPUCTRL, `$2001` PPUMASK, `$2002` PPUSTATUS, `$2003` OAMADDR,
  `$2004` OAMDATA, `$2005` PPUSCROLL, `$2006` PPUADDR and `$2007` PPUDATA
  implement the documented NES behaviour, including the shared `w` latch
  and loopy `v`/`t`/`fineX` scroll registers.
- `$2007` uses the one-byte read buffer, returns palette RAM immediately
  with open-bus upper bits, loads the underlying nametable byte into the
  buffer on palette reads, and handles greyscale masking. Palette mirrors
  `$3F10/$3F14/$3F18/$3F1C` map to `$3F00/$3F04/$3F08/$3F0C`.
- `PpuBus` provides the pattern/CHR bus (`$0000-$1FFF`). If no bus is set,
  the PPU falls back to internal 8 KiB CHR RAM. The PPU owns 4 KiB of
  nametable RAM mapped by `PpuMirroring` (horizontal, vertical, single-screen
  lower/upper and four-screen) plus 32 bytes of palette RAM.
- The bus also exposes mapper hooks: `observeAddress()` reports every PPU
  address access (including the address committed by the second `$2006`
  write and VRAM-address increments, as well as dummy tile `$FF` sprite
  pattern fetches for unused slots), `setAccessType()` distinguishes
  background/sprite/nametable and `$2007` data fetches, and
  `readNametable()`/`writeNametable()` let a mapper supply ExRAM, CHR-ROM/RAM
  or CIRAM-backed nametables. Mappers that do not override a hook keep the
  PPU's normal CIRAM behaviour.
- Reads from write-only registers return the shared PPU open-bus latch.
  All PPU register reads and writes update that latch; `$2002` drives only
  bits 7-5 and preserves bits 4-0 from the latch, and palette `$2007` reads
  return the latch in bits 7-6.
- The PPU video-memory bus has its own open-bus behavior: a pattern/CHR read
  with no memory mapped returns the low byte of the address (the address bus
  is multiplexed onto the data bus). Mappers that leave CHR windows unmapped
  therefore see this value rather than zero.
- NMI is the logical AND of the VBlank flag and PPUCTRL bit 7. A callback
  registered with `setNmiCallback()` receives line transitions. The
  `$2002` VBlank read race is handled: reading at pre-render startup
  suppresses the VBlank set, while reading just after VBlank clears the flag
  and deasserts the line.

## Rendering pipeline

- Background tile fetches run on dots 1-256 and 321-336 of visible lines
  and the pre-render line, using 8-dot windows for nametable, attribute,
  pattern low and pattern high bytes. Pattern/attribute data is loaded into
  16-bit shift registers on the 8th dot; coarse X increments there and at
  dots 328 and 336.
- Y increments at dot 256, horizontal bits copy from `t` to `v` at dot 257,
  and vertical bits copy during pre-render dots 280-304.
- Sprite evaluation runs on visible lines if either background or sprites
  are enabled: secondary OAM clear on dots 1-64, evaluation on dots 65-256,
  sprite fetches on dots 257-320, and OAMADDR clears to 0 during sprite
  fetches. The sprite overflow diagonal bug and sprite evaluation starting
  at OAMADDR (including treating the starting sprite as sprite 0) are
  implemented.
- The framebuffer applies background/sprite priority, sprite priority
  ordering, horizontal/vertical flips, 8x8 and 8x16 sprites, left-column
  clipping, greyscale output, and sprite 0 hit detection (including x=255
  and clipping exclusions). The first sprite 0 hit is raised with the
  documented one-dot pipeline delay.

## NES CPU bus and OAM DMA

- `NesBus` maps 2 KiB internal RAM with mirrors at `$0800-$1FFF`, PPU
  registers with 8-byte mirrors at `$2000-$3FFF`, `$4014` write for OAM DMA,
  `$4000-$4013`/`$4015`/`$4017` writes and `$4015` reads for the optional
  APU, `$4016`/`$4017` standard controller reads, and an optional cartridge
  bus for `$4020-$FFFF`.
- CPU open bus is modeled with a data-bus latch in `NesBus`. Every CPU bus
  read and write updates the latch with the byte on the data bus, including
  opcode/operand fetches, dummy reads and DMA reads. Reads that no device
  claims (`$4000-$4014`, `$4018-$401F` and cartridge-unmapped ranges) and
  cartridge reads with no mapped PRG/PRG-RAM return the latched value.
  Because normal 6502 operand fetches update the latch, an absolute read
  from an unmapped address returns the operand high byte, indexed addressing
  returns the unindexed base high byte for its dummy and final reads, and
  indirect-indexed addressing returns the pointer high byte. Cartridge
  `readWithOpenBus()` overrides let unmapped or disabled PRG-RAM/ExRAM
  regions return the same latch value.
- Controller `$4016`/`$4017` reads drive only bits 4-0 (bit 0 carries the
  serial shift-register bit; bits 1-4 read 0). Bits 7-5 repeat the previous
  CPU data-bus value, usually `$40` from the high byte of a `$4016` operand.
- `$4015` reads return the APU status bits with bit 5 taken from the CPU open
  bus latch. Reads from unimplemented APU/IO addresses also return open bus.
- Writing a page number to `$4014` asserts CPU RDY low through
  `Cpu6502::setRdy(false)`. OAM DMA attempts to halt on the first CPU cycle
  after the write; a CPU write cycle makes the halt fail and retry on the
  next cycle. After the halt, an alignment cycle is inserted if the next
  cycle is not a GET, then 256 alternating GET read / PUT write pairs write
  to PPU OAMDATA (`$2004`). The transfer takes 513 cycles on a GET write
  (halt is PUT, no alignment) or 514 on a PUT write (halt is GET, then an
  alignment PUT), excluding failed halt cycles; the last write to `$4014`
  supplies the page so read-modify-write copies the second page.
- `Cpu6502` supports RDY stalling on read cycles while allowing write cycles
  to complete, and exposes `getCycleCount()` for DMA parity and bus timing
  plus `wasLastCycleWrite()` for DMA halt deferral. OAM DMA retries failed
  halts on CPU writes, and pauses on DMC GET cycles while a DMC fetch takes
  priority; no-access DMA cycles overlap (see `docs/apu_audio.md`).

## Validation

`tests/test_ppu.cpp` covers power-up warmup, status/NMI timing and races,
scroll registers, PPU memory mirrors, PPUDATA buffers/palette reads, OAM
access rules, background and fine-X scrolling, odd-frame skipping, sprite
rendering/priority/flips/clipping/8x16, sprite 0 hit, sprite overflow,
nonzero OAMADDR evaluation, PAL/NTSC region switching, PAL frame length and
VBlank timing, PAL OAM refresh, PPU register/CHR and CPU open-bus behavior,
NES bus mapping, and OAM DMA timing/transfers for both start parities and NMI
integration with the CPU. APU, write-delayed
DMA and DMC/OAM collision tests live in `tests/test_apu.cpp`.

## References

- NESdev Wiki: PPU programmer reference, PPU rendering, PPU scrolling,
  PPU sprite evaluation, PPU sprite priority, PPU OAM, PPU frame timing,
  PPU power up state, NMI, CPU memory map, Cycle reference chart, PAL video,
  Overscan, NTSC video
