#include "masterclock.hpp"

#include <cstdio>
#include <cstdlib>

void MasterClock::addHardware(Hardware *hardware) {
    if (hardwareCount < MAX_COMPONENTS) {
        components[hardwareCount++] = hardware;
    } else {
        fprintf(stderr, "Error, max components limit reached, review the code\n");
        exit(1);
    }
}

void MasterClock::clock() {
    if (isLeading) {
        leadingEdge();
        isLeading = false;
    } else {
        fallingEdge();
        isLeading = true;
    }
}

void MasterClock::leadingEdge() {
    for (std::size_t i = 0; i < hardwareCount; i++) {
        components[i]->leadingEdgeCommon();
    }
}

void MasterClock::fallingEdge() {
    for (std::size_t i = 0; i < hardwareCount; i++) {
        components[i]->fallingEdgeCommon();
    }
}
