#pragma once

#include <cstdint>

class PpuBus {
public:
    virtual ~PpuBus() {}
    virtual uint8_t read(uint16_t address) = 0;
    virtual void write(uint16_t address, uint8_t value) = 0;
    virtual void observeAddress(uint16_t address) { (void)address; }
};
