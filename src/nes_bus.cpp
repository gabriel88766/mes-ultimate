#include "nes_bus.hpp"

#include <cstring>

NesBus::NesBus() {
    memset(ram, 0, sizeof(ram));
    ppu = 0;
    dma = 0;
    cartridge = 0;
}

void NesBus::setPpu(PpuNes *newPpu) {
    ppu = newPpu;
}

void NesBus::setOamDma(OamDma *newDma) {
    dma = newDma;
}

void NesBus::setCartridgeBus(Bus *newCartridge) {
    cartridge = newCartridge;
}

uint8_t *NesBus::getRam() {
    return ram;
}

uint8_t NesBus::read(uint16_t address) {
    if (address < 0x2000) {
        return ram[address & 0x07FF];
    }
    if (address < 0x4000) {
        if (ppu != 0) {
            return ppu->readRegister(address);
        }
        return 0;
    }
    if (address < 0x4020) {
        return 0;
    }
    if (cartridge != 0) {
        return cartridge->read(address);
    }
    return 0;
}

void NesBus::write(uint16_t address, uint8_t value) {
    if (address < 0x2000) {
        ram[address & 0x07FF] = value;
        return;
    }
    if (address < 0x4000) {
        if (ppu != 0) {
            ppu->writeRegister(address, value);
        }
        return;
    }
    if (address == 0x4014) {
        if (dma != 0) {
            dma->request(value);
        }
        return;
    }
    if (address < 0x4020) {
        return;
    }
    if (cartridge != 0) {
        cartridge->write(address, value);
    }
}
