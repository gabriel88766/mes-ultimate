#include "tia.hpp"

#include <cmath>
#include <cstring>

static int clamp16(int value) {
    if (value < -32768) {
        return -32768;
    }
    if (value > 32767) {
        return 32767;
    }
    return value;
}

static void copyOffsets(uint8_t nusiz, int *offsets, int *count) {
    switch (nusiz & 0x07) {
    case 0:
        offsets[0] = 0;
        *count = 1;
        break;
    case 1:
        offsets[0] = 0;
        offsets[1] = 16;
        *count = 2;
        break;
    case 2:
        offsets[0] = 0;
        offsets[1] = 32;
        *count = 2;
        break;
    case 3:
        offsets[0] = 0;
        offsets[1] = 16;
        offsets[2] = 32;
        *count = 3;
        break;
    case 4:
        offsets[0] = 0;
        offsets[1] = 64;
        *count = 2;
        break;
    case 5:
        offsets[0] = 0;
        *count = 1;
        break;
    case 6:
        offsets[0] = 0;
        offsets[1] = 32;
        offsets[2] = 64;
        *count = 3;
        break;
    default:
        offsets[0] = 0;
        *count = 1;
        break;
    }
}

void Tia::AudioChannel::reset() {
    audc = 0;
    audf = 0;
    audv = 0;
    freqCounter = 0;
    phase2 = 0;
    phase6 = 0;
    phase31 = 0;
    phase93 = 0;
    sub3 = 0;
    poly4 = 0x0F;
    poly5 = 0x1F;
    poly9 = 0x1FF;
    output = 1;
}

void Tia::AudioChannel::clockPoly4() {
    uint8_t feedback = (uint8_t)(((poly4 >> 2) ^ poly4) & 0x01);
    poly4 = (uint8_t)(((poly4 >> 1) & 0x07) | (feedback << 3));
}

void Tia::AudioChannel::clockPoly5() {
    uint8_t feedback = (uint8_t)(((poly5 >> 2) ^ poly5) & 0x01);
    poly5 = (uint8_t)(((poly5 >> 1) & 0x0F) | (feedback << 4));
}

void Tia::AudioChannel::clockPoly9() {
    uint16_t feedback = (uint16_t)(((poly9 >> 4) ^ poly9) & 0x01);
    poly9 = (uint16_t)(((poly9 >> 1) & 0xFF) | (feedback << 8));
}

void Tia::AudioChannel::clockChannel() {
    switch (audc & 0x0F) {
    case 0x00:
    case 0x0B:
        output = 1;
        break;
    case 0x01:
        output = (uint8_t)(poly4 & 0x01);
        clockPoly4();
        break;
    case 0x02:
        if (phase31 == 0) {
            output = (uint8_t)(poly4 & 0x01);
            clockPoly4();
        }
        phase31++;
        if (phase31 >= 31) {
            phase31 = 0;
        }
        break;
    case 0x03: {
        uint8_t oldBit = (uint8_t)(poly5 & 0x01);
        clockPoly5();
        if (oldBit != 0) {
            clockPoly4();
        }
        output = (uint8_t)(poly4 & 0x01);
        break;
    }
    case 0x04:
    case 0x05:
        output = (uint8_t)(phase2 & 0x01);
        phase2 ^= 1;
        break;
    case 0x06:
    case 0x0A:
        output = (phase31 < 18) ? 1 : 0;
        phase31++;
        if (phase31 >= 31) {
            phase31 = 0;
        }
        break;
    case 0x07:
    case 0x09:
        output = (uint8_t)(poly5 & 0x01);
        clockPoly5();
        break;
    case 0x08:
        output = (uint8_t)(poly9 & 0x01);
        clockPoly9();
        break;
    case 0x0C:
    case 0x0D:
        output = (phase6 < 3) ? 1 : 0;
        phase6++;
        if (phase6 >= 6) {
            phase6 = 0;
        }
        break;
    case 0x0E:
        output = (phase93 < 47) ? 1 : 0;
        phase93++;
        if (phase93 >= 93) {
            phase93 = 0;
        }
        break;
    case 0x0F:
        if (sub3 == 0) {
            output = (uint8_t)(poly5 & 0x01);
            clockPoly5();
        }
        sub3++;
        if (sub3 >= 3) {
            sub3 = 0;
        }
        break;
    default:
        break;
    }
}

