#include "atari_bus.hpp"
#include "atari_palette.hpp"
#include "atari_system.hpp"
#include "cartridge_atari.hpp"
#include "cpu6507.hpp"
#include "masterclock.hpp"
#include "riot6532.hpp"
#include "tia.hpp"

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

class CpuTestBus : public Bus {
public:
    uint8_t memory[8192];
    bool outOfRange;
    CpuTestBus() : outOfRange(false) {
        memset(memory, 0, sizeof(memory));
    }
    uint8_t read(uint16_t address) {
        if (address >= 8192) {
            outOfRange = true;
            return 0xFF;
        }
        return memory[address];
    }
    void write(uint16_t address, uint8_t value) {
        if (address >= 8192) {
            outOfRange = true;
            return;
        }
        memory[address] = value;
    }
};

static void cpuCycle(Cpu6507 &cpu, MasterClock &clock) {
    (void)cpu;
    clock.clock();
    clock.clock();
}

static void testCpu6507AddressBus() {
    CpuTestBus bus;
    Cpu6507 cpu;
    MasterClock clock;
    cpu.setBus(&bus);
    cpu.setDivider(1);
    clock.addHardware(&cpu);

    // Vector at $1FFC/$1FFD (mask of $FFFC/$FFFD) points to $F000.
    bus.memory[0x1FFC] = 0x00;
    bus.memory[0x1FFD] = 0xF0;
    // At $1000 (mask of $F000): LDA #$42 ; STA $80 ; LDA $80 ; DEAD loop.
    uint8_t code[] = { 0xA9, 0x42, 0x85, 0x80, 0xA5, 0x80, 0x4C, 0x06, 0xF0 };
    memset(&bus.memory[0x1000], 0, 0x100);
    memcpy(&bus.memory[0x1000], code, sizeof(code));

    cpu.reset();
    for (int i = 0; i < 7; i++) {
        cpuCycle(cpu, clock);
    }
    check(!bus.outOfRange, "6507 reset only accesses 13-bit bus");
    checkEq(cpu.getPC(), 0xF000, "6507 reset vector loads 16-bit PC");
    for (int i = 0; i < 2; i++) {
        cpuCycle(cpu, clock);
    }
    checkEq(cpu.getA(), 0x42, "6507 LDA immediate via mirrored address");
    checkEq(cpu.getPC(), 0xF002, "6507 PC retains high address bits");
    for (int i = 0; i < 3; i++) {
        cpuCycle(cpu, clock);
    }
    checkEq(bus.memory[0x0080], 0x42, "6507 STA zero page");
    check(!bus.outOfRange, "6507 normal accesses stay in 13-bit bus");
}

static void testRiotRamPortsAndTimer() {
    Riot6532 riot;
    riot.setPortAInput(0xFF);
    checkEq(riot.read(0x0280), 0xFF, "RIOT port A input reads external pins");
    riot.write(0x0281, 0x0F);
    riot.write(0x0280, 0x55);
    riot.setPortAInput(0xF0);
    checkEq(riot.read(0x0280), 0xF5, "RIOT port A output/input mix");
    checkEq(riot.read(0x0281), 0x0F, "RIOT SWACNT readback");
    checkEq(riot.read(0x0288), 0xF5, "RIOT port A mirror");
    checkEq(riot.read(0x02A0), 0xF5, "RIOT port A high mirror");

    riot.setPortBInput(0x0B);
    checkEq(riot.read(0x0282), 0x0B, "RIOT port B console switches");
    riot.write(0x0283, 0x14);
    riot.write(0x0282, 0x14);
    checkEq(riot.read(0x0282), (0x14 & 0x14) | (0x0B & ~0x14), "RIOT port B DDR mix");
    checkEq(riot.read(0x0283), 0x14, "RIOT SWBCNT readback");

    Riot6532 timer;
    timer.write(0x0294, 10);
    checkEq(timer.getTimerInterval(), 1, "RIOT TIM1T interval");
    checkEq(timer.getTimerValue(), 9, "RIOT timer decrements immediately on write");
    timer.tick();
    checkEq(timer.getTimerValue(), 8, "RIOT TIM1T tick");
    for (int i = 0; i < 8; i++) {
        timer.tick();
    }
    checkEq(timer.getTimerValue(), 0, "RIOT timer reaches zero");
    check(!timer.getTimerFlag(), "RIOT timer flag not set at zero");
    timer.tick();
    checkEq(timer.getTimerValue(), 0xFF, "RIOT timer underflow wraps to FF");
    check(timer.getTimerFlag(), "RIOT timer underflow flag");
    check(timer.isTimerHighSpeed(), "RIOT timer enters high-speed mode");
    timer.tick();
    checkEq(timer.getTimerValue(), 0xFE, "RIOT high-speed decrement");
    uint8_t intim = timer.read(0x0284);
    checkEq(intim, 0xFE, "RIOT INTIM read");
    check(!timer.getTimerFlag(), "RIOT INTIM read clears flag");
    check(timer.isTimerHighSpeed(), "RIOT INTIM read keeps high-speed mode");
    timer.tick();
    checkEq(timer.getTimerValue(), 0xFD, "RIOT TIM1T decrements next cycle after read");

    timer.write(0x0296, 5);
    checkEq(timer.getTimerInterval(), 64, "RIOT TIM64T interval");
    checkEq(timer.getTimerValue(), 4, "RIOT TIM64T immediate decrement");
    for (int i = 0; i < 63; i++) {
        timer.tick();
    }
    checkEq(timer.getTimerValue(), 4, "RIOT TIM64T holds until 64 cycles");
    timer.tick();
    checkEq(timer.getTimerValue(), 3, "RIOT TIM64T decrements on 64th cycle");

    timer.write(0x0297, 1);
    checkEq(timer.getTimerInterval(), 1024, "RIOT T1024T interval");
    timer.write(0x0294, 0);
    checkEq(timer.getTimerValue(), 0xFF, "RIOT writing zero underflows immediately");
    check(timer.getTimerFlag(), "RIOT zero write underflow flag");

    Riot6532 edge;
    edge.setPortAInput(0x00);
    edge.tick();
    edge.write(0x0285, 0);
    edge.setPortAInput(0x80);
    edge.tick();
    check(edge.getPa7Flag(), "RIOT PA7 positive edge flag");
    uint8_t instat = edge.read(0x0285);
    check((instat & 0x40) != 0, "RIOT INSTAT returns PA7 flag");
    check(!edge.getPa7Flag(), "RIOT INSTAT read clears PA7 flag");

    Riot6532 edgeDisabled;
    edgeDisabled.setPortAInput(0x00);
    edgeDisabled.tick();
    edgeDisabled.write(0x0284, 0); // negative edge, interrupt disabled
    edgeDisabled.setPortAInput(0x80);
    edgeDisabled.tick();
    edgeDisabled.setPortAInput(0x00);
    edgeDisabled.tick();
    check(edgeDisabled.getPa7Flag(), "RIOT PA7 flag sets even with interrupt disabled");
}

