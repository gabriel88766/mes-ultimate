#include "cpu6502.hpp"
#include "masterclock.hpp"
#include "ppu_nes.hpp"
#include "oam_dma.hpp"
#include "nes_bus.hpp"
#include "apu_nes.hpp"

#include <cstdio>
#include <cstring>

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

class PpuHarness {
public:
    PpuNes ppu;
    void tick(int count) {
        for (int i = 0; i < count; i++) {
            ppu.tick();
        }
    }
    void skipWarmup() {
        int guard = 0;
        while (ppu.isWarmup() && guard < 200000) {
            ppu.tick();
            guard++;
        }
        check(!ppu.isWarmup(), "warmup finishes");
    }
    void writeData(uint16_t address, const uint8_t *data, int count) {
        ppu.readRegister(0x2002);
        ppu.writeRegister(0x2006, (uint8_t)(address >> 8));
        ppu.writeRegister(0x2006, (uint8_t)(address & 0xFF));
        ppu.tick();
        for (int i = 0; i < count; i++) {
            ppu.writeRegister(0x2007, data[i]);
        }
    }
    void writeByte(uint16_t address, uint8_t value) {
        writeData(address, &value, 1);
    }
};

static void testPowerUpAndWarmup() {
    PpuHarness h;
    checkEq(h.ppu.getCtrl(), 0, "reset ctrl");
    checkEq(h.ppu.getMask(), 0, "reset mask");
    checkEq(h.ppu.getScanline(), 0, "reset scanline");
    checkEq(h.ppu.getDot(), 0, "reset dot");
    checkEq(h.ppu.getT(), 0, "reset t");
    checkEq(h.ppu.getFineX(), 0, "reset fine x");
    check(!h.ppu.getWriteLatch(), "reset write latch");
    check(h.ppu.isWarmup(), "warmup active after reset");
    check(!h.ppu.isRenderingEnabled(), "rendering off after reset");

    h.ppu.writeRegister(0x2000, 0x80);
    h.ppu.writeRegister(0x2001, 0x1E);
    h.ppu.writeRegister(0x2005, 0x7D);
    h.ppu.writeRegister(0x2005, 0x5E);
    h.ppu.writeRegister(0x2006, 0x3F);
    h.ppu.writeRegister(0x2006, 0x00);
    checkEq(h.ppu.getCtrl(), 0, "warmup ignores ctrl");
    checkEq(h.ppu.getMask(), 0, "warmup ignores mask");
    checkEq(h.ppu.getT(), 0, "warmup ignores scroll/address");
    check(!h.ppu.getWriteLatch(), "warmup ignores write latch");

    h.ppu.writeRegister(0x2003, 0x42);
    checkEq(h.ppu.getOamAddr(), 0x42, "oamaddr works during warmup");
    h.ppu.writeRegister(0x2004, 0xA5);
    checkEq(h.ppu.getOamAddr(), 0x43, "oamdata increments during warmup");
    checkEq(h.ppu.getOamData(0x42), 0xA1, "oamdata write during warmup");

    int guard = 0;
    while (h.ppu.isWarmup() && guard < 200000) {
        h.ppu.tick();
        guard++;
    }
    check(!h.ppu.isWarmup(), "warmup eventually ends");
    check(guard > 241 * 341 && guard < 261 * 341 + 10, "warmup duration near first pre-render");

    h.ppu.writeRegister(0x2000, 0x03);
    checkEq(h.ppu.getCtrl(), 0x03, "ctrl write after warmup");
    h.ppu.writeRegister(0x2001, 0x1E);
    checkEq(h.ppu.getMask(), 0x1E, "mask write after warmup");
}

static void testStatusNmiAndTiming() {
    PpuHarness h;
    h.skipWarmup();

    checkEq(h.ppu.getScanline(), 261, "after warmup on pre-render");
    check(!h.ppu.isNmiLine(), "nmi idle after warmup");

    struct NmiCounter {
        int rising;
        int falling;
        bool state;
    } counter;
    counter.rising = 0;
    counter.falling = 0;
    counter.state = false;
    h.ppu.setNmiCallback([](void *ctx, bool asserted) {
        NmiCounter *c = static_cast<NmiCounter *>(ctx);
        if (asserted && !c->state) {
            c->rising++;
        }
        if (!asserted && c->state) {
            c->falling++;
        }
        c->state = asserted;
    }, &counter);

    h.ppu.writeRegister(0x2000, 0x80);
    int guard = 0;
    while ((h.ppu.getStatus() & 0x80) == 0 && guard < 100000) {
        h.ppu.tick();
        guard++;
    }
    check(guard < 100000, "vblank flag set");
    checkEq(h.ppu.getScanline(), 241, "vblank scanline");
    checkEq(h.ppu.getDot(), 2, "vblank flag set at dot 1");
    check(h.ppu.isNmiLine(), "nmi line asserted at vblank");
    checkEq(counter.rising, 1, "one nmi rising edge");

    uint8_t status = h.ppu.readRegister(0x2002);
    check((status & 0x80) != 0, "status read returns vblank");
    check(!h.ppu.isNmiLine(), "status read clears nmi line");
    checkEq(counter.falling, 1, "one nmi falling edge after status read");
    check((h.ppu.getStatus() & 0x80) == 0, "vblank cleared by read");
    checkEq(counter.rising, 1, "status read does not create extra nmi");

    h.ppu.writeRegister(0x2000, 0x00);
    h.ppu.writeRegister(0x2000, 0x80);
    check(!h.ppu.isNmiLine(), "nmi stays low with vblank clear");

    h.ppu.tick();
    guard = 0;
    while ((h.ppu.getStatus() & 0x80) == 0 && guard < 100000) {
        h.ppu.tick();
        guard++;
    }
    check(guard < 100000, "second vblank");
    int before = counter.rising;
    h.ppu.writeRegister(0x2000, 0x00);
    check(!h.ppu.isNmiLine(), "clearing nmi enable deasserts line");
    h.ppu.writeRegister(0x2000, 0x80);
    check(h.ppu.isNmiLine(), "setting nmi enable during vblank reasserts line");
    checkEq(counter.rising, before + 1, "toggling nmi enable generates nmi edge");
    h.ppu.readRegister(0x2002);
    h.ppu.tick();

    guard = 0;
    while ((h.ppu.getStatus() & 0x80) == 0 && guard < 100000) {
        h.ppu.tick();
        guard++;
    }
    check(guard < 100000, "third vblank set");
    check((h.ppu.getStatus() & 0x80) != 0, "vblank set before pre-render");
    check(h.ppu.isNmiLine(), "nmi asserted before pre-render");
    guard = 0;
    while (!(h.ppu.getScanline() == 261 && h.ppu.getDot() == 2) && guard < 100000) {
        h.ppu.tick();
        guard++;
    }
    check(guard < 100000, "reached pre-render");
    check((h.ppu.getStatus() & 0x80) == 0, "vblank cleared at pre-render dot 1");
    check(!h.ppu.isNmiLine(), "nmi line clear after pre-render");
}

