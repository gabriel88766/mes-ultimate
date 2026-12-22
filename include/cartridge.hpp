#pragma once

#include <cstddef>
#include <cstdint>

class Cartridge {
public:
    virtual ~Cartridge() {}
    virtual bool loadFile(const char *path) = 0;
    virtual bool loadData(const uint8_t *data, size_t size) = 0;
    virtual bool isLoaded() const = 0;
    virtual const char *getError() const = 0;
};
