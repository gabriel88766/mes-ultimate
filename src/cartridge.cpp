#include "cartridge.hpp"

#include <cstdio>
#include <cstring>

CartridgePpuPort::CartridgePpuPort() {
    cartridge = 0;
}

void CartridgePpuPort::setCartridge(Cartridge *newCartridge) {
    cartridge = newCartridge;
}

uint8_t CartridgePpuPort::read(uint16_t address) {
    if (cartridge == 0) {
        return 0;
    }
    return cartridge->readChr(address);
}

void CartridgePpuPort::write(uint16_t address, uint8_t value) {
    if (cartridge != 0) {
        cartridge->writeChr(address, value);
    }
}

Cartridge::Cartridge() {
    ppuPort.setCartridge(this);
    loaded = false;
    chrRamEnabled = false;
    prgRamPresent = false;
    mapper = 0;
    mirroring = PPU_MIRROR_HORIZONTAL;
    error = "";
    clearBanks();
}

void Cartridge::clearBanks() {
    for (int i = 0; i < PRG_WINDOW_COUNT; i++) {
        prgWindows[i].readPtr = 0;
        prgWindows[i].writePtr = 0;
    }
    for (int i = 0; i < CHR_WINDOW_COUNT; i++) {
        chrWindows[i].readPtr = 0;
        chrWindows[i].writePtr = 0;
    }
}

void Cartridge::clearState() {
    prgRom.clear();
    chrRom.clear();
    prgRam.clear();
    chrRam.clear();
    clearBanks();
    loaded = false;
    chrRamEnabled = false;
    prgRamPresent = false;
    mapper = 0;
    mirroring = PPU_MIRROR_HORIZONTAL;
    error = "";
}

bool Cartridge::loadFile(const char *path) {
    clearState();
    FILE *file = fopen(path, "rb");
    if (file == 0) {
        error = "Unable to open ROM file";
        return false;
    }
    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        error = "Unable to seek ROM file";
        return false;
    }
    long fileSize = ftell(file);
    if (fileSize < 0) {
        fclose(file);
        error = "Unable to determine ROM file size";
        return false;
    }
    rewind(file);
    std::vector<uint8_t> data((size_t)fileSize);
    size_t readSize = 0;
    if (fileSize > 0) {
        readSize = fread(&data[0], 1, (size_t)fileSize, file);
    }
    fclose(file);
    if (readSize != (size_t)fileSize) {
        error = "Unable to read complete ROM file";
        return false;
    }
    return loadData(data.empty() ? 0 : &data[0], data.size());
}

bool Cartridge::loadData(const uint8_t *data, size_t size) {
    clearState();
    if (data == 0) {
        error = "Empty ROM data";
        return false;
    }
    if (size < 16) {
        error = "ROM file is too short for an iNES header";
        return false;
    }
    if (data[0] != 'N' || data[1] != 'E' || data[2] != 'S' || data[3] != 0x1A) {
        error = "Missing iNES header signature";
        return false;
    }
    uint8_t prgUnits = data[4];
    uint8_t chrUnits = data[5];
    uint8_t flags6 = data[6];
    uint8_t flags7 = data[7];
    int headerMapper = ((int)(flags7 & 0xF0)) | ((int)(flags6 >> 4));
    bool nes2 = (flags7 & 0x0C) == 0x08;
    if (nes2) {
        headerMapper |= ((int)(data[8] & 0xF0)) << 4;
    }
    if (headerMapper != 0) {
        char buffer[64];
        snprintf(buffer, sizeof(buffer), "Unsupported mapper %d (only mapper 0 is supported)", headerMapper);
        error = buffer;
        return false;
    }
    if (prgUnits == 0) {
        error = "ROM has no PRG ROM";
        return false;
    }
    size_t trainerSize = ((flags6 & 0x04) != 0) ? 512 : 0;
    size_t prgSize = (size_t)prgUnits * 16384;
    size_t chrSize = (size_t)chrUnits * 8192;
    size_t prgOffset = 16 + trainerSize;
    size_t chrOffset = prgOffset + prgSize;
    if (chrOffset < prgOffset || prgOffset > size || prgSize > size - prgOffset) {
        error = "ROM file is truncated in PRG ROM";
        return false;
    }
    if (chrSize > size - chrOffset) {
        error = "ROM file is truncated in CHR ROM";
        return false;
    }

    mapper = 0;
    // flags6 bit 0: 0 = vertical arrangement (PPU_MIRROR_VERTICAL),
    //               1 = horizontal arrangement (PPU_MIRROR_HORIZONTAL).
    mirroring = ((flags6 & 0x01) != 0) ? PPU_MIRROR_HORIZONTAL : PPU_MIRROR_VERTICAL;
    prgRamPresent = true;
    chrRamEnabled = (chrUnits == 0);

    prgRom.resize(prgSize);
    memcpy(&prgRom[0], data + prgOffset, prgSize);
    prgRam.assign(PRG_WINDOW_SIZE, 0);
    if (trainerSize != 0) {
        memcpy(&prgRam[0x1000], data + 16, 512);
    }
    if (chrSize != 0) {
        chrRom.resize(chrSize);
        memcpy(&chrRom[0], data + chrOffset, chrSize);
    } else {
        chrRam.assign(8 * CHR_WINDOW_SIZE, 0);
    }
    mapNromBanks();
    loaded = true;
    return true;
}

