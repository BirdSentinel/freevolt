//-----------------------------------------------------------------------------
// File: fr_render_boat_wake.cpp
//
// Desc: Foam wakes behind boats, after the draft code's boat wake. Each boat
//       leaves three world-space trails on the water: one from each bow
//       shoulder that spreads outwards, and a broad propeller wash behind the
//       stern. Samples are emitted along the travelled path, drift, widen and
//       fade. Each trail is drawn as a raised, lit wave ridge textured with
//       procedural foam, and stays attached to the hull every frame.
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#include <algorithm>
#include <cmath>
#include <vector>
#include "race/fr_race_boat_runtime.h"
#include "render/fr_render_canvas.h"
#include "render/fr_render_decal_projection.h"
#include "render/fr_render_frame.h"
#include "render/fr_render_textures.h"
#include "system/fr_system_graphics_device.h"
// The engine headers define min/max/abs macros that break std::min/std::max.
#undef min
#undef max
#undef abs

namespace {

constexpr int kLaneCount = 48;
constexpr int kSampleCount = 80;
constexpr float kLifetime = 2.8f;
constexpr float kSurfaceLift = 1.5f; // draw just above the water (Y is down)

struct WakeSample {
    FrVector3 pos, right, drift;
    BOUNDING_BOX water;
    float age, strength, width, speed;
    float distance; // travelled along the lane, for the foam texture
    float oil;      // oil slick tint of the boat when the sample was emitted
    long joined;    // connects to the previous sample of the lane
};

struct WakeLane {
    const void* owner = nullptr;
    int side = 0;
    int head = 0;  // index of the newest sample
    int count = 0; // number of live samples
    WakeSample samples[kSampleCount];
};

WakeLane lanes[kLaneCount];

WakeSample& newest(WakeLane& lane, int i) {
    return lane.samples[(lane.head - i + kSampleCount) % kSampleCount];
}

WakeLane* laneFor(const void* owner, int side) {
    WakeLane* freeLane = nullptr;
    for (auto& lane : lanes) {
        if (lane.owner == owner && lane.side == side)
            return &lane;
        if (!freeLane && !lane.count)
            freeLane = &lane;
    }
    if (!freeLane)
        return nullptr;
    freeLane->owner = owner;
    freeLane->side = side;
    freeLane->head = freeLane->count = 0;
    return freeLane;
}

// Hull-relative origin of a trail: bow shoulders, or behind the stern.
FrVector3 wakeOrigin(const BBOX& hull, int side) {
    FrVector3 point;
    point.v[X] = side < 0 ? hull.XMin : side > 0 ? hull.XMax : (hull.XMin + hull.XMax) * 0.5f;
    point.v[Y] = hull.YMax * 0.35f;
    point.v[Z] = side ? hull.ZMin + (hull.ZMax - hull.ZMin) * 0.85f : hull.ZMin - 5;
    return point;
}

FrVector3 toWorld(const FrMatrix3& mat, const FrVector3& pos, const FrVector3& local) {
    FrVector3 out;
    for (int a = 0; a < 3; ++a)
        out.v[a] = pos.v[a] + local.v[X] * mat.mv[R].v[a] + local.v[Y] * mat.mv[U].v[a] +
                   local.v[Z] * mat.mv[L].v[a];
    return out;
}

void horizontalRight(const FrMatrix3& mat, FrVector3* right) {
    SetVec(right, mat.mv[R].v[X], 0, mat.mv[R].v[Z]);
    const float len = std::sqrt(right->v[X] * right->v[X] + right->v[Z] * right->v[Z]);
    if (len > 0.001f) {
        right->v[X] /= len;
        right->v[Z] /= len;
    } else
        SetVec(right, 1, 0, 0);
}

// A wake sample at a hull origin, as it was `ago` seconds earlier.
long makeSample(FrCar* car, int side, float ago, WakeSample& s) {
    const FrBoatState& state = FrBoatStateFor(car);
    const PARTICLE& centre = car->Body->Centre;
    const FrMatrix3& mat = centre.WMatrix;
    const BBOX& hull = car->Body->CollSkin.TightBBox;
    const float speed = std::sqrt(centre.Vel.v[X] * centre.Vel.v[X] + centre.Vel.v[Z] * centre.Vel.v[Z]);
    const float strength = std::min(1.0f, speed / 900.0f);
    s = WakeSample{};
    s.pos = toWorld(mat, centre.Pos, wakeOrigin(hull, side));
    VecPlusEqScalarVec(&s.pos, -ago, &centre.Vel);
    if (s.pos.v[X] < state.water.Xmin || s.pos.v[X] > state.water.Xmax || s.pos.v[Z] < state.water.Zmin ||
        s.pos.v[Z] > state.water.Zmax)
        return FALSE;
    s.pos.v[Y] = state.waterSurface - kSurfaceLift;
    horizontalRight(mat, &s.right);
    FrVector3 forward;
    SetVec(&forward, mat.mv[L].v[X], 0, mat.mv[L].v[Z]);
    ScalarVecPlusScalarVec(side * (25 + 65 * strength), &s.right, side ? -15.0f : -80.0f * strength, &forward,
                           &s.drift);
    s.drift.v[Y] = 0;
    s.water = state.water;
    s.strength = strength;
    const float beam = std::max(20.0f, float(hull.XMax - hull.XMin));
    s.width = beam * (side ? 0.24f : 0.32f);
    s.age = 0;
    s.speed = speed;
    s.oil = float(state.oilFactor);
    return TRUE;
}

void emitBoatWake(FrCar* car) {
    FrBoatState& state = FrBoatStateFor(car);
    const PARTICLE& centre = car->Body->Centre;
    const FrMatrix3& mat = centre.WMatrix;
    const BBOX& hull = car->Body->CollSkin.TightBBox;
    const float speed = std::sqrt(centre.Vel.v[X] * centre.Vel.v[X] + centre.Vel.v[Z] * centre.Vel.v[Z]);
    // Overturned, submerged and repositioning boats leave no foam.
    if (!car->InWater || speed < 35 || mat.m[UY] < 0.35f || car->RepositionTimer ||
        centre.Pos.v[Y] + hull.YMin > state.waterSurface + 8) {
        state.wakeTime = 0;
        state.wakeActive = FALSE;
        state.wakeStrength = 0;
        return;
    }

    const float strength = std::min(1.0f, speed / 900.0f);
    state.wakeStrength = strength;
    // The live tip keeps the wake attached between samples, so a modest
    // rate is enough for smooth ridges and keeps the vertex count down.
    const float interval = 1.0f / (12 + 14 * strength);
    state.wakeTime += std::min(float(TimeStep), 0.1f);
    while (state.wakeTime >= interval) {
        state.wakeTime -= interval;
        for (int side = -1; side <= 1; ++side) {
            WakeLane* lane = laneFor(car, side);
            if (!lane)
                continue;
            WakeSample s;
            if (!makeSample(car, side, state.wakeTime, s))
                continue;
            s.joined = state.wakeActive && lane->count > 0;
            s.distance = 0;
            if (s.joined) {
                const WakeSample& last = lane->samples[lane->head];
                const float dx = s.pos.v[X] - last.pos.v[X], dz = s.pos.v[Z] - last.pos.v[Z];
                s.distance = last.distance + std::sqrt(dx * dx + dz * dz);
            }
            lane->head = (lane->head + 1) % kSampleCount;
            lane->samples[lane->head] = s;
            lane->count = std::min(lane->count + 1, kSampleCount);
        }
        state.wakeActive = TRUE;
    }
}

constexpr int kCrossSteps = 6;

// Foam: soft cellular bubbles broken up by fine fizz, tiling. Built once from
// value noise, after the draft code's procedural foam texture.
float tileHash(int x, int y, int period) {
    x = (x % period + period) % period;
    y = (y % period + period) % period;
    unsigned h = unsigned(x) * 374761393u + unsigned(y) * 668265263u + 97u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return float(h >> 8) / 16777216.0f;
}

float tileNoise(float x, float y, int period) {
    const int ix = int(std::floor(x)), iy = int(std::floor(y));
    float u = x - ix, v = y - iy;
    u = u * u * (3 - 2 * u);
    v = v * v * (3 - 2 * v);
    const float a = tileHash(ix, iy, period), b = tileHash(ix + 1, iy, period);
    const float c = tileHash(ix, iy + 1, period), d = tileHash(ix + 1, iy + 1, period);
    return (a + (b - a) * u) * (1 - v) + (c + (d - c) * u) * v;
}

float smooth01(float x) {
    x = std::max(0.0f, std::min(1.0f, x));
    return x * x * (3 - 2 * x);
}

FrTexture* foamTexture() {
    static FrTexture* texture = nullptr;
    if (texture)
        return texture;
    const int size = 256;
    std::vector<unsigned char> pixels(size * size * 4);
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) {
            const float u = (x + 0.5f) * 8 / size, v = (y + 0.5f) * 8 / size;
            const float px = u * 7, py = v * 7;
            const int ix = int(std::floor(px)), iy = int(std::floor(py));
            float nearest = 2;
            for (int j = -1; j <= 1; ++j)
                for (int i = -1; i <= 1; ++i) {
                    const float dx = ix + i + 0.2f + 0.6f * tileHash(ix + i, iy + j, 56) - px;
                    const float dy = iy + j + 0.2f + 0.6f * tileHash(ix + i + 47, iy + j + 71, 56) - py;
                    nearest = std::min(nearest, dx * dx + dy * dy);
                }
            // Bubble rims are bright, bubble centres let the water through.
            const float cell = std::sqrt(nearest);
            const float rims = smooth01((cell - 0.18f) / 0.16f) * smooth01((0.62f - cell) / 0.2f);
            const float fizz = smooth01((tileNoise(u * 13, v * 13, 104) - 0.35f) / 0.35f);
            const float clouds = 0.65f * tileNoise(u, v, 8) + 0.35f * tileNoise(u * 2, v * 2, 16);
            const float alpha = std::min(1.0f, 0.25f + 0.55f * rims + 0.45f * fizz) * (0.6f + 0.4f * clouds);
            const float shade = 0.86f + 0.14f * rims;
            unsigned char* out = &pixels[(y * size + x) * 4];
            out[0] = (unsigned char)(255 * shade * 0.94f);
            out[1] = (unsigned char)(255 * shade * 0.98f);
            out[2] = (unsigned char)(255 * shade);
            out[3] = (unsigned char)(255 * alpha);
        }
    texture = FrCreateTexture(size, size, pixels.data(), false, true);
    if (texture)
        texture->repeat = true;
    return texture;
}

