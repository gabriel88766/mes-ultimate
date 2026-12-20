#pragma once

#include <cstdint>

class Bus {
public:
    virtual ~Bus() {}
    virtual uint8_t read(uint16_t address) = 0;
    virtual uint8_t readWithOpenBus(uint16_t address, uint8_t openBus) {
        (void)openBus;
        return read(address);
    }
    virtual void write(uint16_t address, uint8_t value) = 0;
};
