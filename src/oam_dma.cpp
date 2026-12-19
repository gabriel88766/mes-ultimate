#include "oam_dma.hpp"

OamDma::OamDma() {
    bus = 0;
    cpu = 0;
    ppu = 0;
    pending = false;
    active = false;
    extraIdle = false;
    cpuFirst = true;
    releasePending = false;
    startTick = 0;
    tickCount = 0;
    transferCount = 0;
    page = 0;
    buffer = 0;
    idleRemaining = 0;
    phase = 0;
    index = 0;
    remainingCycles = 0;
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
    pending = true;
    active = false;
    extraIdle = false;
    if (cpu != 0) {
        extraIdle = (cpu->getCycleCount() & 1) != 0;
    }
    idleRemaining = extraIdle ? 2 : 1;
    phase = 1;
    index = 0;
    remainingCycles = 513 + (extraIdle ? 1 : 0);
    cpuFirst = false;
    if (cpu != 0) {
        cpuFirst = cpu->getCycleCount() > tickCount;
    }
    startTick = tickCount + (cpuFirst ? 2 : 1);
    releasePending = false;
    if (cpu != 0) {
        cpu->setRdy(false);
    }
}

bool OamDma::isActive() const {
    return active || pending;
}

int OamDma::getRemainingCycles() const {
    if (!active && !pending) {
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
    if (releasePending) {
        releasePending = false;
        if (cpu != 0) {
            cpu->setRdy(true);
        }
    }
    if (!active && !pending) {
        return;
    }
    if (pending) {
        if (tickCount < startTick) {
            return;
        }
        pending = false;
        active = true;
        if (cpu != 0) {
            cpu->setRdy(false);
        }
    }
    if (!active) {
        return;
    }

    if (idleRemaining > 0) {
        idleRemaining--;
    } else if (phase == 1) {
        uint16_t address = (uint16_t)(((uint16_t)page << 8) | (uint16_t)index);
        buffer = (bus != 0) ? bus->read(address) : 0xFF;
        phase = 2;
    } else {
        if (ppu != 0) {
            ppu->writeRegister(0x2004, buffer);
        }
        index++;
        if (index >= 256) {
            active = false;
            pending = false;
            remainingCycles = 0;
            transferCount++;
            phase = 1;
            if (cpu != 0) {
                if (cpuFirst) {
                    cpu->setRdy(true);
                } else {
                    releasePending = true;
                }
            }
        } else {
            phase = 1;
        }
    }

    if (remainingCycles > 0) {
        remainingCycles--;
    }
}
