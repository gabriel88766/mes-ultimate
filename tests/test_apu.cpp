#include "apu_nes.hpp"
#include "bus.hpp"
#include "cpu6502.hpp"
#include "oam_dma.hpp"
#include "ppu_nes.hpp"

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

static void checkNear(float got, float expected, float tolerance, const char *message) {
    checks++;
    float diff = got - expected;
    if (diff < 0) {
        diff = -diff;
    }
    if (diff > tolerance) {
        failures++;
        printf("FAIL: %s (got %f, expected %f)\n", message, (double)got, (double)expected);
    }
}

struct ApuHarness {
    ApuNes apu;
    bool irqAsserted;
    int irqChanges;
    int irqCount;

    ApuHarness() : irqAsserted(false), irqChanges(0), irqCount(0) {
        apu.setDivider(1);
        apu.setSampleRate(48000);
        apu.setIrqCallback([](void *context, bool asserted) {
            ApuHarness *self = static_cast<ApuHarness *>(context);
            self->irqAsserted = asserted;
            self->irqChanges++;
            if (asserted) {
                self->irqCount++;
            }
        }, this);
    }

    void tickCpu(int cycles) {
        for (int i = 0; i < cycles; i++) {
            apu.fallingEdgeCommon();
        }
    }

    void write(uint16_t address, uint8_t value) {
        apu.writeRegister(address, value);
    }

    uint8_t read(uint16_t address) {
        return apu.readRegister(address);
    }
};

static void testPowerUpAndFrameCounter() {
    ApuHarness h;
    checkEq(h.read(0x4015), 0x00, "APU power-up status is clear");

    h.tickCpu(29827);
    check(!h.apu.getFrameIrq(), "frame IRQ not set before the fourth frame step");
    h.tickCpu(1);
    check(h.apu.getFrameIrq(), "frame IRQ set on the 14914 GET phase");
    check(h.irqAsserted, "IRQ line asserted by frame IRQ");
    uint8_t status = h.read(0x4015);
    checkEq(status & 0x40, 0x40, "$4015 reports frame IRQ");
    check(!h.apu.getFrameIrq(), "reading $4015 clears frame IRQ");
    check(!h.irqAsserted, "IRQ line deasserted after clearing frame IRQ");

    // The frame IRQ window covers 14914 GET, 14914 PUT and the 14915 GET
    // wrap; clearing inside the window can be immediately re-set.
    h.tickCpu(1); // 14914 PUT
    check(h.apu.getFrameIrq(), "frame IRQ re-set on the 14914 PUT phase");
    h.read(0x4015);
    h.tickCpu(1); // 14915 GET wrap
    check(h.apu.getFrameIrq(), "frame IRQ re-set on the wrap GET phase");
    h.read(0x4015);
    h.tickCpu(1); // counter 0 PUT; clears after the IRQ window
    h.read(0x4015);
    check(!h.apu.getFrameIrq(), "frame IRQ stays clear after the wrap");

    // The same phase recurs 29830 CPU cycles later.
    h.tickCpu(29826);
    check(!h.apu.getFrameIrq(), "frame IRQ not set before the 29830-cycle period");
    h.tickCpu(1);
    check(h.apu.getFrameIrq(), "frame IRQ period is 29830 CPU cycles");
    h.read(0x4015);

    // Mode 1 (5-step) never asserts the frame IRQ.
    ApuHarness m;
    m.write(0x4017, 0x80);
    for (int i = 0; i < 30; i++) {
        m.tickCpu(1000);
    }
    check(!m.apu.getFrameIrq(), "5-step mode never sets frame IRQ");

    // $4017 resets the frame counter 3 CPU cycles after a PUT (write during
    // an APU cycle) and 4 CPU cycles after a GET (write between APU cycles).
    // $4017 bit 7 also clocks the quarter and half frame immediately, which
    // makes the reset time observable through a length counter.
    for (int phase = 0; phase < 2; phase++) {
        ApuHarness r;
        r.write(0x4015, 0x04);
        r.write(0x4008, 0x00);
        r.write(0x400A, 0x00);
        r.write(0x400B, 0x10); // triangle length index 2 => 20
        checkEq(r.apu.getLengthCounter(2), 20, "triangle length loaded before $4017");
        if (phase == 1) {
            r.tickCpu(1); // write $4017 on a GET cycle
        }
        r.write(0x4017, 0x80);
        int expectedDelay = (phase == 0) ? 4 : 5;
        for (int i = 1; i < expectedDelay; i++) {
            r.tickCpu(1);
            checkEq(r.apu.getLengthCounter(2), 20, "$4017 reset is delayed by 3 or 4 CPU cycles");
        }
        r.tickCpu(1);
        checkEq(r.apu.getLengthCounter(2), 19, "5-step $4017 reset clocks half frame at reset");
    }

    // Inhibit flag prevents frame IRQ after reset in both phases.
    for (int startDelay = 0; startDelay < 2; startDelay++) {
        ApuHarness r;
        r.tickCpu(startDelay);
        r.write(0x4017, 0x40);
        r.tickCpu(4);
        r.tickCpu(29829);
        check(!r.apu.getFrameIrq(), "inhibit bit prevents frame IRQ");
        uint8_t s = r.read(0x4015);
        checkEq(s & 0x40, 0x00, "status frame IRQ still clear with inhibit");
    }
}

