#pragma once

#include <cstdint>

enum NesPaletteRegion {
    NES_PALETTE_NTSC,
    NES_PALETTE_PAL
};

// Returns 0xRRGGBB for a 6-bit PPU color value and emphasis bits (0-7).
uint32_t nesPaletteColor(NesPaletteRegion region, uint8_t colorIndex, uint8_t emphasis);
