#pragma once

#include <cstddef>
#include "hardware.hpp"

const int MAX_COMPONENTS = 20;

class MasterClock {
private:
    void leadingEdge();
    void fallingEdge();
    bool isLeading;
    std::size_t hardwareCount;
    Hardware *components[MAX_COMPONENTS];
public:
    MasterClock() : isLeading(true), hardwareCount(0) {}
    void clock();
    void addHardware(Hardware *hardware);
};
