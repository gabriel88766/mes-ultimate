#include "ppu_nes.hpp"

#include <cstring>

static bool spriteInRange(uint8_t y, int scanline, int height) {
    int sy = (int)y;
    return scanline >= sy && scanline < sy + height;
}

PpuNes::PpuNes() {
    ppuBus = 0;
    mirroring = PPU_MIRROR_HORIZONTAL;
    nmiCallback = 0;
    nmiContext = 0;
    ctrl = 0;
    mask = 0;
    oamAddr = 0;
    ioLatch = 0;
    readBuffer = 0;
    memset(oam, 0, sizeof(oam));
    memset(paletteRam, 0, sizeof(paletteRam));
    memset(nametableRam, 0, sizeof(nametableRam));
    memset(chrRam, 0, sizeof(chrRam));
    memset(framebuffer, 0, sizeof(framebuffer));
    memset(framebufferColor, 0, sizeof(framebufferColor));
    memset(secondaryOam, 0xFF, sizeof(secondaryOam));
    memset(slotValid, 0, sizeof(slotValid));
    memset(slotIsZero, 0, sizeof(slotIsZero));
    memset(spriteX, 0, sizeof(spriteX));
    memset(spriteAttr, 0, sizeof(spriteAttr));
    memset(spriteLo, 0, sizeof(spriteLo));
    memset(spriteHi, 0, sizeof(spriteHi));
    memset(spriteValid, 0, sizeof(spriteValid));
    memset(spriteFetchLo, 0, sizeof(spriteFetchLo));
    memset(spriteFetchHi, 0, sizeof(spriteFetchHi));
    memset(spriteFetchAttr, 0, sizeof(spriteFetchAttr));
    memset(spriteFetchX, 0, sizeof(spriteFetchX));
    memset(spriteFetchValid, 0, sizeof(spriteFetchValid));
    v = 0;
    t = 0;
    fineX = 0;
    writeLatch = false;
    warmup = true;
    oddFrame = false;
    frameReady = false;
    frameCount = 0;
    scanline = 0;
    dot = 0;
    pal = false;
    applyRegion();
    vblankFlag = false;
    sprite0Hit = false;
    spriteOverflow = false;
    suppressVblSet = false;
    pendingSprite0Hit = false;
    vCopyDelay = 0;
    lastNmiLine = false;
    bgShiftLo = 0;
    bgShiftHi = 0;
    atShiftLo = 0;
    atShiftHi = 0;
    ntByte = 0;
    atByte = 0;
    atBits = 0;
    bgLo = 0;
    bgHi = 0;
    fetchAddress = 0;
    evalStartAddr = 0;
    evalAddr = 0;
    evalSpriteBase = 0;
    evalByteOffset = 0;
    evalN = 0;
    evalM = 0;
    evalFound = 0;
    evalOverflowScan = false;
    evalDone = false;
    evalPending = false;
    evalStarted = false;
    oamReadData = 0xFF;
    sprite0OnNextLine = false;
    sprite0OnThisLine = false;
}

void PpuNes::setPpuBus(PpuBus *newBus) {
    ppuBus = newBus;
}

void PpuNes::setMirroring(PpuMirroring mode) {
    mirroring = mode;
}

void PpuNes::applyRegion() {
    if (pal) {
        scanlinesPerFrame = 312;
        preRenderScanline = 311;
        vblankScanline = 241;
        oddFrameSkipEnabled = false;
    } else {
        scanlinesPerFrame = 262;
        preRenderScanline = 261;
        vblankScanline = 241;
        oddFrameSkipEnabled = true;
    }
}

void PpuNes::setPal(bool value) {
    if (pal == value) {
        return;
    }
    pal = value;
    applyRegion();
    // A frame position from the previous region may not exist in the new one
    // (PAL scanlines 262-311 have no NTSC equivalent), so restart at the top
    // of the frame and clear the per-frame flags for consistent behaviour.
    scanline = 0;
    dot = 0;
    vblankFlag = false;
    sprite0Hit = false;
    spriteOverflow = false;
    pendingSprite0Hit = false;
    suppressVblSet = false;
    updateNmiLine();
}

bool PpuNes::isPal() const {
    return pal;
}

void PpuNes::setNmiCallback(void (*callback)(void *, bool), void *context) {
    nmiCallback = callback;
    nmiContext = context;
}

