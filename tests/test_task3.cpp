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

struct IrqCapture {
    bool line;
};

static void testMapper71Codemasters() {
    // 128 KiB PRG (8 16 KiB banks), CHR RAM, vertical arrangement from header.
    std::vector<uint8_t> rom = makeMappedRom(8, 0, 71, 0x10, 0);
    Cartridge cart;
    check(cart.loadData(&rom[0], rom.size()), "load mapper 71 Codemasters");
    checkEq(cart.getMapper(), 71, "mapper 71 number");
    check(cart.hasChrRam(), "mapper 71 uses CHR RAM");
    check(!cart.hasPrgRam(), "mapper 71 has no PRG RAM");
    check(cart.getMirroring() == PPU_MIRROR_VERTICAL, "mapper 71 initial header mirroring");
    checkEq(cart.read(0x8000), 0x10, "mapper 71 initial switchable bank 0");
    checkEq(cart.read(0xA000), 0x18, "mapper 71 switchable bank 0 second 8K");
    checkEq(cart.read(0xC000), 0x80, "mapper 71 fixed last 16K bank at $C000");
    checkEq(cart.read(0xE000), 0x88, "mapper 71 fixed last 16K bank at $E000");
    cart.write(0xC000, 3);
    checkEq(cart.read(0x8000), 0x40, "mapper 71 select 16K bank 3");
    checkEq(cart.read(0xA000), 0x48, "mapper 71 bank 3 second 8K");
    checkEq(cart.read(0xC000), 0x80, "mapper 71 fixed bank unchanged after switch");
    cart.write(0xFFFF, 0xFF);
    checkEq(cart.read(0x8000), 0x80, "mapper 71 bank select uses low 4 bits and masks to ROM size");
    cart.write(0x8000, 2);
    checkEq(cart.read(0x8000), 0x80, "mapper 71 ignores bank writes at $8000");
    cart.write(0x9000, 0x10);
    check(cart.getMirroring() == PPU_MIRROR_SINGLE_UPPER, "mapper 71 $9000 bit4 selects upper 1-screen");
    cart.write(0x9FFF, 0x00);
    check(cart.getMirroring() == PPU_MIRROR_SINGLE_LOWER, "mapper 71 $9000-9FFF bit4 selects lower 1-screen");
    cart.write(0xA000, 0x10);
    check(cart.getMirroring() == PPU_MIRROR_SINGLE_LOWER, "mapper 71 ignores mirroring writes outside $9000-9FFF");
    cart.write(0x6000, 0x5A);
    checkEq(cart.read(0x6000), 0, "mapper 71 has no PRG RAM window");
    cart.writeChr(0x1234, 0xE1);
    checkEq(cart.readChr(0x1234), 0xE1, "mapper 71 CHR RAM write/read");
}

