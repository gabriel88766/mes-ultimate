#include "nes_controller.hpp"

NesController::NesController() {
    buttons = 0;
    shift = 0;
    strobe = false;
}

void NesController::setButtons(uint8_t newButtons) {
    buttons = newButtons;
    if (strobe) {
        shift = buttons;
    }
}

uint8_t NesController::getButtons() const {
    return buttons;
}

void NesController::setStrobe(bool high) {
    strobe = high;
    if (high) {
        shift = buttons;
    }
}

uint8_t NesController::readBit() {
    if (strobe) {
        shift = buttons;
        return (uint8_t)(shift & 1);
    }
    uint8_t value = (uint8_t)(shift & 1);
    shift = (uint8_t)((shift >> 1) | 0x80);
    return value;
}
