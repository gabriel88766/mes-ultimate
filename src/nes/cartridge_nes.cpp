#include "cartridge_nes.hpp"
#include "apu_nes.hpp"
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

void CartridgePpuPort::setCartridge(CartridgeNes *newCartridge) {
    cartridge = newCartridge;
}

uint8_t CartridgePpuPort::read(uint16_t address) {
    if (cartridge == 0) {
        return (uint8_t)(address & 0xFF);
    }
    return cartridge->readChr(address);
}

void CartridgePpuPort::write(uint16_t address, uint8_t value) {
    if (cartridge != 0) {
        cartridge->writeChr(address, value);
    }
}

void CartridgePpuPort::observeAddress(uint16_t address) {
    if (cartridge != 0) {
        cartridge->observePpuAddress(address);
    }
}

void CartridgePpuPort::setAccessType(PpuAccessType type) {
    if (cartridge != 0) {
        cartridge->setAccessType(type);
    }
}

bool CartridgePpuPort::readNametable(uint16_t address, uint8_t *value) {
    if (cartridge != 0) {
        return cartridge->readNametable(address, value);
    }
    return false;
}

bool CartridgePpuPort::writeNametable(uint16_t address, uint8_t value) {
    if (cartridge != 0) {
        return cartridge->writeNametable(address, value);
    }
    return false;
}

CartridgeNes::CartridgeNes() {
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
    mmc3Select = 0;
    memset(mmc3Regs, 0, sizeof(mmc3Regs));
    mmc3IrqEnabled = false;
    mmc3IrqPending = false;
    mmc3IrqReload = false;
    mmc3IrqLatch = 0;
    mmc3IrqCounter = 0;
    mmc3A12High = false;
    mmc3A12LowAt = 0;
    mmc3PrgRamEnabled = true;
    mmc3PrgRamWriteProtect = false;
    irqLine = false;
    irqCallback = 0;
    irqContext = 0;
    resetMmc5State();
    resetMapper19State();
    clearBanks();
}

void CartridgeNes::clearBanks() {
    for (int i = 0; i < PRG_WINDOW_COUNT; i++) {
        prgWindows[i].readPtr = 0;
        prgWindows[i].writePtr = 0;
    }
    for (int i = 0; i < CHR_WINDOW_COUNT; i++) {
        chrWindows[i].readPtr = 0;
        chrWindows[i].writePtr = 0;
    }
}

void CartridgeNes::clearState() {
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
    mmc3Select = 0;
    memset(mmc3Regs, 0, sizeof(mmc3Regs));
    mmc3IrqEnabled = false;
    mmc3IrqPending = false;
    mmc3IrqReload = false;
    mmc3IrqLatch = 0;
    mmc3IrqCounter = 0;
    mmc3A12High = false;
    mmc3A12LowAt = 0;
    mmc3PrgRamEnabled = true;
    mmc3PrgRamWriteProtect = false;
    irqLine = false;
    mmc3IrqEnabled = false;
    resetMmc5State();
    resetMapper19State();
}

