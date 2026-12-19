#include "cpu6502.hpp"
#include "masterclock.hpp"

#include <cstdio>
#include <cstring>
#include <vector>

static const uint8_t FLAG_C = 0x01;
static const uint8_t FLAG_Z = 0x02;
static const uint8_t FLAG_I = 0x04;
static const uint8_t FLAG_D = 0x08;
static const uint8_t FLAG_B = 0x10;
static const uint8_t FLAG_U = 0x20;
static const uint8_t FLAG_V = 0x40;
static const uint8_t FLAG_N = 0x80;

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

struct Access {
    uint16_t address;
    uint8_t value;
    bool write;
};

class TestBus : public Bus {
public:
    uint8_t memory[65536];
    bool logEnabled;
    std::vector<Access> log;
    TestBus() : logEnabled(false) {
        memset(memory, 0, sizeof(memory));
    }
    uint8_t read(uint16_t address) {
        uint8_t value = memory[address];
        if (logEnabled) {
            Access a;
            a.address = address;
            a.value = value;
            a.write = false;
            log.push_back(a);
        }
        return value;
    }
    void write(uint16_t address, uint8_t value) {
        memory[address] = value;
        if (logEnabled) {
            Access a;
            a.address = address;
            a.value = value;
            a.write = true;
            log.push_back(a);
        }
    }
    void clearLog() {
        log.clear();
    }
};

class System {
public:
    TestBus bus;
    Cpu6502 cpu;
    MasterClock masterClock;
    System() {
        cpu.setBus(&bus);
        masterClock.addHardware(&cpu);
    }
    void cycle() {
        masterClock.clock();
        masterClock.clock();
    }
    void cycles(int count) {
        for (int i = 0; i < count; i++) {
            cycle();
        }
    }
    void reset() {
        cpu.reset();
        cycles(7);
    }
    void load(uint16_t address, const uint8_t *data, int count) {
        for (int i = 0; i < count; i++) {
            bus.memory[(uint16_t)(address + i)] = data[i];
        }
    }
    void setVector(uint16_t address, uint16_t target) {
        bus.memory[address] = (uint8_t)(target & 0xFF);
        bus.memory[(uint16_t)(address + 1)] = (uint8_t)(target >> 8);
    }
};

static void checkReadLog(System &sys, const uint16_t *addresses, int count, const char *message) {
    bool ok = (int)sys.bus.log.size() == count;
    if (ok) {
        for (int i = 0; i < count; i++) {
            if (sys.bus.log[i].write || sys.bus.log[i].address != addresses[i]) {
                ok = false;
                break;
            }
        }
    }
    if (!ok) {
        printf("FAIL: %s\n", message);
        printf("  expected reads:");
        for (int i = 0; i < count; i++) {
            printf(" %04X", addresses[i]);
        }
        printf("\n  actual:");
        for (size_t i = 0; i < sys.bus.log.size(); i++) {
            printf(" %c%04X", sys.bus.log[i].write ? 'W' : 'R', sys.bus.log[i].address);
        }
        printf("\n");
    }
    checks++;
    if (!ok) {
        failures++;
    }
}

static void testReset() {
    System sys;
    sys.setVector(0xFFFC, 0x8000);
    sys.cpu.setA(0x12);
    sys.cpu.setX(0x34);
    sys.cpu.setY(0x56);
    sys.cpu.setP(0xC9);
    sys.bus.logEnabled = true;
    sys.cpu.reset();
    sys.cycles(7);
    sys.bus.logEnabled = false;
    checkEq(sys.cpu.getPC(), 0x8000, "reset PC");
    checkEq(sys.cpu.getS(), 0xFD, "reset S");
    checkEq(sys.cpu.getA(), 0x12, "reset preserves A");
    checkEq(sys.cpu.getX(), 0x34, "reset preserves X");
    checkEq(sys.cpu.getY(), 0x56, "reset preserves Y");
    check((sys.cpu.getP() & FLAG_I) != 0, "reset sets I");
    check((sys.cpu.getP() & FLAG_C) != 0, "reset preserves C");
    check((sys.cpu.getP() & FLAG_D) != 0, "reset preserves D");
    check(sys.cpu.isAtInstructionBoundary(), "reset ends at instruction boundary");
    checkEq(sys.bus.log.size(), 7, "reset takes 7 bus cycles");
    bool writes = false;
    for (size_t i = 0; i < sys.bus.log.size(); i++) {
        if (sys.bus.log[i].write) {
            writes = true;
        }
    }
    check(!writes, "reset performs no writes");
    uint16_t expected[] = { 0x0000, 0x0000, 0x0100, 0x01FF, 0x01FE, 0xFFFC, 0xFFFD };
    checkReadLog(sys, expected, 7, "reset bus sequence");
}

