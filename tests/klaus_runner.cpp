#include "cpu6502.hpp"
#include "masterclock.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

class TestBus : public Bus {
public:
    uint8_t memory[65536];
    TestBus() {
        memset(memory, 0, sizeof(memory));
    }
    uint8_t read(uint16_t address) {
        return memory[address];
    }
    void write(uint16_t address, uint8_t value) {
        memory[address] = value;
    }
};

class CycleDriver {
public:
    TestBus bus;
    Cpu6502 cpu;
    MasterClock clock;
    CycleDriver() {
        cpu.setBus(&bus);
        clock.addHardware(&cpu);
    }
    void cycle() {
        clock.clock();
        clock.clock();
    }
};

int main(int argc, char **argv) {
    if (argc < 5) {
        fprintf(stderr, "usage: %s <binary> <load-addr> <start-pc> <success-addr> [max-cycles]\n", argv[0]);
        return 2;
    }
    const char *path = argv[1];
    uint32_t loadAddr = (uint32_t)strtoul(argv[2], 0, 0);
    uint32_t startPC = (uint32_t)strtoul(argv[3], 0, 0);
    uint32_t successAddr = (uint32_t)strtoul(argv[4], 0, 0);
    uint64_t maxCycles = 500000000ULL;
    if (argc >= 6) {
        maxCycles = (uint64_t)strtoull(argv[5], 0, 0);
    }

    FILE *file = fopen(path, "rb");
    if (file == 0) {
        fprintf(stderr, "cannot open %s\n", path);
        return 2;
    }
    CycleDriver sys;
    size_t offset = 0;
    int ch;
    while ((ch = fgetc(file)) != EOF) {
        if (loadAddr + offset < 65536) {
            sys.bus.memory[loadAddr + offset] = (uint8_t)ch;
        }
        offset++;
    }
    fclose(file);
    fprintf(stderr, "loaded %u bytes at $%04X\n", (unsigned)offset, (unsigned)loadAddr);

    sys.cpu.reset();
    for (int i = 0; i < 7; i++) {
        sys.cycle();
    }
    sys.cpu.setPC((uint16_t)startPC);

    uint64_t cycles = 0;
    uint16_t lastFetch = 0;
    bool haveLast = false;
    uint64_t instructions = 0;
    while (cycles < maxCycles) {
        if (sys.cpu.isJammed()) {
            fprintf(stderr, "CPU jammed at PC=$%04X after %llu cycles\n",
                    (unsigned)sys.cpu.getPC(), (unsigned long long)cycles);
            return 1;
        }
        if (sys.cpu.isAtInstructionBoundary()) {
            uint16_t pc = sys.cpu.getPC();
            if (haveLast && pc == lastFetch) {
                fprintf(stderr, "trap at $%04X after %llu cycles, %llu instructions\n",
                        (unsigned)pc, (unsigned long long)cycles,
                        (unsigned long long)instructions);
                if (pc == successAddr) {
                    return 0;
                }
                return 1;
            }
            lastFetch = pc;
            haveLast = true;
            instructions++;
        }
        sys.cycle();
        cycles++;
    }
    fprintf(stderr, "timeout after %llu cycles at PC=$%04X\n",
            (unsigned long long)cycles, (unsigned)sys.cpu.getPC());
    return 1;
}