Tia::Tia() {
    sampleRate = 48000;
    colorClockRate = 3579545;
    pal = false;
    scanlinesPerFrame = 262;
    visibleStart = 40;
    visibleHeight = 192;
    rdyCallback = 0;
    rdyContext = 0;
    sampleAccumulator = 0.0;
    highPassState = 0.0f;
    highPassPrevious = 0.0f;
    highPassAlpha = 1.0f;
    sampleReadIndex = 0;
    sampleWriteIndex = 0;
    sampleCount = 0;
    writeBuffer = 0;
    displayBuffer = 0;
    frameReady = false;
    reset();
    setSampleRate(sampleRate);
}

void Tia::applyRegion() {
    colorClockRate = pal ? 3546894 : 3579545;
    scanlinesPerFrame = pal ? 312 : 262;
    visibleStart = pal ? 48 : 40;
    visibleHeight = pal ? 228 : 192;
}

void Tia::reset() {
    vsync = 0;
    vblank = 0;
    wsyc = false;
    nusiz0 = 0;
    nusiz1 = 0;
    colup0 = 0;
    colup1 = 0;
    colupf = 0;
    colubk = 0;
    ctrlpf = 0;
    refp0 = false;
    refp1 = false;
    pf0 = 0;
    pf1 = 0;
    pf2 = 0;

    grp0New = 0;
    grp0Old = 0;
    grp1New = 0;
    grp1Old = 0;
    enam0 = false;
    enam1 = false;
    enablNew = false;
    enablOld = false;
    hmp0 = 0;
    hmp1 = 0;
    hmm0 = 0;
    hmm1 = 0;
    hmbl = 0;
    vdelp0 = false;
    vdelp1 = false;
    vdelbl = false;
    resmp0 = false;
    resmp1 = false;

    posPlayer[0] = 0;
    posPlayer[1] = 0;
    posMissile[0] = 0;
    posMissile[1] = 0;
    posBall = 0;
    for (int i = 0; i < 2; i++) {
        pendingPlayerPos[i] = 0;
        pendingPlayerValid[i] = false;
        pendingMissilePos[i] = 0;
        pendingMissileValid[i] = false;
    }

    collisionM0P = 0;
    collisionM1P = 0;
    collisionP0FB = 0;
    collisionP1FB = 0;
    collisionM0FB = 0;
    collisionM1FB = 0;
    collisionBLPF = 0;
    collisionPPMM = 0;

    firePressed[0] = false;
    firePressed[1] = false;
    latch4 = true;
    latch5 = true;
    for (int i = 0; i < 4; i++) {
        paddleThreshold[i] = 190 * 228;
        paddleCharge[i] = paddleThreshold[i];
    }

    channels[0].reset();
    channels[1].reset();
    sampleReadIndex = 0;
    sampleWriteIndex = 0;
    sampleCount = 0;
    sampleAccumulator = 0.0;
    highPassState = 0.0f;
    highPassPrevious = 0.0f;

    scanline = 0;
    dot = 0;
    writeBuffer = 0;
    displayBuffer = 0;
    frameReady = false;
    hmoveBlank = false;
    hmovePending = false;
    hmoveSecCountdown = 0;
    hmovePulseStartDelay = 0;
    hmoveActive = false;
    hmovePulseCountdown = 0;
    for (int i = 0; i < 5; i++) {
        hmovePulsesLeft[i] = 0;
    }
    memset(frameBuffer, 0, sizeof(frameBuffer));
    updateRdy(true);
}

void Tia::setPal(bool value) {
    if (pal == value) {
        return;
    }
    pal = value;
    applyRegion();
    scanline = 0;
    dot = 0;
    writeBuffer = 0;
    displayBuffer = 0;
    frameReady = false;
    hmoveBlank = false;
    hmovePending = false;
    hmoveSecCountdown = 0;
    hmovePulseStartDelay = 0;
    hmoveActive = false;
    hmovePulseCountdown = 0;
    for (int i = 0; i < 5; i++) {
        hmovePulsesLeft[i] = 0;
    }
    for (int i = 0; i < 2; i++) {
        pendingPlayerValid[i] = false;
        pendingMissileValid[i] = false;
    }
    memset(frameBuffer, 0, sizeof(frameBuffer));
}

bool Tia::isPal() const {
    return pal;
}

void Tia::setRdyCallback(void (*callback)(void *, bool), void *context) {
    rdyCallback = callback;
    rdyContext = context;
}

