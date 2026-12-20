#include "cartridge.hpp"
#include "nes_bus.hpp"
#include "nes_controller.hpp"
#include "ppu_nes.hpp"

#include <cstdio>
#include <cstring>
#include <vector>

static int failures = 0;
static int checks = 0;

static void check(bool condition, const char *message) {
    checks++;
    if (!condition) {
        failures++;
        printf("FAIL: %s\n", message);
    }
}

static void checkEq(uint32_t got, uint32_t expected, const char *message) {
    checks++;
    if (got != expected) {
        failures++;
        printf("FAIL: %s (got $%X, expected $%X)\n", message, (unsigned)got, (unsigned)expected);
    }
}

static std::vector<uint8_t> makeNesRom(uint8_t prgUnits, uint8_t chrUnits,
                                       uint8_t flags6, uint8_t flags7,
                                       int prgSeed, int chrSeed) {
    std::vector<uint8_t> rom(16, 0);
    rom[0] = 'N';
    rom[1] = 'E';
    rom[2] = 'S';
    rom[3] = 0x1A;
    rom[4] = prgUnits;
    rom[5] = chrUnits;
    rom[6] = flags6;
    rom[7] = flags7;
    size_t trainerSize = ((flags6 & 0x04) != 0) ? 512 : 0;
    if (trainerSize != 0) {
        for (int i = 0; i < 512; i++) {
            rom.push_back((uint8_t)(0xA0 + (i & 0x0F)));
        }
    }
    for (size_t i = 0; i < (size_t)prgUnits * 16384; i++) {
        rom.push_back((uint8_t)(prgSeed + i));
    }
    for (size_t i = 0; i < (size_t)chrUnits * 8192; i++) {
        rom.push_back((uint8_t)(chrSeed + i));
    }
    return rom;
}

static void testNrom128AndMirroring() {
    std::vector<uint8_t> rom = makeNesRom(1, 1, 0x00, 0x00, 0x10, 0x20);
    Cartridge cart;
    check(cart.loadData(&rom[0], rom.size()), "load NROM-128 vertical arrangement");
    check(cart.isLoaded(), "cartridge loaded");
    checkEq(cart.getMapper(), 0, "mapper 0");
    check(cart.getMirroring() == PPU_MIRROR_VERTICAL, "flags6 bit0 0 vertical arrangement");
    check(!cart.hasChrRam(), "CHR ROM present");
    check(cart.hasPrgRam(), "PRG RAM present");
    checkEq(cart.read(0x8000), 0x10, "NROM-128 $8000 first byte");
    checkEq(cart.read(0xBFFF), (0x10 + 0x3FFF) & 0xFF, "NROM-128 $BFFF");
    checkEq(cart.read(0xC000), 0x10, "NROM-128 $C000 mirrors $8000");
    checkEq(cart.read(0xFFFF), (0x10 + 0x3FFF) & 0xFF, "NROM-128 $FFFF mirrors $BFFF");
    cart.write(0x8000, 0x99);
    checkEq(cart.read(0x8000), 0x10, "PRG ROM writes ignored");
    cart.write(0x6000, 0x5A);
    checkEq(cart.read(0x6000), 0x5A, "PRG RAM write/read");
    cart.write(0x7FFF, 0xC3);
    checkEq(cart.read(0x7FFF), 0xC3, "PRG RAM end");
    checkEq(cart.readChr(0x0000), 0x20, "CHR ROM read $0000");
    checkEq(cart.readChr(0x1FFF), (0x20 + 0x1FFF) & 0xFF, "CHR ROM read $1FFF");
    cart.writeChr(0x0000, 0x77);
    checkEq(cart.readChr(0x0000), 0x20, "CHR ROM writes ignored");
    checkEq(cart.read(0x4020), 0, "cartridge unmapped read safe");
}