void PpuNes::reset() {
    bool oldLine = lastNmiLine;
    ctrl = 0;
    mask = 0;
    t = 0;
    fineX = 0;
    writeLatch = false;
    readBuffer = 0;
    ioLatch = 0;
    warmup = true;
    oddFrame = false;
    frameReady = false;
    frameCount = 0;
    scanline = 0;
    dot = 0;
    suppressVblSet = false;
    pendingSprite0Hit = false;
    vCopyDelay = 0;
    lastNmiLine = false;
    bgShiftLo = 0;
    bgShiftHi = 0;
    atShiftLo = 0;
    atShiftHi = 0;
    ntByte = 0;
    atByte = 0;
    atBits = 0;
    bgLo = 0;
    bgHi = 0;
    fetchAddress = 0;
    memset(slotValid, 0, sizeof(slotValid));
    memset(slotIsZero, 0, sizeof(slotIsZero));
    memset(spriteValid, 0, sizeof(spriteValid));
    memset(spriteFetchValid, 0, sizeof(spriteFetchValid));
    evalPending = false;
    evalDone = false;
    evalOverflowScan = false;
    evalStarted = false;
    sprite0OnNextLine = false;
    sprite0OnThisLine = false;
    oamReadData = 0xFF;
    if (oldLine && nmiCallback != 0) {
        nmiCallback(nmiContext, false);
    }
}

void PpuNes::leadingEdge() {
}

void PpuNes::fallingEdge() {
    tick();
}

bool PpuNes::isNmiLine() const {
    return lastNmiLine;
}

bool PpuNes::isRenderingEnabled() const {
    return (mask & 0x18) != 0;
}

bool PpuNes::renderingActive(int line) const {
    if (line >= 0 && line < 240) {
        return isRenderingEnabled();
    }
    if (line == preRenderScanline) {
        return isRenderingEnabled();
    }
    return false;
}

bool PpuNes::isFrameReady() const {
    return frameReady;
}

void PpuNes::clearFrameReady() {
    frameReady = false;
}

int PpuNes::getScanline() const {
    return scanline;
}

int PpuNes::getDot() const {
    return dot;
}

int PpuNes::getScanlinesPerFrame() const {
    return scanlinesPerFrame;
}

uint8_t PpuNes::getCtrl() const {
    return ctrl;
}

uint8_t PpuNes::getMask() const {
    return mask;
}

uint8_t PpuNes::getStatus() const {
    return (uint8_t)((vblankFlag ? 0x80 : 0) |
                     (sprite0Hit ? 0x40 : 0) |
                     (spriteOverflow ? 0x20 : 0) |
                     (ioLatch & 0x1F));
}

uint8_t PpuNes::getOamAddr() const {
    return oamAddr;
}

uint8_t PpuNes::getOamData(uint8_t address) const {
    uint8_t value = oam[address];
    if ((address & 3) == 2) {
        value &= 0xE3;
    }
    return value;
}

uint8_t PpuNes::getVram(uint16_t address) const {
    return ppuRead(address & 0x3FFF);
}

uint8_t PpuNes::getPalette(uint8_t index) const {
    return (uint8_t)(paletteRam[paletteIndex((uint16_t)(0x3F00 | (index & 0x1F)))] & 0x3F);
}

uint16_t PpuNes::getV() const {
    return v;
}

uint16_t PpuNes::getT() const {
    return t;
}

uint8_t PpuNes::getFineX() const {
    return fineX;
}

bool PpuNes::getWriteLatch() const {
    return writeLatch;
}

bool PpuNes::isWarmup() const {
    return warmup;
}

uint64_t PpuNes::getFrameCount() const {
    return frameCount;
}

uint8_t PpuNes::readCiram(uint16_t offset) const {
    return nametableRam[offset & 0x0FFF];
}

void PpuNes::writeCiram(uint16_t offset, uint8_t value) {
    nametableRam[offset & 0x0FFF] = value;
}

uint8_t PpuNes::getPixelIndex(int x, int y) const {
    if (x < 0 || x >= 256 || y < 0 || y >= 240) {
        return 0;
    }
    return framebuffer[y * 256 + x];
}

uint8_t PpuNes::getPixelColor(int x, int y) const {
    if (x < 0 || x >= 256 || y < 0 || y >= 240) {
        return 0;
    }
    return framebufferColor[y * 256 + x];
}

const uint8_t *PpuNes::getFramebuffer() const {
    return framebuffer;
}

uint8_t PpuNes::ppuBusRead(uint16_t address) const {
    if (ppuBus != 0) {
        return ppuBus->read(address);
    }
    return chrRam[address & 0x1FFF];
}

void PpuNes::ppuBusWrite(uint16_t address, uint8_t value) {
    if (ppuBus != 0) {
        ppuBus->write(address, value);
    } else {
        chrRam[address & 0x1FFF] = value;
    }
}