static void testBasicLoadStore() {
    System sys;
    uint8_t code[] = { 0xA9, 0x42, 0x85, 0x10, 0xA5, 0x10 };
    sys.load(0x0200, code, sizeof(code));
    sys.reset();
    sys.cpu.setPC(0x0200);
    sys.cycles(2);
    checkEq(sys.cpu.getA(), 0x42, "LDA immediate");
    checkEq(sys.cpu.getPC(), 0x0202, "LDA immediate PC");
    check((sys.cpu.getP() & (FLAG_Z | FLAG_N)) == 0, "LDA immediate flags");
    sys.cycles(3);
    checkEq(sys.bus.memory[0x0010], 0x42, "STA zero page");
    checkEq(sys.cpu.getPC(), 0x0204, "STA zero page PC");
    sys.cycles(3);
    checkEq(sys.cpu.getA(), 0x42, "LDA zero page");
    checkEq(sys.cpu.getPC(), 0x0206, "LDA zero page PC");
}

static void testIndexedReadsAndWrites() {
    System sys;
    uint8_t ldaAbsX[] = { 0xBD, 0xF0, 0x12 };
    sys.load(0x1000, ldaAbsX, sizeof(ldaAbsX));
    sys.bus.memory[0x1310] = 0x55;
    sys.bus.memory[0x1210] = 0xAA;
    sys.reset();
    sys.cpu.setPC(0x1000);
    sys.cpu.setX(0x20);
    sys.bus.clearLog();
    sys.bus.logEnabled = true;
    sys.cycles(5);
    sys.bus.logEnabled = false;
    checkEq(sys.cpu.getA(), 0x55, "LDA abs,X page crossing value");
    uint16_t expectedCross[] = { 0x1000, 0x1001, 0x1002, 0x1210, 0x1310 };
    checkReadLog(sys, expectedCross, 5, "LDA abs,X page crossing bus sequence");

    uint8_t ldaAbsXNoCross[] = { 0xBD, 0x00, 0x12 };
    sys.load(0x1000, ldaAbsXNoCross, sizeof(ldaAbsXNoCross));
    sys.bus.memory[0x1220] = 0x66;
    sys.cpu.setPC(0x1000);
    sys.cpu.setX(0x20);
    sys.bus.clearLog();
    sys.bus.logEnabled = true;
    sys.cycles(4);
    sys.bus.logEnabled = false;
    checkEq(sys.cpu.getA(), 0x66, "LDA abs,X no crossing value");
    uint16_t expectedNoCross[] = { 0x1000, 0x1001, 0x1002, 0x1220 };
    checkReadLog(sys, expectedNoCross, 4, "LDA abs,X no crossing bus sequence");

    uint8_t staAbsX[] = { 0x9D, 0x00, 0x12 };
    sys.load(0x1000, staAbsX, sizeof(staAbsX));
    sys.cpu.setPC(0x1000);
    sys.cpu.setX(0x20);
    sys.cpu.setA(0x77);
    sys.bus.clearLog();
    sys.bus.logEnabled = true;
    sys.cycles(5);
    sys.bus.logEnabled = false;
    checkEq(sys.bus.memory[0x1220], 0x77, "STA abs,X value");
    checkEq(sys.bus.log.size(), 5, "STA abs,X cycle count");
    if (sys.bus.log.size() == 5) {
        check(!sys.bus.log[3].write && sys.bus.log[3].address == 0x1220, "STA abs,X dummy read");
        check(sys.bus.log[4].write && sys.bus.log[4].address == 0x1220 &&
              sys.bus.log[4].value == 0x77, "STA abs,X final write");
    }
}