bool Cartridge::isLoaded() const {
    return loaded;
}

const char *Cartridge::getError() const {
    return error.c_str();
}

int Cartridge::getMapper() const {
    return mapper;
}

PpuMirroring Cartridge::getMirroring() const {
    return mirroring;
}

bool Cartridge::hasChrRam() const {
    return chrRamEnabled;
}

bool Cartridge::hasPrgRam() const {
    return prgRamPresent;
}

PpuBus *Cartridge::getPpuBus() {
    return &ppuPort;
}

void Cartridge::setPrgWindow(int window, const uint8_t *readPtr, uint8_t *writePtr) {
    if (window >= 0 && window < PRG_WINDOW_COUNT) {
        prgWindows[window].readPtr = readPtr;
        prgWindows[window].writePtr = writePtr;
    }
}

void Cartridge::setChrWindow(int window, const uint8_t *readPtr, uint8_t *writePtr) {
    if (window >= 0 && window < CHR_WINDOW_COUNT) {
        chrWindows[window].readPtr = readPtr;
        chrWindows[window].writePtr = writePtr;
    }
}

void Cartridge::mapNromBanks() {
    clearBanks();
    int ramSize = (int)prgRam.size();
    if (ramSize >= PRG_WINDOW_SIZE) {
        setPrgWindow(0, &prgRam[0], &prgRam[0]);
    }

    int prgBankCount = (int)(prgRom.size() / PRG_WINDOW_SIZE);
    if (prgBankCount >= 2) {
        setPrgWindow(1, &prgRom[0], 0);
        setPrgWindow(2, &prgRom[PRG_WINDOW_SIZE], 0);
        setPrgWindow(3, &prgRom[(size_t)(prgBankCount - 2) * PRG_WINDOW_SIZE], 0);
        setPrgWindow(4, &prgRom[(size_t)(prgBankCount - 1) * PRG_WINDOW_SIZE], 0);
    }

    for (int i = 0; i < CHR_WINDOW_COUNT; i++) {
        size_t offset = (size_t)i * CHR_WINDOW_SIZE;
        if (chrRamEnabled) {
            if (offset + CHR_WINDOW_SIZE <= chrRam.size()) {
                setChrWindow(i, &chrRam[offset], &chrRam[offset]);
            }
        } else if (offset + CHR_WINDOW_SIZE <= chrRom.size()) {
            setChrWindow(i, &chrRom[offset], 0);
        }
    }
}

uint8_t Cartridge::read(uint16_t address) {
    if (!loaded || address < PRG_BASE) {
        return 0;
    }
    int window = (int)((address - PRG_BASE) >> 13);
    if (window < 0 || window >= PRG_WINDOW_COUNT) {
        return 0;
    }
    const uint8_t *ptr = prgWindows[window].readPtr;
    if (ptr == 0) {
        return 0;
    }
    return ptr[(address - PRG_BASE) & 0x1FFF];
}

void Cartridge::write(uint16_t address, uint8_t value) {
    if (!loaded || address < PRG_BASE) {
        return;
    }
    int window = (int)((address - PRG_BASE) >> 13);
    if (window < 0 || window >= PRG_WINDOW_COUNT) {
        return;
    }
    uint8_t *ptr = prgWindows[window].writePtr;
    if (ptr != 0) {
        ptr[(address - PRG_BASE) & 0x1FFF] = value;
    }
}

uint8_t Cartridge::readChr(uint16_t address) const {
    if (!loaded) {
        return 0;
    }
    int window = (int)((address & 0x1FFF) >> 10);
    const uint8_t *ptr = chrWindows[window].readPtr;
    if (ptr == 0) {
        return 0;
    }
    return ptr[address & 0x03FF];
}

void Cartridge::writeChr(uint16_t address, uint8_t value) {
    if (!loaded) {
        return;
    }
    int window = (int)((address & 0x1FFF) >> 10);
    uint8_t *ptr = chrWindows[window].writePtr;
    if (ptr != 0) {
        ptr[address & 0x03FF] = value;
    }
}
