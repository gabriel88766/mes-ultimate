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

    std::vector<uint8_t> hmapper = makeNesRom(1, 1, 0x10, 0x00, 0x10, 0x20);
    Cartridge mapperCart;
    check(!mapperCart.loadData(&hmapper[0], hmapper.size()), "reject mapper 1");
    check(strstr(mapperCart.getError(), "mapper") != 0, "mapper error reported");

    std::vector<uint8_t> highMapper = makeNesRom(1, 1, 0x00, 0x40, 0x10, 0x20);
    Cartridge highCart;
    check(!highCart.loadData(&highMapper[0], highMapper.size()), "reject mapper 4 from upper nibble");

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
    testTrainerAndErrors();
    testControllerReads();

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
