#pragma once
#include <algorithm>
#include <cstdint>

namespace fr_net {
// Remote physics continues locally, with bounded prediction from owner updates.
inline float remoteAdvance(uint64_t ageMs) {
    return std::min(.15f, float(ageMs) * .001f);
}
inline bool remoteContactAllowed(uint64_t ageMs, bool ownerAllows) {
    return ownerAllows && ageMs < 500;
}

// Reconciliation must not push a body through an existing contact. Preserve
// tangential motion and corrections away from the surface (including corners).
inline void removeInwardCorrection(float* delta, const float* normal) {
    float dot = 0, norm = 0;
    for (int j = 0; j < 3; ++j) {
        dot += delta[j] * normal[j];
        norm += normal[j] * normal[j];
    }
    if (dot < 0 && norm > 1e-8f)
        for (int j = 0; j < 3; ++j)
            delta[j] -= dot * normal[j] / norm;
}
} // namespace fr_net