uint16_t PpuNes::mapNametable(uint16_t address) const {
    uint16_t offset = address & 0x0FFF;
    uint16_t low = offset & 0x03FF;
    if (mirroring == PPU_MIRROR_FOUR) {
        return offset & 0x0FFF;
    }
    uint16_t bank = 0;
    if (mirroring == PPU_MIRROR_HORIZONTAL) {
        bank = (offset >> 10) & 1;
    } else if (mirroring == PPU_MIRROR_VERTICAL) {
        bank = (offset >> 11) & 1;
    } else if (mirroring == PPU_MIRROR_SINGLE_UPPER) {
        bank = 1;
    } else {
        bank = 0;
    }
    return (uint16_t)((bank << 10) | low);
}

uint8_t PpuNes::paletteIndex(uint16_t address) const {
    uint8_t index = (uint8_t)(address & 0x1F);
    if ((index & 0x13) == 0x10) {
        index = (uint8_t)(index & 0x0F);
    }
    return index;
}

uint8_t PpuNes::ppuRead(uint16_t address) const {
    uint16_t addr = address & 0x3FFF;
    if (ppuBus != 0) {
        ppuBus->observeAddress(addr);
    }
    if (addr < 0x2000) {
        return ppuBusRead(addr);
    }
    if (addr < 0x3F00) {
        if (ppuBus != 0) {
            uint8_t value = 0;
            if (ppuBus->readNametable(addr, &value)) {
                return value;
            }
        }
        return nametableRam[mapNametable(addr)];
    }
    return (uint8_t)(paletteRam[paletteIndex(addr)] & 0x3F);
}

void PpuNes::ppuWrite(uint16_t address, uint8_t value) {
    uint16_t addr = address & 0x3FFF;
    if (ppuBus != 0) {
        ppuBus->observeAddress(addr);
    }
    if (addr < 0x2000) {
        ppuBusWrite(addr, value);
    } else if (addr < 0x3F00) {
        if (ppuBus == 0 || !ppuBus->writeNametable(addr, value)) {
            nametableRam[mapNametable(addr)] = value;
        }
    } else {
        paletteRam[paletteIndex(addr)] = (uint8_t)(value & 0x3F);
    }
}

void PpuNes::incrementCoarseX() {
    if ((v & 0x001F) == 31) {
        v = (uint16_t)(v & (uint16_t)~0x001F);
        v = (uint16_t)(v ^ 0x0400);
    } else {
        v = (uint16_t)(v + 1);
    }
    v = (uint16_t)(v & 0x7FFF);
}

void PpuNes::incrementY() {
    if ((v & 0x7000) != 0x7000) {
        v = (uint16_t)(v + 0x1000);
    } else {
        v = (uint16_t)(v & (uint16_t)~0x7000);
        int y = (v & 0x03E0) >> 5;
        if (y == 29) {
            y = 0;
            v = (uint16_t)(v ^ 0x0800);
        } else if (y == 31) {
            y = 0;
        } else {
            y++;
        }
        v = (uint16_t)((v & (uint16_t)~0x03E0) | (y << 5));
    }
    v = (uint16_t)(v & 0x7FFF);
}

void PpuNes::copyHorizontal() {
    v = (uint16_t)((v & (uint16_t)~0x041F) | (t & 0x041F));
}

void PpuNes::copyVertical() {
    v = (uint16_t)((v & (uint16_t)~0x7BE0) | (t & 0x7BE0));
}

void PpuNes::incrementVramAddress() {
    if (renderingActive(scanline)) {
        incrementCoarseX();
        incrementY();
    } else {
        if ((ctrl & 0x04) != 0) {
            v = (uint16_t)(v + 32);
        } else {
            v = (uint16_t)(v + 1);
        }
        v = (uint16_t)(v & 0x7FFF);
    }
}

uint16_t PpuNes::tileFetchAddress() const {
    return (uint16_t)(0x2000 | (v & 0x0FFF));
}

uint16_t PpuNes::attributeFetchAddress() const {
    return (uint16_t)(0x23C0 | (v & 0x0C00) | ((v >> 4) & 0x38) | ((v >> 2) & 0x07));
}

uint16_t PpuNes::patternFetchAddress() const {
    uint16_t base = (uint16_t)((ctrl & 0x10) ? 0x1000 : 0x0000);
    uint16_t fineY = (uint16_t)((v >> 12) & 7);
    return (uint16_t)(base + (uint16_t)ntByte * 16 + fineY);
}