static void advanceTia(Tia &tia, int count) {
    for (int i = 0; i < count; i++) {
        tia.tick();
    }
}

static void advanceTiaFrame(Tia &tia) {
    int limit = 400 * 228;
    int count = 0;
    while (!tia.isFrameReady() && count < limit) {
        tia.tick();
        count++;
    }
    check(tia.isFrameReady(), "TIA frame becomes ready");
}

static void prepareTiaPlayerAt20(Tia &tia) {
    tia.reset();
    tia.writeRegister(0x09, 0x22); // COLUBK
    tia.writeRegister(0x06, 0x68); // COLUP0
    advanceTia(tia, 83); // visible x=15
    tia.writeRegister(0x10, 0); // RESP0 -> next line x=20
    tia.writeRegister(0x1B, 0x80); // GRP0 D7 first pixel
    advanceTia(tia, 228 - 83); // finish the line; pending position applies
}

static void testTiaFrameTimingAndPalette() {
    Tia tia;
    tia.reset();
    int count = 0;
    while (!tia.isFrameReady() && count < 100000) {
        tia.tick();
        count++;
    }
    checkEq(count, 262 * 228, "TIA NTSC frame is 262x228 color clocks");
    tia.clearFrameReady();
    tia.setPal(true);
    check(tia.isPal(), "TIA PAL flag");
    checkEq(tia.getVisibleHeight(), 228, "TIA PAL visible height");
    count = 0;
    while (!tia.isFrameReady() && count < 100000) {
        tia.tick();
        count++;
    }
    checkEq(count, 312 * 228, "TIA PAL frame is 312x228 color clocks");
    tia.setPal(false);
    checkEq(tia.getVisibleHeight(), 192, "TIA NTSC visible height");
}

static void testTiaPlayfieldColorsAndPriority() {
    Tia tia;
    tia.reset();
    tia.writeRegister(0x09, 0x22); // COLUBK
    tia.writeRegister(0x08, 0x46); // COLUPF
    tia.writeRegister(0x06, 0x68); // COLUP0
    tia.writeRegister(0x07, 0x8A); // COLUP1
    advanceTiaFrame(tia);
    checkEq(tia.getColorIndex(0, 0), 0x11, "TIA background color index");
    checkEq(tia.getColorIndex(1, 0), 0x11, "TIA background second pixel");
    checkEq(tia.getColorIndex(0, 0), 0x11, "TIA background color index stable");
    checkEq(tia.getColorIndex(0, 1), 0x11, "TIA background row 1");

    Tia pf;
    pf.reset();
    pf.writeRegister(0x09, 0x22);
    pf.writeRegister(0x08, 0x46);
    pf.writeRegister(0x0A, 0x00); // duplicate, normal priority
    pf.writeRegister(0x0D, 0x10); // PF0 D4 at x 0-3 and 80-83
    advanceTiaFrame(pf);
    checkEq(pf.getColorIndex(0, 0), 0x23, "TIA PF0 bit4 left pixel");
    checkEq(pf.getColorIndex(3, 0), 0x23, "TIA PF0 bit4 left end");
    checkEq(pf.getColorIndex(4, 0), 0x11, "TIA background after PF bit");
    checkEq(pf.getColorIndex(80, 0), 0x23, "TIA duplicated PF bit right half");
    checkEq(pf.getColorIndex(158, 0), 0x11, "TIA duplicate does not reflect PF");

    Tia reflect;
    reflect.reset();
    reflect.writeRegister(0x09, 0x22);
    reflect.writeRegister(0x08, 0x46);
    reflect.writeRegister(0x0A, 0x01); // reflect
    reflect.writeRegister(0x0D, 0x10);
    advanceTiaFrame(reflect);
    checkEq(reflect.getColorIndex(0, 0), 0x23, "TIA reflected PF left half");
    checkEq(reflect.getColorIndex(80, 0), 0x11, "TIA reflected PF right start");
    checkEq(reflect.getColorIndex(156, 0), 0x23, "TIA reflected PF ends with PF0 D4");
    checkEq(reflect.getColorIndex(159, 0), 0x23, "TIA reflected PF last pixel");

    Tia score;
    score.reset();
    score.writeRegister(0x09, 0x22);
    score.writeRegister(0x06, 0x68);
    score.writeRegister(0x07, 0x8A);
    score.writeRegister(0x0A, 0x02); // score mode
    score.writeRegister(0x0D, 0x10);
    advanceTiaFrame(score);
    checkEq(score.getColorIndex(0, 0), 0x34, "TIA score mode left uses COLUP0");
    checkEq(score.getColorIndex(80, 0), 0x45, "TIA score mode right uses COLUP1");

    Tia priority;
    priority.reset();
    priority.writeRegister(0x09, 0x22);
    priority.writeRegister(0x06, 0x68);
    priority.writeRegister(0x08, 0x46);
    priority.writeRegister(0x0A, 0x04); // PF priority over player
    priority.writeRegister(0x0D, 0x10);
    priority.writeRegister(0x10, 0); // RESP0 during HBlank -> x=3
    priority.writeRegister(0x1B, 0xFF); // GRP0 all pixels
    advanceTiaFrame(priority);
    checkEq(priority.getColorIndex(3, 0), 0x23, "TIA PF priority hides player");
    checkEq(priority.getColorIndex(9, 0), 0x34, "TIA player outside PF still visible");

    Tia priorityScore;
    priorityScore.reset();
    priorityScore.writeRegister(0x09, 0x22);
    priorityScore.writeRegister(0x06, 0x68);
    priorityScore.writeRegister(0x07, 0x8A);
    priorityScore.writeRegister(0x08, 0x46);
    priorityScore.writeRegister(0x0A, 0x06); // PF priority + score ignored
    priorityScore.writeRegister(0x0D, 0x10);
    advanceTiaFrame(priorityScore);
    checkEq(priorityScore.getColorIndex(0, 0), 0x23,
            "TIA PF priority ignores score bit and uses COLUPF");

    Tia scoreOverPlayer;
    scoreOverPlayer.reset();
    scoreOverPlayer.writeRegister(0x09, 0x22);
    scoreOverPlayer.writeRegister(0x06, 0x68);
    scoreOverPlayer.writeRegister(0x07, 0x8A);
    scoreOverPlayer.writeRegister(0x0A, 0x02); // score mode
    scoreOverPlayer.writeRegister(0x0D, 0x10); // PF0 bit at x 0-3
    scoreOverPlayer.writeRegister(0x11, 0); // RESP1 during HBlank -> x=3
    scoreOverPlayer.writeRegister(0x1C, 0xFF); // GRP1 all pixels
    advanceTiaFrame(scoreOverPlayer);
    checkEq(scoreOverPlayer.getColorIndex(3, 0), 0x34,
            "TIA left score PF has P0 priority over player 1");
}

