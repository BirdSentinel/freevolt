#include "render/fr_render_cpu_profile.h"
#include "race/fr_race_split_screen.h"
//-----------------------------------------------------------------------------
// File: fr_physics_motion.cpp
//
// Desc: Object processing code
//
// Re-Volt (Generic) Copyright (c) Probe Entertainment 1998
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#include "system/fr_system_engine.h"
#include "network/fr_network_session.h"
#include "system/fr_system_globals.h"
#include "math/fr_math_geometry.h"
#include "render/fr_render_particles.h"
#include "render/fr_render_models.h"
#include "object/fr_object_antenna.h"
#include "physics/fr_physics_collision.h"
#include "physics/fr_physics_rigid_body.h"
#include "vehicle/fr_vehicle_car.h"
#include "vehicle/fr_vehicle_controls.h"
#include "object/fr_object_registry.h"
#include "input/fr_input_dispatch.h"
#include "level/fr_level_loader.h"
#include "race/fr_race_players.h"
#include "physics/fr_physics_force_fields.h"
#include "race/fr_race_replay.h"
#include "ui/fr_ui_title_screen.h"
#include "race/fr_race_ghost.h"
#include "physics/fr_physics_motion.h"
#include "race/fr_race_boat_runtime.h"
#include "system/fr_system_timing.h"
#include "input/fr_input_device.h"
#include "object/fr_object_factory.h"
#include "object/fr_object_train_route.h"
#include "object/fr_object_weapons.h"

//
// Global function prototypes
//

void MOV_MoveObjects(void);
void MOV_MoveBody(OBJECT* bodyObj);
void MOV_DropBody(OBJECT* obj);
void MOV_MoveCarNew(OBJECT* CarObj);
void MOV_DropCar(OBJECT* carObj);
void MOV_MoveGhost(OBJECT* CarObj);
void MOV_MoveTrain(OBJECT* obj);
void UpdateReplayPlayer(OBJECT* obj);
void UpdateRemotePlayer(OBJECT* obj);

//--------------------------------------------------------------------------------------------------------------------------

///////////////////
// move all objects
///////////////////

void MOV_MoveObjects(void) {
    static fr::CpuProfile<2> timing("movement", {"cars", "objects"});
    OBJECT *obj, *next;

    obj = OBJ_ObjectHead;
    while (obj != NULL) {
        next = obj->next;

        fr_online::syncRemote(obj);
        if (obj->movementHandler && obj->flag.Move) {
            timing.begin();
            // Move handler
            FrVector3 previousPosition = obj->body.Centre.Pos;
            obj->movementHandler(obj);
            if (obj->player) {
                extern void FrUpdateCarEnvironment(FrCar*, const FrVector3*);
                FrUpdateCarEnvironment(&obj->player->car, &previousPosition);
            }
            timing.mark(obj->player ? 0 : 1);
        }
        obj->renderflag.visible = FALSE;

        obj = next;
    }
    timing.end();
}

////////////////////////////////////////////////////////////////
//
// Update the replay player's position if necessary
//
////////////////////////////////////////////////////////////////

void UpdateReplayPlayer(OBJECT* obj) {
    CAR_REMOTE_DATA* rem2;
    FrCar* car = &obj->player->car;

    rem2 = &car->RemoteData[car->NewDat];

    if (rem2->NewData) {
        CopyVec(&rem2->Pos, &obj->body.Centre.Pos);
        CopyVec(&rem2->Vel, &obj->body.Centre.Vel);
        CopyVec(&rem2->AngVel, &obj->body.AngVel);
        CopyQuat(&rem2->Quat, &obj->body.Centre.Quat);
        NormalizeQuat(&obj->body.Centre.Quat);
        QuatToMat(&obj->body.Centre.Quat, &obj->body.Centre.WMatrix);
        rem2->NewData = FALSE;
    }
}

/////////////////////////////////////////////////////////////////////
//
// UpdateRemotePlayer: if a new packet has been received from a
// remote player, put the new values into its structure.
//
/////////////////////////////////////////////////////////////////////

#define REMOTE_POS_INTERP_SCALE Real(0.01f)
#define REMOTE_QUAT_INTERP_SCALE Real(0.1f)
#define MOVE_INTERP_TIMEOUT Real(0.5f)

REAL time0, time1, time2, timeNow;

