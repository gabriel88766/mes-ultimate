#include "oam_dma.hpp"
#include "apu_nes.hpp"

OamDma::OamDma() {
    bus = 0;
    apu = 0;
    cpu = 0;
    ppu = 0;
    tickCount = 0;
    transferCount = 0;
    page = 0;
    buffer = 0;
    oamPending = false;
    oamState = 0;
    index = 0;
    remainingCycles = 0;
    startCycle = 0;
    cpuRdyLow = false;
    dmcScheduled = false;
    dmcActive = false;
    dmcTargetCycle = 0;
    dmcHaltCycle = 0;
}

void OamDma::setApu(ApuNes *newApu) {
    apu = newApu;
}

void OamDma::setBus(Bus *newBus) {
    bus = newBus;
}

void OamDma::setCpu(Cpu6502 *newCpu) {
    cpu = newCpu;
}

void OamDma::setPpu(PpuNes *newPpu) {
    ppu = newPpu;
}

void OamDma::request(uint8_t newPage) {
    page = newPage;
    buffer = 0;
    oamPending = true;
    oamState = 1;
    index = 0;

    uint64_t cpuNow = (cpu != 0) ? cpu->getCycleCount() : 0;
    uint64_t writeCycle = tickCount + 1;
    if (cpu != 0 && cpuNow > tickCount) {
        writeCycle = cpuNow;
    }
    startCycle = writeCycle + 1;
    remainingCycles = ((writeCycle & 1) == 0) ? 513 : 514;

    cpuRdyLow = true;
    if (cpu != 0) {
        cpu->setRdy(false);
    }
}

bool OamDma::isActive() const {
    return oamPending || dmcScheduled || dmcActive;
}

int OamDma::getRemainingCycles() const {
    if (!oamPending) {
        return 0;
    }
    return remainingCycles;
}

uint64_t OamDma::getTransferCount() const {
    return transferCount;
}

void OamDma::leadingEdge() {
}

void OamDma::fallingEdge() {
    tickCount++;
    uint64_t cycle = tickCount;

    bool cpuWrite = (cpu != 0) && cpu->wasLastCycleWrite();
    bool cpuStalled = false;
    if (cpuRdyLow) {
        if (cpu == 0) {
            cpuStalled = true;
        } else if (!cpuWrite) {
            cpuStalled = true;
        }
    }

    bool dmcBusAccess = false;

    if (!dmcActive && !dmcScheduled && apu != 0) {
        bool isLoad = false;
        if (apu->takeDmcDmaRequest(&isLoad)) {
            dmcScheduled = true;
            if (isLoad) {
                // Load DMAs target the get cycle of the second APU cycle
                // after the $4015 write (3 or 4 CPU cycles later).
                dmcTargetCycle = cycle + (((cycle & 1) == 0) ? 4 : 3);
            } else {
                // Reload DMAs target a put cycle.
                dmcTargetCycle = cycle + (((cycle & 1) == 0) ? 1 : 2);
            }
        }
    }

    if (dmcScheduled && cycle >= dmcTargetCycle) {
        if (cpuStalled) {
            dmcScheduled = false;
            dmcActive = true;
            dmcHaltCycle = cycle;
        }
    }

    if (dmcActive) {
        uint64_t elapsed = cycle - dmcHaltCycle;
        if (elapsed >= 2 && (cycle & 1) == 0) {
            uint16_t address = (apu != 0) ? apu->getDmcAddress() : 0;
            uint8_t value = (bus != 0) ? bus->read(address) : 0;
            dmcActive = false;
            dmcBusAccess = true;
            if (apu != 0) {
                apu->completeDmcFetch(value);
            }
        }
    }

    bool oamHaltFailed = false;
    if (oamPending && oamState != 0 && cycle >= startCycle) {
        if (oamState == 1) {
            if (cpuStalled) {
                oamState = 2;
            } else if (cpuWrite) {
                oamHaltFailed = true;
            }
        } else if (oamState == 2) {
            if ((cycle & 1) == 0) {
                if (!dmcBusAccess) {
                    uint16_t address = (uint16_t)(((uint16_t)page << 8) | (uint16_t)index);
                    buffer = (bus != 0) ? bus->read(address) : 0xFF;
                    oamState = 3;
                } else {
                    remainingCycles += 2;
                }
            }
        } else if (oamState == 3) {
            if ((cycle & 1) == 1) {
                if (ppu != 0) {
                    ppu->writeRegister(0x2004, buffer);
                }
                index++;
                if (index >= 256) {
                    oamPending = false;
                    oamState = 0;
                    index = 0;
                    remainingCycles = 0;
                    transferCount++;
                } else {
                    oamState = 2;
                }
            }
        }
    }

    if (oamPending && oamState != 0 && cycle >= startCycle) {
        if (oamHaltFailed) {
            remainingCycles = (((cycle + 1) & 1) == 0) ? 514 : 513;
        } else if (remainingCycles > 0) {
            remainingCycles--;
        }
    }

    bool holdCpu = false;
    if (oamPending && oamState != 0) {
        holdCpu = true;
    }
    if (dmcScheduled && cycle + 1 >= dmcTargetCycle) {
        holdCpu = true;
    }
    if (dmcActive) {
        holdCpu = true;
    }
    if (holdCpu != cpuRdyLow) {
        cpuRdyLow = holdCpu;
        if (cpu != 0) {
            cpu->setRdy(!holdCpu);
        }
    }
}
