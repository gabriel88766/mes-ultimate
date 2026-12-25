cmake_minimum_required(VERSION 3.16)
project(mes_ultimate LANGUAGES CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 REQUIRED COMPONENTS Widgets Multimedia)

set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOUIC_SEARCH_PATHS ${CMAKE_CURRENT_SOURCE_DIR}/ui)

add_library(mes_core
    src/hardware.cpp
    src/masterclock.cpp
    src/nes/cpu6502.cpp
    src/nes/ppu_nes.cpp
    src/nes/oam_dma.cpp
    src/nes/nes_bus.cpp
    src/nes/nes_controller.cpp
    src/nes/cartridge_nes.cpp
    src/nes/nes_system.cpp
    src/nes/apu_nes.cpp
    src/nes/nes_palette.cpp
    src/atari2600/cpu6507.cpp
    src/atari2600/tia.cpp
    src/atari2600/riot6532.cpp
    src/atari2600/atari_bus.cpp
    src/atari2600/cartridge_atari.cpp
    src/atari2600/atari_system.cpp
    src/atari2600/atari_palette.cpp
)
target_include_directories(mes_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/include/nes
    ${CMAKE_CURRENT_SOURCE_DIR}/include/atari2600
)

add_executable(mes_ultimate
    src/main.cpp
    src/video_widget.cpp
    src/settings_window.cpp
    src/tools_window.cpp
    ui/mainwindow.ui
    ui/settingswindow.ui
    ui/toolswindow.ui
)
target_link_libraries(mes_ultimate PRIVATE mes_core Qt6::Widgets Qt6::Multimedia)

option(MES_BUILD_TESTS "Build test programs" ON)
if(MES_BUILD_TESTS)
    enable_testing()

    add_executable(test_cpu6502 tests/test_cpu.cpp)
    target_link_libraries(test_cpu6502 PRIVATE mes_core)
    add_test(NAME cpu6502_unit COMMAND test_cpu6502)

    add_executable(test_ppu tests/test_ppu.cpp)
    target_link_libraries(test_ppu PRIVATE mes_core)
    add_test(NAME ppu_unit COMMAND test_ppu)

    add_executable(test_cartridge tests/test_cartridge.cpp)
    target_link_libraries(test_cartridge PRIVATE mes_core)
    add_test(NAME cartridge_unit COMMAND test_cartridge)

    add_executable(test_misc tests/test_misc.cpp)
    target_link_libraries(test_misc PRIVATE mes_core)
    add_test(NAME misc_unit COMMAND test_misc)

    add_executable(test_apu tests/test_apu.cpp)
    target_link_libraries(test_apu PRIVATE mes_core)
    add_test(NAME apu_unit COMMAND test_apu)

    add_executable(test_palette tests/test_palette.cpp)
    target_link_libraries(test_palette PRIVATE mes_core)
    add_test(NAME palette_unit COMMAND test_palette)

    add_executable(test_atari2600 tests/test_atari2600.cpp)
    target_link_libraries(test_atari2600 PRIVATE mes_core)
    add_test(NAME atari2600_unit COMMAND test_atari2600)

    add_executable(klaus_runner tests/klaus_runner.cpp)
    target_link_libraries(klaus_runner PRIVATE mes_core)

    set(KLAUS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/tests/klaus/bin_files")
    if(EXISTS "${KLAUS_DIR}/6502_functional_test.bin")
        add_test(NAME klaus_functional
            COMMAND klaus_runner "${KLAUS_DIR}/6502_functional_test.bin"
                    0 1024 13417 500000000)
    endif()
endif()
