# NES APU, audio output and DMC DMA

The APU is implemented in `include/nes/apu_nes.hpp` and `src/nes/apu_nes.cpp` as a
`Hardware` component. The frontend audio pipeline and DMC DMA scheduler live
in `src/main.cpp`, `src/nes/nes_system.cpp` and `src/nes/oam_dma.cpp`.

## Clocking: CPU-rate APU with GET/PUT phases

On NTSC the APU is clocked at the CPU rate: give `ApuNes` the same master
clock divider as the CPU (12). On PAL give it divider 16 (the PAL 2A07 CPU
runs at 1,662,607 Hz). Internally the APU derives its traditional APU-cycle
timers (pulse timers, frame sequencer) by dividing CPU cycles by two.
Triangle, noise and DMC timers run directly at the CPU rate.

Each CPU cycle is either a GET or a PUT half of an APU cycle:

- even CPU cycle index: GET (first half of an APU cycle)
- odd CPU cycle index: PUT (second half of an APU cycle)

This is the same parity used by `OamDma` (`(cpu->getCycleCount() & 1) != 0`)
and `Cpu6502::wasLastCycleWrite()`. DMC DMA aligns its sample fetch to a GET
cycle; OAM DMA selects 513 versus 514 cycles from the write parity; frame
counter steps occur on PUT phases. No APU get/put-cycle integration is
required elsewhere.

`ApuNes::reset()` resets channels, frame-sequencer state and filters while
preserving the configured sample rate, region and callbacks (used when the
frontend loads a new ROM).

## Frame counter

`$4017` writes select the 4-step or 5-step sequence, set the interrupt
inhibit flag, and reset the frame counter. As on hardware, the reset takes
effect 3 or 4 CPU cycles after the write depending on GET/PUT phase. In
5-step mode (`$4017` bit 7 set) quarter- and half-frame clocks happen
immediately when the reset takes effect.

The frame sequencer runs on APU cycles. `ApuNes::setPal(true)` selects the
PAL (2A07) table and `setPal(false)` selects the NTSC (2A03) table:

- NTSC 4-step mode: quarter frame at 3728 PUT, half frame at 7456 PUT,
  quarter frame at 11185 PUT, and half frame at 14914 PUT. The frame IRQ
  flag is set at 14914 GET and again at 14914 PUT and the 14915 GET wrap when
  the inhibit flag is clear; this three-phase window allows a `$4015` read to
  clear and immediately re-set the flag on the boundary. The sequence wraps
  at 14915 GET (0/14915), giving one IRQ per 29830 CPU cycles.
- NTSC 5-step mode: quarter at 3728 PUT, half at 7456 PUT, quarter at 11185
  PUT, no clock at 14914, quarter and half together at 18640 PUT, then wrap
  at 18641 GET. The frame IRQ flag is never set.
- PAL 4-step mode: quarter frame at 4156 PUT, half frame at 8313 PUT, quarter
  frame at 12469 PUT, and half frame at 16626 PUT. The frame IRQ flag is set
  at 16626 GET, 16626 PUT and the 16627 GET wrap, giving one IRQ per 33254
  CPU cycles.
- PAL 5-step mode: quarter at 4156 PUT, half at 8313 PUT, quarter at 12469
  PUT, no clock at 16626, quarter and half together at 20782 PUT, then wrap
  at 20783 GET. The frame IRQ flag is never set.

Switching regions is intended for configuration or tests, not hot-swapping a
running console. `setPal()` changes the frame-counter limits, the noise and
DMC period tables (recomputed from the latched 4-bit period index and clamped
if the current timer exceeded the new period), and the CPU clock rate used by
the resampler. It resets `frameCycle` to 0 so a sequencer position from one
region cannot skip the other region's wrap point, and resets the fractional
sample accumulator. Calling `setPal()` with the current region does nothing.
`isPal()`, `getFrameCycle()`, `getNoisePeriod()` and `getDmcPeriod()` expose
the active configuration.

Quarter-frame clocks update the pulse/noise envelopes and the triangle
linear counter. Half-frame clocks update the pulse length counters, the
triangle/noise length counters, and the pulse sweep units.

Reading `$4015` returns length-counter status, DMC bytes-remaining, frame IRQ
and DMC IRQ bits, with bit 5 supplied by the CPU open-bus latch, then clears
the frame IRQ flag. The register in `$4015` is internal to the cpu, and 
reading `$4015` doesn't affect the open-bus latch. Writing `$4015` sets the 
channel enable bits, starts/stops the DMC, and clears the DMC IRQ flag.
An IRQ callback registered through `ApuNes::setIrqCallback()` drives
`Cpu6502::setIrq()`.

## Channels

- **Pulse 1/2**: 11-bit timer at APU cycles, 8-step duty sequencer with the
  standard four duty sequences, volume envelope (loop/constant/decay),
  length counter, and sweep unit. Pulse 1 negate adds the ones' complement
  (`-c-1`); pulse 2 adds the two's complement (`-c`). Periods below 8 or
  sweep targets above `$7FF` silence the channel.