void PpuNes::loadBackgroundShifters() {
    bgShiftLo = (uint16_t)((bgShiftLo & 0xFF00) | bgLo);
    bgShiftHi = (uint16_t)((bgShiftHi & 0xFF00) | bgHi);
    atShiftLo = (uint16_t)((atShiftLo & 0xFF00) | ((atBits & 1) ? 0xFF : 0x00));
    atShiftHi = (uint16_t)((atShiftHi & 0xFF00) | ((atBits & 2) ? 0xFF : 0x00));
}

void PpuNes::updateNmiLine() {
    bool newLine = vblankFlag && ((ctrl & 0x80) != 0);
    if (newLine != lastNmiLine) {
        lastNmiLine = newLine;
        if (nmiCallback != 0) {
            nmiCallback(nmiContext, newLine);
        }
    }
}

uint8_t PpuNes::readRegister(uint16_t address) {
    uint8_t reg = (uint8_t)(address & 7);
    if (reg == 2) {
        uint8_t result = getStatus();
        if (scanline == vblankScanline && dot == 1) {
            suppressVblSet = true;
        }
        if (vblankFlag) {
            vblankFlag = false;
            updateNmiLine();
        }
        writeLatch = false;
        ioLatch = result;
        return result;
    }
    if (reg == 4) {
        uint8_t value;
        if (renderingActive(scanline)) {
            value = oamReadData;
        } else {
            value = oam[oamAddr];
        }
        if ((oamAddr & 3) == 2) {
            value = (uint8_t)(value & 0xE3);
        }
        ioLatch = value;
        return value;
    }
    if (reg == 7) {
        uint8_t value;
        uint16_t addr = (uint16_t)(v & 0x3FFF);
        if ((addr & 0x3F00) == 0x3F00) {
            uint8_t pal = paletteRam[paletteIndex(addr)];
            if ((mask & 0x01) != 0) {
                pal = (uint8_t)(pal & 0x30);
            } else {
                pal = (uint8_t)(pal & 0x3F);
            }
            value = (uint8_t)((ioLatch & 0xC0) | pal);
            ioLatch = value;
            if (ppuBus != 0) {
                ppuBus->setAccessType(PPU_ACCESS_DATA);
            }
            readBuffer = ppuRead((uint16_t)(v & 0x2FFF));
        } else {
            value = readBuffer;
            ioLatch = value;
            if (ppuBus != 0) {
                ppuBus->setAccessType(PPU_ACCESS_DATA);
            }
            readBuffer = ppuRead(addr);
        }
        incrementVramAddress();
        if (ppuBus != 0) {
            ppuBus->observeAddress((uint16_t)(v & 0x3FFF));
        }
        return value;
    }
    return ioLatch;
}

void PpuNes::writeRegister(uint16_t address, uint8_t value) {
    uint8_t reg = (uint8_t)(address & 7);
    ioLatch = value;
    if (reg == 0) {
        if (warmup) {
            return;
        }
        ctrl = value;
        t = (uint16_t)((t & (uint16_t)~0x0C00) | ((uint16_t)(value & 0x03) << 10));
        updateNmiLine();
        return;
    }
    if (reg == 1) {
        if (warmup) {
            return;
        }
        mask = value;
        return;
    }
    if (reg == 2) {
        return;
    }
    if (reg == 3) {
        oamAddr = value;
        return;
    }
    if (reg == 4) {
        if (renderingActive(scanline)) {
            oamAddr = (uint8_t)((oamAddr & 0x03) | (((oamAddr >> 2) + 1) << 2));
        } else {
            uint8_t stored = value;
            if ((oamAddr & 3) == 2) {
                stored = (uint8_t)(stored & 0xE3);
            }
            oam[oamAddr] = stored;
            oamAddr = (uint8_t)(oamAddr + 1);
        }
        return;
    }
    if (reg == 5) {
        if (warmup) {
            return;
        }
        if (!writeLatch) {
            t = (uint16_t)((t & (uint16_t)~0x001F) | (value >> 3));
            fineX = (uint8_t)(value & 0x07);
            writeLatch = true;
        } else {
            t = (uint16_t)((t & (uint16_t)~0x73E0) |
                           ((uint16_t)(value & 0xF8) << 2) |
                           ((uint16_t)(value & 0x07) << 12));
            writeLatch = false;
        }
        return;
    }
    if (reg == 6) {
        if (warmup) {
            return;
        }
        if (!writeLatch) {
            t = (uint16_t)((t & 0x00FF) | ((uint16_t)(value & 0x3F) << 8));
            writeLatch = true;
        } else {
            t = (uint16_t)((t & 0x7F00) | value);
            writeLatch = false;
            vCopyDelay = 1;
            // The PPU address bus reflects the new VRAM address after the
            // second $2006 write. Mappers that watch A12 (MMC3) must see it.
            if (ppuBus != 0) {
                ppuBus->observeAddress((uint16_t)(t & 0x3FFF));
            }
        }
        return;
    }
    if (reg == 7) {
        if (ppuBus != 0) {
            ppuBus->setAccessType(PPU_ACCESS_DATA);
        }
        ppuWrite((uint16_t)(v & 0x3FFF), value);
        incrementVramAddress();
        if (ppuBus != 0) {
            ppuBus->observeAddress((uint16_t)(v & 0x3FFF));
        }
        return;
    }
}

