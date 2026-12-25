# Atari 2600 backend

Atari 2600 support is implemented under `src/atari2600/` and
`include/atari2600/` and exposed to the frontend through the common
`Emulator` interface. `AtariSystem` owns a `Cpu6507`, `Tia`, `Riot6532`,
`AtariBus`, `CartridgeAtari` and a `MasterClock`.

## Clocks and regions

The NTSC master clock is the color-burst frequency 3.579545 MHz; PAL uses
3.546894 MHz. One line is 228 color clocks on both regions. NTSC frames are
262 lines (59,736 master cycles); PAL frames are 312 lines (71,136 master
cycles). The TIA divider is 1, while the 6507 and RIOT use divider 3, giving
the 1.193182 MHz (NTSC) / 1.182298 MHz (PAL) machine clock.

Visible output is 160 pixels wide. The reported height is 192 lines on NTSC
(3 VSYNC + 37 VBLANK lines, 192 picture lines, 30 overscan lines) and 228
lines on PAL (3 VSYNC + 45 VBLANK, 228 picture, 36 overscan). VSYNC writes
synchronize the TIA line counter. Region is selected through the common
`Emulator::setPal()` interface (Settings > Video in the Qt window).

## CPU 6507

`Cpu6507` (`include/atari2600/cpu6507.hpp`, `src/atari2600/cpu6507.cpp`) is a
separate copy of the cycle-based 6502 core adapted to the 6507: it masks the
address bus to 13 bits (`$0000-$1FFF`), has no IRQ/NMI inputs, keeps the
decimal-mode ADC/SBC behavior, and exposes `setRdy()` for TIA WSYNC stalls.

## TIA

`Tia` (`include/atari2600/tia.hpp`, `src/atari2600/tia.cpp`) implements:

- VSYNC, VBLANK, WSYNC and RSYNC timing.
- Playfield PF0/PF1/PF2 with optional reflection and score mode.
- Two players with GRP0/GRP1, reflection, NUSIZ copies and double/quad
  sizing, and vertical delay (VDELP0/1). Writes keep the delayed latch in
  sync when vertical delay is disabled so enabling VDEL later does not expose
  a stale value.
- Two missiles and a ball with enable, size, NUSIZ copies, vertical delay
  (VDELBL) and RESMP missile-to-player locking.
- RESP/RESM/RESBL positioning and HMOVE/HMCLR horizontal motion, including
  the 8-pixel HMOVE blanking comb.
- Object priority: normally P0/M0 > P1/M1 > PF/BL > BK. With PF priority
  (CTRLPF bit 2), PF/BL > P0/M0 > P1/M1 > BK and the score bit is ignored.
  In score mode, left-half PF shares P0/M0 priority/color and right-half PF
  shares P1/M1 priority/color.
- `Tia::lastWritten[0..63]` records the last byte written to each TIA write
  address for the debugger.
- The 15 collision latches and CXCLR.
- INPT0-INPT3 dumped inputs (with charging counters), INPT4/INPT5 fire
  buttons and VBLANK bits 6/7 latch/dump controls.
- Two audio channels using the TIA frequency divider and AUDC noise/tone
  patterns, resampled to the frontend rate with a DC-blocking high-pass
  filter.

The TIA stores a 160x228 palette-index framebuffer. `AtariSystem::renderFrame()`
converts it using the hardcoded NTSC/PAL/SECAM tables in
`src/atari2600/atari_palette.cpp` (7-bit color register value = color/lum
byte >> 1). Color data source:
https://www.qotile.net/minidig/docs/tia_color.html.

Horizontal object positions are modeled from the current beam position when
RESP/RESM/RESBL is written (players +5 / missiles and ball +4 on visible
pixels; players +3 / missiles and ball +2 during horizontal blank). RESP and
RESM resets during the visible line apply to the next line (the main copy does
not start on the strobe line); RESBL starts the ball on the strobe line.
Player resets do not affect the associated missile. RESMP normal/double/quad
locked missile offsets are +4/+6/+10 from the player position.

HMOVE schedules its SEC and motion pulses on the TIA color-clock grid:
normal in-blank HMOVE extends blanking by 8 clocks (comb) and applies signed
motion from the 4-bit HMP/HMM/HMBL value (positive left, negative right);
early strobes late in the preceding line give left-only motion without comb;
late strobes land on the next line with comb. HMCLR clears all five motion
registers. Visible-scanline pulse distortion and the 24-cycle HMOVE write
window are still approximate.