void UpdateRemotePlayer(OBJECT* obj) {
#if FALSE
    CAR_REMOTE_DATA* rem;
    FrCar* car;

    car = &obj->player->car;
    rem = &car->RemoteData[car->NewDat];

    // Make sure there is new data
    if (!rem->NewData)
        return;

    CopyVec(&rem->Pos, &car->Body->Centre.Pos);
    CopyVec(&rem->Vel, &car->Body->Centre.Vel);
    CopyVec(&rem->AngVel, &car->Body->AngVel);
    CopyQuat(&rem->Quat, &car->Body->Centre.Quat);

    // Flag data as used
    rem->NewData = FALSE;

#else
    // REAL time0, time1, time2, timeNow;
    CAR_REMOTE_DATA *rem0, *rem1, *rem2;
    FrCar* car = &obj->player->car;

    rem0 = &car->RemoteData[car->OldDat];
    rem1 = &car->RemoteData[car->Dat];
    rem2 = &car->RemoteData[car->NewDat];

    if (car->RemoteNStored == 3) {
        // Calculate a destination from previously stored positions
        timeNow = (TotalRacePhysicsTime - rem0->Time) /
                  Real(1000); // unsigned times causes HUGE result if (rem0->Time > TimeRacePhysicsTime)
        time0 = ZERO;
        time1 = (rem1->Time - rem0->Time) / Real(1000);
        time2 = (rem2->Time - rem0->Time) / Real(1000);

        //
        //        if ((time1 < MOVE_INTERP_TIMEOUT) && (abs(time2 - time1) < MOVE_INTERP_TIMEOUT) &&
        //        (abs(timeNow - time2) < MOVE_INTERP_TIMEOUT)) {
        if (0) {
            //$BUG: Bad things were happening when we ran the code below.
            /// Specifically, time2==time1 caused NAN results in QuadInterpVec(),
            /// which got propagated through all computations here.  As a result, you'd
            /// get funky things like disappearing remote cars and a low framerate at
            /// startup, plus the cars would be sunken half way into the ground when they
            /// finally reappeared!
            ///
            /// Eventually we'll probably want to do some interpolation/extrapolation
            /// based on the time value, but bypassing this code fixed the problem
            /// for now (by falling back to direct data copy, without the extrapolation).
            //$END_MODIFICATIONS
            FrVector3 dPos, newPos;
            COLLINFO_WHEEL* wheelColl;
            COLLINFO_BODY* bodyColl;

            // Extrapolate position
            QuadInterpVec(&rem0->Pos, time0, &rem1->Pos, time1, &rem2->Pos, time2, timeNow,
                          &obj->ReplayStoreInfo.InterpPos);
            ScalarVecPlusScalarVec(ONE - REMOTE_POS_INTERP_SCALE, &obj->body.Centre.Pos,
                                   REMOTE_POS_INTERP_SCALE, &obj->ReplayStoreInfo.InterpPos, &newPos);
            ;
            VecMinusVec(&newPos, &obj->body.Centre.Pos, &dPos);

            // Remove component of change in position that goes into collision
            for (bodyColl = obj->body.BodyCollHead; bodyColl != NULL; bodyColl = bodyColl->Next) {
                if (bodyColl->Body2 == &BDY_MassiveBody) {
                    RemoveComponent(&dPos, PlaneNormal(&bodyColl->Plane));
                }
            }
            for (wheelColl = obj->player->car.WheelCollHead; wheelColl != NULL; wheelColl = wheelColl->Next) {
                if (wheelColl->Body2 == &BDY_MassiveBody) {
                    RemoveComponent(&dPos, PlaneNormal(&wheelColl->Plane));
                }
            }
            VecPlusEqVec(&obj->body.Centre.Pos, &dPos);

            // Extrapolate quaternion
            if (abs(time2 - time1) > Real(0.001f)) {
                SLerpQuat(&rem1->Quat, &rem2->Quat, (timeNow - time1) / (time2 - time1),
                          &obj->ReplayStoreInfo.InterpQuat);
                ScalarQuatPlusScalarQuat(ONE - REMOTE_QUAT_INTERP_SCALE, &obj->body.Centre.Quat,
                                         REMOTE_QUAT_INTERP_SCALE, &obj->ReplayStoreInfo.InterpQuat,
                                         &obj->body.Centre.Quat);

                NormalizeQuat(&obj->body.Centre.Quat);
                QuatToMat(&obj->body.Centre.Quat, &obj->body.Centre.WMatrix);
            }

            car->RemoteTimeout = FALSE;
        } else {
            car->RemoteTimeout = TRUE;
            car->RemoteNStored = 1;
        }
    }

    // Update the velocity, ang velocity, and quaternion if there is new data
    if (rem2->NewData && car->RemoteNStored > 0) {
        if (car->RemoteTimeout) {
            CopyVec(&rem2->Pos, &obj->body.Centre.Pos);
            CopyQuat(&rem2->Quat, &obj->body.Centre.Quat);
            NormalizeQuat(&obj->body.Centre.Quat);
            QuatToMat(&obj->body.Centre.Quat, &obj->body.Centre.WMatrix);
        }
        CopyVec(&rem2->Vel, &obj->body.Centre.Vel);
        CopyVec(&rem2->AngVel, &obj->body.AngVel);
        rem2->NewData = FALSE;
    }

#endif
}

////////////////////////////////////////////////////////////////
//
// Update RemoteObject
//
////////////////////////////////////////////////////////////////

