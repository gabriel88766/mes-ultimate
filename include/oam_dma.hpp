#pragma once

#include <cstdint>
#include "hardware.hpp"
#include "bus.hpp"
#include "cpu6502.hpp"
#include "ppu_nes.hpp"

class ApuNes;

class OamDma : public Hardware {
public:
    OamDma();
    void setApu(ApuNes *newApu);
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
    ApuNes *apu;
    Cpu6502 *cpu;
    PpuNes *ppu;
    uint64_t tickCount;
    uint64_t transferCount;
    uint8_t page;
    uint8_t buffer;
    bool oamPending;
    int oamState;
    int index;
    int remainingCycles;
    uint64_t startCycle;
    bool cpuRdyLow;
    bool dmcScheduled;
    bool dmcActive;
    uint64_t dmcTargetCycle;
    uint64_t dmcHaltCycle;
};
