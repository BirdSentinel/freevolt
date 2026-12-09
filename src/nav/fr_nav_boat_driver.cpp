//-----------------------------------------------------------------------------
// File: fr_nav_boat_driver.cpp
//
// Desc: Boat AI controller. Ported from the draft code's boat driver: it
//       follows the racing line with a speed-dependent look-ahead, plans its
//       speed for the bends ahead from the water's lateral grip, keeps room
//       beside other boats, steers away from banks and backs off briefly
//       after running into one.
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#include <algorithm>
#include <cmath>
#include "race/fr_race_boat_runtime.h"
// The engine headers define min/max/abs macros that break std::min/std::max.
#undef min
#undef max
#undef abs

namespace {

constexpr REAL kCornerLiftStrength = Real(0.65);

REAL clampValue(REAL value, REAL lo, REAL hi) {
    return value < lo ? lo : value > hi ? hi : value;
}

void flatten(FrVector3* v) {
    v->v[Y] = 0;
    NormalizeVector(v);
}

// Probe the hull's swept width, not just its centre: banks and static
// instances can overlap the AI corridor.
REAL bankDistance(FrPlayer* player, FrVector3 direction, REAL length, FrVector3* normal) {
    if (!COL_CollGrid || !COL_NCollGrids)
        return length;
    direction.v[Y] = 0;
    NormalizeVector(&direction);
    const REAL radius = std::max(Real(40), player->car.CollRadius);
    REAL nearest = length;
    for (int side = -1; side <= 1; ++side) {
        FrVector3 start = player->car.Body->Centre.Pos, end;
        start.v[X] += side * radius * direction.v[Z];
        start.v[Z] -= side * radius * direction.v[X];
        VecPlusScalarVec(&start, length + radius, &direction, &end);
        REAL fraction = ONE;
        PLANE* plane = NULL;
        LineOfSightDist(&start, &end, &fraction, &plane);
        if (plane && std::fabs(plane->v[B]) < Real(0.95)) {
            const REAL clearance = std::max(Real(0), fraction * (length + radius) - radius);
            if (clearance < nearest) {
                nearest = clearance;
                SetVec(normal, plane->v[A], 0, plane->v[C]);
                // A square-on hit needs a lateral escape as well as braking:
                // steer away from the bow corner that detected it.
                if (VecDotVec(normal, &direction) < Real(-0.8) && side) {
                    normal->v[X] -= side * Real(0.7) * direction.v[Z];
                    normal->v[Z] += side * Real(0.7) * direction.v[X];
                }
                NormalizeVector(normal);
            }
        }
    }
    return nearest;
}

// Keep room beside other boats before joining the shared racing line, and
// govern speed only when closing on a boat ahead.
void boatTraffic(FrPlayer* player, const FrVector3& tangent, REAL braking, REAL& desiredSpeed) {
    CAR_AI& ai = player->driverState;
    const PARTICLE& centre = player->car.Body->Centre;
    FrVector3 right;
    SetVec(&right, tangent.v[Z], 0, -tangent.v[X]);
    FrVector3 fromTarget;
    VecMinusVec(&centre.Pos, &ai.destPos, &fromTarget);
    const REAL lane = VecDotVec(&fromTarget, &right);
    REAL lower = -LARGEDIST, upper = LARGEDIST;
    const REAL speed = std::max(Real(0), VecDotVec(&centre.Vel, &tangent));
    for (FrPlayer* other = PLR_PlayerHead; other; other = other->next) {
        if (other == player || other->type == PLAYER_NONE || other->type == PLAYER_GHOST ||
            other->type == PLAYER_REPLAY || !other->car.Body)
            continue;
        FrVector3 delta, relative;
        VecMinusVec(&other->car.Body->Centre.Pos, &centre.Pos, &delta);
        if (std::fabs(delta.v[Y]) > 200)
            continue;
        VecMinusVec(&other->car.Body->Centre.Vel, &centre.Vel, &relative);
        const REAL along = VecDotVec(&delta, &tangent);
        const REAL side = VecDotVec(&delta, &right);
        const REAL safe =
            std::max(Real(40), player->car.CollRadius) + std::max(Real(40), other->car.CollRadius) + 80;
        const REAL closing = VecDotVec(&relative, &tangent);
        const REAL lateralClosing = VecDotVec(&relative, &right);
        const REAL futureAlong = along + closing * Real(0.8);
        const REAL nearestAlong =
            along * futureAlong <= 0 ? 0 : std::min(std::fabs(along), std::fabs(futureAlong));
        // Include boats about to draw alongside, including those behind.
        if (nearestAlong < safe * 2 && std::fabs(side) > safe * Real(0.25) &&
            std::fabs(side) < ai.lookAheadDist + safe * 2) {
            const REAL room = std::max(
                -safe * Real(0.5),
                (std::fabs(side) - safe - std::max(Real(0), -Sign(side) * lateralClosing) * Real(0.7)) *
                    Real(0.5));
            if (side > 0)
                upper = std::min(upper, lane + room);
            else
                lower = std::max(lower, lane - room);
        }
        const REAL futureSide = side + lateralClosing * Real(0.6);
        const REAL nearestSide =
            side * futureSide <= 0 ? 0 : std::min(std::fabs(side), std::fabs(futureSide));
        if (along > 0 && nearestSide < safe && closing < Real(-50)) {
            const REAL leadSpeed = std::max(Real(0), speed + closing);
            const REAL gap = std::max(Real(0), along - safe + closing * Real(0.35));
            desiredSpeed = std::min(desiredSpeed, leadSpeed + (REAL)sqrt(2 * braking * gap));
        }
    }
    // A squeezed middle boat stays between its neighbours.
    REAL offset = lower <= upper ? std::max(lower, std::min(upper, Real(0))) : (lower + upper) * Real(0.5);
    // Never reserve a lane beyond the corridor.
    REAL width = ai.pDestNode ? ai.pDestNode->trackWidth : LARGEDIST;
    if (ai.pCurNode)
        width = std::min(width, ai.pCurNode->trackWidth);
    const REAL room = std::max(Real(0), width * Real(0.5) - std::max(Real(40), player->car.CollRadius));
    offset = clampValue(offset, -room, room);
    VecPlusEqScalarVec(&ai.destPos, offset, &right);
}

void boatControls(FrPlayer* player) {
    FrCar* car = &player->car;
    CAR_AI* ai = &player->driverState;
    NEWBODY* body = car->Body;
    FrBoatState& state = FrBoatStateFor(car);
    AINODE* node = ai->pCurNode ? ai->pCurNode : ai->pLastValidNode;
    const long assisted = FrBoatAssistEnabled(player);
    if (!node || !node->Next[0]) {
        player->controls.dx = 0;
        player->controls.dy = 0;
        state.aiDriving = FALSE;
        return;
    }

    const REAL speed = (REAL)sqrt(body->Centre.Vel.v[X] * body->Centre.Vel.v[X] +
                                  body->Centre.Vel.v[Z] * body->Centre.Vel.v[Z]);
    REAL look = clampValue(300 + speed * (assisted ? Real(0.35) : Real(0.5)), 300, 1400);
    // Shorten the steering chord in narrow channels so it cannot cut far
    // inside a bend. Speed planning still scans beyond this target.
    look = std::min(look, std::max(Real(250), node->trackWidth * Real(0.65)));
    ai->lookAheadDist = look;
    const REAL acceleration = 2000 * (assisted ? FrBoatAssist::Thrust : 1) * body->Centre.InvMass;
    const REAL drag = body->Centre.Resistance * FRICTION_TIME_SCALE;
    // Reverse thrust and water drag both slow the hull.
    const REAL braking = std::max(Real(300), acceleration * Real(0.85) + drag * speed * Real(0.5));
    REAL desiredSpeed = ai->speedMax > 0 ? ai->speedMax : car->TopSpeed;
    if (desiredSpeed <= 0)
        desiredSpeed = 3000;
    const REAL horizon = std::max(look, speed * Real(0.5) + speed * speed / (2 * braking));
    REAL distance = 0;
    REAL upcomingTurnRate = 0;
    long haveTarget = FALSE;
    long validTarget = FALSE;
    FrVector3 targetTangent = node->link.forwardVec;

    // Follow the chosen corridor along its racing line.
    for (int i = 0; i < 64 && node && node->Next[0]; ++i) {
        const int route = CAI_ChooseNodeRoute(player, node);
        AINODE* next = node->Next[route] ? node->Next[route] : node->Next[0];
        FrVector3 direction;
        VecMinusVec(&next->Centre, &node->Centre, &direction);
        direction.v[Y] = 0;
        const REAL length = VecLen(&direction);
        if (length < 1)
            break;
        VecMulScalar(&direction, 1 / length);
        REAL along = 0;
        if (!i) {
            FrVector3 offset;
            VecMinusVec(&body->Centre.Pos, &node->Centre, &offset);
            along = clampValue(VecDotVec(&offset, &direction), 0, length);
        }
        const REAL remaining = length - along;
        if (!haveTarget) {
            const REAL step = std::min(remaining, std::max(Real(0), look - distance));
            VecPlusScalarVec(&node->Centre, along + step, &direction, &ai->destPos);
            ai->pDestNode = node;
            ai->iRouteDestNode = (short)route;
            validTarget = TRUE;
            targetTangent = direction;
            // Blend the drift reference across a waypoint, so a corner does
            // not look like a sudden heading error.
            const REAL targetAlong = along + step;
            const REAL blendDistance = std::min(look * Real(0.5), length * Real(0.5));
            FrVector3 adjacent;
            if (targetAlong > length - blendDistance && next->Next[0]) {
                const int nextRoute = CAI_ChooseNodeRoute(player, next);
                AINODE* after = next->Next[nextRoute] ? next->Next[nextRoute] : next->Next[0];
                VecMinusVec(&after->Centre, &next->Centre, &adjacent);
                flatten(&adjacent);
                const REAL blend = Real(0.5) * (targetAlong - length + blendDistance) / blendDistance;
                InterpVec(&direction, &adjacent, blend, &targetTangent);
            } else if (targetAlong < blendDistance && node->Prev[0] && !node->Prev[1]) {
                VecMinusVec(&node->Centre, &node->Prev[0]->Centre, &adjacent);
                flatten(&adjacent);
                const REAL blend = Real(0.5) + Real(0.5) * targetAlong / blendDistance;
                InterpVec(&adjacent, &direction, blend, &targetTangent);
            }
            NormalizeVector(&targetTangent);
            if (distance + remaining >= look)
                haveTarget = TRUE;
        }
        distance += remaining;
        if (next->Next[0]) {
            const int nextRoute = CAI_ChooseNodeRoute(player, next);
            AINODE* after = next->Next[nextRoute] ? next->Next[nextRoute] : next->Next[0];
            FrVector3 outgoing;
            VecMinusVec(&after->Centre, &next->Centre, &outgoing);
            outgoing.v[Y] = 0;
            const REAL nextLength = VecLen(&outgoing);
            if (nextLength > 1) {
                VecMulScalar(&outgoing, 1 / nextLength);
                const REAL cosine = clampValue(VecDotVec(&direction, &outgoing), -1, 1);
                const REAL angle = (REAL)acos(cosine);
                if (angle > Real(0.01)) {
                    // Circumradius of the three racing-line points.
                    FrVector3 chord;
                    VecMinusVec(&after->Centre, &node->Centre, &chord);
                    chord.v[Y] = 0;
                    REAL radius = VecLen(&chord) / std::max(Real(0.02), 2 * (REAL)sin(angle));
                    // Near a reversal, bound the radius by the turn that fits
                    // on the incoming and outgoing segments.
                    if (angle > PI * Real(0.5)) {
                        radius = std::min(radius, std::min(length, nextLength) *
                                                      std::max(Real(0), (REAL)cos(angle * Real(0.5))) /
                                                      (2 * (REAL)sin(angle * Real(0.5))));
                    }
                    // Budget slip from the water's lateral grip and the
                    // corridor width, instead of crawling through every turn.
                    const REAL clearance = std::min(node->trackWidth, next->trackWidth);
                    const REAL slipBudget = std::max(Real(150), std::min(Real(700), clearance * Real(0.3)));
                    const REAL lateralAcceleration =
                        5 * (assisted ? FrBoatAssist::Grip : 1) * body->Centre.InvMass * slipBudget;
                    const REAL cornerSpeed =
                        std::min((REAL)sqrt(lateralAcceleration * std::max(Real(50), radius)),
                                 (assisted ? FrBoatAssist::TurnRate : Real(1.6)) * radius);
                    // Leave time for engine reversal before braking.
                    const REAL brakeDistance = std::max(Real(0), distance - speed * Real(0.3) - look * Real(0.25));
                    // Ease off before turn-in, then release on the way out.
                    const REAL proximity = std::max(
                        Real(0), 1 - brakeDistance / std::max(Real(1), speed * Real(0.8) + look * Real(0.5)));
                    upcomingTurnRate = std::max(upcomingTurnRate, proximity * speed / std::max(Real(50), radius));
                    desiredSpeed = std::min(desiredSpeed,
                                            (REAL)sqrt(cornerSpeed * cornerSpeed + 2 * braking * brakeDistance));
                }
            }
        }
        if (haveTarget && distance > horizon + look)
            break;
        node = next;
    }
    if (!validTarget) {
        player->controls.dx = player->controls.dy = 0;
        state.aiDriving = FALSE;
        return;
    }

    boatTraffic(player, targetTangent, braking, desiredSpeed);
    FrVector3 target;
    VecMinusVec(&ai->destPos, &body->Centre.Pos, &target);
    // Predict cross-track drift during the steering response, without
    // chasing vertical wave motion.
    const REAL alongVelocity = VecDotVec(&body->Centre.Vel, &targetTangent);
    const REAL driftTime = assisted ? Real(0.2) : Real(0.65);
    target.v[X] -= (body->Centre.Vel.v[X] - targetTangent.v[X] * alongVelocity) * driftTime;
    target.v[Z] -= (body->Centre.Vel.v[Z] - targetTangent.v[Z] * alongVelocity) * driftTime;
    flatten(&target);
    // Anticipate a bank hit along the actual direction of travel: aim into
    // open water and brake only as much as the clearance needs.
    FrVector3 travel = body->Centre.Vel, bankNormal = {};
    travel.v[Y] = 0;
    if (speed < 150)
        travel = ai->forwardVec;
    const REAL probeLength =
        std::min(Real(2500), std::max(Real(400), speed * Real(0.3) + speed * speed / (2 * braking)));
    // The probes are rays through the collision grid; casting them at 20 Hz
    // is plenty for steering and keeps a full grid of boats cheap. A cached
    // clearance is aged by the distance travelled since it was measured.
    state.aiBankTime -= TimeStep;
    if (state.aiBankTime <= 0) {
        state.aiBank = bankDistance(player, travel, probeLength, &state.aiBankNormal);
        state.aiBankLength = probeLength;
        state.aiBankTime = Real(0.05);
    } else if (state.aiBank < state.aiBankLength)
        state.aiBank = std::max(Real(0), state.aiBank - speed * TimeStep);
    // No hit within the last probe means open water up to the current one.
    const REAL bank = state.aiBank < state.aiBankLength ? std::min(state.aiBank, probeLength) : probeLength;
    bankNormal = state.aiBankNormal;
    if (bank < probeLength) {
        const REAL urgency = 1 - bank / probeLength;
        VecPlusEqScalarVec(&target, 2 * urgency, &bankNormal);
        NormalizeVector(&target);
        desiredSpeed = std::min(desiredSpeed, (REAL)sqrt(2 * braking * std::max(Real(0), bank - speed * Real(0.2))));
    }
    CopyVec(&target, &ai->forwardVecDest);
    const REAL forward = VecDotVec(&target, &ai->forwardVec);
    ai->cosAngleToRacingLine = forward;
    ai->absCosAngleToRacingLine = std::fabs(forward);
    const REAL side = ai->forwardVec.v[Z] * target.v[X] - ai->forwardVec.v[X] * target.v[Z];
    const REAL heading = (REAL)atan2(side, forward);
    const REAL lateral =
        ai->forwardVec.v[Z] * body->Centre.Vel.v[X] - ai->forwardVec.v[X] * body->Centre.Vel.v[Z];
    // Aim against sideways drift.
    const REAL slip = (REAL)atan2(lateral, std::max(Real(300), speed));
    const REAL yaw = body->AngVel.v[Y];
    const REAL turnRate = assisted ? FrBoatAssist::TurnRate : Real(1.6);
    const REAL wantedYaw =
        clampValue((assisted ? Real(2.8) : Real(1.5)) * heading - Real(0.7) * slip, -turnRate, turnRate);
    FrVector3 angularResponse;
    MatMulVec(&body->WorldInvInertia, &body->Centre.WMatrix.mv[U], &angularResponse);
    const REAL yawAcceleration = std::max(
        Real(1), std::fabs(15000 * (assisted ? FrBoatAssist::Torque : 1) * angularResponse.v[Y]));
    // Invert the rudder's torque response and anticipate the steering lag.
    const REAL predictedYaw = yaw + (assisted ? 0 : yawAcceleration * car->SteerAngle * Real(0.12));
    const REAL rudder = clampValue(
        (4 * (wantedYaw - predictedYaw) + body->AngResistance * FRICTION_TIME_SCALE * yaw) / yawAcceleration, -1, 1);
    // CPU steering is cubed by the control code: undo that transfer function.
    player->controls.dx = (signed char)(std::cbrt(rudder) * CTRL_RANGE_MAX);

    // Align speed with the actual destination, not the drift-corrected aim,
    // so countersteering is not mistaken for going astray.
    FrVector3 routeDirection;
    VecMinusVec(&ai->destPos, &body->Centre.Pos, &routeDirection);
    flatten(&routeDirection);
    const REAL alignment = std::max(Real(0), VecDotVec(&routeDirection, &ai->forwardVec));
    desiredSpeed *= std::min(Real(1), alignment / Real(0.65));
    if (!ai->pCurNode)
        desiredSpeed = std::min(desiredSpeed, Real(500));
    const REAL forwardSpeed = VecDotVec(&body->Centre.Vel, &ai->forwardVec);
    // Hold thrust against drag at the target speed, accelerate out of bends,
    // coast when drag suffices and reverse only when the plan needs it.
    REAL throttle = clampValue((drag * forwardSpeed + 3 * (desiredSpeed - speed)) / std::max(Real(300), acceleration),
                               -1, 1);
    // More thrust in a hard turn means more drift: lift off progressively,
    // keeping steering, launch and any braking already requested.
    REAL turnLoad = std::max(upcomingTurnRate, std::max(std::fabs(wantedYaw), std::fabs(yaw))) / Real(1.2);
    turnLoad = std::max(turnLoad, std::fabs(slip) / Real(0.35));
    turnLoad = std::min(Real(1), turnLoad) * clampValue((speed - 250) / 500, 0, 1);
    throttle = std::min(throttle, 1 - kCornerLiftStrength * turnLoad);
    // Arrest reverse motion with forward thrust before accelerating.
    if (forwardSpeed < -50)
        throttle = 1;
    if (alignment < Real(0.1) && speed < 150)
        throttle = 0;
    // Back off briefly after running into a bank, instead of reversing for a
    // single contact frame and then driving straight back into it.
    state.aiRecoveryTime = std::max(Real(0), state.aiRecoveryTime - TimeStep);
    if (body->NWorldContacts && speed < MPH2OGU_SPEED * 3 && state.aiRecoveryTime == 0) {
        state.aiReverseTime = Real(0.65);
        state.aiRecoveryTime = Real(1.65);
    }
    if (state.aiReverseTime > 0) {
        state.aiReverseTime = std::max(Real(0), state.aiReverseTime - TimeStep);
        throttle = Real(-0.6);
    }
    player->controls.dy = (signed char)(-throttle * CTRL_RANGE_MAX);
    state.aiDriving = state.aiReverseTime <= 0;
}

} // namespace

void FrProcessBoatDriver(FrPlayer* player) {
    FrCar& car = player->car;
    FrBoatState& state = FrBoatStateFor(&car);
    CAR_AI& ai = player->driverState;
    player->controls.dx = player->controls.dy = 0;
    ai.AIState = CAI_S_RACE;
    if (CountdownTime) {
        state.aiReverseTime = state.aiRecoveryTime = 0;
        state.aiDriving = FALSE;
        return;
    }
    if (car.InWater || car.Body->NWorldContacts || state.aiReverseTime > 0) {
        boatControls(player);
    } else {
        // Airborne over a jump: keep the propeller spinning for the landing.
        state.aiDriving = FALSE;
        player->controls.dy = -CTRL_RANGE_MAX;
    }
}
