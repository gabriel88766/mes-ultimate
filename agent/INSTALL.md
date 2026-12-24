# Local install draft

## Requirements

- C++17 compiler (GCC, Clang or MSVC)
- CMake 3.16 or newer
- Ninja or another CMake generator
- Qt6 Widgets and Qt6 Multimedia development libraries (dynamically linked)
  - On Debian/Ubuntu these are usually `qt6-base-dev` and
    `qt6-multimedia-dev` (plus the corresponding Qt6 runtime packages)

## Build

```sh
cmake -S . -B build -G Ninja
cmake --build build
```

## Tests

```sh
ctest --test-dir build --output-on-failure
```

The build produces `mes_ultimate` (Qt6 window with audio output),
`test_cpu6502`, `test_ppu`, `test_cartridge`, `test_misc`, `test_apu`, `test_palette` and `test_atari2600` in addition to the
optional Klaus runner.

To include Klaus Dormann's GPL functional test, fetch it into the ignored
`tests/klaus` directory before configuring:

```sh
git clone --depth 1 https://github.com/Klaus2m5/6502_65C02_functional_tests.git tests/klaus
cmake -S . -B build -G Ninja
```

Do not commit the downloaded test files.
