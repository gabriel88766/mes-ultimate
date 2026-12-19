#include "hardware.hpp"

#include <cstdio>
#include <cstdlib>

void Hardware::leadingEdgeCommon() {
    if (clock_divider == clock_counter) {
        leadingEdge();
    }
}

void Hardware::fallingEdgeCommon() {
    if (clock_divider == clock_counter) {
        fallingEdge();
        clock_counter = 1;
    } else {
        clock_counter++;
    }
}

void Hardware::setDivider(uint32_t divider) {
    if (divider < 1) {
        fprintf(stderr, "Divider should not be less than 1\n");
        exit(1);
    }
    clock_divider = divider;
    clock_counter = 1;
}
