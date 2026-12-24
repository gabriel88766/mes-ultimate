#pragma once

#include <cstdint>
#include "hardware.hpp"

class Riot6532 : public Hardware {
public:
    Riot6532();
    void reset();
    void tick();
    uint8_t readRam(uint8_t offset) const;
    void writeRam(uint8_t offset, uint8_t value);
    uint8_t read(uint16_t address);
    void write(uint16_t address, uint8_t value);
    void setPortAInput(uint8_t value);
    uint8_t getPortAInput() const;
    void setPortBInput(uint8_t value);
    uint8_t getPortBInput() const;
    uint8_t getTimerValue() const;
    int getTimerInterval() const;
    bool isTimerHighSpeed() const;
    bool getTimerFlag() const;
    bool getPa7Flag() const;

protected:
    void leadingEdge();
    void fallingEdge();

private:
    uint8_t ram[128];
    uint8_t portAOut;
    uint8_t portADdr;
    uint8_t portBOut;
    uint8_t portBDdr;
    uint8_t portAInput;
    uint8_t portBInput;
    uint8_t timerValue;
    int timerInterval;
    int timerPrescaler;
    bool timerHighSpeed;
    bool timerFlagEnabled;
    bool timerFlag;
    bool pa7FlagEnabled;
    bool pa7Flag;
    bool pa7PositiveEdge;
    bool pa7Previous;

    uint8_t effectivePortA() const;
    uint8_t effectivePortB() const;
    void decrementTimer();
    void updatePa7();
};
