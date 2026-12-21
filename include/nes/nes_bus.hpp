#pragma once

#include <cstdint>
#include "bus.hpp"
#include "ppu_nes.hpp"
#include "oam_dma.hpp"
#include "nes_controller.hpp"

class ApuNes;

class NesBus : public Bus {
public:
    NesBus();
    void setPpu(PpuNes *newPpu);
    void setApu(ApuNes *newApu);
    void setOamDma(OamDma *newDma);
    void setCartridgeBus(Bus *newCartridge);
    void setControllerButtons(int port, uint8_t buttons);
    uint8_t getControllerButtons(int port) const;
    void reset();
    uint8_t read(uint16_t address);
    void write(uint16_t address, uint8_t value);
    uint8_t *getRam();

private:
    uint8_t openBus;
    uint8_t ram[2048];
    PpuNes *ppu;
    ApuNes *apu;
    OamDma *dma;
    Bus *cartridge;
    NesController controllers[2];
};
