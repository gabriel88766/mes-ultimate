#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include "bus.hpp"
#include "cartridge.hpp"
#include "ppu_bus.hpp"
#include "ppu_nes.hpp"
#include "hardware.hpp"

class CartridgeNes;

class Cpu6502;

class CartridgePpuPort : public PpuBus {
public:
    CartridgePpuPort();
    void setCartridge(CartridgeNes *newCartridge);
    uint8_t read(uint16_t address);
    uint8_t readWithOpenBus(uint16_t address, uint8_t openBus);
    void write(uint16_t address, uint8_t value);
    void observeAddress(uint16_t address);
    void setAccessType(PpuAccessType type);
    bool readNametable(uint16_t address, uint8_t *value);
    bool writeNametable(uint16_t address, uint8_t value);
private:
    CartridgeNes *cartridge;
};

class CartridgeNes : public Cartridge, public Bus, public Hardware {
public:
    CartridgeNes();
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
    uint8_t readWithOpenBus(uint16_t address, uint8_t openBus);
    void write(uint16_t address, uint8_t value);
    void observePpuAddress(uint16_t address);
    void setAccessType(PpuAccessType type);
    bool readNametable(uint16_t address, uint8_t *value);
    bool writeNametable(uint16_t address, uint8_t value);
    float getExpansionAudioMix() const;

    uint8_t readChr(uint16_t address) const;
    void writeChr(uint16_t address, uint8_t value);

protected:
    void leadingEdge();
    void fallingEdge();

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
    void mapMapper71Banks();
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

    struct Mmc5Pulse {
        bool lengthEnabled;
        bool halt;
        bool constantVolume;
        int volume;
        int envelopeDivider;
        int envelopeDecay;
        bool envelopeStart;
        int duty;
        int timerValue;
        int timer;
        int sequence;
        int length;
    };

    PpuAccessType ppuAccessType;
    uint8_t mmc5PrgMode;
    uint8_t mmc5ChrMode;
    uint8_t mmc5PrgRamProtect1;
    uint8_t mmc5PrgRamProtect2;
    uint8_t mmc5ExRamMode;
    bool mmc5ExRamWritten;
    uint8_t mmc5NametableMap;
    uint8_t mmc5FillTile;
    uint8_t mmc5FillAttr;
    uint8_t mmc5PrgRegs[5];
    uint16_t mmc5ChrRegs[12];
    uint8_t mmc5ChrUpper;
    int mmc5LastChrSet;
    uint8_t mmc5ExRam[1024];
    uint8_t mmc5SplitMode;
    uint8_t mmc5SplitScroll;
    uint8_t mmc5SplitBank;
    uint8_t mmc5IrqCompare;
    bool mmc5IrqEnabled;
    bool mmc5IrqPending;
    bool mmc5InFrame;
    int mmc5ScanlineCounter;
    int mmc5LastScanline;
    uint8_t mmc5Multiplicand;
    uint8_t mmc5Multiplier;
    uint16_t mmc5Product;
    uint8_t mmc5CurrentExtAttr;
    bool mmc5CurrentSplit;
    int mmc5CurrentSplitRow;
    int mmc5CurrentSplitColumn;
    uint8_t mmc5PcmMode;
    bool mmc5PcmIrqEnable;
    bool mmc5PcmIrqTrip;
    uint8_t mmc5PcmValue;
    Mmc5Pulse mmc5Pulses[2];
    uint32_t mmc5AudioCounter;

    uint8_t mapper19PrgBanks[3];
    uint8_t mapper19ChrRegs[12];
    uint8_t mapper19ChrMode;
    uint8_t mapper19WriteProtect;
    uint16_t mapper19IrqCounter;
    bool mapper19IrqEnabled;
    bool mapper19IrqPending;
    uint8_t mapper19SoundRam[128];
    uint8_t mapper19SoundAddress;
    bool mapper19SoundAutoInc;
    bool mapper19SoundRunning;
    uint8_t mapper19SoundCycleCounter;
    uint8_t mapper19SoundChannelIndex;
    int mapper19ChannelOutput[8];

    void resetMmc5State();
    void mapMmc5Banks();
    void mapMmc5PrgRam();
    void mapMmc5Prg();
    void mapMmc5ChrForAccess();
    void writeMmc5Pulse(int channel, int reg, uint8_t value);
    void clockMmc5Audio();
    void updateMmc5Scanline();
    uint8_t readMmc5Register(uint16_t address, uint8_t openBus);
    void writeMmc5Register(uint16_t address, uint8_t value);
    bool readMmc5Nametable(uint16_t address, uint8_t *value);
    bool writeMmc5Nametable(uint16_t address, uint8_t value);

    void resetMapper19State();
    void mapMapper19Banks();
    void mapMapper19Prg();
    void mapMapper19PrgRam();
    void mapMapper19Chr();
    uint8_t readMapper19Register(uint16_t address, uint8_t openBus);
    void writeMapper19Register(uint16_t address, uint8_t value);
    uint8_t readMapper19DataPort();
    void writeMapper19DataPort(uint8_t value);
    bool mapper19PrgRamWritable(uint16_t address) const;
    void clockMapper19();
    void updateMapper19Channel();
    bool readMapper19Nametable(uint16_t address, uint8_t *value);
    bool writeMapper19Nametable(uint16_t address, uint8_t value);
};