static void testReadModifyWrite() {
    System sys;
    uint8_t incAbs[] = { 0xEE, 0x00, 0x03 };
    sys.load(0x1000, incAbs, sizeof(incAbs));
    sys.bus.memory[0x0300] = 0x7F;
    sys.reset();
    sys.cpu.setPC(0x1000);
    sys.bus.clearLog();
    sys.bus.logEnabled = true;
    sys.cycles(6);
    sys.bus.logEnabled = false;
    checkEq(sys.bus.memory[0x0300], 0x80, "INC absolute result");
    check((sys.cpu.getP() & FLAG_N) != 0, "INC negative flag");
    checkEq(sys.bus.log.size(), 6, "INC absolute cycle count");
    bool writeTrace = sys.bus.log.size() == 6 &&
        !sys.bus.log[3].write && sys.bus.log[3].address == 0x0300 &&
        sys.bus.log[4].write && sys.bus.log[4].value == 0x7F &&
        sys.bus.log[5].write && sys.bus.log[5].value == 0x80;
    check(writeTrace, "INC absolute dummy write trace");

    uint8_t aslAbsX[] = { 0x1E, 0xF0, 0x12 };
    sys.load(0x1000, aslAbsX, sizeof(aslAbsX));
    sys.bus.memory[0x1310] = 0x81;
    sys.bus.memory[0x1210] = 0x00;
    sys.cpu.setPC(0x1000);
    sys.cpu.setX(0x20);
    sys.bus.clearLog();
    sys.bus.logEnabled = true;
    sys.cycles(7);
    sys.bus.logEnabled = false;
    checkEq(sys.bus.memory[0x1310], 0x02, "ASL abs,X result");
    check((sys.cpu.getP() & FLAG_C) != 0, "ASL abs,X carry");
    checkEq(sys.bus.log.size(), 7, "ASL abs,X cycle count");
    if (sys.bus.log.size() == 7) {
        check(!sys.bus.log[3].write && sys.bus.log[3].address == 0x1210, "ASL abs,X dummy read");
        check(!sys.bus.log[4].write && sys.bus.log[4].address == 0x1310, "ASL abs,X reread");
        check(sys.bus.log[5].write && sys.bus.log[5].value == 0x81, "ASL abs,X write old");
        check(sys.bus.log[6].write && sys.bus.log[6].value == 0x02, "ASL abs,X write new");
    }
}

static void testBranches() {
    System sys;
    sys.reset();
    uint8_t branch[] = { 0xD0, 0x02 };
    sys.load(0x1000, branch, sizeof(branch));
    sys.cpu.setPC(0x1000);
    sys.cpu.setP(0x00);
    sys.bus.clearLog();
    sys.bus.logEnabled = true;
    sys.cycles(3);
    sys.bus.logEnabled = false;
    checkEq(sys.cpu.getPC(), 0x1004, "BNE taken PC");
    uint16_t expectedTaken[] = { 0x1000, 0x1001, 0x1002 };
    checkReadLog(sys, expectedTaken, 3, "BNE taken bus sequence");

    sys.cpu.setPC(0x1000);
    sys.cpu.setP(FLAG_Z);
    sys.bus.clearLog();
    sys.bus.logEnabled = true;
    sys.cycles(2);
    sys.bus.logEnabled = false;
    checkEq(sys.cpu.getPC(), 0x1002, "BNE not taken PC");
    uint16_t expectedNotTaken[] = { 0x1000, 0x1001 };
    checkReadLog(sys, expectedNotTaken, 2, "BNE not taken bus sequence");

    sys.load(0x10FD, branch, sizeof(branch));
    sys.cpu.setPC(0x10FD);
    sys.cpu.setP(0x00);
    sys.bus.clearLog();
    sys.bus.logEnabled = true;
    sys.cycles(4);
    sys.bus.logEnabled = false;
    checkEq(sys.cpu.getPC(), 0x1101, "BNE page-crossing PC");
    uint16_t expectedCross[] = { 0x10FD, 0x10FE, 0x10FF, 0x1001 };
    checkReadLog(sys, expectedCross, 4, "BNE page-crossing bus sequence");
}

