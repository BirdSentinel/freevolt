#pragma once
#include <cmath>
// Keep road decals visible almost to the track's own far plane. The old
// independent 24,000-unit ceiling hid them even on long-view tracks.
inline float FrDecalVisibility(float distance, float farClip) {
    const float end = farClip;
    const float start = end * .9f;
    if (distance <= start)
        return 1.f;
    if (distance >= end || end <= 0)
        return 0.f;
    const float t = (distance - start) / (end - start);
    return 1.f - t * t * (3.f - 2.f * t);
}
// Screen-projected decals have float forward depth, while the world uses
// precise reversed depth. Bias by one representable step toward the camera
// so distant road markings do not sink into their coplanar road surface.
inline float FrDecalDepth(float depth) {
    return depth > 0.f ? std::nextafter(depth, 0.f) : depth;
}

template <class Vertex> inline void FrAlignDecal(Vertex& vertex) {
    // Canvas adds the legacy half-pixel correction, but these positions were
    // projected with the same camera as native world geometry. Cancel it:
    // on a receding road a half-pixel shift moves the decal behind the road,
    // far beyond what a floating-point depth bias can safely compensate for.
    vertex.sx -= .5f;
    vertex.sy -= .5f;
    vertex.sz = FrDecalDepth(vertex.sz);
}
