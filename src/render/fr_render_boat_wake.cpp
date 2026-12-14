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
#include "object/fr_object_factory.h"
#include "object/fr_object_weapons.h"
#include "render/fr_render_canvas.h"
#include "render/fr_render_decal_projection.h"
#include "render/fr_render_frame.h"
#include "render/fr_render_pipeline.h"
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
    long broken = FALSE; // the trail was interrupted: do not join the next sample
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
    freeLane->broken = FALSE;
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

// The visible water mesh sits a few units below the physical surface (Y is
// down): the hull meets the water there.
constexpr float kHullWaterline = 6.0f;

// Where one side of the hull meets the water, in body-local coordinates: the
// crossing of the hull mesh with the water plane on that side, nearest the bow
// shoulder. Returns FALSE when that side is out of the water (the hull heels
// over in a turn and the side lifts clear), so no trail is drawn there.
// Sets *found = FALSE when the hull mesh is not available.
long sideWaterline(FrCar* car, int side, float waterY, FrVector3* out, long* found) {
    *found = FALSE;
    const MODEL* model = car->Models ? car->Models->Body : nullptr;
    if (!model || !model->PolyPtr || model->PolyNum <= 0)
        return FALSE;
    *found = TRUE;
    const PARTICLE& centre = car->Body->Centre;
    const FrMatrix3& mat = centre.WMatrix;
    const BBOX& hull = car->Body->CollSkin.TightBBox;
    const float midX = float(hull.XMin + hull.XMax) * 0.5f;
    const float halfBeam = std::max(1.0f, float(hull.XMax - hull.XMin) * 0.5f);
    const float station = float(hull.ZMin + (hull.ZMax - hull.ZMin) * 0.85f);
    const FrVector3& offset = car->BodyOffset;
    auto local = [&](const MODEL_VERTEX* v, float* l) {
        l[0] = float(v->x + offset.v[X]);
        l[1] = float(v->y + offset.v[Y]);
        l[2] = float(v->z + offset.v[Z]);
        // depth below the water, > 0 when submerged (Y is down)
        return float(centre.Pos.v[Y]) + l[0] * float(mat.mv[R].v[Y]) + l[1] * float(mat.mv[U].v[Y]) +
               l[2] * float(mat.mv[L].v[Y]) - waterY;
    };
    float best = -1e30f;
    for (int i = 0; i < model->PolyNum; ++i) {
        const MODEL_POLY& poly = model->PolyPtr[i];
        const MODEL_VERTEX* corners[4] = {poly.v0, poly.v1, poly.v2, poly.v3};
        const int n = (poly.Type & POLY_QUAD) && poly.v3 ? 4 : 3;
        for (int e = 0; e < n; ++e) {
            const MODEL_VERTEX* va = corners[e];
            const MODEL_VERTEX* vb = corners[(e + 1) % n];
            if (!va || !vb)
                continue;
            float la[3], lb[3];
            const float da = local(va, la), db = local(vb, lb);
            if ((da > 0) == (db > 0))
                continue;
            const float t = da / (da - db);
            const float p[3] = {la[0] + t * (lb[0] - la[0]), la[1] + t * (lb[1] - la[1]), la[2] + t * (lb[2] - la[2])};
            const float across = side * (p[0] - midX);
            // Near the keel the crossing belongs to a side lifted out of the
            // water, not to its flank.
            if (across < 0.3f * halfBeam)
                continue;
            const float score = across - 1.5f * std::fabs(p[2] - station);
            if (score > best) {
                best = score;
                SetVec(out, p[0], p[1], p[2]);
            }
        }
    }
    return best > -1e29f;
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
    // Keep the trail on the hull's waterline: when the bow (or, reversing,
    // the stern) rides up, or the hull heels over, its origin can lift out of
    // the water. Slide it along the hull to where the hull meets the water,
    // so the stripes stay attached to the body instead of starting in mid air.
    FrVector3 local = wakeOrigin(hull, side);
    long meshFound = FALSE;
    if (side) {
        // Side trails start exactly where the hull flank meets the water.
        FrVector3 waterline;
        const long inWater = sideWaterline(car, side, float(state.waterSurface) + kHullWaterline, &waterline, &meshFound);
        if (meshFound && !inWater)
            return FALSE;
        if (meshFound)
            local = waterline;
    }
    auto worldY = [&](const FrVector3& l) {
        return centre.Pos.v[Y] + l.v[X] * mat.mv[R].v[Y] + l.v[Y] * mat.mv[U].v[Y] + l.v[Z] * mat.mv[L].v[Y];
    };
    float gap = meshFound ? 0.0f : float(state.waterSurface) - worldY(local); // > 0: above the water, Y is down
    if (gap > 0 && std::fabs(mat.mv[L].v[Y]) > 0.02f) {
        const float maxShift = 0.6f * float(hull.ZMax - hull.ZMin);
        const float dz = std::max(-maxShift, std::min(maxShift, gap / float(mat.mv[L].v[Y])));
        // only towards the middle of the hull
        if (dz * local.v[Z] < 0) {
            local.v[Z] += dz;
            gap = float(state.waterSurface) - worldY(local);
        }
    }
    if (gap > 0 && side && std::fabs(mat.mv[R].v[Y]) > 0.02f) {
        float dx = gap / float(mat.mv[R].v[Y]);
        if (dx * local.v[X] < 0) {
            if (std::fabs(dx) > std::fabs(local.v[X]) * 0.8f)
                dx = -local.v[X] * 0.8f;
            local.v[X] += dx;
        }
    }
    s.pos = toWorld(mat, centre.Pos, local);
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
            if (!makeSample(car, side, state.wakeTime, s)) {
                lane->broken = TRUE;
                continue;
            }
            s.joined = state.wakeActive && lane->count > 0 && !lane->broken;
            lane->broken = FALSE;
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

// Horizontal footprints of the boats' hulls this frame. Wake geometry under
// a hull would poke through its sides and bottom (the ridge stands well
// above the water), so it is flattened and faded out there.
struct HullFootprint {
    float px, pz;             // hull centre
    float rx, rz, fx, fz;     // horizontal right and forward axes
    float xMin, xMax, zMin, zMax;
};
constexpr int kMaxFootprints = 16;
HullFootprint footprints[kMaxFootprints];
int footprintCount = 0;

void collectHullFootprints() {
    footprintCount = 0;
    for (FrPlayer* player = PLR_PlayerHead; player && footprintCount < kMaxFootprints; player = player->next) {
        FrCar* car = &player->car;
        if (player->type == PLAYER_NONE || !car->Body || !FrIsBoatCar(car->CarType))
            continue;
        const PARTICLE& centre = car->Body->Centre;
        const FrMatrix3& mat = centre.WMatrix;
        HullFootprint& f = footprints[footprintCount++];
        f.px = float(centre.Pos.v[X]);
        f.pz = float(centre.Pos.v[Z]);
        FrVector3 right;
        horizontalRight(mat, &right);
        f.rx = float(right.v[X]);
        f.rz = float(right.v[Z]);
        // forward is the right axis turned a quarter round the vertical, signed
        // to match the hull's own forward axis
        const float sign = right.v[X] * mat.mv[L].v[Z] - right.v[Z] * mat.mv[L].v[X] >= 0 ? 1.0f : -1.0f;
        f.fx = -f.rz * sign;
        f.fz = f.rx * sign;
        const MODEL* model = car->Models ? car->Models->Body : nullptr;
        if (model && model->VertNum > 0) {
            f.xMin = float(model->Xmin + car->BodyOffset.v[X]);
            f.xMax = float(model->Xmax + car->BodyOffset.v[X]);
            f.zMin = float(model->Zmin + car->BodyOffset.v[Z]);
            f.zMax = float(model->Zmax + car->BodyOffset.v[Z]);
        } else {
            const BBOX& hull = car->Body->CollSkin.TightBBox;
            f.xMin = float(hull.XMin);
            f.xMax = float(hull.XMax);
            f.zMin = float(hull.ZMin);
            f.zMax = float(hull.ZMax);
        }
    }
}

// 0 inside a hull, rising to 1 just outside its sides.
float hullClearance(const FrVector3& p) {
    float clear = 1;
    for (int i = 0; i < footprintCount; ++i) {
        const HullFootprint& f = footprints[i];
        const float dx = float(p.v[X]) - f.px, dz = float(p.v[Z]) - f.pz;
        const float lx = dx * f.rx + dz * f.rz;
        const float lz = dx * f.fx + dz * f.fz;
        const float outside = std::max(std::max(f.xMin - lx, lx - f.xMax), std::max(f.zMin - lz, lz - f.zMax));
        if (outside < 6)
            clear = std::min(clear, smooth01((outside + 2) / 8));
    }
    return clear;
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
        FrVector3 p;
        VecPlusScalarVec(&centre, across * width, &s.right, &p);
        // Flatten and fade the ridge where it would run under a hull.
        const float clear = hullClearance(p);
        const float height = amplitude * profile[j] * clear;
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
        const unsigned a = unsigned(255 * std::min(1.0f, alpha * crest * edge * visibility * clear * 1.15f));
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
    canvas.depthTest = true;

    collectHullFootprints();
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
            tip.joined = !lane.broken;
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

namespace {

// Whirlpool visuals, all drawn flat on (or just below) the water:
//  - a sunken funnel cone with spiral streaks that spin faster with depth,
//  - a dark throat disc at the surface hiding the water inside the mouth,
//  - a churning, pulsing foam lip around the mouth,
//  - foam spiral arms trailing outwards and spinning into the throat,
//  - spray flecks thrown around the lip.
// The pattern is carried by vertex colours on dense polar grids, so the
// rotation reads clearly even where the foam texture is sparse. Everything for
// one whirlpool goes out in two draws (untextured dark pass, bubbly foam pass).
constexpr float kTwoPi = 6.28318531f;
constexpr int kFunnelSegments = 32;
constexpr int kFunnelRings = 12;
constexpr float kFunnelRadius = 150.0f;
constexpr float kFunnelDepth = 260.0f;
constexpr int kDiscSegments = 48;
constexpr int kSpiralArms = 4;
constexpr int kSprayFlecks = 20;
constexpr int kFleckSides = 8;
constexpr float kWaterMeshOffset = 6.0f; // mean downward wave displacement of waterbox world meshes (WATERBOX_SINMUL)
// Ring radii of the surface grid, as fractions of the mouth radius: dense
// around the lip where the foam churns, sparse in the throat and the arms.
constexpr float kDiscRings[] = {0.0f,  0.1f,  0.22f, 0.35f, 0.48f, 0.6f,  0.7f,  0.79f, 0.86f, 0.92f,
                                0.97f, 1.02f, 1.08f, 1.15f, 1.24f, 1.36f, 1.52f, 1.72f, 1.96f, 2.25f};
constexpr int kDiscRingCount = int(sizeof(kDiscRings) / sizeof(kDiscRings[0]));

struct FunnelVertex {
    FrVector3 pos;
    float tu, tv;
    unsigned color;
};

void funnelVert(VERTEX_TEX1& out, const FunnelVertex& in) {
    FrVector3 p = in.pos;
    RotTransPersVector(&ViewMatrixScaled, &ViewTransScaled, &p, (REAL*)&out);
    FrAlignDecal(out);
    const float visibility = FrDecalVisibility(1.f / out.rhw, RenderSettings.FarClip);
    const unsigned a = (in.color >> 24) & 0xff;
    out.color = (unsigned(a * visibility) << 24) | (in.color & 0xffffff);
    out.tu = in.tu;
    out.tv = in.tv;
}

float clamp01(float x) {
    return x < 0 ? 0 : (x > 1 ? 1 : x);
}

unsigned packColor(float a, float r, float g, float b) {
    return (unsigned(255 * clamp01(a)) << 24) | (unsigned(255 * clamp01(r)) << 16) |
           (unsigned(255 * clamp01(g)) << 8) | unsigned(255 * clamp01(b));
}

float lerp(float a, float b, float t) {
    return a + (b - a) * t;
}

struct WhirlBatch {
    std::vector<VERTEX_TEX1> verts;
    std::vector<uint8_t> clipped; // vertex outside the near/far planes
    std::vector<uint16_t> indices;

    void clear() {
        verts.clear();
        clipped.clear();
        indices.clear();
    }
    uint16_t add(float x, float y, float z, float tu, float tv, unsigned color) {
        // RotTransPersVector clamps vertices behind the camera to Z=1, which
        // smears their triangles across the whole screen, over everything.
        // Remember them so their triangles are dropped instead.
        const float viewZ = x * ViewMatrix.m[RZ] + y * ViewMatrix.m[UZ] + z * ViewMatrix.m[LZ] + ViewTrans.v[Z];
        clipped.push_back(viewZ < RenderSettings.NearClip || viewZ >= RenderSettings.FarClip);
        FunnelVertex fv;
        fv.pos.v[X] = x;
        fv.pos.v[Y] = y;
        fv.pos.v[Z] = z;
        fv.tu = tu;
        fv.tv = tv;
        fv.color = color;
        VERTEX_TEX1 v;
        funnelVert(v, fv);
        verts.push_back(v);
        return uint16_t(verts.size() - 1);
    }
    void tri(uint16_t a, uint16_t b, uint16_t c) {
        if (clipped[a] || clipped[b] || clipped[c])
            return;
        const uint16_t t[3] = {a, b, c};
        indices.insert(indices.end(), t, t + 3);
    }
    void quad(uint16_t a, uint16_t b, uint16_t c, uint16_t d) {
        tri(a, b, c);
        tri(a, c, d);
    }
    // Rings of (segments + 1) vertices laid out one after another from base.
    void gridIndices(int base, int rings, int segments) {
        const int stride = segments + 1;
        for (int ring = 0; ring + 1 < rings; ++ring)
            for (int j = 0; j < segments; ++j) {
                const uint16_t a0 = uint16_t(base + ring * stride + j), b0 = uint16_t(a0 + stride);
                quad(a0, b0, uint16_t(b0 + 1), uint16_t(a0 + 1));
            }
    }
    void draw() {
        if (!indices.empty())
            fr::drawScreen(fr::Primitive::Triangles, verts.data(), unsigned(indices.size()), indices.data());
    }
};

// Swirl phase at a radius (in mouth radii): the water turns faster towards
// the centre, and a logarithmic twist winds the pattern into spiral arms.
float swirlPhase(float r, float age) {
    return age * 2.4f / (r + 0.3f) - 2.6f * std::log(r + 0.12f);
}

// 0..1 spiral arm intensity at a polar position, sharpened into thin streaks.
float spiralArms(float ang, float r, float age, float sharpness) {
    const float s = 0.5f + 0.5f * std::cos(kSpiralArms * (ang + swirlPhase(r, age)));
    return std::pow(s, sharpness);
}

} // namespace

void FrDrawWhirlpools() {
    // collect the live whirlpools first: nothing to set up when there are none
    long count = 0;
    for (OBJECT* obj = OBJ_ObjectHead; obj; obj = obj->next)
        if (obj->Type == OBJECT_TYPE_WHIRLPOOL && obj->aihandler)
            ++count;
    if (!count)
        return;
    FrTexture* foam = foamTexture();
    if (!foam)
        return;

    auto& canvas = fr::canvasState();
    BLEND_ALPHA();
    BLEND_SRC(fr::SourceAlpha);
    BLEND_DEST(fr::InverseSourceAlpha);
    ZWRITE_OFF();
    FOG_OFF();
    SET_TPAGE(-1);
    canvas.texture = foam;
    canvas.wrap = true;
    const auto savedAlphaModulate = canvas.alphaModulate;
    FrSetSceneEffectGrouping(true);

    // camera axes in world space, for the camera facing spray flecks
    FrVector3 camRight, camUp;
    SetVector(&camRight, ViewMatrix.m[RX], ViewMatrix.m[UX], ViewMatrix.m[LX]);
    SetVector(&camUp, ViewMatrix.m[RY], ViewMatrix.m[UY], ViewMatrix.m[LY]);

    static WhirlBatch dark, froth;

    for (OBJECT* obj = OBJ_ObjectHead; obj; obj = obj->next) {
        if (obj->Type != OBJECT_TYPE_WHIRLPOOL || !obj->aihandler)
            continue;
        auto* pool = static_cast<WHIRLPOOL_OBJ*>(obj->Data);
        if (!pool || pool->Strength < 0.01f)
            continue;
        // Size and opacity follow the strength separately: the funnel grows
        // from and contracts to a point while staying solid until it is
        // nearly gone, instead of fading out at a fixed size.
        const float size = float(pool->Strength);
        const float strength = std::min(1.0f, size * 4.0f);
        const float age = float(pool->Age);
        const float cx = obj->body.Centre.Pos.v[X];
        const float cz = obj->body.Centre.Pos.v[Z];
        const float surface = float(pool->SurfaceY) + kWaterMeshOffset;
        const float y0 = surface - 0.5f; // on the drawn water, Y is down
        const float radius = kFunnelRadius * size;
        if (radius < 2.0f)
            continue;

        dark.clear();
        froth.clear();

        // --- Funnel cone below the surface (dark pass) -----------------------
        // Seen through the water and the throat. Rings shrink and sink deep
        // into a spiral; streaks spin faster with depth, and the cone fades
        // out towards its tip so it dissolves into the deep water instead of
        // ending in a hard dark point.
        {
            const int base = int(dark.verts.size());
            for (int ring = 0; ring <= kFunnelRings; ++ring) {
                const float f = float(ring) / kFunnelRings;
                const float rr = radius * (0.92f * std::pow(1.0f - f, 0.7f) + 0.04f);
                const float y = surface + kFunnelDepth * std::pow(f, 1.3f) * size;
                const float rf = 1.0f - f;
                for (int j = 0; j <= kFunnelSegments; ++j) {
                    const float ang = float(j) / kFunnelSegments * kTwoPi;
                    const float streak = spiralArms(ang, rr / radius, age * (1.0f + 1.5f * f), 3.0f);
                    const float light = 0.12f + 0.55f * rf * rf + 0.35f * streak * rf;
                    const float fadeDeep = std::pow(rf, 2.0f);
                    const unsigned color =
                        packColor(0.8f * fadeDeep * strength, 0.25f * light, 0.55f * light, 0.85f * light);
                    dark.add(cx + rr * std::cos(ang), y, cz + rr * std::sin(ang),
                             float(j) / kFunnelSegments * 3.0f + age * (0.9f + 2.0f * f), f * 2.0f + age * 0.5f,
                             color);
                }
            }
            dark.gridIndices(base, kFunnelRings + 1, kFunnelSegments);
        }

        // --- Surface grid: dark throat (dark pass) + foam (froth pass) -------
        {
            const int darkBase = int(dark.verts.size());
            const int frothBase = int(froth.verts.size());
            for (int ring = 0; ring < kDiscRingCount; ++ring) {
                const float r = kDiscRings[ring];
                for (int j = 0; j <= kDiscSegments; ++j) {
                    const float ang = float(j) / kDiscSegments * kTwoPi;
                    const float phase = swirlPhase(r, age);
                    // the lip and the arms heave and pulse with the churning
                    const float wobble = r > 0.6f
                                             ? 1.0f + 0.05f * std::sin(3.0f * (ang + phase) + age * 4.0f) +
                                                   0.03f * std::sin(7.0f * ang - age * 5.3f)
                                             : 1.0f;
                    const float rr = radius * r * wobble;
                    const float px = cx + rr * std::cos(ang), pz = cz + rr * std::sin(ang);
                    const float arms = spiralArms(ang, r, age, 2.5f);

                    // Dark throat: near black at the centre, deep blue at the
                    // mouth, fading out past the lip so the depression blends
                    // into the water. Faint inflowing streaks show the spin.
                    const float throat = 1.0f - smooth01((r - 0.75f) / 0.6f);
                    const float depthTint = 1.0f - smooth01(r / 0.95f);
                    const float streakIn = r < 0.95f ? 0.18f * spiralArms(ang, r, age, 4.0f) * r : 0.0f;
                    const float dr = lerp(0.10f, 0.012f, depthTint) + streakIn * 0.6f;
                    const float dg = lerp(0.26f, 0.03f, depthTint) + streakIn * 0.8f;
                    const float db = lerp(0.40f, 0.07f, depthTint) + streakIn;
                    const float darkAlpha = (r < 0.95f ? lerp(0.62f, 0.98f, depthTint) : 0.62f) * throat * strength;
                    dark.add(px, y0, pz, (ang + phase) / kTwoPi * 3.0f, r * 1.5f + age * 0.7f,
                             packColor(darkAlpha, dr, dg, db));

                    // Foam: a bright churning lip around the mouth, spiral arms
                    // trailing outwards, and thin streaks pulled into the throat.
                    const float lipD = (r - 1.0f) / 0.11f;
                    const float lip = std::exp(-lipD * lipD) *
                                      (0.7f + 0.3f * std::sin(5.0f * (ang + phase) - age * 6.0f));
                    const float armFade = smooth01((r - 0.85f) / 0.2f) * (1.0f - smooth01((r - 1.1f) / 1.0f));
                    const float armFoam = arms * armFade * 0.95f;
                    const float inFoam = r < 0.95f ? std::pow(arms, 2.0f) * 0.45f * r * r : 0.0f;
                    const float foamAlpha = std::max(lip, std::max(armFoam, inFoam)) * strength;
                    const float glow = 0.85f + 0.15f * lip;
                    froth.add(px, y0 - 0.3f, pz, (ang + phase) / kTwoPi * 4.0f,
                              r * 2.2f + age * 0.9f, packColor(foamAlpha, 0.9f * glow, 0.96f * glow, glow));
                }
            }
            dark.gridIndices(darkBase, kDiscRingCount, kDiscSegments);
            froth.gridIndices(frothBase, kDiscRingCount, kDiscSegments);
        }

        // --- Spray flecks thrown around the lip (dark pass) ------------------
        // Each fleck orbits with the lip, hops up off the water and falls back
        // in a loop, desynchronised by its index. They are soft round blobs:
        // a fan whose alpha falls to zero at the rim, drawn without the foam
        // texture's alpha so they never show square edges.
        if (strength > 0.2f) {
            for (int i = 0; i < kSprayFlecks; ++i) {
                const float seed = float(i) * 0.618034f;
                const float cycle = 0.9f + 0.5f * (seed - std::floor(seed));
                float life = age / cycle + seed * 3.7f;
                life -= std::floor(life);
                const float ang = seed * kTwoPi * 5.0f + age * 2.4f / 1.3f + life * 0.9f;
                const float rr = radius * (0.98f + 0.22f * life);
                const float hop = std::sin(life * 3.14159265f);
                const float fleck = (2.5f + 4.0f * (1.0f - life)) * (0.4f + 0.6f * size);
                FrVector3 c;
                SetVector(&c, cx + rr * std::cos(ang), y0 - 18.0f * hop * size, cz + rr * std::sin(ang));
                const float tu = 0.37f * float(i % 7), tv = 0.29f * float(i % 5);
                const uint16_t centre = dark.add(c.v[X], c.v[Y], c.v[Z], tu, tv,
                                                 packColor(0.75f * hop * strength, 0.93f, 0.97f, 1.0f));
                const unsigned rim = packColor(0.0f, 0.93f, 0.97f, 1.0f);
                uint16_t first = 0, prev = 0;
                for (int k = 0; k <= kFleckSides; ++k) {
                    const float a = float(k % kFleckSides) / kFleckSides * kTwoPi;
                    const float sx = std::cos(a) * fleck, sy = std::sin(a) * fleck;
                    const uint16_t idx =
                        k < kFleckSides
                            ? dark.add(c.v[X] + camRight.v[X] * sx + camUp.v[X] * sy,
                                       c.v[Y] + camRight.v[Y] * sx + camUp.v[Y] * sy,
                                       c.v[Z] + camRight.v[Z] * sx + camUp.v[Z] * sy, tu, tv, rim)
                            : first;
                    if (k == 0)
                        first = idx;
                    else
                        dark.tri(centre, prev, idx);
                    prev = idx;
                }
            }
        }

        // The dark pass is untextured: with alpha modulation off the shader
        // would take the alpha from the texture alone and ignore every vertex
        // alpha fade (the cone tip, the throat edge, the soft flecks), while
        // the sparse bubble alpha of the foam texture would wash it out. The
        // foam pass keeps the texture for its bubbles.
        canvas.alphaModulate = true;
        canvas.texture = nullptr;
        dark.draw();
        canvas.texture = foam;
        froth.draw();
    }

    FrSetSceneEffectGrouping(false);
    canvas.alphaModulate = savedAlphaModulate;
    canvas.wrap = false;
    SET_TPAGE(-1);
    BLEND_ON();
}