static void testJumpsAndSubroutines() {
    System sys;
    sys.reset();
    uint8_t jmpInd[] = { 0x6C, 0xFF, 0x12 };
    sys.load(0x1000, jmpInd, sizeof(jmpInd));
    sys.bus.memory[0x12FF] = 0x34;
    sys.bus.memory[0x1200] = 0x12;
    sys.bus.memory[0x1300] = 0x99;
    sys.cpu.setPC(0x1000);
    sys.bus.clearLog();
    sys.bus.logEnabled = true;
    sys.cycles(5);
    sys.bus.logEnabled = false;
    checkEq(sys.cpu.getPC(), 0x1234, "JMP indirect page wrap bug");
    uint16_t expectedJmp[] = { 0x1000, 0x1001, 0x1002, 0x12FF, 0x1200 };
    checkReadLog(sys, expectedJmp, 5, "JMP indirect bus sequence");

    uint8_t jsrCode[] = { 0x20, 0x34, 0x12 };
    uint8_t rtsCode[] = { 0x60 };
    sys.load(0x1000, jsrCode, sizeof(jsrCode));
    sys.load(0x1234, rtsCode, sizeof(rtsCode));
    sys.cpu.setPC(0x1000);
    sys.cycles(6);
    checkEq(sys.cpu.getPC(), 0x1234, "JSR target");
    checkEq(sys.cpu.getS(), 0xFB, "JSR stack pointer");
    checkEq(sys.bus.memory[0x01FD], 0x10, "JSR pushed PCH");
    checkEq(sys.bus.memory[0x01FC], 0x02, "JSR pushed PCL");
    sys.cycles(6);
    checkEq(sys.cpu.getPC(), 0x1003, "RTS return PC");
    checkEq(sys.cpu.getS(), 0xFD, "RTS stack pointer");
}

static void testStackAndFlags() {
    System sys;
    sys.reset();
    uint8_t code[] = { 0x48, 0x08, 0x68, 0x28 };
    sys.load(0x2000, code, sizeof(code));
    sys.cpu.setPC(0x2000);
    sys.cpu.setP(0xC1);
    sys.cpu.setA(0x3C);
    sys.cycles(3);
    checkEq(sys.cpu.getS(), 0xFC, "PHA S");
    checkEq(sys.bus.memory[0x01FD], 0x3C, "PHA value");
    sys.cycles(3);
    checkEq(sys.cpu.getS(), 0xFB, "PHP S");
    checkEq(sys.bus.memory[0x01FC], 0xF1, "PHP B and U bits");
    sys.cycles(4);
    checkEq(sys.cpu.getS(), 0xFC, "PLA S");
    checkEq(sys.cpu.getA(), 0xF1, "PLA value");
    check((sys.cpu.getP() & FLAG_N) != 0, "PLA N flag");
    sys.cycles(4);
    checkEq(sys.cpu.getS(), 0xFD, "PLP S");
    checkEq(sys.cpu.getP(), 0x2C, "PLP masks B and bit5");
}

static void testDecimalAndArithmetic() {
    System sys;
    sys.reset();
    uint8_t adcImm[] = { 0x69, 0x00 };
    sys.load(0x0200, adcImm, sizeof(adcImm));

    sys.cpu.setPC(0x0200);
    sys.cpu.setA(0x50);
    sys.cpu.setP(0x00);
    sys.bus.memory[0x0201] = 0x50;
    sys.cycles(2);
    checkEq(sys.cpu.getA(), 0xA0, "binary ADC result");
    check((sys.cpu.getP() & FLAG_V) != 0, "binary ADC overflow");
    check((sys.cpu.getP() & FLAG_C) == 0, "binary ADC carry");
    check((sys.cpu.getP() & FLAG_N) != 0, "binary ADC negative");

    sys.cpu.setPC(0x0200);
    sys.cpu.setA(0x99);
    sys.cpu.setP(FLAG_D);
    sys.bus.memory[0x0201] = 0x01;
    sys.cycles(2);
    checkEq(sys.cpu.getA(), 0x00, "decimal ADC result");
    check((sys.cpu.getP() & FLAG_C) != 0, "decimal ADC carry");
    check((sys.cpu.getP() & FLAG_N) != 0, "decimal ADC N before upper fixup");

    uint8_t sbcImm[] = { 0xE9, 0x00 };
    sys.load(0x0200, sbcImm, sizeof(sbcImm));
    sys.cpu.setPC(0x0200);
    sys.cpu.setA(0x42);
    sys.cpu.setP(FLAG_D | FLAG_C);
    sys.bus.memory[0x0201] = 0x27;
    sys.cycles(2);
    checkEq(sys.cpu.getA(), 0x15, "decimal SBC result");
    check((sys.cpu.getP() & FLAG_C) != 0, "decimal SBC carry");

    sys.cpu.setPC(0x0200);
    sys.cpu.setA(0x00);
    sys.cpu.setP(FLAG_D | FLAG_C);
    sys.bus.memory[0x0201] = 0x01;
    sys.cycles(2);
    checkEq(sys.cpu.getA(), 0x99, "decimal SBC borrow result");
    check((sys.cpu.getP() & FLAG_C) == 0, "decimal SBC borrow carry");

    sys.load(0x0200, adcImm, sizeof(adcImm));
    sys.cpu.setDecimalEnabled(false);
    sys.cpu.setPC(0x0200);
    sys.cpu.setA(0x09);
    sys.cpu.setP(FLAG_D);
    sys.bus.memory[0x0201] = 0x01;
    sys.cycles(2);
    checkEq(sys.cpu.getA(), 0x0A, "NES 2A03 decimal disabled");
    check((sys.cpu.getP() & FLAG_D) != 0, "NES 2A03 D flag remains set");
}

