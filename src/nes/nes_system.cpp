#include "nes_system.hpp"

#include "nes_palette.hpp"

NesSystem::NesSystem() {
    buttons = 0;
    pal = false;
    apuIrq = false;
    cartridgeIrq = false;
    masterClockRate = 0;
    frameMasterCycles = 0;

    cpu.setBus(&bus);
    cpu.setDecimalEnabled(false);
    bus.setPpu(&ppu);
    bus.setApu(&apu);
    bus.setOamDma(&dma);
    bus.setCartridgeBus(&cartridge);
    dma.setApu(&apu);
    dma.setBus(&bus);
    dma.setCpu(&cpu);
    dma.setPpu(&ppu);
    ppu.setPpuBus(cartridge.getPpuBus());
    ppu.setMirroring(cartridge.getMirroring());
    cartridge.setPpu(&ppu);
    cartridge.setCpu(&cpu);
    clock.addHardware(&cpu);
    clock.addHardware(&ppu);
    clock.addHardware(&apu);
    clock.addHardware(&dma);
    clock.addHardware(&cartridge);
    ppu.setNmiCallback([](void *ctx, bool asserted) {
        static_cast<Cpu6502 *>(ctx)->setNmi(asserted);
    }, &cpu);
    apu.setIrqCallback([](void *ctx, bool asserted) {
        NesSystem *system = static_cast<NesSystem *>(ctx);
        system->apuIrq = asserted;
        system->cpu.setIrq(system->apuIrq || system->cartridgeIrq);
    }, this);
    cartridge.setIrqCallback([](void *ctx, bool asserted) {
        NesSystem *system = static_cast<NesSystem *>(ctx);
        system->cartridgeIrq = asserted;
        system->cpu.setIrq(system->apuIrq || system->cartridgeIrq);
    }, this);
    apu.setExpansionAudioCallback([](void *ctx) {
        return static_cast<CartridgeNes *>(ctx)->getExpansionAudioMix();
    }, &cartridge);
    bus.setControllerButtons(0, 0);
    bus.setControllerButtons(1, 0);
    applyRegion();
    cpu.reset();
}

void NesSystem::applyRegion() {
    ppu.setPal(pal);
    apu.setPal(pal);
    ppu.setDivider(pal ? 5 : 4);
    cpu.setDivider(pal ? 16 : 12);
    dma.setDivider(pal ? 16 : 12);
    apu.setDivider(pal ? 16 : 12);
    cartridge.setDivider(pal ? 16 : 12);
    masterClockRate = pal ? 26601712LL : 21477272LL;
    frameMasterCycles = pal ? 531960LL : 357368LL;
}

bool NesSystem::loadRom(const char *path) {
    if (!cartridge.loadFile(path)) {
        return false;
    }
    reset();
    return true;
}

void NesSystem::reset() {
    bus.reset();
    apu.reset();
    cpu.reset();
    ppu.reset();
    ppu.setMirroring(cartridge.getMirroring());
    buttons = 0;
    bus.setControllerButtons(0, 0);
}

const char *NesSystem::getError() const {
    return cartridge.getError();
}

int NesSystem::getWidth() const {
    return 256;
}

int NesSystem::getHeight() const {
    return 240;
}

void NesSystem::setSampleRate(int rate) {
    apu.setSampleRate(rate);
}

int NesSystem::readSamples(int16_t *out, int maxSamples) {
    return apu.readSamples(out, maxSamples);
}

bool NesSystem::usesMasterClock() const {
    return true;
}

int64_t NesSystem::getMasterClockRate() const {
    return masterClockRate;
}

int64_t NesSystem::getFrameMasterCycles() const {
    return frameMasterCycles;
}

void NesSystem::clockMasterCycle() {
    clock.clock();
    clock.clock();
}

bool NesSystem::isFrameReady() const {
    return ppu.isFrameReady();
}

void NesSystem::clearFrameReady() {
    ppu.clearFrameReady();
}

void NesSystem::renderFrame(uint8_t *pixels, int stride) const {
    NesPaletteRegion region = ppu.isPal() ? NES_PALETTE_PAL : NES_PALETTE_NTSC;
    uint8_t emphasis = (uint8_t)((ppu.getMask() >> 5) & 0x07);
    for (int y = 0; y < 240; y++) {
        uint8_t *line = pixels + (size_t)y * (size_t)stride;
        for (int x = 0; x < 256; x++) {
            uint8_t colorIndex = (uint8_t)(ppu.getPixelColor(x, y) & 0x3F);
            uint32_t rgb = nesPaletteColor(region, colorIndex, emphasis);
            line[x * 3 + 0] = (uint8_t)((rgb >> 16) & 0xFF);
            line[x * 3 + 1] = (uint8_t)((rgb >> 8) & 0xFF);
            line[x * 3 + 2] = (uint8_t)(rgb & 0xFF);
        }
    }
}

void NesSystem::setButton(EmulatorButton button, bool pressed) {
    uint8_t bit = 0;
    switch (button) {
    case EMU_BUTTON_A:
        bit = CONTROLLER_A;
        break;
    case EMU_BUTTON_B:
        bit = CONTROLLER_B;
        break;
    case EMU_BUTTON_SELECT:
        bit = CONTROLLER_SELECT;
        break;
    case EMU_BUTTON_START:
        bit = CONTROLLER_START;
        break;
    case EMU_BUTTON_UP:
        bit = CONTROLLER_UP;
        break;
    case EMU_BUTTON_DOWN:
        bit = CONTROLLER_DOWN;
        break;
    case EMU_BUTTON_LEFT:
        bit = CONTROLLER_LEFT;
        break;
    case EMU_BUTTON_RIGHT:
        bit = CONTROLLER_RIGHT;
        break;
    default:
        return;
    }
    if (pressed) {
        buttons = (uint8_t)(buttons | bit);
    } else {
        buttons = (uint8_t)(buttons & (uint8_t)~bit);
    }
    bus.setControllerButtons(0, buttons);
}

void NesSystem::releaseInput() {
    buttons = 0;
    bus.setControllerButtons(0, 0);
}

bool NesSystem::isPal() const {
    return pal;
}

void NesSystem::setPal(bool value) {
    if (pal == value) {
        return;
    }
    pal = value;
    applyRegion();
}
