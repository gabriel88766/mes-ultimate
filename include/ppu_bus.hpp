#pragma once

#include <cstdint>

enum PpuAccessType {
    PPU_ACCESS_OTHER,
    PPU_ACCESS_BACKGROUND_NAMETABLE,
    PPU_ACCESS_BACKGROUND_ATTRIBUTE,
    PPU_ACCESS_BACKGROUND_PATTERN,
    PPU_ACCESS_SPRITE_PATTERN,
    PPU_ACCESS_DATA
};

class PpuBus {
public:
    virtual ~PpuBus() {}
    virtual uint8_t read(uint16_t address) = 0;
    virtual void write(uint16_t address, uint8_t value) = 0;
    virtual void observeAddress(uint16_t address) { (void)address; }
    virtual void setAccessType(PpuAccessType type) { (void)type; }
    virtual bool readNametable(uint16_t address, uint8_t *value) {
        (void)address;
        (void)value;
        return false;
    }
    virtual bool writeNametable(uint16_t address, uint8_t value) {
        (void)address;
        (void)value;
        return false;
    }
};