static void testPalRegion() {
    ApuHarness h;
    check(!h.apu.isPal(), "APU powers up in NTSC mode");

    // Noise and DMC period tables switch between NTSC and PAL using the
    // latched register index.
    h.write(0x400E, 0x02); // noise period index 2: NTSC 16, PAL 14
    checkEq(h.apu.getNoisePeriod(), 16, "NTSC noise period table entry");
    h.write(0x4010, 0x0F); // DMC period index $F: NTSC 54, PAL 50
    checkEq(h.apu.getDmcPeriod(), 54, "NTSC DMC period table entry");
    h.apu.setPal(true);
    check(h.apu.isPal(), "setPal switches the APU to PAL");
    checkEq(h.apu.getNoisePeriod(), 14, "PAL noise period table entry");
    checkEq(h.apu.getDmcPeriod(), 50, "PAL DMC period table entry");
    h.apu.setPal(false);
    check(!h.apu.isPal(), "setPal(false) switches the APU back to NTSC");
    checkEq(h.apu.getNoisePeriod(), 16, "noise period restored on NTSC switch");
    checkEq(h.apu.getDmcPeriod(), 54, "DMC period restored on NTSC switch");

    // PAL 4-step frame counter: 4156 PUT quarter, 8313 PUT half, 12469 PUT
    // quarter, 16626 GET/PUT half+IRQ, and wrap at 16627 GET. The IRQ period is
    // 16627 APU cycles = 33254 CPU cycles.
    ApuHarness p;
    p.apu.setPal(true);
    p.tickCpu(33251);
    check(!p.apu.getFrameIrq(), "PAL frame IRQ not set before the fourth step");
    p.tickCpu(1);
    check(p.apu.getFrameIrq(), "PAL frame IRQ set on the 16626 GET phase");
    check(p.irqAsserted, "PAL frame IRQ asserts the CPU IRQ line");
    p.read(0x4015);
    p.tickCpu(1);
    check(p.apu.getFrameIrq(), "PAL frame IRQ re-set on the 16626 PUT phase");
    p.read(0x4015);
    p.tickCpu(1);
    check(p.apu.getFrameIrq(), "PAL frame IRQ re-set on the 16627 GET wrap");
    p.read(0x4015);
    p.tickCpu(1);
    p.read(0x4015);
    check(!p.apu.getFrameIrq(), "PAL frame IRQ stays clear after the wrap");
    p.tickCpu(33250);
    check(!p.apu.getFrameIrq(), "PAL frame IRQ not set before 33254 CPU cycles");
    p.tickCpu(1);
    check(p.apu.getFrameIrq(), "PAL frame IRQ period is 33254 CPU cycles");
    p.read(0x4015);

    // PAL 5-step frame counter wraps at 20783 APU cycles (= 41566 CPU cycles)
    // and never raises the frame IRQ.
    ApuHarness m;
    m.apu.setPal(true);
    m.write(0x4017, 0x80);
    m.tickCpu(5);
    m.tickCpu(41564);
    checkEq(m.apu.getFrameCycle(), 20783, "PAL 5-step frame counter reaches wrap value");
    m.tickCpu(1);
    checkEq(m.apu.getFrameCycle(), 0, "PAL 5-step frame counter wraps at 20783 GET");
    check(!m.apu.getFrameIrq(), "PAL 5-step mode never sets frame IRQ");

    // Region switches restart the frame counter so a sequencer position from
    // one region can never skip the other region's wrap point.
    ApuHarness n;
    n.write(0x4017, 0x80); // NTSC 5-step, wrap at 18641
    n.tickCpu(5);
    n.tickCpu(35000); // frame counter > PAL 4-step/5-step limits?
    check(n.apu.getFrameCycle() > 16627, "NTSC 5-step counter can exceed PAL wraps");
    n.apu.setPal(true);
    checkEq(n.apu.getFrameCycle(), 0, "NTSC to PAL switch resets the frame counter");

    ApuHarness q;
    q.apu.setPal(true);
    q.tickCpu(30000);
    checkEq(q.apu.getFrameCycle(), 15000, "PAL 4-step counter can exceed NTSC wrap");
    q.apu.setPal(false);
    checkEq(q.apu.getFrameCycle(), 0, "PAL to NTSC switch resets the frame counter");
}

