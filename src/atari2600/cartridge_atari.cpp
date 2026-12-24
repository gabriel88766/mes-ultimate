#include "cartridge_atari.hpp"

#include <cstdio>
#include <cstring>

static bool isHotspotOpcode(uint8_t opcode) {
    // LDA abs, BIT abs, STA abs: the common 6502 hotspot accesses.
    return opcode == 0xAD || opcode == 0x2C || opcode == 0x8D;
}

static int countAccessesToRange(const uint8_t *data, size_t size, uint16_t low12Start,
                                uint16_t low12End) {
    if (size < 3) {
        return 0;
    }
    int count = 0;
    for (size_t i = 0; i + 2 < size; i++) {
        if (!isHotspotOpcode(data[i])) {
            continue;
        }
        uint16_t address = (uint16_t)(data[i + 1] | ((uint16_t)data[i + 2] << 8));
        uint16_t low = (uint16_t)(address & 0x0FFF);
        if (low >= low12Start && low <= low12End) {
            count++;
        }
    }
    return count;
}

static bool hasWriteTo3F(const uint8_t *data, size_t size) {
    if (size < 2) {
        return false;
    }
    for (size_t i = 0; i + 1 < size; i++) {
        if ((data[i] == 0x85 || data[i] == 0x86 || data[i] == 0x84) &&
            data[i + 1] == 0x3F) {
            return true;
        }
        if (i + 3 < size &&
            (data[i] == 0x8D || data[i] == 0x8E || data[i] == 0x8C) &&
            data[i + 1] == 0x3F && data[i + 2] == 0x00) {
            return true;
        }
    }
    return false;
}

CartridgeAtari::CartridgeAtari() {
    loaded = false;
    mapper = ATARI_MAPPER_4K;
    bankSelect = 0;
    lowBank = 0;
    sliceBank[0] = 4;
    sliceBank[1] = 5;
    sliceBank[2] = 6;
    lowerBank = 0;
    lowerRamEnabled = false;
    upperRamBank = 0;
    ramSize = 0;
    fePending = false;
    memset(ram, 0, sizeof(ram));
    error = "No ROM loaded";
}

void CartridgeAtari::clearRam() {
    memset(ram, 0, sizeof(ram));
    ramSize = 0;
}

bool CartridgeAtari::isValidMapperForSize(size_t size, int candidate) const {
    switch (candidate) {
    case ATARI_MAPPER_2K:
        return size <= 2048;
    case ATARI_MAPPER_4K:
        return size > 2048 && size <= 4096;
    case ATARI_MAPPER_F8:
        return size == 8192;
    case ATARI_MAPPER_F6:
        return size == 16384;
    case ATARI_MAPPER_F4:
        return size == 32768;
    case ATARI_MAPPER_FA:
        return size == 12288;
    case ATARI_MAPPER_F0:
        return size == 65536;
    case ATARI_MAPPER_FE:
        return size == 8192;
    case ATARI_MAPPER_3F:
        return size >= 8192 && (size % 2048) == 0;
    case ATARI_MAPPER_E0:
        return size == 8192;
    case ATARI_MAPPER_E7:
        return size >= 8192 && size <= 16384 && (size % 2048) == 0;
    default:
        return false;
    }
}

int CartridgeAtari::detectMapper(const uint8_t *data, size_t size) const {
    if (size <= 2048) {
        return ATARI_MAPPER_2K;
    }
    if (size <= 4096) {
        return ATARI_MAPPER_4K;
    }
    if (size == 12288) {
        return ATARI_MAPPER_FA;
    }
    if (size == 32768) {
        return ATARI_MAPPER_F4;
    }
    if (size == 65536) {
        return ATARI_MAPPER_F0;
    }
    if (size == 8192) {
        bool f8Access = countAccessesToRange(data, size, 0x0FF8, 0x0FF9) > 0;
        if (countAccessesToRange(data, size, 0x0FE0, 0x0FF7) >= 2 && !f8Access) {
            return ATARI_MAPPER_E0;
        }
        if (hasWriteTo3F(data, size) && !f8Access) {
            return ATARI_MAPPER_3F;
        }
        return ATARI_MAPPER_F8;
    }
    if (size == 16384) {
        if (countAccessesToRange(data, size, 0x0FE0, 0x0FEB) >= 2 &&
            countAccessesToRange(data, size, 0x0FF6, 0x0FF9) == 0) {
            return ATARI_MAPPER_E7;
        }
        return ATARI_MAPPER_F6;
    }
    return -1;
}

bool CartridgeAtari::loadFile(const char *path) {
    if (path == 0) {
        error = "Invalid path";
        return false;
    }
    FILE *file = fopen(path, "rb");
    if (file == 0) {
        error = "Cannot open ROM file";
        return false;
    }
    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        error = "Cannot seek ROM file";
        return false;
    }
    long length = ftell(file);
    if (length <= 0) {
        fclose(file);
        error = "Empty ROM file";
        return false;
    }
    rewind(file);
    std::vector<uint8_t> data((size_t)length);
    size_t readCount = fread(&data[0], 1, data.size(), file);
    fclose(file);
    if (readCount != data.size()) {
        error = "Cannot read ROM file";
        return false;
    }
    return loadData(&data[0], data.size());
}