static void testMapper4Mmc3() {
    // 128 KiB PRG (16 8 KiB banks), 32 KiB CHR (32 1 KiB banks).
    std::vector<uint8_t> rom = makeMappedRom(8, 4, 4, 0x10, 0x40);
    Cartridge cart;
    check(cart.loadData(&rom[0], rom.size()), "load mapper 4 MMC3");
    checkEq(cart.getMapper(), 4, "mapper 4 number");
    check(cart.hasChrRam() == false, "MMC3 uses CHR ROM");
    check(cart.getMirroring() == PPU_MIRROR_VERTICAL,
          "MMC3 powers up with iNES header mirroring");

    // Power-up PRG mapping: R6 at $8000, R7 at $A000, second-last and last
    // 8 KiB banks fixed at $C000 and $E000.
    checkEq(cart.read(0x8000), 0x10, "MMC3 power-up R6 bank 0");
    checkEq(cart.read(0xA000), 0x10, "MMC3 power-up R7 bank 0");
    checkEq(cart.read(0xC000), 0x80, "MMC3 power-up second-last bank at $C000");
    checkEq(cart.read(0xE000), 0x88, "MMC3 power-up last bank at $E000");

    // Bank select at even $8000; bank data at odd $8001.
    cart.write(0x8000, 6);
    cart.write(0x8001, 2);
    checkEq(cart.read(0x8000), 0x20, "MMC3 R6=2 maps bank 2 at $8000");
    cart.write(0x8000, 7);
    cart.write(0x8001, 3);
    checkEq(cart.read(0xA000), 0x28, "MMC3 R7=3 maps bank 3 at $A000");

    // Selected bank numbers beyond physical 16 banks are masked (18 & 15 = 2).
    cart.write(0x8000, 6);
    cart.write(0x8001, 18);
    checkEq(cart.read(0x8000), 0x20, "MMC3 R6=18 masked to bank 2");
    // Top two bits of R6/R7 are ignored by the MMC3 (0x42 & 0x3F = 2).
    cart.write(0x8001, 0x42);
    checkEq(cart.read(0x8000), 0x20, "MMC3 R6 ignores top two bits");
    cart.write(0x8001, 4);
    checkEq(cart.read(0x8000), 0x30, "MMC3 R6=4 maps bank 4");

    // Bit 6 of $8000 swaps $8000 and $C000 windows, leaving $A000/$E000.
    cart.write(0x8000, 0x46);
    checkEq(cart.read(0x8000), 0x80, "MMC3 PRG swap puts second-last at $8000");
    checkEq(cart.read(0xA000), 0x28, "MMC3 PRG swap keeps R7 at $A000");
    checkEq(cart.read(0xC000), 0x30, "MMC3 PRG swap puts R6 at $C000");
    checkEq(cart.read(0xE000), 0x88, "MMC3 PRG swap keeps last at $E000");
    cart.write(0x8000, 0x06);

    // CHR mapping mode bit 7 clear: R0/R1 2 KiB at $0000/$0800, R2-R5 1 KiB.
    cart.write(0x8000, 0x00);
    cart.write(0x8001, 2);
    checkEq(cart.readChr(0x0000), 0x42, "MMC3 R0=2 2K bank at $0000");
    checkEq(cart.readChr(0x03FF), 0x42, "MMC3 R0 second half of first 1K");
    checkEq(cart.readChr(0x0400), 0x43, "MMC3 R0 second 1K is bank 3");
    cart.write(0x8000, 0x01);
    cart.write(0x8001, 4);
    checkEq(cart.readChr(0x0800), 0x44, "MMC3 R1=4 2K bank at $0800");
    checkEq(cart.readChr(0x0C00), 0x45, "MMC3 R1 second 1K is bank 5");
    cart.write(0x8000, 0x02);
    cart.write(0x8001, 10);
    checkEq(cart.readChr(0x1000), 0x4A, "MMC3 R2=10 1K bank at $1000");
    cart.write(0x8000, 0x03);
    cart.write(0x8001, 11);
    checkEq(cart.readChr(0x1400), 0x4B, "MMC3 R3=11 1K bank at $1400");
    cart.write(0x8000, 0x04);
    cart.write(0x8001, 12);
    checkEq(cart.readChr(0x1800), 0x4C, "MMC3 R4=12 1K bank at $1800");
    cart.write(0x8000, 0x05);
    cart.write(0x8001, 13);
    checkEq(cart.readChr(0x1C00), 0x4D, "MMC3 R5=13 1K bank at $1C00");
    // Odd R0 value ignores bit 0 (3 & 0xFE = 2).
    cart.write(0x8000, 0x00);
    cart.write(0x8001, 3);
    checkEq(cart.readChr(0x0000), 0x42, "MMC3 R0 ignores low bit");
    // R2 values beyond physical bank count mask to bank count.
    cart.write(0x8000, 0x02);
    cart.write(0x8001, 34);
    checkEq(cart.readChr(0x1000), 0x42, "MMC3 R2=34 masked to bank 2");

    // CHR A12 inversion: bit 7 swaps $0000-$0FFF and $1000-$1FFF halves.
    cart.write(0x8000, 0x80);
    cart.write(0x8001, 2);
    cart.write(0x8000, 0x82);
    cart.write(0x8001, 10);
    checkEq(cart.readChr(0x0000), 0x4A, "MMC3 CHR inversion puts R2 at $0000");
    checkEq(cart.readChr(0x0400), 0x4B, "MMC3 CHR inversion puts R3 at $0400");
    checkEq(cart.readChr(0x1000), 0x42, "MMC3 CHR inversion puts R0 at $1000");
    checkEq(cart.readChr(0x1400), 0x43, "MMC3 CHR inversion R0 second 1K");
    checkEq(cart.readChr(0x1800), 0x44, "MMC3 CHR inversion puts R1 at $1800");
    cart.write(0x8000, 0x00);

    // Nametable arrangement register at even $A000.
    cart.write(0xA000, 0);
    check(cart.getMirroring() == PPU_MIRROR_HORIZONTAL,
          "MMC3 $A000 bit0=0 selects horizontal arrangement");
    cart.write(0xA000, 1);
    check(cart.getMirroring() == PPU_MIRROR_VERTICAL,
          "MMC3 $A000 bit0=1 selects vertical arrangement");

    // PRG RAM protect/enable register at odd $A001.
    cart.write(0x6000, 0x11);
    checkEq(cart.read(0x6000), 0x11, "MMC3 PRG RAM enabled by default");
    cart.write(0xA001, 0xC0);
    cart.write(0x6000, 0x22);
    checkEq(cart.read(0x6000), 0x11, "MMC3 PRG RAM write protect blocks writes");
    cart.write(0xA001, 0x80);
    cart.write(0x6000, 0x33);
    checkEq(cart.read(0x6000), 0x33, "MMC3 PRG RAM writes allowed after unprotect");
    cart.write(0xA001, 0x00);
    checkEq(cart.read(0x6000), 0x00, "MMC3 PRG RAM disabled direct read returns 0");
    NesBus disabledBus;
    disabledBus.setCartridgeBus(&cart);
    disabledBus.write(0x0000, 0x5A);
    checkEq(disabledBus.read(0x6000), 0x5A, "MMC3 disabled PRG RAM returns CPU open bus");
    cart.write(0xA001, 0x80);
    checkEq(cart.read(0x6000), 0x33, "MMC3 PRG RAM contents retained after re-enable");

    // MMC3 IRQ counter clocked by filtered PPU A12 rising edges.
    PpuNes ppu;
    ppu.setPpuBus(cart.getPpuBus());
    ppu.setMirroring(cart.getMirroring());
    cart.setPpu(&ppu);
    IrqCapture capture;
    capture.line = false;
    cart.setIrqCallback([](void *ctx, bool asserted) {
        static_cast<IrqCapture *>(ctx)->line = asserted;
    }, &capture);
    cart.write(0xC000, 2);
    cart.write(0xC001, 0);
    cart.write(0xE001, 0);
    // Rising edge after A12 low for 15 PPU dots clocks the counter.
    cart.observePpuAddress(0x0000);
    for (int i = 0; i < 15; i++) {
        ppu.tick();
    }
    cart.observePpuAddress(0x1000);
    check(!capture.line, "MMC3 IRQ reload doesn't assert on first clock");
    cart.observePpuAddress(0x0000);
    for (int i = 0; i < 15; i++) {
        ppu.tick();
    }
    cart.observePpuAddress(0x1000);
    check(!capture.line, "MMC3 IRQ counter 2->1 no IRQ");
    cart.observePpuAddress(0x0000);
    for (int i = 0; i < 15; i++) {
        ppu.tick();
    }
    cart.observePpuAddress(0x1000);
    check(capture.line, "MMC3 IRQ asserts when counter reaches 0");
    cart.write(0xE000, 0);
    check(!capture.line, "MMC3 IRQ disable acknowledges and deasserts IRQ");
    cart.write(0xE001, 0);
    check(!capture.line, "MMC3 IRQ enable alone doesn't assert cleared IRQ");

    // Reload value 0 fires on every filtered clock (normal Sharp MMC3B/C).
    cart.write(0xC000, 0);
    cart.write(0xC001, 0);
    cart.observePpuAddress(0x0000);
    for (int i = 0; i < 15; i++) {
        ppu.tick();
    }
    cart.observePpuAddress(0x1000);
    check(capture.line, "MMC3 IRQ latch 0 triggers immediately on filtered clock");
    cart.write(0xE000, 0);
    check(!capture.line, "MMC3 IRQ acknowledge clears latch-0 pending");

    // Short A12 low pulses are filtered out.
    cart.write(0xC000, 0);
    cart.write(0xC001, 0);
    cart.write(0xE001, 0);
    cart.observePpuAddress(0x0000);
    for (int i = 0; i < 3; i++) {
        ppu.tick();
    }
    cart.observePpuAddress(0x1000);
    check(!capture.line, "MMC3 short A12 low pulse ignored by filter");
    cart.observePpuAddress(0x0000);
    for (int i = 0; i < 15; i++) {
        ppu.tick();
    }
    cart.observePpuAddress(0x1000);
    check(capture.line, "MMC3 long A12 low pulse clocks after short pulse");
    cart.write(0xE000, 0);

    // $2006 writes update the PPU address bus and must clock MMC3 A12.
    while (ppu.isWarmup()) {
        ppu.tick();
    }
    cart.write(0xC000, 1);
    cart.write(0xC001, 0);
    cart.write(0xE001, 0);
    ppu.writeRegister(6, 0x00);
    ppu.writeRegister(6, 0x00);
    for (int i = 0; i < 15; i++) {
        ppu.tick();
    }
    ppu.writeRegister(6, 0x10);
    ppu.writeRegister(6, 0x00);
    check(!capture.line, "MMC3 $2006 A12 rising edge reloads counter");
    ppu.writeRegister(6, 0x00);
    ppu.writeRegister(6, 0x00);
    for (int i = 0; i < 15; i++) {
        ppu.tick();
    }
    ppu.writeRegister(6, 0x10);
    ppu.writeRegister(6, 0x00);
    check(capture.line, "MMC3 $2006 A12 rising edge decrements counter to zero");
    cart.write(0xE000, 0);

    // $2007 read/write VRAM address increments that cross A12 also clock.
    cart.write(0xC000, 1);
    cart.write(0xC001, 0);
    cart.write(0xE001, 0);
    ppu.writeRegister(6, 0x00);
    ppu.writeRegister(6, 0x00);
    for (int i = 0; i < 15; i++) {
        ppu.tick();
    }
    ppu.writeRegister(6, 0x10);
    ppu.writeRegister(6, 0x00);
    check(!capture.line, "MMC3 reload before $2007 A12 test");
    ppu.writeRegister(6, 0x0F);
    ppu.writeRegister(6, 0xFF);
    for (int i = 0; i < 15; i++) {
        ppu.tick();
    }
    ppu.readRegister(7);
    check(capture.line, "MMC3 $2007 read increment across A12 clocks counter");
    cart.write(0xE000, 0);
    check(!capture.line, "MMC3 $2007 read test IRQ acknowledged");

    cart.write(0xC000, 1);
    cart.write(0xC001, 0);
    cart.write(0xE001, 0);
    ppu.writeRegister(6, 0x00);
    ppu.writeRegister(6, 0x00);
    for (int i = 0; i < 15; i++) {
        ppu.tick();
    }
    ppu.writeRegister(6, 0x10);
    ppu.writeRegister(6, 0x00);
    check(!capture.line, "MMC3 reload before $2007 write A12 test");
    ppu.writeRegister(6, 0x0F);
    ppu.writeRegister(6, 0xFF);
    for (int i = 0; i < 15; i++) {
        ppu.tick();
    }
    ppu.writeRegister(7, 0x00);
    check(capture.line, "MMC3 $2007 write increment across A12 clocks counter");
    cart.write(0xE000, 0);

    // Dummy sprite pattern fetches for unused slots still toggle A12.
    ppu.writeRegister(0x2000, 0x08);
    ppu.writeRegister(0x2001, 0x00);
    ppu.writeRegister(3, 0);
    for (int i = 0; i < 256; i++) {
        ppu.writeRegister(4, 0xFF);
    }
    cart.write(0xC000, 0);
    cart.write(0xC001, 0);
    cart.write(0xE001, 0);
    ppu.writeRegister(0x2000, 0x08);
    ppu.writeRegister(0x2001, 0x18);
    for (int i = 0; i < 341 * 262 && !capture.line; i++) {
        ppu.tick();
    }
    check(capture.line, "MMC3 dummy sprite pattern fetch clocks A12 with empty OAM");
    ppu.writeRegister(0x2001, 0x00);
    cart.write(0xE000, 0);

    // CHR ROM writes ignored.
    cart.writeChr(0x0000, 0x99);
    checkEq(cart.readChr(0x0000), 0x42, "MMC3 CHR ROM writes ignored");
}