static void testBitAndTransfers() {
    System sys;
    sys.reset();
    uint8_t bitZp[] = { 0x24, 0x10 };
    sys.load(0x0200, bitZp, sizeof(bitZp));
    sys.bus.memory[0x0010] = 0xC0;
    sys.cpu.setPC(0x0200);
    sys.cpu.setA(0x0F);
    sys.cpu.setP(0x00);
    sys.cycles(3);
    check((sys.cpu.getP() & FLAG_N) != 0, "BIT N");
    check((sys.cpu.getP() & FLAG_V) != 0, "BIT V");
    check((sys.cpu.getP() & FLAG_Z) != 0, "BIT Z");

    uint8_t transfers[] = { 0xA9, 0x80, 0xAA, 0x8A, 0xA8, 0x98 };
    sys.load(0x0300, transfers, sizeof(transfers));
    sys.cpu.setPC(0x0300);
    sys.cpu.setX(0);
    sys.cpu.setY(0);
    sys.cycles(2);
    sys.cycles(2);
    checkEq(sys.cpu.getX(), 0x80, "TAX");
    sys.cpu.setA(0);
    sys.cycles(2);
    checkEq(sys.cpu.getA(), 0x80, "TXA");
    check((sys.cpu.getP() & FLAG_N) != 0, "TXA N");
    sys.cycles(2);
    checkEq(sys.cpu.getY(), 0x80, "TAY");
    sys.cpu.setY(0x7F);
    sys.cpu.setA(0);
    sys.cycles(2);
    checkEq(sys.cpu.getA(), 0x7F, "TYA");
}

static void testIllegalOpcodes() {
    System sys;
    sys.reset();
    uint8_t laxZp[] = { 0xA7, 0x10 };
    sys.load(0x0400, laxZp, sizeof(laxZp));
    sys.bus.memory[0x0010] = 0x5A;
    sys.cpu.setPC(0x0400);
    sys.cycles(3);
    checkEq(sys.cpu.getA(), 0x5A, "LAX A");
    checkEq(sys.cpu.getX(), 0x5A, "LAX X");

    uint8_t saxZp[] = { 0x87, 0x10 };
    sys.load(0x0410, saxZp, sizeof(saxZp));
    sys.cpu.setPC(0x0410);
    sys.cpu.setA(0xF0);
    sys.cpu.setX(0x3C);
    sys.cycles(3);
    checkEq(sys.bus.memory[0x0010], 0x30, "SAX store");

    uint8_t sloZp[] = { 0x07, 0x10 };
    sys.load(0x0420, sloZp, sizeof(sloZp));
    sys.bus.memory[0x0010] = 0x81;
    sys.cpu.setPC(0x0420);
    sys.cpu.setA(0x00);
    sys.cpu.setP(0x00);
    sys.cycles(5);
    checkEq(sys.bus.memory[0x0010], 0x02, "SLO memory");
    checkEq(sys.cpu.getA(), 0x02, "SLO accumulator");
    check((sys.cpu.getP() & FLAG_C) != 0, "SLO carry");

    uint8_t sbx[] = { 0xCB, 0x10 };
    sys.load(0x0430, sbx, sizeof(sbx));
    sys.cpu.setPC(0x0430);
    sys.cpu.setA(0xFF);
    sys.cpu.setX(0x20);
    sys.cpu.setP(0x00);
    sys.cycles(2);
    checkEq(sys.cpu.getX(), 0x10, "SBX result");
    check((sys.cpu.getP() & FLAG_C) != 0, "SBX carry");

    uint8_t arrBin[] = { 0x6B, 0x80 };
    sys.load(0x0440, arrBin, sizeof(arrBin));
    sys.cpu.setPC(0x0440);
    sys.cpu.setA(0xFF);
    sys.cpu.setP(FLAG_C);
    sys.cycles(2);
    checkEq(sys.cpu.getA(), 0xC0, "ARR binary result");
    check((sys.cpu.getP() & FLAG_V) != 0, "ARR binary overflow");
}