static void testStatusReadRace() {
    {
        PpuHarness h;
        h.skipWarmup();
        h.ppu.writeRegister(0x2000, 0x80);
        while (!(h.ppu.getScanline() == 241 && h.ppu.getDot() == 1)) {
            h.ppu.tick();
        }
        uint8_t before = h.ppu.readRegister(0x2002);
        check((before & 0x80) == 0, "one clock before vblank reads clear");
        h.ppu.tick();
        check((h.ppu.getStatus() & 0x80) == 0, "read before vblank suppresses flag");
        check(!h.ppu.isNmiLine(), "read before vblank suppresses nmi");
    }
    {
        PpuHarness h;
        h.skipWarmup();
        h.ppu.writeRegister(0x2000, 0x80);
        while ((h.ppu.getStatus() & 0x80) == 0) {
            h.ppu.tick();
        }
        uint8_t after = h.ppu.readRegister(0x2002);
        check((after & 0x80) != 0, "read after vblank sees set");
        check((h.ppu.getStatus() & 0x80) == 0, "read after vblank clears flag");
        check(!h.ppu.isNmiLine(), "read after vblank suppresses nmi output");
    }
}

static void testScrollRegisters() {
    PpuHarness h;
    h.skipWarmup();
    h.ppu.writeRegister(0x2000, 0x03);
    h.ppu.writeRegister(0x2005, 0x7D);
    h.ppu.writeRegister(0x2005, 0x5E);
    checkEq(h.ppu.getFineX(), 5, "scroll fine x");
    checkEq(h.ppu.getT(), 0x6D6F, "scroll t composition");
    check(!h.ppu.getWriteLatch(), "scroll toggles write latch twice");

    h.ppu.writeRegister(0x2006, 0x3D);
    checkEq(h.ppu.getT(), 0x3D6F, "ppuaddr first write keeps low byte and clears bit 14");
    check(h.ppu.getWriteLatch(), "ppuaddr first sets write latch");
    h.ppu.writeRegister(0x2006, 0xF0);
    checkEq(h.ppu.getT(), 0x3DF0, "ppuaddr second updates low byte");
    check(!h.ppu.getWriteLatch(), "ppuaddr second clears write latch");
    uint16_t oldV = h.ppu.getV();
    check(oldV != 0x3DF0, "ppuaddr second does not copy v immediately");
    h.ppu.tick();
    checkEq(h.ppu.getV(), 0x3DF0, "ppuaddr second copies t to v after a tick");

    uint8_t status = h.ppu.readRegister(0x2002);
    check((status & 0x80) == 0, "status read clears w");
    h.ppu.writeRegister(0x2005, 0x10);
    checkEq(h.ppu.getT() & 0x001F, 2, "scroll first write after status read");
    check(h.ppu.getWriteLatch(), "status read reset scroll latch");

    h.ppu.writeRegister(0x2006, 0xFF);
    h.ppu.writeRegister(0x2006, 0xFF);
    checkEq(h.ppu.getT(), 0x3FFF, "ppuaddr only uses low 6 bits of high byte");
    h.ppu.tick();
    checkEq(h.ppu.getV() & 0x3FFF, 0x3FFF, "v sixteen bit limited to 15 bits value");
}

static void testPpuMemoryAndRegisters() {
    PpuHarness h;
    h.skipWarmup();
    h.ppu.setMirroring(PPU_MIRROR_HORIZONTAL);
    h.ppu.writeRegister(0x2001, 0x00);

    h.writeByte(0x2000, 0x11);
    checkEq(h.ppu.getVram(0x2000), 0x11, "nametable write $2000");
    h.writeByte(0x2400, 0x22);
    h.writeByte(0x2800, 0x33);
    h.writeByte(0x2C00, 0x44);
    checkEq(h.ppu.getVram(0x2000), 0x33, "horizontal mirror $2000/$2800 share");
    checkEq(h.ppu.getVram(0x2800), 0x33, "horizontal mirror $2800 mirrors $2000");
    checkEq(h.ppu.getVram(0x2400), 0x44, "horizontal mirror $2400/$2C00 share");
    checkEq(h.ppu.getVram(0x2C00), 0x44, "horizontal mirror $2C00 mirrors $2400");
    checkEq(h.ppu.getVram(0x3000), 0x33, "nametable mirror through $3000");

    h.ppu.setMirroring(PPU_MIRROR_VERTICAL);
    h.writeByte(0x2000, 0x21);
    h.writeByte(0x2400, 0x22);
    h.writeByte(0x2800, 0x23);
    h.writeByte(0x2C00, 0x24);
    checkEq(h.ppu.getVram(0x2000), 0x22, "vertical mirror $2000/$2400 share");
    checkEq(h.ppu.getVram(0x2400), 0x22, "vertical mirror $2400 mirrors $2000");
    checkEq(h.ppu.getVram(0x2800), 0x24, "vertical mirror $2800/$2C00 share");
    checkEq(h.ppu.getVram(0x2C00), 0x24, "vertical mirror $2C00 mirrors $2800");

    h.ppu.setMirroring(PPU_MIRROR_SINGLE_LOWER);
    h.writeByte(0x2000, 0x31);
    h.writeByte(0x2400, 0x32);
    checkEq(h.ppu.getVram(0x2400), 0x32, "single lower all maps first");
    h.ppu.setMirroring(PPU_MIRROR_SINGLE_UPPER);
    h.writeByte(0x2000, 0x41);
    h.writeByte(0x2400, 0x42);
    checkEq(h.ppu.getVram(0x2000), 0x42, "single upper all maps second");
    h.ppu.setMirroring(PPU_MIRROR_FOUR);
    h.writeByte(0x2000, 0x51);
    h.writeByte(0x2400, 0x52);
    h.writeByte(0x2800, 0x53);
    h.writeByte(0x2C00, 0x54);
    checkEq(h.ppu.getVram(0x2000), 0x51, "four screen maps first");
    checkEq(h.ppu.getVram(0x2400), 0x52, "four screen maps second");
    checkEq(h.ppu.getVram(0x2800), 0x53, "four screen maps third");
    checkEq(h.ppu.getVram(0x2C00), 0x54, "four screen maps fourth");

    h.writeByte(0x0000, 0xA5);
    h.writeByte(0x1FFF, 0x5A);
    checkEq(h.ppu.getVram(0x0000), 0xA5, "chr ram write/read 0");
    checkEq(h.ppu.getVram(0x1FFF), 0x5A, "chr ram write/read 1fff");

    h.ppu.writeRegister(0x2000, 0x00);
    h.writeByte(0x2000, 0x99);
    h.ppu.readRegister(0x2002);
    h.ppu.writeRegister(0x2006, 0x20);
    h.ppu.writeRegister(0x2006, 0x00);
    h.ppu.tick();
    uint8_t first = h.ppu.readRegister(0x2007);
    uint8_t second = h.ppu.readRegister(0x2007);
    checkEq(first, 0, "ppudata returns old buffer first");
    checkEq(second, 0x99, "ppudata returns buffered data second");
    checkEq(h.ppu.getV(), 0x2002, "ppudata increments v by 1");

    h.ppu.writeRegister(0x2000, 0x04);
    h.writeByte(0x2000, 0x77);
    checkEq(h.ppu.getVram(0x2000), 0x77, "ppudata increment 32 write address");
    checkEq(h.ppu.getV(), 0x2020, "ppudata increment 32 changes v by 32");
    h.ppu.writeRegister(0x2000, 0x00);

    h.ppu.writeRegister(0x2002, 0x00);
    h.writeByte(0x3F00, 0x21);
    h.writeByte(0x3F01, 0x15);
    checkEq(h.ppu.getPalette(0), 0x21, "palette entry 0");
    checkEq(h.ppu.getPalette(1), 0x15, "palette entry 1");
    h.writeByte(0x3F10, 0x30);
    checkEq(h.ppu.getPalette(0), 0x30, "$3F10 mirrors $3F00");

    h.ppu.writeRegister(0x2002, 0xC5);
    h.ppu.readRegister(0x2002);
    h.ppu.writeRegister(0x2006, 0x3F);
    h.ppu.writeRegister(0x2006, 0xC0);
    h.ppu.tick();
    uint8_t palOld = h.ppu.readRegister(0x2007);
    checkEq(palOld & 0x3F, 0x30, "palette read is immediate and mirrors");
    check((palOld & 0xC0) == 0xC0, "palette read top bits come from open bus");
    h.ppu.writeRegister(0x2001, 0x01);
    h.ppu.readRegister(0x2002);
    h.ppu.writeRegister(0x2006, 0x3F);
    h.ppu.writeRegister(0x2006, 0x01);
    h.ppu.tick();
    uint8_t palGrey = h.ppu.readRegister(0x2007);
    checkEq(palGrey & 0x3F, 0x10, "greyscale palette read masks color");
    h.ppu.writeRegister(0x2001, 0x00);
    checkEq(h.ppu.getPalette(1), 0x15, "greyscale palette read preserves data");

    h.ppu.writeRegister(0x2001, 0x00);
    h.writeByte(0x2F00, 0x5C);
    h.ppu.readRegister(0x2002);
    h.ppu.writeRegister(0x2006, 0x3F);
    h.ppu.writeRegister(0x2006, 0x00);
    h.ppu.tick();
    h.ppu.readRegister(0x2007);
    checkEq(h.ppu.getVram(0x2F00), 0x5C, "palette underlying address is nametable mirror");
    h.ppu.readRegister(0x2002);
    h.ppu.writeRegister(0x2006, 0x2F);
    h.ppu.writeRegister(0x2006, 0x00);
    h.ppu.tick();
    uint8_t underlying = h.ppu.readRegister(0x2007);
    checkEq(underlying, 0x5C, "underlying nametable read via buffer");

    h.ppu.writeRegister(0x2003, 0x40);
    h.ppu.writeRegister(0x2004, 0x99);
    h.ppu.writeRegister(0x2003, 0x40);
    uint8_t oamRead = h.ppu.readRegister(0x2004);
    checkEq(oamRead, 0x99, "oamdata read returns stored byte");
    uint8_t openBus = h.ppu.readRegister(0x2000);
    checkEq(openBus, 0x99, "write-only register reads open bus latch");
    h.ppu.writeRegister(0x2002, 0x5A);
    checkEq(h.ppu.readRegister(0x2005), 0x5A, "writing status fills open bus latch");
    h.ppu.writeRegister(0x2005, 0x1B);
    uint8_t statusOpenBus = h.ppu.readRegister(0x2002);
    checkEq(statusOpenBus & 0x1F, 0x1B, "PPUSTATUS low bits come from open bus");
}