// Cross-section shapes: narrow, steep bow waves and a low, broad prop wash.
const float* crossProfile(int side) {
    static float profiles[2][kCrossSteps + 1];
    static bool ready = false;
    if (!ready) {
        for (int k = 0; k <= kCrossSteps; ++k) {
            const float u = -1.0f + 2.0f * k / kCrossSteps;
            profiles[0][k] = std::exp(-u * u * 3);
            profiles[1][k] = std::exp(-u * u * 8);
        }
        ready = true;
    }
    return profiles[side ? 1 : 0];
}

struct WakeRow {
    VERTEX_TEX1 verts[kCrossSteps + 1];
    long visible;
};

float viewZ(const FrVector3& p) {
    return p.v[X] * ViewMatrix.m[RZ] + p.v[Y] * ViewMatrix.m[UZ] + p.v[Z] * ViewMatrix.m[LZ] + ViewTrans.v[Z];
}

// One cross-section of the wave: a raised, lit ridge with foam on its crest.
void buildRow(const WakeSample& s, int side, WakeRow& row) {
    row.visible = FALSE;
    const float fadeTime = std::max(0.0f, 1.0f - s.age / kLifetime);
    float width = s.width + s.age * (side ? 22.0f : 32.0f);
    if (side) {
        // Bow waves open from a narrow hull attachment, bounded by the
        // distance travelled so they do not stay thin at high speed.
        float opening = std::min(1.0f, std::max(s.age / 0.25f, s.age * s.speed / std::max(1.0f, s.width * 3)));
        opening = opening * opening * (3.0f - 2.0f * opening);
        width *= 0.35f + 0.65f * opening;
    }
    // The ridge rises fast just behind the hull and subsides as it spreads.
    const float ripple = std::sin(s.distance * 0.026f - s.age * 3);
    float amplitude = (side ? 13.0f : 5.0f) * s.strength * fadeTime;
    amplitude *= (0.9f + 0.1f * ripple) * (0.45f + 0.55f * std::min(1.0f, s.age * 8));
    FrVector3 centre = s.pos;
    VecPlusEqScalarVec(&centre, s.age, &s.drift);
    // Fade at the edges of the water instead of spreading foam onto the bank.
    const float border = std::min(std::min(centre.v[X] - s.water.Xmin, s.water.Xmax - centre.v[X]),
                                  std::min(centre.v[Z] - s.water.Zmin, s.water.Zmax - centre.v[Z]));
    float alpha = fadeTime * std::min(1.0f, s.strength * 2) * std::max(0.0f, std::min(1.0f, border / 18));
    alpha *= 0.5f + 0.5f * std::min(1.0f, s.age * 8);
    if (alpha < 0.004f)
        return;

    const float* profile = crossProfile(side);
    const float steepness = side ? 8.0f : 3.0f;
    // Light from high above, slightly from the side; Y is down.
    const float light[3] = {0.35f, -0.85f, 0.4f};
    for (int j = 0; j <= kCrossSteps; ++j) {
        const float across = -1.0f + 2.0f * j / kCrossSteps;
        const float height = amplitude * profile[j];
        FrVector3 p;
        VecPlusScalarVec(&centre, across * width, &s.right, &p);
        p.v[Y] -= height;
        if (viewZ(p) < RenderSettings.NearClip || viewZ(p) >= RenderSettings.FarClip)
            return;
        // Surface normal of the ridge for a simple diffuse + rim shading.
        const float slope = -2 * steepness * across * height / std::max(1.0f, width);
        const float len = std::sqrt(1 + slope * slope);
        const float n[3] = {-s.right.v[X] * slope / len, -1 / len, -s.right.v[Z] * slope / len};
        const float diffuse = std::max(0.0f, n[0] * light[0] + n[1] * light[1] + n[2] * light[2]);
        const float shade = std::min(1.0f, 0.55f + 0.5f * diffuse + 0.25f * profile[j] * (amplitude > 0 ? 1 : 0));
        // Thick foam on the crest, thinning out to clear water at the edges.
        const float crest = side ? 0.25f + 0.75f * profile[j] : 0.35f + 0.65f * profile[j];
        const float edge = 1.0f - across * across;

        auto& v = row.verts[j];
        RotTransPersVector(&ViewMatrixScaled, &ViewTransScaled, &p, (REAL*)&v);
        FrAlignDecal(v);
        const float visibility = FrDecalVisibility(1.f / v.rhw, RenderSettings.FarClip);
        const unsigned a = unsigned(255 * std::min(1.0f, alpha * crest * edge * visibility * 1.15f));
        float rf = shade * 0.92f, gf = shade * 0.97f, bf = shade;
        if (s.oil > 0.001f) {
            // Oil sheen: a dark, faintly iridescent tint that replaces the
            // bright foam in proportion to the boat's oil slick effect.
            const float shimmer = 0.5f + 0.5f * std::sin(s.distance * 0.045f + across * 1.5f);
            const float oilR = 0.09f + 0.10f * shimmer;
            const float oilG = 0.07f + 0.05f * shimmer;
            const float oilB = 0.13f + 0.12f * (1 - shimmer);
            rf += (oilR - rf) * s.oil;
            gf += (oilG - gf) * s.oil;
            bf += (oilB - bf) * s.oil;
        }
        const unsigned r = unsigned(255 * std::min(1.0f, rf)), g = unsigned(255 * std::min(1.0f, gf)),
                       b = unsigned(255 * std::min(1.0f, bf));
        v.color = (a << 24) | (r << 16) | (g << 8) | b;
        // Foam slides back and churns slowly as the wake ages.
        v.tu = across * (side ? 0.6f : 0.9f) + s.distance * 0.002f;
        v.tv = s.distance / 160.0f + s.age * 0.12f;
    }
    row.visible = TRUE;
}

