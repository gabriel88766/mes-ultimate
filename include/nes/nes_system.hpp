#pragma once

#include <cstdint>

#include "apu_nes.hpp"
#include "cartridge_nes.hpp"
#include "cpu6502.hpp"
#include "emulator.hpp"
#include "masterclock.hpp"
#include "nes_bus.hpp"
#include "oam_dma.hpp"
#include "ppu_nes.hpp"

class NesSystem : public Emulator {
public:
    NesSystem();
    bool loadRom(const char *path);
    void reset();
    const char *getError() const;
    int getWidth() const;
    int getHeight() const;
    void setSampleRate(int rate);
    int readSamples(int16_t *out, int maxSamples);
    bool usesMasterClock() const;
    int64_t getMasterClockRate() const;
    int64_t getFrameMasterCycles() const;
    void clockMasterCycle();
    bool isFrameReady() const;
    void clearFrameReady();
    void renderFrame(uint8_t *pixels, int stride) const;
    void setButton(EmulatorButton button, bool pressed);
    void releaseInput();
    bool isPal() const;
    void setPal(bool pal);

private:
    CartridgeNes cartridge;
    NesBus bus;
    Cpu6502 cpu;
    PpuNes ppu;
    OamDma dma;
    ApuNes apu;
    MasterClock clock;
    uint8_t buttons;
    bool pal;
    bool apuIrq;
    bool cartridgeIrq;
    int64_t masterClockRate;
    int64_t frameMasterCycles;

    void applyRegion();
};
