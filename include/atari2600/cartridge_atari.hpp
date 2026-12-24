#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

enum AtariMapperType {
    ATARI_MAPPER_2K,
    ATARI_MAPPER_4K,
    ATARI_MAPPER_F8,
    ATARI_MAPPER_F6,
    ATARI_MAPPER_F4,
    ATARI_MAPPER_FA,
    ATARI_MAPPER_F0,
    ATARI_MAPPER_FE,
    ATARI_MAPPER_3F,
    ATARI_MAPPER_E0,
    ATARI_MAPPER_E7
};

class CartridgeAtari {
public:
    CartridgeAtari();
    bool loadFile(const char *path);
    bool loadData(const uint8_t *data, size_t size);
    bool loadDataWithMapper(const uint8_t *data, size_t size, int mapper);
    void reset();
    bool isLoaded() const;
    const char *getError() const;
    int getMapper() const;
    const char *getMapperName() const;

    uint8_t read(uint16_t address);
    void write(uint16_t address, uint8_t value);
    void observeRead(uint16_t address, uint8_t value);
    void observeWrite(uint16_t address, uint8_t value);

    uint8_t *getRam();
    int getRamSize() const;

private:
    std::vector<uint8_t> rom;
    std::string error;
    bool loaded;
    int mapper;
    int bankSelect;
    int lowBank;
    int sliceBank[3];
    int lowerBank;
    bool lowerRamEnabled;
    int upperRamBank;
    uint8_t ram[2048];
    int ramSize;
    bool fePending;

    void clearRam();
    int detectMapper(const uint8_t *data, size_t size) const;
    bool isValidMapperForSize(size_t size, int candidate) const;
    void handleHotspot(uint16_t address, uint8_t value, bool isWrite);
};