static void testOamDataAndRenderingWrites() {
    PpuHarness h;
    h.skipWarmup();
    h.ppu.writeRegister(0x2001, 0x00);
    h.ppu.writeRegister(0x2003, 0x10);
    h.ppu.writeRegister(0x2004, 0xAB);
    checkEq(h.ppu.getOamAddr(), 0x11, "oamaddr increments after write");
    checkEq(h.ppu.getOamData(0x10), 0xAB, "oamdata stored");
    h.ppu.writeRegister(0x2003, 0x12);
    h.ppu.writeRegister(0x2004, 0xFF);
    checkEq(h.ppu.getOamData(0x12), 0xE3, "oam attribute unimplemented bits masked");
    checkEq(h.ppu.getOamAddr(), 0x13, "oamaddr increments to 13");
    uint8_t beforeRead = h.ppu.readRegister(0x2004);
    checkEq(beforeRead, 0x00, "oamdata read at 13");
    checkEq(h.ppu.getOamAddr(), 0x13, "oamdata read does not increment");

    h.ppu.writeRegister(0x2001, 0x08);
    while (!(h.ppu.getScanline() == 1 && h.ppu.getDot() == 20)) {
        h.ppu.tick();
    }
    h.ppu.writeRegister(0x2003, 0x05);
    h.ppu.writeRegister(0x2004, 0x77);
    checkEq(h.ppu.getOamAddr(), 0x09, "oamdata write during rendering bumps high bits");
    checkEq(h.ppu.getOamData(0x05), 0x00, "oamdata write during rendering ignored");
}

static void testPpuDataDuringRendering() {
    PpuHarness h;
    h.skipWarmup();
    h.ppu.setMirroring(PPU_MIRROR_FOUR);
    h.writeByte(0x2000, 0x5C);
    h.ppu.writeRegister(0x2001, 0x08);
    while (!(h.ppu.getScanline() == 1 && h.ppu.getDot() == 20)) {
        h.ppu.tick();
    }
    h.ppu.readRegister(0x2002);
    h.ppu.writeRegister(0x2006, 0x20);
    h.ppu.writeRegister(0x2006, 0x00);
    h.ppu.tick();
    h.ppu.writeRegister(0x2007, 0x22);
    checkEq(h.ppu.getV(), 0x3001, "ppudata during rendering increments coarse x and y");
    h.ppu.writeRegister(0x2001, 0x00);
}

