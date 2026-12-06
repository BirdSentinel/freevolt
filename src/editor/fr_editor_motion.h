#pragma once
#include <algorithm>
#include <cmath>

namespace fr_editor {
// Every coin owns its phase. Deselection finishes the current turn at the
// resting back face; reselecting mid-turn continues without a frame jump.
struct MenuCoin {
    float phase = 0;
    void advance(float dt, bool selected) {
        const float step = (std::max)(0.f, dt) * 16.f;
        if (selected)
            phase = std::fmod(phase + step, 16.f);
        else if (phase > 0)
            phase = phase + step >= 16.f ? 0.f : phase + step;
    }
    int frame() const {
        return (8 - int(phase) + 16) % 16;
    }
};
inline float cameraBlend(float dt) {
    return 1.f - std::exp(-12.f * (std::max)(0.f, dt));
}
} // namespace fr_editor
