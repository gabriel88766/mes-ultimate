#pragma once

#include <cstdint>
#include "hardware.hpp"
#include "ppu_bus.hpp"

enum PpuMirroring {
    PPU_MIRROR_HORIZONTAL,
    PPU_MIRROR_VERTICAL,
    PPU_MIRROR_SINGLE_LOWER,
    PPU_MIRROR_SINGLE_UPPER,
    PPU_MIRROR_FOUR
};

class PpuNes : public Hardware {
public:
    PpuNes();
    void setPpuBus(PpuBus *newBus);
    void setMirroring(PpuMirroring mode);
    void setNmiCallback(void (*callback)(void *, bool), void *context);
    void setPal(bool value);
    bool isPal() const;
    void reset();
    void tick();

    uint8_t readRegister(uint16_t address);
    void writeRegister(uint16_t address, uint8_t value);

    bool isNmiLine() const;
    bool isRenderingEnabled() const;
    bool isFrameReady() const;
    void clearFrameReady();
    int getScanline() const;
    int getDot() const;
    int getScanlinesPerFrame() const;
    uint8_t getCtrl() const;
    uint8_t getMask() const;
    uint8_t getStatus() const;
    uint8_t getOamAddr() const;
    uint8_t getOamData(uint8_t address) const;
    uint8_t getVram(uint16_t address) const;
    uint8_t getPalette(uint8_t index) const;
    uint16_t getV() const;
    uint16_t getT() const;
    uint8_t getFineX() const;
    bool getWriteLatch() const;
    bool isWarmup() const;
    uint64_t getFrameCount() const;
    uint8_t readCiram(uint16_t offset) const;
    void writeCiram(uint16_t offset, uint8_t value);
    uint8_t getPixelIndex(int x, int y) const;
    uint8_t getPixelColor(int x, int y) const;
    const uint8_t *getFramebuffer() const;

protected:
    void leadingEdge();
    void fallingEdge();

private:
    PpuBus *ppuBus;
    PpuMirroring mirroring;
    void (*nmiCallback)(void *, bool);
    void *nmiContext;

    uint8_t ctrl;
    uint8_t mask;
    uint8_t oamAddr;
    uint8_t ioLatch;
    uint8_t readBuffer;
    uint8_t oam[256];
    uint8_t paletteRam[32];
    uint8_t nametableRam[4096];
    uint8_t chrRam[8192];
    uint8_t framebuffer[256 * 240];
    uint8_t framebufferColor[256 * 240];

    uint16_t v;
    uint16_t t;
    uint8_t fineX;
    bool writeLatch;
    bool warmup;
    bool oddFrame;
    bool frameReady;
    uint64_t frameCount;

    int scanline;
    int dot;

    bool pal;
    int scanlinesPerFrame;
    int preRenderScanline;
    int vblankScanline;
    bool oddFrameSkipEnabled;

    bool vblankFlag;
    bool sprite0Hit;
    bool spriteOverflow;
    bool suppressVblSet;
    bool pendingSprite0Hit;
    int vCopyDelay;

    bool lastNmiLine;

    uint16_t bgShiftLo;
    uint16_t bgShiftHi;
    uint16_t atShiftLo;
    uint16_t atShiftHi;

    uint8_t ntByte;
    uint8_t atByte;
    uint8_t atBits;
    uint8_t bgLo;
    uint8_t bgHi;
    uint16_t fetchAddress;

    uint8_t secondaryOam[32];
    bool slotValid[8];
    bool slotIsZero[8];
    int evalStartAddr;
    int evalAddr;
    int evalSpriteBase;
    int evalByteOffset;
    int evalN;
    int evalM;
    int evalFound;
    bool evalOverflowScan;
    bool evalDone;
    bool evalPending;
    bool evalStarted;
    uint8_t oamReadData;
    bool sprite0OnNextLine;
    bool sprite0OnThisLine;

    uint8_t spriteX[8];
    uint8_t spriteAttr[8];
    uint8_t spriteLo[8];
    uint8_t spriteHi[8];
    bool spriteValid[8];

    uint8_t spriteFetchLo[8];
    uint8_t spriteFetchHi[8];
    uint8_t spriteFetchAttr[8];
    uint8_t spriteFetchX[8];
    bool spriteFetchValid[8];

    void ppuBusWrite(uint16_t address, uint8_t value);
    uint8_t ppuBusRead(uint16_t address) const;
    uint8_t ppuRead(uint16_t address) const;
    void ppuWrite(uint16_t address, uint8_t value);
    uint16_t mapNametable(uint16_t address) const;
    uint8_t paletteIndex(uint16_t address) const;

    void incrementCoarseX();
    void incrementY();
    void copyHorizontal();
    void copyVertical();
    void incrementVramAddress();
    uint16_t tileFetchAddress() const;
    uint16_t attributeFetchAddress() const;
    uint16_t patternFetchAddress() const;
    void loadBackgroundShifters();
    void updateNmiLine();
    bool renderingActive(int line) const;

    void applyRegion();
    void runDot();
    void runVisibleOrPreRender();
    void runOamRefresh();
    void runBackgroundFetch();
    void runSpriteEvaluation();
    void runSpriteFetch();
    void evaluateOperation();
    void renderPixel(int x);
    void advanceDot();
    void finishFrame();
};