static void testBackgroundRendering() {
    PpuHarness h;
    h.skipWarmup();
    h.ppu.setMirroring(PPU_MIRROR_FOUR);
    h.ppu.writeRegister(0x2000, 0x00);
    h.ppu.writeRegister(0x2001, 0x00);

    uint8_t tile1[16];
    uint8_t tile2[16];
    uint8_t tile3[16];
    for (int i = 0; i < 16; i++) {
        tile1[i] = (i < 8) ? 0xFF : 0x00;
        tile2[i] = (i < 8) ? 0x00 : 0xFF;
        tile3[i] = 0xFF;
    }
    h.writeData(0x0010, tile1, 16);
    h.writeData(0x0020, tile2, 16);
    h.writeData(0x0030, tile3, 16);

    uint8_t nt[64];
    memset(nt, 0, sizeof(nt));
    nt[0] = 1;
    nt[1] = 2;
    nt[2] = 3;
    nt[3] = 1;
    nt[32] = 2;
    h.writeData(0x2000, nt, 64);

    uint8_t attr[64];
    memset(attr, 0, sizeof(attr));
    attr[0] = 0x00;
    attr[1] = 0x55;
    attr[7] = 0xAA;
    h.writeData(0x23C0, attr, 64);

    uint8_t pal[32];
    for (int i = 0; i < 32; i++) {
        pal[i] = (uint8_t)(0x01 + i);
    }
    h.writeData(0x3F00, pal, 32);

    h.ppu.readRegister(0x2002);
    h.ppu.writeRegister(0x2000, 0x00);
    h.ppu.writeRegister(0x2005, 0x00);
    h.ppu.writeRegister(0x2005, 0x00);
    h.ppu.writeRegister(0x2001, 0x0A);
    while (!(h.ppu.getScanline() == 10 && h.ppu.getDot() == 0)) {
        h.ppu.tick();
    }
    checkEq(h.ppu.getPixelIndex(0, 1), 1, "bg tile 1 color 1 at x0");
    checkEq(h.ppu.getPixelIndex(7, 1), 1, "bg tile 1 color 1 at x7");
    checkEq(h.ppu.getPixelIndex(8, 1), 2, "bg tile 2 color 2 at x8");
    checkEq(h.ppu.getPixelIndex(15, 1), 2, "bg tile 2 color 2 at x15");
    checkEq(h.ppu.getPixelIndex(16, 1), 3, "bg tile 3 color 3 at x16");
    checkEq(h.ppu.getPixelIndex(24, 1), 1, "bg tile 1 at x24");
    checkEq(h.ppu.getPixelIndex(0, 9), 2, "bg second tile row uses tile at row 1");

    h.ppu.writeRegister(0x2001, 0x00);
    h.ppu.readRegister(0x2002);
    h.ppu.writeRegister(0x2005, 8);
    h.ppu.writeRegister(0x2005, 0);
    h.ppu.writeRegister(0x2001, 0x0A);
    while (!(h.ppu.getScanline() == 261 && h.ppu.getDot() == 305)) {
        h.ppu.tick();
    }
    while (!(h.ppu.getScanline() == 5 && h.ppu.getDot() == 0)) {
        h.ppu.tick();
    }
    checkEq(h.ppu.getPixelIndex(0, 3), 2, "fine x 0 coarse scroll 8 starts tile 2");
    checkEq(h.ppu.getPixelIndex(8, 3), 3, "coarse scroll 8 x8 tile 3");
}

static void testOddFrameSkip() {
    PpuHarness h;
    h.skipWarmup();
    h.ppu.writeRegister(0x2001, 0x00);
    uint64_t frame0 = h.ppu.getFrameCount();
    while (h.ppu.getFrameCount() == frame0) {
        h.ppu.tick();
    }
    h.ppu.writeRegister(0x2001, 0x08);
    uint64_t f1 = h.ppu.getFrameCount();
    uint64_t ticks1 = 0;
    while (h.ppu.getFrameCount() == f1) {
        h.ppu.tick();
        ticks1++;
    }
    checkEq(ticks1, 341 * 262 - 1, "odd rendered frame skips one tick");
    h.ppu.writeRegister(0x2001, 0x00);
    uint64_t f2 = h.ppu.getFrameCount();
    uint64_t ticks2 = 0;
    while (h.ppu.getFrameCount() == f2) {
        h.ppu.tick();
        ticks2++;
    }
    checkEq(ticks2, 341 * 262, "odd frame with rendering disabled does not skip");
}

static void fillSprite(PpuHarness &h, int index, uint8_t y, uint8_t tile, uint8_t attr, uint8_t x) {
    h.ppu.writeRegister(0x2003, (uint8_t)(index * 4));
    h.ppu.writeRegister(0x2004, y);
    h.ppu.writeRegister(0x2004, tile);
    h.ppu.writeRegister(0x2004, attr);
    h.ppu.writeRegister(0x2004, x);
}

static void testSprite0HitAndRendering() {
    PpuHarness h;
    h.skipWarmup();
    h.ppu.setMirroring(PPU_MIRROR_FOUR);
    h.ppu.writeRegister(0x2000, 0x00);
    h.ppu.writeRegister(0x2001, 0x00);

    uint8_t pattern[16];
    for (int i = 0; i < 16; i++) {
        pattern[i] = (i < 8) ? 0xFF : 0x00;
    }
    h.writeData(0x0010, pattern, 16);
    uint8_t nt[32];
    memset(nt, 0, sizeof(nt));
    for (int i = 0; i < 32; i++) {
        nt[i] = 1;
    }
    h.writeData(0x2000, nt, 32);
    uint8_t pal[32];
    for (int i = 0; i < 32; i++) {
        pal[i] = (uint8_t)(0x10 + i);
    }
    h.writeData(0x3F00, pal, 32);

    fillSprite(h, 0, 0, 1, 0x00, 0);
    h.ppu.readRegister(0x2002);
    h.ppu.writeRegister(0x2000, 0x00);
    h.ppu.writeRegister(0x2005, 0);
    h.ppu.writeRegister(0x2005, 0);
    h.ppu.writeRegister(0x2001, 0x1E);
    while (h.ppu.getScanline() != 1) {
        h.ppu.tick();
    }
    while (h.ppu.getDot() != 2) {
        h.ppu.tick();
    }
    check((h.ppu.getStatus() & 0x40) == 0, "sprite 0 hit not set before overlap pixel tick");
    h.ppu.tick();
    h.ppu.tick();
    check((h.ppu.getStatus() & 0x40) != 0, "sprite 0 hit set on overlapping line");
    checkEq(h.ppu.getPixelIndex(0, 1), 17, "sprite 0 palette pixel over bg");
    h.ppu.writeRegister(0x2001, 0x00);
}

static void testSpriteEvaluationAndOverflowBug() {
    PpuHarness h;
    h.skipWarmup();
    h.ppu.writeRegister(0x2001, 0x00);
    for (int i = 0; i < 64; i++) {
        fillSprite(h, i, 0xFF, 1, 0, 0);
    }
    h.ppu.writeRegister(0x2003, 0x00);

    fillSprite(h, 0, 10, 1, 0, 0);
    fillSprite(h, 1, 10, 1, 0, 8);
    fillSprite(h, 2, 10, 1, 0, 16);
    fillSprite(h, 3, 10, 1, 0, 24);
    fillSprite(h, 4, 10, 1, 0, 32);
    fillSprite(h, 5, 10, 1, 0, 40);
    fillSprite(h, 6, 10, 1, 0, 48);
    fillSprite(h, 7, 10, 1, 0, 56);
    fillSprite(h, 8, 10, 1, 0, 64);

    h.ppu.writeRegister(0x2003, 0x00);
    h.ppu.readRegister(0x2002);
    h.ppu.writeRegister(0x2001, 0x08);
    while (!(h.ppu.getScanline() == 10 && h.ppu.getDot() == 100)) {
        h.ppu.tick();
    }
    check((h.ppu.getStatus() & 0x20) == 0, "overflow flag not yet set before evaluation of 9th");
    while (!(h.ppu.getScanline() == 10 && h.ppu.getDot() == 256)) {
        h.ppu.tick();
    }
    check((h.ppu.getStatus() & 0x20) != 0, "sprite overflow set for 9 sprites");
    h.ppu.writeRegister(0x2001, 0x00);
}