static void testNrom256MirroringAndChrRam() {
    std::vector<uint8_t> rom = makeNesRom(2, 0, 0x01, 0x00, 0x30, 0);
    Cartridge cart;
    check(cart.loadData(&rom[0], rom.size()), "load NROM-256 CHR RAM");
    check(cart.getMirroring() == PPU_MIRROR_HORIZONTAL, "flags6 bit0 1 horizontal arrangement");
    check(cart.hasChrRam(), "CHR RAM when chrUnits 0");
    checkEq(cart.read(0x8000), 0x30, "NROM-256 $8000 first PRG bank");
    checkEq(cart.read(0x9FFF), (0x30 + 0x1FFF) & 0xFF, "NROM-256 $9FFF first 8K window");
    checkEq(cart.read(0xA000), (0x30 + 0x2000) & 0xFF, "NROM-256 $A000 second 8K window");
    checkEq(cart.read(0xBFFF), (0x30 + 0x3FFF) & 0xFF, "NROM-256 $BFFF first bank");
    checkEq(cart.read(0xC000), (0x30 + 0x4000) & 0xFF, "NROM-256 $C000 second PRG bank");
    checkEq(cart.read(0xDFFF), (0x30 + 0x5FFF) & 0xFF, "NROM-256 $DFFF third 8K window");
    checkEq(cart.read(0xE000), (0x30 + 0x6000) & 0xFF, "NROM-256 $E000 fourth 8K window");
    checkEq(cart.read(0xFFFF), (0x30 + 0x7FFF) & 0xFF, "NROM-256 $FFFF end");
    cart.writeChr(0x03FF, 0xD1);
    cart.writeChr(0x0400, 0xD2);
    checkEq(cart.readChr(0x03FF), 0xD1, "CHR RAM first 1K window end");
    checkEq(cart.readChr(0x0400), 0xD2, "CHR RAM second 1K window start");
    cart.writeChr(0x1234, 0xE1);
    checkEq(cart.readChr(0x1234), 0xE1, "CHR RAM write/read");
    checkEq(cart.readChr(0x3234), 0xE1, "CHR RAM mirrored to 8K");

    PpuNes ppu;
    ppu.setPpuBus(cart.getPpuBus());
    ppu.setMirroring(cart.getMirroring());
    while (ppu.isWarmup()) {
        ppu.tick();
    }
    ppu.writeRegister(0x2001, 0);
    ppu.readRegister(0x2002);
    ppu.writeRegister(0x2006, 0x00);
    ppu.writeRegister(0x2006, 0x00);
    ppu.tick();
    ppu.writeRegister(0x2007, 0x6C);
    ppu.readRegister(0x2002);
    ppu.writeRegister(0x2006, 0x00);
    ppu.writeRegister(0x2006, 0x00);
    ppu.tick();
    ppu.readRegister(0x2007);
    checkEq(ppu.readRegister(0x2007), 0x6C, "PPU writes/reads cartridge CHR RAM");
}

static std::vector<uint8_t> makeMappedRom(uint8_t prgUnits, uint8_t chrUnits,
                                          int mapper, int prgSeed, int chrSeed) {
    std::vector<uint8_t> rom = makeNesRom(prgUnits, chrUnits,
                                          (uint8_t)((mapper & 0x0F) << 4),
                                          (uint8_t)(mapper & 0xF0), 0, 0);
    size_t prgOffset = 16;
    size_t prgSize = (size_t)prgUnits * 16384;
    for (size_t i = 0; i < prgSize; i++) {
        rom[prgOffset + i] = (uint8_t)(prgSeed + (int)(i / 1024) + (int)(i & 0xFF));
    }
    if (chrUnits != 0) {
        size_t chrOffset = prgOffset + prgSize;
        size_t chrSize = (size_t)chrUnits * 8192;
        for (size_t i = 0; i < chrSize; i++) {
            rom[chrOffset + i] = (uint8_t)(chrSeed + (int)(i / 1024));
        }
    }
    return rom;
}

