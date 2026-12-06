#pragma once

#include <algorithm>
#include <cmath>

// Input/output use the engine's signed 127-step control range; velocity and
// angular velocity are in engine units and radians/second, respectively.
struct FrYawFeedbackResult {
    float speed;
    int gain, correction, output;
};

inline FrYawFeedbackResult FrEvaluateYawFeedback(int input, float velocityX, float velocityZ, float yawRate) {
    const float speed = std::sqrt(std::fma(velocityZ, velocityZ, velocityX * velocityX));
    const int gain = 8 + static_cast<int>(std::min(speed, 3840.f)) / 128;
    // Truncate the correction BEFORE subtracting, as FCVTZS does in the patch.
    // Bound it before conversion to avoid integer overflow at extreme rates.
    const int correction = static_cast<int>(std::clamp(yawRate * gain, -254.f, 254.f));
    return {speed, gain, correction, std::clamp(input - correction, -127, 127)};
}

inline int FrYawFeedbackSteering(int input, float velocityX, float velocityZ, float yawRate) {
    return FrEvaluateYawFeedback(input, velocityX, velocityZ, yawRate).output;
}