static void testTiaPlayersMissilesBallAndCollisions() {
    Tia tia;
    tia.reset();
    tia.writeRegister(0x09, 0x22);
    tia.writeRegister(0x06, 0x68);
    tia.writeRegister(0x07, 0x8A);
    tia.writeRegister(0x08, 0x46);
    tia.writeRegister(0x10, 0); // RESP0 in HBlank -> x=3
    tia.writeRegister(0x1B, 0x80); // GRP0 D7 first pixel
    advanceTiaFrame(tia);
    checkEq(tia.getColorIndex(3, 0), 0x34, "TIA player 0 at HBlank reset position");
    checkEq(tia.getColorIndex(4, 0), 0x11, "TIA GRP0 D6 transparent");
    checkEq(tia.getColorIndex(2, 0), 0x11, "TIA player 0 left edge");

    Tia reflected;
    reflected.reset();
    reflected.writeRegister(0x09, 0x22);
    reflected.writeRegister(0x06, 0x68);
    reflected.writeRegister(0x0B, 0x08); // REFP0
    reflected.writeRegister(0x10, 0);
    reflected.writeRegister(0x1B, 0x80);
    advanceTiaFrame(reflected);
    checkEq(reflected.getColorIndex(10, 0), 0x34, "TIA reflected player shows D7 at last pixel");
    checkEq(reflected.getColorIndex(3, 0), 0x11, "TIA reflected player first pixel clear");

    Tia copies;
    copies.reset();
    copies.writeRegister(0x09, 0x22);
    copies.writeRegister(0x06, 0x68);
    copies.writeRegister(0x04, 0x03); // three copies close
    copies.writeRegister(0x10, 0);
    copies.writeRegister(0x1B, 0x80);
    advanceTiaFrame(copies);
    checkEq(copies.getColorIndex(3, 0), 0x34, "TIA player copy 0");
    checkEq(copies.getColorIndex(19, 0), 0x34, "TIA player close copy 1");
    checkEq(copies.getColorIndex(35, 0), 0x34, "TIA player close copy 2");
    checkEq(copies.getColorIndex(20, 0), 0x11, "TIA player copy gap");

    Tia doubleSize;
    doubleSize.reset();
    doubleSize.writeRegister(0x09, 0x22);
    doubleSize.writeRegister(0x06, 0x68);
    doubleSize.writeRegister(0x04, 0x05); // double-size player
    doubleSize.writeRegister(0x10, 0);
    doubleSize.writeRegister(0x1B, 0x80);
    advanceTiaFrame(doubleSize);
    checkEq(doubleSize.getColorIndex(3, 0), 0x34, "TIA double-size player pixel 0");
    checkEq(doubleSize.getColorIndex(4, 0), 0x34, "TIA double-size player pixel 1");
    checkEq(doubleSize.getColorIndex(5, 0), 0x11, "TIA double-size player pixel 2 clear");

    Tia vdel;
    vdel.reset();
    vdel.writeRegister(0x09, 0x22);
    vdel.writeRegister(0x06, 0x68);
    vdel.writeRegister(0x25, 0x01); // VDELP0
    vdel.writeRegister(0x10, 0);
    vdel.writeRegister(0x1B, 0xFF); // new value not displayed yet
    advanceTiaFrame(vdel);
    checkEq(vdel.getColorIndex(3, 0), 0x11, "TIA VDELP0 delays GRP0");
    vdel.clearFrameReady();
    vdel.writeRegister(0x1C, 0x00); // writing GRP1 copies GRP0 new to old
    advanceTiaFrame(vdel);
    checkEq(vdel.getColorIndex(3, 0), 0x34, "TIA GRP1 write applies delayed GRP0");

    Tia missile;
    missile.reset();
    missile.writeRegister(0x09, 0x22);
    missile.writeRegister(0x06, 0x68);
    missile.writeRegister(0x04, 0x10); // missile width 2
    missile.writeRegister(0x12, 0); // RESM0 -> x=2
    missile.writeRegister(0x1D, 0x02); // ENAM0
    advanceTiaFrame(missile);
    checkEq(missile.getColorIndex(2, 0), 0x34, "TIA missile pixel 0");
    checkEq(missile.getColorIndex(3, 0), 0x34, "TIA missile pixel 1 width 2");
    checkEq(missile.getColorIndex(4, 0), 0x11, "TIA missile ends");

    Tia ball;
    ball.reset();
    ball.writeRegister(0x09, 0x22);
    ball.writeRegister(0x08, 0x46);
    ball.writeRegister(0x0A, 0x10); // ball width 2
    ball.writeRegister(0x14, 0); // RESBL -> x=2
    ball.writeRegister(0x1F, 0x02); // ENABL
    advanceTiaFrame(ball);
    checkEq(ball.getColorIndex(2, 0), 0x23, "TIA ball pixel 0");
    checkEq(ball.getColorIndex(3, 0), 0x23, "TIA ball pixel 1");
    checkEq(ball.getColorIndex(4, 0), 0x11, "TIA ball ends");

    Tia respMissile;
    respMissile.reset();
    respMissile.writeRegister(0x09, 0x22);
    respMissile.writeRegister(0x06, 0x68);
    respMissile.writeRegister(0x12, 0); // RESM0 -> missile x=2
    advanceTia(respMissile, 83);
    respMissile.writeRegister(0x10, 0); // RESP0 -> player pending x=20
    respMissile.writeRegister(0x1B, 0x80); // GRP0
    respMissile.writeRegister(0x1D, 0x02); // ENAM0
    advanceTia(respMissile, 228 - 83);
    advanceTiaFrame(respMissile);
    checkEq(respMissile.getColorIndex(20, 0), 0x34,
            "TIA RESP0 positions player");
    checkEq(respMissile.getColorIndex(2, 0), 0x34,
            "TIA RESP0 leaves missile position unchanged");
    checkEq(respMissile.getColorIndex(19, 0), 0x11,
            "TIA RESP0 does not place missile at player reset offset");

    Tia visibleResp;
    visibleResp.reset();
    visibleResp.writeRegister(0x09, 0x22);
    visibleResp.writeRegister(0x06, 0x68);
    advanceTia(visibleResp, 40 * 228); // first visible line
    advanceTia(visibleResp, 83);
    visibleResp.writeRegister(0x10, 0);
    visibleResp.writeRegister(0x1B, 0x80);
    advanceTia(visibleResp, 228 - 83);
    checkEq(visibleResp.getColorIndex(20, 0), 0x11,
            "TIA visible RESP main copy not on strobe line");
    advanceTia(visibleResp, 68 + 25);
    checkEq(visibleResp.getColorIndex(20, 1), 0x34,
            "TIA visible RESP main copy appears next line");

    Tia resmp;
    resmp.reset();
    resmp.writeRegister(0x09, 0x22);
    resmp.writeRegister(0x06, 0x68);
    resmp.writeRegister(0x10, 0); // player x=3
    resmp.writeRegister(0x28, 0x02);
    resmp.writeRegister(0x28, 0x00);
    resmp.writeRegister(0x1D, 0x02); // ENAM0
    advanceTiaFrame(resmp);
    checkEq(resmp.getColorIndex(7, 0), 0x34, "TIA RESMP normal offset +4");
    checkEq(resmp.getColorIndex(6, 0), 0x11, "TIA RESMP no pixel before offset");

    Tia collision;
    collision.reset();
    collision.writeRegister(0x0D, 0xF0); // playfield everywhere left
    collision.writeRegister(0x10, 0);
    collision.writeRegister(0x1B, 0xFF);
    advanceTiaFrame(collision);
    uint8_t p0fb = collision.readRegister(0x32);
    check((p0fb & 0x80) != 0, "TIA P0-PF collision latch");
    collision.writeRegister(0x2C, 0);
    checkEq(collision.readRegister(0x32), 0, "TIA CXCLR clears collision latches");

    Tia hmoveComb;
    hmoveComb.reset();
    hmoveComb.writeRegister(0x09, 0x22);
    hmoveComb.writeRegister(0x08, 0x46);
    hmoveComb.writeRegister(0x0D, 0xF0); // PF across first 16 pixels
    advanceTia(hmoveComb, 40 * 228); // reach first visible scanline, HBlank
    hmoveComb.writeRegister(0x2A, 0); // HMOVE in HBlank of visible line
    advanceTiaFrame(hmoveComb);
    checkEq(hmoveComb.getColorIndex(0, 0), 0x00, "TIA HMOVE comb blanks first 8 pixels");
    checkEq(hmoveComb.getColorIndex(7, 0), 0x00, "TIA HMOVE comb pixel 7 blank");
    checkEq(hmoveComb.getColorIndex(8, 0), 0x23, "TIA HMOVE comb ends at pixel 8");

    struct HmoveCase {
        uint8_t hmp0;
        int expectedX;
        const char *message;
    };
    const HmoveCase hmoveCases[] = {
        { 0x00, 20, "TIA HMOVE zero motion" },
        { 0x10, 19, "TIA HMOVE left 1" },
        { 0x70, 13, "TIA HMOVE left 7" },
        { 0x80, 28, "TIA HMOVE right 8" },
        { 0xF0, 21, "TIA HMOVE right 1" }
    };
    for (size_t i = 0; i < sizeof(hmoveCases) / sizeof(hmoveCases[0]); i++) {
        Tia hmove;
        prepareTiaPlayerAt20(hmove);
        hmove.writeRegister(0x20, hmoveCases[i].hmp0);
        hmove.writeRegister(0x2A, 0);
        advanceTiaFrame(hmove);
        checkEq(hmove.getColorIndex(hmoveCases[i].expectedX, 0), 0x34,
                hmoveCases[i].message);
    }

    Tia hmclr;
    prepareTiaPlayerAt20(hmclr);
    hmclr.writeRegister(0x20, 0x70);
    hmclr.writeRegister(0x2B, 0);
    hmclr.writeRegister(0x2A, 0);
    advanceTiaFrame(hmclr);
    checkEq(hmclr.getColorIndex(20, 0), 0x34, "TIA HMCLR cancels motion");

    Tia earlyHmove;
    prepareTiaPlayerAt20(earlyHmove);
    advanceTia(earlyHmove, 219); // late in the line, cycle 73
    earlyHmove.writeRegister(0x20, 0x00); // early HMOVE: 8 left
    earlyHmove.writeRegister(0x2A, 0);
    advanceTiaFrame(earlyHmove);
    checkEq(earlyHmove.getColorIndex(12, 0), 0x34,
            "TIA early HMOVE value 0 moves 8 left");
    checkEq(earlyHmove.getColorIndex(0, 0), 0x11,
            "TIA early HMOVE has no comb");

    Tia visibleHmove;
    prepareTiaPlayerAt20(visibleHmove);
    advanceTia(visibleHmove, 83);
    visibleHmove.writeRegister(0x20, 0xF0);
    visibleHmove.writeRegister(0x2A, 0); // visible HMOVE pulses do not move
    advanceTiaFrame(visibleHmove);
    checkEq(visibleHmove.getColorIndex(20, 0), 0x34,
            "TIA visible HMOVE does not move object");
    checkEq(visibleHmove.getColorIndex(21, 0), 0x11,
            "TIA visible HMOVE old position remains");

    Tia lateHmove;
    prepareTiaPlayerAt20(lateHmove);
    advanceTia(lateHmove, 39 * 228 + 225); // visible line, cycle 75
    lateHmove.writeRegister(0x20, 0x80); // right 8, comb on next line
    lateHmove.writeRegister(0x2A, 0);
    advanceTia(lateHmove, 3 + 228 + 68 + 30);
    checkEq(lateHmove.getColorIndex(0, 1), 0x00,
            "TIA late HMOVE comb appears on next line");
    checkEq(lateHmove.getColorIndex(28, 1), 0x34,
            "TIA late HMOVE motion appears on next line");
}