static void testInterruptsAndHijack() {
    {
        System sys;
        sys.reset();
        uint8_t brk[] = { 0x00 };
        sys.load(0x2000, brk, sizeof(brk));
        sys.setVector(0xFFFE, 0x6000);
        sys.cpu.setPC(0x2000);
        sys.cpu.setP(0xC1);
        sys.cycles(7);
        checkEq(sys.cpu.getPC(), 0x6000, "BRK vector");
        checkEq(sys.cpu.getS(), 0xFA, "BRK stack pointer");
        checkEq(sys.bus.memory[0x01FD], 0x20, "BRK pushed PCH");
        checkEq(sys.bus.memory[0x01FC], 0x02, "BRK pushed PCL");
        checkEq(sys.bus.memory[0x01FB], 0xF1, "BRK pushed P with B");
        check((sys.cpu.getP() & FLAG_I) != 0, "BRK sets I");
    }
    {
        System sys;
        sys.reset();
        uint8_t nop[] = { 0xEA, 0xEA };
        sys.load(0x2000, nop, sizeof(nop));
        sys.setVector(0xFFFE, 0x6000);
        sys.cpu.setPC(0x2000);
        sys.cpu.setP(0x00);
        sys.cpu.setIrq(true);
        sys.cycles(2);
        check(sys.cpu.isAtInstructionBoundary() == false, "IRQ sequence pending after NOP");
        sys.cycles(7);
        sys.cpu.setIrq(false);
        checkEq(sys.cpu.getPC(), 0x6000, "IRQ vector");
        checkEq(sys.cpu.getS(), 0xFA, "IRQ stack pointer");
        checkEq(sys.bus.memory[0x01FD], 0x20, "IRQ pushed PCH");
        checkEq(sys.bus.memory[0x01FC], 0x01, "IRQ pushed PCL");
        checkEq(sys.bus.memory[0x01FB], 0x20, "IRQ pushed P with B clear");
        check((sys.cpu.getP() & FLAG_I) != 0, "IRQ sets I");
    }
    {
        System sys;
        sys.reset();
        uint8_t code[] = { 0x58, 0xEA, 0xEA };
        sys.load(0x2000, code, sizeof(code));
        sys.setVector(0xFFFE, 0x6000);
        sys.cpu.setPC(0x2000);
        sys.cpu.setP(FLAG_I);
        sys.cpu.setIrq(true);
        sys.cycles(2);
        checkEq(sys.cpu.getPC(), 0x2001, "CLI completes before IRQ");
        check((sys.cpu.getP() & FLAG_I) == 0, "CLI clears I");
        check(sys.cpu.isAtInstructionBoundary(), "CLI does not take IRQ immediately");
        sys.cycles(2);
        checkEq(sys.cpu.getPC(), 0x2002, "instruction after CLI executes");
        check(!sys.cpu.isAtInstructionBoundary(), "IRQ starts after next instruction");
        sys.cycles(7);
        sys.cpu.setIrq(false);
        checkEq(sys.cpu.getPC(), 0x6000, "delayed IRQ vector");
        checkEq(sys.bus.memory[0x01FC], 0x02, "delayed IRQ return PCL");
        checkEq(sys.bus.memory[0x01FD], 0x20, "delayed IRQ return PCH");
    }
    {
        System sys;
        sys.reset();
        uint8_t rti[] = { 0x40 };
        sys.load(0x2000, rti, sizeof(rti));
        sys.setVector(0xFFFE, 0x6000);
        sys.bus.memory[0x01FC] = 0x00;
        sys.bus.memory[0x01FD] = 0x34;
        sys.bus.memory[0x01FE] = 0x12;
        sys.cpu.setPC(0x2000);
        sys.cpu.setS(0xFB);
        sys.cpu.setP(FLAG_I);
        sys.cpu.setIrq(true);
        sys.cycles(6);
        checkEq(sys.cpu.getPC(), 0x1234, "RTI return PC");
        check((sys.cpu.getP() & FLAG_I) == 0, "RTI restores I");
        check(!sys.cpu.isAtInstructionBoundary(), "RTI takes IRQ immediately");
        sys.cycles(7);
        sys.cpu.setIrq(false);
        checkEq(sys.cpu.getPC(), 0x6000, "RTI immediate IRQ vector");
        checkEq(sys.bus.memory[0x01FE], 0x12, "RTI IRQ pushed PCH");
        checkEq(sys.bus.memory[0x01FD], 0x34, "RTI IRQ pushed PCL");
    }
    {
        System sys;
        sys.reset();
        uint8_t brk[] = { 0x00 };
        sys.load(0x2000, brk, sizeof(brk));
        sys.setVector(0xFFFA, 0x7000);
        sys.setVector(0xFFFE, 0x6000);
        sys.cpu.setNmi(true);
        sys.cpu.setPC(0x2000);
        sys.cpu.setP(0x00);
        sys.cycles(7);
        checkEq(sys.cpu.getPC(), 0x7000, "NMI hijacks BRK vector");
        checkEq(sys.bus.memory[0x01FB], 0x30, "hijacked BRK keeps B flag");
        checkEq(sys.cpu.getS(), 0xFA, "hijacked BRK stack pointer");
    }
    {
        System sys;
        sys.reset();
        uint8_t nop[] = { 0xEA, 0xEA };
        sys.load(0x2000, nop, sizeof(nop));
        sys.setVector(0xFFFA, 0x7000);
        sys.setVector(0xFFFE, 0x6000);
        sys.cpu.setNmi(true);
        sys.cpu.setPC(0x2000);
        sys.cpu.setP(FLAG_I);
        sys.cycles(2);
        sys.cycles(7);
        checkEq(sys.cpu.getPC(), 0x7000, "NMI vector");
        checkEq(sys.bus.memory[0x01FC], 0x01, "NMI pushed PCL");
        checkEq(sys.bus.memory[0x01FD], 0x20, "NMI pushed PCH");
        checkEq(sys.bus.memory[0x01FB], 0x24, "NMI pushed P with B clear");
    }
}