void PpuNes::runBackgroundFetch() {
    if (!renderingActive(scanline)) {
        return;
    }
    bool fetchRegion = (dot >= 1 && dot <= 256) || (dot >= 321 && dot <= 336);
    if (fetchRegion) {
        bgShiftLo = (uint16_t)(bgShiftLo << 1);
        bgShiftHi = (uint16_t)(bgShiftHi << 1);
        atShiftLo = (uint16_t)(atShiftLo << 1);
        atShiftHi = (uint16_t)(atShiftHi << 1);
        int phase = dot & 7;
        if (phase == 1) {
            fetchAddress = tileFetchAddress();
        } else if (phase == 2) {
            if (ppuBus != 0) {
                ppuBus->setAccessType(PPU_ACCESS_BACKGROUND_NAMETABLE);
            }
            ntByte = ppuRead(fetchAddress);
        } else if (phase == 3) {
            fetchAddress = attributeFetchAddress();
        } else if (phase == 4) {
            if (ppuBus != 0) {
                ppuBus->setAccessType(PPU_ACCESS_BACKGROUND_ATTRIBUTE);
            }
            atByte = ppuRead(fetchAddress);
            int shift = ((v & 0x40) ? 4 : 0) | ((v & 0x02) ? 2 : 0);
            atBits = (uint8_t)((atByte >> shift) & 3);
        } else if (phase == 5) {
            fetchAddress = patternFetchAddress();
            if (ppuBus != 0) {
                ppuBus->observeAddress((uint16_t)(fetchAddress & 0x3FFF));
            }
        } else if (phase == 6) {
            if (ppuBus != 0) {
                ppuBus->setAccessType(PPU_ACCESS_BACKGROUND_PATTERN);
            }
            bgLo = ppuRead(fetchAddress);
        } else if (phase == 7) {
            fetchAddress = (uint16_t)(patternFetchAddress() + 8);
            if (ppuBus != 0) {
                ppuBus->observeAddress((uint16_t)(fetchAddress & 0x3FFF));
            }
        } else {
            if (ppuBus != 0) {
                ppuBus->setAccessType(PPU_ACCESS_BACKGROUND_PATTERN);
            }
            bgHi = ppuRead(fetchAddress);
            loadBackgroundShifters();
            incrementCoarseX();
        }
        return;
    }
    if (dot == 337) {
        fetchAddress = tileFetchAddress();
    } else if (dot == 338) {
        if (ppuBus != 0) {
            ppuBus->setAccessType(PPU_ACCESS_BACKGROUND_NAMETABLE);
        }
        ppuRead(fetchAddress);
    } else if (dot == 339) {
        fetchAddress = tileFetchAddress();
    } else if (dot == 340) {
        if (ppuBus != 0) {
            ppuBus->setAccessType(PPU_ACCESS_BACKGROUND_NAMETABLE);
        }
        ppuRead(fetchAddress);
    }
}