static void testTiaInputsAudioAndWsyc() {
    Tia tia;
    tia.reset();
    tia.writeRegister(0x01, 0x00); // latches disabled
    checkEq(tia.readRegister(0x3C) & 0x80, 0x80, "TIA INPT4 released reads high");
    tia.setFireButton(0, true);
    checkEq(tia.readRegister(0x3C) & 0x80, 0x00, "TIA INPT4 pressed reads low");
    tia.clearFrameReady();
    tia.writeRegister(0x01, 0x40); // enable latches
    tia.setFireButton(0, false);
    tia.tick();
    checkEq(tia.readRegister(0x3C) & 0x80, 0x80, "TIA latch starts high");
    tia.setFireButton(0, true);
    tia.tick();
    tia.setFireButton(0, false);
    checkEq(tia.readRegister(0x3C) & 0x80, 0x00, "TIA latch holds low after press");
    tia.writeRegister(0x01, 0x00); // disabling resets latch high
    checkEq(tia.readRegister(0x3C) & 0x80, 0x80, "TIA disabling latch resets high");

    struct RdyState {
        int calls;
        bool last;
    } state;
    state.calls = 0;
    state.last = true;
    tia.setRdyCallback([](void *ctx, bool ready) {
        RdyState *s = static_cast<RdyState *>(ctx);
        s->calls++;
        s->last = ready;
    }, &state);
    tia.reset();
    check(state.last, "TIA reset releases RDY");
    tia.tick();
    tia.writeRegister(0x02, 0); // WSYNC at dot 1
    check(tia.isWsycActive(), "TIA WSYNC latch active");
    check(!state.last, "TIA WSYNC pulls RDY low");
    advanceTia(tia, 227);
    check(tia.isWsycActive(), "TIA WSYNC still active at line end");
    tia.tick();
    check(!tia.isWsycActive(), "TIA WSYNC clears at next HBlank");
    check(state.last, "TIA WSYNC releases RDY");

    Tia audio;
    audio.reset();
    audio.setSampleRate(48000);
    audio.writeRegister(0x15, 0x04); // AUDC0 div2 tone
    audio.writeRegister(0x17, 0x00); // AUDF0
    audio.writeRegister(0x19, 0x0F); // AUDV0 max
    advanceTia(audio, 4000);
    int16_t samples[1024];
    int count = audio.readSamples(samples, 1024);
    check(count > 0, "TIA audio produces samples");
    bool nonzero = false;
    for (int i = 0; i < count; i++) {
        if (samples[i] != 0) {
            nonzero = true;
            break;
        }
    }
    check(nonzero, "TIA audio output is non-silent");
    checkEq(audio.readRegister(0x30), 0, "TIA collision reset read");
}

