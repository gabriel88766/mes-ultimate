#pragma once

#include <cstdint>
#include "hardware.hpp"

class Tia : public Hardware {
public:
    enum {
        FRAME_WIDTH = 160,
        MAX_FRAME_HEIGHT = 228
    };

    Tia();
    void reset();
    void setPal(bool value);
    bool isPal() const;
    void setRdyCallback(void (*callback)(void *, bool), void *context);
    void setSampleRate(int rate);
    int readSamples(int16_t *out, int maxSamples);
    void setFireButton(int port, bool pressed);
    void setPaddlePosition(int port, int position);

    uint8_t readRegister(uint16_t address);
    void writeRegister(uint16_t address, uint8_t value);

    void tick();
    bool isFrameReady() const;
    void clearFrameReady();
    int getVisibleHeight() const;
    int getScanline() const;
    int getDot() const;
    bool isWsycActive() const;
    uint8_t getColorIndex(int x, int y) const;

    uint8_t lastWritten[64];
protected:
    void leadingEdge();
    void fallingEdge();

private:
    struct AudioChannel {
        uint8_t audc;
        uint8_t audf;
        uint8_t audv;
        int freqCounter;
        int phase2;
        int phase6;
        int phase31;
        int phase93;
        int sub3;
        uint8_t poly4;
        uint8_t poly5;
        uint16_t poly9;
        uint8_t output;
        void reset();
        void clockChannel();
        void clockPoly4();
        void clockPoly5();
        void clockPoly9();
    };

    uint8_t vsync;
    uint8_t vblank;
    bool wsyc;
    uint8_t nusiz0;
    uint8_t nusiz1;
    uint8_t colup0;
    uint8_t colup1;
    uint8_t colupf;
    uint8_t colubk;
    uint8_t ctrlpf;
    bool refp0;
    bool refp1;
    uint8_t pf0;
    uint8_t pf1;
    uint8_t pf2;

    uint8_t grp0New;
    uint8_t grp0Old;
    uint8_t grp1New;
    uint8_t grp1Old;
    bool enam0;
    bool enam1;
    bool enablNew;
    bool enablOld;
    uint8_t hmp0;
    uint8_t hmp1;
    uint8_t hmm0;
    uint8_t hmm1;
    uint8_t hmbl;
    bool vdelp0;
    bool vdelp1;
    bool vdelbl;
    bool resmp0;
    bool resmp1;

    int posPlayer[2];
    int posMissile[2];
    int posBall;
    int pendingPlayerPos[2];
    bool pendingPlayerValid[2];
    int pendingMissilePos[2];
    bool pendingMissileValid[2];

    uint8_t collisionM0P;
    uint8_t collisionM1P;
    uint8_t collisionP0FB;
    uint8_t collisionP1FB;
    uint8_t collisionM0FB;
    uint8_t collisionM1FB;
    uint8_t collisionBLPF;
    uint8_t collisionPPMM;

    bool firePressed[2];
    bool latch4;
    bool latch5;
    int paddleCharge[4];
    int paddleThreshold[4];

    AudioChannel channels[2];
    int sampleRate;
    double sampleAccumulator;
    float highPassState;
    float highPassPrevious;
    float highPassAlpha;
    int16_t sampleRing[32768];
    int sampleReadIndex;
    int sampleWriteIndex;
    int sampleCount;

    bool pal;
    int colorClockRate;
    int scanlinesPerFrame;
    int visibleStart;
    int visibleHeight;
    int scanline;
    int dot;
    uint8_t frameBuffer[2][FRAME_WIDTH * MAX_FRAME_HEIGHT];
    int writeBuffer;
    int displayBuffer;
    bool frameReady;
    bool hmoveBlank;
    bool hmovePending;
    int hmoveSecCountdown;
    int hmovePulseStartDelay;
    bool hmoveActive;
    int hmovePulseCountdown;
    int hmovePulsesLeft[5];

    void (*rdyCallback)(void *, bool);
    void *rdyContext;

    void updateRdy(bool ready);
    void clearWriteBuffer();
    void finishFrame();
    void applyRegion();
    void writeReg(uint8_t address, uint8_t value);
    uint8_t readReg(uint8_t address);
    int lockedMissilePosition(int index) const;
    void updateLockedMissiles();
    void applyPendingPositions();
    void fireHmoveSec();
    void emitHmovePulse();
    int beamX() const;
    void clockSound();
    void clockAudioSample();
    void pushSample(float value);

    bool getPlayerActive(int index, int x) const;
    bool getMissileActive(int index, int x) const;
    bool getBallActive(int x) const;
    bool getPlayfieldActive(int x) const;
    uint8_t computePixel(int x);
    void updateCollisions(bool pf, bool p0, bool p1, bool m0, bool m1, bool bl);
};