static void testJam() {
    System sys;
    sys.reset();
    uint8_t jam[] = { 0x02 };
    sys.load(0x2000, jam, sizeof(jam));
    sys.cpu.setPC(0x2000);
    sys.cycles(1);
    check(sys.cpu.isJammed(), "KIL opcode jams CPU");
    sys.bus.clearLog();
    sys.bus.logEnabled = true;
    sys.cycles(4);
    sys.bus.logEnabled = false;
    checkEq(sys.bus.log.size(), 0, "jammed CPU stops bus activity");
}

static void testExhaustiveBinaryAndDecimal() {
    System sys;
    sys.reset();
    uint8_t adcOp[] = { 0x69, 0x00 };
    uint8_t sbcOp[] = { 0xE9, 0x00 };
    sys.load(0x0200, adcOp, sizeof(adcOp));

    for (int a = 0; a < 256; a++) {
        for (int value = 0; value < 256; value++) {
            for (int carry = 0; carry < 2; carry++) {
                sys.cpu.setPC(0x0200);
                sys.cpu.setA((uint8_t)a);
                sys.cpu.setP(carry ? FLAG_C : 0);
                sys.bus.memory[0x0201] = (uint8_t)value;
                sys.cycles(2);
                int sum = a + value + carry;
                int result = sum & 0xFF;
                bool c = sum > 0xFF;
                bool v = (((~(a ^ value)) & (a ^ result)) & 0x80) != 0;
                bool n = (result & 0x80) != 0;
                bool z = result == 0;
                if (sys.cpu.getA() != result || ((sys.cpu.getP() & FLAG_C) != 0) != c ||
                    ((sys.cpu.getP() & FLAG_V) != 0) != v ||
                    ((sys.cpu.getP() & FLAG_N) != 0) != n ||
                    ((sys.cpu.getP() & FLAG_Z) != 0) != z) {
                    printf("FAIL: binary ADC a=$%02X v=$%02X c=%d -> A=$%02X P=$%02X\n",
                           a, value, carry, sys.cpu.getA(), sys.cpu.getP());
                    failures++;
                    checks++;
                    return;
                }
            }
        }
    }

    sys.load(0x0200, sbcOp, sizeof(sbcOp));
    for (int a = 0; a < 256; a++) {
        for (int value = 0; value < 256; value++) {
            for (int carry = 0; carry < 2; carry++) {
                sys.cpu.setPC(0x0200);
                sys.cpu.setA((uint8_t)a);
                sys.cpu.setP(carry ? FLAG_C : 0);
                sys.bus.memory[0x0201] = (uint8_t)value;
                sys.cycles(2);
                int borrow = 1 - carry;
                int diff = a - value - borrow;
                int result = diff & 0xFF;
                bool c = diff >= 0;
                bool v = (((a ^ value) & (a ^ result)) & 0x80) != 0;
                bool n = (result & 0x80) != 0;
                bool z = result == 0;
                if (sys.cpu.getA() != result || ((sys.cpu.getP() & FLAG_C) != 0) != c ||
                    ((sys.cpu.getP() & FLAG_V) != 0) != v ||
                    ((sys.cpu.getP() & FLAG_N) != 0) != n ||
                    ((sys.cpu.getP() & FLAG_Z) != 0) != z) {
                    printf("FAIL: binary SBC a=$%02X v=$%02X c=%d -> A=$%02X P=$%02X\n",
                           a, value, carry, sys.cpu.getA(), sys.cpu.getP());
                    failures++;
                    checks++;
                    return;
                }
            }
        }
    }
    checks += 2;

    sys.load(0x0200, adcOp, sizeof(adcOp));
    for (int ah = 0; ah < 10; ah++) {
        for (int al = 0; al < 10; al++) {
            for (int bh = 0; bh < 10; bh++) {
                for (int bl = 0; bl < 10; bl++) {
                    for (int carry = 0; carry < 2; carry++) {
                        int aDec = ah * 10 + al;
                        int bDec = bh * 10 + bl;
                        int aByte = (ah << 4) | al;
                        int bByte = (bh << 4) | bl;
                        int sum = aDec + bDec + carry;
                        int result = sum % 100;
                        bool c = sum >= 100;
                        sys.cpu.setPC(0x0200);
                        sys.cpu.setA((uint8_t)aByte);
                        sys.cpu.setP(FLAG_D | (carry ? FLAG_C : 0));
                        sys.bus.memory[0x0201] = (uint8_t)bByte;
                        sys.cycles(2);
                        uint8_t actual = sys.cpu.getA();
                        uint8_t expected = (uint8_t)(((result / 10) << 4) | (result % 10));
                        if (actual != expected || ((sys.cpu.getP() & FLAG_C) != 0) != c) {
                            printf("FAIL: decimal ADC a=$%02X b=$%02X c=%d -> A=$%02X P=$%02X\n",
                                   aByte, bByte, carry, actual, sys.cpu.getP());
                            failures++;
                            checks++;
                            return;
                        }
                    }
                }
            }
        }
    }
    checks++;

    sys.load(0x0200, sbcOp, sizeof(sbcOp));
    for (int ah = 0; ah < 10; ah++) {
        for (int al = 0; al < 10; al++) {
            for (int bh = 0; bh < 10; bh++) {
                for (int bl = 0; bl < 10; bl++) {
                    for (int carry = 0; carry < 2; carry++) {
                        int aDec = ah * 10 + al;
                        int bDec = bh * 10 + bl;
                        int aByte = (ah << 4) | al;
                        int bByte = (bh << 4) | bl;
                        int diff = aDec - bDec - (1 - carry);
                        bool c = diff >= 0;
                        int result = diff;
                        if (result < 0) {
                            result += 100;
                        }
                        sys.cpu.setPC(0x0200);
                        sys.cpu.setA((uint8_t)aByte);
                        sys.cpu.setP(FLAG_D | (carry ? FLAG_C : 0));
                        sys.bus.memory[0x0201] = (uint8_t)bByte;
                        sys.cycles(2);
                        uint8_t actual = sys.cpu.getA();
                        uint8_t expected = (uint8_t)(((result / 10) << 4) | (result % 10));
                        if (actual != expected || ((sys.cpu.getP() & FLAG_C) != 0) != c) {
                            printf("FAIL: decimal SBC a=$%02X b=$%02X c=%d -> A=$%02X P=$%02X\n",
                                   aByte, bByte, carry, actual, sys.cpu.getP());
                            failures++;
                            checks++;
                            return;
                        }
                    }
                }
            }
        }
    }
    checks++;
}

int main() {
    testReset();
    testBasicLoadStore();
    testIndexedReadsAndWrites();
    testReadModifyWrite();
    testBranches();
    testJumpsAndSubroutines();
    testStackAndFlags();
    testDecimalAndArithmetic();
    testBitAndTransfers();
    testIllegalOpcodes();
    testInterruptsAndHijack();
    testJam();
    testExhaustiveBinaryAndDecimal();
    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