## RIOT 6532

`Riot6532` (`include/atari2600/riot6532.hpp`, `src/atari2600/riot6532.cpp`)
provides 128 bytes of RAM, port A/B data and direction registers, the
interval timer (1/8/64/1024-cycle prescalers, immediate first decrement,
underflow flag and divide-by-1 fast decrement after underflow), interrupt
status (INSTAT) and PA7 edge detection. Reading INTIM clears the timer flag
but does not reset the prescaler or leave high-speed mode; writing a timer
register reloads the interval/prescaler. Timer and PA7 flags are set
independently of the interrupt-enable address bits (which only gate the RIOT
IRQ output, not wired to the 6507). Reading INSTAT returns bit 7 as the timer
flag and bit 6 as the PA7 flag, and clears the PA7 flag. PA7 edge polarity is
selectable; reset selects negative-edge detection. The datasheet's
read-coincident-with-timer-underflow race is not modeled.

## Memory map

`AtariBus` decodes the 13-bit address space:

- `$1000-$1FFF` (A12 high): cartridge window; cartridge accesses use the low
  12 address bits.
- `$0000-$0FFF` with A7 low: TIA registers, masked to 6 address bits (writes
  decode A0-A5; reads decode A0-A3). This implements the TIA mirrors at
  `XX00`/`XX40` and the repeated input mirrors.
- A12 low, A7 high, A9 low: RIOT RAM (128 bytes, mirrored every `$100` in the
  8 KiB space).
- A12 low, A7 high, A9 high: RIOT I/O and timer registers, masked to 5
  address bits.
- Cartridge accesses and all CPU reads/writes are also observed for
  bank-switching hotspots outside the cartridge window (used by 3F and FE).

## Cartridges

`CartridgeAtari` (`include/atari2600/cartridge_atari.hpp`,
`src/atari2600/cartridge_atari.cpp`) loads headerless `.bin`/`.a26` images and
implements 2K, 4K, F8, F6, F4, FA, F0, FE, 3F, E0 and E7. Auto-detection
uses the image size and byte-signature heuristics for 8 KiB (E0/3F vs F8) and
16 KiB (E7 vs F6) images. `loadDataWithMapper()` can force a mapper when
needed. Cartridge RAM is implemented for FA (256 bytes) and E7 (2 KiB with
the lower 1 KiB and upper 256-byte RAM windows).

## Frontend

`Select Console` in the Qt menu bar switches between `NesSystem` and
`AtariSystem`; the menu title reflects the active console and the resolution
is updated on console/region changes. `Reset` (after `Tools`) resets the active
NES or Atari backend. `Tools > Debugger` opens a Tools window with a
`Debugger` sidebar button. The debugger currently supports Atari 2600 only
(NES shows a TODO placeholder): it displays CPU registers, `$0080-$00FF` RAM,
the internal framebuffer at 2x, the 15 previous/16 next addresses around
`PC & 0xFFF` with wrap, and `Tia::lastWritten`, with Step CPU (6 master-clock
edges), Step TIA (2 edges), Step Scanline (until `dot == 0`) and Step Frame
(until frame ready). The main emulation timer pauses while the Tools window is
visible. The existing generic key mapping is used for Atari: Z is fire
(player 0), X is fire (player 1), arrows are the player-0 joystick, Shift is
console Select and Enter is console Reset. Command-line arguments remain
ignored.

## Known limitations / TODO

- NES debugger is TODO.
- Paddle/driving controllers are not exposed in the Qt input UI.
- TIA audio pattern details are simplified.
- Visible-scanline HMOVE pulse distortion, the 24-cycle HMOVE register-write
  window, and full position-counter re-trigger/mid-line copy timing quirks are
  approximate.
- FE/E0/E7 cartridge mapper auto-detection is heuristic and may need
  `loadDataWithMapper()` overrides for ambiguous images.
- RIOT IRQ output enables are not modeled (6507 has no IRQ pin), and the
  timer read/underflow cycle-coincidence race is not modeled.
- The hardcoded TIA palette choice is NTSC/PAL/SECAM measured data and may be
  revisited.

## Tests

`tests/test_atari2600.cpp` (CMake target `test_atari2600`, CTest name
`atari2600_unit`) covers the 6507 address bus, RIOT RAM/ports/timer/edge
detect, TIA timing/rendering/collisions/HMOVE/WSYNC/inputs/audio, cartridge
mappers and detection, bus mirrors, palette data and an `AtariSystem`
integration frame/render/region test.
