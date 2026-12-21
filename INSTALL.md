## Requirements

- C++17 compiler (GCC, Clang or MSVC)
- CMake 3.16 or newer
- Ninja or another CMake generator
- Qt6 Widgets development libraries (dynamically linked)

## Build

```sh
cmake -S . -B build -G Ninja
cmake --build build
```

- You can use the emulator by executing the file build/mes_ultimate in Linux. 
- Not yet tested on Windows and MacOS.

## Tests

```sh
ctest --test-dir build --output-on-failure
```