class TestCartridge : public Bus {
public:
    uint8_t memory[65536];
    TestCartridge() {
        memset(memory, 0, sizeof(memory));
    }
    uint8_t read(uint16_t address) {
        return memory[address];
    }
    void write(uint16_t address, uint8_t value) {
        memory[address] = value;
    }
};

class NesHarness {
public:
    NesBus bus;
    Cpu6502 cpu;
    PpuNes ppu;
    OamDma dma;
    MasterClock clock;
    TestCartridge cartridge;

    NesHarness() {
        cpu.setBus(&bus);
        ppu.setDivider(4);
        cpu.setDivider(12);
        dma.setDivider(12);
        bus.setPpu(&ppu);
        bus.setOamDma(&dma);
        bus.setCartridgeBus(&cartridge);
        dma.setBus(&bus);
        dma.setCpu(&cpu);
        dma.setPpu(&ppu);
        clock.addHardware(&cpu);
        clock.addHardware(&ppu);
        clock.addHardware(&dma);
        ppu.setNmiCallback([](void *ctx, bool asserted) {
            static_cast<Cpu6502 *>(ctx)->setNmi(asserted);
        }, &cpu);
    }

    void runCpuCycles(int count) {
        for (int i = 0; i < count * 12; i++) {
            clock.clock();
            clock.clock();
        }
    }

    void runCpuCyclesUntilDmaOrMax(int maxCycles) {
        for (int i = 0; i < maxCycles; i++) {
            if (dma.isActive()) {
                return;
            }
            runCpuCycles(1);
        }
    }
};

static void testNesBusMap() {
    NesBus bus;
    PpuNes ppu;
    OamDma dma;
    TestCartridge cart;
    bus.setPpu(&ppu);
    bus.setOamDma(&dma);
    bus.setCartridgeBus(&cart);
    bus.write(0x0005, 0x11);
    bus.write(0x0805, 0x22);
    checkEq(bus.read(0x0005), 0x22, "ram mirror writes $0805");
    bus.write(0x1005, 0x33);
    checkEq(bus.read(0x1805), 0x33, "ram mirror $1000/$1800");
    cart.memory[0x8123] = 0x5A;
    checkEq(bus.read(0x8123), 0x5A, "cartridge read");
    bus.write(0x6123, 0x77);
    checkEq(cart.memory[0x6123], 0x77, "cartridge write");
    checkEq(bus.read(0x4015), 0x77, "unmapped APU read repeats open bus");
    bus.write(0x4015, 0xFF);
    checkEq(bus.read(0x4014), 0xFF, "unmapped read repeats last write");
    checkEq(bus.read(0x8123), 0x5A, "cartridge read returns mapped data");
    checkEq(bus.read(0x4018), 0x5A, "cartridge read updates open bus");
    bus.write(0x5000, 0xAA);
    while (ppu.isWarmup()) {
        ppu.tick();
    }
    bus.write(0x2001, 0x00);
    bus.write(0x2000, 0x00);
    checkEq(ppu.getCtrl(), 0, "ppu register map write safe");
    ppu.readRegister(0x2002);
    ppu.writeRegister(0x2006, 0x20);
    ppu.writeRegister(0x2006, 0x05);
    ppu.tick();
    bus.write(0x3FFF, 0x6B);
    checkEq(ppu.getVram(0x2005), 0x6B, "ppu registers mirrored through $3fff");
}

static void testCpuOpenBus() {
    NesBus bus;
    ApuNes apu;
    bus.setApu(&apu);

    // Unmapped reads repeat the last byte driven on the CPU data bus.
    checkEq(bus.read(0x4020), 0x00, "open bus starts at zero");
    bus.write(0x0010, 0xA5);
    checkEq(bus.read(0x4020), 0xA5, "write updates open bus");
    bus.write(0x0010, 0x3C);
    checkEq(bus.read(0x0010), 0x3C, "mapped read returns data");
    checkEq(bus.read(0x5000), 0x3C, "unmapped read repeats last read");
    checkEq(bus.read(0x4018), 0x3C, "unmapped I/O region repeats open bus");

    // Controller ports only drive bits 4-0; bits 7-5 come from open bus.
    bus.write(0x0010, 0x40);
    checkEq(bus.read(0x4016) & 0xE0, 0x40, "controller keeps open bus bits 7-5");
    bus.write(0x0010, 0x80);
    checkEq(bus.read(0x4017) & 0xE0, 0x80, "controller upper open bus follows bus");
    // $4015 bit 5 is open bus.
    bus.write(0x0010, 0x20);
    uint8_t status = bus.read(0x4015);
    checkEq(status & 0x20, 0x20, "$4015 bit 5 open bus high");
    bus.write(0x0010, 0x00);
    status = bus.read(0x4015);
    checkEq(status & 0x20, 0x00, "$4015 bit 5 open bus low");

    // Run CPU programs on a bus with no cartridge ($4020-$FFFF unmapped).
    NesBus cpuBus;
    Cpu6502 cpu;
    MasterClock clock;
    cpu.setBus(&cpuBus);
    cpu.setDivider(1);
    clock.addHardware(&cpu);
    cpu.reset();
    for (int i = 0; i < 7; i++) {
        clock.clock();
        clock.clock();
    }
    uint8_t *ram = cpuBus.getRam();

    // LDA $5000: the operand high byte ($50) is the last value read before
    // the unmapped data read, so A becomes $50.
    uint8_t absCode[] = { 0xAD, 0x00, 0x50 };
    for (int i = 0; i < 3; i++) {
        ram[0x0200 + i] = absCode[i];
    }
    cpu.setPC(0x0200);
    for (int i = 0; i < 4; i++) {
        clock.clock();
        clock.clock();
    }
    checkEq(cpu.getA(), 0x50, "absolute unmapped LDA returns high address byte");

    // LDA $50F0,X with X=$20 crosses a page; both reads see the base high
    // byte ($50), not the indexed high byte ($51).
    uint8_t absXCode[] = { 0xBD, 0xF0, 0x50 };
    for (int i = 0; i < 3; i++) {
        ram[0x0210 + i] = absXCode[i];
    }
    cpu.setPC(0x0210);
    cpu.setX(0x20);
    for (int i = 0; i < 5; i++) {
        clock.clock();
        clock.clock();
    }
    checkEq(cpu.getA(), 0x50, "indexed unmapped LDA returns base high byte");

    // LDA ($04),Y example from NESdev: pointer $73FA + Y=$31 = $742B.
    // Both open-bus reads return the pointer high byte $73.
    ram[0x0004] = 0xFA;
    ram[0x0005] = 0x73;
    uint8_t indCode[] = { 0xB1, 0x04 };
    for (int i = 0; i < 2; i++) {
        ram[0x0220 + i] = indCode[i];
    }
    cpu.setPC(0x0220);
    cpu.setY(0x31);
    for (int i = 0; i < 6; i++) {
        clock.clock();
        clock.clock();
    }
    checkEq(cpu.getA(), 0x73, "indirect indexed unmapped LDA returns pointer high byte");
}