void Tia::updateRdy(bool ready) {
    if (rdyCallback != 0) {
        rdyCallback(rdyContext, ready);
    }
}

void Tia::setSampleRate(int rate) {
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
    highPassState = 0.0f;
    highPassPrevious = 0.0f;
    double twoPi = 2.0 * 3.14159265358979323846;
    highPassAlpha = (float)(1.0 / (1.0 + twoPi * 20.0 / sampleRate));
}

void Tia::setFireButton(int port, bool pressed) {
    if (port < 0 || port > 1) {
        return;
    }
    firePressed[port] = pressed;
    if (!(vblank & 0x40)) {
        latch4 = true;
        latch5 = true;
    }
}

void Tia::setPaddlePosition(int port, int position) {
    if (port < 0 || port > 3) {
        return;
    }
    if (position < 0) {
        position = 0;
    }
    if (position > 380) {
        position = 380;
    }
    paddleThreshold[port] = position * 228;
    if (paddleCharge[port] > paddleThreshold[port]) {
        paddleCharge[port] = paddleThreshold[port];
    }
}

uint8_t Tia::readRegister(uint16_t address) {
    return readReg((uint8_t)(address & 0x0F));
}

void Tia::writeRegister(uint16_t address, uint8_t value) {
    writeReg((uint8_t)(address & 0x3F), value);
}

int Tia::beamX() const {
    if (dot < 68) {
        return -1;
    }
    return dot - 68;
}

int Tia::lockedMissilePosition(int index) const {
    uint8_t nusiz = (index == 0) ? nusiz0 : nusiz1;
    int offset = 4;
    if ((nusiz & 0x07) == 5) {
        offset = 6;
    } else if ((nusiz & 0x07) == 7) {
        offset = 10;
    }
    return (posPlayer[index] + offset) % 160;
}

void Tia::updateLockedMissiles() {
    if (resmp0) {
        posMissile[0] = lockedMissilePosition(0);
    }
    if (resmp1) {
        posMissile[1] = lockedMissilePosition(1);
    }
}

void Tia::applyPendingPositions() {
    for (int i = 0; i < 2; i++) {
        if (pendingPlayerValid[i]) {
            posPlayer[i] = pendingPlayerPos[i];
            pendingPlayerValid[i] = false;
        }
        if (pendingMissileValid[i]) {
            posMissile[i] = pendingMissilePos[i];
            pendingMissileValid[i] = false;
        }
    }
    updateLockedMissiles();
}

void Tia::fireHmoveSec() {
    if (!hmoveActive) {
        hmovePulsesLeft[0] = (((hmp0 >> 4) & 0x0F) ^ 0x08);
        hmovePulsesLeft[1] = (((hmp1 >> 4) & 0x0F) ^ 0x08);
        hmovePulsesLeft[2] = (((hmm0 >> 4) & 0x0F) ^ 0x08);
        hmovePulsesLeft[3] = (((hmm1 >> 4) & 0x0F) ^ 0x08);
        hmovePulsesLeft[4] = (((hmbl >> 4) & 0x0F) ^ 0x08);
        bool any = false;
        for (int i = 0; i < 5; i++) {
            if (hmovePulsesLeft[i] > 0) {
                any = true;
            }
        }
        hmoveActive = any;
        hmovePulseCountdown = hmovePulseStartDelay;
    }
    if (dot < 68) {
        hmoveBlank = true;
        posPlayer[0] = (posPlayer[0] + 8) % 160;
        posPlayer[1] = (posPlayer[1] + 8) % 160;
        posMissile[0] = (posMissile[0] + 8) % 160;
        posMissile[1] = (posMissile[1] + 8) % 160;
        posBall = (posBall + 8) % 160;
        updateLockedMissiles();
    }
}

void Tia::emitHmovePulse() {
    bool blank = dot < (hmoveBlank ? 76 : 68);
    int *positions[5];
    positions[0] = &posPlayer[0];
    positions[1] = &posPlayer[1];
    positions[2] = &posMissile[0];
    positions[3] = &posMissile[1];
    positions[4] = &posBall;
    for (int i = 0; i < 5; i++) {
        if (hmovePulsesLeft[i] <= 0) {
            continue;
        }
        hmovePulsesLeft[i]--;
        if (blank) {
            int value = *positions[i] - 1;
            if (value < 0) {
                value += 160;
            }
            *positions[i] = value;
        }
    }
    if (blank) {
        updateLockedMissiles();
    }
    bool any = false;
    for (int i = 0; i < 5; i++) {
        if (hmovePulsesLeft[i] > 0) {
            any = true;
        }
    }
    if (!any) {
        hmoveActive = false;
    }
}