bool CartridgeAtari::loadData(const uint8_t *data, size_t size) {
    int detected = (data != 0 && size > 0) ? detectMapper(data, size) : -1;
    if (detected < 0) {
        loaded = false;
        rom.clear();
        error = "Unsupported ROM size or mapper";
        return false;
    }
    return loadDataWithMapper(data, size, detected);
}

bool CartridgeAtari::loadDataWithMapper(const uint8_t *data, size_t size, int newMapper) {
    if (data == 0 || size == 0) {
        loaded = false;
        error = "Empty ROM data";
        return false;
    }
    if (!isValidMapperForSize(size, newMapper)) {
        loaded = false;
        error = "Mapper does not support ROM size";
        return false;
    }
    rom.assign(data, data + size);
    mapper = newMapper;
    loaded = true;
    error.clear();
    clearRam();
    reset();
    if (mapper == ATARI_MAPPER_FA) {
        ramSize = 256;
    } else if (mapper == ATARI_MAPPER_E7) {
        ramSize = 2048;
    }
    return true;
}

void CartridgeAtari::reset() {
    bankSelect = 0;
    lowBank = 0;
    sliceBank[0] = 4;
    sliceBank[1] = 5;
    sliceBank[2] = 6;
    lowerBank = 0;
    lowerRamEnabled = false;
    upperRamBank = 0;
    fePending = false;
    if (mapper == ATARI_MAPPER_F8) {
        bankSelect = 1;
    } else if (mapper == ATARI_MAPPER_F0) {
        bankSelect = 15;
    } else if (mapper == ATARI_MAPPER_E0) {
        if (rom.size() >= 8192) {
            sliceBank[0] = 4;
            sliceBank[1] = 5;
            sliceBank[2] = 6;
        }
    }
}

bool CartridgeAtari::isLoaded() const {
    return loaded;
}

const char *CartridgeAtari::getError() const {
    return error.c_str();
}

int CartridgeAtari::getMapper() const {
    return mapper;
}

const char *CartridgeAtari::getMapperName() const {
    switch (mapper) {
    case ATARI_MAPPER_2K:
        return "2K";
    case ATARI_MAPPER_4K:
        return "4K";
    case ATARI_MAPPER_F8:
        return "F8";
    case ATARI_MAPPER_F6:
        return "F6";
    case ATARI_MAPPER_F4:
        return "F4";
    case ATARI_MAPPER_FA:
        return "FA";
    case ATARI_MAPPER_F0:
        return "F0";
    case ATARI_MAPPER_FE:
        return "FE";
    case ATARI_MAPPER_3F:
        return "3F";
    case ATARI_MAPPER_E0:
        return "E0";
    case ATARI_MAPPER_E7:
        return "E7";
    default:
        return "Unknown";
    }
}

uint8_t *CartridgeAtari::getRam() {
    return ram;
}

int CartridgeAtari::getRamSize() const {
    return ramSize;
}

static uint8_t romByte(const std::vector<uint8_t> &rom, size_t index) {
    if (index >= rom.size()) {
        return 0;
    }
    return rom[index];
}

uint8_t CartridgeAtari::read(uint16_t address) {
    if (!loaded) {
        return 0;
    }
    int offset = address & 0x0FFF;
    switch (mapper) {
    case ATARI_MAPPER_2K:
        return romByte(rom, (size_t)(offset & 0x07FF));
    case ATARI_MAPPER_4K:
        return romByte(rom, (size_t)offset);
    case ATARI_MAPPER_F8:
        return romByte(rom, (size_t)((bankSelect & 0x01) * 0x1000 + offset));
    case ATARI_MAPPER_F6:
        return romByte(rom, (size_t)((bankSelect & 0x03) * 0x1000 + offset));
    case ATARI_MAPPER_F4:
        return romByte(rom, (size_t)((bankSelect & 0x07) * 0x1000 + offset));
    case ATARI_MAPPER_FE:
        return romByte(rom, (size_t)((bankSelect & 0x01) * 0x1000 + offset));
    case ATARI_MAPPER_F0:
        return romByte(rom, (size_t)((bankSelect & 0x0F) * 0x1000 + offset));
    case ATARI_MAPPER_FA: {
        if (offset < 0x0100) {
            return 0;
        }
        if (offset < 0x0200) {
            return ram[offset & 0xFF];
        }
        return romByte(rom, (size_t)((bankSelect % 3) * 0x1000 + offset));
    }
    case ATARI_MAPPER_3F: {
        int bankCount = (int)(rom.size() / 0x800);
        if (offset < 0x0800) {
            return romByte(rom, (size_t)((lowBank % bankCount) * 0x800 + offset));
        }
        return romByte(rom, (size_t)((bankCount - 1) * 0x800 + (offset - 0x0800)));
    }
    case ATARI_MAPPER_E0: {
        int slice = offset >> 10;
        int bank;
        if (slice == 3) {
            bank = 7;
        } else {
            bank = sliceBank[slice] & 0x07;
        }
        return romByte(rom, (size_t)(bank * 0x400 + (offset & 0x03FF)));
    }
    case ATARI_MAPPER_E7: {
        if (offset < 0x0800) {
            if (lowerRamEnabled) {
                if (offset >= 0x0400 && offset < 0x0800) {
                    return ram[offset & 0x03FF];
                }
                return 0;
            }
            int lastBank = (int)(rom.size() / 0x800) - 1;
            if (lastBank < 1) {
                lastBank = 1;
            }
            return romByte(rom, (size_t)((lowerBank % lastBank) * 0x800 + offset));
        }
        if (offset < 0x0A00) {
            int local = offset - 0x0800;
            if (local >= 0x0100) {
                return ram[1024 + (upperRamBank & 0x03) * 0x0100 + (local & 0xFF)];
            }
            return 0;
        }
        int lastBank = (int)(rom.size() / 0x800) - 1;
        return romByte(rom, (size_t)(lastBank * 0x800 + (offset - 0x0800)));
    }
    default:
        return 0;
    }
}

