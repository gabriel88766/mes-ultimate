#include "apu_nes.hpp"

#include <cmath>
#include <cstring>

static const int CPU_CLOCK_RATE_NTSC = 1789773;
static const int CPU_CLOCK_RATE_PAL = 1662607;

static const int LENGTH_TABLE[32] = {
    10, 254, 20, 2, 40, 4, 80, 6, 160, 8, 60, 10, 14, 12, 26, 14,
    12, 16, 24, 18, 48, 20, 96, 22, 192, 24, 72, 26, 16, 28, 32, 30
};

static const int NOISE_PERIOD_TABLE_NTSC[16] = {
    4, 8, 16, 32, 64, 96, 128, 160, 202, 254, 380, 508, 762, 1016, 2034, 4068
};

static const int NOISE_PERIOD_TABLE_PAL[16] = {
    4, 8, 14, 30, 60, 88, 118, 148, 188, 236, 354, 472, 708, 944, 1890, 3778
};

static const int DMC_PERIOD_TABLE_NTSC[16] = {
    428, 380, 340, 320, 286, 254, 226, 214, 190, 160, 142, 128, 106, 84, 72, 54
};

static const int DMC_PERIOD_TABLE_PAL[16] = {
    398, 354, 316, 298, 276, 236, 210, 198, 176, 148, 132, 118, 98, 78, 66, 50
};

static const int *noisePeriodTable(bool pal) {
    return pal ? NOISE_PERIOD_TABLE_PAL : NOISE_PERIOD_TABLE_NTSC;
}

static const int *dmcPeriodTable(bool pal) {
    return pal ? DMC_PERIOD_TABLE_PAL : DMC_PERIOD_TABLE_NTSC;
}

static const uint8_t DUTY_TABLE[4][8] = {
    {0, 1, 0, 0, 0, 0, 0, 0},
    {0, 1, 1, 0, 0, 0, 0, 0},
    {0, 1, 1, 1, 1, 0, 0, 0},
    {1, 0, 0, 1, 1, 1, 1, 1}
};

static const uint8_t TRIANGLE_TABLE[32] = {
    15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0,
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15
};

static float pulseMixTable[31];
static float tndMixTable[203];
static bool mixTablesReady = false;

static void ensureMixTables() {
    if (mixTablesReady) {
        return;
    }
    pulseMixTable[0] = 0.0f;
    for (int i = 1; i < 31; i++) {
        pulseMixTable[i] = (float)(95.52 / (8128.0 / i + 100.0));
    }
    tndMixTable[0] = 0.0f;
    for (int i = 1; i < 203; i++) {
        tndMixTable[i] = (float)(163.67 / (24329.0 / i + 100.0));
    }
    mixTablesReady = true;
}

static int clamp16(int value) {
    if (value < -32768) {
        return -32768;
    }
    if (value > 32767) {
        return 32767;
    }
    return value;
}

void ApuNes::Envelope::reset() {
    start = false;
    loop = false;
    constantVolume = false;
    volumeParam = 0;
    divider = 0;
    decayLevel = 0;
}

void ApuNes::Envelope::write(uint8_t value) {
    loop = (value & 0x20) != 0;
    constantVolume = (value & 0x10) != 0;
    volumeParam = value & 0x0F;
}

void ApuNes::Envelope::clock() {
    if (start) {
        start = false;
        decayLevel = 15;
        divider = volumeParam;
        return;
    }
    if (divider == 0) {
        divider = volumeParam;
        if (decayLevel > 0) {
            decayLevel--;
        } else if (loop) {
            decayLevel = 15;
        }
    } else {
        divider--;
    }
}

int ApuNes::Envelope::output() const {
    if (constantVolume) {
        return volumeParam;
    }
    return decayLevel;
}

void ApuNes::LengthCounter::reset() {
    enabled = false;
    counter = 0;
}

void ApuNes::LengthCounter::setEnabled(bool value) {
    enabled = value;
    if (!enabled) {
        counter = 0;
    }
}

void ApuNes::LengthCounter::load(int index) {
    if (enabled && index >= 0 && index < 32) {
        counter = LENGTH_TABLE[index];
    }
}

void ApuNes::LengthCounter::clock(bool halt) {
    if (!halt && counter > 0) {
        counter--;
    }
}

