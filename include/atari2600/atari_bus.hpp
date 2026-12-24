#pragma once

#include <cstdint>
#include "bus.hpp"

class Tia;
class Riot6532;
class CartridgeAtari;

class AtariBus : public Bus {
public:
    AtariBus();
    void setTia(Tia *newTia);
    void setRiot(Riot6532 *newRiot);
    void setCartridge(CartridgeAtari *newCartridge);
    uint8_t read(uint16_t address);
    void write(uint16_t address, uint8_t value);

private:
    Tia *tia;
    Riot6532 *riot;
    CartridgeAtari *cartridge;
};