static void testMapper5Mmc5() {
    // 512 KiB PRG (64 8 KiB banks), 512 KiB CHR (512 1 KiB banks).
    std::vector<uint8_t> rom = makeMappedRom(32, 64, 5, 0x10, 0x20);
    Cartridge cart;
    check(cart.loadData(&rom[0], rom.size()), "load mapper 5 MMC5");
    checkEq(cart.getMapper(), 5, "mapper 5 number");
    check(cart.hasChrRam() == false, "MMC5 uses CHR ROM");
    check(cart.hasPrgRam(), "MMC5 has PRG RAM");

    // Power-up PRG mode 3. $5117 resets to $FF, selecting the last 8 KiB bank
    // at $E000; $5114-$5116 reset to 0 (RAM/ROM toggle clear).
    checkEq(cart.read(0xE000), 0x08, "MMC5 power-up last PRG bank at $E000");
    checkEq(cart.read(0xFFE0), 0xEF, "MMC5 last PRG bank data +0x1FE0");

    // PRG mode 3 bank registers $5114-$5117 need bit 7 set for ROM.
    cart.write(0x5114, 0x85);
    cart.write(0x5115, 0x82);
    cart.write(0x5116, 0x83);
    checkEq(cart.read(0x8000), 0x38, "MMC5 mode 3 $5114 selects PRG bank 5");
    checkEq(cart.read(0xA000), 0x20, "MMC5 mode 3 $5115 selects PRG bank 2");
    checkEq(cart.read(0xC000), 0x28, "MMC5 mode 3 $5116 selects PRG bank 3");
    checkEq(cart.read(0xE000), 0x08, "MMC5 mode 3 $5117 last bank");

    // Mode 2: $8000-$BFFF is one 16 KiB bank from $5115; $C000 and $E000
    // remain independent 8 KiB banks.
    cart.write(0x5100, 2);
    cart.write(0x5115, 0x82);
    checkEq(cart.read(0x8000), 0x20, "MMC5 mode 2 16K bank from $5115 at $8000");
    checkEq(cart.read(0xA000), 0x28, "MMC5 mode 2 16K bank second half at $A000");
    checkEq(cart.read(0xC000), 0x28, "MMC5 mode 2 $5116 at $C000");

    // Mode 1: two 16 KiB banks; low register bit is ignored.
    cart.write(0x5100, 1);
    cart.write(0x5115, 0x83);
    checkEq(cart.read(0x8000), 0x20, "MMC5 mode 1 16K bank $5115>>1 at $8000");
    checkEq(cart.read(0xA000), 0x28, "MMC5 mode 1 16K bank second half");
    checkEq(cart.read(0xC000), 0x00, "MMC5 mode 1 $5117 maps last 16K bank at $C000");

    // Mode 0: 32 KiB bank selected by $5117 bits 6..2.
    cart.write(0x5100, 0);
    cart.write(0x5117, 0xBF);
    checkEq(cart.read(0x8000), 0xF0, "MMC5 mode 0 32K bank from $5117 at $8000");
    checkEq(cart.read(0xC000), 0x00, "MMC5 mode 0 32K bank second 16K at $C000");
    checkEq(cart.read(0xE000), 0x08, "MMC5 mode 0 32K bank fourth 8K at $E000");
    cart.write(0x5100, 3);

    // PRG RAM protect: writes need $5102=2 and $5103=1.
    cart.write(0x6000, 0x55);
    checkEq(cart.read(0x6000), 0x00, "MMC5 PRG RAM protected after power-up");
    cart.write(0x5102, 2);
    cart.write(0x5103, 1);
    cart.write(0x6000, 0x55);
    checkEq(cart.read(0x6000), 0x55, "MMC5 PRG RAM writable when protect allows");
    // $5114 with bit 7 clear maps PRG RAM into the $8000 window.
    cart.write(0x5114, 0x00);
    cart.write(0x8001, 0x66);
    checkEq(cart.read(0x6001), 0x66, "MMC5 $5114 bit7 clear maps PRG RAM window");
    checkEq(cart.read(0x8001), 0x66, "MMC5 PRG RAM read through PRG window");
    cart.write(0x5102, 0);
    cart.write(0x8002, 0x77);
    checkEq(cart.read(0x6002), 0x00, "MMC5 protect blocks PRG RAM writes in ROM window too");
    cart.write(0x5102, 2);

    // CHR modes. Mode 3 (power-up default): eight independent 1 KiB banks.
    cart.write(0x5101, 3);
    cart.write(0x5120, 4);
    cart.write(0x5121, 5);
    cart.write(0x5122, 6);
    cart.write(0x5123, 7);
    cart.write(0x5124, 8);
    cart.write(0x5125, 9);
    cart.write(0x5126, 10);
    cart.write(0x5127, 11);
    cart.setAccessType(PPU_ACCESS_BACKGROUND_PATTERN);
    checkEq(cart.readChr(0x0000), 0x24, "MMC5 1K CHR reg $5120 at $0000");
    checkEq(cart.readChr(0x0400), 0x25, "MMC5 1K CHR reg $5121 at $0400");
    checkEq(cart.readChr(0x0800), 0x26, "MMC5 1K CHR reg $5122 at $0800");
    checkEq(cart.readChr(0x0C00), 0x27, "MMC5 1K CHR reg $5123 at $0C00");
    checkEq(cart.readChr(0x1000), 0x28, "MMC5 1K CHR reg $5124 at $1000");
    checkEq(cart.readChr(0x1400), 0x29, "MMC5 1K CHR reg $5125 at $1400");
    checkEq(cart.readChr(0x1800), 0x2A, "MMC5 1K CHR reg $5126 at $1800");
    checkEq(cart.readChr(0x1C00), 0x2B, "MMC5 1K CHR reg $5127 at $1C00");

    // Mode 2: 2 KiB banks; register value is the 2 KiB bank number.
    cart.write(0x5101, 2);
    cart.write(0x5121, 10);
    cart.write(0x5125, 11);
    checkEq(cart.readChr(0x0000), 0x34, "MMC5 2K CHR $5121 at $0000");
    checkEq(cart.readChr(0x0400), 0x35, "MMC5 2K CHR second 1K");
    checkEq(cart.readChr(0x1000), 0x36, "MMC5 2K CHR $5125 at $1000");
    checkEq(cart.readChr(0x1400), 0x37, "MMC5 2K CHR $5125 second 1K");

    // Mode 1: 4 KiB banks.
    cart.write(0x5101, 1);
    cart.write(0x5123, 5);
    cart.write(0x5127, 6);
    checkEq(cart.readChr(0x0000), 0x34, "MMC5 4K CHR $5123 at $0000");
    checkEq(cart.readChr(0x0800), 0x36, "MMC5 4K CHR $5123 second 2K");
    checkEq(cart.readChr(0x1000), 0x38, "MMC5 4K CHR $5127 at $1000");
    checkEq(cart.readChr(0x1C00), 0x3B, "MMC5 4K CHR $5127 end");

    // Mode 0: one 8 KiB bank via $5127.
    cart.write(0x5101, 0);
    cart.write(0x5127, 2);
    checkEq(cart.readChr(0x0000), 0x30, "MMC5 8K CHR $5127 at $0000");
    checkEq(cart.readChr(0x1C00), 0x37, "MMC5 8K CHR $5127 at $1C00");

    // Background registers $5128-$512B are used when 8x16 sprites are on.
    PpuNes ppu;
    ppu.setPpuBus(cart.getPpuBus());
    ppu.setMirroring(cart.getMirroring());
    cart.setPpu(&ppu);
    while (ppu.isWarmup()) {
        ppu.tick();
    }
    ppu.writeRegister(0x2000, 0x20);
    cart.write(0x5101, 3);
    cart.write(0x5120, 4);
    cart.write(0x5128, 12);
    cart.setAccessType(PPU_ACCESS_BACKGROUND_PATTERN);
    checkEq(cart.readChr(0x0000), 0x2C, "MMC5 8x16 BG uses $5128 bank");
    checkEq(cart.readChr(0x1000), 0x2C, "MMC5 8x16 BG $1000 uses same $5128 bank");
    cart.setAccessType(PPU_ACCESS_SPRITE_PATTERN);
    checkEq(cart.readChr(0x0000), 0x24, "MMC5 8x16 sprite uses $5120 bank");
    // PPUDATA uses whichever register set was written most recently.
    cart.setAccessType(PPU_ACCESS_DATA);
    checkEq(cart.readChr(0x0000), 0x2C, "MMC5 PPUDATA uses last written BG register set");
    cart.write(0x5120, 4);
    checkEq(cart.readChr(0x0000), 0x24, "MMC5 PPUDATA uses last written sprite set");
    ppu.writeRegister(0x2000, 0x00);

    // Multiplier $5205/$5206.
    cart.write(0x5205, 20);
    cart.write(0x5206, 30);
    checkEq(cart.read(0x5205), 0x58, "MMC5 multiplier product low byte");
    checkEq(cart.read(0x5206), 0x02, "MMC5 multiplier product high byte");

    // ExRAM modes and nametable mapping.
    cart.write(0x5104, 2);
    cart.write(0x5C00, 0xAB);
    cart.write(0x5C10, 0xCD);
    checkEq(cart.read(0x5C00), 0xAB, "MMC5 ExRAM mode 2 CPU read/write");
    cart.write(0x5105, 0x02); // quadrant 0 -> ExRAM, others CIRAM 0
    cart.write(0x5104, 0);
    checkEq(cart.read(0x5C00), 0x00, "MMC5 ExRAM mode 0 CPU reads return 0");
    uint8_t value = 0;
    check(cart.readNametable(0x2000, &value), "MMC5 handles nametable read");
    checkEq(value, 0xAB, "MMC5 nametable mapped to ExRAM");
    cart.writeNametable(0x2010, 0xEF);
    cart.write(0x5104, 2);
    checkEq(cart.read(0x5C10), 0xEF, "MMC5 PPU write through mapped ExRAM");
    cart.write(0x5104, 0);

    // CIRAM page mapping.
    ppu.writeCiram(0x0400 + 0x20, 0x77);
    cart.write(0x5105, 0x01); // quadrant 0 -> CIRAM page 1
    cart.readNametable(0x2020, &value);
    checkEq(value, 0x77, "MMC5 nametable mapped to CIRAM page 1");
    ppu.writeCiram(0x0020, 0x78);
    cart.write(0x5105, 0x00); // quadrant 0 -> CIRAM page 0
    cart.readNametable(0x2020, &value);
    checkEq(value, 0x78, "MMC5 nametable mapped to CIRAM page 0");

    // Fill mode tile and attribute.
    cart.write(0x5105, 0x03);
    cart.write(0x5106, 0x5A);
    cart.write(0x5107, 2);
    cart.setAccessType(PPU_ACCESS_BACKGROUND_NAMETABLE);
    cart.readNametable(0x2000, &value);
    checkEq(value, 0x5A, "MMC5 fill-mode nametable returns fill tile");
    cart.setAccessType(PPU_ACCESS_BACKGROUND_ATTRIBUTE);
    cart.readNametable(0x23C0, &value);
    checkEq(value, 0xAA, "MMC5 fill-mode attribute returns replicated fill color");
    cart.setAccessType(PPU_ACCESS_OTHER);
    cart.writeNametable(0x2000, 0x12);
    cart.setAccessType(PPU_ACCESS_BACKGROUND_NAMETABLE);
    cart.readNametable(0x2000, &value);
    checkEq(value, 0x5A, "MMC5 fill-mode nametable writes ignored");

    // Extended attributes: mode 1 supplies palette from bits 6-7 and a 4 KiB
    // CHR bank from bits 0-5 plus $5130 high bits.
    cart.write(0x5104, 2);
    cart.write(0x5C20, (uint8_t)((2 << 6) | 5));
    cart.write(0x5104, 1);
    cart.write(0x5105, 0x00);
    cart.write(0x5130, 1);
    cart.setAccessType(PPU_ACCESS_BACKGROUND_NAMETABLE);
    cart.readNametable(0x2020, &value);
    checkEq(value, 0x78, "MMC5 extended attr NT data comes from mapped CIRAM");
    cart.setAccessType(PPU_ACCESS_BACKGROUND_ATTRIBUTE);
    cart.readNametable(0x23C0, &value);
    checkEq(value, 0xAA, "MMC5 extended attribute supplies palette 2");
    cart.setAccessType(PPU_ACCESS_BACKGROUND_PATTERN);
    checkEq(cart.readChr(0x0000), 0x34,
            "MMC5 extended attribute selects 4K CHR bank 0x45");
    cart.write(0x5104, 0);

    // PCM status/IRQ and pulse status.
    cart.setAccessType(PPU_ACCESS_OTHER);
    IrqCapture capture;
    capture.line = false;
    cart.setIrqCallback([](void *ctx, bool asserted) {
        static_cast<IrqCapture *>(ctx)->line = asserted;
    }, &capture);
    cart.write(0x5010, 0x80);
    cart.write(0x5011, 0x40);
    check(!capture.line, "MMC5 PCM nonzero write does not IRQ");
    cart.write(0x5011, 0x00);
    check(capture.line, "MMC5 PCM zero write asserts IRQ");
    checkEq(cart.read(0x5010) & 0x80, 0x80, "MMC5 $5010 read reports PCM IRQ");
    check(!capture.line, "MMC5 $5010 read acknowledges PCM IRQ");
    checkEq(cart.read(0x5010) & 0x80, 0, "MMC5 PCM IRQ clear after acknowledge");
    cart.write(0x5010, 0x81);
    // Read-mode PCM: zero byte read from $8000-$BFFF trips IRQ and updates DAC.
    cart.write(0x5100, 3);
    cart.write(0x5114, 0x9E); // bank 30 first byte is 0x00
    checkEq(cart.read(0x8000), 0x00, "MMC5 bank 30 first byte zero");
    check(capture.line, "MMC5 PCM read-mode zero byte asserts IRQ");
    cart.read(0x5010);
    check(!capture.line, "MMC5 PCM read-mode IRQ acknowledged");
    // Pulse status enable/length.
    cart.write(0x5015, 0x03);
    checkEq(cart.read(0x5015) & 3, 0, "MMC5 pulse status zero before length load");
    cart.write(0x5000, 0xBF); // duty 2, halt, constant volume 15
    cart.write(0x5002, 0x80);
    cart.write(0x5003, 0x08); // length index 1 -> 254
    checkEq(cart.read(0x5015) & 1, 1, "MMC5 pulse 1 status set after length load");
    cart.write(0x5004, 0xBF);
    cart.write(0x5006, 0x80);
    cart.write(0x5007, 0x08);
    checkEq(cart.read(0x5015) & 2, 2, "MMC5 pulse 2 status set after length load");
    cart.write(0x5015, 0x00);
    checkEq(cart.read(0x5015) & 3, 0, "MMC5 $5015 disable clears pulse lengths");

    // MMC5 scanline IRQ from PPU scanline detection.
    ppu.writeRegister(0x2001, 0x08);
    cart.write(0x5203, 1);
    cart.write(0x5204, 0x80);
    capture.line = false;
    for (int i = 0; i < 120000 && !capture.line; i++) {
        ppu.tick();
    }
    check(capture.line, "MMC5 scanline IRQ asserts at compare line");
    uint8_t status = cart.read(0x5204);
    checkEq(status & 0x40, 0x40, "MMC5 $5204 in-frame flag set");
    check(!capture.line, "MMC5 $5204 read acknowledges pending IRQ");
    cart.write(0x5204, 0x00);
}


