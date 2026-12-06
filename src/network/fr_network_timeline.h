#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>

namespace fr_net {
// Advance on the render clock, never restart a lerp when a packet arrives.
// A bounded delay absorbs packet jitter; short outages extrapolate at most 100ms.
template <class T> class Timeline {
  public:
    struct Sample {
        double time;
        T value;
    };
    std::deque<Sample> samples;
    double cursor = 0, delay = 100, jitter = 0;
    uint64_t arrival = 0;
    void clear() {
        samples.clear();
        cursor = 0;
        delay = 100;
        jitter = 0;
        arrival = 0;
    }
    bool push(double stamp, uint64_t received, T value) {
        if (!samples.empty() && stamp <= samples.back().time)
            return false;
        if (samples.empty())
            cursor = stamp - delay;
        else {
            const double interval = stamp - samples.back().time;
            jitter += (std::abs(double(received - arrival) - interval) - jitter) * .1;
            delay = std::clamp(66. + jitter * 2., 66., 180.);
        }
        arrival = received;
        samples.push_back({stamp, std::move(value)});
        while (samples.size() > 64)
            samples.pop_front();
        return true;
    }
    void advance(double milliseconds) {
        if (samples.empty())
            return;
        const double desired = samples.back().time - delay;
        const double rate = std::clamp(1. + (desired - cursor) * .002, .9, 1.1);
        cursor = std::min(cursor + std::clamp(milliseconds, 0., 100.) * rate, samples.back().time + 100.);
        while (samples.size() > 2 && samples[1].time <= cursor)
            samples.pop_front();
    }
    const Sample& first() const {
        return samples.front();
    }
    const Sample& second() const {
        return samples.size() > 1 ? samples[1] : samples.front();
    }
    double fraction() const {
        const auto& a = first();
        const auto& b = second();
        return b.time > a.time ? std::clamp((cursor - a.time) / (b.time - a.time), 0., 1.) : 1.;
    }
    double extrapolation() const {
        return std::clamp(cursor - second().time, 0., 100.) * .001;
    }
};
inline float smoothFactor(float dt, float rate) {
    return 1.f - std::exp(-std::clamp(dt, 0.f, .1f) * rate);
}
inline void interpolateRotation(const float* a, const float* b, float t, float* out) {
    float dot = 0, na = 0, nb = 0;
    for (int i = 0; i < 4; ++i) {
        na += a[i] * a[i];
        nb += b[i] * b[i];
    }
    const float ia = 1.f / std::sqrt(std::max(na, 1e-12f)), ib = 1.f / std::sqrt(std::max(nb, 1e-12f));
    for (int i = 0; i < 4; ++i)
        dot += a[i] * ia * b[i] * ib;
    const float sign = dot < 0 ? -1.f : 1.f;
    dot = std::clamp(std::abs(dot), 0.f, 1.f);
    float wa = 1.f - t, wb = t;
    if (dot < .9995f) {
        const float angle = std::acos(dot), denom = std::sin(angle);
        wa = std::sin((1 - t) * angle) / denom;
        wb = std::sin(t * angle) / denom;
    }
    float result[4], norm = 0;
    for (int i = 0; i < 4; ++i) {
        result[i] = a[i] * ia * wa + b[i] * ib * wb * sign;
        norm += result[i] * result[i];
    }
    norm = 1.f / std::sqrt(std::max(norm, 1e-12f));
    for (int i = 0; i < 4; ++i)
        out[i] = result[i] * norm;
}
inline float hermite(float a, float va, float b, float vb, float t, float seconds) {
    const float t2 = t * t, t3 = t2 * t;
    return (2 * t3 - 3 * t2 + 1) * a + (t3 - 2 * t2 + t) * seconds * va + (-2 * t3 + 3 * t2) * b +
           (t3 - t2) * seconds * vb;
}
} // namespace fr_net
