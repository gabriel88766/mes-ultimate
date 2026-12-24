#pragma once

#include <cstdint>

enum AtariPaletteRegion {
    ATARI_PALETTE_NTSC,
    ATARI_PALETTE_PAL,
    ATARI_PALETTE_SECAM
};

// Returns 0xRRGGBB for a 7-bit TIA color value (color register >> 1).
uint32_t atariPaletteColor(AtariPaletteRegion region, uint8_t colorIndex);