- **Triangle**: 11-bit timer at CPU cycles, 32-step triangle sequencer,
  length counter and linear counter. The triangle DAC holds its last value
  when the sequencer stops (including at power-up, where value 15 is
  present), matching hardware's non-zero contribution to the mixer.
- **Noise**: 15-bit LFSR clocked by the 16-entry CPU-cycle period table,
  feedback from bits 0 and 1 (or bits 0 and 6 in periodic mode), length
  counter and volume envelope. The shift register powers up with value 1.
  NTSC periods are `4, 8, 16, 32, 64, 96, 128, 160, 202, 254, 380, 508, 762,
  1016, 2034, 4068`; PAL periods are `4, 8, 14, 30, 60, 88, 118, 148, 188,
  236, 354, 472, 708, 944, 1890, 3778`.
- **DMC**: rate timer from the 16-entry CPU-cycle period table, 8-bit output
  shift register/counter with the 8-clock silence cycle, 7-bit DAC, sample
  buffer, address/bytes-remaining counters, loop flag and IRQ flag. The
  output unit always runs; it waits for the current 8-clock cycle to end
  before loading a buffered sample byte. NTSC periods are `428, 380, 340,
  320, 286, 254, 226, 214, 190, 160, 142, 128, 106, 84, 72, 54`; PAL periods
  are `398, 354, 316, 298, 276, 236, 210, 198, 176, 148, 132, 118, 98, 78,
  66, 50`.

## Mixer

The mixer follows the documented nonlinear formulas using two lookup tables:

- `pulse_out = pulse_table[pulse1 + pulse2]`, 31 entries,
  `95.52 / (8128 / n + 100)` (zero when both pulse channels are zero)
- `tnd_out = tnd_table[3 * triangle + 2 * noise + dmc]`, 203 entries,
  `163.67 / (24329 / n + 100)` (zero when all TND channels are zero)
- `output = pulse_out + tnd_out`, in the range 0.0 to 1.0

Cartridge expansion audio is added to the mixer output through
`ApuNes::setExpansionAudioCallback()`. `ApuNes::pulseMixValue()` and
`ApuNes::tndMixValue()` expose the same lookup curves to mappers such as the
MMC5 that mix APU-style pulse/PCM channels. The callback is evaluated once
per CPU cycle together with the APU channels, so expansion audio follows the
same resampling and filtering path. The Namco 163 uses the NESdev-recommended
sum/average approximation for its time-multiplexed channels, with a fixed gain
near the documented 16-19 dB (submapper 4-5) levels relative to an APU
square, since NES 2.0 submapper bits are not interpreted.

## Audio output pipeline

`ApuNes` renders mono signed 16-bit samples at a configurable rate
(`setSampleRate()`, default 48000 Hz):

1. Every CPU cycle the mixer output is accumulated.
2. A fractional accumulator advances by `sampleRate` per CPU cycle against
   the selected CPU clock (1,789,773 Hz NTSC, 1,662,607 Hz PAL), so output
   samples are produced at the exact average rate without assuming an
   integer number of CPU cycles per sample.
3. Each output sample is the box-average of the mixer values accumulated
   since the previous sample. This both resamples and suppresses aliasing.
4. A first-order high-pass filter at 90 Hz removes the hardware DC offset,
   and a first-order low-pass filter at 14 kHz models the NES output stage.
5. Samples are placed in a 32768-entry ring buffer and read by the frontend
   with `readSamples()`.

The Qt6 frontend (`src/main.cpp`) sends samples to `QAudioSink` in push mode
using an Int16 output format (48 kHz mono when supported, otherwise a
supported preferred device rate or stereo fallback), with a 50 ms device
buffer (at least 2048 frames) and a 20 ms backlog cap. The 1 ms precise timer
drains the APU ring buffer and writes only the free space reported by
`bytesFree()`. The device buffer is kept larger than backend processing
quanta so the sink does not underrun and throttle below real time on short
buffers (for example 20 ms mono will typically only consume half the expected
frame rate with the Qt FFmpeg backend). The backlog
holds mono samples; both the mono and stereo push paths repeatedly write
complete frames, subtract the number of frames actually accepted by the
device, and erase those samples from the front of the backlog. Only the free
frame count derived from `bytesFree()` and the current backlog size is
written, so a partial `write()` leaves the remainder queued. Excess samples
beyond 20 ms are dropped from the oldest end of the backlog to bound latency,
keeping steady-state ear-to-output latency around the audio device buffer
plus hardware latency (typically around 60-80 ms with the 50 ms buffer and
20 ms backlog). If no audio output device or supported format is available, emulation continues silently
with a message on stderr.

