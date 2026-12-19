#pragma once

#include <cstdint>
#include "hardware.hpp"
#include "bus.hpp"
#include "cpu6502.hpp"
#include "ppu_nes.hpp"

class OamDma : public Hardware {
public:
    OamDma();
    void setBus(Bus *newBus);
    void setCpu(Cpu6502 *newCpu);
    void setPpu(PpuNes *newPpu);
    void request(uint8_t page);
    bool isActive() const;
    int getRemainingCycles() const;
    uint64_t getTransferCount() const;

protected:
    void leadingEdge();
    void fallingEdge();

private:
    Bus *bus;
    Cpu6502 *cpu;
    PpuNes *ppu;
    bool pending;
    bool active;
    bool extraIdle;
    bool cpuFirst;
    bool releasePending;
    uint64_t startTick;
    uint64_t tickCount;
    uint64_t transferCount;
    uint8_t page;
    uint8_t buffer;
    int idleRemaining;
    int phase;
    int index;
    int remainingCycles;
};