static void testMapper2Uxrom() {
    std::vector<uint8_t> rom = makeMappedRom(4, 0, 2, 0x10, 0);
    Cartridge cart;
    check(cart.loadData(&rom[0], rom.size()), "load mapper 2 UxROM");
    checkEq(cart.getMapper(), 2, "mapper 2 number");
    checkEq(cart.read(0x8000), 0x10, "UxROM initial switchable bank 0");
    checkEq(cart.read(0xA000), 0x18, "UxROM switchable bank 0 second 8K");
    checkEq(cart.read(0xC000), 0x40, "UxROM fixed last 16K bank at $C000");
    checkEq(cart.read(0xE000), 0x48, "UxROM fixed last 16K bank at $E000");
    cart.write(0x8000, 2);
    checkEq(cart.read(0x8000), 0x30, "UxROM select 16K bank 2");
    checkEq(cart.read(0xA000), 0x38, "UxROM bank 2 second 8K");
    checkEq(cart.read(0xC000), 0x40, "UxROM fixed bank unchanged after switch");
    cart.write(0xFFFF, 10);
    checkEq(cart.read(0x8000), 0x30, "UxROM out-of-range bank masked to 2");
    cart.write(0x8000, 0xFF);
    checkEq(cart.read(0x8000), 0x40, "UxROM 0xFF wraps to last 16K bank");
    cart.write(0x6000, 0x77);
    checkEq(cart.read(0x6000), 0x77, "UxROM PRG RAM write/read");
    cart.writeChr(0x0123, 0x5A);
    checkEq(cart.readChr(0x0123), 0x5A, "UxROM CHR RAM write/read");
}

static void testMapper3Cnrom() {
    std::vector<uint8_t> rom = makeMappedRom(2, 4, 3, 0x20, 0x40);
    Cartridge cart;
    check(cart.loadData(&rom[0], rom.size()), "load mapper 3 CNROM");
    checkEq(cart.getMapper(), 3, "mapper 3 number");
    check(cart.hasChrRam() == false, "CNROM uses CHR ROM");
    checkEq(cart.read(0x8000), 0x20, "CNROM fixed PRG start");
    checkEq(cart.read(0xC000), 0x30, "CNROM fixed PRG second 16K");
    checkEq(cart.readChr(0x0000), 0x40, "CNROM initial CHR bank 0");
    checkEq(cart.readChr(0x1234), 0x44, "CNROM CHR bank 0 within 8K");
    cart.write(0x8000, 1);
    checkEq(cart.readChr(0x0000), 0x48, "CNROM select CHR bank 1");
    cart.write(0xFFFF, 6);
    checkEq(cart.readChr(0x0000), 0x50, "CNROM out-of-range CHR bank masked to 2");
    cart.write(0x8000, 3);
    checkEq(cart.readChr(0x1FFF), 0x5F, "CNROM CHR bank 3 last 1K");
    cart.writeChr(0x0000, 0x99);
    checkEq(cart.readChr(0x0000), 0x58, "CNROM CHR ROM writes ignored");
}

static void testMapper7Axrom() {
    std::vector<uint8_t> rom = makeMappedRom(8, 0, 7, 0x30, 0);
    Cartridge cart;
    check(cart.loadData(&rom[0], rom.size()), "load mapper 7 AxROM");
    checkEq(cart.getMapper(), 7, "mapper 7 number");
    check(cart.getMirroring() == PPU_MIRROR_SINGLE_LOWER,
          "AxROM powers up with lower single-screen mirroring");
    checkEq(cart.read(0x8000), 0x30, "AxROM initial 32K bank 0");
    checkEq(cart.read(0xC000), 0x40, "AxROM initial 32K bank 0 $C000");
    cart.write(0x8000, 0x02);
    checkEq(cart.read(0x8000), 0x70, "AxROM select 32K bank 2");
    checkEq(cart.read(0xA000), 0x78, "AxROM 32K bank 2 second 8K");
    checkEq(cart.read(0xE000), 0x88, "AxROM 32K bank 2 last 8K");
    check(cart.getMirroring() == PPU_MIRROR_SINGLE_LOWER,
          "AxROM bit 4 clear selects lower single-screen");
    cart.write(0x8000, 0x16);
    checkEq(cart.getMapper(), 7, "mapper remains 7");
    checkEq(cart.read(0x8000), 0x70, "AxROM out-of-range bank masked to 2");
    check(cart.getMirroring() == PPU_MIRROR_SINGLE_UPPER,
          "AxROM bit 4 set selects upper single-screen");
    cart.write(0xFFFF, 0x03);
    checkEq(cart.read(0x8000), 0x90, "AxROM select 32K bank 3");
    cart.write(0x8000, 0x0A);
    checkEq(cart.read(0x8000), 0x70, "AxROM masked bank 10&3 selects 2");
}