static void testLengthCounterAndPulse() {
    ApuHarness h;
    h.write(0x4015, 0x0F);
    checkEq(h.apu.getLengthCounter(0), 0, "length starts zero");

    // Pulse 1: 50% duty, halt, constant volume 15, period $040, length index 0.
    h.write(0x4000, 0xBF);
    h.write(0x4001, 0x08);
    h.write(0x4002, 0x40);
    h.write(0x4003, 0x00);
    checkEq(h.apu.getLengthCounter(0), 10, "pulse length loaded from table");
    h.write(0x4015, 0x0F);
    checkEq(h.apu.getLengthCounter(0), 10, "reenabling keeps loaded pulse length");

    float maxMix = 0.0f;
    for (int i = 0; i < 600; i++) {
        h.tickCpu(1);
        float mix = h.apu.getMixerOutput();
        if (mix > maxMix) {
            maxMix = mix;
        }
    }
    check(maxMix > 0.10f, "pulse channel produces non-zero mixer output");

    // Clear halt ($4000 bit 5) and clock an immediate half frame via $4017.
    h.write(0x4000, 0x9F); // duty 2, halt clear, constant 15
    h.write(0x4003, 0x00);
    h.write(0x4017, 0x80);
    h.tickCpu(5);
    checkEq(h.apu.getLengthCounter(0), 9, "half frame decrements pulse length");

    // Let the 5-step sequencer run; half frames keep decrementing the length.
    h.tickCpu(29830);
    check(h.apu.getLengthCounter(0) < 9, "subsequent half frames decrement pulse length");

    // Clearing enable via $4015 zeroes the length counter immediately.
    h.write(0x4015, 0x00);
    checkEq(h.apu.getLengthCounter(0), 0, "$4015 disable clears length");
}

static void testTimerPeriods() {
    // Pulse timer period is (raw period + 1) APU cycles. With raw period 8 the
    // sequencer advances every 9 APU cycles = 18 CPU cycles. A 50% duty pulse
    // therefore stays high for 4 steps = 72 CPU cycles.
    ApuHarness p;
    p.write(0x4015, 0x01);
    p.write(0x4000, 0xBF); // 50% duty, halt/loop, constant volume 15
    p.write(0x4001, 0x08); // negate only: disables sweep muting/updates
    p.write(0x4002, 0x08); // raw period 8 (periods below 8 are muted)
    p.write(0x4003, 0x00);
    p.tickCpu(1);
    int highRun = 0;
    bool inHigh = false;
    for (int i = 0; i < 160; i++) {
        if (i > 0) {
            p.tickCpu(1);
        }
        float mix = p.apu.getMixerOutput();
        bool high = mix > 0.30f;
        if (!inHigh && high) {
            inHigh = true;
            highRun = 1;
        } else if (inHigh && high) {
            highRun++;
        } else if (inHigh && !high) {
            break;
        }
    }
    // 50% duty is four sequencer steps; each step lasts (8+1) APU cycles,
    // so the high run lasts 4 * 9 * 2 = 72 CPU cycles.
    checkEq((uint32_t)highRun, 72, "pulse timer interval is raw period + 1 APU cycles");

    // Triangle timer counts CPU cycles with period (raw + 1). Raw period 1
    // changes the triangle sequence every 2 CPU cycles; over 64 CPU cycles
    // the raw mixer output should change about 31 times (not every cycle).
    ApuHarness t;
    t.write(0x4015, 0x04);
    t.write(0x4008, 0x7F);
    t.write(0x400A, 0x01);
    t.write(0x400B, 0x10);
    t.write(0x4017, 0x80); // immediate quarter + half frame
    t.tickCpu(5);          // reset delay + start triangle
    float prev = t.apu.getMixerOutput();
    int transitions = 0;
    for (int i = 0; i < 64; i++) {
        t.tickCpu(1);
        float cur = t.apu.getMixerOutput();
        if (cur != prev) {
            transitions++;
        }
        prev = cur;
    }
    check(transitions >= 28 && transitions <= 34,
          "triangle timer interval is raw period + 1 CPU cycles");
}

static void testTriangleAndNoise() {
    ApuHarness h;
    h.write(0x4015, 0x0F);
    h.write(0x4008, 0x7F);
    h.write(0x400A, 0x20);
    h.write(0x400B, 0x10); // length index 2 (20), period high 0
    checkEq(h.apu.getLengthCounter(2), 20, "triangle length loaded");

    // $4017 bit 7 clocks quarter and half immediately, loading the linear
    // counter so the triangle sequencer is enabled.
    h.write(0x4017, 0x80);
    h.tickCpu(5);
    checkEq(h.apu.getLengthCounter(2), 19, "immediate half frame clocks triangle length");
    h.write(0x4017, 0x00);
    h.tickCpu(5);
    float minMix = 1.0f;
    float maxMix = 0.0f;
    for (int i = 0; i < 4000; i++) {
        h.tickCpu(1);
        float mix = h.apu.getMixerOutput();
        if (mix < minMix) {
            minMix = mix;
        }
        if (mix > maxMix) {
            maxMix = mix;
        }
    }
    check(maxMix > minMix + 0.01f, "triangle channel output varies over time");

    // Noise channel: constant volume 15, period 4 CPU cycles, length enabled.
    ApuHarness n;
    n.write(0x4015, 0x0F);
    n.write(0x400C, 0x3F);
    n.write(0x400E, 0x00);
    n.write(0x400F, 0x10);
    checkEq(n.apu.getLengthCounter(3), 20, "noise length loaded");
    bool sawNoise = false;
    for (int i = 0; i < 200; i++) {
        n.tickCpu(1);
        if (n.apu.getMixerOutput() > 0.001f) {
            sawNoise = true;
            break;
        }
    }
    check(sawNoise, "noise channel produces non-zero mixer output");
}

