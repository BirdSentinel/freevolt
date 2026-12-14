//-----------------------------------------------------------------------------
// File: fr_race_boat_runtime.h
//
// Desc: Boat physics, AI and wake helpers shared by the movement handler, the
//       car AI and the renderer.
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#pragma once
#include "system/fr_system_engine_headers.h"
#include "race/fr_race_boat.h"
// Per-boat state that is not part of the car structure.
struct FrBoatState {
    REAL waterSurface = 0;  // Y of the surface of the water the hull touches
    BOUNDING_BOX water{};   // the water volume the hull touches
    REAL wakeTime = 0;      // time since the last wake sample was emitted
    long wakeActive = 0;    // the boat emitted wake samples last frame
    REAL wakeStrength = 0;  // 0..1 wake strength while the boat is moving on water
    REAL waterVolume = 0;   // current volume of the water sound
    CSoundEffectInstance* waterSound = nullptr; // looping water rush
    REAL aiReverseTime = 0;  // AI: remaining time of a short back-off
    REAL aiRecoveryTime = 0; // AI: cooldown before another back-off
    long aiDriving = 0;      // AI: the boat controller is steering this frame
    REAL aiBankTime = 0;     // AI: time until the bank probes are cast again
    REAL aiBank = 0;         // AI: last probed clearance ahead
    REAL aiBankLength = 0;   // AI: probe length of the last cast
    FrVector3 aiBankNormal{}; // AI: bank normal of the last cast
    // Oil slick effect: ramps up while the hull is in a slick and back down
    // over a couple of seconds after leaving it.
    REAL oilFactor = 0;
    // Whirlpool: extra submersion depth while the cyclone drags the boat
    // under. Refreshed by the whirlpool every frame and decays in the physics.
    REAL whirlSink = 0;
    // Whirlpool: horizontal direction the hull heels towards, in world XZ.
    // The uprighting torque targets the down vector tilted this way, so the
    // boat visibly banks into the funnel wall instead of staying level.
    REAL whirlTiltX = 0;
    REAL whirlTiltZ = 0;
    // Whirlpool: horizontal impulse queued by the cyclone, applied by the boat
    // physics after its top speed clamp so the clamp cannot cancel it, and
    // consumed there.
    REAL whirlPushX = 0;
    REAL whirlPushZ = 0;
    // Whirlpool: yaw spin (-1..1 scale) forced onto the hull; decays in the physics.
    REAL whirlYaw = 0;
    // Hull attitude, smoothed: the bow lifts under power (planing), and the
    // hull leans into turns, as a horizontal tilt of its down axis.
    REAL bowLift = 0;
    REAL bobPhase = 0; // phase of the gentle pitch bob while under way
    REAL leanX = 0;
    REAL leanZ = 0;
};

// The state is keyed by the car and lives for the whole session.
FrBoatState& FrBoatStateFor(const void* car);
void FrResetBoatState(const void* car);

// Deliberate CPU-only handling advantage. The AI controller uses the same
// coefficients so its braking and corner-speed predictions match the physics.
namespace FrBoatAssist {
constexpr float Grip = 4.0f;
constexpr float Thrust = 1.7f;
constexpr float Torque = 3.0f;
constexpr float TurnRate = 3.2f;
} // namespace FrBoatAssist

// True for a CPU boat that is afloat and driven by the boat controller.
long FrBoatAssistEnabled(PlayerStruct* player);
// Rudder for an assisted boat, bypassing the steering actuator lag.
REAL FrBoatAssistRudder(PlayerStruct* player);

// Hull-based water contact: the hull's lowest point is below the surface and
// its highest point is inside the volume.
long FrBoatHullTouchesWater(const BBOX& hull, const FrMatrix3& rotation, const FrVector3& position,
                            const BOUNDING_BOX& water);
// Vertical impulse that floats the hull at its waterline. It replaces gravity
// with a critically damped approach, so boats settle instead of bouncing.
REAL FrBoatBuoyancyImpulse(const BBOX& hull, const FrMatrix3& rotation, REAL positionY, REAL velocityY,
                           REAL surface, REAL mass, REAL gravity, REAL dt);
// Height of the hull centre that floats it at its waterline.
REAL FrBoatFloatY(const BBOX& hull, const FrMatrix3& rotation, REAL surface);

// Boat wakes: foam trails left on the water behind moving boats.
void FrUpdateBoatWakes();  // emit and age wake samples, once per AI frame
void FrClearBoatWakes();   // remove all wakes (level start)
void FrDrawBoatWakes();    // draw all wakes into the current view
// Stop the boat's water sound (car freed).
void FrReleaseBoatSound(const void* car);