uint8_t Tia::readReg(uint8_t address) {
    switch (address) {
    case 0x00:
        return collisionM0P;
    case 0x01:
        return collisionM1P;
    case 0x02:
        return collisionP0FB;
    case 0x03:
        return collisionP1FB;
    case 0x04:
        return collisionM0FB;
    case 0x05:
        return collisionM1FB;
    case 0x06:
        return collisionBLPF;
    case 0x07:
        return collisionPPMM;
    case 0x08:
    case 0x09:
    case 0x0A:
    case 0x0B: {
        int index = address - 0x08;
        if (vblank & 0x80) {
            return 0;
        }
        return (paddleCharge[index] >= paddleThreshold[index]) ? 0x80 : 0;
    }
    case 0x0C: {
        bool level = !firePressed[0];
        if (vblank & 0x40) {
            if (!level) {
                latch4 = false;
            }
            return latch4 ? 0x80 : 0;
        }
        return level ? 0x80 : 0;
    }
    case 0x0D: {
        bool level = !firePressed[1];
        if (vblank & 0x40) {
            if (!level) {
                latch5 = false;
            }
            return latch5 ? 0x80 : 0;
        }
        return level ? 0x80 : 0;
    }
    default:
        return 0;
    }
}

void Tia::writeReg(uint8_t address, uint8_t value) {
    lastWritten[address] = value;
    switch (address) {
    case 0x00: {
        bool newVsync = (value & 0x02) != 0;
        if (newVsync && (vsync & 0x02) == 0) {
            scanline = 0;
            clearWriteBuffer();
        }
        vsync = (uint8_t)(value & 0x02);
        break;
    }
    case 0x01:
        if ((value & 0x80) != 0) {
            for (int i = 0; i < 4; i++) {
                paddleCharge[i] = 0;
            }
        }
        if ((value & 0x40) == 0) {
            latch4 = true;
            latch5 = true;
        }
        vblank = (uint8_t)(value & 0xC2);
        break;
    case 0x02:
        wsyc = true;
        updateRdy(false);
        break;
    case 0x03:
        dot = 0;
        hmoveBlank = false;
        break;
    case 0x04:
        nusiz0 = (uint8_t)(value & 0x37);
        break;
    case 0x05:
        nusiz1 = (uint8_t)(value & 0x37);
        break;
    case 0x06:
        colup0 = (uint8_t)(value & 0xFE);
        break;
    case 0x07:
        colup1 = (uint8_t)(value & 0xFE);
        break;
    case 0x08:
        colupf = (uint8_t)(value & 0xFE);
        break;
    case 0x09:
        colubk = (uint8_t)(value & 0xFE);
        break;
    case 0x0A:
        ctrlpf = (uint8_t)(value & 0x37);
        break;
    case 0x0B:
        refp0 = (value & 0x08) != 0;
        break;
    case 0x0C:
        refp1 = (value & 0x08) != 0;
        break;
    case 0x0D:
        pf0 = (uint8_t)(value & 0xF0);
        break;
    case 0x0E:
        pf1 = value;
        break;
    case 0x0F:
        pf2 = value;
        break;
    case 0x10:
    case 0x11: {
        int index = address - 0x10;
        int x = beamX();
        if (x < 0) {
            posPlayer[index] = 3;
            pendingPlayerValid[index] = false;
        } else {
            pendingPlayerPos[index] = (x + 5) % 160;
            pendingPlayerValid[index] = true;
        }
        updateLockedMissiles();
        break;
    }
    case 0x12:
    case 0x13: {
        int index = address - 0x12;
        int x = beamX();
        if (x < 0) {
            posMissile[index] = 2;
            pendingMissileValid[index] = false;
        } else {
            pendingMissilePos[index] = (x + 4) % 160;
            pendingMissileValid[index] = true;
        }
        break;
    }
    case 0x14: {
        int x = beamX();
        posBall = (x < 0) ? 2 : (x + 4) % 160;
        break;
    }
    case 0x15:
        channels[0].audc = (uint8_t)(value & 0x0F);
        break;
    case 0x16:
        channels[1].audc = (uint8_t)(value & 0x0F);
        break;
    case 0x17:
        channels[0].audf = (uint8_t)(value & 0x1F);
        break;
    case 0x18:
        channels[1].audf = (uint8_t)(value & 0x1F);
        break;
    case 0x19:
        channels[0].audv = (uint8_t)(value & 0x0F);
        break;
    case 0x1A:
        channels[1].audv = (uint8_t)(value & 0x0F);
        break;
    case 0x1B:
        grp0New = value;
        if(!vdelp0) grp0Old = grp0New;
        grp1Old = grp1New;
        break;
    case 0x1C:
        grp1New = value;
        if(!vdelp1) grp1Old = grp1New;
        grp0Old = grp0New;
        enablOld = enablNew;
        break;
    case 0x1D:
        enam0 = (value & 0x02) != 0;
        break;
    case 0x1E:
        enam1 = (value & 0x02) != 0;
        break;
    case 0x1F:
        enablNew = (value & 0x02) != 0;
        if(!vdelbl) enablOld = enablNew;
        break;
    case 0x20:
        hmp0 = (uint8_t)(value & 0xF0);
        break;
    case 0x21:
        hmp1 = (uint8_t)(value & 0xF0);
        break;
    case 0x22:
        hmm0 = (uint8_t)(value & 0xF0);
        break;
    case 0x23:
        hmm1 = (uint8_t)(value & 0xF0);
        break;
    case 0x24:
        hmbl = (uint8_t)(value & 0xF0);
        break;
    case 0x25:
        vdelp0 = (value & 0x01) != 0;
        break;
    case 0x26:
        vdelp1 = (value & 0x01) != 0;
        break;
    case 0x27:
        vdelbl = (value & 0x01) != 0;
        break;
    case 0x28: {
        bool newLock = (value & 0x02) != 0;
        if (resmp0 && !newLock) {
            posMissile[0] = lockedMissilePosition(0);
        }
        resmp0 = newLock;
        if (newLock) {
            posMissile[0] = lockedMissilePosition(0);
        }
        break;
    }
    case 0x29: {
        bool newLock = (value & 0x02) != 0;
        if (resmp1 && !newLock) {
            posMissile[1] = lockedMissilePosition(1);
        }
        resmp1 = newLock;
        if (newLock) {
            posMissile[1] = lockedMissilePosition(1);
        }
        break;
    }
    case 0x2A: {
        hmovePending = true;
        int deltaSec = 4;
        while (((dot + deltaSec) & 3) != 1) {
            deltaSec++;
        }
        int deltaPulse = 7;
        while (((dot + deltaPulse) & 3) != 1) {
            deltaPulse++;
        }
        hmoveSecCountdown = deltaSec;
        hmovePulseStartDelay = deltaPulse - deltaSec;
        break;
    }
    case 0x2B:
        hmp0 = 0;
        hmp1 = 0;
        hmm0 = 0;
        hmm1 = 0;
        hmbl = 0;
        break;
    case 0x2C:
        collisionM0P = 0;
        collisionM1P = 0;
        collisionP0FB = 0;
        collisionP1FB = 0;
        collisionM0FB = 0;
        collisionM1FB = 0;
        collisionBLPF = 0;
        collisionPPMM = 0;
        break;
    default:
        break;
    }
}

