#pragma once
#pragma push_macro("bool")
#undef bool
#include <cmath>

// Original light speeds describe a chance per 60 Hz update, not per rendered frame.
class FrLightFlickerClock {
public:
    unsigned advance(double seconds) {
        if (!(seconds > 0) || !std::isfinite(seconds)) return 0;
        ticks += seconds * 60.0;
        const auto count = static_cast<unsigned>(ticks);
        ticks -= count;
        return count;
    }
    void reset() { ticks = 0; }
private:
    double ticks = 0;
};
#pragma pop_macro("bool")
