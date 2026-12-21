#pragma once

#include <cstdint>

// Standard NES controller report bits, in the order read from $4016/$4017.
enum ControllerButton {
    CONTROLLER_A = 0x01,
    CONTROLLER_B = 0x02,
    CONTROLLER_SELECT = 0x04,
    CONTROLLER_START = 0x08,
    CONTROLLER_UP = 0x10,
    CONTROLLER_DOWN = 0x20,
    CONTROLLER_LEFT = 0x40,
    CONTROLLER_RIGHT = 0x80
};

class NesController {
public:
    NesController();
    void setButtons(uint8_t newButtons);
    uint8_t getButtons() const;
    void setStrobe(bool high);
    uint8_t readBit();

private:
    uint8_t buttons;
    uint8_t shift;
    bool strobe;
};