void ApuNes::Sweep::reset(bool firstPulse) {
    pulse1 = firstPulse;
    enabled = false;
    negate = false;
    period = 0;
    shift = 0;
    counter = 0;
    reload = false;
}

void ApuNes::Sweep::write(uint8_t value) {
    enabled = (value & 0x80) != 0;
    period = (value >> 4) & 0x07;
    negate = (value & 0x08) != 0;
    shift = value & 0x07;
    reload = true;
}

int ApuNes::Sweep::target(int currentPeriod) const {
    int delta = currentPeriod >> shift;
    if (negate) {
        delta = -delta - (pulse1 ? 1 : 0);
    }
    int result = currentPeriod + delta;
    if (result < 0) {
        result = 0;
    }
    return result;
}

bool ApuNes::Sweep::muted(int currentPeriod) const {
    return target(currentPeriod) > 0x07FF;
}

void ApuNes::Sweep::clock(int *currentPeriod) {
    if (counter == 0) {
        if (enabled && shift > 0 && target(*currentPeriod) <= 0x07FF) {
            *currentPeriod = target(*currentPeriod);
        }
    }
    if (counter == 0 || reload) {
        counter = period;
        reload = false;
    } else {
        counter--;
    }
}

void ApuNes::Pulse::reset(bool firstPulse) {
    envelope.reset();
    length.reset();
    sweep.reset(firstPulse);
    duty = 0;
    period = 0;
    timer = 1;
    sequence = 0;
}

void ApuNes::Pulse::writeRegister(int reg, uint8_t value) {
    switch (reg) {
    case 0:
        duty = (value >> 6) & 0x03;
        envelope.write(value);
        break;
    case 1:
        sweep.write(value);
        break;
    case 2:
        period = (period & 0x0700) | value;
        break;
    case 3:
        length.load((value >> 3) & 0x1F);
        period = (period & 0x00FF) | ((value & 0x07) << 8);
        sequence = 0;
        envelope.start = true;
        break;
    default:
        break;
    }
}

void ApuNes::Pulse::clockTimer() {
    if (timer > 0) {
        timer--;
    }
    if (timer == 0) {
        timer = period + 1;
        sequence = (sequence + 1) & 0x07;
    }
}

void ApuNes::Pulse::clockSweep() {
    sweep.clock(&period);
}

bool ApuNes::Pulse::silenced() const {
    if (length.counter == 0) {
        return true;
    }
    if (period < 8) {
        return true;
    }
    return sweep.muted(period);
}

int ApuNes::Pulse::output() const {
    if (silenced()) {
        return 0;
    }
    if (DUTY_TABLE[duty & 0x03][sequence & 0x07] == 0) {
        return 0;
    }
    return envelope.output();
}

void ApuNes::Triangle::reset() {
    length.reset();
    period = 0;
    timer = 1;
    sequence = 0;
    linearCounter = 0;
    linearReload = 0;
    linearControl = false;
    linearReloadFlag = false;
}

void ApuNes::Triangle::writeRegister(int reg, uint8_t value) {
    switch (reg) {
    case 0:
        linearControl = (value & 0x80) != 0;
        linearReload = value & 0x7F;
        break;
    case 2:
        period = (period & 0x0700) | value;
        break;
    case 3:
        length.load((value >> 3) & 0x1F);
        period = (period & 0x00FF) | ((value & 0x07) << 8);
        linearReloadFlag = true;
        break;
    default:
        break;
    }
}

void ApuNes::Triangle::clockTimer() {
    if (timer > 0) {
        timer--;
    }
    if (timer == 0) {
        timer = period + 1;
        if (length.counter > 0 && linearCounter > 0) {
            sequence = (sequence + 1) & 0x1F;
        }
    }
}

void ApuNes::Triangle::clockLinear() {
    if (linearReloadFlag) {
        linearCounter = linearReload;
    } else if (linearCounter > 0) {
        linearCounter--;
    }
    if (!linearControl) {
        linearReloadFlag = false;
    }
}

int ApuNes::Triangle::output() const {
    return TRIANGLE_TABLE[sequence & 0x1F];
}

void ApuNes::Noise::reset(bool pal) {
    envelope.reset();
    length.reset();
    periodIndex = 0;
    period = noisePeriodTable(pal)[0];
    timer = period;
    shiftRegister = 1;
    mode = false;
}

