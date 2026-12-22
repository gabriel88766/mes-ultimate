# NES palette output

`include/nes/nes_palette.hpp` and `src/nes/nes_palette.cpp` convert a 6-bit PPU color
value and the three PPUMASK emphasis bits into an 8bpc sRGB value
(`0xRRGGBB`). The palettes are hardcoded in the core library rather than
loaded at runtime, so no external data file is needed on any platform.

- `NES_PALETTE_NTSC` is the 2C02G U palette generated with pally v0.23.0:
  `pally.py --skip-plot -cld -phd 4 -blp 7.5 -e`
- `NES_PALETTE_PAL` is the 2C07 palette generated with pally v0.24.1:
  `python3 pally.py --skip-plot -cld -ppu "2C07" -phd 4 --delay-line-filter -e`

Each table contains eight 64-entry sets: the base palette followed by the
emphasis combinations indexed by `(PPUMASK >> 5) & 7` (bit 5 red, bit 6
green, bit 7 blue). `nesPaletteColor(region, colorIndex, emphasis)` masks the
color index to 6 bits and the emphasis to 3 bits.

The PPU core still exposes palette RAM indexes (`getPixelColor()` returns the
0-63 color value after greyscale masking), so existing logic tests are
unaffected. The NES backend (`NesSystem::renderFrame()`) selects the region from
`PpuNes::isPal()` and passes the emphasis bits from `PpuNes::getMask()` when
converting each frame.

Palette data source: https://github.com/Gumball2415/pally (MIT-0).