void PpuNes::evaluateOperation() {
    if (evalDone) {
        return;
    }
    if (evalOverflowScan) {
        if (evalN >= 64) {
            evalDone = true;
            return;
        }
        int height = (ctrl & 0x20) ? 16 : 8;
        if (spriteInRange(oamReadData, scanline, height)) {
            spriteOverflow = true;
            evalOverflowScan = false;
            evalDone = true;
        } else {
            evalN++;
            evalM = (evalM + 1) & 3;
            if (evalN >= 64) {
                evalDone = true;
            } else {
                evalAddr = evalN * 4 + evalM;
                if (evalAddr > 255) {
                    evalDone = true;
                }
            }
        }
        return;
    }

    if (evalAddr < 0 || evalAddr > 255) {
        evalDone = true;
        return;
    }
    int height = (ctrl & 0x20) ? 16 : 8;
    if (evalByteOffset == 0) {
        if (spriteInRange(oamReadData, scanline, height)) {
            int slot = evalFound;
            if (slot < 8) {
                slotValid[slot] = true;
                bool zero = (evalAddr == 0) || (evalStartAddr != 0 && evalAddr == evalStartAddr);
                slotIsZero[slot] = zero;
                if (slot == 0 && zero) {
                    sprite0OnNextLine = true;
                }
                secondaryOam[slot * 4 + 0] = oamReadData;
                evalSpriteBase = evalAddr;
                evalByteOffset = 1;
                evalAddr++;
            } else {
                evalDone = true;
            }
        } else {
            evalSpriteBase = evalAddr + 4;
            evalAddr = evalSpriteBase;
            if (evalAddr > 255) {
                evalDone = true;
            }
        }
    } else {
        int slot = evalFound;
        uint8_t value = oamReadData;
        if ((evalByteOffset == 2)) {
            value = (uint8_t)(value & 0xE3);
        }
        secondaryOam[slot * 4 + evalByteOffset] = value;
        if (evalByteOffset == 3) {
            evalFound++;
            evalByteOffset = 0;
            evalAddr = evalSpriteBase + 4;
            evalSpriteBase = evalAddr;
            if (evalFound == 8) {
                if (evalAddr > 255) {
                    evalDone = true;
                } else {
                    evalOverflowScan = true;
                    evalN = evalAddr >> 2;
                    evalM = 0;
                    evalAddr = evalN * 4 + evalM;
                    if (evalN >= 64 || evalAddr > 255) {
                        evalDone = true;
                    }
                }
            } else if (evalAddr > 255) {
                evalDone = true;
            }
        } else {
            evalByteOffset++;
            evalAddr++;
        }
    }
}

void PpuNes::runSpriteEvaluation() {
    if (!renderingActive(scanline)) {
        return;
    }
    if (dot == 1) {
        for (int i = 0; i < 32; i++) {
            secondaryOam[i] = 0xFF;
        }
        for (int i = 0; i < 8; i++) {
            slotValid[i] = false;
            slotIsZero[i] = false;
        }
        evalFound = 0;
        evalOverflowScan = false;
        evalDone = false;
        evalPending = false;
        evalStarted = false;
        sprite0OnNextLine = false;
    }
    if (dot >= 1 && dot <= 64) {
        oamReadData = 0xFF;
        return;
    }
    if (dot < 65 || dot > 256) {
        return;
    }
    if (!evalStarted) {
        evalStarted = true;
        evalStartAddr = oamAddr;
        evalAddr = oamAddr;
        evalSpriteBase = oamAddr;
        evalByteOffset = 0;
        evalN = 0;
        evalM = 0;
    }
    if (evalDone) {
        oamReadData = 0xFF;
        evalPending = false;
        return;
    }
    if ((dot & 1) != 0) {
        int address;
        if (evalOverflowScan) {
            if (evalN >= 64) {
                evalDone = true;
                return;
            }
            address = evalN * 4 + evalM;
        } else {
            address = evalAddr;
        }
        if (address < 0 || address > 255) {
            oamReadData = 0xFF;
            evalDone = true;
            evalPending = false;
            return;
        }
        oamReadData = oam[address];
        evalPending = true;
    } else {
        if (evalPending) {
            evalPending = false;
            evaluateOperation();
        } else {
            oamReadData = 0xFF;
        }
    }
}