void ApuNes::Noise::writeRegister(int reg, uint8_t value, bool pal) {
    switch (reg) {
    case 0:
        envelope.write(value);
        break;
    case 2:
        mode = (value & 0x80) != 0;
        periodIndex = value & 0x0F;
        period = noisePeriodTable(pal)[periodIndex];
        break;
    case 3:
        length.load((value >> 3) & 0x1F);
        envelope.start = true;
        break;
    default:
        break;
    }
}

void ApuNes::Noise::clockTimer() {
    if (timer > 0) {
        timer--;
    }
    if (timer == 0) {
        timer = period;
        int feedbackBit = (mode ? 6 : 1);
        int feedback = (shiftRegister & 1) ^ ((shiftRegister >> feedbackBit) & 1);
        shiftRegister = (shiftRegister >> 1) | (feedback << 14);
        shiftRegister &= 0x7FFF;
    }
}

int ApuNes::Noise::output() const {
    if (length.counter == 0) {
        return 0;
    }
    if ((shiftRegister & 1) != 0) {
        return 0;
    }
    return envelope.output();
}

void ApuNes::Dmc::reset(bool pal) {
    irqEnabled = false;
    loop = false;
    irqFlag = false;
    periodIndex = 0;
    period = dmcPeriodTable(pal)[0];
    timer = period;
    dac = 0;
    shiftRegister = 0;
    bitsRemaining = 8;
    silence = true;
    bufferFull = false;
    buffer = 0;
    addressReload = 0;
    lengthReload = 0;
    currentAddress = 0xC000;
    bytesRemaining = 0;
    dmaRequested = false;
    dmaScheduled = false;
    dmaRequestIsLoad = false;
}

void ApuNes::Dmc::writeRegister(int reg, uint8_t value, bool pal) {
    switch (reg) {
    case 0:
        irqEnabled = (value & 0x80) != 0;
        loop = (value & 0x40) != 0;
        periodIndex = value & 0x0F;
        period = dmcPeriodTable(pal)[periodIndex];
        if (!irqEnabled) {
            irqFlag = false;
        }
        break;
    case 1:
        dac = value & 0x7F;
        break;
    case 2:
        addressReload = value;
        break;
    case 3:
        lengthReload = value;
        break;
    default:
        break;
    }
}

void ApuNes::Dmc::restart(bool isLoad) {
    currentAddress = (uint16_t)(0xC000 + (int)addressReload * 64);
    bytesRemaining = (int)lengthReload * 16 + 1;
    requestDmaIfNeeded(isLoad);
}

void ApuNes::Dmc::start() {
    if (bytesRemaining == 0) {
        restart(true);
    }
}

void ApuNes::Dmc::stop() {
    bytesRemaining = 0;
    dmaRequested = false;
    dmaScheduled = false;
}

void ApuNes::Dmc::requestDmaIfNeeded(bool isLoad) {
    if (!bufferFull && bytesRemaining > 0 && !dmaRequested && !dmaScheduled) {
        dmaRequested = true;
        dmaRequestIsLoad = isLoad;
    }
}

void ApuNes::Dmc::fillBuffer(uint8_t value) {
    buffer = value;
    bufferFull = true;
    dmaScheduled = false;
    currentAddress++;
    if (currentAddress == 0) {
        currentAddress = 0x8000;
    }
    if (bytesRemaining > 0) {
        bytesRemaining--;
    }
    if (bytesRemaining == 0) {
        if (loop) {
            restart(false);
        } else if (irqEnabled) {
            irqFlag = true;
        }
    }
}

void ApuNes::Dmc::clockOutput() {
    if (!silence) {
        if ((shiftRegister & 1) != 0) {
            if (dac < 126) {
                dac += 2;
            }
        } else {
            if (dac > 1) {
                dac -= 2;
            }
        }
        shiftRegister >>= 1;
    }
    bitsRemaining--;
    if (bitsRemaining == 0) {
        if (bufferFull) {
            shiftRegister = buffer;
            bufferFull = false;
            silence = false;
            requestDmaIfNeeded(false);
        } else {
            silence = true;
        }
        bitsRemaining = 8;
    }
}

void ApuNes::Dmc::clockTimer() {
    if (timer > 0) {
        timer--;
    }
    if (timer == 0) {
        timer = period;
        clockOutput();
    }
}

int ApuNes::Dmc::output() const {
    return dac;
}

