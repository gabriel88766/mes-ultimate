# Tests

## Build and run

```sh
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```

`test_cpu6502` contains unit tests for instruction behaviour, flags, bus
transactions and interrupt timing. `test_ppu` contains unit tests for PPU
registers, rendering, sprite behaviour, NES bus mapping and OAM DMA timing.
`test_cartridge` covers the iNES cartridge loader, CHR/PRG memory, and
mappers 0 (NROM), 1 (MMC1), 2 (UxROM), 3 (CNROM), 4 (MMC3), 5 (MMC5),
7 (AxROM), 19 (Namco 129/163) and 71 (Codemasters). `test_misc` covers
non-cartridge NES integration: standard controller reads, NES bus open-bus
behavior, PPU writes/reads to cartridge CHR-RAM, and unmapped PPU CHR
fallback. `test_palette` covers the NTSC/PAL palette tables, emphasis entries and
PPUMASK emphasis bits. `test_apu` covers the APU channels, NTSC/PAL
frame counter GET/PUT timing and region switching, noise/DMC period tables,
mixer tables, NTSC/PAL audio sample generation and DMC DMA stall integration.
`test_ppu` additionally covers PPU PAL/NTSC region switching, PAL frame and
VBlank timing and PAL OAM refresh. `test_atari2600` covers the Atari 2600
backend: 6507 address bus, RIOT (6532) RAM/ports/timer/edge detect, TIA
timing/video/collisions/HMOVE/WSYNC/input/audio, Atari cartridge mappers and
detection (2K, 4K, F8, F6, F4, FA, F0, FE, 3F, E0, E7), palette data and
AtariSystem integration. The Qt6 frontend can be smoke-tested without
command-line arguments (load a ROM from the menu, and switch console with
Select Console):

```sh
./build/mes_ultimate
```


## Klaus 6502 functional tests

The repository can additionally run the GPL-licensed 6502 functional test
written by Klaus Dormann. The prebuilt binary is not committed to this
repository. Fetch it into the ignored `tests/klaus` directory:

```sh
git clone --depth 1 https://github.com/Klaus2m5/6502_65C02_functional_tests.git tests/klaus
```

Alternatively download only the test image:

```sh
mkdir -p tests/klaus/bin_files
curl -L -o tests/klaus/bin_files/6502_functional_test.bin \
  https://raw.githubusercontent.com/Klaus2m5/6502_65C02_functional_tests/master/bin_files/6502_functional_test.bin
```

After cloning/downloading, reconfigure CMake. `ctest` will then include
`klaus_functional`. It loads the image at `$0000`, starts at `$0400` and
expects the success trap at `$3469`.

The same runner can be used manually for other images:

```sh
./build/klaus_runner tests/klaus/bin_files/6502_functional_test.bin 0 0x400 0x3469
```

Klaus's tests are GPLv3; keep downloaded binaries and sources under the
ignored `tests/klaus` directory and do not commit them.
