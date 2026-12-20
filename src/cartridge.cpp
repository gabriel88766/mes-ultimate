#include "cartridge.hpp"
#include "cpu6502.hpp"

#include <cstdio>
#include <cstring>

static int maskBank(int value, int bankCount) {
    if (bankCount <= 0) {
        return 0;
    }
    if ((bankCount & (bankCount - 1)) == 0) {
        return value & (bankCount - 1);
    }
    int result = value % bankCount;
    if (result < 0) {
        result += bankCount;
    }
    return result;
}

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
    ppu = 0;
    cpu = 0;
    prgBank16 = 0;
    chrBank8 = 0;
    axromLatch = 0;
    mmc1Shift = 0;
    mmc1ShiftCount = 0;
    mmc1Control = 0x0C;
    mmc1ChrBank0 = 0;
    mmc1ChrBank1 = 0;
    mmc1PrgBank = 0;
    lastWriteValid = false;
    lastWriteCycle = 0;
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
    prgBank16 = 0;
    chrBank8 = 0;
    axromLatch = 0;
    mmc1Shift = 0;
    mmc1ShiftCount = 0;
    mmc1Control = 0x0C;
    mmc1ChrBank0 = 0;
    mmc1ChrBank1 = 0;
    mmc1PrgBank = 0;
    lastWriteValid = false;
    lastWriteCycle = 0;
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
    if (!(headerMapper == 0 || headerMapper == 1 || headerMapper == 2 ||
          headerMapper == 3 || headerMapper == 7)) {
        char buffer[80];
        snprintf(buffer, sizeof(buffer), "Unsupported mapper %d", headerMapper);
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

    mapper = headerMapper;
    // flags6 bit 3 selects four-screen nametable RAM; bit 0 otherwise:
    // 0 = vertical arrangement (PPU_MIRROR_VERTICAL),
    // 1 = horizontal arrangement (PPU_MIRROR_HORIZONTAL).
    if ((flags6 & 0x08) != 0) {
        mirroring = PPU_MIRROR_FOUR;
    } else {
        mirroring = ((flags6 & 0x01) != 0) ? PPU_MIRROR_HORIZONTAL : PPU_MIRROR_VERTICAL;
    }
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
    initializeMapper();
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

void Cartridge::setPpu(PpuNes *newPpu) {
    ppu = newPpu;
    updateMirroring();
}

void Cartridge::setCpu(Cpu6502 *newCpu) {
    cpu = newCpu;
}

void Cartridge::updateMirroring() {
    if (ppu != 0) {
        ppu->setMirroring(mirroring);
    }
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

void Cartridge::mapPrgRam() {
    if (prgRam.size() >= PRG_WINDOW_SIZE) {
        setPrgWindow(0, &prgRam[0], &prgRam[0]);
    }
}

void Cartridge::mapNromBanks() {
    clearBanks();
    mapPrgRam();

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

void Cartridge::mapChrWindowsForBank(int bank8) {
    for (int i = 0; i < CHR_WINDOW_COUNT; i++) {
        setChrWindow(i, 0, 0);
    }
    if (chrRamEnabled) {
        for (int i = 0; i < CHR_WINDOW_COUNT; i++) {
            size_t offset = (size_t)i * CHR_WINDOW_SIZE;
            if (offset + CHR_WINDOW_SIZE <= chrRam.size()) {
                setChrWindow(i, &chrRam[offset], &chrRam[offset]);
            }
        }
        return;
    }
    int bankCount = (int)(chrRom.size() / 8192);
    if (bankCount <= 0) {
        return;
    }
    int bank = maskBank(bank8, bankCount);
    for (int i = 0; i < CHR_WINDOW_COUNT; i++) {
        size_t offset = (size_t)bank * 8192 + (size_t)i * CHR_WINDOW_SIZE;
        if (offset + CHR_WINDOW_SIZE <= chrRom.size()) {
            setChrWindow(i, &chrRom[offset], 0);
        }
    }
}

void Cartridge::mapUxromBanks() {
    clearBanks();
    mapPrgRam();
    int prg16Count = (int)(prgRom.size() / 16384);
    if (prg16Count <= 0) {
        return;
    }
    int selected = maskBank(prgBank16, prg16Count);
    int fixed = prg16Count - 1;
    setPrgWindow(1, &prgRom[(size_t)selected * 16384], 0);
    setPrgWindow(2, &prgRom[(size_t)selected * 16384 + PRG_WINDOW_SIZE], 0);
    setPrgWindow(3, &prgRom[(size_t)fixed * 16384], 0);
    setPrgWindow(4, &prgRom[(size_t)fixed * 16384 + PRG_WINDOW_SIZE], 0);
    mapChrWindowsForBank(0);
}

void Cartridge::mapCnromBanks() {
    mapNromBanks();
    mapChrWindowsForBank(chrBank8);
}

void Cartridge::mapAxromBanks() {
    int prg32Count = (int)(prgRom.size() / 32768);
    if (prg32Count <= 0) {
        return;
    }
    int selected = maskBank(axromLatch & 0x0F, prg32Count);
    clearBanks();
    mapPrgRam();
    for (int i = 0; i < 4; i++) {
        size_t offset = (size_t)selected * 32768 + (size_t)i * PRG_WINDOW_SIZE;
        if (offset + PRG_WINDOW_SIZE <= prgRom.size()) {
            setPrgWindow(1 + i, &prgRom[offset], 0);
        }
    }
    if (chrRamEnabled) {
        for (int i = 0; i < CHR_WINDOW_COUNT; i++) {
            size_t offset = (size_t)i * CHR_WINDOW_SIZE;
            if (offset + CHR_WINDOW_SIZE <= chrRam.size()) {
                setChrWindow(i, &chrRam[offset], &chrRam[offset]);
            }
        }
    } else {
        for (int i = 0; i < CHR_WINDOW_COUNT; i++) {
            size_t offset = (size_t)i * CHR_WINDOW_SIZE;
            if (offset + CHR_WINDOW_SIZE <= chrRom.size()) {
                setChrWindow(i, &chrRom[offset], 0);
            }
        }
    }
    mirroring = ((axromLatch & 0x10) != 0) ? PPU_MIRROR_SINGLE_UPPER
                                            : PPU_MIRROR_SINGLE_LOWER;
    updateMirroring();
}

void Cartridge::resetMmc1Shift() {
    mmc1Shift = 0;
    mmc1ShiftCount = 0;
}

void Cartridge::mapMmc1Chr() {
    for (int i = 0; i < CHR_WINDOW_COUNT; i++) {
        setChrWindow(i, 0, 0);
    }
    const uint8_t *readBase = 0;
    uint8_t *writeBase = 0;
    int totalSize = 0;
    if (chrRamEnabled) {
        if (chrRam.empty()) {
            return;
        }
        readBase = &chrRam[0];
        writeBase = &chrRam[0];
        totalSize = (int)chrRam.size();
    } else {
        if (chrRom.empty()) {
            return;
        }
        readBase = &chrRom[0];
        totalSize = (int)chrRom.size();
    }
    int bank4Count = totalSize / 4096;
    if (bank4Count <= 0) {
        return;
    }
    if ((mmc1Control & 0x10) == 0) {
        // 8 KiB CHR mode: the low bank bit is ignored.
        int bank8Count = bank4Count / 2;
        if (bank8Count <= 0) {
            return;
        }
        int bank8 = maskBank((mmc1ChrBank0 & 0x1F) >> 1, bank8Count);
        size_t base = (size_t)bank8 * 8192;
        for (int i = 0; i < 8; i++) {
            size_t offset = base + (size_t)i * CHR_WINDOW_SIZE;
            if (offset + CHR_WINDOW_SIZE <= (size_t)totalSize) {
                setChrWindow(i, readBase + offset,
                             writeBase != 0 ? writeBase + offset : 0);
            }
        }
    } else {
        int b0 = maskBank(mmc1ChrBank0 & 0x1F, bank4Count);
        int b1 = maskBank(mmc1ChrBank1 & 0x1F, bank4Count);
        for (int i = 0; i < 4; i++) {
            size_t o0 = (size_t)b0 * 4096 + (size_t)i * CHR_WINDOW_SIZE;
            size_t o1 = (size_t)b1 * 4096 + (size_t)i * CHR_WINDOW_SIZE;
            if (o0 + CHR_WINDOW_SIZE <= (size_t)totalSize) {
                setChrWindow(i, readBase + o0,
                             writeBase != 0 ? writeBase + o0 : 0);
            }
            if (o1 + CHR_WINDOW_SIZE <= (size_t)totalSize) {
                setChrWindow(4 + i, readBase + o1,
                             writeBase != 0 ? writeBase + o1 : 0);
            }
        }
    }
}

void Cartridge::applyMmc1Control() {
    int mode = mmc1Control & 3;
    PpuMirroring newMirroring = PPU_MIRROR_SINGLE_LOWER;
    if (mode == 0) {
        newMirroring = PPU_MIRROR_SINGLE_LOWER;
    } else if (mode == 1) {
        newMirroring = PPU_MIRROR_SINGLE_UPPER;
    } else if (mode == 2) {
        newMirroring = PPU_MIRROR_HORIZONTAL;
    } else {
        newMirroring = PPU_MIRROR_VERTICAL;
    }
    mirroring = newMirroring;
    updateMirroring();
}

void Cartridge::mapMmc1Banks() {
    int prg16Count = (int)(prgRom.size() / 16384);
    if (prg16Count <= 0) {
        return;
    }
    mapPrgRam();
    // For 512 KiB PRG boards the CHR bank bit 4 acts as an outer PRG bank.
    int outerBase = 0;
    if (prgRom.size() > 0x40000) {
        outerBase = ((mmc1ChrBank0 & 0x10) != 0) ? 16 : 0;
    }
    int baseBank = outerBase;
    int lowBank = mmc1PrgBank & 0x0F;
    int selected = maskBank(baseBank + lowBank, prg16Count);
    int firstFixed = maskBank(baseBank, prg16Count);
    int lastFixed = maskBank(baseBank + 15, prg16Count);
    int mode = (mmc1Control >> 2) & 3;
    int bankLo = 0;
    int bankHi = 0;
    if (mode <= 1) {
        bankLo = maskBank(selected & ~1, prg16Count);
        bankHi = maskBank(selected | 1, prg16Count);
    } else if (mode == 2) {
        bankLo = firstFixed;
        bankHi = selected;
    } else {
        bankLo = selected;
        bankHi = lastFixed;
    }
    setPrgWindow(1, &prgRom[(size_t)bankLo * 16384], 0);
    setPrgWindow(2, &prgRom[(size_t)bankLo * 16384 + PRG_WINDOW_SIZE], 0);
    setPrgWindow(3, &prgRom[(size_t)bankHi * 16384], 0);
    setPrgWindow(4, &prgRom[(size_t)bankHi * 16384 + PRG_WINDOW_SIZE], 0);
    mapMmc1Chr();
    applyMmc1Control();
}

void Cartridge::initializeMapper() {
    prgBank16 = 0;
    chrBank8 = 0;
    axromLatch = 0;
    mmc1Shift = 0;
    mmc1ShiftCount = 0;
    mmc1Control = 0x0C;
    mmc1ChrBank0 = 0;
    mmc1ChrBank1 = 0;
    mmc1PrgBank = 0;
    switch (mapper) {
    case 0:
        mapNromBanks();
        break;
    case 1:
        mapMmc1Banks();
        break;
    case 2:
        mapUxromBanks();
        break;
    case 3:
        mapCnromBanks();
        break;
    case 7:
        mapAxromBanks();
        break;
    default:
        mapNromBanks();
        break;
    }
}

void Cartridge::mapperWrite(uint16_t address, uint8_t value, bool consecutive) {
    switch (mapper) {
    case 1: {
        if ((value & 0x80) != 0) {
            resetMmc1Shift();
            mmc1Control = (uint8_t)(mmc1Control | 0x0C);
            mapMmc1Banks();
            return;
        }
        if (consecutive) {
            return;
        }
        mmc1Shift = (uint8_t)((mmc1Shift >> 1) | ((value & 1) << 4));
        mmc1ShiftCount++;
        if (mmc1ShiftCount == 5) {
            uint8_t regValue = (uint8_t)(mmc1Shift & 0x1F);
            int which = (int)((address >> 13) & 3);
            if (which == 0) {
                mmc1Control = regValue;
            } else if (which == 1) {
                mmc1ChrBank0 = regValue;
            } else if (which == 2) {
                mmc1ChrBank1 = regValue;
            } else {
                mmc1PrgBank = regValue;
            }
            resetMmc1Shift();
            mapMmc1Banks();
        }
        break;
    }
    case 2:
        prgBank16 = value;
        mapUxromBanks();
        break;
    case 3:
        chrBank8 = value;
        mapCnromBanks();
        break;
    case 7:
        axromLatch = value;
        mapAxromBanks();
        break;
    default:
        break;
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
    bool consecutive = false;
    if (cpu != 0) {
        uint64_t cycle = cpu->getCycleCount();
        consecutive = lastWriteValid && cycle == lastWriteCycle + 1;
        lastWriteCycle = cycle;
        lastWriteValid = true;
    }
    if (address >= 0x8000) {
        mapperWrite(address, value, consecutive);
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