ApuNes::ApuNes() {
    ensureMixTables();
    pal = false;
    pulse1.reset(true);
    pulse2.reset(false);
    triangle.reset();
    noise.reset(pal);
    dmc.reset(pal);
    fiveStep = false;
    irqInhibit = false;
    frameIrq = false;
    frameCycle = 0;
    frameResetDelay = 0;
    frameResetPending = false;
    frameResetValue = 0;
    cpuCycle = 0;
    sampleRate = 48000;
    sampleReadIndex = 0;
    sampleWriteIndex = 0;
    sampleCount = 0;
    sampleAccumulator = 0.0;
    mixSum = 0.0;
    mixCount = 0;
    highPassState = 0.0f;
    lowPassState = 0.0f;
    previousMix = 0.0f;
    highPassAlpha = 1.0f;
    lowPassAlpha = 1.0f;
    expansionAudioCallback = 0;
    expansionAudioContext = 0;
    irqCallback = 0;
    irqContext = 0;
    irqLine = false;
    setSampleRate(sampleRate);
    applyRegion();
}

void ApuNes::reset() {
    pulse1.reset(true);
    pulse2.reset(false);
    triangle.reset();
    noise.reset(pal);
    dmc.reset(pal);
    fiveStep = false;
    irqInhibit = false;
    frameIrq = false;
    frameCycle = 0;
    frameResetDelay = 0;
    frameResetPending = false;
    frameResetValue = 0;
    cpuCycle = 0;
    setSampleRate(sampleRate);
    applyRegion();
    updateIrq();
}

void ApuNes::applyRegion() {
    cpuClockRate = pal ? CPU_CLOCK_RATE_PAL : CPU_CLOCK_RATE_NTSC;
    if (pal) {
        frameQuarter1 = 4156;
        frameHalf1 = 8313;
        frameQuarter2 = 12469;
        frameHalf2 = 16626;
        frameFiveStepCycle = 20782;
        frameFourStepWrap = 16627;
        frameFiveStepWrap = 20783;
    } else {
        frameQuarter1 = 3728;
        frameHalf1 = 7456;
        frameQuarter2 = 11185;
        frameHalf2 = 14914;
        frameFiveStepCycle = 18640;
        frameFourStepWrap = 14915;
        frameFiveStepWrap = 18641;
    }
    noise.period = noisePeriodTable(pal)[noise.periodIndex];
    if (noise.timer > noise.period) {
        noise.timer = noise.period;
    }
    dmc.period = dmcPeriodTable(pal)[dmc.periodIndex];
    if (dmc.timer > dmc.period) {
        dmc.timer = dmc.period;
    }
    frameCycle = 0;
    sampleAccumulator = 0.0;
}

void ApuNes::setPal(bool value) {
    if (pal == value) {
        return;
    }
    pal = value;
    applyRegion();
}

bool ApuNes::isPal() const {
    return pal;
}

void ApuNes::setIrqCallback(void (*callback)(void *, bool), void *context) {
    irqCallback = callback;
    irqContext = context;
}

void ApuNes::setSampleRate(int rate) {
    if (rate < 8000) {
        rate = 8000;
    }
    if (rate > 192000) {
        rate = 192000;
    }
    sampleRate = rate;
    sampleReadIndex = 0;
    sampleWriteIndex = 0;
    sampleCount = 0;
    sampleAccumulator = 0.0;
    mixSum = 0.0;
    mixCount = 0;
    highPassState = 0.0f;
    lowPassState = 0.0f;
    previousMix = 0.0f;
    double twoPi = 2.0 * 3.14159265358979323846;
    highPassAlpha = (float)(1.0 / (1.0 + twoPi * 90.0 / sampleRate));
    lowPassAlpha = (float)(1.0 - std::exp(-twoPi * 14000.0 / sampleRate));
}

int ApuNes::getSampleRate() const {
    return sampleRate;
}

void ApuNes::updateIrq() {
    bool line = (frameIrq && !irqInhibit) || dmc.irqFlag;
    if (line != irqLine) {
        irqLine = line;
        if (irqCallback != 0) {
            irqCallback(irqContext, line);
        }
    }
}

void ApuNes::clockQuarterFrame() {
    pulse1.envelope.clock();
    pulse2.envelope.clock();
    noise.envelope.clock();
    triangle.clockLinear();
}