static void testDmcPlayback() {
    ApuHarness h;
    h.write(0x4010, 0x0F); // rate $F (54 CPU cycles), no loop, no IRQ
    h.write(0x4011, 0x00);
    h.write(0x4012, 0x00); // $C000
    h.write(0x4013, 0x00); // 1 byte
    h.write(0x4015, 0x10);
    checkEq(h.apu.getDmcBytesRemaining(), 1, "DMC length reload is 1 byte");
    checkEq(h.apu.getDmcAddress(), 0xC000, "DMC address reload");
    bool isLoad = false;
    check(h.apu.takeDmcDmaRequest(&isLoad), "DMC requests a sample fetch");
    check(isLoad, "initial DMC request is a load DMA");
    check(!h.apu.takeDmcDmaRequest(), "DMC request is only issued once");
    h.apu.completeDmcFetch(0xFF);
    checkEq(h.apu.getDmcBytesRemaining(), 0, "DMC bytes remaining decrements");
    checkEq(h.apu.getDmcAddress(), 0xC001, "DMC address increments");
    checkEq(h.read(0x4015) & 0x10, 0, "DMC playback status clears at end");

    // The reset DMC divider still holds the power-up period ($0 rate = 428
    // CPU cycles) before reloading with the newly written rate ($0F = 54).
    h.tickCpu(54 * 30);
    checkEq(h.apu.getDmcDac(), 16, "8-bit $FF sample raises DAC from 0 to 16");
    check(!h.apu.getDmcIrq(), "no DMC IRQ when disabled");

    // IRQ-enabled one-byte sample sets the flag when the last byte is fetched.
    ApuHarness q;
    q.write(0x4010, 0x8F); // IRQ enabled + rate $F
    q.write(0x4012, 0x00);
    q.write(0x4013, 0x00);
    q.write(0x4015, 0x10);
    check(q.apu.takeDmcDmaRequest(), "IRQ DMC requests fetch");
    q.apu.completeDmcFetch(0x00);
    check(q.apu.getDmcIrq(), "DMC IRQ flag set on final byte fetch");
    check(q.irqAsserted, "DMC IRQ asserted on CPU IRQ line");
    uint8_t status = q.read(0x4015);
    checkEq(status & 0x80, 0x80, "$4015 reports DMC IRQ");
    check(q.apu.getDmcIrq(), "reading $4015 does not clear DMC IRQ");
    q.write(0x4015, 0x10);
    check(!q.apu.getDmcIrq(), "writing $4015 clears DMC IRQ");
    check(!q.irqAsserted, "IRQ line deasserted after $4015 write");

    // Loop flag reloads the sample and suppresses IRQ.
    ApuHarness l;
    l.write(0x4010, 0xCF); // loop + IRQ enabled + rate $F
    l.write(0x4012, 0x00);
    l.write(0x4013, 0x00);
    l.write(0x4015, 0x10);
    check(l.apu.takeDmcDmaRequest(), "loop DMC requests fetch");
    l.apu.completeDmcFetch(0x55);
    checkEq(l.apu.getDmcBytesRemaining(), 1, "loop reloads length");
    checkEq(l.apu.getDmcAddress(), 0xC000, "loop reloads address");
    check(!l.apu.getDmcIrq(), "loop suppresses DMC IRQ");
    l.tickCpu(54 * 20);
    check(l.apu.takeDmcDmaRequest(), "loop requests next sample after buffer consumed");

    // Stopping DMC clears bytes remaining.
    l.write(0x4015, 0x00);
    checkEq(l.apu.getDmcBytesRemaining(), 0, "$4015 DMC disable clears bytes");
}

static void testMixerFormula() {
    ApuHarness h;
    // The triangle DAC holds its last value even when the channel is halted;
    // at power-up the sequencer value is 15, so the TND group is non-zero.
    float baseline = (float)(163.67 / (24329.0 / 45.0 + 100.0));
    checkNear(h.apu.getMixerOutput(), baseline, 0.001f, "tnd mixer uses triangle DAC level");

    // Adding DMC DAC 64 gives 3*15 + 64 = 109 in the TND denominator.
    h.write(0x4011, 0x40);
    float expected = (float)(163.67 / (24329.0 / 109.0 + 100.0));
    checkNear(h.apu.getMixerOutput(), expected, 0.001f, "tnd mixer table matches formula");
}

