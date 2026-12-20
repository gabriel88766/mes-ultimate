#include "nes_bus.hpp"
#include "apu_nes.hpp"

#include <cstring>

NesBus::NesBus() {
    memset(ram, 0, sizeof(ram));
    ppu = 0;
    apu = 0;
    dma = 0;
    cartridge = 0;
}

void NesBus::setPpu(PpuNes *newPpu) {
    ppu = newPpu;
}

void NesBus::setApu(ApuNes *newApu) {
    apu = newApu;
}

void NesBus::setOamDma(OamDma *newDma) {
    dma = newDma;
}

void NesBus::setCartridgeBus(Bus *newCartridge) {
    cartridge = newCartridge;
}

void NesBus::setControllerButtons(int port, uint8_t buttons) {
    if (port >= 0 && port < 2) {
        controllers[port].setButtons(buttons);
    }
}

uint8_t NesBus::getControllerButtons(int port) const {
    if (port < 0 || port >= 2) {
        return 0;
    }
    return controllers[port].getButtons();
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
    if (address == 0x4015) {
        if (apu != 0) {
            return apu->readRegister(address);
        }
        return 0;
    }
    if (address == 0x4016 || address == 0x4017) {
        int port = (address == 0x4017) ? 1 : 0;
        uint8_t bit = controllers[port].readBit();
        // On an NES-001 the upper three data lines float and retain the
        // previous bus value; the address high byte is normally $40 here.
        return (uint8_t)(0x40 | (bit & 1));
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
    if (address == 0x4015 || address == 0x4017 ||
        (address >= 0x4000 && address <= 0x4013)) {
        if (apu != 0) {
            apu->writeRegister(address, value);
        }
        return;
    }
    if (address == 0x4016) {
        bool high = (value & 1) != 0;
        controllers[0].setStrobe(high);
        controllers[1].setStrobe(high);
        return;
    }
    if (address < 0x4020) {
        return;
    }
    if (cartridge != 0) {
        cartridge->write(address, value);
    }
}