bool Tia::getPlayerActive(int index, int x) const {
    uint8_t nusiz = (index == 0) ? nusiz0 : nusiz1;
    uint8_t grp = (index == 0) ? (vdelp0 ? grp0Old : grp0New)
                               : (vdelp1 ? grp1Old : grp1New);
    if (grp == 0) {
        return false;
    }
    bool reflect = (index == 0) ? refp0 : refp1;
    int offsets[3];
    int count = 0;
    copyOffsets(nusiz, offsets, &count);
    int scale = 0;
    if ((nusiz & 0x07) == 5) {
        scale = 1;
    } else if ((nusiz & 0x07) == 7) {
        scale = 2;
    }
    int width = 8 << scale;
    for (int i = 0; i < count; i++) {
        int d = x - posPlayer[index] - offsets[i];
        if (d < 0 || d >= width) {
            continue;
        }
        int pixel = d >> scale;
        int sourceBit = reflect ? pixel : (7 - pixel);
        if (((grp >> sourceBit) & 0x01) != 0) {
            return true;
        }
    }
    return false;
}

bool Tia::getMissileActive(int index, int x) const {
    if ((index == 0 && resmp0) || (index == 1 && resmp1)) {
        return false;
    }
    bool enable = (index == 0) ? enam0 : enam1;
    if (!enable) {
        return false;
    }
    uint8_t nusiz = (index == 0) ? nusiz0 : nusiz1;
    int offsets[3];
    int count = 0;
    copyOffsets(nusiz, offsets, &count);
    int width = 1 << ((nusiz >> 4) & 0x03);
    for (int i = 0; i < count; i++) {
        int d = x - posMissile[index] - offsets[i];
        if (d >= 0 && d < width) {
            return true;
        }
    }
    return false;
}