static void testMapper19Namco163() {
    // 128 KiB PRG (16 8 KiB banks), 128 KiB CHR (128 1 KiB banks).
    std::vector<uint8_t> rom = makeMappedRom(8, 16, 19, 0x10, 0x40);
    Cartridge cart;
    check(cart.loadData(&rom[0], rom.size()), "load mapper 19 Namco 163");
    checkEq(cart.getMapper(), 19, "mapper 19 number");
    check(cart.hasChrRam() == false, "Namco 163 uses CHR ROM");
    checkEq(cart.read(0x8000), 0x10, "N163 power-up PRG bank 0 at $8000");
    checkEq(cart.read(0xA000), 0x10, "N163 power-up PRG bank 0 at $A000");
    checkEq(cart.read(0xC000), 0x10, "N163 power-up PRG bank 0 at $C000");
    checkEq(cart.read(0xE000), 0x88, "N163 last bank fixed at $E000");

    // Three switchable 8 KiB PRG banks and one fixed last bank.
    cart.write(0xE000, 0x02);
    cart.write(0xE800, 0x05);
    cart.write(0xF000, 0x07);
    checkEq(cart.read(0x8000), 0x20, "N163 $E000 selects PRG bank at $8000");
    checkEq(cart.read(0xA000), 0x38, "N163 $E800 selects PRG bank at $A000");
    checkEq(cart.read(0xC000), 0x48, "N163 $F000 selects PRG bank at $C000");
    checkEq(cart.read(0xE000), 0x88, "N163 fixed last bank unchanged");
    cart.write(0xE000, 0x3E);
    cart.write(0xE800, 0x3F);
    cart.write(0xF000, 0x3D);
    checkEq(cart.read(0x8000), 0x80, "N163 out-of-range PRG bank list wraps");
    checkEq(cart.read(0xA000), 0x88, "N163 out-of-range PRG bank list wraps last");
    checkEq(cart.read(0xC000), 0x78, "N163 out-of-range PRG bank list wraps $F000");
    cart.write(0xE000, 0x00);
    cart.write(0xE800, 0x00);
    cart.write(0xF000, 0x00);

    // Eight 1 KiB CHR banks at PPU $0000-$1FFF.
    const uint16_t chrRegs[8] = {
        0x8000, 0x8800, 0x9000, 0x9800,
        0xA000, 0xA800, 0xB000, 0xB800
    };
    for (int i = 0; i < 8; i++) {
        cart.write(chrRegs[i], (uint8_t)(5 + i));
        checkEq(cart.readChr((uint16_t)(i * 0x0400)),
                (uint32_t)(0x40 + 5 + i), "N163 1K CHR bank mapping");
    }

    PpuNes ppu;
    ppu.setPpuBus(cart.getPpuBus());
    ppu.setMirroring(cart.getMirroring());
    cart.setPpu(&ppu);
    while (ppu.isWarmup()) {
        ppu.tick();
    }

    // $E0-$FF values select CIRAM when $E800 bits 6/7 are clear.
    cart.write(0x8000, 0xE0);
    ppu.writeCiram(0x0123, 0xAB);
    checkEq(cart.readChr(0x0123), 0xAB, "N163 $E0 CHR maps CIRAM page 0");
    cart.writeChr(0x0222, 0xCD);
    checkEq(ppu.readCiram(0x0222), 0xCD, "N163 CIRAM pattern page writable");
    cart.write(0x8800, 0xE1);
    ppu.writeCiram(0x0400 + 0x0234, 0x77);
    checkEq(cart.readChr(0x0400 + 0x0234), 0x77,
            "N163 $E1 CHR maps CIRAM page 1");

    // Setting $E800 bit 6/7 makes $E0-$FF use the last CHR banks instead.
    cart.write(0xE800, 0x40);
    cart.write(0x8000, 0xE5); // 0xE5 & 0x7F = 0x65 = bank 101
    checkEq(cart.readChr(0x0000), 0xA5, "N163 $E800.6 CHR bank from $E0-$FF");
    cart.write(0xE800, 0x80);
    cart.write(0xA000, 0xE2); // 0xE2 & 0x7F = 0x62 = bank 98
    checkEq(cart.readChr(0x1000), 0xA2, "N163 $E800.7 CHR bank from $E0-$FF");
    cart.write(0xE800, 0x00);
    cart.write(0xA000, 0xE2);
    ppu.writeCiram(0x0040, 0x55);
    checkEq(cart.readChr(0x1040), 0x55,
            "N163 high half CIRAM pattern mapping");

    // Four nametable pages at PPU $2000-$2FFF map to CHR or CIRAM.
    cart.write(0xC000, 0x05);
    cart.write(0xC800, 0x07);
    uint8_t value = 0;
    check(cart.readNametable(0x2000, &value), "N163 handles nametable read");
    checkEq(value, 0x45, "N163 $C000 maps CHR bank to $2000");
    cart.readNametable(0x2400, &value);
    checkEq(value, 0x47, "N163 $C800 maps CHR bank to $2400");
    cart.write(0xD000, 0xE0);
    cart.write(0xD800, 0xE1);
    ppu.writeCiram(0x0050, 0x99);
    ppu.writeCiram(0x0400 + 0x0060, 0x66);
    cart.readNametable(0x2850, &value);
    checkEq(value, 0x99, "N163 nametable $2800 maps CIRAM page 0");
    cart.readNametable(0x2C60, &value);
    checkEq(value, 0x66, "N163 nametable $2C00 maps CIRAM page 1");
    cart.writeNametable(0x2860, 0x77);
    checkEq(ppu.readCiram(0x0060), 0x77, "N163 nametable write reaches CIRAM");
    cart.writeNametable(0x2000, 0x11);
    cart.readNametable(0x2000, &value);
    checkEq(value, 0x45, "N163 nametable write to CHR ROM ignored");

    // External 8 KiB PRG RAM write protection per 2 KiB region.
    cart.write(0x6000, 0x11);
    checkEq(cart.read(0x6000), 0x00, "N163 PRG RAM read-only after reset");
    cart.write(0xF800, 0x40);
    cart.write(0x6000, 0x11);
    cart.write(0x6800, 0x22);
    cart.write(0x7000, 0x33);
    cart.write(0x7800, 0x44);
    checkEq(cart.read(0x6000), 0x11, "N163 $F800=$40 enables all PRG RAM");
    checkEq(cart.read(0x6800), 0x22, "N163 PRG RAM region 1 writable");
    cart.write(0xF800, 0x41);
    cart.write(0x6000, 0xAA);
    cart.write(0x6800, 0x55);
    checkEq(cart.read(0x6000), 0x11, "N163 $F800=$41 protects region 0");
    checkEq(cart.read(0x6800), 0x55, "N163 $F800=$41 leaves region 1 writable");
    cart.write(0xF800, 0x4E);
    cart.write(0x6000, 0x66);
    cart.write(0x6800, 0x77);
    checkEq(cart.read(0x6000), 0x66, "N163 $F800=$4E allows region 0");
    checkEq(cart.read(0x6800), 0x55, "N163 $F800=$4E protects region 1");
    cart.write(0xF800, 0x4F);
    cart.write(0x6000, 0x88);
    checkEq(cart.read(0x6000), 0x66, "N163 $F800=$4F protects every region");
    cart.write(0xF800, 0x00);
    cart.write(0x6000, 0x88);
    checkEq(cart.read(0x6000), 0x66, "N163 bad $F800 key protects all RAM");

    // Internal 128-byte sound RAM data port and auto-increment.
    cart.write(0xF800, 0x02);
    cart.write(0x4800, 0xAA);
    cart.write(0x4800, 0xBB);
    checkEq(cart.read(0x4800), 0xBB, "N163 data port writes fixed address");
    cart.write(0xF800, 0x83);
    cart.write(0x4800, 0x11);
    cart.write(0x4800, 0x22);
    cart.write(0xF800, 0x03);
    checkEq(cart.read(0x4800), 0x11, "N163 auto-increment writes address 3");
    cart.write(0xF800, 0x04);
    checkEq(cart.read(0x4800), 0x22, "N163 auto-increment writes address 4");
    cart.write(0xF800, 0xFE);
    cart.write(0x4800, 0xA1);
    cart.write(0x4800, 0xA2);
    cart.write(0x4800, 0xA3);
    cart.write(0xF800, 0x7E);
    checkEq(cart.read(0x4800), 0xA1, "N163 auto-increment stores at $7E");
    cart.write(0xF800, 0x7F);
    checkEq(cart.read(0x4800), 0xA3, "N163 auto-increment stops at $7F");

    // 15-bit CPU-cycle IRQ up-counter.
    IrqCapture capture;
    capture.line = false;
    cart.setIrqCallback([](void *ctx, bool asserted) {
        static_cast<IrqCapture *>(ctx)->line = asserted;
    }, &capture);
    cart.write(0x5000, 0x00);
    cart.write(0x5800, 0x80);
    for (int i = 0; i < 10; i++) {
        cart.fallingEdgeCommon();
    }
    checkEq(cart.read(0x5000), 0x0A, "N163 IRQ counter low increments per CPU cycle");
    checkEq(cart.read(0x5800), 0x00, "N163 IRQ counter high initial low");
    check(!capture.line, "N163 IRQ not asserted before overflow");
    // Set 0x7FFC with enable, then reach 0x7FFF and stop.
    cart.write(0x5000, 0xFC);
    cart.write(0x5800, 0xFF);
    check(!capture.line, "N163 IRQ write acknowledges pending");
    for (int i = 0; i < 3; i++) {
        cart.fallingEdgeCommon();
    }
    check(capture.line, "N163 IRQ asserts at $7FFF");
    checkEq(cart.read(0x5000), 0xFF, "N163 stopped counter low reads $FF");
    checkEq(cart.read(0x5800), 0x7F, "N163 stopped counter high reads $7F");
    check(capture.line, "N163 IRQ read does not acknowledge");
    cart.fallingEdgeCommon();
    checkEq(cart.read(0x5000), 0xFF, "N163 counter stops at $7FFF");
    cart.write(0x5000, 0x00);
    check(!capture.line, "N163 write $5000 acknowledges IRQ");
    cart.write(0x5800, 0x80);
    checkEq(cart.read(0x5800), 0x00, "N163 write $5800 resets high byte");
    cart.write(0x5800, 0x00);

    // Expansion audio: one channel, sample advances one position per update.
    Cartridge audioCart;
    check(audioCart.loadData(&rom[0], rom.size()), "load mapper 19 audio test ROM");
    audioCart.write(0xE000, 0x00); // sound running, PRG bank 0
    audioCart.write(0xF800, 0xF8); // auto-increment at $78
    audioCart.write(0x4800, 0x00); // low frequency
    audioCart.write(0x4800, 0x00); // low phase
    audioCart.write(0x4800, 0x01); // mid frequency = 0x000100
    audioCart.write(0x4800, 0x00); // mid phase
    audioCart.write(0x4800, 0x01); // high frequency bit0, length 256
    audioCart.write(0x4800, 0x00); // high phase
    audioCart.write(0x4800, 0x00); // wave address
    audioCart.write(0x4800, 0x0F); // volume 15, one enabled channel
    audioCart.write(0xF800, 0x80); // auto-increment at $00
    audioCart.write(0x4800, 0xF0); // sample 0 = 0, sample 1 = 15
    audioCart.write(0x4800, 0x00); // sample 2 = 0, sample 3 = 0
    check(audioCart.getExpansionAudioMix() == 0.0f, "N163 quiet before channel update");
    for (int i = 0; i < 14; i++) {
        audioCart.fallingEdgeCommon();
    }
    check(audioCart.getExpansionAudioMix() == 0.0f, "N163 no update before 15 CPU cycles");
    audioCart.fallingEdgeCommon();
    float mix = audioCart.getExpansionAudioMix();
    check(mix > 0.2f, "N163 channel outputs positive sample at position 1");
    audioCart.write(0xF800, 0x7B);
    checkEq(audioCart.read(0x4800), 0x01, "N163 phase middle byte stored back");
    for (int i = 0; i < 15; i++) {
        audioCart.fallingEdgeCommon();
    }
    mix = audioCart.getExpansionAudioMix();
    check(mix < -0.2f, "N163 channel outputs negative sample at position 2");
    audioCart.write(0xE000, 0x40);
    check(audioCart.getExpansionAudioMix() == 0.0f, "N163 $E000.6 mutes expansion audio");
    audioCart.write(0xE000, 0x00);

    // CHR-RAM variant: NT and CHR share the 8 KiB RAM backing.
    std::vector<uint8_t> ramRom = makeMappedRom(2, 0, 19, 0x10, 0);
    Cartridge ramCart;
    check(ramCart.loadData(&ramRom[0], ramRom.size()), "load mapper 19 with CHR RAM");
    check(ramCart.hasChrRam(), "N163 CHR RAM configuration");
    ramCart.write(0x8000, 0x03);
    ramCart.writeChr(0x0123, 0x5A);
    checkEq(ramCart.readChr(0x0123), 0x5A, "N163 CHR RAM bank writable");
    ramCart.write(0x9000, 0x02);
    ramCart.write(0xC000, 0x02);
    ramCart.writeNametable(0x2050, 0x66);
    uint8_t ntValue = 0;
    ramCart.readNametable(0x2050, &ntValue);
    checkEq(ntValue, 0x66, "N163 CHR-RAM nametable write/read");
    checkEq(ramCart.readChr(0x0850), 0x66,
            "N163 CHR-RAM nametable shares CHR RAM bank");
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
    testNrom128AndMirroring();
    testNrom256MirroringAndChrRam();
    testMapper1Mmc1();
    testMapper4Mmc3();
    testMapper5Mmc5();
    testMapper19Namco163();
    testMapper2Uxrom();
    testMapper3Cnrom();
    testMapper7Axrom();
    testMapper71Codemasters();
    testTrainerAndErrors();
    testControllerReads();

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
