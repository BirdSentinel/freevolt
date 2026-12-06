#pragma once
#pragma push_macro("bool")
#undef bool
#include <cstdint>
// Native Vulkan resource identity plus asset lifetime metadata.
class FrTexture {
  public:
    void (*onDestroy)(FrTexture*) = nullptr;
    ~FrTexture() {
        if (onDestroy)
            onDestroy(this);
    }
    unsigned id = 0, width = 0, height = 0;
    bool linearCoordinates = false;
    bool repeat = false;
    uint32_t references = 1;
    uint32_t AddRef() {
        return ++references;
    }
    uint32_t Release() {
        const auto remaining = --references;
        if (!remaining)
            delete this;
        return remaining;
    }
};

#pragma pop_macro("bool")