static void mmc1Write(Cartridge &cart, uint16_t address, uint8_t value) {
    for (int bit = 0; bit < 5; bit++) {
        cart.write(address, (uint8_t)(((value >> bit) & 1)));
    }
}

static void testMapper1Mmc1() {
    // 8 PRG banks of 16 KiB (128 KiB) and 4 CHR banks of 8 KiB (32 KiB).
    std::vector<uint8_t> rom = makeMappedRom(8, 4, 1, 0x10, 0x40);
    Cartridge cart;
    check(cart.loadData(&rom[0], rom.size()), "load mapper 1 MMC1");
    checkEq(cart.getMapper(), 1, "mapper 1 number");
    check(cart.hasChrRam() == false, "MMC1 uses CHR ROM");
    check(cart.getMirroring() == PPU_MIRROR_SINGLE_LOWER,
          "MMC1 powers up with single-screen lower mirroring");
    checkEq(cart.read(0x8000), 0x10, "MMC1 power-up $8000 bank 0");
    checkEq(cart.read(0xC000), 0x80, "MMC1 power-up fixed last bank at $C000");
    checkEq(cart.read(0xE000), 0x88, "MMC1 power-up fixed last bank at $E000");

    // PRG bank register lives at $E000-$FFFF (bits 14-13 = 3).
    mmc1Write(cart, 0xE000, 3);
    checkEq(cart.read(0x8000), 0x40, "MMC1 PRG bank 3 at $8000");
    checkEq(cart.read(0xA000), 0x48, "MMC1 PRG bank 3 second half");
    checkEq(cart.read(0xC000), 0x80, "MMC1 fixed last bank unchanged");

    // CHR bank 0 at $A000-$BFFF. In 8 KiB mode bit 0 is ignored.
    mmc1Write(cart, 0xA000, 2);
    checkEq(cart.readChr(0x0000), 0x48, "MMC1 CHR 8K bank 1 from register value 2");
    checkEq(cart.readChr(0x1FFF), 0x4F, "MMC1 CHR 8K bank 1 last 1K");
    mmc1Write(cart, 0xA000, 7);
    checkEq(cart.readChr(0x0000), 0x58, "MMC1 CHR out-of-range bank masked to 3");

    // Control register at $8000-$9FFF: mode 3 PRG, 4 KiB CHR, horizontal mirroring.
    mmc1Write(cart, 0x8000, 0x1E);
    check(cart.getMirroring() == PPU_MIRROR_HORIZONTAL,
          "MMC1 control mode 2 horizontal mirroring");
    mmc1Write(cart, 0xA000, 1);
    mmc1Write(cart, 0xC000, 3);
    checkEq(cart.readChr(0x0000), 0x44, "MMC1 4K CHR bank 0 = 1 at $0000");
    checkEq(cart.readChr(0x0FFF), 0x47, "MMC1 4K CHR bank 0 last 1K");
    checkEq(cart.readChr(0x1000), 0x4C, "MMC1 4K CHR bank 1 = 3 at $1000");
    checkEq(cart.readChr(0x1FFF), 0x4F, "MMC1 4K CHR bank 1 last 1K");

    mmc1Write(cart, 0x8000, 0x0D);
    check(cart.getMirroring() == PPU_MIRROR_SINGLE_UPPER,
          "MMC1 control mode 1 upper single-screen mirroring");
    mmc1Write(cart, 0x8000, 0x0E);
    check(cart.getMirroring() == PPU_MIRROR_HORIZONTAL,
          "MMC1 control mode 2 horizontal mirroring");
    mmc1Write(cart, 0x8000, 0x0F);
    check(cart.getMirroring() == PPU_MIRROR_VERTICAL,
          "MMC1 control mode 3 vertical mirroring");
    mmc1Write(cart, 0x8000, 0x0C);
    check(cart.getMirroring() == PPU_MIRROR_SINGLE_LOWER,
          "MMC1 control mode 0 lower single-screen mirroring");

    // PRG mode 2 fixes the first bank at $8000 and switches $C000.
    mmc1Write(cart, 0xE000, 2);
    mmc1Write(cart, 0x8000, 0x08);
    checkEq(cart.read(0x8000), 0x10, "MMC1 PRG mode 2 fixed first bank");
    checkEq(cart.read(0xC000), 0x30, "MMC1 PRG mode 2 switch bank 2 at $C000");
    checkEq(cart.readChr(0x0000), 0x40, "MMC1 CHR remains 8K mode bank 0");

    // PRG mode 0 switches a 32 KiB bank (low bit ignored).
    mmc1Write(cart, 0xE000, 3);
    mmc1Write(cart, 0x8000, 0x00);
    checkEq(cart.read(0x8000), 0x30, "MMC1 PRG mode 0 ignores low bank bit (bank 2)");
    checkEq(cart.read(0xC000), 0x40, "MMC1 PRG mode 0 second 16K is bank 3");

    // Reset write: bit 7 set resets the shift register and forces PRG mode 3
    // without changing mirroring or CHR mode.
    mmc1Write(cart, 0x8000, 0x1E);
    cart.write(0xE000, 0x80);
    checkEq(cart.read(0x8000), 0x40, "MMC1 reset keeps PRG bank 3 at $8000");
    checkEq(cart.read(0xC000), 0x80, "MMC1 reset fixes last bank at $C000");
    check(cart.getMirroring() == PPU_MIRROR_HORIZONTAL,
          "MMC1 reset keeps mirroring");
    checkEq(cart.readChr(0x0000), 0x44, "MMC1 reset keeps 4K CHR mapping");

    // Serial register loads bit 0 first; partial writes do not apply until fifth.
    cart.write(0xE000, 0x80);
    cart.write(0xE000, 1);
    cart.write(0xE000, 0);
    cart.write(0xE000, 0);
    cart.write(0xE000, 0);
    checkEq(cart.read(0x8000), 0x40, "MMC1 unterminated shift register keeps prior bank");
    cart.write(0xE000, 0);
    checkEq(cart.read(0x8000), 0x20, "MMC1 bank 1 loaded after fifth write");

    cart.write(0x6000, 0x77);
    checkEq(cart.read(0x6000), 0x77, "MMC1 PRG RAM write/read");
    cart.writeChr(0x0000, 0x99);
    checkEq(cart.readChr(0x0000), 0x44, "MMC1 CHR ROM writes ignored");
}