void UpdateRemoteObject(OBJECT* obj) {
#if FALSE
    OBJECT_REMOTE_DATA* rem;

    // Is there new data?
    rem = &obj->RemoteData[obj->NewDat];
    if (!rem->NewData)
        return;

    // Copy it to the object
    CopyVec(&rem->Pos, &obj->body.Centre.Pos);
    CopyVec(&rem->Vel, &obj->body.Centre.Vel);
    CopyQuat(&rem->Quat, &obj->body.Centre.Quat);
    CopyVec(&rem->AngVel, &obj->body.AngVel);
    QuatToMat(&obj->body.Centre.Quat, &obj->body.Centre.WMatrix);
    rem->NewData = FALSE;
#else
    bool remoteTimeout;
    OBJECT_REMOTE_DATA *rem0, *rem1, *rem2;

    rem0 = &obj->RemoteData[obj->OldDat];
    rem1 = &obj->RemoteData[obj->Dat];
    rem2 = &obj->RemoteData[obj->NewDat];

    if (obj->RemoteNStored == 3) {
        // Calculate a destination from previously stored positions
        timeNow = (TotalRacePhysicsTime - rem0->Time) / Real(1000);
        time0 = ZERO;
        time1 = (rem1->Time - rem0->Time) / Real(1000);
        time2 = (rem2->Time - rem0->Time) / Real(1000);

        if ((time1 < MOVE_INTERP_TIMEOUT) && (abs(time2 - time1) < MOVE_INTERP_TIMEOUT) &&
            (abs(timeNow - time2) < MOVE_INTERP_TIMEOUT)) {
            FrVector3 dPos, newPos;
            COLLINFO_BODY* bodyColl;

            // Extrapolate position
            QuadInterpVec(&rem0->Pos, time0, &rem1->Pos, time1, &rem2->Pos, time2, timeNow,
                          &obj->ReplayStoreInfo.InterpPos);
            ScalarVecPlusScalarVec(ONE - REMOTE_POS_INTERP_SCALE, &obj->body.Centre.Pos,
                                   REMOTE_POS_INTERP_SCALE, &obj->ReplayStoreInfo.InterpPos, &newPos);
            ;
            VecMinusVec(&newPos, &obj->body.Centre.Pos, &dPos);

            // Remove component of change in position that goes into collision
            for (bodyColl = obj->body.BodyCollHead; bodyColl != NULL; bodyColl = bodyColl->Next) {
                if (bodyColl->Body2 == &BDY_MassiveBody) {
                    RemoveComponent(&dPos, PlaneNormal(&bodyColl->Plane));
                }
            }
            VecPlusEqVec(&obj->body.Centre.Pos, &dPos);

            // Extrapolate quaternion
            if (abs(time2 - time1) > Real(0.001f)) {
                SLerpQuat(&rem1->Quat, &rem2->Quat, (timeNow - time1) / (time2 - time1),
                          &obj->ReplayStoreInfo.InterpQuat);
                ScalarQuatPlusScalarQuat(ONE - REMOTE_QUAT_INTERP_SCALE, &obj->body.Centre.Quat,
                                         REMOTE_QUAT_INTERP_SCALE, &obj->ReplayStoreInfo.InterpQuat,
                                         &obj->body.Centre.Quat);

                NormalizeQuat(&obj->body.Centre.Quat);
                QuatToMat(&obj->body.Centre.Quat, &obj->body.Centre.WMatrix);
            }

            remoteTimeout = FALSE;
        } else {
            remoteTimeout = TRUE;
            obj->RemoteNStored = 1;
        }
    } else {
        remoteTimeout = TRUE;
    }

    // Update the velocity, ang velocity, and quaternion if there is new data
    if (rem2->NewData && obj->RemoteNStored > 0) {
        if (remoteTimeout) {
            CopyVec(&rem2->Pos, &obj->body.Centre.Pos);
            CopyQuat(&rem2->Quat, &obj->body.Centre.Quat);
            NormalizeQuat(&obj->body.Centre.Quat);
            QuatToMat(&obj->body.Centre.Quat, &obj->body.Centre.WMatrix);
        }
        CopyVec(&rem2->Vel, &obj->body.Centre.Vel);
        CopyVec(&rem2->AngVel, &obj->body.AngVel);
        rem2->NewData = FALSE;
    }

#endif
}

/////////////////////////////////////////////////////////////////////
//
// MOV_MoveBodyClever: move an object. If the object has not moved for
// a while, stop moving it until a new collision with a moving body
// occurs.
//
/////////////////////////////////////////////////////////////////////

void MOV_MoveBodyClever(OBJECT* obj) {
    // The network owner decides sleep/wake; keep remote contacts live.
    if (fr_online::remoteObject(obj)) {
        MOV_MoveBody(obj);
        return;
    }

    // See if the body is moving
    // if ((abs(obj->body.Centre.Vel.v[X]) < MOVE_MIN_VEL) && (abs(obj->body.Centre.Vel.v[Y]) < MOVE_MIN_VEL)
    // && (abs(obj->body.Centre.Vel.v[Z]) < MOVE_MIN_VEL)) {
    if ((abs(obj->body.Centre.Vel.v[X]) < TO_VEL(Real(30))) &&
        (abs(obj->body.Centre.Vel.v[Y]) < TO_VEL(Real(30))) &&
        (abs(obj->body.Centre.Vel.v[Z]) < TO_VEL(Real(30))) &&
        (abs(obj->body.AngVel.v[X]) < TO_ANGVEL(Real(1.0))) &&
        (abs(obj->body.AngVel.v[Y]) < TO_ANGVEL(Real(1.0))) &&
        (abs(obj->body.AngVel.v[Z]) < TO_ANGVEL(Real(1.0)))) {
        obj->body.NoMoveTime += TimeStep;
    } else {
        obj->body.NoMoveTime = ZERO;
    }

    // if body has not moved for a while, stop moving it altogether
    if ((obj->body.NoMoveTime > MOVE_MAX_NOMOVETIME)) {
        obj->defaultcollhandler = obj->collisionHandler;
        obj->defaultmovehandler = obj->movementHandler;
        obj->collisionHandler = (COLL_HANDLER)COL_WaitForCollision;
        obj->movementHandler = NULL;
        obj->body.NoMoveTime = ZERO;
        obj->body.Stacked = TRUE;
        SetVecZero(&obj->body.Centre.Vel);
        SetVecZero(&obj->body.AngVel);
        UpdateObjectGrid(obj);
        obj->body.CollSkin.AllowWorldColls = FALSE;
        return;
    }

    // Move the object as normal
    MOV_MoveBody(obj);
}