// Water rushing past the hull: the garden stream loop, following the boat.
// It fades in quickly with the wake strength and dies away slowly, as in the
// draft code.
void updateWaterSound(FrPlayer* player) {
    FrCar* car = &player->car;
    FrBoatState& state = FrBoatStateFor(car);
    const float target = car->RepositionTimer ? 0.0f : float(state.wakeStrength);
    const float step = float(TimeStep) * (target > state.waterVolume ? 4.0f : 0.4f);
    state.waterVolume += std::max(-step, std::min(step, target - float(state.waterVolume)));
    if (state.waterVolume <= 0.001f || !player->ownedObject) {
        state.waterVolume = 0;
        FrReleaseBoatSound(car);
        return;
    }
    if (!state.waterSound) {
        g_SoundEngine.Play3DSound(g_dwLevelSoundsOffset + EFFECT_garden_stream, TRUE, player->ownedObject,
                                  &state.waterSound, 22050, 0);
        if (!state.waterSound)
            return;
        state.waterSound->SetPitch(0); // the recording's own rate
    }
    // Linear volume to the engine's millibel scale.
    state.waterSound->SetVolume(LONG(2000 * std::log10(std::max(0.0001f, float(state.waterVolume)))));
}

} // namespace

void FrReleaseBoatSound(const void* car) {
    FrBoatState& state = FrBoatStateFor(car);
    if (state.waterSound) {
        g_SoundEngine.ReturnInstance(state.waterSound);
        state.waterSound = nullptr;
    }
    state.waterVolume = 0;
}

