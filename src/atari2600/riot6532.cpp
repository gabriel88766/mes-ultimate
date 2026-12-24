#include "riot6532.hpp"

#include <cstring>

static const int RIOT_INTERVALS[4] = { 1, 8, 64, 1024 };

Riot6532::Riot6532() {
    reset();
}

void Riot6532::reset() {
    memset(ram, 0, sizeof(ram));
    portAOut = 0;
    portADdr = 0;
    portBOut = 0;
    portBDdr = 0;
    portAInput = 0xFF;
    portBInput = 0x0B;
    timerValue = 0;
    timerInterval = 1;
    timerPrescaler = 1;
    timerHighSpeed = false;
    timerFlagEnabled = false;
    timerFlag = false;
    pa7FlagEnabled = false;
    pa7Flag = false;
    pa7PositiveEdge = false;
    pa7Previous = true;
}

uint8_t Riot6532::readRam(uint8_t offset) const {
    return ram[offset & 0x7F];
}

void Riot6532::writeRam(uint8_t offset, uint8_t value) {
    ram[offset & 0x7F] = value;
}

uint8_t Riot6532::effectivePortA() const {
    return (uint8_t)((portAOut & portADdr) | (portAInput & (uint8_t)~portADdr));
}

uint8_t Riot6532::effectivePortB() const {
    return (uint8_t)((portBOut & portBDdr) | (portBInput & (uint8_t)~portBDdr));
}

void Riot6532::setPortAInput(uint8_t value) {
    portAInput = value;
}

uint8_t Riot6532::getPortAInput() const {
    return portAInput;
}

void Riot6532::setPortBInput(uint8_t value) {
    portBInput = value;
}

uint8_t Riot6532::getPortBInput() const {
    return portBInput;
}

void Riot6532::decrementTimer() {
    if (timerValue == 0) {
        timerValue = 0xFF;
        if(timerFlagEnabled) timerFlag = true;
        timerHighSpeed = true;
    } else {
        timerValue = (uint8_t)(timerValue - 1);
    }
}

void Riot6532::updatePa7() {
    bool level = (effectivePortA() & 0x80) != 0;
    if (level != pa7Previous) {
        if ((pa7PositiveEdge && level) || (!pa7PositiveEdge && !level)) {
            if(pa7FlagEnabled) pa7Flag = true;
        }
    }
    pa7Previous = level;
}

void Riot6532::tick() {
    updatePa7();
    if (timerHighSpeed) {
        decrementTimer();
        return;
    }
    timerPrescaler--;
    if (timerPrescaler <= 0) {
        timerPrescaler = timerInterval;
        decrementTimer();
    }
}

uint8_t Riot6532::read(uint16_t address) {
    uint8_t reg = (uint8_t)(address & 0x1F);
    if ((reg & 0x04) == 0) {
        switch (reg & 0x03) {
        case 0:
            return effectivePortA();
        case 1:
            return portADdr;
        case 2:
            return effectivePortB();
        default:
            return portBDdr;
        }
    }
    if ((reg & 0x05) == 0x04) {
        uint8_t value = timerValue;
        timerFlag = false;
        timerFlagEnabled = reg & 0x08;
        // timerHighSpeed = false; //Not found in datasheet
        return value;
    }
    uint8_t value = 0;
    if ((reg & 0x05) == 0x05){
         if (timerFlag) value |= 0x80;
        if (pa7Flag) value |= 0x40;
        pa7Flag = false;
    }
    
    return value;
}

void Riot6532::write(uint16_t address, uint8_t value) {
    uint8_t reg = (uint8_t)(address & 0x1F);
    if ((reg & 0x04) == 0) {
        switch (reg & 0x03) {
        case 0:
            portAOut = value;
            break;
        case 1:
            portADdr = value;
            break;
        case 2:
            portBOut = value;
            break;
        default:
            portBDdr = value;
            break;
        }
        return;
    }
    if ((reg & 0x14) == 0x14) {
        timerInterval = RIOT_INTERVALS[reg & 0x03];
        timerValue = value;
        timerFlagEnabled = reg & 0x08;
        timerFlag = false;
        timerHighSpeed = false;
        timerPrescaler = timerInterval;
        decrementTimer();
        return;
    }
    if((reg & 0x14) == 0x04){
        pa7FlagEnabled = (reg & 0x02) != 0;
        pa7PositiveEdge = (reg & 0x01) != 0;
    }
}

uint8_t Riot6532::getTimerValue() const {
    return timerValue;
}

int Riot6532::getTimerInterval() const {
    return timerInterval;
}

bool Riot6532::isTimerHighSpeed() const {
    return timerHighSpeed;
}

bool Riot6532::getTimerFlag() const {
    return timerFlag;
}

bool Riot6532::getPa7Flag() const {
    return pa7Flag;
}

void Riot6532::leadingEdge() {
}

void Riot6532::fallingEdge() {
    tick();
}