static std::vector<uint8_t> makePatternRom(size_t size, int seed) {
    std::vector<uint8_t> rom(size);
    for (size_t i = 0; i < size; i++) {
        rom[i] = (uint8_t)((seed + i * 7 + (i >> 8) * 3) & 0xFF);
    }
    return rom;
}

static void testCartridgeMappers() {
    // 2K mirroring
    std::vector<uint8_t> rom2 = makePatternRom(2048, 0x10);
    CartridgeAtari cart;
    check(cart.loadDataWithMapper(&rom2[0], rom2.size(), ATARI_MAPPER_2K), "load 2K");
    for (int i = 0; i < 2048; i++) {
        if (cart.read((uint16_t)(0x1000 + i)) != rom2[i] ||
            cart.read((uint16_t)(0x1800 + i)) != rom2[i]) {
            check(false, "2K ROM mirrors at $1000/$1800");
            break;
        }
    }
    checkEq(cart.read(0x1FFF), rom2[0x7FF], "2K vector area mirrors");

    // 4K direct
    std::vector<uint8_t> rom4 = makePatternRom(4096, 0x20);
    check(cart.loadData(&rom4[0], rom4.size()), "auto-load 4K");
    checkEq(cart.getMapper(), ATARI_MAPPER_4K, "auto-detect 4K mapper");
    checkEq(cart.read(0x1000), rom4[0], "4K first byte");
    checkEq(cart.read(0x1FFF), rom4[0xFFF], "4K last byte");

    // F8
    std::vector<uint8_t> rom8 = makePatternRom(8192, 0x30);
    // Ensure auto detection sees an F8 hotspot reference.
    rom8[0x200] = 0xAD;
    rom8[0x201] = 0xF8;
    rom8[0x202] = 0xFF;
    check(cart.loadData(&rom8[0], rom8.size()), "auto-load 8K");
    checkEq(cart.getMapper(), ATARI_MAPPER_F8, "auto-detect F8 mapper");
    checkEq(cart.read(0x1000), rom8[0x1000], "F8 starts in bank 1");
    cart.observeRead(0x1FF8, 0);
    checkEq(cart.read(0x1000), rom8[0], "F8 bank 0");
    cart.observeWrite(0x1FF9, 0);
    checkEq(cart.read(0x1FFF), rom8[0x1FFF], "F8 bank 1");

    // F6
    std::vector<uint8_t> rom16 = makePatternRom(16384, 0x40);
    check(cart.loadDataWithMapper(&rom16[0], rom16.size(), ATARI_MAPPER_F6), "load F6");
    checkEq(cart.getMapper(), ATARI_MAPPER_F6, "F6 mapper number");
    checkEq(cart.read(0x1000), rom16[0], "F6 starts bank 0");
    cart.observeRead(0x1FF7, 0);
    checkEq(cart.read(0x1000), rom16[0x1000], "F6 bank 1");
    cart.observeRead(0x1FF9, 0);
    checkEq(cart.read(0x1000), rom16[0x3000], "F6 bank 3");
    cart.observeWrite(0x1FF6, 0);
    checkEq(cart.read(0x1000), rom16[0], "F6 bank 0 via write");

    // F4
    std::vector<uint8_t> rom32 = makePatternRom(32768, 0x50);
    check(cart.loadData(&rom32[0], rom32.size()), "auto-load 32K");
    checkEq(cart.getMapper(), ATARI_MAPPER_F4, "auto-detect F4 mapper");
    checkEq(cart.read(0x1000), rom32[0], "F4 starts bank 0");
    cart.observeRead(0x1FFB, 0);
    checkEq(cart.read(0x1FFF), rom32[0x7FFF], "F4 bank 7");

    // FA (12K + 256B RAM)
    std::vector<uint8_t> rom12 = makePatternRom(12288, 0x60);
    check(cart.loadData(&rom12[0], rom12.size()), "auto-load 12K");
    checkEq(cart.getMapper(), ATARI_MAPPER_FA, "auto-detect FA mapper");
    checkEq(cart.read(0x1200), rom12[0x0200], "FA bank 0 code area");
    cart.observeRead(0x1FF9, 0);
    checkEq(cart.read(0x1200), rom12[0x1200], "FA bank 1");
    cart.write(0x1000, 0x5A);
    checkEq(cart.read(0x1100), 0x5A, "FA RAM write/read ports");
    cart.observeWrite(0x1FFA, 0);
    checkEq(cart.read(0x1200), rom12[0x2200], "FA bank 2");

    // 3F (8K, four 2K banks)
    std::vector<uint8_t> rom3f = makePatternRom(8192, 0x70);
    check(cart.loadDataWithMapper(&rom3f[0], rom3f.size(), ATARI_MAPPER_3F), "load 3F");
    checkEq(cart.read(0x1000), rom3f[0], "3F starts low bank 0");
    checkEq(cart.read(0x1800), rom3f[0x1800], "3F fixed upper last bank");
    cart.observeWrite(0x003F, 1);
    checkEq(cart.read(0x1000), rom3f[0x800], "3F low bank 1");
    checkEq(cart.read(0x1800), rom3f[0x1800], "3F upper bank unaffected");

    // E0 (8K, four 1K slices, last slice fixed to bank 7)
    std::vector<uint8_t> romE0 = makePatternRom(8192, 0x80);
    check(cart.loadDataWithMapper(&romE0[0], romE0.size(), ATARI_MAPPER_E0), "load E0");
    checkEq(cart.read(0x1000), romE0[0x1000], "E0 initial slice 0 bank 4");
    checkEq(cart.read(0x1400), romE0[0x1400], "E0 initial slice 1 bank 5");
    checkEq(cart.read(0x1800), romE0[0x1800], "E0 initial slice 2 bank 6");
    checkEq(cart.read(0x1C00), romE0[0x1C00], "E0 fixed slice 3 bank 7");
    cart.observeWrite(0x1FE0, 0);
    checkEq(cart.read(0x1000), romE0[0x0000], "E0 slice 0 selects bank 0");
    cart.observeRead(0x1FEF, 0);
    checkEq(cart.read(0x1400), romE0[0x1C00], "E0 slice 1 selects bank 7");
    cart.observeWrite(0x1FF3, 0);
    checkEq(cart.read(0x1800), romE0[0x0C00], "E0 slice 2 selects bank 3");

    // E7 (16K + 2K RAM)
    std::vector<uint8_t> romE7 = makePatternRom(16384, 0x90);
    check(cart.loadDataWithMapper(&romE7[0], romE7.size(), ATARI_MAPPER_E7), "load E7");
    checkEq(cart.read(0x1000), romE7[0], "E7 starts lower bank 0");
    checkEq(cart.read(0x1FFC), romE7[0x3FFC], "E7 fixed upper last bank vector");
    cart.observeRead(0x1FE3, 0);
    checkEq(cart.read(0x1000), romE7[0x1800], "E7 lower bank 3");
    cart.observeRead(0x1FE7, 0);
    cart.write(0x1000, 0xAB);
    checkEq(cart.read(0x1400), 0xAB, "E7 lower RAM write/read");
    cart.observeRead(0x1FE8, 0);
    cart.write(0x1800, 0xCD);
    checkEq(cart.read(0x1900), 0xCD, "E7 upper RAM bank 0");
    cart.observeRead(0x1FEA, 0);
    checkEq(cart.read(0x1900), 0x00, "E7 upper RAM bank 2 isolated");
    cart.write(0x1800, 0xEF);
    cart.observeRead(0x1FE8, 0);
    checkEq(cart.read(0x1900), 0xCD, "E7 upper RAM bank 0 retained");
    cart.observeRead(0x1FEA, 0);
    checkEq(cart.read(0x1900), 0xEF, "E7 upper RAM bank 2 retained");
    checkEq(cart.read(0x1A00), romE7[0x3A00], "E7 fixed upper ROM");

    // F0 (64K, sequential increment)
    std::vector<uint8_t> rom64 = makePatternRom(65536, 0xA0);
    check(cart.loadData(&rom64[0], rom64.size()), "auto-load 64K");
    checkEq(cart.getMapper(), ATARI_MAPPER_F0, "auto-detect F0 mapper");
    checkEq(cart.read(0x1000), rom64[15 * 4096], "F0 starts in bank 15");
    cart.observeRead(0x1FF0, 0);
    checkEq(cart.read(0x1000), rom64[0], "F0 increments to bank 0");
    cart.observeWrite(0x1FF0, 0);
    checkEq(cart.read(0x1000), rom64[4096], "F0 increments to bank 1");

    // FE (8K, stack-triggered bank switch)
    std::vector<uint8_t> romFE = makePatternRom(8192, 0xB0);
    check(cart.loadDataWithMapper(&romFE[0], romFE.size(), ATARI_MAPPER_FE), "load FE");
    checkEq(cart.read(0x1000), romFE[0], "FE starts in bank 0");
    cart.observeWrite(0x01FE, 0x00);
    cart.observeRead(0xF000, 0xD0);
    checkEq(cart.read(0x1000), romFE[0x1000], "FE selects bank 1 for data code 110");
    cart.observeWrite(0x01FE, 0x00);
    cart.observeRead(0xD000, 0xF0);
    checkEq(cart.read(0x1000), romFE[0], "FE selects bank 0 for data code 111");
    cart.observeWrite(0x01FE, 0x00);
    cart.observeRead(0xD000, 0x00);
    checkEq(cart.read(0x1000), romFE[0], "FE ignores other data top bits");

    // 3F auto-detection via STA $3F pattern
    std::vector<uint8_t> romDetect(8192, 0xEA);
    romDetect[0x300] = 0x85;
    romDetect[0x301] = 0x3F;
    check(cart.loadData(&romDetect[0], romDetect.size()), "auto-load 3F signature");
    checkEq(cart.getMapper(), ATARI_MAPPER_3F, "auto-detect 3F mapper");

    // E0 auto-detection via several absolute hotspot references.
    std::vector<uint8_t> romE0Detect(8192, 0xEA);
    romE0Detect[0x300] = 0xAD;
    romE0Detect[0x301] = 0xE0;
    romE0Detect[0x302] = 0xFF;
    romE0Detect[0x304] = 0xAD;
    romE0Detect[0x305] = 0xE8;
    romE0Detect[0x306] = 0xFF;
    romE0Detect[0x308] = 0xAD;
    romE0Detect[0x309] = 0xF0;
    romE0Detect[0x30A] = 0xFF;
    check(cart.loadData(&romE0Detect[0], romE0Detect.size()), "auto-load E0 signature");
    checkEq(cart.getMapper(), ATARI_MAPPER_E0, "auto-detect E0 mapper");

    // E7 auto-detection via absolute hotspot references, no F6 hotspots.
    std::vector<uint8_t> romE7Detect(16384, 0xEA);
    romE7Detect[0x300] = 0xAD;
    romE7Detect[0x301] = 0xE0;
    romE7Detect[0x302] = 0xFF;
    romE7Detect[0x304] = 0xAD;
    romE7Detect[0x305] = 0xE8;
    romE7Detect[0x306] = 0xFF;
    check(cart.loadData(&romE7Detect[0], romE7Detect.size()), "auto-load E7 signature");
    checkEq(cart.getMapper(), ATARI_MAPPER_E7, "auto-detect E7 mapper");
}