/////////////////////////////////////////////////////////////////////
//
// MOV_MoveBody: basic body moving
//
/////////////////////////////////////////////////////////////////////

void MOV_MoveBody(OBJECT* bodyObj) {
    if (IsMultiPlayer() && bodyObj->ServerControlled && !CountdownTime) {
        UpdateRemoteObject(bodyObj);
    }

    // Move the body
    UpdateBody(&bodyObj->body, TimeStep);

    // Put it in the grid system
    UpdateObjectGrid(bodyObj);
}

////////////////////////////////////////////////////////////////
//
// Mova a car
//
////////////////////////////////////////////////////////////////

void MOV_MoveCarNew(OBJECT* carObj) {
    int ii, iWheel, nPowered;
    FrCar* car = &carObj->player->car;
    FrVector3 bodyShift;

    Assert(carObj->Type == OBJECT_TYPE_CAR || carObj->Type == OBJECT_TYPE_TROLLEY);

    switch (carObj->player->type) {
        case PLAYER_REMOTE:
            UpdateRemotePlayer(carObj);
            break;
        case PLAYER_REPLAY:
            UpdateReplayPlayer(carObj);
        default:
            break;
    }

    // Don't move cars if they aren't moving!
    if (abs(car->Body->Centre.Vel.v[X]) < TO_VEL(Real(20)) &&
        abs(car->Body->Centre.Vel.v[Z]) < TO_VEL(Real(20)) &&
        abs(car->Body->Centre.Vel.v[Y]) < TO_VEL(Real(20)) &&
        abs(car->Body->AngVel.v[X]) < TO_ANGVEL(Real(0.5)) &&
        abs(car->Body->AngVel.v[Y]) < TO_ANGVEL(Real(0.5)) &&
        abs(car->Body->AngVel.v[Z]) < TO_ANGVEL(Real(0.5))) {
        car->Body->NoMoveTime += TimeStep;
    } else {
        car->Body->NoMoveTime = ZERO;
    }

    if (car->EngineVolt == 0 && car->SteerAngle == 0 &&
        (carObj->player->controls.lastdigital & ~CTRL_FULLBRAKE) == 0 &&
        carObj->player->controls.lastdy == 0 && car->Body->NoMoveTime > TO_TIME(Real(0.1)) &&
        !car->Righting && car->NWheelFloorContacts == 0 && car->Body->NOtherContacts == 0 &&
        (car->Body->NBodyColls > 1 || car->Body->Stacked) // stoppedMove)
    ) {
        car->Body->Stacked = TRUE;
    } else {
        car->Body->Stacked = FALSE;
    }

    // Stop body moving if its has stopped moving!
    if (car->Body->Stacked) {
        SetVecZero(&car->Body->Centre.Impulse);
        SetVecZero(&car->Body->AngImpulse);
        SetVecZero(&car->Body->Centre.Vel);
        SetVecZero(&car->Body->AngVel);
        SetVecZero(&car->Body->Centre.Shift);
        car->Wheel[FL].Vel = ZERO;
        car->Wheel[FR].Vel = ZERO;
        car->Wheel[BL].Vel = ZERO;
        car->Wheel[BR].Vel = ZERO;
    }

    // Move the car according to the impulses applied to it
    CopyVec(&car->Body->Centre.Shift, &bodyShift);
    UpdateBody(car->Body, TimeStep);
    CopyBBox(&car->Body->CollSkin.BBox, &car->BBox);

    if (GameSettings.PlayMode != MODE_SIMULATION) {
        AddPosRadToBBox(&car->BBox, &car->Body->Centre.Pos, car->CollRadius);

        for (ii = 0; ii < car->NBodySpheres; ii++) {
            VecMulMat(&car->BodySphere[ii].Pos, &car->Body->Centre.WMatrix, &car->CollSphere[ii].Pos);
            VecPlusEqVec(&car->CollSphere[ii].Pos, &car->Body->Centre.Pos);
#if CALC_GOOD_CAR_BBOXES
            AddPosRadToBBox(&car->BBox, &car->CollSphere[ii].Pos, car->CollSphere[ii].Radius);
#else
            AddPosRadToBBox(&car->BBox, &car->CollSphere[ii].Pos,
                            car->CollSphere[ii].Radius + TO_LENGTH(Real(15)));
#endif
        }
    }

    // Move the wheels relative to the car
    car->Revs = ZERO;
    nPowered = 0;

    for (iWheel = 0; iWheel < CAR_NWHEELS; iWheel++) {
        if (IsWheelPresent(&car->Wheel[iWheel])) {
            VecPlusEqVec(&car->Wheel[iWheel].CentrePos, &bodyShift);
            UpdateCarWheel(car, iWheel, TimeStep);
#if !CALC_GOOD_CAR_BBOXES
            if (GameSettings.PlayMode == MODE_SIMULATION)
#endif
            {
                AddPosRadToBBox(&car->BBox, &car->Wheel[iWheel].CentrePos, car->Wheel[iWheel].Radius);
            }
        }
        // Calculate car revs
        if (IsWheelPowered(&car->Wheel[iWheel])) {
            car->Revs += 8 * MulScalar(car->Wheel[iWheel].AngVel, car->Wheel[iWheel].Radius);
            nPowered++;
        }
    }
    if (nPowered > 0) {
        car->Revs /= nPowered;
    }

    // Move the Aerial
    if (CarHasAerial(car)) {
        UpdateCarAerial2(car, TimeStep);
    }

    // Put it in the grid system
    UpdateObjectGrid(carObj);
}