bool Tia::getBallActive(int x) const {
    bool enable = vdelbl ? enablOld : enablNew;
    if (!enable) {
        return false;
    }
    int width = 1 << ((ctrlpf >> 4) & 0x03);
    int d = x - posBall;
    return d >= 0 && d < width;
}

bool Tia::getPlayfieldActive(int x) const {
    bool reflected = (x >= 80) && ((ctrlpf & 0x01) != 0);
    int offset = x % 80;
    int bitIndex = offset / 4;
    if (reflected) {
        bitIndex = 19 - bitIndex;
    }
    if (bitIndex < 4) {
        return ((pf0 >> (4 + bitIndex)) & 0x01) != 0;
    }
    if (bitIndex < 12) {
        return ((pf1 >> (11 - bitIndex)) & 0x01) != 0;
    }
    return ((pf2 >> (bitIndex - 12)) & 0x01) != 0;
}

void Tia::updateCollisions(bool pf, bool p0, bool p1, bool m0, bool m1, bool bl) {
    if (m0 && p1) {
        collisionM0P |= 0x80;
    }
    if (m0 && p0) {
        collisionM0P |= 0x40;
    }
    if (m1 && p0) {
        collisionM1P |= 0x80;
    }
    if (m1 && p1) {
        collisionM1P |= 0x40;
    }
    if (p0 && pf) {
        collisionP0FB |= 0x80;
    }
    if (p0 && bl) {
        collisionP0FB |= 0x40;
    }
    if (p1 && pf) {
        collisionP1FB |= 0x80;
    }
    if (p1 && bl) {
        collisionP1FB |= 0x40;
    }
    if (m0 && pf) {
        collisionM0FB |= 0x80;
    }
    if (m0 && bl) {
        collisionM0FB |= 0x40;
    }
    if (m1 && pf) {
        collisionM1FB |= 0x80;
    }
    if (m1 && bl) {
        collisionM1FB |= 0x40;
    }
    if (bl && pf) {
        collisionBLPF |= 0x80;
    }
    if (p0 && p1) {
        collisionPPMM |= 0x80;
    }
    if (m0 && m1) {
        collisionPPMM |= 0x40;
    }
}

uint8_t Tia::computePixel(int x) {
    bool pf = getPlayfieldActive(x);
    bool p0 = getPlayerActive(0, x);
    bool p1 = getPlayerActive(1, x);
    bool m0 = getMissileActive(0, x);
    bool m1 = getMissileActive(1, x);
    bool bl = getBallActive(x);
    updateCollisions(pf, p0, p1, m0, m1, bl);

    uint8_t color;
    if ((ctrlpf & 0x04) != 0) {
        // Playfield priority: PF/BL always win over players/missiles;
        // the score bit is ignored in this mode.
        if (pf || bl) {
            color = colupf;
        } else if (p0 || m0) {
            color = colup0;
        } else if (p1 || m1) {
            color = colup1;
        } else {
            color = colubk;
        }
    } else {
        bool score = (ctrlpf & 0x02) != 0;
        if (p0 || m0 || (pf && score && x < 80)) {
            color = colup0;
        } else if (p1 || m1 || (pf && score && x >= 80)) {
            color = colup1;
        } else if (pf || bl) {
            color = colupf;
        } else {
            color = colubk;
        }
    }
    return (uint8_t)((color >> 1) & 0x7F);
}

void Tia::clockSound() {
    for (int i = 0; i < 2; i++) {
        AudioChannel &ch = channels[i];
        if (ch.freqCounter <= 0) {
            ch.freqCounter = ch.audf;
            ch.clockChannel();
        } else {
            ch.freqCounter--;
        }
    }
}

