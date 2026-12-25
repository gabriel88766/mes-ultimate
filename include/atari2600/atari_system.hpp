#pragma once

#include <cstddef>
#include <cstdint>

#include "atari_bus.hpp"
#include "cartridge_atari.hpp"
#include "cpu6507.hpp"
#include "emulator.hpp"
#include "masterclock.hpp"
#include "riot6532.hpp"
#include "tia.hpp"

class AtariSystem : public Emulator {
public:
    AtariSystem();
    bool loadRom(const char *path);
    void reset();
    bool loadData(const uint8_t *data, size_t size);
    bool loadDataWithMapper(const uint8_t *data, size_t size, int mapper);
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

    Cpu6507 &getCpu();
    Tia &getTia();
    Riot6532 &getRiot();
    uint8_t peek(uint16_t address);
    void stepCpu();
    void stepTia();
    void stepScanline();
    void stepFrame();

private:
    CartridgeAtari cartridge;
    AtariBus bus;
    Cpu6507 cpu;
    Tia tia;
    Riot6532 riot;
    MasterClock clock;
    uint8_t portAInput;
    uint8_t portBInput;
    bool pal;
    int64_t masterClockRate;
    int64_t frameMasterCycles;

    void applyRegion();
    void resetSystem();
};