static void testMapper4UnsupportedPlaceholder() {
    // Mapper 4 is added in a separate step; keep rejection test meaningful
    // with a mapper that task 5 does not implement.
    std::vector<uint8_t> rom = makeMappedRom(2, 1, 9, 0x10, 0x20);
    Cartridge cart;
    check(!cart.loadData(&rom[0], rom.size()), "reject unsupported mapper 9");
    check(strstr(cart.getError(), "mapper") != 0, "unsupported mapper error reported");
}

static void testTrainerAndErrors() {
    std::vector<uint8_t> rom = makeNesRom(1, 1, 0x04, 0x00, 0x40, 0x50);
    Cartridge cart;
    check(cart.loadData(&rom[0], rom.size()), "load ROM with trainer");
    checkEq(cart.read(0x7000), 0xA0, "trainer byte 0 at $7000");
    checkEq(cart.read(0x71FF), 0xAF, "trainer byte 511 at $71FF");
    checkEq(cart.read(0x8000), 0x40, "PRG starts after trainer");

    std::vector<uint8_t> bad = rom;
    bad[3] = 0x00;
    Cartridge badCart;
    check(!badCart.loadData(&bad[0], bad.size()), "reject bad magic");
    check(!badCart.isLoaded(), "bad magic not loaded");

    std::vector<uint8_t> hmapper = makeNesRom(1, 1, 0x90, 0x00, 0x10, 0x20);
    Cartridge mapperCart;
    check(!mapperCart.loadData(&hmapper[0], hmapper.size()), "reject unsupported mapper 9 low nibble");
    check(strstr(mapperCart.getError(), "mapper") != 0, "mapper error reported");

    std::vector<uint8_t> highMapper = makeNesRom(1, 1, 0x00, 0x80, 0x10, 0x20);
    Cartridge highCart;
    check(!highCart.loadData(&highMapper[0], highMapper.size()), "reject unsupported mapper 8 from upper nibble");

    std::vector<uint8_t> truncated = makeNesRom(1, 1, 0x00, 0x00, 0x10, 0x20);
    truncated.pop_back();
    Cartridge truncCart;
    check(!truncCart.loadData(&truncated[0], truncated.size()), "reject truncated ROM");
}