static void testAtariBusMirrors() {
    Riot6532 riot;
    Tia tia;
    AtariBus bus;
    bus.setRiot(&riot);
    bus.setTia(&tia);
    bus.write(0x0080, 0x12);
    checkEq(bus.read(0x0080), 0x12, "Atari bus RIOT RAM");
    checkEq(bus.read(0x0180), 0x12, "Atari bus RIOT RAM stack mirror");
    checkEq(bus.read(0x0480), 0x12, "Atari bus RIOT RAM high mirror");
    bus.write(0x0281, 0x0F);
    checkEq(bus.read(0x0281), 0x0F, "Atari bus RIOT I/O");
    checkEq(bus.read(0x0289), 0x0F, "Atari bus RIOT I/O mirror");
    bus.write(0x0009, 0x46); // COLUBK
    checkEq(tia.readRegister(0x0E), 0x00, "TIA unused read address reads zero");
    bus.write(0x0049, 0x88); // TIA write mirror at +$40
    checkEq(tia.lastWritten[0x09], 0x88, "Atari bus TIA $40 write mirror");
    bus.write(0x0109, 0x66); // TIA address mirror at +$100
    checkEq(tia.lastWritten[0x09], 0x66, "Atari bus TIA $100 write mirror");
    riot.setPortAInput(0);
    tia.writeRegister(0x01, 0x00);
    tia.setFireButton(0, false);
    checkEq(bus.read(0x013C) & 0x80, 0x80, "Atari bus TIA input $100 mirror");
}