struct FlatBus : public Bus {
    uint8_t memory[65536];
    ApuNes *apu;
    Cpu6502 *cpu;
    OamDma *dma;
    int write4015Cycle;
    int write4014Count;
    int write4014FirstCycle;
    int write4014LastCycle;

    FlatBus() : apu(0), cpu(0), dma(0), write4015Cycle(0), write4014Count(0),
                write4014FirstCycle(0), write4014LastCycle(0) {
        memset(memory, 0, sizeof(memory));
    }

    uint8_t read(uint16_t address) {
        if (address == 0x4015 && apu != 0) {
            return apu->readRegister(address);
        }
        return memory[address];
    }

    void write(uint16_t address, uint8_t value) {
        if (address == 0x4014 && dma != 0) {
            write4014Count++;
            if (cpu != 0) {
                int cycle = (int)cpu->getCycleCount();
                if (write4014FirstCycle == 0) {
                    write4014FirstCycle = cycle;
                }
                write4014LastCycle = cycle;
            }
            dma->request(value);
            return;
        }
        if (apu != 0 && address >= 0x4010 && address <= 0x4017) {
            if (address == 0x4015 && cpu != 0) {
                write4015Cycle = (int)cpu->getCycleCount();
            }
            apu->writeRegister(address, value);
            return;
        }
        memory[address] = value;
    }
};

static void putByte(uint8_t *code, int *pos, uint8_t value) {
    code[*pos] = value;
    (*pos)++;
}

struct DmcProgramStats {
    int writeCycle;
    int loadFetchCycle;
    int reloadFetchCycle;
    int flagCycle;
    bool pcHaltedDuringReload;
};

// variant 0: normal program, DMC disabled
// variant 1: normal program, DMC enabled
// variant 2: one NOP before $4015 write (even write parity), disabled
// variant 3: one NOP before $4015 write (even write parity), enabled
// variant 4: STA $10 immediately after $4015 (write on load DMA target), enabled
static DmcProgramStats runDmcProgram(int variant) {
    FlatBus bus;
    Cpu6502 cpu;
    OamDma dma;
    ApuNes apu;
    bus.apu = &apu;
    bus.cpu = &cpu;
    cpu.setBus(&bus);
    cpu.setDivider(1);
    dma.setDivider(1);
    apu.setDivider(1);
    dma.setApu(&apu);
    dma.setBus(&bus);
    dma.setCpu(&cpu);
    apu.setSampleRate(48000);
    cpu.setIrq(false);

    uint8_t code[64];
    int n = 0;
    static const uint8_t regSetup[] = {
        0xA9, 0x0F, 0x8D, 0x10, 0x40, // LDA #$0F; STA $4010
        0xA9, 0x00, 0x8D, 0x11, 0x40, // LDA #$00; STA $4011
        0xA9, 0x00, 0x8D, 0x12, 0x40, // LDA #$00; STA $4012
        0xA9, 0x01, 0x8D, 0x13, 0x40  // LDA #$01; STA $4013 (17 bytes)
    };
    for (int i = 0; i < (int)sizeof(regSetup); i++) {
        putByte(code, &n, regSetup[i]);
    }
    bool enabled = (variant == 1 || variant == 3 || variant == 4);
    if (variant == 2 || variant == 3) {
        putByte(code, &n, 0x24); // BIT $00 (3 cycles) flips write parity
        putByte(code, &n, 0x00);
    }
    putByte(code, &n, 0xA9);
    putByte(code, &n, enabled ? 0x10 : 0x00);
    putByte(code, &n, 0x8D);
    putByte(code, &n, 0x15);
    putByte(code, &n, 0x40); // STA $4015
    if (variant == 4) {
        putByte(code, &n, 0x85); // STA $10 (write on GET target)
        putByte(code, &n, 0x10);
    }
    putByte(code, &n, 0xA9);
    putByte(code, &n, 0xAA);
    if (variant == 2 || variant == 3) {
        putByte(code, &n, 0xEA); // NOP
    }
    putByte(code, &n, 0x85);
    putByte(code, &n, 0x00); // STA $00
    int loopAddress = 0x8000 + n;
    putByte(code, &n, 0x4C);
    putByte(code, &n, (uint8_t)(loopAddress & 0xFF));
    putByte(code, &n, (uint8_t)(loopAddress >> 8));
    memcpy(bus.memory + 0x8000, code, (size_t)n);
    bus.memory[0xFFFC] = 0x00;
    bus.memory[0xFFFD] = 0x80;
    for (int i = 0; i < 64; i++) {
        bus.memory[0xC000 + i] = 0xFF;
    }

    cpu.reset();
    DmcProgramStats stats;
    memset(&stats, 0, sizeof(stats));
    stats.pcHaltedDuringReload = true;
    uint16_t previousAddress = apu.getDmcAddress();
    uint16_t pcReloadStart = 0;
    for (int cycle = 1; cycle <= 1000; cycle++) {
        cpu.fallingEdgeCommon();
        apu.fallingEdgeCommon();
        dma.fallingEdgeCommon();
        uint16_t address = apu.getDmcAddress();
        if (previousAddress == 0xC000 && address == 0xC001) {
            stats.loadFetchCycle = cycle;
        }
        if (previousAddress == 0xC001 && address == 0xC002) {
            stats.reloadFetchCycle = cycle;
        }
        previousAddress = address;
        if (bus.memory[0x0000] == 0xAA && stats.flagCycle == 0) {
            stats.flagCycle = cycle;
        }
        if (cycle == 806) {
            pcReloadStart = cpu.getPC();
        } else if (cycle > 806 && cycle <= 810) {
            if (cpu.getPC() != pcReloadStart) {
                stats.pcHaltedDuringReload = false;
            }
        }
    }
    stats.writeCycle = bus.write4015Cycle;
    return stats;
}

