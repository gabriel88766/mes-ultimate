#pragma once

#include <cstdint>

class Hardware {
private:
    uint32_t clock_divider;
    uint32_t clock_counter;
protected:
    virtual void leadingEdge() = 0;
    virtual void fallingEdge() = 0;
public:
    virtual ~Hardware() {}
    Hardware() : clock_divider(1), clock_counter(1) {}
    void leadingEdgeCommon();
    void fallingEdgeCommon();
    void setDivider(uint32_t divider);
};
