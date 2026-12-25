#pragma once

#include <cstdint>

enum EmulatorButton {
    EMU_BUTTON_A = 0,
    EMU_BUTTON_B,
    EMU_BUTTON_SELECT,
    EMU_BUTTON_START,
    EMU_BUTTON_UP,
    EMU_BUTTON_DOWN,
    EMU_BUTTON_LEFT,
    EMU_BUTTON_RIGHT
};

class Emulator {
public:
    virtual ~Emulator() {}
    virtual bool loadRom(const char *path) = 0;
    virtual void reset() = 0;
    virtual const char *getError() const = 0;
    virtual int getWidth() const = 0;
    virtual int getHeight() const = 0;
    virtual void setSampleRate(int rate) = 0;
    virtual int readSamples(int16_t *out, int maxSamples) = 0;
    virtual bool usesMasterClock() const = 0;
    virtual int64_t getMasterClockRate() const = 0;
    virtual int64_t getFrameMasterCycles() const = 0;
    virtual void clockMasterCycle() = 0;
    virtual bool isFrameReady() const = 0;
    virtual void clearFrameReady() = 0;
    virtual bool runFrame() { return false; }
    virtual void renderFrame(uint8_t *pixels, int stride) const = 0;
    virtual void setButton(EmulatorButton button, bool pressed) = 0;
    virtual void releaseInput() = 0;
    virtual bool isPal() const = 0;
    virtual void setPal(bool pal) = 0;
};