static void testControllerReads() {
    NesBus bus;
    checkEq(bus.read(0x4016) & 0x1F, 0, "controller 1 idle low");
    checkEq(bus.read(0x4016) & 0xE0, 0x40, "controller open bus upper bits $40");

    // Press A, B, Start, Left, Right on controller 1; Up on controller 2.
    uint8_t p1 = CONTROLLER_A | CONTROLLER_B | CONTROLLER_START |
                 CONTROLLER_LEFT | CONTROLLER_RIGHT;
    uint8_t p2 = CONTROLLER_UP;
    bus.setControllerButtons(0, p1);
    bus.setControllerButtons(1, p2);
    checkEq(bus.getControllerButtons(0), p1, "controller 1 buttons stored");
    checkEq(bus.getControllerButtons(1), p2, "controller 2 buttons stored");
    checkEq(bus.getControllerButtons(2), 0, "invalid controller port safe");

    bus.write(0x4016, 0x01);
    // While strobe is high, every read returns A.
    checkEq(bus.read(0x4016) & 1, 1, "strobe high returns A pressed");
    checkEq(bus.read(0x4016) & 1, 1, "strobe high repeats A");
    checkEq(bus.read(0x4017) & 1, 0, "controller 2 strobe high returns A released");
    bus.write(0x4016, 0x00);
    uint8_t expected1 = p1;
    for (int i = 0; i < 8; i++) {
        uint8_t value = bus.read(0x4016);
        checkEq(value & 1, (expected1 >> i) & 1, "controller 1 bit order");
        checkEq(value & 0xE0, 0x40, "controller 1 upper open bus bits");
    }
    for (int i = 0; i < 4; i++) {
        checkEq(bus.read(0x4016) & 1, 1, "controller 1 reads 1 after 8 bits");
    }
    for (int i = 0; i < 8; i++) {
        checkEq(bus.read(0x4017) & 1, (p2 >> i) & 1, "controller 2 bit order");
    }
    checkEq(bus.read(0x4017) & 1, 1, "controller 2 reads 1 after 8 bits");

    // Changing buttons while strobe is low does not alter the latched report.
    bus.setControllerButtons(0, 0);
    bus.write(0x4016, 0x00);
    for (int i = 0; i < 8; i++) {
        checkEq(bus.read(0x4016) & 1, 1, "strobe low keeps prior latched bits");
    }
    bus.write(0x4016, 0x01);
    bus.write(0x4016, 0x00);
    for (int i = 0; i < 8; i++) {
        checkEq(bus.read(0x4016) & 1, 0, "new strobe latches released buttons");
    }
    checkEq(bus.read(0x4016) & 1, 1, "after 8 released bits reads 1");
}

int main() {
    testNrom128AndMirroring();
    testNrom256MirroringAndChrRam();
    testMapper1Mmc1();
    testMapper4UnsupportedPlaceholder();
    testMapper2Uxrom();
    testMapper3Cnrom();
    testMapper7Axrom();
    testTrainerAndErrors();
    testControllerReads();

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