void ApuNes::clockHalfFrame() {
    pulse1.length.clock(pulse1.envelope.loop);
    pulse2.length.clock(pulse2.envelope.loop);
    triangle.length.clock(triangle.linearControl);
    noise.length.clock(noise.envelope.loop);
    pulse1.clockSweep();
    pulse2.clockSweep();
}

void ApuNes::applyFrameReset(uint8_t value) {
    fiveStep = (value & 0x80) != 0;
    irqInhibit = (value & 0x40) != 0;
    if (irqInhibit) {
        frameIrq = false;
    }
    frameCycle = 0;
    if (fiveStep) {
        clockQuarterFrame();
        clockHalfFrame();
    }
    updateIrq();
}

float ApuNes::pulseMixValue(int value) {
    ensureMixTables();
    if (value < 0) {
        value = 0;
    }
    if (value > 30) {
        value = 30;
    }
    return pulseMixTable[value];
}

float ApuNes::tndMixValue(int value) {
    ensureMixTables();
    if (value < 0) {
        value = 0;
    }
    if (value > 202) {
        value = 202;
    }
    return tndMixTable[value];
}

void ApuNes::setExpansionAudioCallback(float (*callback)(void *), void *context) {
    expansionAudioCallback = callback;
    expansionAudioContext = context;
}

float ApuNes::getMixerOutput() const {
    int pulseValue = pulse1.output() + pulse2.output();
    int tndValue = 3 * triangle.output() + 2 * noise.output() + dmc.output();
    if (pulseValue < 0) {
        pulseValue = 0;
    }
    if (pulseValue > 30) {
        pulseValue = 30;
    }
    if (tndValue < 0) {
        tndValue = 0;
    }
    if (tndValue > 202) {
        tndValue = 202;
    }
    float output = pulseMixTable[pulseValue] + tndMixTable[tndValue];
    if (expansionAudioCallback != 0) {
        output += expansionAudioCallback(expansionAudioContext);
    }
    return output;
}

void ApuNes::updateFilters() {
    float value = (mixCount > 0) ? (float)(mixSum / mixCount) : 0.0f;
    mixSum = 0.0;
    mixCount = 0;
    float hp = highPassAlpha * (highPassState + value - previousMix);
    previousMix = value;
    highPassState = hp;
    lowPassState += lowPassAlpha * (hp - lowPassState);
    pushSample(lowPassState);
}

void ApuNes::pushSample(float value) {
    int sample = clamp16((int)(value * 32767.0f));
    if (sampleCount >= 32768) {
        sampleReadIndex = (sampleReadIndex + 1) & 0x7FFF;
        sampleCount--;
    }
    sampleRing[sampleWriteIndex] = (int16_t)sample;
    sampleWriteIndex = (sampleWriteIndex + 1) & 0x7FFF;
    sampleCount++;
}

int ApuNes::readSamples(int16_t *out, int maxSamples) {
    if (out == 0 || maxSamples <= 0) {
        return 0;
    }
    int count = sampleCount;
    if (count > maxSamples) {
        count = maxSamples;
    }
    for (int i = 0; i < count; i++) {
        out[i] = sampleRing[sampleReadIndex];
        sampleReadIndex = (sampleReadIndex + 1) & 0x7FFF;
    }
    sampleCount -= count;
    return count;
}

uint8_t ApuNes::readRegister(uint16_t address) {
    if (address == 0x4015) {
        uint8_t value = 0;
        if (pulse1.length.counter > 0) {
            value |= 0x01;
        }
        if (pulse2.length.counter > 0) {
            value |= 0x02;
        }
        if (triangle.length.counter > 0) {
            value |= 0x04;
        }
        if (noise.length.counter > 0) {
            value |= 0x08;
        }
        if (dmc.bytesRemaining > 0) {
            value |= 0x10;
        }
        if (frameIrq) {
            value |= 0x40;
        }
        if (dmc.irqFlag) {
            value |= 0x80;
        }
        frameIrq = false;
        updateIrq();
        return value;
    }
    return 0;
}

