#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include "bus.hpp"
#include "ppu_bus.hpp"
#include "ppu_nes.hpp"

class Cartridge;

class Cpu6502;

class CartridgePpuPort : public PpuBus {
public:
    CartridgePpuPort();
    void setCartridge(Cartridge *newCartridge);
    uint8_t read(uint16_t address);
    void write(uint16_t address, uint8_t value);
    void observeAddress(uint16_t address);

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
    void setPpu(PpuNes *newPpu);
    void setCpu(Cpu6502 *newCpu);
    void setIrqCallback(void (*callback)(void *, bool), void *context);

    uint8_t read(uint16_t address);
    void write(uint16_t address, uint8_t value);
    void observePpuAddress(uint16_t address);

    uint8_t readChr(uint16_t address) const;
    void writeChr(uint16_t address, uint8_t value);

private:
    enum {
        PRG_BASE = 0x6000,
        PRG_WINDOW_SIZE = 0x2000,
        PRG_WINDOW_COUNT = 5,
        CHR_WINDOW_SIZE = 0x0400,
        CHR_WINDOW_COUNT = 8
    };

    struct BankWindow {
        const uint8_t *readPtr;
        uint8_t *writePtr;
    };

    std::vector<uint8_t> prgRom;
    std::vector<uint8_t> chrRom;
    std::vector<uint8_t> prgRam;
    std::vector<uint8_t> chrRam;
    BankWindow prgWindows[PRG_WINDOW_COUNT];
    BankWindow chrWindows[CHR_WINDOW_COUNT];
    CartridgePpuPort ppuPort;
    bool loaded;
    bool chrRamEnabled;
    bool prgRamPresent;
    int mapper;
    PpuMirroring mirroring;
    std::string error;
    PpuNes *ppu;
    Cpu6502 *cpu;

    int prgBank16;
    int chrBank8;
    uint8_t axromLatch;

    uint8_t mmc1Shift;
    int mmc1ShiftCount;
    uint8_t mmc1Control;
    uint8_t mmc1ChrBank0;
    uint8_t mmc1ChrBank1;
    uint8_t mmc1PrgBank;
    bool lastWriteValid;
    uint64_t lastWriteCycle;

    uint8_t mmc3Select;
    uint8_t mmc3Regs[8];
    bool mmc3IrqEnabled;
    bool mmc3IrqPending;
    bool mmc3IrqReload;
    uint8_t mmc3IrqLatch;
    uint8_t mmc3IrqCounter;
    bool mmc3A12High;
    uint64_t mmc3A12LowAt;
    bool mmc3PrgRamEnabled;
    bool mmc3PrgRamWriteProtect;
    bool irqLine;
    void (*irqCallback)(void *, bool);
    void *irqContext;

    void clearState();
    void clearBanks();
    bool parseHeader(const uint8_t *data, size_t size);
    void setPrgWindow(int window, const uint8_t *readPtr, uint8_t *writePtr);
    void setChrWindow(int window, const uint8_t *readPtr, uint8_t *writePtr);
    void mapNromBanks();
    void mapPrgRam();
    void mapChrWindowsForBank(int bank8);
    void updateMirroring();
    void initializeMapper();
    void mapperWrite(uint16_t address, uint8_t value, bool consecutive);
    void mapUxromBanks();
    void mapCnromBanks();
    void mapAxromBanks();
    void mapMmc1Banks();
    void mapMmc1Chr();
    void resetMmc1Shift();
    void applyMmc1Control();
    void mapMmc3Banks();
    void mapMmc3Chr();
    void mapMmc3Prg();
    void mapMmc3PrgRam();
    void clockMmc3Irq();
    void updateIrqLine();
    uint64_t currentPpuDot() const;
};