static void testOamDmaTimingAndTransfer() {
    NesHarness h;
    uint8_t *ram = h.bus.getRam();
    for (int i = 0; i < 256; i++) {
        ram[0x200 + i] = (uint8_t)(i ^ 0x5A);
    }
    uint8_t code[] = {
        0xA9, 0x02,       // LDA #$02
        0x8D, 0x14, 0x40, // STA $4014
        0xA9, 0x55,       // LDA #$55
        0x85, 0x00,       // STA $00
        0x4C, 0x09, 0x80  // JMP $8009
    };
    memcpy(h.cartridge.memory + 0x8000, code, sizeof(code));
    h.cartridge.memory[0xFFFC] = 0x00;
    h.cartridge.memory[0xFFFD] = 0x80;
    h.cpu.reset();
    h.runCpuCycles(7);
    checkEq(h.cpu.getPC(), 0x8000, "cpu reset vector");

    h.runCpuCyclesUntilDmaOrMax(20);
    check(h.dma.isActive(), "oam dma starts after $4014 write");
    uint64_t writeCycle = h.cpu.getCycleCount();
    int expectedCycles = ((writeCycle & 1) != 0) ? 514 : 513;
    checkEq(h.dma.getRemainingCycles(), (uint32_t)expectedCycles, "dma total cycles based on write parity");
    checkEq(h.cpu.getPC(), 0x8005, "cpu pc after dma write instruction");
    int elapsed = 0;
    while (h.dma.isActive() && elapsed < 1000) {
        h.runCpuCycles(1);
        elapsed++;
    }
    checkEq(elapsed, expectedCycles, "dma consumes expected cpu cycles");
    checkEq(h.cpu.getPC(), 0x8005, "cpu halted while dma active");
    checkEq(h.bus.read(0x0000), 0, "instruction after dma not executed yet");
    for (int i = 0; i < 256; i++) {
        uint8_t expected = (uint8_t)(i ^ 0x5A);
        if ((i & 3) == 2) {
            expected = (uint8_t)(expected & 0xE3);
        }
        if (h.ppu.getOamData((uint8_t)i) != expected) {
            printf("FAIL: dma byte %d got $%02X expected $%02X\n", i,
                   (unsigned)h.ppu.getOamData((uint8_t)i), (unsigned)expected);
            failures++;
            checks++;
            break;
        }
    }
    checks++;
    h.runCpuCycles(5);
    checkEq(h.bus.read(0x0000), 0x55, "cpu resumes after dma");
}

static void testOamDmaBothParities() {
    for (int extraNop = 0; extraNop < 2; extraNop++) {
        NesHarness h;
        uint8_t *ram = h.bus.getRam();
        for (int i = 0; i < 256; i++) {
            ram[0x300 + i] = (uint8_t)(0xFF - i);
        }
        uint8_t code[16];
        int offset = 0;
        if (extraNop != 0) {
            code[offset++] = 0xEA;
        }
        code[offset++] = 0xA9;
        code[offset++] = 0x03;
        code[offset++] = 0x8D;
        code[offset++] = 0x14;
        code[offset++] = 0x40;
        code[offset++] = 0xEA;
        memcpy(h.cartridge.memory + 0x8000, code, offset);
        h.cartridge.memory[0xFFFC] = 0x00;
        h.cartridge.memory[0xFFFD] = 0x80;
        h.cpu.reset();
        h.runCpuCycles(7 + extraNop);
        h.runCpuCyclesUntilDmaOrMax(20);
        check(h.dma.isActive(), "second parity dma starts");
        uint64_t writeCycle = h.cpu.getCycleCount();
        int expected = ((writeCycle & 1) != 0) ? 514 : 513;
        int elapsed = 0;
        while (h.dma.isActive() && elapsed < 1000) {
            h.runCpuCycles(1);
            elapsed++;
        }
        checkEq(elapsed, expected, "second parity dma length");
        checkEq(h.ppu.getOamData(255), 0x00, "second parity dma byte 255");
    }
}

static void testNmiIntegration() {
    NesHarness h;
    uint8_t code[] = {
        0xEA, 0x4C, 0x00, 0x80
    };
    uint8_t nmi[] = {
        0xA9, 0x77,
        0x85, 0x10,
        0xA9, 0x00,
        0x85, 0x11,
        0x40
    };
    memcpy(h.cartridge.memory + 0x8000, code, sizeof(code));
    memcpy(h.cartridge.memory + 0x9000, nmi, sizeof(nmi));
    h.cartridge.memory[0xFFFA] = 0x00;
    h.cartridge.memory[0xFFFB] = 0x90;
    h.cartridge.memory[0xFFFC] = 0x00;
    h.cartridge.memory[0xFFFD] = 0x80;
    h.cpu.reset();
    h.runCpuCycles(7);
    int guard = 0;
    while (h.ppu.isWarmup() && guard < 40000) {
        h.runCpuCycles(1);
        guard++;
    }
    check(!h.ppu.isWarmup(), "nes ppu warmup");
    h.runCpuCycles(2);
    h.ppu.writeRegister(0x2000, 0x80);
    h.runCpuCycles(1);
    guard = 0;
    while (h.bus.read(0x0010) != 0x77 && guard < 30000) {
        h.runCpuCycles(1);
        guard++;
    }
    check(h.bus.read(0x0010) == 0x77, "cpu takes ppu nmi");
    checkEq(h.bus.read(0x0011), 0x00, "nmi handler ran to completion");
}