static void testDmcDmaTiming() {
    DmcProgramStats off = runDmcProgram(0);
    DmcProgramStats on = runDmcProgram(1);
    checkEq((uint32_t)off.writeCycle, 37, "normal program $4015 write cycle");
    check(on.loadFetchCycle != 0, "load DMC DMA fetches sample byte");
    checkEq((uint32_t)on.loadFetchCycle, 42, "load DMA on PUT write fetches 5 cycles after write");
    checkEq((uint32_t)on.reloadFetchCycle, 810, "reload DMA fetch occurs on GET after PUT schedule");
    checkEq((uint32_t)(on.flagCycle - off.flagCycle), 3, "load DMC DMA costs 3 CPU cycles");
    check(on.pcHaltedDuringReload, "CPU stays halted during reload DMC DMA");

    DmcProgramStats offEven = runDmcProgram(2);
    DmcProgramStats onEven = runDmcProgram(3);
    checkEq((uint32_t)offEven.writeCycle, 40, "even-parity program $4015 write cycle");
    checkEq((uint32_t)onEven.loadFetchCycle, 46, "load DMA on GET write fetches 6 cycles after write");
    checkEq((uint32_t)(onEven.flagCycle - offEven.flagCycle), 3, "even-parity load DMA costs 3 cycles");

    DmcProgramStats offWrite = runDmcProgram(0);
    DmcProgramStats onWrite = runDmcProgram(4);
    checkEq((uint32_t)onWrite.loadFetchCycle, 44, "load DMA delayed by CPU write on target cycle");
    // The delayed load DMA itself costs 4 stall cycles (halt retry, dummy,
    // alignment, get) instead of 3, and the extra STA $10 instruction adds
    // 3 cycles compared with the baseline program.
    checkEq((uint32_t)(onWrite.flagCycle - offWrite.flagCycle), 7, "write-delayed load DMA plus STA costs 7 cycles");
}

struct OamDmcHarness {
    FlatBus bus;
    Cpu6502 cpu;
    OamDma dma;
    ApuNes apu;

    OamDmcHarness() {
        bus.apu = &apu;
        bus.cpu = &cpu;
        cpu.setBus(&bus);
        cpu.setDivider(1);
        dma.setDivider(1);
        apu.setDivider(1);
        dma.setApu(&apu);
        dma.setBus(&bus);
        dma.setCpu(&cpu);
        apu.setSampleRate(48000);
        cpu.setIrq(false);
        static const uint8_t code[] = {0x4C, 0x00, 0x80}; // JMP $8000
        memcpy(bus.memory + 0x8000, code, sizeof(code));
        bus.memory[0xFFFC] = 0x00;
        bus.memory[0xFFFD] = 0x80;
        for (int i = 0; i < 256; i++) {
            bus.memory[0x0200 + i] = (uint8_t)(i ^ 0x5A);
        }
        for (int i = 0; i < 32; i++) {
            bus.memory[0xC000 + i] = 0xFF;
        }
    }

    bool remainingHitZero;

    int run(bool enableDmc, int *fetchCycles, int maxFetchCycles, uint64_t *transfers) {
        return runAt(enableDmc, 800, fetchCycles, maxFetchCycles, transfers);
    }