static std::vector<uint8_t> makeTinyAtariRom() {
    std::vector<uint8_t> rom(4096, 0);
    // At $F000: LDA #$46 ; STA COLUPF ($08) ; LDA #$F0 ; STA PF0 ($0D)
    //           LDA #$00 ; STA COLUBK ($09) ; JMP $F000
    uint8_t code[] = {
        0xA9, 0x46, 0x85, 0x08,
        0xA9, 0xF0, 0x85, 0x0D,
        0xA9, 0x00, 0x85, 0x09,
        0x4C, 0x00, 0xF0
    };
    memcpy(&rom[0], code, sizeof(code));
    rom[0xFFC] = 0x00;
    rom[0xFFD] = 0xF0;
    rom[0xFFE] = 0x00;
    rom[0xFFF] = 0xF0;
    return rom;
}

static void testAtariSystemIntegration() {
    std::vector<uint8_t> rom = makeTinyAtariRom();
    AtariSystem system;
    check(system.loadData(&rom[0], rom.size()), "AtariSystem load 4K ROM");
    checkEq(system.getWidth(), 160, "AtariSystem width");
    checkEq(system.getHeight(), 192, "AtariSystem NTSC height");
    checkEq(system.getMasterClockRate(), 3579545, "AtariSystem NTSC master clock");
    checkEq(system.getFrameMasterCycles(), 59736, "AtariSystem NTSC frame master cycles");
    check(system.usesMasterClock(), "AtariSystem uses master clock");
    system.setSampleRate(48000);
    int cycles = 0;
    while (!system.isFrameReady() && cycles < 200000) {
        system.clockMasterCycle();
        cycles++;
    }
    check(system.isFrameReady(), "AtariSystem produces a frame");
    check(cycles > 50000 && cycles < 70000, "AtariSystem NTSC frame cycle count");

    std::vector<uint8_t> pixels(160 * 192 * 3, 0);
    system.renderFrame(&pixels[0], 160 * 3);
    bool nonBlack = false;
    for (size_t i = 0; i < pixels.size(); i++) {
        if (pixels[i] != 0) {
            nonBlack = true;
            break;
        }
    }
    check(nonBlack, "AtariSystem renders non-black pixels");

    system.setPal(true);
    check(system.isPal(), "AtariSystem PAL flag");
    checkEq(system.getHeight(), 228, "AtariSystem PAL height");
    checkEq(system.getMasterClockRate(), 3546894, "AtariSystem PAL master clock");
    checkEq(system.getFrameMasterCycles(), 71136, "AtariSystem PAL frame master cycles");
    system.clearFrameReady();
    cycles = 0;
    while (!system.isFrameReady() && cycles < 250000) {
        system.clockMasterCycle();
        cycles++;
    }
    check(system.isFrameReady(), "AtariSystem PAL produces a frame");
    check(cycles > 65000 && cycles < 76000, "AtariSystem PAL frame cycle count");
    std::vector<uint8_t> palPixels(160 * 228 * 3, 0);
    system.renderFrame(&palPixels[0], 160 * 3);
    check(palPixels.size() == 160 * 228 * 3, "AtariSystem PAL render size");

    // Button mapping smoke test.
    system.releaseInput();
    system.setButton(EMU_BUTTON_A, true);
    system.setButton(EMU_BUTTON_UP, true);
    system.setButton(EMU_BUTTON_START, true);
    system.setButton(EMU_BUTTON_START, false);
    system.setButton(EMU_BUTTON_UP, false);
    system.setButton(EMU_BUTTON_A, false);
    check(true, "AtariSystem button calls safe");

    checkEq(atariPaletteColor(ATARI_PALETTE_NTSC, 0), 0x000000, "NTSC palette black");
    checkEq(atariPaletteColor(ATARI_PALETTE_NTSC, 7), 0xECECEC, "NTSC palette white");
    checkEq(atariPaletteColor(ATARI_PALETTE_PAL, 0), 0x000000, "PAL palette black");
    checkEq(atariPaletteColor(ATARI_PALETTE_SECAM, 1), 0x2121FF, "SECAM palette blue");
}

int main() {
    testCpu6507AddressBus();
    testRiotRamPortsAndTimer();
    testTiaFrameTimingAndPalette();
    testTiaPlayfieldColorsAndPriority();
    testTiaPlayersMissilesBallAndCollisions();
    testTiaInputsAudioAndWsyc();
    testCartridgeMappers();
    testAtariBusMirrors();
    testAtariSystemIntegration();

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