void Tia::clockAudioSample() {
    float mix = (float)(channels[0].audv * channels[0].output +
                        channels[1].audv * channels[1].output) / 30.0f;
    float hp = highPassAlpha * (highPassState + mix - highPassPrevious);
    highPassPrevious = mix;
    highPassState = hp;
    pushSample(hp * 0.5f);
}

void Tia::pushSample(float value) {
    int sample = clamp16((int)(value * 32767.0f));
    if (sampleCount >= 32768) {
        sampleReadIndex = (sampleReadIndex + 1) & 0x7FFF;
        sampleCount--;
    }
    sampleRing[sampleWriteIndex] = (int16_t)sample;
    sampleWriteIndex = (sampleWriteIndex + 1) & 0x7FFF;
    sampleCount++;
}

int Tia::readSamples(int16_t *out, int maxSamples) {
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

void Tia::tick() {
    if (dot == 0) {
        if (wsyc) {
            wsyc = false;
            updateRdy(true);
        }
    }

    bool hmoveSecFired = false;
    if (hmovePending) {
        if (hmoveSecCountdown <= 0) {
            hmovePending = false;
            fireHmoveSec();
            hmoveSecFired = true;
        } else {
            hmoveSecCountdown--;
        }
    }
    if (hmoveActive) {
        if (hmoveSecFired) {
            if (hmovePulseCountdown <= 0) {
                emitHmovePulse();
                if (hmoveActive) {
                    hmovePulseCountdown = 4;
                }
            }
        } else if (hmovePulseCountdown > 0) {
            hmovePulseCountdown--;
            if (hmovePulseCountdown <= 0) {
                emitHmovePulse();
                if (hmoveActive) {
                    hmovePulseCountdown = 4;
                }
            }
        }
    }

    if (dot == 0 || dot == 114) {
        clockSound();
    }

    if ((vblank & 0x80) != 0) {
        for (int i = 0; i < 4; i++) {
            paddleCharge[i] = 0;
        }
    } else {
        for (int i = 0; i < 4; i++) {
            if (paddleCharge[i] < paddleThreshold[i]) {
                paddleCharge[i]++;
            }
        }
    }

    if ((vblank & 0x40) != 0) {
        if (firePressed[0]) {
            latch4 = false;
        }
        if (firePressed[1]) {
            latch5 = false;
        }
    }

    int x = dot - 68;
    if (x >= 0 && x < FRAME_WIDTH) {
        uint8_t color = computePixel(x);
        bool combBlank = hmoveBlank && dot < 76;
        int row = scanline - visibleStart;
        if (row >= 0 && row < visibleHeight) {
            bool blank = ((vblank & 0x02) != 0) || ((vsync & 0x02) != 0) || combBlank;
            frameBuffer[writeBuffer][row * FRAME_WIDTH + x] = blank ? 0 : color;
        }
    }

    dot++;
    if (dot >= 228) {
        dot = 0;
        scanline++;
        if (scanline >= scanlinesPerFrame) {
            finishFrame();
            scanline = 0;
        }
        applyPendingPositions();
        hmoveBlank = false;
    }

    sampleAccumulator += (double)sampleRate;
    while (sampleAccumulator >= (double)colorClockRate) {
        sampleAccumulator -= (double)colorClockRate;
        clockAudioSample();
    }
}

void Tia::clearWriteBuffer() {
    memset(frameBuffer[writeBuffer], 0, FRAME_WIDTH * MAX_FRAME_HEIGHT);
}

void Tia::finishFrame() {
    displayBuffer = writeBuffer;
    writeBuffer = 1 - writeBuffer;
    clearWriteBuffer();
    frameReady = true;
}

bool Tia::isFrameReady() const {
    return frameReady;
}

void Tia::clearFrameReady() {
    frameReady = false;
}

int Tia::getVisibleHeight() const {
    return visibleHeight;
}

int Tia::getScanline() const {
    return scanline;
}

int Tia::getDot() const {
    return dot;
}

bool Tia::isWsycActive() const {
    return wsyc;
}

uint8_t Tia::getColorIndex(int x, int y) const {
    if (x < 0 || x >= FRAME_WIDTH || y < 0 || y >= visibleHeight) {
        return 0;
    }
    return frameBuffer[displayBuffer][y * FRAME_WIDTH + x];
}

void Tia::leadingEdge() {
}

void Tia::fallingEdge() {
    tick();
}
