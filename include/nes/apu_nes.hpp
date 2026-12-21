#pragma once

#include <cstdint>
#include "hardware.hpp"

class ApuNes : public Hardware {
public:
    ApuNes();
    void setPal(bool value);
    void reset();
    bool isPal() const;
    void setIrqCallback(void (*callback)(void *, bool), void *context);
    void setSampleRate(int rate);
    int getSampleRate() const;
    uint8_t readRegister(uint16_t address);
    void writeRegister(uint16_t address, uint8_t value);
    int readSamples(int16_t *out, int maxSamples);
    bool takeDmcDmaRequest(bool *isLoad = 0);
    void completeDmcFetch(uint8_t value);
    float getMixerOutput() const;
    bool getFrameIrq() const;
    int getLengthCounter(int channel) const;
    int getDmcDac() const;
    bool getDmcIrq() const;
    void setExpansionAudioCallback(float (*callback)(void *), void *context);
    static float pulseMixValue(int value);
    static float tndMixValue(int value);
    uint16_t getDmcAddress() const;
    int getDmcBytesRemaining() const;
    int getNoisePeriod() const;
    int getDmcPeriod() const;
    int getFrameCycle() const;

protected:
    void leadingEdge();
    void fallingEdge();

private:
    struct Envelope {
        bool start;
        bool loop;
        bool constantVolume;
        int volumeParam;
        int divider;
        int decayLevel;
        void reset();
        void write(uint8_t value);
        void clock();
        int output() const;
    };

    struct LengthCounter {
        bool enabled;
        int counter;
        void reset();
        void setEnabled(bool value);
        void load(int index);
        void clock(bool halt);
    };

    struct Sweep {
        bool pulse1;
        bool enabled;
        bool negate;
        int period;
        int shift;
        int counter;
        bool reload;
        void reset(bool firstPulse);
        void write(uint8_t value);
        int target(int currentPeriod) const;
        bool muted(int currentPeriod) const;
        void clock(int *currentPeriod);
    };

    struct Pulse {
        Envelope envelope;
        LengthCounter length;
        Sweep sweep;
        int duty;
        int period;
        int timer;
        int sequence;
        void reset(bool firstPulse);
        void writeRegister(int reg, uint8_t value);
        void clockTimer();
        void clockSweep();
        int output() const;
        bool silenced() const;
    };

    struct Triangle {
        LengthCounter length;
        int period;
        int timer;
        int sequence;
        int linearCounter;
        int linearReload;
        bool linearControl;
        bool linearReloadFlag;
        void reset();
        void writeRegister(int reg, uint8_t value);
        void clockTimer();
        void clockLinear();
        int output() const;
    };

    struct Noise {
        Envelope envelope;
        LengthCounter length;
        int period;
        int periodIndex;
        int timer;
        int shiftRegister;
        bool mode;
        void reset(bool pal);
        void writeRegister(int reg, uint8_t value, bool pal);
        void clockTimer();
        int output() const;
    };

    struct Dmc {
        bool irqEnabled;
        bool loop;
        bool irqFlag;
        int period;
        int periodIndex;
        int timer;
        int dac;
        int shiftRegister;
        int bitsRemaining;
        bool silence;
        bool bufferFull;
        uint8_t buffer;
        uint8_t addressReload;
        uint8_t lengthReload;
        uint16_t currentAddress;
        int bytesRemaining;
        bool dmaRequested;
        bool dmaScheduled;
        bool dmaRequestIsLoad;
        void reset(bool pal);
        void writeRegister(int reg, uint8_t value, bool pal);
        void start();
        void stop();
        void restart(bool isLoad);
        void clockTimer();
        void clockOutput();
        void fillBuffer(uint8_t value);
        void requestDmaIfNeeded(bool isLoad);
        int output() const;
    };

    Pulse pulse1;
    Pulse pulse2;
    Triangle triangle;
    Noise noise;
    Dmc dmc;
    bool fiveStep;
    bool irqInhibit;
    bool frameIrq;
    int frameCycle;
    int frameQuarter1;
    int frameHalf1;
    int frameQuarter2;
    int frameHalf2;
    int frameFiveStepCycle;
    int frameFourStepWrap;
    int frameFiveStepWrap;
    bool pal;
    int cpuClockRate;
    int frameResetDelay;
    bool frameResetPending;
    uint8_t frameResetValue;
    uint64_t cpuCycle;
    int sampleRate;
    int16_t sampleRing[32768];
    int sampleReadIndex;
    int sampleWriteIndex;
    int sampleCount;
    double sampleAccumulator;
    double mixSum;
    int mixCount;
    float (*expansionAudioCallback)(void *);
    void *expansionAudioContext;
    float highPassState;
    float lowPassState;
    float previousMix;
    float highPassAlpha;
    float lowPassAlpha;
    void (*irqCallback)(void *, bool);
    void *irqContext;
    bool irqLine;

    void updateIrq();
    void applyRegion();
    void clockQuarterFrame();
    void clockHalfFrame();
    void applyFrameReset(uint8_t value);
    void pushSample(float value);
    void updateFilters();
};

static const int APU_PULSE1 = 0;
static const int APU_PULSE2 = 1;
static const int APU_TRIANGLE = 2;
static const int APU_NOISE = 3;