    int runAt(bool enableDmc, int requestCycle, int *fetchCycles, int maxFetchCycles,
              uint64_t *transfers) {
        remainingHitZero = false;
        apu.writeRegister(0x4010, 0x0F);
        apu.writeRegister(0x4011, 0x00);
        apu.writeRegister(0x4012, 0x00);
        apu.writeRegister(0x4013, 0x01); // 17 bytes: triggers reload DMAs
        apu.writeRegister(0x4015, enableDmc ? 0x10 : 0x00);
        for (int i = 0; i < maxFetchCycles; i++) {
            fetchCycles[i] = 0;
        }
        int fetchCount = 0;
        cpu.reset();
        int completedCycle = 0;
        uint16_t previousAddress = apu.getDmcAddress();
        for (int cycle = 1; cycle <= 1600; cycle++) {
            cpu.fallingEdgeCommon();
            if (cycle == requestCycle) {
                dma.request(0x02);
            }
            apu.fallingEdgeCommon();
            dma.fallingEdgeCommon();
            if (cycle >= requestCycle && dma.isActive() && dma.getRemainingCycles() == 0) {
                remainingHitZero = true;
            }
            uint16_t address = apu.getDmcAddress();
            if (address != previousAddress && fetchCount < maxFetchCycles) {
                fetchCycles[fetchCount++] = cycle;
            }
            previousAddress = address;
            if (completedCycle == 0 && !dma.isActive() && dma.getTransferCount() > 0 &&
                cycle >= requestCycle) {
                completedCycle = cycle;
            }
        }
        *transfers = dma.getTransferCount();
        return completedCycle;
    }
};

static void testDmcDmaDuringOamDma() {
    int fetchesOff[8];
    int fetchesOn[8];
    uint64_t transfersOff = 0;
    uint64_t transfersOn = 0;
    OamDmcHarness off;
    int completeOff = off.run(false, fetchesOff, 8, &transfersOff);
    OamDmcHarness on;
    int completeOn = on.run(true, fetchesOn, 8, &transfersOn);
    checkEq((uint32_t)completeOff, 1313, "OAM DMA completes in 513 cycles on GET write");
    checkEq((uint32_t)transfersOff, 1, "OAM DMA page transfer completes");
    checkEq((uint32_t)fetchesOn[0], 6, "DMC load fetch happens before OAM DMA starts");
    checkEq((uint32_t)fetchesOn[1], 810, "first DMC reload fetch occurs during active OAM DMA");
    checkEq((uint32_t)fetchesOn[2], 1242, "second DMC reload fetch occurs during active OAM DMA");
    // Each DMC get takes the OAM get cycle and forces one alignment cycle:
    // two DMC fetches cost 2 + 2 = 4 extra cycles.
    checkEq((uint32_t)(completeOn - completeOff), 4, "DMC DMA gets during OAM cost 2 cycles each");
    checkEq((uint32_t)transfersOn, 1, "OAM DMA completes after DMC conflicts");
    check(!off.remainingHitZero, "OAM DMA remaining cycle counter stays non-zero while active");
    check(!on.remainingHitZero, "OAM DMA remaining counter accounts for DMC conflicts");
}

static void testDmcDmaOamEdgeCases() {
    struct EdgeCase {
        int requestCycle;
        int expectedCompletion;
        int expectedOverhead;
        const char *description;
    };
    // DMC timeline for this harness: load fetch at cycle 6, reload fetches
    // at cycles 810 and 1242. With OAM requests at the chosen cycles:
    // - 3: OAM starts on a PUT write; its halt and the DMC load halt share
    //   GET cycle 4, and the DMC get at 6 displaces the first OAM get.
    // - 806: OAM starts on a GET write; both halts share PUT cycle 807, and
    //   the DMC gets at 810 and 1242 each displace an OAM get.
    // - 296: second-to-last OAM put at 807 coincides with the DMC reload
    //   halt; dummy/alignment overlap the last OAM get/put, so only the DMC
    //   get at 810 extends the transfer (1 extra cycle).
    // - 294: last OAM put at 807 coincides with the DMC reload halt; the
    //   dummy, alignment and get all extend past OAM completion (3 cycles).
    static const EdgeCase cases[] = {
        {3, 519, 2, "DMC load halt at the start of OAM DMA"},
        {806, 1323, 4, "DMC reload halt at the start of OAM DMA"},
        {296, 810, 1, "DMC reload at the second-to-last OAM put"},
        {294, 810, 3, "DMC reload at the last OAM put"}
    };
    for (int i = 0; i < (int)(sizeof(cases) / sizeof(cases[0])); i++) {
        int offFetches[8];
        int onFetches[8];
        uint64_t offTransfers = 0;
        uint64_t onTransfers = 0;
        OamDmcHarness off;
        int offCompletion = off.runAt(false, cases[i].requestCycle, offFetches, 8, &offTransfers);
        OamDmcHarness on;
        int onCompletion = on.runAt(true, cases[i].requestCycle, onFetches, 8, &onTransfers);
        checkEq((uint32_t)onFetches[0], 6, cases[i].description);
        checkEq((uint32_t)onFetches[1], 810, cases[i].description);
        checkEq((uint32_t)(onCompletion - offCompletion), (uint32_t)cases[i].expectedOverhead,
                cases[i].description);
        checkEq((uint32_t)onCompletion, (uint32_t)cases[i].expectedCompletion,
                cases[i].description);
        checkEq((uint32_t)onTransfers, 1, cases[i].description);
        checkEq((uint32_t)offTransfers, 1, cases[i].description);
    }
}

