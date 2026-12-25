# Local usage draft

## Run unit tests

```sh
./build/test_cpu6502
./build/test_ppu
./build/test_cartridge
./build/test_misc
./build/test_apu
./build/test_palette
./build/test_atari2600
```

## Run a Klaus test image

```sh
./build/klaus_runner <binary> <load-address> <start-pc> <success-trap-address> [max-cycles]
```

Example with the Klaus functional test downloaded into `tests/klaus`:

```sh
./build/klaus_runner tests/klaus/bin_files/6502_functional_test.bin 0 0x400 0x3469
```

Arguments accept decimal or `0x` hexadecimal values. The runner reports the
PC and cycle count when a self-loop trap is reached and returns 0 only for
the configured success trap.

## Using the CPU core

Include `cpu6502.hpp`, implement a `Bus` with `read()`/`write()`, register
the CPU with a `MasterClock`, and set the CPU clock divider for the target
system. The CPU is a `Hardware` component and performs one cycle per
divided clock period on its falling edge.

## Using the PPU, NES bus and OAM DMA

Include `ppu_nes.hpp`, `nes_bus.hpp` and `oam_dma.hpp`. For NTSC, give the
PPU divider 4 and the CPU, APU and DMA divider 12 on the shared
`MasterClock` (three PPU dots per CPU cycle). For PAL, give the PPU divider 5
and the CPU, APU and DMA divider 16. Select the region with
`ppu.setPal(true/false)`; `isPal()` reports the active choice. Region
switching restarts the PPU frame at scanline 0, dot 0. Connect the pieces as
in `tests/test_ppu.cpp`:

- call `NesBus::setPpu()`, `setApu()`, `setOamDma()` and optionally
  `setCartridgeBus()`
- call `OamDma::setBus()`, `setCpu()` and `setPpu()`
- connect `PpuNes::setNmiCallback()` to `Cpu6502::setNmi()`
- set a mirroring mode with `PpuNes::setMirroring()`
- optionally attach a `PpuBus` for cartridge CHR/pattern memory
  (`setPpuBus()`); without one the PPU provides internal CHR RAM

CPU accesses to `$0000-$07FF` are mirrored through `$1FFF`; `$2000-$3FFF`
maps to the PPU registers; `$4000-$4013`/`$4015`/`$4017` writes and `$4015`
reads go to the optional APU; writing a page to `$4014` starts a 513/514-cycle
OAM DMA; `$4016`/`$4017` reads are the controller ports; `$4020-$FFFF`
forwards to the optional cartridge bus. `NesBus` models CPU open bus: every
CPU read and write updates the data-bus latch, and unmapped reads (`$4000-
$4014`, `$4018-$401F`, cartridge-unmapped/disabled PRG-RAM ranges) return
that last bus value. Controller reads use bits 7-5 from the same latch.
`$4015` bit 5 is also supplied from the open-bus latch. Unmapped PPU CHR
reads return the low byte of the PPU address.

The PPU exposes `readRegister()`/`writeRegister()`, tick/clocked operation,
status and scroll inspection helpers, `isNmiLine()`, and framebuffer pixel
lookups (`getPixelIndex()`, `getPixelColor()`, `getFramebuffer()`). Register
writes to `$2000`, `$2001`, `$2005` and `$2006` are ignored until the initial
PPU warmup ends at pre-render dot 1; initialize CPU/PPU alignment with this
in mind.

## Using the APU and audio output

Include `apu_nes.hpp` and add the APU to the `MasterClock` with the same
divider as the CPU (12 for NTSC, 16 for PAL):

```cpp
ApuNes apu;
apu.setDivider(12);
apu.setPal(false); // true selects PAL noise/DMC/frame-counter tables
apu.setSampleRate(48000);
apu.setIrqCallback([](void *ctx, bool asserted) {
    static_cast<Cpu6502 *>(ctx)->setIrq(asserted);
}, &cpu);
bus.setApu(&apu);
dma.setApu(&apu);
clock.addHardware(&apu);
```