void CartridgeAtari::write(uint16_t address, uint8_t value) {
    if (!loaded) {
        return;
    }
    int offset = address & 0x0FFF;
    if (mapper == ATARI_MAPPER_FA) {
        if (offset < 0x0100) {
            ram[offset & 0xFF] = value;
        }
        return;
    }
    if (mapper == ATARI_MAPPER_E7) {
        if (offset < 0x0400 && lowerRamEnabled) {
            ram[offset & 0x03FF] = value;
            return;
        }
        if (offset >= 0x0800 && offset < 0x0900) {
            ram[1024 + (upperRamBank & 0x03) * 0x0100 + (offset & 0xFF)] = value;
            return;
        }
    }
}

void CartridgeAtari::observeRead(uint16_t address, uint8_t value) {
    handleHotspot(address, value, false);
}

void CartridgeAtari::observeWrite(uint16_t address, uint8_t value) {
    handleHotspot(address, value, true);
}

void CartridgeAtari::handleHotspot(uint16_t address, uint8_t value, bool isWrite) {
    if (!loaded) {
        return;
    }
    address = (uint16_t)(address & 0x1FFF);
    if (mapper == ATARI_MAPPER_FE) {
        if (fePending) {
            fePending = false;
            uint8_t code = (uint8_t)((value >> 5) & 0x07);
            if (code == 7) {
                bankSelect = 0;
            } else if (code == 6) {
                bankSelect = 1;
            }
        }
        if ((address & 0x0FFF) == 0x01FE) {
            fePending = true;
        }
        return;
    }
    if (mapper == ATARI_MAPPER_F8) {
        if (address == 0x1FF8) {
            bankSelect = 0;
        } else if (address == 0x1FF9) {
            bankSelect = 1;
        }
        return;
    }
    if (mapper == ATARI_MAPPER_F6) {
        if (address >= 0x1FF6 && address <= 0x1FF9) {
            bankSelect = address - 0x1FF6;
        }
        return;
    }
    if (mapper == ATARI_MAPPER_F4) {
        if (address >= 0x1FF4 && address <= 0x1FFB) {
            bankSelect = address - 0x1FF4;
        }
        return;
    }
    if (mapper == ATARI_MAPPER_FA) {
        if (address >= 0x1FF8 && address <= 0x1FFA) {
            bankSelect = address - 0x1FF8;
        }
        return;
    }
    if (mapper == ATARI_MAPPER_F0) {
        if (address == 0x1FF0) {
            bankSelect = (bankSelect + 1) & 0x0F;
        }
        return;
    }
    if (mapper == ATARI_MAPPER_3F) {
        if (isWrite && address == 0x003F) {
            int bankCount = (int)(rom.size() / 0x800);
            if (bankCount > 1) {
                lowBank = value % bankCount;
            }
        }
        return;
    }
    if (mapper == ATARI_MAPPER_E0) {
        if (address >= 0x1FE0 && address <= 0x1FE7) {
            sliceBank[0] = address - 0x1FE0;
        } else if (address >= 0x1FE8 && address <= 0x1FEF) {
            sliceBank[1] = address - 0x1FE8;
        } else if (address >= 0x1FF0 && address <= 0x1FF7) {
            sliceBank[2] = address - 0x1FF0;
        }
        return;
    }
    if (mapper == ATARI_MAPPER_E7) {
        if (address >= 0x1FE0 && address <= 0x1FE6) {
            lowerBank = address - 0x1FE0;
            lowerRamEnabled = false;
        } else if (address == 0x1FE7) {
            lowerRamEnabled = true;
        } else if (address >= 0x1FE8 && address <= 0x1FEB) {
            upperRamBank = address - 0x1FE8;
        }
        return;
    }
}