/////////////////////////////////////////////////////////////////////
//
// Move a boat (vehicle with "BOAT 1" in its parameters).
//
// Ported from the boat move handler of the original boat code, which is a
// variant of the UFO handler: while the boat is in a water box the propeller
// pushes it along its look axis, the hull resists sideways drift, the water
// lifts it, the rudder turns it and it is kept upright. Out of the water there
// is no drive and no steering (the wheels are unpowered and unsteered and have
// almost no grip, see SetupCar), so the hull just slides on.
//
/////////////////////////////////////////////////////////////////////

// Water propulsion, keel, rudder and buoyancy for a boat. Port of the boat
// handling from the draft code: the hull floats at its waterline through a
// damped buoyancy impulse instead of the old partial anti-gravity push, which
// let the boat repeatedly sink and pop back up.
static void FrApplyBoatImpulses(OBJECT* carObj, long powered) {
    FrPlayer* player = carObj->player;
    FrCar* car = &player->car;
    if (!car->InWater)
        return;

    NEWBODY* body = &carObj->body;
    PARTICLE* centre = &body->Centre;
    FrMatrix3* mat = &centre->WMatrix;
    const REAL dt = TimeStep;
    const long assisted = powered && FrBoatAssistEnabled(player);

    // Oil slicks: while the hull is in a slick the effect ramps up fast;
    // after leaving it fades back over three seconds,
    // so the boat only slowly accelerates back to its original speed.
    FrBoatState& boatState = FrBoatStateFor(car);
    long inOil = FALSE;
    for (long iOil = 0; iOil < OilSlickCount; ++iOil) {
        const REAL dx = OilSlickList[iOil].X - centre->Pos.v[X];
        if (abs(dx) > OilSlickList[iOil].Radius)
            continue;
        const REAL dz = OilSlickList[iOil].Z - centre->Pos.v[Z];
        if (abs(dz) > OilSlickList[iOil].Radius)
            continue;
        if (dx * dx + dz * dz > OilSlickList[iOil].SquaredRadius)
            continue;
        if (centre->Pos.v[Y] < OilSlickList[iOil].Ymin || centre->Pos.v[Y] > OilSlickList[iOil].Ymax)
            continue;
        inOil = TRUE;
        break;
    }
    if (inOil) {
        boatState.oilFactor += dt / Real(0.15);
        if (boatState.oilFactor > 1)
            boatState.oilFactor = 1;
    } else {
        boatState.oilFactor -= dt / Real(3);
        if (boatState.oilFactor < 0)
            boatState.oilFactor = 0;
    }
    const REAL oilFactor = boatState.oilFactor;

    // Propeller
    const REAL drive = powered ? 2000 * (assisted ? FrBoatAssist::Thrust : 1) * car->EngineVolt * dt *
                                     abs(mat->m[UY])
                               : ZERO;
    // Keel: clamp the grip impulse so it cancels, never reverses, the drift.
    // Players get a firmer keel, so the hull carves through turns instead of
    // sliding flat across the water.
    REAL grip = assisted ? 5 * FrBoatAssist::Grip * dt : 8 * dt;
    if (grip > centre->Mass)
        grip = centre->Mass;
    const REAL lateral = -grip * VecDotVec(&mat->mv[R], &centre->Vel);

    FrVector3 impulse;
    ScalarVecPlusScalarVec(drive, &mat->mv[L], lateral, &mat->mv[R], &impulse);

    // Limit the next horizontal speed to the boat's top speed, including the
    // impulses already queued this step. An oil slick caps it at a third:
    // since the clamp is a hard speed limit, the sinking cap actively brakes
    // the boat and the rising cap meters its recovery.
    const REAL topSpeed = car->TopSpeed * (1 - Real(0.65) * oilFactor);
    if (centre->InvMass > 0 && topSpeed > 0) {
        const REAL x = centre->Vel.v[X] + (centre->Impulse.v[X] + impulse.v[X]) * centre->InvMass;
        const REAL z = centre->Vel.v[Z] + (centre->Impulse.v[Z] + impulse.v[Z]) * centre->InvMass;
        const REAL speed = (REAL)sqrt(x * x + z * z);
        if (speed > topSpeed) {
            const REAL scale = topSpeed / speed;
            impulse.v[X] = (x * scale - centre->Vel.v[X]) / centre->InvMass - centre->Impulse.v[X];
            impulse.v[Z] = (z * scale - centre->Vel.v[Z]) / centre->InvMass - centre->Impulse.v[Z];
        }
    }

    // Whirlpool shove. Added after the top speed clamp on purpose: the
    // cyclone must be able to throw a boat around even at full speed.
    impulse.v[X] += boatState.whirlPushX;
    impulse.v[Z] += boatState.whirlPushZ;
    boatState.whirlPushX = 0;
    boatState.whirlPushZ = 0;

    // Buoyancy. A whirlpool dragging the boat under shifts the target depth
    // down, so the critically damped float actively pulls the hull below the
    // surface; the shift decays away once the cyclone lets go.
    boatState.whirlSink -= Real(400) * dt;
    if (boatState.whirlSink < 0)
        boatState.whirlSink = 0;
    impulse.v[Y] += FrBoatBuoyancyImpulse(body->CollSkin.TightBBox, *mat, centre->Pos.v[Y], centre->Vel.v[Y],
                                          FrBoatStateFor(car).waterSurface + boatState.whirlSink, centre->Mass,
                                          FLD_Gravity, dt);
    ApplyParticleImpulse(centre, &impulse);

    // Rudder. CPU rudders bypass the steering lag; players keep normal handling.
    const REAL rudder = assisted ? FrBoatAssistRudder(player) : car->SteerAngle;
    // Player rudders bite harder, and more so at speed, for sharp, lively turns.
    REAL forwardSpeed = VecDotVec(&mat->mv[L], &centre->Vel);
    if (forwardSpeed < 0)
        forwardSpeed = -forwardSpeed;
    const REAL speedFrac = car->TopSpeed > 0 ? (forwardSpeed < car->TopSpeed ? forwardSpeed / car->TopSpeed : Real(1)) : ZERO;
    const REAL playerTorque = Real(1.35) + Real(0.5) * speedFrac;
    const REAL yaw =
        powered ? Real(15000) * (assisted ? FrBoatAssist::Torque : playerTorque) * rudder * dt : ZERO;
    VecPlusEqScalarVec(&body->AngImpulse, yaw, &mat->mv[U]);
    // Whirlpool spin: stronger than full rudder, so the cyclone wins.
    VecPlusEqScalarVec(&body->AngImpulse, Real(26000) * boatState.whirlYaw * dt, &mat->mv[U]);
    {
        const REAL yawDecay = 1 - 4 * dt > 0 ? 1 - 4 * dt : ZERO;
        boatState.whirlYaw *= yawDecay;
    }

    // Keep the boat upright. Inside a whirlpool the target leans outwards, so
    // the hull visibly banks into the funnel wall instead of staying level.
    FrVector3 downTarget = DownVec;
    downTarget.v[X] += boatState.whirlTiltX;
    downTarget.v[Z] += boatState.whirlTiltZ;

    // Hull attitude. Tilting the down axis forwards lifts the bow; tilting it
    // away from the turn centre leans the hull into the turn.
    {
        // Bow lift: the bow rises slightly under throttle, most while pushing
        // from low speed, and settles back when coasting. Reversing lifts the
        // stern a little instead. A gentle bob rides on top while under way.
        const REAL throttle = powered ? car->EngineVolt : ZERO;
        const REAL liftTarget = throttle > 0 ? throttle * (Real(0.035) + Real(0.04) * (1 - speedFrac) + Real(0.02) * speedFrac)
                                             : throttle * Real(0.035);
        boatState.bowLift += (liftTarget - boatState.bowLift) * (dt * 4 < 1 ? dt * 4 : Real(1));
        boatState.bobPhase += dt * (Real(3.5) + Real(3) * speedFrac);
        if (boatState.bobPhase > Real(6.2831853))
            boatState.bobPhase -= Real(6.2831853);
        const REAL bob = (Real(0.008) + Real(0.014) * speedFrac) * (REAL)sin(boatState.bobPhase);

        // Lean: the centripetal acceleration of the turn (angular velocity
        // cross velocity), turned into a tilt away from the turn centre, as a
        // rider leans into a carve.
        FrVector3 turn;
        VecCrossVec(&body->AngVel, &centre->Vel, &turn);
        const REAL leanGain = FLD_Gravity > 0 ? Real(1.2) / FLD_Gravity : ZERO;
        REAL lx = -turn.v[X] * leanGain, lz = -turn.v[Z] * leanGain;
        const REAL leanLen = (REAL)sqrt(lx * lx + lz * lz);
        if (leanLen > Real(0.45)) {
            lx *= Real(0.45) / leanLen;
            lz *= Real(0.45) / leanLen;
        }
        const REAL leanBlend = dt * 6 < 1 ? dt * 6 : Real(1);
        boatState.leanX += (lx - boatState.leanX) * leanBlend;
        boatState.leanZ += (lz - boatState.leanZ) * leanBlend;

        // forward direction in the horizontal plane
        REAL fx = mat->m[LX], fz = mat->m[LZ];
        const REAL flen = (REAL)sqrt(fx * fx + fz * fz);
        if (flen > Real(0.01)) {
            fx /= flen;
            fz /= flen;
        }
        downTarget.v[X] += fx * (boatState.bowLift + bob) + boatState.leanX;
        downTarget.v[Z] += fz * (boatState.bowLift + bob) + boatState.leanZ;
    }
    const REAL tiltDecay = 1 - 3 * dt > 0 ? 1 - 3 * dt : ZERO;
    boatState.whirlTiltX *= tiltDecay;
    boatState.whirlTiltZ *= tiltDecay;
    NormalizeVector(&downTarget);
    FrVector3 rotAxis;
    VecCrossVec(&mat->mv[U], &downTarget, &rotAxis);
    VecPlusEqScalarVec(&body->AngImpulse, 20000 * dt, &rotAxis);
}

