#include "nes_palette.hpp"
#include "ppu_nes.hpp"

#include <cstdio>

static int failures = 0;
static int checks = 0;

static void checkEq(uint32_t got, uint32_t expected, const char *message) {
    checks++;
    if (got != expected) {
        failures++;
        printf("FAIL: %s (got $%06X, expected $%06X)\n", message, (unsigned)got, (unsigned)expected);
    }
}

int main() {
    checkEq(nesPaletteColor(NES_PALETTE_NTSC, 0x0F, 0), 0x000000, "NTSC black");
    checkEq(nesPaletteColor(NES_PALETTE_NTSC, 0x30, 0), 0xFFFFFF, "NTSC white");
    checkEq(nesPaletteColor(NES_PALETTE_NTSC, 0x00, 0), 0x575757, "NTSC $00");
    checkEq(nesPaletteColor(NES_PALETTE_NTSC, 0x21, 0), 0x4A9FFF, "NTSC $21");
    checkEq(nesPaletteColor(NES_PALETTE_NTSC, 0x1C, 0), 0x006288, "NTSC $1C");

    checkEq(nesPaletteColor(NES_PALETTE_PAL, 0x0F, 0), 0x000000, "PAL black");
    checkEq(nesPaletteColor(NES_PALETTE_PAL, 0x30, 0), 0xFFFFFF, "PAL white");
    checkEq(nesPaletteColor(NES_PALETTE_PAL, 0x00, 0), 0x626262, "PAL $00");
    checkEq(nesPaletteColor(NES_PALETTE_PAL, 0x21, 0), 0x61A1FB, "PAL $21");
    checkEq(nesPaletteColor(NES_PALETTE_PAL, 0x1C, 0), 0x00676C, "PAL $1C");

    checkEq(nesPaletteColor(NES_PALETTE_NTSC, 0x00, 1), 0x593A32, "NTSC red emphasis");
    checkEq(nesPaletteColor(NES_PALETTE_NTSC, 0x00, 2), 0x2F5127, "NTSC green emphasis");
    checkEq(nesPaletteColor(NES_PALETTE_NTSC, 0x00, 4), 0x3F3C6E, "NTSC blue emphasis");
    checkEq(nesPaletteColor(NES_PALETTE_NTSC, 0x00, 7), 0x2F2F2F, "NTSC all emphasis");
    checkEq(nesPaletteColor(NES_PALETTE_PAL, 0x00, 1), 0x604847, "PAL red emphasis");
    checkEq(nesPaletteColor(NES_PALETTE_PAL, 0x00, 7), 0x3D3D3D, "PAL all emphasis");

    checkEq(nesPaletteColor(NES_PALETTE_NTSC, 0x80, 0), 0x575757, "color index masks to 6 bits");
    checkEq(nesPaletteColor(NES_PALETTE_NTSC, 0x00, 8), 0x575757, "emphasis masks to 3 bits");

    PpuNes ppu;
    while (ppu.isWarmup()) {
        ppu.tick();
    }
    ppu.writeRegister(0x2001, 0xE0);
    checkEq(ppu.getMask() & 0xE0, 0xE0, "PPUMASK emphasis bits exposed");
    checkEq(ppu.getPixelColor(0, 0), 0, "PPU pixel color stays a palette index");

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
