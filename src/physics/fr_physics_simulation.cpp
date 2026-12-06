#include "render/fr_render_cpu_profile.h"
#include "system/fr_system_engine_headers.h"
#include "network/fr_network_session.h"
#include "race/fr_race_replay.h"
unsigned long TimerDiff = 0, OverlapTime = 0;
void DefaultPhysicsLoop() {
    unsigned long iStep;
    REAL oldTimeStep = TimeStep;

    unsigned long totalTime;

    // Calculate the time step for this set of physics loops
    // MS2TIME ((_t) * (TimerFreq / 1000))
    TimeStep = PHYSICSTIMESTEP / 1000.0f;
    totalTime = TimerDiff + OverlapTime;
    // NPhysicsLoops = totalTime / MS2TIME(PHYSICSTIMESTEP);
    NPhysicsLoops = (totalTime * 1000) / (PHYSICSTIMESTEP * TimerFreq);
    // OverlapTime = totalTime - (NPhysicsLoops * MS2TIME(PHYSICSTIMESTEP));
    OverlapTime = totalTime - ((NPhysicsLoops * (PHYSICSTIMESTEP * TimerFreq)) / 1000);

#ifndef GAZZA_TEACH_CAR_HANDLING
    if (NPhysicsLoops > 10) {
        TotalRacePhysicsTime += (NPhysicsLoops - 10) * PHYSICSTIMESTEP;
        NPhysicsLoops = 10;
    }
#endif

    // do the physics loops
    for (iStep = 0; iStep < NPhysicsLoops; iStep++) {
        static fr::CpuProfile<4> timing("physicsStep", {"controls", "replay", "movement", "collisions"});
        timing.begin();

        // Update AI time step
        CAI_UpdateTimeStep(PHYSICSTIMESTEP);

        // Get control inputs
        CON_DoPlayerControl();

        // Update Gravity Field
        REAL time = TotalRacePhysicsTime / 1000.0f;
        UpdateGravityField(time, CurrentLevelInfo.RockX, CurrentLevelInfo.RockZ, CurrentLevelInfo.RockTimeX,
                           CurrentLevelInfo.RockTimeZ);

        // Store replay data
        timing.mark(0);
        //      if (CountdownTime == 0) {
        RPL_StoreAllObjectReplayData();
        timing.mark(1);
        //      }

        // GRD_UpdateObjGrid();

        // Move game objects
        MOV_MoveObjects();
        timing.mark(2);

        // Deal with the collisions of the objects
        COL_DoObjectCollisions();
        timing.mark(3);
        timing.end();
        fr_online::afterPhysicsStep();

        // Update Wind force field
        UpdateWindField();

        // Calculate time for ghost, replay and remote interpolation
        TotalRacePhysicsTime += PHYSICSTIMESTEP;
    }

    // clean up
    TimeStep = oldTimeStep;
}

void ReplayPhysicsLoop() {
    REAL oldTimeStep = TimeStep;

    unsigned long iStep;
    unsigned long totalTime;

    // Calculate the time step for this set of physics loops
    totalTime = TimerDiff + OverlapTime;
    NPhysicsLoops = totalTime / MS2TIME(PHYSICSTIMESTEP);
    TimeStep = PHYSICSTIMESTEP / 1000.0f;
    if (NPhysicsLoops > 10)
        NPhysicsLoops = 10;
    OverlapTime = totalTime - (NPhysicsLoops * MS2TIME(PHYSICSTIMESTEP));

    // do the physics loops
    for (iStep = 0; iStep < NPhysicsLoops; iStep++) {

        // Calculate time for ghost, replay and remote interpolation
        //      if (CountdownTime == 0)
        TotalRacePhysicsTime += PHYSICSTIMESTEP;

        // Store replay data
        RPL_RestoreAllObjectReplayData();

        // Get control inputs
        CON_DoPlayerControl();

        // Update Gravity Field
        REAL time = TotalRacePhysicsTime / 1000.0f;
        UpdateGravityField(time, CurrentLevelInfo.RockX, CurrentLevelInfo.RockZ, CurrentLevelInfo.RockTimeX,
                           CurrentLevelInfo.RockTimeZ);

        // GRD_UpdateObjGrid();

        // Move game objects
        MOV_MoveObjects();

        // Deal with the collisions of the objects
        COL_DoObjectCollisions();
        fr_online::afterPhysicsStep();

        // Update Wind force field
        UpdateWindField();
    }

    // clean up
    TimeStep = oldTimeStep;
}
