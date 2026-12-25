#include "atari_bus.hpp"

#include "cartridge_atari.hpp"
#include "riot6532.hpp"
#include "tia.hpp"

AtariBus::AtariBus() {
    tia = 0;
    riot = 0;
    cartridge = 0;
}

void AtariBus::setTia(Tia *newTia) {
    tia = newTia;
}

void AtariBus::setRiot(Riot6532 *newRiot) {
    riot = newRiot;
}

void AtariBus::setCartridge(CartridgeAtari *newCartridge) {
    cartridge = newCartridge;
}

uint8_t AtariBus::read(uint16_t address) {
    uint16_t addr = (uint16_t)(address & 0x1FFF);
    uint8_t value = 0;
    if ((addr & 0x1000) != 0) {
        if (cartridge != 0) {
            value = cartridge->read(addr & 0xFFF);
        }
    } else if ((addr & 0x0080) == 0) {
        if (tia != 0) {
            value = tia->readRegister(addr & 0x3F);
        }
    } else if ((addr & 0x0200) == 0) {
        if (riot != 0) {
            value = riot->readRam((uint8_t)(addr & 0x7F));
        }
    } else {
        if (riot != 0) {
            value = riot->read(addr & 0x1F);
        }
    }
    if (cartridge != 0) {
        cartridge->observeRead(addr, value);
    }
    return value;
}

void AtariBus::write(uint16_t address, uint8_t value) {
    uint16_t addr = (uint16_t)(address & 0x1FFF);
    if ((addr & 0x1000) != 0) {
        if (cartridge != 0) {
            cartridge->write(addr & 0x0FFF, value);
        }
    } else if ((addr & 0x0080) == 0) {
        if (tia != 0) {
            tia->writeRegister(addr & 0x3F, value);
        }
    } else if ((addr & 0x0200) == 0) {
        if (riot != 0) {
            riot->writeRam((uint8_t)(addr & 0x7F), value);
        }
    } else {
        if (riot != 0) {
            riot->write(addr & 0x1F, value);
        }
    }
    if (cartridge != 0) {
        cartridge->observeWrite(addr, value);
    }
}