static void testPalRegion() {
    PpuHarness h;
    check(!h.ppu.isPal(), "PPU powers up in NTSC mode");
    checkEq(h.ppu.getScanlinesPerFrame(), 262, "NTSC has 262 scanlines per frame");
    h.skipWarmup();
    checkEq(h.ppu.getScanline(), 261, "NTSC warmup ends on pre-render scanline 261");

    h.ppu.setPal(true);
    check(h.ppu.isPal(), "setPal(true) selects PAL");
    checkEq(h.ppu.getScanlinesPerFrame(), 312, "PAL has 312 scanlines per frame");
    checkEq(h.ppu.getScanline(), 0, "region switch restarts the frame at scanline 0");
    checkEq(h.ppu.getDot(), 0, "region switch restarts the frame at dot 0");
    check(!h.ppu.isNmiLine(), "NMI line is cleared by a region switch");

    PpuHarness w;
    w.ppu.setPal(true);
    w.skipWarmup();
    checkEq(w.ppu.getScanline(), 311, "PAL warmup ends on pre-render scanline 311");

    uint64_t f = h.ppu.getFrameCount();
    uint64_t ticks = 0;
    while (h.ppu.getFrameCount() == f) {
        h.ppu.tick();
        ticks++;
    }
    checkEq(ticks, 341 * 312, "PAL frame has 312 scanlines");

    h.ppu.writeRegister(0x2001, 0x08);
    f = h.ppu.getFrameCount();
    ticks = 0;
    while (h.ppu.getFrameCount() == f) {
        h.ppu.tick();
        ticks++;
    }
    checkEq(ticks, 341 * 312, "PAL has no odd-frame short line");

    // PAL VBlank is set at scanline 241 dot 1 and cleared at pre-render
    // scanline 311 dot 1 (70 scanlines of vertical blanking after the set).
    while (!(h.ppu.getScanline() == 241 && h.ppu.getDot() == 0)) {
        h.ppu.tick();
    }
    check((h.ppu.getStatus() & 0x80) == 0, "PAL VBlank clear before scanline 241");
    h.ppu.tick();
    h.ppu.tick();
    check((h.ppu.getStatus() & 0x80) != 0, "PAL VBlank set at scanline 241 dot 1");
    while (!(h.ppu.getScanline() == 311 && h.ppu.getDot() == 0)) {
        h.ppu.tick();
    }
    check((h.ppu.getStatus() & 0x80) != 0, "PAL VBlank stays set through scanline 310");
    h.ppu.tick();
    check((h.ppu.getStatus() & 0x80) != 0, "PAL VBlank still set at scanline 311 dot 0");
    h.ppu.tick();
    check((h.ppu.getStatus() & 0x80) == 0, "PAL VBlank cleared at scanline 311 dot 1");

    // Switching PAL -> NTSC while on a scanline that does not exist in NTSC
    // must not leave the sequencer outside the NTSC range.
    while (!(h.ppu.getScanline() == 300 && h.ppu.getDot() == 0)) {
        h.ppu.tick();
    }
    h.ppu.setPal(false);
    check(!h.ppu.isPal(), "setPal(false) selects NTSC");
    checkEq(h.ppu.getScanlinesPerFrame(), 262, "NTSC scanline count restored");
    checkEq(h.ppu.getScanline(), 0, "PAL-only scanline normalized on NTSC switch");
    checkEq(h.ppu.getDot(), 0, "dot normalized on NTSC switch");
    f = h.ppu.getFrameCount();
    ticks = 0;
    while (h.ppu.getFrameCount() == f) {
        h.ppu.tick();
        ticks++;
    }
    checkEq(ticks, 341 * 262 - 1, "NTSC odd rendered frame skips one tick after switch");

    // PAL OAM refresh: during scanlines 265-310 with rendering enabled, the
    // OAM address advances once every two dots (not at dot 0).
    PpuHarness p;
    p.ppu.setPal(true);
    p.skipWarmup();
    p.ppu.writeRegister(0x2001, 0x08);
    while (!(p.ppu.getScanline() == 264 && p.ppu.getDot() == 340)) {
        p.ppu.tick();
    }
    checkEq(p.ppu.getOamAddr(), 0, "PAL OAM refresh inactive before scanline 265");
    while (!(p.ppu.getScanline() == 265 && p.ppu.getDot() == 20)) {
        p.ppu.tick();
    }
    check(p.ppu.getOamAddr() > 0, "PAL OAM refresh advances OAMADDR during scanlines 265-310");

    PpuHarness off;
    off.ppu.setPal(true);
    off.skipWarmup();
    while (!(off.ppu.getScanline() == 265 && off.ppu.getDot() == 20)) {
        off.ppu.tick();
    }
    checkEq(off.ppu.getOamAddr(), 0, "PAL OAM refresh requires rendering enabled");
}

static void testOddFrameSkipWithTicks() {
    PpuHarness h;
    h.skipWarmup();
    h.ppu.writeRegister(0x2001, 0x00);
    uint64_t f = h.ppu.getFrameCount();
    while (h.ppu.getFrameCount() == f) {
        h.ppu.tick();
    }
    f = h.ppu.getFrameCount();
    uint64_t t = 0;
    while (h.ppu.getFrameCount() == f) {
        h.ppu.tick();
        t++;
    }
    checkEq(t, 341 * 262, "even frame with rendering disabled full length");
    f = h.ppu.getFrameCount();
    t = 0;
    while (h.ppu.getFrameCount() == f) {
        h.ppu.tick();
        t++;
    }
    checkEq(t, 341 * 262, "second disabled frame full length");
}


static void testFineXScrollAndWrapping() {
    PpuHarness h;
    h.skipWarmup();
    h.ppu.setMirroring(PPU_MIRROR_FOUR);
    h.ppu.writeRegister(0x2000, 0x00);
    h.ppu.writeRegister(0x2001, 0x00);

    uint8_t tile1[16];
    uint8_t tile2[16];
    uint8_t tile3[16];
    for (int i = 0; i < 16; i++) {
        tile1[i] = (i < 8) ? 0xFF : 0x00;
        tile2[i] = (i < 8) ? 0x00 : 0xFF;
        tile3[i] = 0xFF;
    }
    h.writeData(0x0010, tile1, 16);
    h.writeData(0x0020, tile2, 16);
    h.writeData(0x0030, tile3, 16);
    uint8_t nt[32];
    memset(nt, 0, sizeof(nt));
    nt[0] = 1;
    nt[1] = 2;
    nt[2] = 3;
    h.writeData(0x2000, nt, 32);
    uint8_t pal[32];
    for (int i = 0; i < 32; i++) {
        pal[i] = (uint8_t)(0x01 + i);
    }
    h.writeData(0x3F00, pal, 32);

    h.ppu.readRegister(0x2002);
    h.ppu.writeRegister(0x2000, 0x00);
    h.ppu.writeRegister(0x2005, 0x01);
    h.ppu.writeRegister(0x2005, 0x00);
    h.ppu.writeRegister(0x2001, 0x0A);
    while (!(h.ppu.getScanline() == 261 && h.ppu.getDot() == 305)) {
        h.ppu.tick();
    }
    while (!(h.ppu.getScanline() == 3 && h.ppu.getDot() == 0)) {
        h.ppu.tick();
    }
    checkEq(h.ppu.getPixelIndex(0, 1), 1, "fine x 1 pixel0 tile1");
    checkEq(h.ppu.getPixelIndex(6, 1), 1, "fine x 1 pixel6 tile1");
    checkEq(h.ppu.getPixelIndex(7, 1), 2, "fine x 1 pixel7 starts tile2");
    checkEq(h.ppu.getPixelIndex(14, 1), 2, "fine x 1 pixel14 tile2");
    checkEq(h.ppu.getPixelIndex(15, 1), 3, "fine x 1 pixel15 starts tile3");
}