void FrUpdateBoatWakes() {
    const float dt = float(TimeStep);
    for (auto& lane : lanes) {
        for (int i = 0; i < lane.count; ++i)
            newest(lane, i).age += dt;
        while (lane.count && newest(lane, lane.count - 1).age >= kLifetime)
            --lane.count;
        if (!lane.count)
            lane.owner = nullptr;
    }
    for (FrPlayer* player = PLR_PlayerHead; player; player = player->next) {
        if (player->type == PLAYER_NONE || player->type == PLAYER_GHOST || !player->car.Body ||
            !FrIsBoatCar(player->car.CarType))
            continue;
        emitBoatWake(&player->car);
        updateWaterSound(player);
    }
}

void FrClearBoatWakes() {
    for (auto& lane : lanes) {
        lane.owner = nullptr;
        lane.count = lane.head = 0;
    }
}

void FrDrawBoatWakes() {
    bool any = false;
    for (auto& lane : lanes)
        any |= lane.count > 0;
    if (!any)
        return;
    FrTexture* foam = foamTexture();
    if (!foam)
        return;

    // Alpha blended foam: texture alpha times vertex alpha.
    auto& canvas = fr::canvasState();
    BLEND_ALPHA();
    BLEND_SRC(fr::SourceAlpha);
    BLEND_DEST(fr::InverseSourceAlpha);
    ZWRITE_OFF();
    FOG_OFF();
    SET_TPAGE(-1);
    canvas.texture = foam;
    canvas.wrap = true;

    // Each lane is one connected strip: sort it as a whole, not per triangle.
    FrSetSceneEffectGrouping(true);
    static WakeRow rows[kSampleCount + 1];
    static std::vector<VERTEX_TEX1> verts;
    static std::vector<uint16_t> indices;
    for (auto& lane : lanes) {
        if (lane.count < 1)
            continue;
        // Rows 1.. are the stored samples, newest first. Row 0 is a live tip
        // at the hull's current position, so the wake stays attached to the
        // boat between emissions instead of growing in visible steps.
        WakeSample tip{};
        long hasTip = FALSE;
        auto* car = static_cast<FrCar*>(const_cast<void*>(lane.owner));
        if (car && car->Body && FrBoatStateFor(car).wakeActive && makeSample(car, lane.side, 0, tip)) {
            const WakeSample& last = newest(lane, 0);
            const float dx = tip.pos.v[X] - last.pos.v[X], dz = tip.pos.v[Z] - last.pos.v[Z];
            tip.distance = last.distance + std::sqrt(dx * dx + dz * dz);
            tip.joined = TRUE;
            hasTip = TRUE;
        }
        if (hasTip)
            buildRow(tip, lane.side, rows[0]);
        else
            rows[0].visible = FALSE;
        for (int i = 0; i < lane.count; ++i)
            buildRow(newest(lane, i), lane.side, rows[i + 1]);
        verts.clear();
        indices.clear();
        for (int i = 0; i < lane.count; ++i) {
            const WakeSample& b = i ? newest(lane, i - 1) : tip;
            const WakeSample& a = newest(lane, i);
            if (!b.joined || !rows[i].visible || !rows[i + 1].visible)
                continue;
            const float dx = b.pos.v[X] - a.pos.v[X], dz = b.pos.v[Z] - a.pos.v[Z];
            if (dx * dx + dz * dz > 350.0f * 350.0f || std::fabs(a.pos.v[Y] - b.pos.v[Y]) > 12)
                continue;
            if (verts.size() + 2 * (kCrossSteps + 1) > 65535)
                break;
            const uint16_t first = uint16_t(verts.size());
            verts.insert(verts.end(), rows[i + 1].verts, rows[i + 1].verts + kCrossSteps + 1);
            verts.insert(verts.end(), rows[i].verts, rows[i].verts + kCrossSteps + 1);
            for (int j = 0; j < kCrossSteps; ++j) {
                const uint16_t a0 = uint16_t(first + j), b0 = uint16_t(a0 + kCrossSteps + 1);
                const uint16_t quad[6] = {a0, b0, uint16_t(b0 + 1), a0, uint16_t(b0 + 1), uint16_t(a0 + 1)};
                indices.insert(indices.end(), quad, quad + 6);
            }
        }
        if (!indices.empty())
            fr::drawScreen(fr::Primitive::Triangles, verts.data(), unsigned(indices.size()), indices.data());
    }
    FrSetSceneEffectGrouping(false);
    canvas.wrap = false;
    SET_TPAGE(-1);
    BLEND_ON();
}