The frontend timer uses cumulative `QElapsedTimer::nsecsElapsed()` timestamps
and subtracts the previous timestamp on each tick instead of calling
`restart()`, so work between the time measurement and timer reset cannot
accumulate as drift. When the emulator reports `usesMasterClock()`, elapsed
nanoseconds are converted to master clock cycles using the emulator's
reported master clock rate and frame cycle count each tick (clamped to three
video frames of catch-up work); otherwise the frontend calls `runFrame()`.

Because the emulator is paced by real time and samples are resampled with a
fractional accumulator, a small mismatch between the audio device clock and
the emulation clock is absorbed by the backlog rather than producing periodic
glitches. If the device stops accepting samples and the backlog exceeds its
cap, the oldest queued samples are discarded so latency stays bounded.

## DMC DMA and OAM DMA interaction

`ApuNes` exposes pending DMC fetches through `takeDmcDmaRequest()`, which
returns whether the request is a load DMA (initial `$4015` enable) or a
reload DMA (sample buffer emptied). `OamDma` owns the shared DMA state
machine and reports both OAM and DMC activity through `isActive()`.

Load DMAs attempt to halt on the GET cycle of the second APU cycle after the
`$4015` write (3 or 4 CPU cycles after the write, depending on its GET/PUT
phase). Reload DMAs attempt to halt on a PUT cycle. On the halt attempt, or on
each subsequent retry after a failed attempt, the DMA controller halts the
CPU through RDY. A halt only succeeds on a CPU read cycle: if the CPU is
performing a write, the write completes and the DMA retries on the next
cycle. `Cpu6502::wasLastCycleWrite()` exposes this condition; read-modify-write
instructions can therefore delay halting for two write cycles, and interrupt
sequences can delay it for three.

After a successful DMC halt, the DMA performs:

1. a halt cycle (no bus access),
2. one dummy cycle (no bus access),
3. if the next cycle is not GET, one alignment cycle (no bus access),
4. a GET read of the sample byte from the bus, passed back through
   `ApuNes::completeDmcFetch()`.

A load DMA normally has a GET halt, so dummy is PUT and the fetch is the next
GET: 3 cycles total. A reload DMA normally has a PUT halt, so dummy is GET,
alignment is PUT, and the fetch is GET: 4 cycles total. An odd number of
delayed halt cycles swaps the halt parity and therefore the 3/4-cycle cost.

OAM DMA is scheduled to halt on the first CPU cycle after the `$4014` write,
performs the same write-delayed halt retry and optional alignment, then
256 alternating GET reads and PUT writes to `$2004`. The transfer takes 513
cycles when the write was on GET and 514 when it was on PUT, not counting any
failed halt cycles consumed by CPU writes.

DMC DMA has priority over OAM DMA on conflicting access cycles. No-access
cycles (halt, dummy and alignment) overlap with OAM cycles, so a DMC fetch in
the middle of an OAM transfer displaces one OAM GET, forces an OAM alignment
cycle, and costs 2 extra cycles. If the DMC halt lands on the second-to-last
or last OAM PUT, the dummy/alignment overlap the remaining OAM cycles and the
net cost is 1 or 3 cycles respectively (the DMC GET then follows OAM
completion). OAM DMA always copies from the most recently written page, so a
read-modify-write to `$4014` transfers the second write's page.

## Using the APU

```cpp
ApuNes apu;
apu.setDivider(12);      // same divider as CPU on NTSC (16 on PAL)
apu.setPal(false);       // false = NTSC 2A03, true = PAL 2A07
apu.setSampleRate(48000);
apu.setIrqCallback([](void *ctx, bool asserted) {
    static_cast<Cpu6502 *>(ctx)->setIrq(asserted);
}, &cpu);
bus.setApu(&apu);
dma.setApu(&apu);
clock.addHardware(&apu);
```

The CPU bus routes `$4000-$4013`, `$4015` and `$4017` writes to the APU,
and `$4015` reads return the APU status register with bit 5 taken from the
CPU open-bus latch. Reads from unimplemented APU/IO addresses return the
open-bus latch. `$4016`/`$4017` reads remain the standard controller ports.

## Validation

`tests/test_apu.cpp` covers power-up status, NTSC and PAL frame counter
periods/IRQ, inhibit and 5-step modes, PAL frame wraps, region-switch reset
consistency, noise/DMC period tables for both regions, frame reset timing for
both parities, length tables/enable behavior, pulse/envelope/sweep output,
triangle/linear counter and sequencer, noise LFSR output, DMC sample
fetch/loop/IRQ/DAC stepping, the mixer formulas, NTSC/PAL sample generation
rates, integration tests that run a CPU program through real DMC DMA fetches
and verify load/reload and write-delayed stall timing, and OAM/DMC collision
tests covering the start, middle, second-to-last and last OAM PUT positions.

## References

- NESdev Wiki: APU, APU basics, APU Pulse, APU Triangle, APU Noise, APU
  DMC, APU Envelope, APU Length Counter, APU Frame Counter, APU Mixer, DMA
- blargg's NES APU Sound Hardware Reference