void ApuNes::writeRegister(uint16_t address, uint8_t value) {
    if (address == 0x4015) {
        pulse1.length.setEnabled((value & 0x01) != 0);
        pulse2.length.setEnabled((value & 0x02) != 0);
        triangle.length.setEnabled((value & 0x04) != 0);
        noise.length.setEnabled((value & 0x08) != 0);
        if ((value & 0x10) != 0) {
            dmc.start();
        } else {
            dmc.stop();
        }
        dmc.irqFlag = false;
        updateIrq();
        return;
    }
    if (address == 0x4017) {
        bool putPhase = (cpuCycle & 1) == 0;
        frameResetValue = value;
        frameResetDelay = (putPhase ? 3 : 4) + 1;
        frameResetPending = true;
        return;
    }
    if (address >= 0x4000 && address <= 0x4003) {
        pulse1.writeRegister(address - 0x4000, value);
        return;
    }
    if (address >= 0x4004 && address <= 0x4007) {
        pulse2.writeRegister(address - 0x4004, value);
        return;
    }
    if (address >= 0x4008 && address <= 0x400B) {
        triangle.writeRegister(address - 0x4008, value);
        return;
    }
    if (address >= 0x400C && address <= 0x400F) {
        noise.writeRegister(address - 0x400C, value, pal);
        return;
    }
    if (address >= 0x4010 && address <= 0x4013) {
        dmc.writeRegister(address - 0x4010, value, pal);
        updateIrq();
        return;
    }
}

bool ApuNes::takeDmcDmaRequest(bool *isLoad) {
    if (!dmc.dmaRequested) {
        return false;
    }
    dmc.dmaRequested = false;
    dmc.dmaScheduled = true;
    if (isLoad != 0) {
        *isLoad = dmc.dmaRequestIsLoad;
    }
    return true;
}

void ApuNes::completeDmcFetch(uint8_t value) {
    dmc.dmaScheduled = false;
    dmc.fillBuffer(value);
    updateIrq();
}

bool ApuNes::getFrameIrq() const {
    return frameIrq;
}

int ApuNes::getLengthCounter(int channel) const {
    switch (channel) {
    case APU_PULSE1:
        return pulse1.length.counter;
    case APU_PULSE2:
        return pulse2.length.counter;
    case APU_TRIANGLE:
        return triangle.length.counter;
    case APU_NOISE:
        return noise.length.counter;
    default:
        return 0;
    }
}

int ApuNes::getDmcDac() const {
    return dmc.dac;
}

bool ApuNes::getDmcIrq() const {
    return dmc.irqFlag;
}

uint16_t ApuNes::getDmcAddress() const {
    return dmc.currentAddress;
}

int ApuNes::getDmcBytesRemaining() const {
    return dmc.bytesRemaining;
}

int ApuNes::getNoisePeriod() const {
    return noise.period;
}

int ApuNes::getDmcPeriod() const {
    return dmc.period;
}

int ApuNes::getFrameCycle() const {
    return frameCycle;
}

void ApuNes::leadingEdge() {
}

void ApuNes::fallingEdge() {
    bool putPhase = (cpuCycle & 1) == 0;
    cpuCycle++;

    if (frameResetPending) {
        frameResetDelay--;
        if (frameResetDelay <= 0) {
            frameResetPending = false;
            applyFrameReset(frameResetValue);
        }
    }

    triangle.clockTimer();
    noise.clockTimer();
    dmc.clockTimer();

    if (putPhase) {
        pulse1.clockTimer();
        pulse2.clockTimer();
        if (frameCycle == frameQuarter1) {
            clockQuarterFrame();
        } else if (frameCycle == frameHalf1) {
            clockHalfFrame();
        } else if (frameCycle == frameQuarter2) {
            clockQuarterFrame();
        } else if (!fiveStep && frameCycle == frameHalf2) {
            clockHalfFrame();
            if (!irqInhibit) {
                frameIrq = true;
            }
        } else if (fiveStep && frameCycle == frameFiveStepCycle) {
            clockQuarterFrame();
            clockHalfFrame();
        }
        frameCycle++;
    } else {
        if (!fiveStep && frameCycle == frameHalf2 && !irqInhibit) {
            frameIrq = true;
        }
        if (!fiveStep && frameCycle == frameFourStepWrap) {
            if (!irqInhibit) {
                frameIrq = true;
            }
            frameCycle = 0;
        } else if (fiveStep && frameCycle == frameFiveStepWrap) {
            frameCycle = 0;
        }
    }

    updateIrq();

    float mix = getMixerOutput();
    mixSum += mix;
    mixCount++;
    sampleAccumulator += sampleRate;
    while (sampleAccumulator >= cpuClockRate) {
        sampleAccumulator -= cpuClockRate;
        updateFilters();
    }
}
