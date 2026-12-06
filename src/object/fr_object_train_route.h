#pragma once
#include <algorithm>
namespace fr_train {
constexpr float fadeStart = 3000.f;
constexpr float fadeEnd = 4000.f;
constexpr float runOut = 4600.f;
inline float cycleLength(float edge) { return edge + runOut; }
// Signed distance from the entry-side route origin along the route, evaluated per mesh vertex.
inline float opacity(float distance, float edge) {
    const auto smooth=[](float value) {
        const float x=std::clamp(value,0.f,1.f);
        return x*x*(3.f-2.f*x);
    };
    return (std::min)(smooth((distance-(runOut-fadeEnd))/(fadeEnd-fadeStart)),smooth((edge+fadeEnd-distance)/(fadeEnd-fadeStart)));
}
}