static void testSpriteAttributesClippingAnd8x16() {
    PpuHarness h;
    h.skipWarmup();
    h.ppu.setMirroring(PPU_MIRROR_FOUR);
    h.ppu.writeRegister(0x2000, 0x00);
    h.ppu.writeRegister(0x2001, 0x00);

    uint8_t bgTile[16];
    for (int i = 0; i < 16; i++) {
        bgTile[i] = (i < 8) ? 0xFF : 0x00;
    }
    h.writeData(0x0010, bgTile, 16);
    uint8_t sprTile5[16];
    uint8_t sprTile6[16];
    memset(sprTile5, 0, sizeof(sprTile5));
    memset(sprTile6, 0, sizeof(sprTile6));
    sprTile5[0] = 0x01;
    sprTile5[7] = 0x80;
    for (int i = 0; i < 8; i++) {
        sprTile6[i] = 0xFF;
    }
    h.writeData(0x0050, sprTile5, 16);
    h.writeData(0x0060, sprTile6, 16);

    uint8_t nt[32];
    memset(nt, 0, 32);
    for (int i = 0; i < 32; i++) {
        nt[i] = 1;
    }
    h.writeData(0x2000, nt, 32);
    uint8_t pal[32];
    for (int i = 0; i < 32; i++) {
        pal[i] = (uint8_t)(0x10 + i);
    }
    h.writeData(0x3F00, pal, 32);

    fillSprite(h, 0, 0, 5, 0x00, 16);
    fillSprite(h, 1, 0, 5, 0x40, 32);
    fillSprite(h, 2, 0, 5, 0x80, 48);
    fillSprite(h, 3, 0, 6, 0x20, 64);
    fillSprite(h, 4, 0, 6, 0x00, 0);
    h.ppu.writeRegister(0x2003, 0x00);
    h.ppu.readRegister(0x2002);
    h.ppu.writeRegister(0x2000, 0x00);
    h.ppu.writeRegister(0x2005, 0);
    h.ppu.writeRegister(0x2005, 0);
    h.ppu.writeRegister(0x2001, 0x1E);
    while (!(h.ppu.getScanline() == 2 && h.ppu.getDot() == 0)) {
        h.ppu.tick();
    }
    checkEq(h.ppu.getPixelIndex(16, 1), 1, "sprite no hflip left transparent");
    checkEq(h.ppu.getPixelIndex(23, 1), 17, "sprite no hflip right opaque");
    checkEq(h.ppu.getPixelIndex(32, 1), 17, "sprite hflip left opaque");
    checkEq(h.ppu.getPixelIndex(39, 1), 1, "sprite hflip right transparent");
    checkEq(h.ppu.getPixelIndex(48, 1), 17, "sprite vflip shows bottom row left pixel");
    checkEq(h.ppu.getPixelIndex(55, 1), 1, "sprite vflip right pixel transparent");
    checkEq(h.ppu.getPixelIndex(64, 1), 1, "sprite behind background hidden");
    checkEq(h.ppu.getPixelIndex(0, 1), 17, "sprite visible in leftmost pixels with mask 1e");

    h.ppu.writeRegister(0x2001, 0x1A);
    while (!(h.ppu.getScanline() == 4 && h.ppu.getDot() == 0)) {
        h.ppu.tick();
    }
    checkEq(h.ppu.getPixelIndex(0, 3), 1, "sprite clipped at left when mask bit2 clear");

    h.ppu.writeRegister(0x2001, 0x00);
    h.ppu.writeRegister(0x2000, 0x20);
    uint8_t tall1[16];
    uint8_t tall2[16];
    for (int i = 0; i < 16; i++) {
        tall1[i] = (i < 8) ? 0xFF : 0x00;
        tall2[i] = (i < 8) ? 0x00 : 0xFF;
    }
    h.writeData(0x1000, tall1, 16);
    h.writeData(0x1010, tall2, 16);
    fillSprite(h, 0, 0, 1, 0x00, 8);
    h.ppu.writeRegister(0x2003, 0x00);
    h.ppu.readRegister(0x2002);
    h.ppu.writeRegister(0x2000, 0x20);
    h.ppu.writeRegister(0x2005, 0);
    h.ppu.writeRegister(0x2005, 0);
    h.ppu.writeRegister(0x2001, 0x1E);
    while (!(h.ppu.getScanline() == 261 && h.ppu.getDot() == 305)) {
        h.ppu.tick();
    }
    while (!(h.ppu.getScanline() == 10 && h.ppu.getDot() == 0)) {
        h.ppu.tick();
    }
    checkEq(h.ppu.getPixelIndex(8, 1), 17, "8x16 sprite top half tile1");
    checkEq(h.ppu.getPixelIndex(8, 9), 18, "8x16 sprite bottom half tile2");
}

static void testOamAddrNonZeroSpriteEvaluation() {
    PpuHarness h;
    h.skipWarmup();
    h.ppu.setMirroring(PPU_MIRROR_FOUR);
    h.ppu.writeRegister(0x2000, 0x00);
    h.ppu.writeRegister(0x2001, 0x00);
    uint8_t bgTile[16];
    uint8_t sprTile[16];
    for (int i = 0; i < 16; i++) {
        bgTile[i] = (i < 8) ? 0xFF : 0x00;
        sprTile[i] = (i < 8) ? 0xFF : 0x00;
    }
    h.writeData(0x0010, bgTile, 16);
    h.writeData(0x0030, sprTile, 16);
    uint8_t nt[32];
    for (int i = 0; i < 32; i++) {
        nt[i] = 1;
    }
    h.writeData(0x2000, nt, 32);
    uint8_t pal[32];
    for (int i = 0; i < 32; i++) {
        pal[i] = (uint8_t)(0x20 + i);
    }
    h.writeData(0x3F00, pal, 32);

    fillSprite(h, 0, 0, 3, 0x00, 16);
    fillSprite(h, 1, 0, 3, 0x00, 32);
    h.ppu.writeRegister(0x2003, 0x04);
    h.ppu.readRegister(0x2002);
    h.ppu.writeRegister(0x2000, 0x00);
    h.ppu.writeRegister(0x2005, 0);
    h.ppu.writeRegister(0x2005, 0);
    while (!(h.ppu.getScanline() == 0 && h.ppu.getDot() == 10)) {
        h.ppu.tick();
    }
    h.ppu.writeRegister(0x2006, 0x20);
    h.ppu.writeRegister(0x2006, 0x00);
    h.ppu.tick();
    h.ppu.writeRegister(0x2001, 0x1E);
    while (!(h.ppu.getScanline() == 2 && h.ppu.getDot() == 0)) {
        h.ppu.tick();
    }
    checkEq(h.ppu.getPixelIndex(16, 1), 1, "sprite before OAMADDR not evaluated");
    checkEq(h.ppu.getPixelIndex(32, 1), 17, "sprite at OAMADDR evaluated");
    check((h.ppu.getStatus() & 0x40) != 0, "sprite at OAMADDR acts as sprite 0 for hit");
}

int main() {
    testPowerUpAndWarmup();
    testStatusNmiAndTiming();
    testStatusReadRace();
    testScrollRegisters();
    testPpuMemoryAndRegisters();
    testOamDataAndRenderingWrites();
    testPpuDataDuringRendering();
    testBackgroundRendering();
    testOddFrameSkip();
    testSprite0HitAndRendering();
    testSpriteEvaluationAndOverflowBug();
    testNesBusMap();
    testCpuOpenBus();
    testOamDmaTimingAndTransfer();
    testOamDmaBothParities();
    testNmiIntegration();
    testPalRegion();
    testOddFrameSkipWithTicks();
    testFineXScrollAndWrapping();
    testSpriteAttributesClippingAnd8x16();
    testOamAddrNonZeroSpriteEvaluation();

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
