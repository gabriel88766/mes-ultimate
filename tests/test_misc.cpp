#include "cartridge_nes.hpp"
#include "nes_bus.hpp"
#include "nes_controller.hpp"
#include "ppu_nes.hpp"

#include <cstdio>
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

static void testPpuChrRamIntegration() {
    std::vector<uint8_t> rom = makeNesRom(2, 0, 0x01, 0x00, 0x30, 0);
    CartridgeNes cart;
    check(cart.loadData(&rom[0], rom.size()), "load NROM-256 CHR RAM for PPU integration");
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

static void testControllerReads() {
    NesBus bus;
    bus.write(0x0000, 0x40);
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
    bus.write(0x0000, 0x40);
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

    CartridgePpuPort openPpuPort;
    checkEq(openPpuPort.read(0x1234), 0x34, "unmapped PPU CHR returns address low byte");
}

int main() {
    testPpuChrRamIntegration();
    testControllerReads();

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