bool CartridgeNes::loadFile(const char *path) {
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

bool CartridgeNes::loadData(const uint8_t *data, size_t size) {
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
          headerMapper == 3 || headerMapper == 4 || headerMapper == 5 ||
          headerMapper == 7 || headerMapper == 19 || headerMapper == 71)) {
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
    prgRamPresent = (mapper != 71);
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

bool CartridgeNes::isLoaded() const {
    return loaded;
}

const char *CartridgeNes::getError() const {
    return error.c_str();
}

int CartridgeNes::getMapper() const {
    return mapper;
}

PpuMirroring CartridgeNes::getMirroring() const {
    return mirroring;
}

bool CartridgeNes::hasChrRam() const {
    return chrRamEnabled;
}

bool CartridgeNes::hasPrgRam() const {
    return prgRamPresent;
}

PpuBus *CartridgeNes::getPpuBus() {
    return &ppuPort;
}

void CartridgeNes::setPpu(PpuNes *newPpu) {
    ppu = newPpu;
    updateMirroring();
}

void CartridgeNes::setCpu(Cpu6502 *newCpu) {
    cpu = newCpu;
}

void CartridgeNes::setIrqCallback(void (*callback)(void *, bool), void *context) {
    irqCallback = callback;
    irqContext = context;
}

void CartridgeNes::updateMirroring() {
    if (ppu != 0) {
        ppu->setMirroring(mirroring);
    }
}

void CartridgeNes::setPrgWindow(int window, const uint8_t *readPtr, uint8_t *writePtr) {
    if (window >= 0 && window < PRG_WINDOW_COUNT) {
        prgWindows[window].readPtr = readPtr;
        prgWindows[window].writePtr = writePtr;
    }
}

void CartridgeNes::setChrWindow(int window, const uint8_t *readPtr, uint8_t *writePtr) {
    if (window >= 0 && window < CHR_WINDOW_COUNT) {
        chrWindows[window].readPtr = readPtr;
        chrWindows[window].writePtr = writePtr;
    }
}

void CartridgeNes::mapPrgRam() {
    if (prgRam.size() >= PRG_WINDOW_SIZE) {
        setPrgWindow(0, &prgRam[0], &prgRam[0]);
    }
}

void CartridgeNes::mapNromBanks() {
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

void CartridgeNes::mapChrWindowsForBank(int bank8) {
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

void CartridgeNes::mapUxromBanks() {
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

void CartridgeNes::mapMapper71Banks() {
    clearBanks();
    int prg16Count = (int)(prgRom.size() / 16384);
    if (prg16Count <= 0) {
        return;
    }
    int selected = maskBank(prgBank16 & 0x0F, prg16Count);
    int fixed = prg16Count - 1;
    setPrgWindow(1, &prgRom[(size_t)selected * 16384], 0);
    setPrgWindow(2, &prgRom[(size_t)selected * 16384 + PRG_WINDOW_SIZE], 0);
    setPrgWindow(3, &prgRom[(size_t)fixed * 16384], 0);
    setPrgWindow(4, &prgRom[(size_t)fixed * 16384 + PRG_WINDOW_SIZE], 0);
    mapChrWindowsForBank(0);
}

void CartridgeNes::mapCnromBanks() {
    mapNromBanks();
    mapChrWindowsForBank(chrBank8);
}

void CartridgeNes::mapAxromBanks() {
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

void CartridgeNes::resetMmc1Shift() {
    mmc1Shift = 0;
    mmc1ShiftCount = 0;
}

void CartridgeNes::mapMmc1Chr() {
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

void CartridgeNes::applyMmc1Control() {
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

void CartridgeNes::mapMmc1Banks() {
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

void CartridgeNes::mapMmc3PrgRam() {
    if (prgRam.size() >= PRG_WINDOW_SIZE) {
        if (mmc3PrgRamEnabled) {
            setPrgWindow(0, &prgRam[0],
                         mmc3PrgRamWriteProtect ? 0 : &prgRam[0]);
        } else {
            setPrgWindow(0, 0, 0);
        }
    }
}

void CartridgeNes::mapMmc3Chr() {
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
    int bankCount = totalSize / 1024;
    if (bankCount <= 0) {
        return;
    }
    bool invert = (mmc3Select & 0x80) != 0;
    int lowBase = invert ? 4 : 0;
    int highBase = invert ? 0 : 4;
    // 2 KiB banks R0/R1 ignore the low register bit.
    int r0 = maskBank(mmc3Regs[0] & 0xFE, bankCount);
    int r1 = maskBank(mmc3Regs[1] & 0xFE, bankCount);
    int r2 = maskBank(mmc3Regs[2], bankCount);
    int r3 = maskBank(mmc3Regs[3], bankCount);
    int r4 = maskBank(mmc3Regs[4], bankCount);
    int r5 = maskBank(mmc3Regs[5], bankCount);
    int banks[8];
    banks[lowBase + 0] = r0;
    banks[lowBase + 1] = maskBank(r0 + 1, bankCount);
    banks[lowBase + 2] = r1;
    banks[lowBase + 3] = maskBank(r1 + 1, bankCount);
    banks[highBase + 0] = r2;
    banks[highBase + 1] = r3;
    banks[highBase + 2] = r4;
    banks[highBase + 3] = r5;
    for (int i = 0; i < CHR_WINDOW_COUNT; i++) {
        size_t offset = (size_t)banks[i] * CHR_WINDOW_SIZE;
        if (offset + CHR_WINDOW_SIZE <= (size_t)totalSize) {
            setChrWindow(i, readBase + offset,
                         writeBase != 0 ? writeBase + offset : 0);
        }
    }
}

void CartridgeNes::mapMmc3Prg() {
    int bankCount = (int)(prgRom.size() / PRG_WINDOW_SIZE);
    if (bankCount <= 0) {
        return;
    }
    int r6 = maskBank(mmc3Regs[6] & 0x3F, bankCount);
    int r7 = maskBank(mmc3Regs[7] & 0x3F, bankCount);
    int secondLast = maskBank(bankCount - 2, bankCount);
    int last = bankCount - 1;
    int bank8000 = r6;
    int bankC000 = secondLast;
    if ((mmc3Select & 0x40) != 0) {
        bank8000 = secondLast;
        bankC000 = r6;
    }
    setPrgWindow(1, &prgRom[(size_t)bank8000 * PRG_WINDOW_SIZE], 0);
    setPrgWindow(2, &prgRom[(size_t)r7 * PRG_WINDOW_SIZE], 0);
    setPrgWindow(3, &prgRom[(size_t)bankC000 * PRG_WINDOW_SIZE], 0);
    setPrgWindow(4, &prgRom[(size_t)last * PRG_WINDOW_SIZE], 0);
}

void CartridgeNes::mapMmc3Banks() {
    mapMmc3PrgRam();
    mapMmc3Prg();
    mapMmc3Chr();
}

uint64_t CartridgeNes::currentPpuDot() const {
    if (ppu == 0) {
        return 0;
    }
    uint64_t frameDots = (uint64_t)ppu->getScanlinesPerFrame() * 341ULL;
    uint64_t position = (uint64_t)ppu->getScanline() * 341ULL +
                        (uint64_t)ppu->getDot();
    return ppu->getFrameCount() * frameDots + position;
}

void CartridgeNes::updateIrqLine() {
    bool line = false;
    if (mapper == 4) {
        line = mmc3IrqPending && mmc3IrqEnabled;
    } else if (mapper == 5) {
        line = (mmc5IrqPending && mmc5IrqEnabled) ||
               (mmc5PcmIrqTrip && mmc5PcmIrqEnable);
    } else if (mapper == 19) {
        line = mapper19IrqPending && mapper19IrqEnabled;
    }
    if (line != irqLine) {
        irqLine = line;
        if (irqCallback != 0) {
            irqCallback(irqContext, line);
        }
    }
}

void CartridgeNes::clockMmc3Irq() {
    if (mmc3IrqCounter == 0 || mmc3IrqReload) {
        mmc3IrqCounter = mmc3IrqLatch;
        mmc3IrqReload = false;
    } else {
        mmc3IrqCounter = (uint8_t)(mmc3IrqCounter - 1);
    }
    if (mmc3IrqCounter == 0 && mmc3IrqEnabled) {
        mmc3IrqPending = true;
    }
    updateIrqLine();
}


static const uint8_t MMC5_DUTY_TABLE[4][8] = {
    {0, 1, 0, 0, 0, 0, 0, 0},
    {0, 1, 1, 0, 0, 0, 0, 0},
    {0, 1, 1, 1, 1, 0, 0, 0},
    {1, 0, 0, 1, 1, 1, 1, 1}
};

static const int MMC5_LENGTH_TABLE[32] = {
    10, 254, 20, 2, 40, 4, 80, 6, 160, 8, 60, 10, 14, 12, 26, 14,
    12, 16, 24, 18, 48, 20, 96, 22, 192, 24, 72, 26, 16, 28, 32, 30
};

void CartridgeNes::resetMmc5State() {
    ppuAccessType = PPU_ACCESS_OTHER;
    mmc5PrgMode = 3;
    mmc5ChrMode = 0;
    mmc5PrgRamProtect1 = 1;
    mmc5PrgRamProtect2 = 2;
    mmc5ExRamMode = 0;
    mmc5ExRamWritten = false;
    mmc5NametableMap = 0;
    mmc5FillTile = 0;
    mmc5FillAttr = 0;
    memset(mmc5PrgRegs, 0, sizeof(mmc5PrgRegs));
    mmc5PrgRegs[4] = 0xFF;
    memset(mmc5ChrRegs, 0, sizeof(mmc5ChrRegs));
    mmc5ChrUpper = 0;
    mmc5LastChrSet = 0;
    memset(mmc5ExRam, 0, sizeof(mmc5ExRam));
    mmc5SplitMode = 0;
    mmc5SplitScroll = 0;
    mmc5SplitBank = 0;
    mmc5IrqCompare = 0;
    mmc5IrqEnabled = false;
    mmc5IrqPending = false;
    mmc5InFrame = false;
    mmc5ScanlineCounter = 0;
    mmc5LastScanline = -1;
    mmc5Multiplicand = 0;
    mmc5Multiplier = 0;
    mmc5Product = 0;
    mmc5CurrentExtAttr = 0;
    mmc5CurrentSplit = false;
    mmc5CurrentSplitRow = 0;
    mmc5CurrentSplitColumn = 0;
    mmc5PcmMode = 0;
    mmc5PcmIrqEnable = false;
    mmc5PcmIrqTrip = false;
    mmc5PcmValue = 0;
    mmc5AudioCounter = 0;
    for (int i = 0; i < 2; i++) {
        mmc5Pulses[i].lengthEnabled = false;
        mmc5Pulses[i].halt = false;
        mmc5Pulses[i].constantVolume = false;
        mmc5Pulses[i].volume = 0;
        mmc5Pulses[i].envelopeDivider = 0;
        mmc5Pulses[i].envelopeDecay = 0;
        mmc5Pulses[i].envelopeStart = false;
        mmc5Pulses[i].duty = 0;
        mmc5Pulses[i].timerValue = 0;
        mmc5Pulses[i].timer = 2;
        mmc5Pulses[i].sequence = 0;
        mmc5Pulses[i].length = 0;
    }
}

void CartridgeNes::mapMmc5PrgRam() {
    if (prgRam.size() < PRG_WINDOW_SIZE) {
        setPrgWindow(0, 0, 0);
        return;
    }
    int bankCount = (int)(prgRam.size() / PRG_WINDOW_SIZE);
    int bank = maskBank(mmc5PrgRegs[0] & 0x7F, bankCount);
    bool writable = (mmc5PrgRamProtect1 == 2 && mmc5PrgRamProtect2 == 1);
    setPrgWindow(0, &prgRam[(size_t)bank * PRG_WINDOW_SIZE],
                 writable ? &prgRam[(size_t)bank * PRG_WINDOW_SIZE] : 0);
}

void CartridgeNes::mapMmc5Prg() {
    int ramBanks = (int)(prgRam.size() / PRG_WINDOW_SIZE);
    int romBanks = (int)(prgRom.size() / PRG_WINDOW_SIZE);
    if (romBanks <= 0) {
        return;
    }
    int mode = mmc5PrgMode & 3;
    if (mode == 0) {
        int bank32 = maskBank((mmc5PrgRegs[4] >> 2) & 0x1F, romBanks / 4);
        for (int i = 0; i < 4; i++) {
            size_t offset = (size_t)bank32 * 32768 + (size_t)i * PRG_WINDOW_SIZE;
            if (offset + PRG_WINDOW_SIZE <= prgRom.size()) {
                setPrgWindow(1 + i, &prgRom[offset], 0);
            }
        }
        return;
    }

    int isRam[4];
    int bankIndex[4];
    size_t byteOffset[4];
    for (int i = 0; i < 4; i++) {
        isRam[i] = 0;
        bankIndex[i] = 0;
        byteOffset[i] = 0;
    }

    if (mode == 1) {
        int regA = mmc5PrgRegs[2];
        int regB = mmc5PrgRegs[4];
        isRam[0] = ((regA & 0x80) == 0 && ramBanks > 0) ? 1 : 0;
        isRam[1] = isRam[0];
        bankIndex[0] = maskBank((regA >> 1) & 0x3F, isRam[0] ? ramBanks / 2 : romBanks / 2);
        byteOffset[0] = (size_t)bankIndex[0] * 16384;
        byteOffset[1] = byteOffset[0] + PRG_WINDOW_SIZE;
        bankIndex[2] = maskBank((regB >> 1) & 0x3F, romBanks / 2);
        byteOffset[2] = (size_t)bankIndex[2] * 16384;
        byteOffset[3] = byteOffset[2] + PRG_WINDOW_SIZE;
    } else if (mode == 2) {
        int regA = mmc5PrgRegs[2];
        int regB = mmc5PrgRegs[3];
        int regC = mmc5PrgRegs[4];
        isRam[0] = ((regA & 0x80) == 0 && ramBanks > 0) ? 1 : 0;
        isRam[1] = isRam[0];
        bankIndex[0] = maskBank((regA >> 1) & 0x3F, isRam[0] ? ramBanks / 2 : romBanks / 2);
        byteOffset[0] = (size_t)bankIndex[0] * 16384;
        byteOffset[1] = byteOffset[0] + PRG_WINDOW_SIZE;
        isRam[2] = ((regB & 0x80) == 0 && ramBanks > 0) ? 1 : 0;
        bankIndex[2] = maskBank(regB & 0x7F, isRam[2] ? ramBanks : romBanks);
        byteOffset[2] = (size_t)bankIndex[2] * PRG_WINDOW_SIZE;
        bankIndex[3] = maskBank(regC & 0x7F, romBanks);
        byteOffset[3] = (size_t)bankIndex[3] * PRG_WINDOW_SIZE;
    } else {
        for (int i = 0; i < 4; i++) {
            int reg = mmc5PrgRegs[1 + i];
            if (i < 3 && (reg & 0x80) == 0 && ramBanks > 0) {
                isRam[i] = 1;
                bankIndex[i] = maskBank(reg & 0x7F, ramBanks);
                byteOffset[i] = (size_t)bankIndex[i] * PRG_WINDOW_SIZE;
            } else {
                bankIndex[i] = maskBank(reg & 0x7F, romBanks);
                byteOffset[i] = (size_t)bankIndex[i] * PRG_WINDOW_SIZE;
            }
        }
    }

    bool ramWritable = (mmc5PrgRamProtect1 == 2 && mmc5PrgRamProtect2 == 1);
    for (int i = 0; i < 4; i++) {
        if (isRam[i]) {
            if (byteOffset[i] + PRG_WINDOW_SIZE <= prgRam.size()) {
                setPrgWindow(1 + i, &prgRam[byteOffset[i]],
                             ramWritable ? &prgRam[byteOffset[i]] : 0);
            }
        } else if (byteOffset[i] + PRG_WINDOW_SIZE <= prgRom.size()) {
            setPrgWindow(1 + i, &prgRom[byteOffset[i]], 0);
        }
    }
}

void CartridgeNes::mapMmc5ChrForAccess() {
    if (mapper != 5) {
        return;
    }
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
    int bank1kCount = totalSize / 1024;
    if (bank1kCount <= 0) {
        return;
    }

    bool background = (ppuAccessType == PPU_ACCESS_BACKGROUND_PATTERN);
    bool extended = background && !mmc5CurrentSplit && ((mmc5ExRamMode & 3) == 1);
    bool split = background && mmc5CurrentSplit;
    if (extended || split) {
        int bank4 = 0;
        if (split) {
            bank4 = mmc5SplitBank;
        } else {
            bank4 = ((int)(mmc5ChrUpper & 0x03) << 6) | (int)(mmc5CurrentExtAttr & 0x3F);
        }
        int groupCount = bank1kCount / 4;
        if (groupCount <= 0) {
            return;
        }
        bank4 = maskBank(bank4, groupCount);
        size_t base = (size_t)bank4 * 4096;
        for (int i = 0; i < CHR_WINDOW_COUNT; i++) {
            size_t offset = base + (size_t)(i & 3) * CHR_WINDOW_SIZE;
            if (offset + CHR_WINDOW_SIZE <= (size_t)totalSize) {
                setChrWindow(i, readBase + offset,
                             writeBase != 0 ? writeBase + offset : 0);
            }
        }
        return;
    }

    bool largeSprites = (ppu != 0 && (ppu->getCtrl() & 0x20) != 0);
    bool backgroundSet = false;
    if (ppuAccessType == PPU_ACCESS_DATA) {
        backgroundSet = largeSprites && (mmc5LastChrSet != 0);
    } else if (background) {
        backgroundSet = largeSprites;
    }
    int setBase = backgroundSet ? 8 : 0;
    int mode = mmc5ChrMode & 3;
    for (int i = 0; i < CHR_WINDOW_COUNT; i++) {
        int regIndex = 0;
        int group = 1;
        int sub = 0;
        if (!backgroundSet) {
            if (mode == 3) {
                regIndex = i;
                group = 1;
                sub = 0;
            } else if (mode == 2) {
                regIndex = 1 + (i / 2) * 2;
                group = 2;
                sub = i & 1;
            } else if (mode == 1) {
                regIndex = (i < 4) ? 3 : 7;
                group = 4;
                sub = i & 3;
            } else {
                regIndex = 7;
                group = 8;
                sub = i & 7;
            }
        } else {
            if (mode == 3) {
                regIndex = 8 + (i & 3);
                group = 1;
                sub = 0;
            } else if (mode == 2) {
                regIndex = 9 + ((i & 3) / 2) * 2;
                group = 2;
                sub = i & 1;
            } else if (mode == 1) {
                regIndex = 11;
                group = 4;
                sub = i & 3;
            } else {
                regIndex = 11;
                group = 8;
                sub = i & 7;
            }
        }
        int groupCount = bank1kCount / group;
        if (groupCount <= 0) {
            continue;
        }
        int bank = maskBank(mmc5ChrRegs[regIndex], groupCount);
        size_t offset = ((size_t)bank * group + sub) * CHR_WINDOW_SIZE;
        if (offset + CHR_WINDOW_SIZE <= (size_t)totalSize) {
            setChrWindow(i, readBase + offset,
                         writeBase != 0 ? writeBase + offset : 0);
        }
    }
}

void CartridgeNes::mapMmc5Banks() {
    mapMmc5PrgRam();
    mapMmc5Prg();
    mapMmc5ChrForAccess();
}

void CartridgeNes::setAccessType(PpuAccessType type) {
    ppuAccessType = type;
    if (mapper == 5) {
        mapMmc5ChrForAccess();
    }
}

void CartridgeNes::writeMmc5Pulse(int channel, int reg, uint8_t value) {
    if (channel < 0 || channel > 1) {
        return;
    }
    Mmc5Pulse &pulse = mmc5Pulses[channel];
    if (reg == 0) {
        pulse.duty = (value >> 6) & 3;
        pulse.halt = (value & 0x20) != 0;
        pulse.constantVolume = (value & 0x10) != 0;
        pulse.volume = value & 0x0F;
        pulse.envelopeStart = true;
    } else if (reg == 2) {
        pulse.timerValue = (pulse.timerValue & 0x700) | value;
        pulse.timer = (pulse.timerValue + 1) * 2;
    } else if (reg == 3) {
        pulse.timerValue = (pulse.timerValue & 0x0FF) | ((value & 0x07) << 8);
        pulse.timer = (pulse.timerValue + 1) * 2;
        if (pulse.lengthEnabled) {
            pulse.length = MMC5_LENGTH_TABLE[(value >> 3) & 0x1F];
        }
        pulse.envelopeStart = true;
    }
}

void CartridgeNes::clockMmc5Audio() {
    mmc5AudioCounter++;
    for (int i = 0; i < 2; i++) {
        Mmc5Pulse &pulse = mmc5Pulses[i];
        if (pulse.timer > 0) {
            pulse.timer--;
        }
        if (pulse.timer == 0) {
            pulse.timer = (pulse.timerValue + 1) * 2;
            pulse.sequence = (pulse.sequence + 1) & 7;
        }
        if ((mmc5AudioCounter % 7424) == 0) {
            if (pulse.envelopeStart) {
                pulse.envelopeStart = false;
                pulse.envelopeDecay = 15;
                pulse.envelopeDivider = pulse.volume;
            } else if (pulse.envelopeDivider == 0) {
                pulse.envelopeDivider = pulse.volume;
                if (pulse.envelopeDecay > 0) {
                    pulse.envelopeDecay--;
                } else if (pulse.halt) {
                    pulse.envelopeDecay = 15;
                }
            } else {
                pulse.envelopeDivider--;
            }
            if (pulse.length > 0 && !pulse.halt) {
                pulse.length--;
            }
        }
    }
}

float CartridgeNes::getExpansionAudioMix() const {
    if (mapper == 19) {
        if (!mapper19SoundRunning) {
            return 0.0f;
        }
        int channels = (((mapper19SoundRam[0x7F] >> 4) & 0x07) + 1);
        int sum = 0;
        for (int i = 8 - channels; i < 8; i++) {
            sum += mapper19ChannelOutput[i];
        }
        // Normalize near the higher end of the documented N163 levels
        // (submappers 4-5, about 16-19 dB) above the loudest APU square.
        // The sum/average approximation is the one recommended by NESdev
        // for smooth emulation of channel cycling.
        return ((float)sum / (float)channels) * (1.4f / 120.0f);
    }
    if (mapper != 5) {
        return 0.0f;
    }
    int pulseValue = 0;
    for (int i = 0; i < 2; i++) {
        const Mmc5Pulse &pulse = mmc5Pulses[i];
        if (pulse.length > 0) {
            int volume = pulse.constantVolume ? pulse.volume : pulse.envelopeDecay;
            if (MMC5_DUTY_TABLE[pulse.duty & 3][pulse.sequence & 7]) {
                pulseValue += volume;
            }
        }
    }
    float output = 0.0f;
    if (pulseValue > 0) {
        output -= ApuNes::pulseMixValue(pulseValue);
    }
    int pcm = mmc5PcmValue;
    if (pcm > 0) {
        output -= ApuNes::tndMixValue((pcm * 202) / 255);
    }
    return output;
}

uint8_t CartridgeNes::readMmc5Register(uint16_t address, uint8_t openBus) {
    if (address == 0x5010) {
        // Bit 0 reads 0 for the letterless MMC5; bit 7 reports a pending PCM IRQ.
        uint8_t value = (uint8_t)((mmc5PcmIrqTrip && mmc5PcmIrqEnable) ? 0x80 : 0);
        mmc5PcmIrqTrip = false;
        updateIrqLine();
        return value;
    }
    if (address == 0x5015) {
        uint8_t value = 0;
        if (mmc5Pulses[0].length > 0) {
            value |= 0x01;
        }
        if (mmc5Pulses[1].length > 0) {
            value |= 0x02;
        }
        return value;
    }
    if (address == 0x5204) {
        uint8_t value = (uint8_t)((mmc5IrqPending ? 0x80 : 0) |
                                  (mmc5InFrame ? 0x40 : 0));
        mmc5IrqPending = false;
        updateIrqLine();
        return value;
    }
    if (address == 0x5205) {
        return (uint8_t)(mmc5Product & 0xFF);
    }
    if (address == 0x5206) {
        return (uint8_t)(mmc5Product >> 8);
    }
    if (address >= 0x5C00 && address <= 0x5FFF) {
        if ((mmc5ExRamMode & 3) >= 2) {
            return mmc5ExRam[address & 0x03FF];
        }
        return openBus;
    }
    return openBus;
}

void CartridgeNes::writeMmc5Register(uint16_t address, uint8_t value) {
    if (address >= 0x5000 && address <= 0x5007) {
        writeMmc5Pulse((address >= 0x5004) ? 1 : 0, (int)(address & 3), value);
        return;
    }
    if (address == 0x5010) {
        mmc5PcmMode = value & 1;
        mmc5PcmIrqEnable = (value & 0x80) != 0;
        updateIrqLine();
        return;
    }
    if (address == 0x5011) {
        if (mmc5PcmMode == 0) {
            if (value == 0) {
                mmc5PcmIrqTrip = true;
            } else {
                mmc5PcmIrqTrip = false;
                mmc5PcmValue = value;
            }
            updateIrqLine();
        }
        return;
    }
    if (address == 0x5015) {
        for (int i = 0; i < 2; i++) {
            mmc5Pulses[i].lengthEnabled = (value & (1 << i)) != 0;
            if (!mmc5Pulses[i].lengthEnabled) {
                mmc5Pulses[i].length = 0;
            }
        }
        return;
    }
    if (address == 0x5100) {
        mmc5PrgMode = value & 3;
        mapMmc5Prg();
        return;
    }
    if (address == 0x5101) {
        mmc5ChrMode = value & 3;
        mapMmc5ChrForAccess();
        return;
    }
    if (address == 0x5102) {
        mmc5PrgRamProtect1 = value & 3;
        mapMmc5PrgRam();
        mapMmc5Prg();
        return;
    }
    if (address == 0x5103) {
        mmc5PrgRamProtect2 = value & 3;
        mapMmc5PrgRam();
        mapMmc5Prg();
        return;
    }
    if (address == 0x5104) {
        mmc5ExRamMode = value & 3;
        mmc5ExRamWritten = true;
        return;
    }
    if (address == 0x5105) {
        mmc5NametableMap = value;
        return;
    }
    if (address == 0x5106) {
        mmc5FillTile = value;
        return;
    }
    if (address == 0x5107) {
        mmc5FillAttr = value & 3;
        return;
    }
    if (address >= 0x5113 && address <= 0x5117) {
        mmc5PrgRegs[address - 0x5113] = value;
        if (address == 0x5113) {
            mapMmc5PrgRam();
        } else {
            mapMmc5Prg();
        }
        return;
    }
    if (address >= 0x5120 && address <= 0x512B) {
        int index = (int)(address - 0x5120);
        mmc5ChrRegs[index] = value;
        mmc5LastChrSet = (index >= 8) ? 1 : 0;
        mapMmc5ChrForAccess();
        return;
    }
    if (address == 0x5130) {
        mmc5ChrUpper = value & 3;
        mapMmc5ChrForAccess();
        return;
    }
    if (address == 0x5200) {
        mmc5SplitMode = value;
        return;
    }
    if (address == 0x5201) {
        mmc5SplitScroll = value;
        return;
    }
    if (address == 0x5202) {
        mmc5SplitBank = value;
        return;
    }
    if (address == 0x5203) {
        mmc5IrqCompare = value;
        return;
    }
    if (address == 0x5204) {
        mmc5IrqEnabled = (value & 0x80) != 0;
        updateIrqLine();
        return;
    }
    if (address == 0x5205) {
        mmc5Multiplicand = value;
        mmc5Product = (uint16_t)(mmc5Multiplicand * mmc5Multiplier);
        return;
    }
    if (address == 0x5206) {
        mmc5Multiplier = value;
        mmc5Product = (uint16_t)(mmc5Multiplicand * mmc5Multiplier);
        return;
    }
    if (address >= 0x5C00 && address <= 0x5FFF) {
        bool allowed = false;
        if ((mmc5ExRamMode & 3) == 2) {
            allowed = true;
        } else if ((mmc5ExRamMode & 3) <= 1) {
            // Modes 0 and 1 only accept CPU writes while the PPU is rendering.
            if (ppu != 0) {
                int line = ppu->getScanline();
                allowed = line >= 0 && line < 240;
            }
        }
        if (allowed) {
            mmc5ExRam[address & 0x03FF] = value;
        }
    }
}

bool CartridgeNes::readMmc5Nametable(uint16_t address, uint8_t *value) {
    if (value == 0) {
        return false;
    }
    uint16_t offset = (uint16_t)(address & 0x0FFF);
    int quadrant = (offset >> 10) & 3;

    if (ppuAccessType == PPU_ACCESS_BACKGROUND_NAMETABLE) {
        int line = (ppu != 0) ? ppu->getScanline() : 0;
        int dot = (ppu != 0) ? ppu->getDot() : 0;
        int column = (int)(offset & 0x1F);
        if (dot >= 1 && dot <= 256) {
            column = (dot - 1) / 8;
        } else if (dot >= 321 && dot <= 336) {
            column = ((dot - 321) / 8) & 0x1F;
        }
        int threshold = mmc5SplitMode & 0x1F;
        bool splitEnabled = ((mmc5SplitMode & 0x80) != 0) &&
                            ((mmc5ExRamMode & 3) < 2) && ppu != 0 &&
                            ppu->isRenderingEnabled();
        bool inSplit = splitEnabled &&
                       (((mmc5SplitMode & 0x40) != 0) ? (column >= threshold)
                                                      : (column < threshold));
        if (inSplit) {
            int row = (line + (int)mmc5SplitScroll) / 8;
            row %= 30;
            if (row < 0) {
                row += 30;
            }
            mmc5CurrentSplit = true;
            mmc5CurrentSplitRow = row;
            mmc5CurrentSplitColumn = column & 0x1F;
            *value = mmc5ExRam[row * 32 + (column & 0x1F)];
            return true;
        }
        mmc5CurrentSplit = false;
        if ((mmc5ExRamMode & 3) == 1) {
            mmc5CurrentExtAttr = mmc5ExRam[offset & 0x03FF];
        }
    } else if (ppuAccessType == PPU_ACCESS_BACKGROUND_ATTRIBUTE && mmc5CurrentSplit) {
        int row = mmc5CurrentSplitRow;
        int column = mmc5CurrentSplitColumn;
        *value = mmc5ExRam[0x03C0 + (row / 4) * 8 + (column / 4)];
        return true;
    }

    if (ppuAccessType == PPU_ACCESS_BACKGROUND_ATTRIBUTE &&
        (mmc5ExRamMode & 3) == 1 && !mmc5CurrentSplit) {
        uint8_t palette = (uint8_t)((mmc5CurrentExtAttr >> 6) & 3);
        *value = (uint8_t)(palette * 0x55);
        return true;
    }

    int source = (mmc5NametableMap >> (quadrant * 2)) & 3;
    if (source == 0 || source == 1) {
        if (ppu != 0) {
            *value = ppu->readCiram((uint16_t)(source * 0x0400 + (offset & 0x03FF)));
        } else {
            *value = 0;
        }
    } else if (source == 2) {
        if ((mmc5ExRamMode & 3) >= 2) {
            *value = 0;
        } else {
            *value = mmc5ExRam[offset & 0x03FF];
        }
    } else {
        if (ppuAccessType == PPU_ACCESS_BACKGROUND_ATTRIBUTE) {
            uint8_t palette = mmc5FillAttr & 3;
            *value = (uint8_t)(palette * 0x55);
        } else {
            *value = mmc5FillTile;
        }
    }
    return true;
}

bool CartridgeNes::writeMmc5Nametable(uint16_t address, uint8_t value) {
    uint16_t offset = (uint16_t)(address & 0x0FFF);
    int quadrant = (offset >> 10) & 3;
    int source = (mmc5NametableMap >> (quadrant * 2)) & 3;
    if (source == 0 || source == 1) {
        if (ppu != 0) {
            ppu->writeCiram((uint16_t)(source * 0x0400 + (offset & 0x03FF)), value);
        }
    } else if (source == 2) {
        if ((mmc5ExRamMode & 3) < 2) {
            mmc5ExRam[offset & 0x03FF] = value;
        }
    }
    return true;
}

bool CartridgeNes::readNametable(uint16_t address, uint8_t *value) {
    if (mapper == 5) {
        return readMmc5Nametable(address, value);
    }
    if (mapper == 19) {
        return readMapper19Nametable(address, value);
    }
    return false;
}

bool CartridgeNes::writeNametable(uint16_t address, uint8_t value) {
    if (mapper == 5) {
        return writeMmc5Nametable(address, value);
    }
    if (mapper == 19) {
        return writeMapper19Nametable(address, value);
    }
    return false;
}

void CartridgeNes::updateMmc5Scanline() {
    if (ppu == 0) {
        return;
    }
    int line = ppu->getScanline();
    if (line < 0 || line >= 240) {
        if (mmc5InFrame) {
            mmc5InFrame = false;
            mmc5ScanlineCounter = 0;
            mmc5LastScanline = -1;
            if (mmc5IrqPending) {
                mmc5IrqPending = false;
                updateIrqLine();
            }
        }
        return;
    }
    if (!ppu->isRenderingEnabled()) {
        if (mmc5InFrame) {
            mmc5InFrame = false;
            mmc5ScanlineCounter = 0;
            mmc5LastScanline = -1;
            mmc5IrqPending = false;
            updateIrqLine();
        }
        return;
    }
    if (line == mmc5LastScanline) {
        return;
    }
    if (!mmc5InFrame) {
        mmc5InFrame = true;
        mmc5ScanlineCounter = 0;
    } else {
        mmc5ScanlineCounter++;
        if (mmc5IrqCompare != 0 && mmc5ScanlineCounter == mmc5IrqCompare) {
            mmc5IrqPending = true;
            updateIrqLine();
        }
    }
    mmc5LastScanline = line;
}

void CartridgeNes::observePpuAddress(uint16_t address) {
    if (mapper == 5) {
        updateMmc5Scanline();
        return;
    }
    if (mapper != 4) {
        return;
    }
    bool high = (address & 0x1000) != 0;
    uint64_t now = currentPpuDot();
    if (high == mmc3A12High) {
        return;
    }
    if (!high) {
        mmc3A12High = false;
        mmc3A12LowAt = now;
        return;
    }
    // A12 must remain low for at least three M2 (CPU) falling edges.
    // One CPU cycle is three PPU dots on NTSC and 16/5 dots on PAL.
    uint64_t threshold = (ppu != 0 && ppu->isPal()) ? 10 : 9;
    bool wasLowLongEnough = now >= mmc3A12LowAt &&
                            (now - mmc3A12LowAt) >= threshold;
    mmc3A12High = true;
    if (wasLowLongEnough) {
        clockMmc3Irq();
    }
}

void CartridgeNes::leadingEdge() {
}

void CartridgeNes::fallingEdge() {
    if (mapper == 5) {
        clockMmc5Audio();
    } else if (mapper == 19) {
        clockMapper19();
    }
}

void CartridgeNes::resetMapper19State() {
    memset(mapper19PrgBanks, 0, sizeof(mapper19PrgBanks));
    memset(mapper19ChrRegs, 0, sizeof(mapper19ChrRegs));
    mapper19ChrMode = 0;
    mapper19WriteProtect = 0;
    mapper19IrqCounter = 0;
    mapper19IrqEnabled = false;
    mapper19IrqPending = false;
    memset(mapper19SoundRam, 0, sizeof(mapper19SoundRam));
    mapper19SoundAddress = 0;
    mapper19SoundAutoInc = false;
    mapper19SoundRunning = true;
    mapper19SoundCycleCounter = 0;
    mapper19SoundChannelIndex = 0;
    for (int i = 0; i < 8; i++) {
        mapper19ChannelOutput[i] = 0;
    }
}

void CartridgeNes::mapMapper19PrgRam() {
    if (prgRam.size() >= PRG_WINDOW_SIZE) {
        // Writes are filtered per 2 KiB region in CartridgeNes::write().
        setPrgWindow(0, &prgRam[0], 0);
    } else {
        setPrgWindow(0, 0, 0);
    }
}

void CartridgeNes::mapMapper19Prg() {
    int romBanks = (int)(prgRom.size() / PRG_WINDOW_SIZE);
    if (romBanks <= 0) {
        return;
    }
    for (int i = 0; i < 3; i++) {
        int bank = maskBank(mapper19PrgBanks[i] & 0x3F, romBanks);
        setPrgWindow(1 + i, &prgRom[(size_t)bank * PRG_WINDOW_SIZE], 0);
    }
    int lastBank = romBanks - 1;
    setPrgWindow(4, &prgRom[(size_t)lastBank * PRG_WINDOW_SIZE], 0);
    mapMapper19PrgRam();
}

void CartridgeNes::mapMapper19Chr() {
    if (mapper != 19) {
        return;
    }
    for (int i = 0; i < CHR_WINDOW_COUNT; i++) {
        setChrWindow(i, 0, 0);
    }
    const uint8_t *readBase = 0;
    uint8_t *writeBase = 0;
    int size = 0;
    if (chrRamEnabled) {
        if (chrRam.empty()) {
            return;
        }
        readBase = &chrRam[0];
        writeBase = &chrRam[0];
        size = (int)chrRam.size();
    } else {
        if (chrRom.empty()) {
            return;
        }
        readBase = &chrRom[0];
        size = (int)chrRom.size();
    }
    int bankCount = size / CHR_WINDOW_SIZE;
    if (bankCount <= 0) {
        return;
    }
    for (int slot = 0; slot < CHR_WINDOW_COUNT; slot++) {
        uint8_t value = mapper19ChrRegs[slot];
        bool chrModeSet = (slot < 4) ? ((mapper19ChrMode & 0x40) != 0)
                                     : ((mapper19ChrMode & 0x80) != 0);
        if (value >= 0xE0 && !chrModeSet) {
            // Pattern fetch reads CIRAM; handled in readChr()/writeChr().
            continue;
        }
        int bank = maskBank(value, bankCount);
        size_t offset = (size_t)bank * CHR_WINDOW_SIZE;
        if (offset + CHR_WINDOW_SIZE <= (size_t)size) {
            setChrWindow(slot, readBase + offset,
                         writeBase != 0 ? writeBase + offset : 0);
        }
    }
}

void CartridgeNes::mapMapper19Banks() {
    mapMapper19Prg();
    mapMapper19Chr();
}

bool CartridgeNes::mapper19PrgRamWritable(uint16_t address) const {
    if ((mapper19WriteProtect & 0xF0) != 0x40) {
        return false;
    }
    int region = (int)((address - 0x6000) >> 11) & 3;
    return (mapper19WriteProtect & (1 << region)) == 0;
}

uint8_t CartridgeNes::readMapper19DataPort() {
    uint8_t value = mapper19SoundRam[mapper19SoundAddress & 0x7F];
    if (mapper19SoundAutoInc && mapper19SoundAddress < 0x7F) {
        mapper19SoundAddress++;
    }
    return value;
}

void CartridgeNes::writeMapper19DataPort(uint8_t value) {
    mapper19SoundRam[mapper19SoundAddress & 0x7F] = value;
    if (mapper19SoundAutoInc && mapper19SoundAddress < 0x7F) {
        mapper19SoundAddress++;
    }
}

uint8_t CartridgeNes::readMapper19Register(uint16_t address, uint8_t openBus) {
    uint16_t reg = (uint16_t)(address & 0xF800);
    if (reg == 0x4800) {
        return readMapper19DataPort();
    }
    if (reg == 0x5000) {
        return (uint8_t)(mapper19IrqCounter & 0xFF);
    }
    if (reg == 0x5800) {
        // Bit 7 is pin 22; commercial boards tie it low.
        return (uint8_t)((mapper19IrqCounter >> 8) & 0x7F);
    }
    return openBus;
}

void CartridgeNes::writeMapper19Register(uint16_t address, uint8_t value) {
    uint16_t reg = (uint16_t)(address & 0xF800);
    if (reg == 0x4800) {
        writeMapper19DataPort(value);
        return;
    }
    if (reg == 0x5000) {
        mapper19IrqCounter = (uint16_t)((mapper19IrqCounter & 0x7F00) | value);
        mapper19IrqPending = false;
        updateIrqLine();
        return;
    }
    if (reg == 0x5800) {
        mapper19IrqCounter = (uint16_t)((mapper19IrqCounter & 0x00FF) |
                                        ((uint16_t)(value & 0x7F) << 8));
        mapper19IrqEnabled = (value & 0x80) != 0;
        mapper19IrqPending = false;
        updateIrqLine();
        return;
    }
    if (address >= 0x8000 && address <= 0xDFFF) {
        int index = (int)((address - 0x8000) >> 11);
        if (index >= 0 && index < 12) {
            mapper19ChrRegs[index] = value;
            mapMapper19Chr();
        }
        return;
    }
    if (reg == 0xE000) {
        mapper19PrgBanks[0] = (uint8_t)(value & 0x3F);
        mapper19SoundRunning = (value & 0x40) == 0;
        mapMapper19Prg();
        return;
    }
    if (reg == 0xE800) {
        mapper19PrgBanks[1] = (uint8_t)(value & 0x3F);
        mapper19ChrMode = (uint8_t)(value & 0xC0);
        mapMapper19Prg();
        mapMapper19Chr();
        return;
    }
    if (reg == 0xF000) {
        mapper19PrgBanks[2] = (uint8_t)(value & 0x3F);
        mapMapper19Prg();
        return;
    }
    if (reg == 0xF800) {
        mapper19WriteProtect = value;
        mapper19SoundAddress = (uint8_t)(value & 0x7F);
        mapper19SoundAutoInc = (value & 0x80) != 0;
        return;
    }
}

void CartridgeNes::updateMapper19Channel() {
    int channels = (((mapper19SoundRam[0x7F] >> 4) & 0x07) + 1);
    if (mapper19SoundChannelIndex >= channels) {
        mapper19SoundChannelIndex = 0;
    }
    int channel = 7 - mapper19SoundChannelIndex;
    int base = 0x40 + channel * 8;
    uint32_t phase = ((uint32_t)mapper19SoundRam[base + 5] << 16) |
                     ((uint32_t)mapper19SoundRam[base + 3] << 8) |
                     (uint32_t)mapper19SoundRam[base + 1];
    uint32_t freq = (uint32_t)((mapper19SoundRam[base + 4] & 0x03) << 16) |
                    ((uint32_t)mapper19SoundRam[base + 2] << 8) |
                    (uint32_t)mapper19SoundRam[base + 0];
    uint32_t length = 256u - (uint32_t)(mapper19SoundRam[base + 4] & 0xFC);
    if (length == 0) {
        length = 256;
    }
    phase = (phase + freq) % (length << 16);
    int samplePosition = (int)(((phase >> 16) + mapper19SoundRam[base + 6]) & 0xFF);
    uint8_t sampleByte = mapper19SoundRam[samplePosition >> 1];
    int sample = (sampleByte >> ((samplePosition & 1) * 4)) & 0x0F;
    int volume = mapper19SoundRam[base + 7] & 0x0F;
    mapper19ChannelOutput[channel] = (sample - 8) * volume;
    mapper19SoundRam[base + 1] = (uint8_t)(phase & 0xFF);
    mapper19SoundRam[base + 3] = (uint8_t)((phase >> 8) & 0xFF);
    mapper19SoundRam[base + 5] = (uint8_t)((phase >> 16) & 0xFF);
    mapper19SoundChannelIndex++;
    if (mapper19SoundChannelIndex >= channels) {
        mapper19SoundChannelIndex = 0;
    }
}

void CartridgeNes::clockMapper19() {
    // 15-bit CPU-cycle IRQ counter.
    if (mapper19IrqEnabled && mapper19IrqCounter < 0x7FFF) {
        mapper19IrqCounter++;
        if (mapper19IrqCounter == 0x7FFF) {
            mapper19IrqPending = true;
            updateIrqLine();
        }
    }
    // Sound channels are time-multiplexed: one channel every 15 CPU cycles.
    if (mapper19SoundRunning) {
        mapper19SoundCycleCounter++;
        if (mapper19SoundCycleCounter >= 15) {
            mapper19SoundCycleCounter = 0;
            updateMapper19Channel();
        }
    }
}

bool CartridgeNes::readMapper19Nametable(uint16_t address, uint8_t *value) {
    uint16_t offset = (uint16_t)(address & 0x0FFF);
    int page = (offset >> 10) & 3;
    uint8_t reg = mapper19ChrRegs[8 + page];
    uint16_t low = (uint16_t)(offset & 0x03FF);
    if (reg >= 0xE0) {
        if (ppu != 0) {
            *value = ppu->readCiram((uint16_t)((reg & 0x01) * 0x0400 + low));
        } else {
            *value = 0;
        }
        return true;
    }
    const uint8_t *base = 0;
    int size = 0;
    if (chrRamEnabled) {
        if (!chrRam.empty()) {
            base = &chrRam[0];
            size = (int)chrRam.size();
        }
    } else if (!chrRom.empty()) {
        base = &chrRom[0];
        size = (int)chrRom.size();
    }
    int bankCount = size / CHR_WINDOW_SIZE;
    if (base == 0 || bankCount <= 0) {
        *value = 0;
        return true;
    }
    int bank = maskBank(reg, bankCount);
    size_t index = (size_t)bank * CHR_WINDOW_SIZE + low;
    *value = index < (size_t)size ? base[index] : 0;
    return true;
}

bool CartridgeNes::writeMapper19Nametable(uint16_t address, uint8_t value) {
    uint16_t offset = (uint16_t)(address & 0x0FFF);
    int page = (offset >> 10) & 3;
    uint8_t reg = mapper19ChrRegs[8 + page];
    uint16_t low = (uint16_t)(offset & 0x03FF);
    if (reg >= 0xE0) {
        if (ppu != 0) {
            ppu->writeCiram((uint16_t)((reg & 0x01) * 0x0400 + low), value);
        }
        return true;
    }
    if (chrRamEnabled && !chrRam.empty()) {
        int bankCount = (int)(chrRam.size() / CHR_WINDOW_SIZE);
        if (bankCount <= 0) {
            return true;
        }
        int bank = maskBank(reg, bankCount);
        size_t index = (size_t)bank * CHR_WINDOW_SIZE + low;
        if (index < chrRam.size()) {
            chrRam[index] = value;
        }
    }
    return true;
}

void CartridgeNes::initializeMapper() {
    prgBank16 = 0;
    chrBank8 = 0;
    axromLatch = 0;
    mmc1Shift = 0;
    mmc1ShiftCount = 0;
    mmc1Control = 0x0C;
    mmc1ChrBank0 = 0;
    mmc1ChrBank1 = 0;
    mmc1PrgBank = 0;
    mmc3Select = 0;
    memset(mmc3Regs, 0, sizeof(mmc3Regs));
    mmc3IrqEnabled = false;
    mmc3IrqPending = false;
    mmc3IrqReload = false;
    mmc3IrqLatch = 0;
    mmc3IrqCounter = 0;
    mmc3A12High = false;
    mmc3A12LowAt = 0;
    mmc3PrgRamEnabled = true;
    mmc3PrgRamWriteProtect = false;
    irqLine = false;
    resetMmc5State();
    resetMapper19State();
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
    case 4:
        mapMmc3Banks();
        break;
    case 5:
        mapMmc5Banks();
        break;
    case 19:
        mapMapper19Banks();
        break;
    case 7:
        mapAxromBanks();
        break;
    case 71:
        mapMapper71Banks();
        break;
    default:
        mapNromBanks();
        break;
    }
}

void CartridgeNes::mapperWrite(uint16_t address, uint8_t value, bool consecutive) {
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
    case 4:
        if (address < 0xA000) {
            if ((address & 1) == 0) {
                mmc3Select = value;
                mapMmc3Banks();
            } else {
                mmc3Regs[mmc3Select & 7] = value;
                mapMmc3Banks();
            }
        } else if (address < 0xC000) {
            if ((address & 1) == 0) {
                mirroring = ((value & 1) != 0) ? PPU_MIRROR_VERTICAL
                                               : PPU_MIRROR_HORIZONTAL;
                updateMirroring();
            } else {
                mmc3PrgRamEnabled = (value & 0x80) != 0;
                mmc3PrgRamWriteProtect = (value & 0x40) != 0;
                mapMmc3PrgRam();
            }
        } else if (address < 0xE000) {
            if ((address & 1) == 0) {
                mmc3IrqLatch = value;
            } else {
                mmc3IrqCounter = 0;
                mmc3IrqReload = true;
            }
        } else {
            if ((address & 1) == 0) {
                mmc3IrqEnabled = false;
                mmc3IrqPending = false;
                updateIrqLine();
            } else {
                mmc3IrqEnabled = true;
                updateIrqLine();
            }
        }
        break;
    case 5:
        writeMmc5Register(address, value);
        break;
    case 19:
        writeMapper19Register(address, value);
        break;
    case 7:
        axromLatch = value;
        mapAxromBanks();
        break;
    case 71:
        if (address >= 0x9000 && address < 0xA000) {
            mirroring = ((value & 0x10) != 0) ? PPU_MIRROR_SINGLE_UPPER
                                               : PPU_MIRROR_SINGLE_LOWER;
            updateMirroring();
        } else if (address >= 0xC000) {
            prgBank16 = value & 0x0F;
            mapMapper71Banks();
        }
        break;
    default:
        break;
    }
}

uint8_t CartridgeNes::read(uint16_t address) {
    return readWithOpenBus(address, 0);
}

uint8_t CartridgeNes::readWithOpenBus(uint16_t address, uint8_t openBus) {
    if (!loaded) {
        return openBus;
    }
    if (mapper == 5 && address >= 0x5000 && address < 0x6000) {
        return readMmc5Register(address, openBus);
    }
    if (mapper == 19 && address >= 0x4800 && address < 0x6000) {
        return readMapper19Register(address, openBus);
    }
    if (address < PRG_BASE) {
        return openBus;
    }
    int window = (int)((address - PRG_BASE) >> 13);
    if (window < 0 || window >= PRG_WINDOW_COUNT) {
        return openBus;
    }
    const uint8_t *ptr = prgWindows[window].readPtr;
    if (ptr == 0) {
        return openBus;
    }
    uint8_t value = ptr[(address - PRG_BASE) & 0x1FFF];
    if (mapper == 5 && mmc5PcmMode != 0 && address >= 0x8000 && address < 0xC000) {
        if (value == 0) {
            mmc5PcmIrqTrip = true;
        } else {
            mmc5PcmIrqTrip = false;
            mmc5PcmValue = value;
        }
        updateIrqLine();
    }
    return value;
}

void CartridgeNes::write(uint16_t address, uint8_t value) {
    if (!loaded) {
        return;
    }
    if (address >= 0x4020 && address < PRG_BASE) {
        if (mapper == 5) {
            writeMmc5Register(address, value);
        } else if (mapper == 19) {
            writeMapper19Register(address, value);
        }
        return;
    }
    if (address < PRG_BASE) {
        return;
    }
    if (mapper == 19 && address < 0x8000) {
        if (mapper19PrgRamWritable(address) &&
            (size_t)(address - 0x6000) < prgRam.size()) {
            prgRam[address - 0x6000] = value;
        }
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
        if (mapper == 5) {
            int window = (int)((address - PRG_BASE) >> 13);
            if (window >= 0 && window < PRG_WINDOW_COUNT) {
                uint8_t *ptr = prgWindows[window].writePtr;
                if (ptr != 0) {
                    ptr[(address - PRG_BASE) & 0x1FFF] = value;
                }
            }
            return;
        }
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

uint8_t CartridgeNes::readChr(uint16_t address) const {
    uint8_t openBus = (uint8_t)(address & 0xFF);
    if (!loaded) {
        return openBus;
    }
    int window = (int)((address & 0x1FFF) >> 10);
    if (mapper == 19) {
        uint8_t reg = mapper19ChrRegs[window];
        bool chrModeSet = (window < 4) ? ((mapper19ChrMode & 0x40) != 0)
                                       : ((mapper19ChrMode & 0x80) != 0);
        if (reg >= 0xE0 && !chrModeSet) {
            if (ppu != 0) {
                return ppu->readCiram((uint16_t)((reg & 0x01) * 0x0400 + (address & 0x03FF)));
            }
            return openBus;
        }
    }
    const uint8_t *ptr = chrWindows[window].readPtr;
    if (ptr == 0) {
        return openBus;
    }
    return ptr[address & 0x03FF];
}

void CartridgeNes::writeChr(uint16_t address, uint8_t value) {
    if (!loaded) {
        return;
    }
    int window = (int)((address & 0x1FFF) >> 10);
    if (mapper == 19) {
        uint8_t reg = mapper19ChrRegs[window];
        bool chrModeSet = (window < 4) ? ((mapper19ChrMode & 0x40) != 0)
                                       : ((mapper19ChrMode & 0x80) != 0);
        if (reg >= 0xE0 && !chrModeSet) {
            if (ppu != 0) {
                ppu->writeCiram((uint16_t)((reg & 0x01) * 0x0400 + (address & 0x03FF)), value);
            }
            return;
        }
    }
    uint8_t *ptr = chrWindows[window].writePtr;
    if (ptr != 0) {
        ptr[address & 0x03FF] = value;
    }
}
