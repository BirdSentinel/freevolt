//-----------------------------------------------------------------------------
// File: fr_race_boat.cpp
//
// Desc: Boat Racing game mode helpers, see fr_race_boat.h.
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#include "race/fr_race_boat.h"
#include <cmath>
#include <unordered_map>
#include "race/fr_race_boat_runtime.h"
#include "system/fr_system_content.h"
#include "system/fr_system_engine_headers.h"
#include "level/fr_level_loader.h"
#include "network/fr_network_session.h"
#include "vehicle/fr_vehicle_options.h"

long FrBoatRacing = FALSE;

long FrIsBoatCar(long car) {
    return car >= 0 && car < NCarTypes && FrCarOptionsFor(car).boat;
}

long FrIsBoatTrack(long level) {
    const LEVELINFO* info = GetLevelInfo(level);
    return info && info->TrackType == TRACK_TYPE_BOAT;
}

static long raceGameType() {
    return GameSettings.GameType == GAMETYPE_SINGLE || GameSettings.GameType == GAMETYPE_NETWORK_RACE;
}

long FrBoatTracksActive() {
    return FrBoatRacing && raceGameType();
}

long FrBoatRacingActive() {
    if (fr_online::active())
        return fr_online::boatRoom();
    return FrBoatTracksActive();
}

long FrCarMatchesRaceKind(long car) {
    return FrIsBoatCar(car) == FrBoatRacingActive();
}

long FrFirstBoatTrack() {
    for (long i = 0; i < GameSettings.LevelNum; ++i)
        if (FrIsBoatTrack(i) && DoesLevelExist(i))
            return i;
    return -1;
}

long FrBoatModeInstalled() {
    if (FrFirstBoatTrack() < 0)
        return FALSE;
    for (long car = 0; car < NCarTypes; ++car)
        if (FrCarInstalled(car) && FrIsBoatCar(car))
            return TRUE;
    return FALSE;
}

void FrApplyBoatMoveHandler(FrPlayer* player) {
    OBJECT* obj = player ? player->ownedObject : nullptr;
    if (!obj)
        return;
    const bool boat = FrIsBoatCar(player->car.CarType);
    const auto from = (MOVE_HANDLER)(boat ? MOV_MoveCarNew : MOV_MoveBoatCar);
    const auto to = (MOVE_HANDLER)(boat ? MOV_MoveBoatCar : MOV_MoveCarNew);
    if (obj->movementHandler == from)
        obj->movementHandler = to;
    if (obj->defaultmovehandler == from)
        obj->defaultmovehandler = to;
}

//-----------------------------------------------------------------------------
// Boat runtime state
//-----------------------------------------------------------------------------

static std::unordered_map<const void*, FrBoatState>& boatStates() {
    static std::unordered_map<const void*, FrBoatState> states;
    return states;
}

FrBoatState& FrBoatStateFor(const void* car) {
    return boatStates()[car];
}

void FrResetBoatState(const void* car) {
    boatStates()[car] = FrBoatState{};
}

long FrBoatAssistEnabled(FrPlayer* player) {
    return player && player->type == PLAYER_CPU && FrIsBoatCar(player->car.CarType) && player->car.InWater &&
           CountdownTime == 0 && FrBoatStateFor(&player->car).aiDriving;
}

REAL FrBoatAssistRudder(FrPlayer* player) {
    // CPU steering is cubed by the control code; the controller inverts that,
    // so cube the held command here to get the same rudder without the lag.
    const REAL command = REAL(player->driverState.dx) / CTRL_RANGE_MAX;
    return command * command * command;
}

//-----------------------------------------------------------------------------
// Buoyancy
//-----------------------------------------------------------------------------

namespace {
struct HullHeight {
    REAL top, bottom; // Y increases downwards: top < bottom
};

HullHeight hullHeight(const BBOX& hull, const FrMatrix3& rotation) {
    const REAL lo[3] = {hull.XMin, hull.YMin, hull.ZMin}, hi[3] = {hull.XMax, hull.YMax, hull.ZMax};
    REAL centre = 0, radius = 0;
    for (int a = 0; a < 3; ++a) {
        const REAL axisY = rotation.mv[a].v[Y];
        centre += (lo[a] + hi[a]) * Real(0.5) * axisY;
        radius += (hi[a] - lo[a]) * Real(0.5) * std::fabs(axisY);
    }
    return {centre - radius, centre + radius};
}
} // namespace

long FrBoatHullTouchesWater(const BBOX& hull, const FrMatrix3& rotation, const FrVector3& position,
                            const BOUNDING_BOX& water) {
    const HullHeight height = hullHeight(hull, rotation);
    return position.v[X] >= water.Xmin && position.v[X] <= water.Xmax && position.v[Z] >= water.Zmin &&
           position.v[Z] <= water.Zmax && position.v[Y] + height.bottom >= water.Ymin &&
           position.v[Y] + height.top <= water.Ymax;
}

REAL FrBoatFloatY(const BBOX& hull, const FrMatrix3& rotation, REAL surface) {
    // Sink the keel by 15% of the hull height.
    const HullHeight height = hullHeight(hull, rotation);
    return surface - height.bottom + Real(0.15) * (height.bottom - height.top);
}

REAL FrBoatBuoyancyImpulse(const BBOX& hull, const FrMatrix3& rotation, REAL positionY, REAL velocityY,
                           REAL surface, REAL mass, REAL gravity, REAL dt) {
    if (mass <= 0 || dt <= 0)
        return 0;
    REAL targetSpeed = (FrBoatFloatY(hull, rotation, surface) - positionY) * 4;
    if (targetSpeed < -200)
        targetSpeed = -200;
    if (targetSpeed > 200)
        targetSpeed = 200;
    const REAL response = 1 - std::exp(-8 * dt);
    return mass * ((targetSpeed - velocityY) * response - gravity * dt);
}