void MOV_MoveBoatCar(OBJECT* carObj) {
    FrCar* car = &carObj->player->car;

    FrApplyBoatImpulses(carObj, TRUE);
    MOV_MoveCarNew(carObj);

    // Boats have no powered wheels, so derive the engine revs from the
    // forward speed for the engine sound.
    car->Revs = 8 * abs(VecDotVec(&carObj->body.Centre.WMatrix.mv[L], &carObj->body.Centre.Vel));
}

/////////////////////////////////////////////////////////////////////
//
// Drop a car until its settled on the floor
//
/////////////////////////////////////////////////////////////////////

void MOV_DropCar(OBJECT* carObj) {
    REAL ang;

    carObj->body.Centre.Impulse.v[X] = carObj->body.Centre.Impulse.v[Z] = ZERO;
    ang = VecDotVec(&carObj->body.AngImpulse, &carObj->body.Centre.WMatrix.mv[U]);
    VecPlusEqScalarVec(&carObj->body.AngImpulse, -ang, &carObj->body.Centre.WMatrix.mv[U]);

    // Boats float on the grid during the countdown.
    if (carObj->player && FrIsBoatCar(carObj->player->car.CarType))
        FrApplyBoatImpulses(carObj, FALSE);

    MOV_MoveCarNew(carObj);
}