The APU receives CPU writes to `$4000-$4013`, `$4015` and `$4017` through
`NesBus`, and `$4015` reads return its status register with bit 5 from CPU
open bus. `setPal(true/false)`
switches between the PAL and NTSC frame-counter limits, noise/DMC period
tables, and resampling CPU clock; switching resets `frameCycle` to 0 and
clamps active periods. DMC sample fetches
are performed by `OamDma`: load DMAs target a GET halt 3 or 4 CPU cycles
after the `$4015` write, reload DMAs target a PUT halt, a halt is retried on
the next cycle if the CPU is writing, and the fetch takes 3 or 4 cycles
depending on whether an alignment cycle is needed. DMC DMA takes priority
over an active OAM DMA, pausing OAM on conflicting GET cycles; no-access
cycles overlap. `OamDma::isActive()` covers both OAM and DMC activity.

Pull mono signed 16-bit samples at the configured rate with
`apu.readSamples(buffer, maxSamples)`. The frontend resamples/accumulates at
the CPU rate, applies DC-blocking and output low-pass filtering, and feeds
`QAudioSink` with a bounded backlog for low-latency playback. See
`docs/apu_audio.md` for the clocking, frame counter, channels, mixer and
latency details.

## Using the cartridge, controllers and Qt6 window

Load iNES images for mappers 0, 1, 2, 3, 4, 5, 7, 19 and 71 with `CartridgeNes::loadFile()` (or `loadData()`); `CartridgeNes` implements the common `Cartridge` interface in `include/cartridge.hpp`,
connect the cartridge as both CPU bus (`NesBus::setCartridgeBus()`) and PPU
bus (`PpuNes::setPpuBus(cart.getPpuBus())`), and copy its mirroring into the
PPU with `setMirroring(cart.getMirroring())`.

Set controller state with `NesBus::setControllerButtons(port, buttons)` using
the `CONTROLLER_*` bit constants. `$4016` writes control the shared strobe and
`$4016`/`$4017` reads shift out controller 1/2; bits 7-5 repeat the CPU
open-bus value.

Run a ROM in the Qt6 window:

```sh
./build/mes_ultimate
```

Command-line arguments are ignored; load a ROM from the `Load ROM` menu. The
menu bar contains `Load ROM`, `Select Console: NES` (or
`Select Console: Atari 2600` when that backend is active), `Settings` and
`Tools`, and `Reset`. `Select Console` switches between NES and Atari 2600
backends. `Settings` opens a separate window with a sidebar (`Video`, `Audio`,
`Input`, `Options`); the Video page selects NTSC or PAL. Audio, Input and
Options are placeholders for now. `Tools > Debugger` opens a Tools window with
a single `Debugger` sidebar button; the debugger is Atari 2600 only for now
(NES is TODO) and pauses main emulation while visible. `Reset` resets the
active NES or Atari system. The title bar shows a live FPS counter. The UI
forms live in `ui/` and are processed with Qt's `AUTOUIC`, so they can be
edited in Qt Designer.

The frontend is console-agnostic: `MainWindow` uses the common `Emulator`
interface (`include/emulator.hpp`), `NesSystem` (`src/nes/nes_system.cpp`)
owns all NES components and `AtariSystem` (`src/atari2600/atari_system.cpp`)
owns the Atari 2600 components. For NES, keys are Z=A, X=B, Shift=Select,
Enter=Start, arrows=D-pad, Escape=close; region is selected in Settings >
Video, switching the PPU (262/312 scanlines, odd-frame skip, OAM refresh),
APU and all clock dividers plus the real-time master clock rate. The NES
frontend disables CPU decimal mode (`setDecimalEnabled(false)`), matching the
NES 2A03/2A07; the D flag remains readable/writable but ADC/SBC use binary
arithmetic. For Atari 2600, Z is fire (player 0), X is fire (player 1),
arrows are the player-0 joystick, Shift is console Select, Enter is console
Reset and Escape closes; the 6507 keeps decimal mode. NTSC uses the 3.579545
MHz color-burst master clock and PAL uses 3.546894 MHz; frame sizes are
262x228 or 312x228 color clocks with 160x192 / 160x228 visible output. The
window plays APU/TIA audio when a compatible Qt audio output device is
available; otherwise it reports a message on stderr and continues silently.
NES support covers mappers 0 (NROM), 1 (MMC1), 2 (UxROM), 3 (CNROM), 4 (MMC3),
5 (MMC5), 7 (AxROM), 19 (Namco 129/163) and 71 (Codemasters). Atari 2600
support covers headerless 2K, 4K, F8, F6, F4, FA, F0, FE, 3F, E0 and E7
cartridges (with size/signature auto-detection); unsupported ROMs report an
error on stderr. See `docs/atari2600.md` for backend details.
