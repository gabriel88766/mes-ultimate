#include "atari_system.hpp"

#include "atari_palette.hpp"

#include <cstring>

AtariSystem::AtariSystem() {
    portAInput = 0xFF;
    portBInput = 0x0B;
    pal = false;
    masterClockRate = 0;
    frameMasterCycles = 0;

    cpu.setBus(&bus);
    bus.setTia(&tia);
    bus.setRiot(&riot);
    bus.setCartridge(&cartridge);
    tia.setRdyCallback([](void *ctx, bool ready) {
        static_cast<Cpu6507 *>(ctx)->setRdy(ready);
    }, &cpu);
    tia.setDivider(1);
    riot.setDivider(3);
    cpu.setDivider(3);
    clock.addHardware(&tia);
    clock.addHardware(&riot);
    clock.addHardware(&cpu);
    applyRegion();
    resetSystem();
}

void AtariSystem::applyRegion() {
    tia.setPal(pal);
    masterClockRate = pal ? 3546894LL : 3579545LL;
    frameMasterCycles = pal ? 71136LL : 59736LL;
}

void AtariSystem::resetSystem() {
    riot.reset();
    tia.reset();
    memset(tia.lastWritten, 0, sizeof(tia.lastWritten));
    cartridge.reset();
    portAInput = 0xFF;
    portBInput = 0x0B;
    riot.setPortAInput(portAInput);
    riot.setPortBInput(portBInput);
    tia.setFireButton(0, false);
    tia.setFireButton(1, false);
    cpu.reset();
}

bool AtariSystem::loadRom(const char *path) {
    if (!cartridge.loadFile(path)) {
        return false;
    }
    resetSystem();
    return true;
}

void AtariSystem::reset() {
    resetSystem();
}

bool AtariSystem::loadData(const uint8_t *data, size_t size) {
    if (!cartridge.loadData(data, size)) {
        return false;
    }
    resetSystem();
    return true;
}

bool AtariSystem::loadDataWithMapper(const uint8_t *data, size_t size, int mapper) {
    if (!cartridge.loadDataWithMapper(data, size, mapper)) {
        return false;
    }
    resetSystem();
    return true;
}

const char *AtariSystem::getError() const {
    return cartridge.getError();
}

int AtariSystem::getWidth() const {
    return 160;
}

int AtariSystem::getHeight() const {
    return pal ? 228 : 192;
}

void AtariSystem::setSampleRate(int rate) {
    tia.setSampleRate(rate);
}

int AtariSystem::readSamples(int16_t *out, int maxSamples) {
    return tia.readSamples(out, maxSamples);
}

bool AtariSystem::usesMasterClock() const {
    return true;
}

int64_t AtariSystem::getMasterClockRate() const {
    return masterClockRate;
}

int64_t AtariSystem::getFrameMasterCycles() const {
    return frameMasterCycles;
}

void AtariSystem::clockMasterCycle() {
    clock.clock();
    clock.clock();
}

bool AtariSystem::isFrameReady() const {
    return tia.isFrameReady();
}

void AtariSystem::clearFrameReady() {
    tia.clearFrameReady();
}

void AtariSystem::renderFrame(uint8_t *pixels, int stride) const {
    AtariPaletteRegion region = pal ? ATARI_PALETTE_PAL : ATARI_PALETTE_NTSC;
    int height = pal ? 228 : 192;
    for (int y = 0; y < height; y++) {
        uint8_t *line = pixels + (size_t)y * (size_t)stride;
        for (int x = 0; x < 160; x++) {
            uint8_t colorIndex = tia.getColorIndex(x, y);
            uint32_t rgb = atariPaletteColor(region, colorIndex);
            line[x * 3 + 0] = (uint8_t)((rgb >> 16) & 0xFF);
            line[x * 3 + 1] = (uint8_t)((rgb >> 8) & 0xFF);
            line[x * 3 + 2] = (uint8_t)(rgb & 0xFF);
        }
    }
}

void AtariSystem::setButton(EmulatorButton button, bool pressed) {
    switch (button) {
    case EMU_BUTTON_A:
        tia.setFireButton(0, pressed);
        break;
    case EMU_BUTTON_B:
        tia.setFireButton(1, pressed);
        break;
    case EMU_BUTTON_SELECT:
        if (pressed) {
            portBInput = (uint8_t)(portBInput & (uint8_t)~0x02);
        } else {
            portBInput = (uint8_t)(portBInput | 0x02);
        }
        riot.setPortBInput(portBInput);
        break;
    case EMU_BUTTON_START:
        if (pressed) {
            portBInput = (uint8_t)(portBInput & (uint8_t)~0x01);
        } else {
            portBInput = (uint8_t)(portBInput | 0x01);
        }
        riot.setPortBInput(portBInput);
        break;
    case EMU_BUTTON_UP:
        if (pressed) {
            portAInput = (uint8_t)(portAInput & (uint8_t)~0x10);
        } else {
            portAInput = (uint8_t)(portAInput | 0x10);
        }
        riot.setPortAInput(portAInput);
        break;
    case EMU_BUTTON_DOWN:
        if (pressed) {
            portAInput = (uint8_t)(portAInput & (uint8_t)~0x20);
        } else {
            portAInput = (uint8_t)(portAInput | 0x20);
        }
        riot.setPortAInput(portAInput);
        break;
    case EMU_BUTTON_LEFT:
        if (pressed) {
            portAInput = (uint8_t)(portAInput & (uint8_t)~0x40);
        } else {
            portAInput = (uint8_t)(portAInput | 0x40);
        }
        riot.setPortAInput(portAInput);
        break;
    case EMU_BUTTON_RIGHT:
        if (pressed) {
            portAInput = (uint8_t)(portAInput & (uint8_t)~0x80);
        } else {
            portAInput = (uint8_t)(portAInput | 0x80);
        }
        riot.setPortAInput(portAInput);
        break;
    default:
        break;
    }
}

void AtariSystem::releaseInput() {
    portAInput = 0xFF;
    portBInput = 0x0B;
    riot.setPortAInput(portAInput);
    riot.setPortBInput(portBInput);
    tia.setFireButton(0, false);
    tia.setFireButton(1, false);
}

bool AtariSystem::isPal() const {
    return pal;
}

void AtariSystem::setPal(bool value) {
    if (pal == value) {
        return;
    }
    pal = value;
    applyRegion();
}

Cpu6507 &AtariSystem::getCpu() {
    return cpu;
}

Tia &AtariSystem::getTia() {
    return tia;
}

Riot6532 &AtariSystem::getRiot() {
    return riot;
}

uint8_t AtariSystem::peek(uint16_t address) {
    uint16_t addr = (uint16_t)(address & 0x1FFF);
    if ((addr & 0x1000) != 0) {
        return cartridge.read((uint16_t)(addr & 0x0FFF));
    }
    if ((addr & 0x0080) == 0) {
        return 0;
    }
    if ((addr & 0x0200) == 0) {
        return riot.readRam((uint8_t)(addr & 0x7F));
    }
    return 0;
}

void AtariSystem::stepCpu() {
    for (int i = 0; i < 6; i++) {
        clock.clock();
    }
}

void AtariSystem::stepTia() {
    clock.clock();
    clock.clock();
}

void AtariSystem::stepScanline() {
    do {
        clock.clock();
        clock.clock();
    } while (tia.getDot() != 0);
}

void AtariSystem::stepFrame() {
    if (tia.isFrameReady()) {
        tia.clearFrameReady();
    }
    while (!tia.isFrameReady()) {
        clock.clock();
        clock.clock();
    }
}
