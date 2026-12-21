#include "nes_bus.hpp"
#include "apu_nes.hpp"

#include <cstring>

NesBus::NesBus() {
    openBus = 0;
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

void NesBus::reset() {
    openBus = 0;
    memset(ram, 0, sizeof(ram));
}

uint8_t NesBus::read(uint16_t address) {
    uint8_t value = openBus;
    if (address < 0x2000) {
        value = ram[address & 0x07FF];
    } else if (address < 0x4000) {
        if (ppu != 0) {
            value = ppu->readRegister(address);
        }
    } else if (address == 0x4015) {
        if (apu != 0) {
            value = apu->readRegister(address);
            // Bit 5 of the APU status register is open bus.
            value = (uint8_t)((value & (uint8_t)~0x20) | (openBus & 0x20));
        }
    } else if (address == 0x4016 || address == 0x4017) {
        int port = (address == 0x4017) ? 1 : 0;
        uint8_t bit = controllers[port].readBit();
        // The controller port drives bits 4-0; bits 7-5 repeat the previous
        // data bus value (usually $40 from the operand high byte).
        value = (uint8_t)((openBus & 0xE0) | (bit & 1));
    } else if (address >= 0x4020) {
        if (cartridge != 0) {
            value = cartridge->readWithOpenBus(address, openBus);
        }
    }
    if(address != 0x4015){
        openBus = value;
    }
    return value;
}

void NesBus::write(uint16_t address, uint8_t value) {
    // The CPU drives the written byte onto the data bus.
    openBus = value;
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