void PpuNes::runSpriteFetch() {
    if (!renderingActive(scanline)) {
        return;
    }
    if (dot < 257 || dot > 320) {
        return;
    }
    if (dot == 257) {
        for (int i = 0; i < 8; i++) {
            spriteFetchLo[i] = 0;
            spriteFetchHi[i] = 0;
            spriteFetchAttr[i] = 0;
            spriteFetchX[i] = 0;
            spriteFetchValid[i] = false;
        }
    }
    int slot = (dot - 257) / 8;
    int phase = (dot - 257) % 8;
    if (slot < 0 || slot > 7) {
        return;
    }
    if (phase < 4) {
        oamReadData = secondaryOam[slot * 4 + phase];
    } else {
        oamReadData = secondaryOam[slot * 4 + 3];
    }
    if (phase == 0) {
        spriteFetchValid[slot] = false;
    } else if (phase == 1) {
        spriteFetchValid[slot] = slotValid[slot];
    } else if (phase == 2) {
        uint8_t attr = (uint8_t)(secondaryOam[slot * 4 + 2] & 0xE3);
        spriteFetchAttr[slot] = attr;
    } else if (phase == 3) {
        spriteFetchX[slot] = secondaryOam[slot * 4 + 3];
    } else if (phase >= 4) {
        uint8_t sy = secondaryOam[slot * 4 + 0];
        uint8_t tile = secondaryOam[slot * 4 + 1];
        uint8_t attr = (uint8_t)(secondaryOam[slot * 4 + 2] & 0xE3);
        bool valid = slotValid[slot] && scanline >= 0 && scanline < 240;
        int height = (ctrl & 0x20) ? 16 : 8;
        int row = scanline - (int)sy;
        if (row < 0) {
            row = 0;
        }
        if (row >= height) {
            row = height - 1;
        }
        if ((attr & 0x80) != 0) {
            row = height - 1 - row;
        }
        uint16_t address;
        if (height == 8) {
            uint16_t base = (uint16_t)((ctrl & 0x08) ? 0x1000 : 0x0000);
            address = (uint16_t)(base + (uint16_t)tile * 16 + (row & 7));
        } else {
            uint16_t base = (uint16_t)((tile & 1) ? 0x1000 : 0x0000);
            uint16_t tileIndex = (uint16_t)((tile & 0xFE) + ((row & 0x0F) >= 8 ? 1 : 0));
            address = (uint16_t)(base + tileIndex * 16 + (row & 7));
        }
        if ((phase & 1) == 0) {
            // Pattern fetch address appears on the PPU bus on the first dot
            // of the two-dot access; observe it before the data read.
            if (ppuBus != 0) {
                ppuBus->observeAddress((uint16_t)((address + ((phase >= 6) ? 8 : 0)) & 0x3FFF));
            }
        } else {
            if (ppuBus != 0) {
                ppuBus->setAccessType(PPU_ACCESS_SPRITE_PATTERN);
            }
            // Unused sprite slots still perform tile $FF pattern fetches on
            // the PPU bus; MMC3 A12 observation depends on these fetches.
            if (phase == 5) {
                uint8_t value = ppuRead(address);
                spriteFetchLo[slot] = valid ? value : 0;
            } else {
                uint8_t value = ppuRead((uint16_t)(address + 8));
                spriteFetchHi[slot] = valid ? value : 0;
            }
        }
    }
}

void PpuNes::renderPixel(int x) {
    if (scanline < 0 || scanline >= 240 || x < 0 || x >= 256) {
        return;
    }
    bool bgEnabled = (mask & 0x08) != 0;
    bool sprEnabled = (mask & 0x10) != 0;
    uint8_t bgColor = 0;
    uint8_t bgPalette = 0;
    if (bgEnabled && !(x < 8 && (mask & 0x02) == 0)) {
        int shift = 15 - (int)fineX;
        int lo = (int)((bgShiftLo >> shift) & 1);
        int hi = (int)((bgShiftHi >> shift) & 1);
        bgColor = (uint8_t)(lo | (hi << 1));
        if (bgColor != 0) {
            int al = (int)((atShiftLo >> shift) & 1);
            int ah = (int)((atShiftHi >> shift) & 1);
            bgPalette = (uint8_t)(al | (ah << 1));
        }
    }

    uint8_t sprColor = 0;
    uint8_t sprPalette = 0;
    bool sprBehind = false;
    if (sprEnabled && !(x < 8 && (mask & 0x04) == 0)) {
        for (int i = 0; i < 8; i++) {
            if (!spriteValid[i]) {
                continue;
            }
            int sx = (int)spriteX[i];
            if (x >= sx && x < sx + 8) {
                int dx = x - sx;
                int bitIndex = ((spriteAttr[i] & 0x40) != 0) ? dx : (7 - dx);
                int lo = (int)((spriteLo[i] >> bitIndex) & 1);
                int hi = (int)((spriteHi[i] >> bitIndex) & 1);
                uint8_t color = (uint8_t)(lo | (hi << 1));
                if (color != 0) {
                    if (i == 0 && sprite0OnThisLine && bgColor != 0 && x != 255) {
                        if (!sprite0Hit && !pendingSprite0Hit) {
                            pendingSprite0Hit = true;
                        }
                    }
                    sprColor = color;
                    sprPalette = (uint8_t)(spriteAttr[i] & 3);
                    sprBehind = (spriteAttr[i] & 0x20) != 0;
                    break;
                }
            }
        }
    }

    uint8_t pixelIndex;
    if (bgColor == 0 && sprColor == 0) {
        pixelIndex = 0;
    } else if (bgColor == 0) {
        pixelIndex = (uint8_t)(16 + sprPalette * 4 + sprColor);
    } else if (sprColor == 0) {
        pixelIndex = (uint8_t)(bgPalette * 4 + bgColor);
    } else if (sprBehind) {
        pixelIndex = (uint8_t)(bgPalette * 4 + bgColor);
    } else {
        pixelIndex = (uint8_t)(16 + sprPalette * 4 + sprColor);
    }

    if (!bgEnabled && !sprEnabled) {
        uint16_t addr = (uint16_t)(v & 0x3FFF);
        if ((addr & 0x3F00) == 0x3F00) {
            pixelIndex = paletteIndex(addr);
        } else {
            pixelIndex = 0;
        }
    }

    uint8_t color = (uint8_t)(paletteRam[pixelIndex & 0x1F] & 0x3F);
    if ((mask & 0x01) != 0) {
        color = (uint8_t)(color & 0x30);
    }
    int index = scanline * 256 + x;
    framebuffer[index] = pixelIndex;
    framebufferColor[index] = color;
}