////////////////////////////////////////////////////////////////
//
// Drop a body ignoring and impulses in horizontal plane
//
////////////////////////////////////////////////////////////////

void MOV_DropBody(OBJECT* obj) {
    REAL ang;

    obj->body.Centre.Impulse.v[X] = obj->body.Centre.Impulse.v[Z] = ZERO;
    ang = VecDotVec(&obj->body.AngImpulse, &obj->body.Centre.WMatrix.mv[U]);
    VecPlusEqScalarVec(&obj->body.AngImpulse, -ang, &obj->body.Centre.WMatrix.mv[U]);
    // obj->body.AngImpulse.v[Y] = ZERO;

    MOV_MoveBodyClever(obj);
}

////////////////////////////////////////////////////////////////
//
// put a car back on ots wheels
//
////////////////////////////////////////////////////////////////

void MOV_RightCar(OBJECT* obj) {
    int iWheel;
    REAL lookLen;
    FrVector3 dR;
    FrMatrix3 mat;
    FrCar* car = &obj->player->car;

    Assert((obj->Type == OBJECT_TYPE_CAR) || (obj->Type == OBJECT_TYPE_TROLLEY));

    // Choose an orientation and destination position
    if (!car->Righting) {

        // New position
        // VecPlusScalarVec(&car->Body->Centre.Pos, TO_LENGTH(Real(50)), &UpVec, &car->DestPos);
        SetVec(&car->DestPos, car->Body->Centre.Pos.v[X], car->Body->Centre.Pos.v[Y] - TO_LENGTH(Real(50)),
               car->Body->Centre.Pos.v[Z]);

        // New look direction
        SetVec(&mat.mv[L], car->Body->Centre.WMatrix.m[LX], ZERO, car->Body->Centre.WMatrix.m[LZ]);
        lookLen = VecLen(&mat.mv[L]);
        if (lookLen > SMALL_REAL) {
            VecDivScalar(&mat.mv[L], lookLen);
        } else {
            SetVec(&mat.mv[L], ONE, ZERO, ZERO);
        }

        // Complete the matrix
        CopyVec(&DownVec, &mat.mv[U]);
        VecCrossVec(&mat.mv[U], &mat.mv[L], &mat.mv[R]);

        // Convert to quaternion (and make sure both are in same hemisphere)
        MatToQuat(&mat, &car->DestQuat);
        ConstrainQuat2(&car->DestQuat, &car->Body->Centre.Quat);

        // set the self-righting flag
        car->Righting = TRUE;
    }

    // Reset some car status variables
    SetVecZero(&car->Body->Centre.Vel);
    SetVecZero(&car->Body->Centre.Impulse);
    SetVecZero(&car->Body->AngVel);
    SetVecZero(&car->Body->AngImpulse);
    if (!car->RightingCollide) {
        SetVecZero(&car->Body->Centre.Shift);
    }
    car->Body->Stacked = FALSE;

    // Right the car
    VecMinusVec(&car->DestPos, &car->Body->Centre.Pos, &dR);
    VecPlusEqScalarVec(&car->Body->Centre.Pos, TimeStep * 10, &dR);
    SLerpQuat(&car->Body->Centre.Quat, &car->DestQuat, TimeStep * 8, &car->Body->Centre.Quat);
    UpdateBody(car->Body, TimeStep);

    for (iWheel = 0; iWheel < CAR_NWHEELS; iWheel++) {
        if (IsWheelPresent(&car->Wheel[iWheel])) {
            UpdateCarWheel(car, iWheel, TimeStep);
        }
    }
    car->Revs = ZERO;

    // Move the Aerial
    if (CarHasAerial(car)) {
        UpdateCarAerial2(car, TimeStep);
    }

    // Check to see if the destination has been reached
    if (car->RightingReachDest) {
        VecMinusVec(&car->Body->Centre.OldPos, &car->Body->Centre.Pos, &dR);
    } else {
        SetVecZero(&dR);
    }
    if ((VecDotVec(&dR, &dR) < SMALL_REAL) &&
        (QuatDotQuat(&car->Body->Centre.Quat, &car->DestQuat) > Real(0.9999))) {
        car->Righting = FALSE;
        obj->movementHandler = obj->defaultmovehandler;
    }
}