static void testOamDmaRmwLatestPage() {
    FlatBus bus;
    Cpu6502 cpu;
    OamDma dma;
    PpuNes ppu;
    bus.dma = &dma;
    bus.cpu = &cpu;
    cpu.setBus(&bus);
    cpu.setDivider(1);
    dma.setDivider(1);
    dma.setBus(&bus);
    dma.setCpu(&cpu);
    dma.setPpu(&ppu);
    cpu.setIrq(false);

    for (int i = 0; i < 256; i++) {
        bus.memory[i] = 0x11;
        bus.memory[0x0100 + i] = 0x22;
    }
    bus.memory[0x4014] = 0x00;
    static const uint8_t code[] = {
        0xEE, 0x14, 0x40, // INC $4014: two consecutive writes, 0 then 1
        0x4C, 0x03, 0x80  // JMP $8003
    };
    memcpy(bus.memory + 0x8000, code, sizeof(code));
    bus.memory[0xFFFC] = 0x00;
    bus.memory[0xFFFD] = 0x80;
    cpu.reset();

    int completionCycle = 0;
    bool remainingHitZero = false;
    for (int cycle = 1; cycle <= 700; cycle++) {
        cpu.fallingEdgeCommon();
        dma.fallingEdgeCommon();
        if (dma.isActive() && dma.getRemainingCycles() == 0) {
            remainingHitZero = true;
        }
        if (completionCycle == 0 && dma.getTransferCount() > 0) {
            completionCycle = cycle;
        }
    }
    checkEq((uint32_t)bus.write4014Count, 2, "INC $4014 performs two writes");
    checkEq((uint32_t)bus.write4014FirstCycle, 12, "first RMW write cycle");
    checkEq((uint32_t)bus.write4014LastCycle, 13, "second RMW write cycle");
    checkEq((uint32_t)completionCycle, 527,
            "OAM DMA starts after the last RMW write and takes 514 cycles");
    checkEq((uint32_t)dma.getTransferCount(), 1, "a single OAM transfer runs");
    check(!remainingHitZero, "OAM remaining counter is positive throughout delayed start");
    bool copiedSecondPage = true;
    for (int i = 0; i < 256; i++) {
        if (ppu.getOamData((uint8_t)i) != 0x22) {
            copiedSecondPage = false;
        }
    }
    check(copiedSecondPage, "OAM DMA copies the most recently written page");
}

static void testSampleGeneration() {
    ApuHarness h;
    ApuNes small;
    small.setDivider(1);
    small.setSampleRate(48000);
    h.write(0x4015, 0x0F);
    h.write(0x4000, 0xBF);
    h.write(0x4001, 0x08);
    h.write(0x4002, 0x40);
    h.write(0x4003, 0x00);
    int16_t samples[512];
    int total = 0;
    for (int i = 0; i < 1789773; i++) {
        h.tickCpu(1);
        if ((i & 4095) == 4095) {
            int count;
            while ((count = h.apu.readSamples(samples, 512)) > 0) {
                total += count;
            }
        }
    }
    int count;
    while ((count = h.apu.readSamples(samples, 512)) > 0) {
        total += count;
    }
    check(total > 47900 && total < 48100, "about 48 kHz samples are produced per second of CPU time");

    // PAL CPU clock is 1,662,607 Hz; resampling uses that rate when the APU is
    // switched to PAL.
    ApuHarness pal;
    pal.apu.setPal(true);
    pal.write(0x4015, 0x0F);
    pal.write(0x4000, 0xBF);
    pal.write(0x4001, 0x08);
    pal.write(0x4002, 0x40);
    pal.write(0x4003, 0x00);
    int palTotal = 0;
    for (int i = 0; i < 1662607; i++) {
        pal.tickCpu(1);
        if ((i & 4095) == 4095) {
            int palCount;
            while ((palCount = pal.apu.readSamples(samples, 512)) > 0) {
                palTotal += palCount;
            }
        }
    }
    int palCount;
    while ((palCount = pal.apu.readSamples(samples, 512)) > 0) {
        palTotal += palCount;
    }
    check(palTotal > 47900 && palTotal < 48100,
          "about 48 kHz samples are produced per second of PAL CPU time");

    small.writeRegister(0x4015, 0x00);
    small.setSampleRate(0);
    checkEq((uint32_t)small.getSampleRate(), 8000, "sample rate is clamped to a sane minimum");
}

int main() {
    testPowerUpAndFrameCounter();
    testPalRegion();
    testLengthCounterAndPulse();
    testTimerPeriods();
    testTriangleAndNoise();
    testDmcPlayback();
    testMixerFormula();
    testDmcDmaTiming();
    testDmcDmaDuringOamDma();
    testDmcDmaOamEdgeCases();
    testOamDmaRmwLatestPage();
    testSampleGeneration();
    if (failures != 0) {
        printf("%d/%d checks failed\n", failures, checks);
        return 1;
    }
    printf("APU: %d checks passed\n", checks);
    return 0;
}