void PpuNes::runVisibleOrPreRender() {
    bool active = renderingActive(scanline);
    if (scanline < 240) {
        if (active) {
            runSpriteEvaluation();
        }
        if (dot >= 1 && dot <= 256) {
            renderPixel(dot - 1);
        }
        if (active) {
            runBackgroundFetch();
        }
        if (active && dot >= 257 && dot <= 320) {
            oamAddr = 0;
            runSpriteFetch();
        }
        if (active && dot == 256) {
            incrementY();
        }
        if (active && dot == 257) {
            copyHorizontal();
        }
    } else {
        if (active) {
            runBackgroundFetch();
            if (dot == 256) {
                incrementY();
            }
            if (dot == 257) {
                copyHorizontal();
            }
            if (dot >= 257 && dot <= 320) {
                oamAddr = 0;
                runSpriteFetch();
            }
            if (dot >= 280 && dot <= 304) {
                copyVertical();
            }
        }
    }
}

void PpuNes::runDot() {
    if (dot == 0) {
        if (scanline >= 1 && scanline <= 239) {
            for (int i = 0; i < 8; i++) {
                spriteValid[i] = spriteFetchValid[i];
                spriteLo[i] = spriteFetchLo[i];
                spriteHi[i] = spriteFetchHi[i];
                spriteAttr[i] = spriteFetchAttr[i];
                spriteX[i] = spriteFetchX[i];
            }
            sprite0OnThisLine = sprite0OnNextLine;
        } else {
            for (int i = 0; i < 8; i++) {
                spriteValid[i] = false;
            }
            sprite0OnThisLine = false;
            if (scanline == 0) {
                sprite0OnNextLine = false;
            }
        }
    }

    if (scanline == vblankScanline && dot == 1) {
        if (suppressVblSet) {
            suppressVblSet = false;
        } else {
            vblankFlag = true;
            updateNmiLine();
        }
    }
    if (scanline == preRenderScanline && dot == 1) {
        vblankFlag = false;
        sprite0Hit = false;
        spriteOverflow = false;
        pendingSprite0Hit = false;
        suppressVblSet = false;
        warmup = false;
        updateNmiLine();
    }

    runOamRefresh();

    if (scanline < 240 || scanline == preRenderScanline) {
        runVisibleOrPreRender();
    }
}

void PpuNes::runOamRefresh() {
    // The PAL 2C07 forcibly refreshes OAM during scanlines 265 through 310
    // while rendering is enabled, advancing the OAM address once every two
    // dots except at dot 0.
    if (!pal || !isRenderingEnabled()) {
        return;
    }
    if (scanline < 265 || scanline > 310) {
        return;
    }
    if (dot != 0 && (dot & 1) == 0) {
        oamAddr = (uint8_t)(oamAddr + 1);
    }
}

void PpuNes::finishFrame() {
    frameCount++;
    frameReady = true;
    oddFrame = !oddFrame;
}

void PpuNes::advanceDot() {
    if (oddFrameSkipEnabled && scanline == preRenderScanline && dot == 339 &&
        oddFrame && isRenderingEnabled()) {
        scanline = 0;
        dot = 0;
        finishFrame();
        return;
    }
    dot++;
    if (dot >= 341) {
        dot = 0;
        scanline++;
        if (scanline >= scanlinesPerFrame) {
            scanline = 0;
            finishFrame();
        }
    }
}

void PpuNes::tick() {
    if (vCopyDelay > 0) {
        vCopyDelay--;
        if (vCopyDelay == 0) {
            v = (uint16_t)(t & 0x7FFF);
        }
    }
    if (pendingSprite0Hit) {
        pendingSprite0Hit = false;
        if (!sprite0Hit) {
            sprite0Hit = true;
        }
    }
    runDot();
    advanceDot();
}
