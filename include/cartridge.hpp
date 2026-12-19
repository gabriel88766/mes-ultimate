#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include "bus.hpp"
#include "ppu_bus.hpp"
#include "ppu_nes.hpp"

class Cartridge;

class CartridgePpuPort : public PpuBus {
public:
    CartridgePpuPort();
    void setCartridge(Cartridge *newCartridge);
    uint8_t read(uint16_t address);
    void write(uint16_t address, uint8_t value);

private:
    Cartridge *cartridge;
};

class Cartridge : public Bus {
public:
    Cartridge();
    bool loadFile(const char *path);
    bool loadData(const uint8_t *data, size_t size);
    bool isLoaded() const;
    const char *getError() const;
    int getMapper() const;
    PpuMirroring getMirroring() const;
    bool hasChrRam() const;
    bool hasPrgRam() const;
    PpuBus *getPpuBus();

    uint8_t read(uint16_t address);
    void write(uint16_t address, uint8_t value);

    uint8_t readChr(uint16_t address) const;
    void writeChr(uint16_t address, uint8_t value);

private:
    std::vector<uint8_t> prgRom;
    std::vector<uint8_t> chrRom;
    uint8_t prgRam[8192];
    uint8_t chrRam[8192];
    CartridgePpuPort ppuPort;
    bool loaded;
    bool chrRamEnabled;
    bool prgRamPresent;
    int mapper;
    PpuMirroring mirroring;
    std::string error;

    void clearState();
    bool parseHeader(const uint8_t *data, size_t size);
};