////////////////////////////////////////////////////////////////
//
// reposition car
//
////////////////////////////////////////////////////////////////

void MOV_RepositionCar(OBJECT* obj) {
    FrCar* car = &obj->player->car;
    REAL ts;
    CAMERA* resetCamera = CAM_MainCamera;
    if (FrSplitInput.racing) {
        resetCamera = nullptr;
        for (int i = 0; i < FrSplitInput.count; ++i)
            if (FrSplitAudioCameras[i] && FrSplitAudioCameras[i]->Object == obj)
                resetCamera = FrSplitAudioCameras[i];
    }

    // car?

    Assert(obj->Type == OBJECT_TYPE_CAR);

    // dec repos timer

    car->RepositionTimer -= TimeStep;
    if (car->RepositionTimer <= 0) {
        car->RepositionTimer = 0;
        car->RenderFlag = CAR_RENDER_NORMAL;
        FrSplitGhostFinished(obj->player);
        obj->movementHandler = obj->defaultmovehandler;
        return;
    }

    // start fade down?

    if (car->RepositionTimer < TO_TIME(Real(1.5)) && car->RepositionTimer > TO_TIME(Real(1.0)) &&
        !FrSplitInput.racing && GetFadeEffect() == FADE_UP_DONE) {
        if (CAM_MainCamera && (GameSettings.GameType != GAMETYPE_DEMO) &&
            (CAM_MainCamera->Type == CAM_FOLLOW || CAM_MainCamera->Type == CAM_ATTACHED) &&
            (CAM_MainCamera->Object == obj)) {
            SetFadeEffect(FADE_DOWN_STAY);
        }
    }

    // reset car pos

    if (car->RepositionTimer < TO_TIME(Real(1.0)) && !car->RepositionHalf) {

        car->RepositionHalf = TRUE;
        CAI_ResetCar(obj->player);
        obj->player->car.Body->CollSkin.AllowObjColls = TRUE;
        FrSplitGhostFinished(obj->player);
        obj->OutOfBounds = FALSE;

        //---------------

        if (resetCamera && (GameSettings.GameType != GAMETYPE_DEMO) &&
            (resetCamera->Type == CAM_FOLLOW || resetCamera->Type == CAM_ATTACHED) &&
            resetCamera->Object == obj) {
            InitCamPos(resetCamera);

            //---------------
            if (!FrSplitInput.racing) SetFadeEffect(FADE_UP);
        }

        //---------------
    }

    // move car

    ts = TimeStep;

    TimeStep = MulScalar(abs(FROM_TIME(car->RepositionTimer) - Real(1.0)), TimeStep);
    MOV_MoveCarNew(obj);

    TimeStep = ts;
}

/////////////////////////////////////////////////////////////////
//
// move ghost car
//
/////////////////////////////////////////////////////////////////

void MOV_MoveGhost(OBJECT* CarObj) {
    // Interpolate the ghost car data
    InterpGhostData(&CarObj->player->car);

    // Move the aerial
    if (CarHasAerial(&CarObj->player->car)) {
        UpdateCarAerial2(&CarObj->player->car, TimeStep);
    }
}

/////////////////////////////////////////////////////////////////
//
// move toy 2 train
//
/////////////////////////////////////////////////////////////////

void MOV_MoveTrain(OBJECT* obj) {
    FrVector3 vec;

    // move train
    CopyVec(&obj->body.Centre.Pos, &obj->body.Centre.OldPos);
    TRAIN_OBJ* train = (TRAIN_OBJ*)obj->Data;
    if(train->RouteLength>0) {
        train->RouteProgress += TimeStep * Real(200.f);
        train->RouteProgress = (REAL)fmod(train->RouteProgress,fr_train::cycleLength(train->RouteLength));
        VecPlusScalarVec(&train->RouteStart,-train->RouteProgress,
                         &obj->body.Centre.WMatrix.mv[L],&obj->body.Centre.Pos);
    } else {
        // Original Toy World 2 route, retained for untagged legacy objects.
        obj->body.Centre.Pos.v[Z] -= TimeStep * Real(200.0f);
        if (obj->body.Centre.Pos.v[Z] < -11500)
            obj->body.Centre.Pos.v[Z] = -400;
    }
    VecMinusVec(&obj->body.Centre.Pos, &obj->body.Centre.OldPos, &vec);
    TransCollPolys(obj->body.CollSkin.WorldCollPoly, obj->body.CollSkin.NCollPolys, &vec);

    // update collision skin
    BuildWorldSkin(&obj->body.CollSkin, &obj->body.Centre.Pos, &obj->body.Centre.WMatrix);
}

////////////////////////////////////////////////////////////////
//
// Move UFO (almost flies...)
//
////////////////////////////////////////////////////////////////
