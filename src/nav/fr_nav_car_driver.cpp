#include "nav/fr_nav_battle_bots.h"
#include "network/fr_network_session.h"
//-----------------------------------------------------------------------------
// File: fr_nav_car_driver.cpp
//
// Desc: Car AI
//
// Re-Volt (Generic) Copyright (c) Probe Entertainment 1998
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#include "system/fr_system_engine.h"
#include "nav/fr_nav_dispatch.h"
#include "nav/fr_nav_car_driver.h"
#include "race/fr_race_boat.h"
#include "math/fr_math_geometry.h"
#include "race/fr_race_players.h"
#include "nav/fr_nav_zones.h"
#include "system/fr_system_globals.h"
#include "physics/fr_physics_motion.h"
#include "object/fr_object_weapons.h"
#include "object/fr_object_factory.h"
#include "system/fr_system_utilities.h"
#include "nav/fr_nav_progress_nodes.h"
#include "system/fr_system_timing.h"
#include "object/fr_object_pickups.h"
#include "ui/fr_ui_title_screen.h"
#include "race/fr_race_start_grid.h"
#include "level/fr_level_loader.h"
#include "race/fr_race_ghost.h"
#include "input/fr_input_device.h"

/////////////////////////////////
// Temp Shat
/////////////////////////////////
// #undef GAZZA_TEACH_CAR_HANDLING
// #define GAZZA_TEACH_CAR_UNDERSTEER

REAL gGazzaQQQ = Real(1);               //(1);
REAL gGazzaWWW = TO_LENGTH(Real(20));   // 800));
REAL gGazzaEEE = TO_LENGTH(Real(0.35)); // Real(100));    //(250));

/////////////////////////////////
// AI TimeStep
/////////////////////////////////
#define CAI_TIME_STEP_MS (1000 / 30)
#define CAI_TIME_STEP_SECS TO_TIME(ONE / 30) //(Real(CAI_TIME_STEP_MS)/Real(1000))
#define CAI_CORRECT_ANGLE (Real(0.2))

#define OVERTAKE_MIN_TIME TO_TIME(Real(4))
#define CATCHUP_RESTART_DIST TO_LENGTH(Real(200 * 300))

/////////////////////////////////
// CatchUp vars
/////////////////////////////////

// Speed Up / Slow Down - VERY EASY
REAL gCatchUp_SpeedUpVeryEasy[] = {(MPH2OGU_SPEED * 100) / 100, (MPH2OGU_SPEED * 150) / 100,
                                   (MPH2OGU_SPEED * 200) / 100, (MPH2OGU_SPEED * 300) / 100};
REAL gCatchUp_SlowDownVeryEasy[] = {-MPH2OGU_SPEED * 2, -MPH2OGU_SPEED * 3, -MPH2OGU_SPEED * 4};

// Speed Up / Slow Down - EASY
REAL gCatchUp_SpeedUpEasy[] = {(MPH2OGU_SPEED * 100) / 100, (MPH2OGU_SPEED * 150) / 100,
                               (MPH2OGU_SPEED * 200) / 100, (MPH2OGU_SPEED * 300) / 100};
REAL gCatchUp_SlowDownEasy[] = {-MPH2OGU_SPEED * 1, -MPH2OGU_SPEED * 2, -MPH2OGU_SPEED * 3};

// Speed Up / Slow Down - MEDIUM
REAL gCatchUp_SpeedUpMedium[] = {(MPH2OGU_SPEED * 100) / 100, (MPH2OGU_SPEED * 200) / 100,
                                 (MPH2OGU_SPEED * 300) / 100, (MPH2OGU_SPEED * 400) / 100};
REAL gCatchUp_SlowDownMedium[] = {-MPH2OGU_SPEED * 0, -MPH2OGU_SPEED * 1, -MPH2OGU_SPEED * 2};

// Speed Up / Slow Down - HARD
REAL gCatchUp_SpeedUpHard[] = {(MPH2OGU_SPEED * 100) / 100, (MPH2OGU_SPEED * 200) / 100,
                               (MPH2OGU_SPEED * 300) / 100, (MPH2OGU_SPEED * 400) / 100};
REAL gCatchUp_SlowDownHard[] = {-MPH2OGU_SPEED * 0, -MPH2OGU_SPEED * 0, -MPH2OGU_SPEED * 1};

t_CatchUp gCatchUp[] = {
    {200 * 10, 200 * 3, 200 * 3, FALSE, TRUE, gCatchUp_SpeedUpVeryEasy, gCatchUp_SlowDownVeryEasy,
     TO_TIME(Real(5)), TO_LENGTH(Real(200)), TO_LENGTH(Real(200 * 200)), TO_TIME(Real(3))},
    {200 * 10, 200 * 7, 200 * 5, FALSE, TRUE, gCatchUp_SpeedUpEasy, gCatchUp_SlowDownEasy, TO_TIME(Real(4)),
     TO_LENGTH(Real(100)), TO_LENGTH(Real(100 * 100)), TO_TIME(Real(2))},
    {200 * 7, 200 * 10, 200 * 5, TRUE, FALSE, gCatchUp_SpeedUpMedium, gCatchUp_SlowDownMedium,
     TO_TIME(Real(2.5)), TO_LENGTH(Real(50)), TO_LENGTH(Real(50 * 50)), TO_TIME(Real(2))},
    {200 * 5, 200 * 13, 200 * 5, TRUE, FALSE, gCatchUp_SpeedUpHard, gCatchUp_SlowDownHard, TO_TIME(Real(1)),
     TO_LENGTH(Real(20)), TO_LENGTH(Real(20 * 20)), TO_TIME(Real(1))},
};

t_CatchUp* gpCatchUpVars = &gCatchUp[0];

/////////////////////////////////
//
/////////////////////////////////
REAL gCAI_TimeStep = 0;
int gCAI_cProcessAI = FALSE;

/////////////////////////////////
// Static variables
/////////////////////////////////
//  long    pickupBias;
//  long    blockBias;
//  long    overtakeBias;
//  long    softSuspension;

#define SKILL_SETTING(pickup, block, overtake, suspension)                                                   \
    {                                                                                                        \
        /*      Real((pickup)),                                                                              \
                Real((block)),                                                                               \
                Real((overtake)),                                                                            \
                Real((suspension)),                                                                          \
        */                                                                                                   \
        (int)(32767 * (pickup)),                                                                             \
        (int)(32767 * (block)),                                                                              \
        (int)(32767 * (overtake)),                                                                           \
        (int)(32767 * (suspension)),                                                                         \
    },

static CAI_SKILLS gSkills[] = {
    SKILL_SETTING(0.7, 0.3, 0.5, 0.7) //  CARID_RC,
    SKILL_SETTING(0.5, 0.5, 0.5, 0.8) //  CARID_DUSTMITE,
    SKILL_SETTING(0.9, 0.5, 0.1, 0.9) //  CARID_PHATSLUG,
    SKILL_SETTING(0.3, 0.3, 0.7, 0.6) //  CARID_COLMOSS,
    SKILL_SETTING(0.9, 0.5, 0.5, 0.9) //  CARID_HARVESTER,
    SKILL_SETTING(0.4, 0.7, 0.6, 0.5) //  CARID_DOCGRUDGE,
    SKILL_SETTING(0.1, 0.2, 0.7, 0.0) //  CARID_VOLKEN,
    SKILL_SETTING(0.2, 0.2, 0.7, 0.0) //  CARID_SPRINTER,

    SKILL_SETTING(0.5, 0.5, 0.5, 0.3) //  CARID_DYNAMO,
    SKILL_SETTING(0.9, 0.5, 0.5, 0.7) //  CARID_CANDY,
    SKILL_SETTING(0.5, 0.5, 0.5, 0.3) //  CARID_GENGHIS,
    SKILL_SETTING(0.5, 0.5, 0.5, 0.3) //  CARID_FISH,
    SKILL_SETTING(0.5, 0.5, 0.5, 0.3) //  CARID_MOUSE,
    SKILL_SETTING(0.5, 0.5, 0.5, 0.3) //  CARID_FLAG,
    SKILL_SETTING(0.5, 0.5, 0.5, 0.3) //  CARID_PANGATC,
    SKILL_SETTING(0.5, 0.5, 0.5, 0.1) //  CARID_R5,
    SKILL_SETTING(0.5, 0.5, 0.5, 0.3) //  CARID_LOADED,
    SKILL_SETTING(0.5, 0.5, 0.5, 0.3) //  CARID_BERTHA,
    SKILL_SETTING(0.5, 0.5, 0.5, 0.3) //  CARID_INSECTO,

    SKILL_SETTING(0.1, 0.1, 0.5, 0.0) //  CARID_ADEON,
    SKILL_SETTING(0.1, 0.1, 0.5, 0.0) //  CARID_FONE,
    SKILL_SETTING(0.1, 0.1, 0.5, 0.0) //  CARID_ZIPPER,
    SKILL_SETTING(0.5, 0.5, 0.5, 0.0) //  CARID_ROTOR,
    SKILL_SETTING(0.1, 0.1, 0.5, 0.0) //  CARID_COUGAR,
    SKILL_SETTING(0.1, 0.1, 0.5, 0.0) //  CARID_SUGO,
    SKILL_SETTING(0.1, 0.1, 0.5, 0.0) //  CARID_TOYECA,
    SKILL_SETTING(0.1, 0.1, 0.5, 0.0) //  CARID_AMW,
    SKILL_SETTING(0.5, 0.5, 0.5, 0.0) //  CARID_PANGA,

    SKILL_SETTING(0.5, 0.5, 0.5, 0.0) //  CARID_TROLLEY,
    SKILL_SETTING(0.5, 0.5, 0.5, 0.0) //  CARID_KEY1,
    SKILL_SETTING(0.5, 0.5, 0.5, 0.0) //  CARID_KEY2,
    SKILL_SETTING(0.5, 0.5, 0.5, 0.0) //  CARID_KEY3,
    SKILL_SETTING(0.5, 0.5, 0.5, 0.0) //  CARID_KEY4,
    SKILL_SETTING(0.5, 0.5, 0.5, 0.0) //  CARID_UFO,
    SKILL_SETTING(0.5, 0.5, 0.5, 0.0) //  CARID_MYSTERY,
};

// Car attributes
typedef struct s_CarUnderOverSteer {
    REAL understeerThreshold;
    REAL understeerRange;
    REAL understeerFront;
    REAL understeerRear;
    REAL understeerMax;
    REAL oversteerThreshold;
    REAL oversteerRange;
    REAL oversteerMax;
    REAL oversteerAccelThreshold;
    REAL oversteerAccelRange;
} t_CarUnderOverSteer;

// $MD: do we need this?

// Player in 1st place
FrPlayer* gpPlayer1st;
FrPlayer* gpCarRaceOrder[MAX_NUM_PLAYERS]; // Car race order

//
// Global function prototypes
//

void CAI_CarHelper(FrPlayer* Player);
void CAI_FlipCar(FrPlayer* Player);
void CAI_ResetCar(FrPlayer* Player);
bool CAI_IsCarStuck(FrPlayer* Player);
bool CAI_IsCarInZone(FrPlayer* Player);
bool CAI_IsCarOnTrack(FrPlayer* Player);

void CAI_ProcessCall(FrPlayer* playerPointer);
bool CAI_IsCarInTrouble(FrPlayer* playerPointer);
void CAI_ProcessUnderOverSteer(FrPlayer* playerPointer);
void ProcessNearWallAvoidance(FrPlayer* playerPointer);
void CAI_ChooseRoute(FrPlayer* playerPointer);
void CAI_ProcessCarSteering(FrPlayer* playerPointer);
bool CAI_CalcBrakingParameters(FrPlayer* playerPointer, REAL* pBrakeDist, REAL* pSpeed);
void CAI_ProcessWeapons(FrPlayer* playerPointer);

void CAI_State_Race(FrPlayer* playerPointer);
void CAI_State_BrakeIntoCorner(FrPlayer* playerPointer);
void CAI_State_ReverseCorrect(FrPlayer* playerPointer);
void CAI_State_ForwardCorrect(FrPlayer* playerPointer);
void CAI_State_CorrectForwardLeft(FrPlayer* playerPointer);
void CAI_State_CorrectForwardRight(FrPlayer* playerPointer);
void CAI_State_CorrectReverseLeft(FrPlayer* playerPointer);
void CAI_State_CorrectReverseRight(FrPlayer* playerPointer);
void CAI_State_InTheAir(FrPlayer* playerPointer);
void CAI_State_Landed(FrPlayer* playerPointer);

void CAI_QuantizeControls(CTRL* pControls);

#ifdef NEURAL_NET
void CAI_NeuralNetworkInit(FrPlayer* playerPointer) void CAI_NeuralNetworkTrain(FrPlayer* playerPointer)
#endif

    //
    // Car AI State Jump Table
    //
    // QQQQ gpCAI_StateFunc[] =
    //{
    //  dddd
    //};

    REAL gCAI_StateTimer[] = {
        TO_TIME(Real(0.0)), // CAI_S_NULL
        TO_TIME(Real(0.0)), // CAI_S_STARTING_GRID
        TO_TIME(Real(0.0)), // CAI_S_GREEN_LIGHT
        TO_TIME(Real(0.0)), // CAI_S_RACE
        TO_TIME(Real(0.0)), // CAI_S_BRAKING_ZONE
        TO_TIME(Real(2.0)), // CAI_S_REVERSE_CORRECT
        TO_TIME(Real(2.0)), // CAI_S_FORWARD_CORRECT
        TO_TIME(Real(0.0)), // CAI_S_FIND_WAY_BACK_TO_NODE
        TO_TIME(Real(0.0)), // CAI_S_IN_THE_AIR
        TO_TIME(Real(0.1)), // CAI_S_LANDED
        TO_TIME(Real(3.0)), // CAI_S_CORRECT_FORWARDLEFT
        TO_TIME(Real(3.0)), // CAI_S_CORRECT_FORWARDRIGHT
        TO_TIME(Real(3.0)), // CAI_S_CORRECT_REVERSELEFT
        TO_TIME(Real(3.0)), // CAI_S_CORRECT_REVERSERIGHT
    };

// Car AI Debug Strings
char* gCAI_StateDebugStrings[] = {
    "NULL",
    "Starting Grid",
    "Green Light",
    "Race",
    "Braking Zone",
    "Reverse Correct",
    "Forward Correct",
    "Find Way Back To Node",
    "In the Air",
    "Landed",
    "Correct FL",
    "Correct FR",
    "Correct RL",
    "Correct RR",
    "",
    "",
    "",
    "",
    "",
};

//--------------------------------------------------------------------------------------------------------------------------

// Temporary function to put AI stuff into carinfo
// #MD: removed

//
// CAI_InitCarAI
//
// Initialises the AI variables for the specified player
// Call after loading AI Zones & Nodes

void CAI_InitCarAI(FrPlayer* Player, long Skill) {
    int i;

    Player->driverState.CurZone = -1;
    Player->driverState.CurZoneID = -1;
    Player->driverState.CurZoneBBox = -1;

    Player->driverState.iRouteCurNode = 0;
    Player->driverState.iRouteDestNode = 0;

    //  Player->CarAI.IsInZone = TRUE;//CAI_IsCarInZone(Player);
    Player->driverState.IsInZone = FALSE;
    for (i = 0; i < AiZoneNumID; i++) {
        if (AIZ_IsCarInZoneID(Player, i)) {
            Player->driverState.IsInZone = TRUE;
            break;
        }
    }

    Player->driverState.pCurNode = AIN_FindNodePlayerIsIn(Player);
    Player->driverState.pLastValidNode = Player->driverState.pCurNode;
    Player->driverState.pLastSplitNode = NULL;
    Player->driverState.pDestNode = NULL;
    Player->driverState.pLastDestNode = NULL;
    Player->driverState.pFutureNode = NULL;

    Player->driverState.lastAIState = CAI_S_NULL;
    Player->driverState.AIState = CAI_S_STARTING_GRID;
    Player->driverState.AIStateCount = Real(0.0);
    Player->driverState.TrackMode = CAI_T_FORWARD;
    //  Player->CarAI.Skills        = gSkills[Skill];
    Player->driverState.Skills.blockBias = CarInfo[Player->car.CarType].AI.blockBias;
    Player->driverState.Skills.overtakeBias = CarInfo[Player->car.CarType].AI.overtakeBias;
    Player->driverState.Skills.pickupBias = CarInfo[Player->car.CarType].AI.pickupBias;
    Player->driverState.Skills.suspension = CarInfo[Player->car.CarType].AI.suspension;
    // Player->CarAI.Skills.aggression = CarInfo[Player->car.CarType].AI.aggression;

    Player->driverState.pNearestCarInFront = NULL;
    Player->driverState.pNearestCarBehind = NULL;

    Player->driverState.catchUpMode = 0;
    Player->driverState.bOvertake = FALSE;
    Player->driverState.bOvertakeLast = -1;
    Player->driverState.timeOvertake = 0;
    Player->driverState.curRacingLine = Real(0.5);
    Player->driverState.dstRacingLine = Real(0.5);

    Player->driverState.biasSize = TO_LENGTH(Real(50));
    Player->driverState.biasMaxSize = TO_LENGTH(Real(100));
    Player->driverState.biasEdge = TO_LENGTH(Real(150));
    Player->driverState.biasExpandRate = TO_LENGTH(Real(50));
    Player->driverState.biasShrinkRate = TO_LENGTH(Real(300));

    Player->driverState.usePickup = -1;
    Player->driverState.bRouteTaken = TRUE;

    Player->driverState.speedMax = Player->car.TopSpeed;
    Player->driverState.speedCur = 0;

    Player->driverState.cZoneReset = 0;
    Player->driverState.cNodeReset = 0;
    Player->driverState.StuckCnt = 0;

    Player->driverState.dx = 0;
    Player->driverState.dy = 0;

    Player->driverState.curNodeEdgeDist[0] = Player->driverState.curNodeEdgeDist[1] = 0;
    Player->driverState.lastCurNodeEdgeDist[0] = Player->driverState.lastCurNodeEdgeDist[1] = 0;
    Player->driverState.dstNodeEdgeDist[0] = Player->driverState.dstNodeEdgeDist[1] = 0;

    // Beeched variables
    CopyVec(&Player->car.Body->Centre.Pos, &Player->driverState.beechedPos);
    Player->driverState.beechedPosCount = gpCatchUpVars->beachMaxTime;

    // Under/oversteer values
    //      Real(64.66), Real(1915.36), Real(450), Real(192.8), Real(0.83),
    //      Real(166.01), Real(134.34), Real(1), Real(64.55), Real(531.25)},    // RC
    /*  Player->CarAI.understeerThreshold       =
       TO_VEL(gCarUnderOverSteerTable[Player->car.CarType].understeerThreshold); Player->CarAI.understeerRange
       = TO_VEL(gCarUnderOverSteerTable[Player->car.CarType].understeerRange); Player->CarAI.understeerFront
       = TO_VEL(gCarUnderOverSteerTable[Player->car.CarType].understeerFront); Player->CarAI.understeerRear =
       TO_VEL(gCarUnderOverSteerTable[Player->car.CarType].understeerRear); Player->CarAI.understeerMax =
       gCarUnderOverSteerTable[Player->car.CarType].understeerMax; Player->CarAI.oversteerThreshold        =
       TO_VEL(gCarUnderOverSteerTable[Player->car.CarType].oversteerThreshold); Player->CarAI.oversteerRange
       = TO_VEL(gCarUnderOverSteerTable[Player->car.CarType].oversteerRange); Player->CarAI.oversteerMax =
       gCarUnderOverSteerTable[Player->car.CarType].oversteerMax; Player->CarAI.oversteerAccelThreshold   =
       TO_VEL(gCarUnderOverSteerTable[Player->car.CarType].oversteerAccelThreshold);
        Player->CarAI.oversteerAccelRange       =
       TO_VEL(gCarUnderOverSteerTable[Player->car.CarType].oversteerAccelRange);*/

    Player->driverState.understeerThreshold = CarInfo[Player->car.CarType].AI.understeerThreshold;
    Player->driverState.understeerRange = CarInfo[Player->car.CarType].AI.understeerRange;
    Player->driverState.understeerFront = CarInfo[Player->car.CarType].AI.understeerFront;
    Player->driverState.understeerRear = CarInfo[Player->car.CarType].AI.understeerRear;
    Player->driverState.understeerMax = CarInfo[Player->car.CarType].AI.understeerMax;
    Player->driverState.oversteerThreshold = CarInfo[Player->car.CarType].AI.oversteerThreshold;
    Player->driverState.oversteerRange = CarInfo[Player->car.CarType].AI.oversteerRange;
    Player->driverState.oversteerMax = CarInfo[Player->car.CarType].AI.oversteerMax;
    Player->driverState.oversteerAccelThreshold = CarInfo[Player->car.CarType].AI.oversteerAccelThreshold;
    Player->driverState.oversteerAccelRange = CarInfo[Player->car.CarType].AI.oversteerAccelRange;

    // Misc
    Player->driverState.racePosition = -1;
    Player->driverState.raceDistance = 0;

#ifdef GAZZA_TEACH_CAR_HANDLING
    Player->driverState.lastLap = 0;
    Player->driverState.cLaps = 2;
    Player->driverState.bestTime = FLT_MAX;
    Player->driverState.fBestTime = 0;
    Player->driverState.iLastNeuron = -1;

    for (i = 0; i < 10; i++)
        Player->driverState.neuralLastMod[i] = 0;

#ifdef GAZZA_TEACH_CAR_UNDERSTEER
    Player->driverState.neuralMin[0] = 0;
    Player->driverState.neuralMax[0] = 20;
    Player->driverState.neuralMin[1] = 0;
    Player->driverState.neuralMax[1] = 100;
    Player->driverState.neuralMin[2] = 0;
    Player->driverState.neuralMax[2] = 2;
#else
    Player->driverState.neuralMin[0] = 0;
    Player->driverState.neuralMax[0] = 2000; // 300;
    Player->driverState.neuralMin[1] = 0;
    Player->driverState.neuralMax[1] = 5000; // 2500;
    Player->driverState.neuralMin[2] = 0;
    Player->driverState.neuralMax[2] = 4000; // 1000;
#endif
    Player->driverState.neuralMin[3] = 0;
    Player->driverState.neuralMax[3] = 2000; // 500;
    Player->driverState.neuralMin[4] = 0;
    Player->driverState.neuralMax[4] = 1;
    Player->driverState.neuralMin[5] = 0;
    Player->driverState.neuralMax[5] = 4000; // 1000;
    Player->driverState.neuralMin[6] = 0;
    Player->driverState.neuralMax[6] = 4000; // 2000;
    Player->driverState.neuralMin[7] = 0;
    Player->driverState.neuralMax[7] = 1;
    Player->driverState.neuralMin[8] = 0;
    Player->driverState.neuralMax[8] = 1000; // 250;
    Player->driverState.neuralMin[9] = 0;
    Player->driverState.neuralMax[9] = 4000; // 1000;

#ifdef GAZZA_TEACH_CAR_UNDERSTEER
    Player->driverState.neuralCur[0] = Player->driverState.neuralBest[0] = gGazzaQQQ;
    Player->driverState.neuralCur[1] = Player->driverState.neuralBest[1] = gGazzaWWW;
    Player->driverState.neuralCur[2] = Player->driverState.neuralBest[2] = gGazzaEEE;
#else
    Player->driverState.neuralCur[0] = Player->driverState.neuralBest[0] =
        Player->driverState.understeerThreshold;
    Player->driverState.neuralCur[1] = Player->driverState.neuralBest[1] =
        Player->driverState.understeerRange;
    Player->driverState.neuralCur[2] = Player->driverState.neuralBest[2] =
        Player->driverState.understeerFront;
#endif
    Player->driverState.neuralCur[3] = Player->driverState.neuralBest[3] = Player->driverState.understeerRear;
    Player->driverState.neuralCur[4] = Player->driverState.neuralBest[4] = Player->driverState.understeerMax;
    Player->driverState.neuralCur[5] = Player->driverState.neuralBest[5] =
        Player->driverState.oversteerThreshold;
    Player->driverState.neuralCur[6] = Player->driverState.neuralBest[6] = Player->driverState.oversteerRange;
    Player->driverState.neuralCur[7] = Player->driverState.neuralBest[7] = Player->driverState.oversteerMax;
    Player->driverState.neuralCur[8] = Player->driverState.neuralBest[8] =
        Player->driverState.oversteerAccelThreshold;
    Player->driverState.neuralCur[9] = Player->driverState.neuralBest[9] =
        Player->driverState.oversteerAccelRange;
#endif
}

/********************************************************************************
 * CAI_NeuralNetwork()
 ********************************************************************************/
#ifdef NEURAL_NET

#endif

void CAI_NeuralNetwork(FrPlayer* playerPointer) {
#ifdef GAZZA_TEACH_CAR_HANDLING
    if (playerPointer->driverState.lastLap != playerPointer->car.Laps) {
        playerPointer->driverState.lastLap = playerPointer->car.Laps;
        playerPointer->driverState.cLaps--;

        if (playerPointer->driverState.bestTime > playerPointer->car.LastLapTime) {
            if (playerPointer->driverState.bestTime != FLT_MAX)
                playerPointer->driverState.fBestTime++;
            playerPointer->driverState.bestTime = playerPointer->car.LastLapTime;
        }

        if (playerPointer->driverState.cLaps <= 0) {
            REAL bias, last, range, value;
            int e, flag, count;

            playerPointer->driverState.cLaps = 1;

            if (playerPointer->driverState.fBestTime) {
                if ((e = playerPointer->driverState.iLastNeuron) >= 0) {
                    if (playerPointer->driverState.neuralCur[e] < playerPointer->driverState.neuralBest[e])
                        playerPointer->driverState.neuralMax[e] = playerPointer->driverState.neuralBest[e];
                    else
                        playerPointer->driverState.neuralMin[e] = playerPointer->driverState.neuralBest[e];

                    bias = Sign(playerPointer->driverState.neuralLastMod[e]);
                } else
                    bias = 0;

#ifdef GAZZA_TEACH_CAR_UNDERSTEER
                playerPointer->driverState.neuralBest[0] = gGazzaQQQ;
                playerPointer->driverState.neuralBest[1] = gGazzaWWW;
                playerPointer->driverState.neuralBest[2] = gGazzaEEE;
#else
                playerPointer->driverState.neuralBest[0] = playerPointer->driverState.understeerThreshold;
                playerPointer->driverState.neuralBest[1] = playerPointer->driverState.understeerRange;
                playerPointer->driverState.neuralBest[2] = playerPointer->driverState.understeerFront;
#endif
                playerPointer->driverState.neuralBest[3] = playerPointer->driverState.understeerRear;
                playerPointer->driverState.neuralBest[4] = playerPointer->driverState.understeerMax;
                playerPointer->driverState.neuralBest[5] = playerPointer->driverState.oversteerThreshold;
                playerPointer->driverState.neuralBest[6] = playerPointer->driverState.oversteerRange;
                playerPointer->driverState.neuralBest[7] = playerPointer->driverState.oversteerMax;
                playerPointer->driverState.neuralBest[8] = playerPointer->driverState.oversteerAccelThreshold;
                playerPointer->driverState.neuralBest[9] = playerPointer->driverState.oversteerAccelRange;

                ReSaveCarInfoAIData(playerPointer);
            } else {
                if (playerPointer->driverState.iLastNeuron >= 0) {
                    e = playerPointer->driverState.iLastNeuron;
                    if (playerPointer->driverState.neuralCur[e] < playerPointer->driverState.neuralBest[e])
                        //                      pPlayer->CarAI.neuralMin[e] -= (pPlayer->CarAI.neuralMin[e] -
                        //                      pPlayer->CarAI.neuralCur[e]) * 0.5;
                        playerPointer->driverState.neuralMin[e] =
                            (playerPointer->driverState.neuralMin[e] * 0.25) +
                            (playerPointer->driverState.neuralCur[e] * 0.75);
                    else
                        //                      pPlayer->CarAI.neuralMax[e] -= (pPlayer->CarAI.neuralMax[e] -
                        //                      pPlayer->CarAI.neuralCur[e]) * 0.5;
                        playerPointer->driverState.neuralMax[e] =
                            (playerPointer->driverState.neuralMax[e] * 0.25) +
                            (playerPointer->driverState.neuralCur[e] * 0.75);

                    playerPointer->driverState.neuralCur[e] = playerPointer->driverState.neuralBest[e];
                } else {
                    bias = 0;
                }
            }

            if (bias == 0)
                bias = 1;

            playerPointer->driverState.fBestTime = 0;

            count = 20;
            flag = 1;
            while (flag && (count-- > 0)) {
#ifdef GAZZA_TEACH_CAR_UNDERSTEER
                e = rand() % 3;
                range = playerPointer->driverState.neuralMax[e] - playerPointer->driverState.neuralMin[e];
                if (range > 0.1)
#else
                e = rand() % 10;
                range = playerPointer->driverState.neuralMax[e] - playerPointer->driverState.neuralMin[e];
                if ((range > 1) || (e == 4) || (e == 7))
#endif
                {
                    last = playerPointer->driverState.neuralCur[e];
                    //                  value = pPlayer->CarAI.neuralMin[e] + frand(range);
                    value = playerPointer->driverState.neuralMin[e] + frand(range * 0.5) + (range * 0.25);

                    if (value <= playerPointer->driverState.neuralMin[e])
                        value = playerPointer->driverState.neuralMin[e];
                    else if (value >= playerPointer->driverState.neuralMax[e])
                        value = playerPointer->driverState.neuralMax[e];
                    else {
                        playerPointer->driverState.neuralCur[e] = value;
                        playerPointer->driverState.neuralLastMod[e] =
                            playerPointer->driverState.neuralCur[e] - last;
                        playerPointer->driverState.iLastNeuron = e;
                        flag = 0;
                    }
                }
            }

#ifdef GAZZA_TEACH_CAR_UNDERSTEER
            gGazzaQQQ = playerPointer->driverState.neuralCur[0];
            gGazzaWWW = playerPointer->driverState.neuralCur[1];
            gGazzaEEE = playerPointer->driverState.neuralCur[2];
#else
            playerPointer->driverState.understeerThreshold = playerPointer->driverState.neuralCur[0];
            playerPointer->driverState.understeerRange = playerPointer->driverState.neuralCur[1];
            playerPointer->driverState.understeerFront = playerPointer->driverState.neuralCur[2];
#endif
            playerPointer->driverState.understeerRear = playerPointer->driverState.neuralCur[3];
            playerPointer->driverState.understeerMax = playerPointer->driverState.neuralCur[4];
            playerPointer->driverState.oversteerThreshold = playerPointer->driverState.neuralCur[5];
            playerPointer->driverState.oversteerRange = playerPointer->driverState.neuralCur[6];
            playerPointer->driverState.oversteerMax = playerPointer->driverState.neuralCur[7];
            playerPointer->driverState.oversteerAccelThreshold = playerPointer->driverState.neuralCur[8];
            playerPointer->driverState.oversteerAccelRange = playerPointer->driverState.neuralCur[9];
        }
    }
#endif
}

/********************************************************************************
 * CAI_CalcCarRacePositions()
 ********************************************************************************/
void CAI_CalcCarRacePositions(void) {
    if (GameSettings.GameType == GAMETYPE_CALCSTATS)
        return;
    CAI_CalcCarRaceDistances();

    // Menu previews, intro transitions and debug commands can replace the
    // player list without invalidating the old order. Rebuild from live players
    // instead of indexing that cached table using a separately maintained count.
    int count = 0;
    for (FrPlayer* player = PLR_PlayerHead; player && count < MAX_NUM_PLAYERS; player = player->next) {
        int position = count;
        while (position > 0) {
            const FrPlayer* previous = gpCarRaceOrder[position - 1];
            if (player->driverState.raceDistance < previous->driverState.raceDistance ||
                (player->driverState.raceDistance == previous->driverState.raceDistance &&
                 player->driverState.racePosition >= previous->driverState.racePosition))
                break;
            gpCarRaceOrder[position] = gpCarRaceOrder[position - 1];
            --position;
        }
        gpCarRaceOrder[position] = player;
        ++count;
    }
    for (int i = 0; i < count; ++i)
        gpCarRaceOrder[i]->driverState.racePosition = i;
    for (int i = count; i < MAX_NUM_PLAYERS; ++i)
        gpCarRaceOrder[i] = NULL;
}

/********************************************************************************
 * CAI_InitPickupWeights()
 ********************************************************************************/

//--------------------------------------------------------------------------------------------------------------------------

//
// CAI_CarHelper
//
// Checks the cars "condition" to see if it needs correcting. This includes, checking if the car is on valid
// track, in a valid zone and facing the right way, etc
//

void CAI_CarHelper(FrPlayer* Player) {
    if (FrIsBattleBot(Player))
        return;
    int flag;

    Player->driverState.IsOnTrack = CAI_IsCarOnTrack(Player);

    flag = 0;
    if (GetLevelInfo(GameSettings.Level)->TrackType == TRACK_TYPE_USER)
        flag = 1;
    else {
        if (((Player->type != PLAYER_LOCAL) || ((Version == VERSION_DEV) && (gGazzasAICar))) &&
            (Player->type != PLAYER_REPLAY))
            flag = 1;
    }

    if (flag) {

        // Is the car in a zone ?
        if (Player->type != PLAYER_FRONTEND) {
            if (!Player->driverState.IsInZone) {
                Player->driverState.cZoneReset += TimeStep;
                if (Player->driverState.cZoneReset > MAX_OUT_OF_ZONE_CNT) {
                    //              CAI_ResetCar(Player);
                    //              StartCarReposition(Player);

                    Player->controls.digital |= CTRL_REPOSITION;
                    Player->driverState.cZoneReset = 0;
                }
            } else {
                Player->driverState.cZoneReset = 0;
            }

            // Is the car in a node ?
            if (!Player->driverState.pCurNode) {
                Player->driverState.cNodeReset += TimeStep;
                if (Player->driverState.cNodeReset > MAX_OUT_OF_NODE_CNT) {
                    Player->controls.digital |= CTRL_REPOSITION;
                    Player->driverState.cNodeReset = 0;
                }
            } else {
                Player->driverState.cNodeReset = 0;
            }
        }

        // Is the car stuck ?
        if (CAI_IsCarStuck(Player)) {
            Player->driverState.StuckCnt += TimeStep;
            if (Player->driverState.StuckCnt > gpCatchUpVars->flipCarTime) {
                // A stranded boat cannot drive back to the water: put it back
                // on the course instead of flipping it over.
                if (FrIsBoatCar(Player->car.CarType))
                    Player->controls.digital |= CTRL_REPOSITION;
                else
                    CAI_FlipCar(Player);
                Player->driverState.StuckCnt = ZERO;
            }
        } else {
            Player->driverState.StuckCnt = ZERO;
        }
    }
}

//--------------------------------------------------------------------------------------------------------------------------

//
// CAI_FlipCar
//
// turns the car over
//

void CAI_FlipCar(FrPlayer* Player) {
    // Don't do anything for Rotor
    if (Player->car.CarType == CARID_ROTOR)
        return;

    // Set car to turn itself over
    // Player->car.RightingCollide = TRUE;
    // Player->car.RightingReachDest = FALSE;
    // Player->ownobj->movehandler = (MOVE_HANDLER)MOV_RightCar;
    Player->controls.digital |= CTRL_RESET;

    // Set ai state
    Player->driverState.AIState = CAI_S_RACE;
}

//
// CAI_ResetCar
//
// Places car back on track at last valid node and zone, facing in direction of tavel
//

void CAI_ResetCar(FrPlayer* Player) {
    FrPlayer* Player2;
    FrMatrix3 mat;
    AINODE *nodePointer, *pNodeN;
    FrVector3 pos[2];
    //  int     i;

    // Set ai state
    Player->driverState.AIState = CAI_S_RACE;
    Player->driverState.beechedPosCount = gpCatchUpVars->beachMaxTime;

    // reset to lap start if time trial

    if (GameSettings.GameType == GAMETYPE_TRIAL) {
        Player->car.NextSplit = 0;
        Player->car.NextTrackDir = 0;

        GetCarStartGrid(5 /* original time-trial start slot */, pos, &mat);
        SetCarPos(&Player->car, pos, &mat);

        Player->driverState.ZoneID = 0;
        Player->driverState.LastValidZone = 0;
        CAI_IsCarInZone(Player);

        Player->driverState.FinishDistNode = PosStartNode;
        Player->driverState.FinishDist = Real(0);
        Player->driverState.FinishDistPanel = Real(0);
        Player->driverState.BackTracking = TRUE;
        Player->driverState.PreLap = TRUE;
        UpdateCarAiZone(Player);
        UpdateCarFinishDist(Player, NULL);

        if (GHO_GhostPlayer) {
            GHO_GhostPlayer->driverState.ZoneID = 0;
            GHO_GhostPlayer->driverState.LastValidZone = 0;
            CAI_IsCarInZone(GHO_GhostPlayer);

            GHO_GhostPlayer->driverState.FinishDistNode = PosStartNode;
            GHO_GhostPlayer->driverState.FinishDist = Real(0);
            GHO_GhostPlayer->driverState.FinishDistPanel = Real(0);
            GHO_GhostPlayer->driverState.BackTracking = TRUE;
            GHO_GhostPlayer->driverState.PreLap = TRUE;
            UpdateCarAiZone(GHO_GhostPlayer);
            UpdateCarFinishDist(GHO_GhostPlayer, NULL);

        }

        // Discard the abandoned attempt even before a best ghost exists.
        // Otherwise its frames survive the lap-clock reset and contaminate
        // the first completed time-trial recording.
        InitGhostData(Player);

        return;
    }

    // reset to start pos if stunt arena

    // #ifndef _PSX
    if (GameSettings.GameType == GAMETYPE_TRAINING) {
        RotMatrixY(&mat, -LEV_StartRot);
        SetCarPos(&Player->car, &LEV_StartPos, &mat);
        return;
    }
    // #endif

    // Too far behind player's car ?
    Player2 = &Players[0];
    //  if ((Player->type == PLAYER_CPU) && ((Players[0].CarAI.raceDistance - Player->CarAI.raceDistance) >
    //  CATCHUP_RESTART_DIST))
    if (0) {
        int iPos;
        // Find car to place me at.
        iPos = Players[0].driverState.racePosition + 2;
        if (iPos > NumPlayers - 1)
            iPos = NumPlayers - 1;
        Player2 = gpCarRaceOrder[iPos];

        // Copy position info
        Player->driverState.FinishDistNode = Player2->driverState.FinishDistNode;
        Player->driverState.FinishDist = Player2->driverState.FinishDist;
        Player->driverState.FinishDistPanel = Player2->driverState.FinishDistPanel;
        Player->car.Laps = Player2->car.Laps;
        Player->driverState.pCurNode = Player2->driverState.pCurNode;
        Player->driverState.pLastValidNode = Player2->driverState.pLastValidNode;
        Player->driverState.ZoneID = Player2->driverState.ZoneID;
        Player->driverState.CurZone = Player2->driverState.CurZone;
        Player->driverState.CurZoneBBox = Player2->driverState.CurZoneBBox;
        Player->driverState.CurZoneID = Player2->driverState.CurZoneID;
        Player->driverState.LastValidZone = Player2->driverState.LastValidZone;
        Player->driverState.BackTracking = Player2->driverState.BackTracking;
        Player->driverState.PreLap = Player2->driverState.PreLap;
        Player->car.CurrentLapStartTime = Player2->car.CurrentLapStartTime;

        if (!(nodePointer = Player2->driverState.pCurNode))
            nodePointer = Player2->driverState.pLastValidNode;
    } else {
        if (!(nodePointer = Player->driverState.pCurNode))
            nodePointer = Player->driverState.pLastValidNode;
    }

    if (nodePointer) {
        // Don't start on a JUMPWALL LINK !!!
        while (nodePointer->Next[0]->Priority == AIN_TYPE_JUMPWALL) {
            if (!(nodePointer = nodePointer->Next[0]))
                return;
        }

        // Set car's node to the last valid node.  If CPU car far behind, place closer to player
        Player->driverState.pCurNode = Player->driverState.pLastValidNode = nodePointer;

        // Create position on racing line
        // NOTE: Should move along racing line about 1-2 meters as not to get stuck on stairs etc...  BUT must
        // check
        //      that we are still inside the node (or call. GetNearestNode() which is easier!)
        pNodeN = nodePointer->Next[0];
        InterpVec(&nodePointer->Node[0].Pos, &nodePointer->Node[1].Pos, nodePointer->RacingLine, &pos[0]);
        InterpVec(&pNodeN->Node[0].Pos, &pNodeN->Node[1].Pos, pNodeN->RacingLine, &pos[1]);
        InterpVec(&pos[0], &pos[1], DivScalar(TO_LENGTH(Real(100)), nodePointer->link.dist),
                  &Player->car.Body->Centre.Pos);

        //      InterpVec(&Player->CarAI.pCurNode->Node[0].Pos, &Player->CarAI.pCurNode->Node[1].Pos,
        //                 Player->CarAI.pCurNode->RacingLine, &Player->car.Body->Centre.Pos);
        Player->car.Body->Centre.Pos.v[Y] -= TO_LENGTH(Real(100));

        // Create matrix from the node's forward vector & the world up vector
        CopyVec(&Player->driverState.pCurNode->link.forwardVec, &mat.mv[L]);
        SetVec(&mat.mv[U], ZERO, -ONE, ZERO);
        CrossProduct(&mat.mv[L], &mat.mv[U], &mat.mv[R]);
        NormalizeVector(&mat.mv[R]);
        CrossProduct(&mat.mv[L], &mat.mv[R], &mat.mv[U]);

        // Set car position
        SetCarPos(&Player->car, &Player->car.Body->Centre.Pos, &mat);
    }
}

/********************************************************************************
 * CAI_IsCarStuck()
 *
 * Checks if the specified car is in a zone or not, returning TRUE if in a zone
 * CAI_IsCarStuck
 *
 * Checks the cars orientation, velocity and state to determine if the car is "stuck", eg. crashed
 *
 ********************************************************************************/
bool CAI_IsCarStuck(FrPlayer* Player) {
    FrCar* car;
    FrVector3 delta;
    REAL dist;

    car = &Player->car;

    if (car->Righting)
        return FALSE;

    // A floating boat touching a bank is not stuck: the boat controller backs
    // it off. Beached boats are handled by the repositioning check below.
    if (car->NWheelFloorContacts == 0 && !(FrIsBoatCar(car->CarType) && car->InWater)) {
        if ((car->Body->NWorldContacts != 0) || (car->Body->NoContactTime < TO_TIME(Real(0.1))) ||
            (car->NWheelColls > 0)) {
            return TRUE;
        }
    }

    // Is car beeched ?
    if ((Player->type == PLAYER_FRONTEND) || (Player->type == PLAYER_LOCAL))
        return FALSE;

    if ((CountdownTime == ZERO) && (!Player->RaceFinishTime)) {
        Player->driverState.beechedPosCount -= TimeStep;
        if (Player->driverState.beechedPosCount <= ZERO) {
            Player->driverState.beechedPosCount = gpCatchUpVars->beachMaxTime;

            delta.v[X] = Player->car.Body->Centre.Pos.v[X] - Player->driverState.beechedPos.v[X];
            delta.v[Y] = Player->car.Body->Centre.Pos.v[Y] - Player->driverState.beechedPos.v[Y];
            delta.v[Z] = Player->car.Body->Centre.Pos.v[Z] - Player->driverState.beechedPos.v[Z];
            CopyVec(&Player->car.Body->Centre.Pos, &Player->driverState.beechedPos);
            dist = VecDotVec(&delta, &delta);

            if (dist <= gpCatchUpVars->beachMaxDist2) {
                // StartCarReposition(Player);
                Player->controls.digital |= CTRL_REPOSITION;
                return FALSE;
            }
        }
    } else
        Player->driverState.beechedPosCount = gpCatchUpVars->beachMaxTime;

    return (FALSE);
}

/********************************************************************************
 * CAI_IsCarInZone()
 *
 * Checks if the specified car is in a zone or not, returning TRUE if in a zone
 ********************************************************************************/
bool CAI_IsCarInZone(FrPlayer* Player) {
    long ii, cZ;
    long curzone = 0;
    FrCar* car;

    if (!AiZones) {
        Player->driverState.LastValidZone = Player->driverState.CurZone;
        Player->driverState.CurZone = -1;
        Player->driverState.CurZoneID = -1;
        Player->driverState.CurZoneBBox = -1;
        return (FALSE);
    }

    car = &Player->car;

    for (cZ = 0; cZ < AiZoneNumID; cZ++) // Check car centre against all AI zones
    {
        ii = cZ;
        if (AIZ_IsCarInZoneID(Player, ii))
            return TRUE;
    }
    return (FALSE);
}

//--------------------------------------------------------------------------------------------------------------------------

//
// CAI_IsCarOnTrack
//
// Checks if the specified car is in contact with an OOB collison poly. Returns FALSE if yes.
//

bool CAI_IsCarOnTrack(FrPlayer* Player) {
    FrCar* car;

    car = &Player->car;

    return (TRUE);
}

//--------------------------------------------------------------------------------------------------------------------------

// AI Home trigger func

void CAI_TriggerAiHome(FrPlayer* Player, long flag, long n, PLANE* planes) {
    FrCar* car;

    car = &Player->car;
}

/********************************************************************************
 * CAI_CalcCarRaceDistances()
 ********************************************************************************/
void CAI_CalcCarRaceDistances(void) {
    FrPlayer* playerPointer;
    int largestDist;
    FrPlayer* pPlayer1st;

    largestDist = -INT_MAX;

    for (playerPointer = PLR_PlayerHead; playerPointer; playerPointer = playerPointer->next) {
        if (playerPointer->type != PLAYER_NONE) {
            playerPointer->driverState.raceDistance =
                Int(((playerPointer->car.Laps - playerPointer->driverState.BackTracking) * PosTotalDist) -
                    playerPointer->driverState.FinishDist);
            if (playerPointer->driverState.raceDistance > largestDist) {
                largestDist = playerPointer->driverState.raceDistance;
                pPlayer1st = playerPointer;
            }
        }
    }

    gpPlayer1st = pPlayer1st;
}

/********************************************************************************
 * CAI_FindClosestPlayer()
 *
 * Find the closest player infront & behind.
 *
 * Note: CAI_UpdateAiParameters must be called before this as it needs some of the
 *       variables that this function creates.
 ********************************************************************************/
void CAI_FindClosestPlayer(FrPlayer* playerPointer, FrPlayer** pFront, FrPlayer** pBehind, REAL* pDistF,
                           REAL* pDistB) {
    FrPlayer* pTarget;
    FrVector3 delta;
    REAL dist;
    REAL side;
    long zoneDiff;

    //  OBJECT  *OBJ_ObjectHead;

    // Loop over other players
    *pDistF = *pDistB = LARGEDIST;
    *pFront = *pBehind = NULL;
    for (pTarget = PLR_PlayerHead; pTarget != NULL; pTarget = pTarget->next) {
        // Only target other players and CPU cars
        if ((pTarget != playerPointer) && (pTarget->type != PLAYER_GHOST) && (pTarget->type != PLAYER_NONE)) {
            // Does the target have the same or adjacent zone ID ?
            zoneDiff = pTarget->driverState.CurZoneID - playerPointer->driverState.CurZoneID;
            if ((zoneDiff >= -1) && (zoneDiff <= 1)) {
                VecMinusVec(&pTarget->car.Body->Centre.Pos, &playerPointer->car.Body->Centre.Pos, &delta);
                // dist = VecLen2(&delta);
                FastLength(&delta, &dist);

                // Front or behind ?
                side = VecDotVec(&delta, &playerPointer->driverState.forwardVec);

                if (side >= Real(0)) {
                    if (dist < *pDistF) {
                        *pDistF = dist;
                        *pFront = pTarget;
                    }
                } else {
                    if (dist < *pDistB) {
                        *pDistB = dist;
                        *pBehind = pTarget;
                    }
                }
            }
        }
    }
}

/********************************************************************************
 * CAI_ChooseRoute(PLAYER *pPlayer)
 *
 * Choose best route to take (ie. Racing line, pickup route, bumpy route.
 ********************************************************************************/
void CAI_ChooseRoute(FrPlayer* playerPointer) {
    // Editing stuff

    if ((Version == VERSION_DEV) && gGazzasRouteChoice) {
        if (Keys[DIK_LCONTROL] && Keys[DIK_LSHIFT]) {
            if (Keys[DIK_O] && !LastKeys[DIK_O])
                gGazzasOvertake = !gGazzasOvertake;

            if (Keys[DIK_COMMA] && !LastKeys[DIK_COMMA]) {
                //                  SetJoyForces(-10000);

                if (giGazzaForceRoute == LONG_MAX)
                    giGazzaForceRoute = 0;
                else {
                    giGazzaForceRoute -= 1;
                    if (giGazzaForceRoute < 0)
                        giGazzaForceRoute = AIN_TYPE_NUM - 1;
                }
            }
            if (Keys[DIK_PERIOD] && !LastKeys[DIK_PERIOD]) {
                //                  SetJoyForces(10000);

                if (giGazzaForceRoute == LONG_MAX)
                    giGazzaForceRoute = 0;
                else {
                    giGazzaForceRoute += 1;
                    if (giGazzaForceRoute >= AIN_TYPE_NUM)
                        giGazzaForceRoute = 0;
                }
            }
            if (Keys[DIK_SLASH]) {
                //                  SetJoyForces(0);
                giGazzaForceRoute = LONG_MAX;
            }
        }
    }

    // Choose route
    if (playerPointer->driverState.pCurNode) {
        // Choose route
        playerPointer->driverState.iRouteCurNode =
            (short)CAI_ChooseNodeRoute(playerPointer, playerPointer->driverState.pCurNode);

        // If there was a split node, a route was taken
        if (playerPointer->driverState.pCurNode->Next[1])
            playerPointer->driverState.bRouteTaken = TRUE;
    } else
        playerPointer->driverState.iRouteCurNode = 0;
}

///////////////////////////////////////////////////////////
// Given a node, choose the route based on the players state
int CAI_ChooseNodeRoute(FrPlayer* playerPointer, AINODE* nodePointer) {
    int i;
    int rating[MAX_AINODE_LINKS];
    int iBest;

    // Quick get out if only 1 route !
    if (!nodePointer->Next[1])
        return 0;

    // DEBUG/EDITOR STUFF
    if ((Version == VERSION_DEV) && gGazzasRouteChoice) {
        //      pPlayer->CarAI.bOvertake = 0;
        //      pPlayer->CarAI.iRouteCurNode = 0;

        if (!nodePointer)
            return 0;

        //      if (gGazzasOvertake)
        //          pPlayer->CarAI.bOvertake = gGazzasOvertake;

        if (giGazzaForceRoute != LONG_MAX) {
            //          pPlayer->CarAI.RouteChoice = CAI_ChooseNodeRoute(pPlayer, pNode);
            for (i = 0; i < MAX_AINODE_LINKS; i++) {
                if (nodePointer->Next[i]) {
                    if (nodePointer->Next[i]->Priority == giGazzaForceRoute) {
                        return i;
                    }
                }
            }
        }
    }

    // Find the priority route
    for (i = 0; i < MAX_AINODE_LINKS; i++) {
        if (nodePointer->Next[i]) {
            switch (nodePointer->Next[i]->Priority) {
                default:
                case AIN_TYPE_RACINGLINE:
                case AIN_TYPE_TURBOLINE:
                case AIN_TYPE_OFFTHROTTLE:
                case AIN_TYPE_OFFTHROTTLEPETROL:
                case AIN_TYPE_SLOWDOWN_15:
                case AIN_TYPE_SLOWDOWN_20:
                case AIN_TYPE_SLOWDOWN_25:
                case AIN_TYPE_SLOWDOWN_30:
                case AIN_TYPE_TITLESCR_SLOWDOWN:
                    rating[i] = 0;
                    break;

                case AIN_TYPE_WILDERNESS:
                case AIN_TYPE_STAIRS:
                    rating[i] = -1000;
                    break;

                case AIN_TYPE_JUMPWALL:
                    rating[i] = -100;
                    break;

                case AIN_TYPE_LONGCUT:
                    rating[i] = -500;
                    break;

                case AIN_TYPE_SHORTCUT:
                    rating[i] = 100;
                    break;

                case AIN_TYPE_LONGPICKUP:
                case AIN_TYPE_PICKUP:
                    rating[i] = playerPointer->driverState.Skills.pickupBias -
                                playerPointer->driverState.routeRandom[i];
                    break;

                case AIN_TYPE_BUMPY:
                case AIN_TYPE_SOFTSUSPENSION:
                    rating[i] = playerPointer->driverState.Skills.suspension -
                                playerPointer->driverState.routeRandom[i];
                    break;

                case AIN_TYPE_BARRELBLOCK:
                    rating[i] = -INT_MAX;
                    break;
            }
        } else
            rating[i] = -INT_MAX;
    }

    if (rating[0] >= rating[1])
        iBest = 0;
    else
        iBest = 1;

    // #ifdef _N64
    Assert(nodePointer->Next[iBest] != 0);
    // #endif

    return iBest;
}

/********************************************************************************
 * CAI_ProcessCarSteering(PLAYER *pPlayer)
 *
 * Process car steering determined by it's AI variables.
 *
 * AI Vars needed:
 *   angleToRacingLine
 *   SteerRateSin
 ********************************************************************************/
void CAI_ProcessCarSteering(FrPlayer* playerPointer) {
    REAL angle;
    REAL steer;

    angle = Real(1) - playerPointer->driverState.absCosAngleToRacingLine;

    angle = (REAL)sqrt(angle);
    angle = MulScalar(angle, playerPointer->car.AISteerConvert);

#ifdef OLD_AI_VERSION
    if (angle < ZERO)
        angle = ZERO;
    else if (angle > ONE)
        angle = ONE;
#else
    if (angle < ZERO)
        angle = ZERO;
    else {
        angle = MulScalar(angle, Real(0.5));
        if (angle > ONE)
            angle = ONE;
    }
#endif

    steer = MulScalar(Real(CTRL_RANGE_MAX), angle);

    if (playerPointer->driverState.dstRaceLineSide >= ZERO)
        steer = -steer;

    if (steer < Real(-CTRL_RANGE_MAX))
        steer = Real(-CTRL_RANGE_MAX);
    if (steer > Real(CTRL_RANGE_MAX))
        steer = Real(CTRL_RANGE_MAX);

    playerPointer->controls.dx = Int(steer);
}

/********************************************************************************
 * CAI_CalcBrakingParameters(PLAYER *pPlayer)
 *
 * Calculate braking distance and speed
 ********************************************************************************/
bool CAI_CalcBrakingParameters(FrPlayer* playerPointer, REAL* pBrakeDist, REAL* pSpeed) {
    AINODE* nodePointer;
    AINODE_LINKINFO* pLinkInfo;
    REAL brakeDistMin;
    REAL brakeDistLen;

    if (!(nodePointer = playerPointer->driverState.pCurNode)) {
        *pSpeed = Real(1);
        return FALSE;
    }
    pLinkInfo = &nodePointer->link;

    //  brakeDistMin = TO_LENGTH(Real(200*2));
    //  brakeDistLen = TO_LENGTH(Real(200*15));

    brakeDistMin = TO_LENGTH(Real(200 * 2));
    brakeDistLen = TO_LENGTH(Real(200 * 10));

    //  brakeDistMin = TO_LENGTH(Real(200*1));
    //  brakeDistLen = brakeDistMin + DivScalar(MulScalar(TO_LENGTH(Real(200*10)), pPlayer->CarAI.speedCur),
    //  pPlayer->car.TopSpeed);

    *pBrakeDist = pLinkInfo->dist - brakeDistMin - MulScalar(brakeDistLen, Real(1) - pLinkInfo->speed);
    if (playerPointer->driverState.distAlongNode >= *pBrakeDist) {
        *pSpeed = pLinkInfo->speed;
        return TRUE;
    }

    return FALSE;
}

/********************************************************************************
 * CAI_QuantizeControls(CTRL *pControls)
 *
 * Quantize controls
 ********************************************************************************/
void CAI_QuantizeControls(CTRL* pControls) {
    int tempI;

    // Quantize controller dx
    if (pControls->dx >= 0) {
        //      tempI = (pControls->dx + 8) & ~15;
        tempI = (pControls->dx + 4) & ~7;
        if (tempI > CTRL_RANGE_MAX)
            tempI = CTRL_RANGE_MAX;
    } else {
        //      tempI = -((-pControls->dx + 8) & ~15);
        tempI = -((-pControls->dx + 4) & ~7);
        if (tempI < -CTRL_RANGE_MAX)
            tempI = -CTRL_RANGE_MAX;
    }
    pControls->dx = (char)tempI;

    // Quantize controller dy
    if (pControls->dy >= 0) {
        //      tempI = (pControls->dy + 8) & ~15;
        tempI = (pControls->dy + 4) & ~7;
        if (tempI > CTRL_RANGE_MAX)
            tempI = CTRL_RANGE_MAX;
    } else {
        //      tempI = -((-pControls->dy + 8) & ~15);
        tempI = -((-pControls->dy + 4) & ~7);
        if (tempI < -CTRL_RANGE_MAX)
            tempI = -CTRL_RANGE_MAX;
    }
    pControls->dy = (char)tempI;
}

/********************************************************************************
 * CAI_UpdateTimeStep(PLAYER *pPlayer)
 *
 * Update time step
 ********************************************************************************/
void CAI_InitTimeStep(void) {
    gCAI_TimeStep = 0;
    gCAI_cProcessAI = FALSE;
}

void CAI_UpdateTimeStep(int dT) {
    gCAI_TimeStep -= dT;
    if (gCAI_TimeStep < ZERO) {
        gCAI_TimeStep += CAI_TIME_STEP_MS;
        gCAI_cProcessAI = TRUE;
    } else {
        gCAI_cProcessAI = FALSE;
    }
}

/********************************************************************************
 * CAI_Process(PLAYER *pPlayer)
 *
 * Car AI Processing
 ********************************************************************************/
void CAI_Process(FrPlayer* playerPointer) {
    if (FrControlBattleBot(playerPointer))
        return;
    REAL timeStepSave;

    if (gCAI_cProcessAI) {
        timeStepSave = TimeStep;
        TimeStep = CAI_TIME_STEP_SECS;

        CAI_ProcessCall(playerPointer);

        TimeStep = timeStepSave;
    } else {
        playerPointer->controls.dx = playerPointer->driverState.dx;
        playerPointer->controls.dy = playerPointer->driverState.dy;
        playerPointer->controls.digital |= playerPointer->driverState.digital; // & ~CTRL_CATCHUP_MASK;
    }
}

/********************************************************************************
 * CAI_ProcessCall(PLAYER *pPlayer)
 *
 * Car AI Processing
 ********************************************************************************/
void CAI_ProcessCall(FrPlayer* playerPointer) {
    AINODE* nodePointer;

    nodePointer = playerPointer->driverState.pCurNode;

#ifdef GAZZA_TEACH_CAR_HANDLING
    CAI_NeuralNetwork(playerPointer);
#endif

    // Update racing/overtaking line bias
    if (nodePointer) {
        if (playerPointer->driverState.bOvertake != playerPointer->driverState.bOvertakeLast) {
            playerPointer->driverState.bOvertakeLast = playerPointer->driverState.bOvertake;

            if (playerPointer->driverState.bOvertake) {
                playerPointer->driverState.dstRacingLine = ONE;
            } else {
                if (gTitleScreenVars.CupType == RACE_CLASS_BRONZE) {
                    playerPointer->driverState.dstRacingLine = (REAL)frand(0.25);
                } else {
                    playerPointer->driverState.dstRacingLine = ZERO;
                }
            }
        }
    }

    if (playerPointer->driverState.curRacingLine < playerPointer->driverState.dstRacingLine) {
        playerPointer->driverState.curRacingLine += MulScalar(TimeStep, Real(0.1));
        if (playerPointer->driverState.curRacingLine > playerPointer->driverState.dstRacingLine)
            playerPointer->driverState.curRacingLine = playerPointer->driverState.dstRacingLine;
    } else if (playerPointer->driverState.curRacingLine > playerPointer->driverState.dstRacingLine) {
        playerPointer->driverState.curRacingLine -= MulScalar(TimeStep, Real(0.1));
        if (playerPointer->driverState.curRacingLine < playerPointer->driverState.dstRacingLine)
            playerPointer->driverState.curRacingLine = playerPointer->driverState.dstRacingLine;
    }

    // CatchUp code
    CAI_CatchUp(playerPointer);

    // Update AI parameters
    CAI_UpdateAiParameters(playerPointer);

    // Find priority path
    CAI_ChooseRoute(playerPointer);

    // Boats have their own controller: they float, so the wheel-contact
    // states (in the air, landed, reverse correction...) do not apply.
    if (FrIsBoatCar(playerPointer->car.CarType)) {
        FrProcessBoatDriver(playerPointer);
        CAI_ProcessWeapons(playerPointer);
        playerPointer->driverState.dx = playerPointer->controls.dx;
        playerPointer->driverState.dy = playerPointer->controls.dy;
        playerPointer->driverState.digital = playerPointer->controls.digital;
        return;
    }

    // Get angle to racing line
    playerPointer->driverState.cosAngleToRacingLine = CAI_GetAngleToRacingLine(
        playerPointer, &playerPointer->driverState.forwardVecDest, &playerPointer->driverState.rightVec,
        &playerPointer->driverState.dstRaceLineSide);
    playerPointer->driverState.absCosAngleToRacingLine = abs(playerPointer->driverState.cosAngleToRacingLine);

    // Exit if data is bad
    //  if (!pPlayer->CarAI.pCurNode)
    //      return;

    // Setup new state ?
    if (playerPointer->driverState.AIState != playerPointer->driverState.lastAIState) {
        playerPointer->driverState.AIStateCount = gCAI_StateTimer[playerPointer->driverState.AIState];
        playerPointer->driverState.lastAIState = playerPointer->driverState.AIState;
    }

    if (playerPointer->driverState.AIStateCount > Real(0.0))
        playerPointer->driverState.AIStateCount -= TimeStep;

    // State process
    switch (playerPointer->driverState.AIState) {
        // Starting line
        case CAI_S_STARTING_GRID:
            playerPointer->controls.dx = 0;
            playerPointer->controls.dy = 0;

            if (1) {
                playerPointer->driverState.AIState = CAI_S_GREEN_LIGHT;
            }
            break;

        // Green light on!!  GO!!!!!
        case CAI_S_GREEN_LIGHT:
            if (1) {
                playerPointer->driverState.AIState = CAI_S_RACE;
            }
            break;

        // Race
        case CAI_S_RACE:
            CAI_State_Race(playerPointer);
            break;

        // Brake for corner
        case CAI_S_BRAKING_ZONE:
            CAI_State_BrakeIntoCorner(playerPointer);
            break;

        // Reverse Correction
        case CAI_S_REVERSE_CORRECT:
        case CAI_S_FORWARD_CORRECT:
            CAI_State_ReverseCorrect(playerPointer);
            break;

        // Forward left correct
        case CAI_S_CORRECT_FORWARDLEFT:
            CAI_State_CorrectForwardLeft(playerPointer);
            break;

        // Forward right correct
        case CAI_S_CORRECT_FORWARDRIGHT:
            CAI_State_CorrectForwardRight(playerPointer);
            break;

        // Reverse left correct
        case CAI_S_CORRECT_REVERSELEFT:
            CAI_State_CorrectReverseLeft(playerPointer);
            break;

        // Reverse right correct
        case CAI_S_CORRECT_REVERSERIGHT:
            CAI_State_CorrectReverseRight(playerPointer);
            break;

            // Forward Correction
            //      case CAI_S_FORWARD_CORRECT:
            //          CAI_State_ForwardCorrect(pPlayer);
            //          break;

        // Yeeee-haaaaa!
        case CAI_S_IN_THE_AIR:
            CAI_State_InTheAir(playerPointer);
            break;

        // Just landed
        case CAI_S_LANDED:
            CAI_State_Landed(playerPointer);
            break;
    }

    // Process weapons
    CAI_ProcessWeapons(playerPointer);

    // Under/oversteer & Avoid wall
    if (playerPointer->driverState.AIState == CAI_S_RACE) {
        // Correct Under & oversteer
        CAI_ProcessUnderOverSteer(playerPointer);

        // Near-to-wall avoidance
        ProcessNearWallAvoidance(playerPointer);

        // Slow down ?
        if (nodePointer = playerPointer->driverState.pCurNode) {
            switch (nodePointer->Priority) {
                case AIN_TYPE_SLOWDOWN_15:
                    if (playerPointer->driverState.speedCur > MPH2OGU_SPEED * 15)
                        playerPointer->controls.dy = CTRL_RANGE_MAX;
                    break;

                case AIN_TYPE_SLOWDOWN_20:
                    if (playerPointer->driverState.speedCur > MPH2OGU_SPEED * 20)
                        playerPointer->controls.dy = CTRL_RANGE_MAX;
                    break;

                case AIN_TYPE_SLOWDOWN_25:
                    if (playerPointer->driverState.speedCur > MPH2OGU_SPEED * 25)
                        playerPointer->controls.dy = CTRL_RANGE_MAX;
                    break;

                case AIN_TYPE_SLOWDOWN_30:
                    if (playerPointer->driverState.speedCur > MPH2OGU_SPEED * 30)
                        playerPointer->controls.dy = CTRL_RANGE_MAX;
                    break;

                case AIN_TYPE_TITLESCR_SLOWDOWN:
                    if (playerPointer->driverState.speedCur >
                        MulScalar(playerPointer->driverState.speedMax, Real(0.25)))
                        playerPointer->controls.dy = CTRL_RANGE_MAX;
                    break;

                case AIN_TYPE_OFFTHROTTLEPETROL:
                    if (CarInfo[playerPointer->car.CarType].Class != CAR_CLASS_GLOW)
                        break;
                case AIN_TYPE_OFFTHROTTLE:
                    //              if (pPlayer->CarAI.speedCur > MulScalar(pPlayer->CarAI.speedMax,
                    //              Real(0.25)))   //0.75
                    if (playerPointer->driverState.speedCur > MPH2OGU_SPEED * 20) // 0.75
                        playerPointer->controls.dy = 0;
                    else
                        playerPointer->controls.dy = (int)(-CTRL_RANGE_MAX * 0.5); // 0.75
                    break;
            }
        }
    }

    // Quantize controls
    CAI_QuantizeControls(&playerPointer->controls);

    // Copy movement vars
    playerPointer->driverState.dx = playerPointer->controls.dx;
    playerPointer->driverState.dy = playerPointer->controls.dy;
    playerPointer->driverState.digital = playerPointer->controls.digital;
}

/********************************************************************************
 * CAI_InitCatchUp()
 ********************************************************************************/
void CAI_InitCatchUp(DIFFICULTY_LEVEL iLevel) {
    Assert((iLevel >= 0) && (iLevel < DIFFICULTY_NUM));

    gpCatchUpVars = &gCatchUp[iLevel];
}

/********************************************************************************
 * CAI_CatchUp()
 ********************************************************************************/
void CAI_CatchUp(FrPlayer* playerPointer) {
    int dist;
    int iTemp, relPos;
    FrPlayer* pPlayerRel;

    // Is there a 1st place car ?
    //  pPlayerRel = gpPlayer1st;
    pPlayerRel = &Players[0];
    if (pPlayerRel && (pPlayerRel->type != PLAYER_GHOST) && (playerPointer != pPlayerRel)) {
        // Get distance between player & car
        dist = (pPlayerRel->driverState.raceDistance - playerPointer->driverState.raceDistance);

        // Modify distance based on position
        relPos = pPlayerRel->driverState.racePosition - playerPointer->driverState.racePosition;
        if (relPos > 1) {
            dist += (int)gpCatchUpVars->distSpeedUpAdjust * (relPos - 1);
            if (dist > 0)
                dist = 0;
        }

        // Speed up trailing cars
        if (dist > gpCatchUpVars->lenSpeedUp) {
            dist = dist / (int)gpCatchUpVars->lenSpeedUp;
            iTemp = dist;
            if (iTemp > 0) {
                if (iTemp > (CTRL_CATCHUP_INC - 1))
                    iTemp = (CTRL_CATCHUP_INC - 1);
                playerPointer->controls.digital |= CTRL_CATCHUP_DIR | (iTemp << CTRL_CATCHUP_SHIFT);

                playerPointer->driverState.catchUpMode = 1;
            }
        }
        // Slow down leading cars
        else if (dist < -gpCatchUpVars->lenSlowDown) {
            dist = -dist / (int)gpCatchUpVars->lenSlowDown;
            iTemp = dist;
            if (iTemp > 0) {
                if (iTemp > (CTRL_CATCHUP_DEC))
                    iTemp = (CTRL_CATCHUP_DEC);
                playerPointer->controls.digital |= iTemp << CTRL_CATCHUP_SHIFT;

                playerPointer->driverState.catchUpMode = -1;
            }
        } else {
            // Was the car in catchup & has now just overtaken ?
            if ((playerPointer->driverState.catchUpMode == 1) && gpCatchUpVars->bSpeedUpOvertake)
                playerPointer->controls.digital |= CTRL_CATCHUP_DIR | (0 << CTRL_CATCHUP_SHIFT);
            // Was the car in slowdown ?
            else if ((playerPointer->driverState.catchUpMode == -1) && gpCatchUpVars->bSlowDownOvertake)
                playerPointer->controls.digital |= 1 << CTRL_CATCHUP_SHIFT;
            else
                playerPointer->driverState.catchUpMode = 0;
        }
    }
}

/********************************************************************************
 * CAI_IsCarInTrouble(PLAYER *pPlayer)
 *
 * Check to see if the car is in trouble.  IE. Facing the wrong way, hitting a wall etc...
 ********************************************************************************/
bool CAI_IsCarInTrouble(FrPlayer* playerPointer) {
    // Is the car colliding with the world or any objects ?
    if ((playerPointer->car.NWheelColls - playerPointer->car.NWheelFloorContacts) ||
        playerPointer->car.Body->NBodyColls) {
        if (playerPointer->driverState.speedCur < MPH2OGU_SPEED * 3) {
            playerPointer->driverState.AIState = CAI_S_REVERSE_CORRECT;
            return TRUE;
        }
    }

    // Pointing in the correct direction ?
    if (playerPointer->driverState.raceLineFaceDir < 0) {
        playerPointer->driverState.AIState = CAI_S_REVERSE_CORRECT;
        return TRUE;
    }

    return FALSE;
}

/********************************************************************************
 * CAI_ProcessUnderOverSteer()
 ********************************************************************************/
void CAI_ProcessUnderOverSteer(FrPlayer* playerPointer) {
    FrVector3 pos;
    REAL steer, steer2;
    REAL steerUnclamped;
    int sign[2];
    int tempI;
    //  REAL    speed;

    // Only do this if the car is in AI RACE State
    if (playerPointer->driverState.AIState != CAI_S_RACE)
        return;

    // Check if car is on the ground
    if (playerPointer->car.NWheelFloorContacts < 3) {
        return;
    }

    // Calc. front left over/understeer
    VecMinusVec(&playerPointer->car.Wheel[FL].CentrePos, &playerPointer->car.Body->Centre.Pos, &pos);
    BodyPointVel(playerPointer->car.Body, &pos, &playerPointer->car.Body->FrontPointVel);
    playerPointer->car.Body->FrontPointVelDotRight =
        VecDotVec(&playerPointer->car.Wheel[FL].Axes.mv[R], &playerPointer->car.Body->FrontPointVel);

    // Calc. rear left over/understeer
    VecMinusVec(&playerPointer->car.Wheel[BL].CentrePos, &playerPointer->car.Body->Centre.Pos, &pos);
    BodyPointVel(playerPointer->car.Body, &pos, &playerPointer->car.Body->RearPointVel);
    playerPointer->car.Body->RearPointVelDotRight =
        VecDotVec(&playerPointer->car.Wheel[BL].Axes.mv[R], &playerPointer->car.Body->RearPointVel);

    // AAAA
    sign[0] = Sign(playerPointer->car.Body->FrontPointVelDotRight);
    sign[1] = Sign(playerPointer->car.Body->RearPointVelDotRight);
    if (sign[0] == sign[1]) {
        // Check for oversteer (rear velocity is significantly larger than the front)
        steer = abs(playerPointer->car.Body->RearPointVelDotRight) -
                abs(playerPointer->car.Body->FrontPointVelDotRight);
        steer -= playerPointer->driverState.oversteerThreshold;
        if (steer > ZERO) {
            steerUnclamped = steer = DivScalar(steer, playerPointer->driverState.oversteerRange);
            if (steer > playerPointer->driverState.oversteerMax)
                steer = playerPointer->driverState.oversteerMax;
        } else {
            // Check for understeer
            steer = abs(playerPointer->car.Body->FrontPointVelDotRight +
                        playerPointer->car.Body->RearPointVelDotRight);
            steer -= playerPointer->driverState.understeerThreshold;
            if (steer > ZERO) {
                steerUnclamped = steer = DivScalar(steer, playerPointer->driverState.understeerRange);
                if (steer > playerPointer->driverState.understeerMax)
                    steer = playerPointer->driverState.understeerMax;
                steer = -steer;
            } else {
                steer = 0;
            }
        }
    } else {
        // Is the rear of the car snapping out ?
        steer = abs(playerPointer->car.Body->FrontPointVelDotRight -
                    playerPointer->car.Body->RearPointVelDotRight);
        steer -= playerPointer->driverState.oversteerThreshold;
        if (steer > ZERO) {
            steerUnclamped = steer = DivScalar(steer, playerPointer->driverState.oversteerRange);
            if (steer > playerPointer->driverState.oversteerMax)
                steer = playerPointer->driverState.oversteerMax;
        } else
            steer = 0;
    }

    playerPointer->driverState.steerOverUnder = steer;

    // Process understeer ?
    if (steer < ZERO) {
        steer = -steer;
        steer2 = ONE - steer;

        // Adjust steering
        tempI = Int(steer * CTRL_RANGE_MAX);
        if (playerPointer->controls.dx < 0) {
            tempI = playerPointer->controls.dx - tempI;
            if (tempI < -CTRL_RANGE_MAX)
                tempI = -CTRL_RANGE_MAX;
            playerPointer->controls.dx = (char)tempI;
        } else {
            tempI = playerPointer->controls.dx + tempI;
            if (tempI > CTRL_RANGE_MAX)
                tempI = CTRL_RANGE_MAX;
            playerPointer->controls.dx = (char)tempI;
        }

        // Adjust acceleration
        if ((abs(playerPointer->car.Body->FrontPointVelDotRight) >
             playerPointer->driverState.understeerFront) &&
            (abs(playerPointer->car.Body->RearPointVelDotRight) >
             playerPointer->driverState.understeerRear)) {
            //          pPlayer->controls.dy = CTRL_RANGE_MAX;
        } else {
            playerPointer->controls.dy = Int(MulScalar(Real(-CTRL_RANGE_MAX), steer2));
        }
    }
    // Process oversteer ?
    else if (steer > ZERO) {
        // Adjust steering
        if (playerPointer->car.Body->FrontPointVelDotRight < ZERO) // Spinning right
        {
            tempI = Int((playerPointer->car.SteerAngle - steer) * CTRL_RANGE_MAX);
            if (tempI < -CTRL_RANGE_MAX)
                tempI = -CTRL_RANGE_MAX;
            //          if (tempI < 0)
            //              tempI >>= 1;
            playerPointer->controls.dx = (char)tempI;
        } else // Spinning left
        {
            tempI = Int((playerPointer->car.SteerAngle + steer) * CTRL_RANGE_MAX);
            if (tempI > CTRL_RANGE_MAX)
                tempI = CTRL_RANGE_MAX;
            //          if (tempI > 0)
            //              tempI >>= 1;
            playerPointer->controls.dx = (char)tempI;
        }

        // Adjust acceleration
        if (abs(playerPointer->car.Body->FrontPointVelDotRight) >
            abs(playerPointer->car.Body->RearPointVelDotRight))
            steer = abs(playerPointer->car.Body->FrontPointVelDotRight);
        else
            steer = abs(playerPointer->car.Body->RearPointVelDotRight);

        steer -= playerPointer->driverState.oversteerAccelThreshold;
        if (steer > 0) {
            steer = DivScalar(steer, playerPointer->driverState.oversteerAccelRange);
            if (steer > Real(1.5))
                steer = Real(1.5);

            playerPointer->controls.dy = (signed char)(MulScalar((ONE - steer), -CTRL_RANGE_MAX));
        }
    }
}

/********************************************************************************
 * CAI_ProcessNearWallAvoidance()
 ********************************************************************************/
void ProcessNearWallAvoidance(FrPlayer* playerPointer) {
    AINODE* nodePointer;
    int c;
    //  int     temp;
    int x;
    REAL mod, range;

    // Check for valid node
    if ((!playerPointer->driverState.pCurNode) || (playerPointer->car.NWheelFloorContacts <= 2))
        return;

    // Calc. distance to node edges
    playerPointer->driverState.lastCurNodeEdgeDist[0] = playerPointer->driverState.curNodeEdgeDist[0];
    playerPointer->driverState.lastCurNodeEdgeDist[1] = playerPointer->driverState.curNodeEdgeDist[1];

    playerPointer->driverState.curNodeEdgeDist[0] = VecDotPlane(
        &playerPointer->car.Body->Centre.Pos, &playerPointer->driverState.pCurNode->link.planeEdge[0]);
    playerPointer->driverState.curNodeEdgeDist[1] = VecDotPlane(
        &playerPointer->car.Body->Centre.Pos, &playerPointer->driverState.pCurNode->link.planeEdge[1]);

    // Calc. where car will be in the future
    //      VecPlusScalarVec(&pPlayer->car.Body->Centre.Pos, TO_TIME(Real(0.35)),
    //      &pPlayer->car.Body->Centre.Vel, &pPlayer->CarAI.futurePos);
    VecPlusScalarVec(&playerPointer->car.Body->Centre.Pos, TO_TIME(gGazzaEEE),
                     &playerPointer->car.Body->Centre.Vel, &playerPointer->driverState.futurePos);

    // What node will the car be in ?
    nodePointer = playerPointer->driverState.pCurNode;
    c = 10;
    while (nodePointer && (c-- > 0)) {
        if (AIN_IsPointInNodeBounds(&playerPointer->driverState.futurePos, nodePointer, -1))
            break;

        nodePointer = nodePointer->Next[0];
    }

    playerPointer->driverState.pFutureNode = nodePointer;
    if (nodePointer && (c > 0)) {
        // Is car going to hit the wall any time soon ?
        playerPointer->driverState.futureCurNodeEdgeDist[0] =
            VecDotPlane(&playerPointer->driverState.futurePos, &nodePointer->link.planeEdge[0]);
        playerPointer->driverState.futureCurNodeEdgeDist[1] =
            VecDotPlane(&playerPointer->driverState.futurePos, &nodePointer->link.planeEdge[1]);
        if (playerPointer->driverState.futureCurNodeEdgeDist[0] < gGazzaWWW) // ZERO)
        {
            ////                range = DivScalar(delta, MulScalar(gGazzaWWW, TimeStep));
            //          range = DivScalar(-pPlayer->CarAI.futureCurNodeEdgeDist[0], gGazzaWWW);
            range = DivScalar(-(playerPointer->driverState.futureCurNodeEdgeDist[0] - gGazzaWWW), gGazzaWWW);
            mod = CTRL_RANGE_MAX * range;
            x = playerPointer->controls.dx + Int(mod);
            if (x > CTRL_RANGE_MAX) {
                playerPointer->controls.dx = CTRL_RANGE_MAX;

                // Adjust accelerator / brake
                x -= CTRL_RANGE_MAX;
                x = playerPointer->controls.dy + Int(MulScalar(x, gGazzaQQQ));
                if (x > CTRL_RANGE_MAX)
                    playerPointer->controls.dy = CTRL_RANGE_MAX;
                else
                    playerPointer->controls.dy = (char)x;
            } else
                playerPointer->controls.dx = (char)x;

            //              pPlayer->controls.dy = CTRL_RANGE_MAX;
        } else if (playerPointer->driverState.futureCurNodeEdgeDist[1] < gGazzaWWW) // ZERO)
        {
            ////                range = DivScalar(delta, MulScalar(gGazzaWWW, TimeStep));
            //          range = DivScalar(-pPlayer->CarAI.futureCurNodeEdgeDist[1], gGazzaWWW);
            range = DivScalar(-(playerPointer->driverState.futureCurNodeEdgeDist[1] - gGazzaWWW), gGazzaWWW);
            mod = CTRL_RANGE_MAX * range;
            x = playerPointer->controls.dx - Int(mod);
            if (x < -CTRL_RANGE_MAX) {
                playerPointer->controls.dx = -CTRL_RANGE_MAX;

                // Adjust accelerator / brake
                x = -(x + CTRL_RANGE_MAX);
                x = playerPointer->controls.dy + Int(MulScalar(x, gGazzaQQQ));
                if (x > CTRL_RANGE_MAX)
                    playerPointer->controls.dy = CTRL_RANGE_MAX;
                else
                    playerPointer->controls.dy = (char)x;
            } else
                playerPointer->controls.dx = (char)x;

            //              pPlayer->controls.dy = CTRL_RANGE_MAX;
        }
    } else // The car is going to exit the path !!!!!
    {
        // Brake in a straight line ?
        if (playerPointer->driverState.speedCur > MPH2OGU_SPEED * 30) {
            playerPointer->controls.dx = 0;
            playerPointer->controls.dy = CTRL_RANGE_MAX;
        } else if (playerPointer->driverState.speedCur > MPH2OGU_SPEED * 20) {
            playerPointer->controls.dy = CTRL_RANGE_MAX;
        }
    }
}

/********************************************************************************
 * CAI_State_Race(PLAYER *pPlayer)
 *
 * General racing AI.
 ********************************************************************************/
void CAI_State_Race(FrPlayer* playerPointer) {
    int dist;

    // Is the car in trouble ?
    if (CAI_IsCarInTrouble(playerPointer))
        return;

    // Is the car in the air
    if ((playerPointer->car.NWheelFloorContacts == 0) && (playerPointer->car.NWheelsInContact < 3)) {
        playerPointer->driverState.AIState = CAI_S_IN_THE_AIR;
        return;
    }

    // Setup steering
    CAI_ProcessCarSteering(playerPointer);

    // Is the car in the brake zone ?
    if (0) //(CAI_CalcBrakingParameters(pPlayer, &brakeDist, &speed))
    {
        playerPointer->driverState.AIState = CAI_S_BRAKING_ZONE;
    } else {
        // Setup acceleration
        //      if (pPlayer->controls.dx < 0)   temp = -pPlayer->controls.dx;
        //      else                            temp = pPlayer->controls.dx;
        //      pPlayer->controls.dy = -CTRL_RANGE_MAX + (temp - (temp >> 1));
        playerPointer->controls.dy = -CTRL_RANGE_MAX;

        // Overtake opponent ?
        if (playerPointer->driverState.pNearestCarInFront) {
            dist = playerPointer->driverState.pNearestCarInFront->driverState.raceDistance -
                   playerPointer->driverState.raceDistance;
            if (dist < (500)) {
                playerPointer->driverState.bOvertake =
                    !playerPointer->driverState.pNearestCarInFront->driverState.bOvertake;
                //              pPlayer->CarAI.bOvertake = 1;

                playerPointer->driverState.timeOvertake = OVERTAKE_MIN_TIME;
            } else {
                if (playerPointer->driverState.timeOvertake > ZERO)
                    playerPointer->driverState.timeOvertake -= TimeStep;
                else
                    playerPointer->driverState.bOvertake = 0;
            }
        }
        // Block opponent from overtaking me ?
        /*
                else if (pPlayer->CarAI.pNearestCarBehind)
                {
                    if (pPlayer->CarAI.distNearestCarBehind < 400)
                    {
                        pPlayer->CarAI.bOvertake = pPlayer->CarAI.pNearestCarBehind->CarAI.bOvertake;
                        pPlayer->CarAI.timeOvertake = OVERTAKE_MIN_TIME;
                    }
                }
        */
        else {
            if (playerPointer->driverState.timeOvertake > ZERO)
                playerPointer->driverState.timeOvertake -= TimeStep;
            else
                playerPointer->driverState.bOvertake = 0;
        }

        // DEBUG STUFF
        if (gGazzasOvertake)
            playerPointer->driverState.bOvertake = TRUE;
    }
}

/********************************************************************************
 * CAI_State_InTheAir(PLAYER *pPlayer)
 *
 * Car is in the air.
 ********************************************************************************/
void CAI_State_InTheAir(FrPlayer* playerPointer) {
    // Set controlls
    playerPointer->controls.dx = 0;
    playerPointer->controls.dy = -CTRL_RANGE_MAX;

    // Is the car on the ground (ie. it has landed) ?
    if (playerPointer->car.NWheelFloorContacts)
    //  if (pPlayer->car.NWheelFloorContacts || pPlayer->car.NWheelFloorContacts)
    {
        //      pPlayer->CarAI.AIState = CAI_S_LANDED;
        playerPointer->driverState.AIState = CAI_S_RACE;
        return;
    }
}

/********************************************************************************
 * CAI_State_Landed(PLAYER *pPlayer)
 *
 * Car has landed
 ********************************************************************************/
void CAI_State_Landed(FrPlayer* playerPointer) {
    // Is the car in the air ?
    //  if (pPlayer->car.NWheelFloorContacts == 0)
    //  if (pPlayer->car.NWheelFloorContacts < 3)
    if (playerPointer->car.NWheelsInContact < 3) {
        playerPointer->driverState.AIState = CAI_S_IN_THE_AIR;
        return;
    }
    //      pPlayer->CarAI.AIStateCount = gCAI_StateTimer[pPlayer->CarAI.AIState];

    // Process race state AI but cancel steering.
    CAI_State_Race(playerPointer);
    //  pPlayer->controls.dx = 0;
    playerPointer->controls.dx = Int(MulScalar(playerPointer->controls.dx, Real(0.25)));

    // Revert to race state ?
    if (playerPointer->driverState.AIStateCount <= Real(0.0))
        playerPointer->driverState.AIState = CAI_S_RACE;
}

/********************************************************************************
 * CAI_State_BrakeIntoCorner(PLAYER *pPlayer)
 *
 * Brake into the corner
 ********************************************************************************/
void CAI_State_BrakeIntoCorner(FrPlayer* playerPointer) {
    REAL brakeDist, speed, speedDiff;
    int temp;

    // Is the car in trouble ?
    if (CAI_IsCarInTrouble(playerPointer))
        return;

    // Pointing in the correct direction ?
    if (playerPointer->driverState.raceLineFaceDir < 0) {
        playerPointer->driverState.AIState = CAI_S_REVERSE_CORRECT;
        return;
    }

    // Setup steering
    CAI_ProcessCarSteering(playerPointer);

    // Are we in the brake zone ?
    if (CAI_CalcBrakingParameters(playerPointer, &brakeDist, &speed)) {
        // Do we need to brake ?
        speedDiff =
            playerPointer->driverState.speedCur - MulScalar(speed, playerPointer->driverState.speedMax);
        if (speedDiff > Real(0.0)) {
            speedDiff *= 8;
            temp = Int(
                DivScalar(MulScalar(speedDiff, Real(CTRL_RANGE_MAX)), playerPointer->driverState.speedMax));
            if (temp > CTRL_RANGE_MAX)
                temp = CTRL_RANGE_MAX;
            playerPointer->controls.dy = (char)temp;
            playerPointer->controls.dx = 0; // Brake in a straight line
        } else {
            playerPointer->controls.dy = -CTRL_RANGE_MAX;
        }
    } else {
        playerPointer->driverState.AIState = CAI_S_RACE;
    }
}

/********************************************************************************
 * CAI_State_ReverseCorrect(PLAYER *pPlayer)
 *
 * Correct car when spun out etc...
 ********************************************************************************/
void CAI_State_ReverseCorrect(FrPlayer* playerPointer) {
    AINODE* nodePointer;

    // Scraping left side along wall ?
    if (IsWheelInSideContact(&playerPointer->car.Wheel[FL]) &&
        IsWheelInSideContact(&playerPointer->car.Wheel[BL])) {
        if (playerPointer->driverState.raceLineFaceDir >= 0)
            playerPointer->controls.dx = CTRL_RANGE_MAX >> 1;
        else
            playerPointer->controls.dx = CTRL_RANGE_MAX;

        playerPointer->controls.dy = -CTRL_RANGE_MAX;
        return;
    }

    if (IsWheelInSideContact(&playerPointer->car.Wheel[FR]) &&
        IsWheelInSideContact(&playerPointer->car.Wheel[BR])) {
        if (playerPointer->driverState.raceLineFaceDir >= ZERO)
            playerPointer->controls.dx = -CTRL_RANGE_MAX >> 1;
        else
            playerPointer->controls.dx = -CTRL_RANGE_MAX;

        playerPointer->controls.dy = -CTRL_RANGE_MAX;
        return;
    }

    // Pointing in the correct direction ?
    if ((playerPointer->driverState.cosAngleToRacingLine > Real(0.707)) &&
        (playerPointer->driverState.raceLineFaceDir > ZERO)) {
        playerPointer->driverState.AIState = CAI_S_RACE;
        return;
    }

    // Is the track narrow ?
    nodePointer = playerPointer->driverState.pCurNode;
    if (nodePointer && (nodePointer->trackWidth < TO_LENGTH(Real(200 * 2)))) {
        //      return;
    }

    // Which way should we go ?
    if (playerPointer->driverState.curNodeEdgeDist[0] < playerPointer->driverState.curNodeEdgeDist[1]) {
        playerPointer->controls.dx = -CTRL_RANGE_MAX;
        playerPointer->controls.dy = -CTRL_RANGE_MAX;

        playerPointer->driverState.AIState = CAI_S_CORRECT_FORWARDLEFT;
        return;
    } else {
        playerPointer->controls.dx = CTRL_RANGE_MAX;
        playerPointer->controls.dy = -CTRL_RANGE_MAX;

        playerPointer->driverState.AIState = CAI_S_CORRECT_FORWARDRIGHT;
        return;
    }
    /*
        if (pPlayer->CarAI.dstRaceLineSide < 0)
            pPlayer->controls.dx = -CTRL_RANGE_MAX;
        else
            pPlayer->controls.dx =  CTRL_RANGE_MAX;

        pPlayer->controls.dy = CTRL_RANGE_MAX;
    */
}

/********************************************************************************
 * CAI_State_CorrectForwardLeft(PLAYER *pPlayer)
 *
 ********************************************************************************/
#define BETTER_CORRECTION

void CAI_State_CorrectForwardLeft(FrPlayer* playerPointer) {
    // Pointing in the correct direction ?
    //  if ((pPlayer->CarAI.cosAngleToRacingLine > CAI_CORRECT_ANGLE) &&
    //      (pPlayer->CarAI.raceLineFaceDir >= 0))
    if (playerPointer->driverState.cosAngleToRacingLine > CAI_CORRECT_ANGLE) {
        playerPointer->driverState.AIState = CAI_S_RACE;
        return;
    }

    // Are the car's front wheel hitting something ?
    if (IsWheelInWallContact(&playerPointer->car.Wheel[FL]) ||
        IsWheelInWallContact(&playerPointer->car.Wheel[FR]) ||
        ((playerPointer->driverState.AIStateCount < ZERO) &&
         playerPointer->driverState.speedCur < MPH2OGU_SPEED * 3)) {
        playerPointer->driverState.AIState = CAI_S_CORRECT_REVERSERIGHT;
        return;
    }

#ifndef BETTER_CORRECTION
    // Is the car scraping along the wall ?
    if (IsWheelInSideContact(&playerPointer->car.Wheel[FL]) ||
        IsWheelInSideContact(&playerPointer->car.Wheel[BL])) {
        playerPointer->driverState.AIState = CAI_S_CORRECT_FORWARDRIGHT;
        return;
    }
#endif

    // Steer
    playerPointer->controls.dx = -CTRL_RANGE_MAX;
    if (playerPointer->driverState.speedCur < MPH2OGU_SPEED * 20)
        playerPointer->controls.dy = -CTRL_RANGE_MAX >> 1;
    else
        playerPointer->controls.dy = -CTRL_RANGE_MAX >> 4;
}

/********************************************************************************
 * CAI_State_CorrectForwardRight(PLAYER *pPlayer)
 *
 ********************************************************************************/
void CAI_State_CorrectForwardRight(FrPlayer* playerPointer) {
    // Pointing in the correct direction ?
    //  if ((pPlayer->CarAI.cosAngleToRacingLine > CAI_CORRECT_ANGLE) &&
    //      (pPlayer->CarAI.raceLineFaceDir >= 0))
    if (playerPointer->driverState.cosAngleToRacingLine > CAI_CORRECT_ANGLE) {
        playerPointer->driverState.AIState = CAI_S_RACE;
        return;
    }

    // Are the car's front wheel hitting something ?
    if (IsWheelInWallContact(&playerPointer->car.Wheel[FL]) ||
        IsWheelInWallContact(&playerPointer->car.Wheel[FR]) ||
        ((playerPointer->driverState.AIStateCount < ZERO) &&
         playerPointer->driverState.speedCur < MPH2OGU_SPEED * 3)) {
        playerPointer->driverState.AIState = CAI_S_CORRECT_REVERSELEFT;
        return;
    }

#ifndef BETTER_CORRECTION
    // Is the car scraping along the wall ?
    if (IsWheelInSideContact(&playerPointer->car.Wheel[FR]) ||
        IsWheelInSideContact(&playerPointer->car.Wheel[BR])) {
        playerPointer->driverState.AIState = CAI_S_CORRECT_FORWARDLEFT;
        return;
    }
#endif

    // Steer
    playerPointer->controls.dx = CTRL_RANGE_MAX;
    if (playerPointer->driverState.speedCur < MPH2OGU_SPEED * 20)
        playerPointer->controls.dy = -CTRL_RANGE_MAX >> 1;
    else
        playerPointer->controls.dy = -CTRL_RANGE_MAX >> 4;
}

/********************************************************************************
 * CAI_State_CorrectReverseLeft(PLAYER *pPlayer)
 *
 ********************************************************************************/
void CAI_State_CorrectReverseLeft(FrPlayer* playerPointer) {
    // Pointing in the correct direction ?
    //  if ((pPlayer->CarAI.cosAngleToRacingLine > CAI_CORRECT_ANGLE) &&
    //      (pPlayer->CarAI.raceLineFaceDir >= 0))
    if (playerPointer->driverState.cosAngleToRacingLine > CAI_CORRECT_ANGLE) {
        playerPointer->driverState.AIState = CAI_S_RACE;
        return;
    }

    // Are the car's front wheel hitting something ?
    if (IsWheelInWallContact(&playerPointer->car.Wheel[BL]) ||
        IsWheelInWallContact(&playerPointer->car.Wheel[BR]) ||
        ((playerPointer->driverState.AIStateCount < ZERO) &&
         playerPointer->driverState.speedCur < MPH2OGU_SPEED * 3)) {
        playerPointer->driverState.AIState = CAI_S_CORRECT_FORWARDRIGHT;
        return;
    }

#ifndef BETTER_CORRECTION
    // Is the car scraping along the wall ?
    if (IsWheelInSideContact(&playerPointer->car.Wheel[FR]) ||
        IsWheelInSideContact(&playerPointer->car.Wheel[BR])) {
        playerPointer->driverState.AIState = CAI_S_CORRECT_REVERSERIGHT;
        return;
    }
#endif

    // Steer
    playerPointer->controls.dx = -CTRL_RANGE_MAX;
    if (playerPointer->driverState.speedCur < MPH2OGU_SPEED * 20)
        playerPointer->controls.dy = CTRL_RANGE_MAX >> 1;
    else
        playerPointer->controls.dy = CTRL_RANGE_MAX >> 4;
}

/********************************************************************************
 * CAI_State_CorrectReverseRight(PLAYER *pPlayer)
 *
 ********************************************************************************/
void CAI_State_CorrectReverseRight(FrPlayer* playerPointer) {
    // Pointing in the correct direction ?
    //  if ((pPlayer->CarAI.cosAngleToRacingLine > CAI_CORRECT_ANGLE) &&
    //      (pPlayer->CarAI.raceLineFaceDir >= 0))
    if (playerPointer->driverState.cosAngleToRacingLine > CAI_CORRECT_ANGLE) {
        playerPointer->driverState.AIState = CAI_S_RACE;
        return;
    }

    // Are the car's front wheel hitting something ?
    if (IsWheelInWallContact(&playerPointer->car.Wheel[BL]) ||
        IsWheelInWallContact(&playerPointer->car.Wheel[BR]) ||
        ((playerPointer->driverState.AIStateCount < ZERO) &&
         playerPointer->driverState.speedCur < MPH2OGU_SPEED * 3)) {
        playerPointer->driverState.AIState = CAI_S_CORRECT_FORWARDLEFT;
        return;
    }

#ifndef BETTER_CORRECTION
    // Is the car scraping along the wall ?
    if (IsWheelInSideContact(&playerPointer->car.Wheel[FL]) ||
        IsWheelInSideContact(&playerPointer->car.Wheel[BL])) {
        playerPointer->driverState.AIState = CAI_S_CORRECT_REVERSELEFT;
        return;
    }
#endif

    // Steer
    playerPointer->controls.dx = CTRL_RANGE_MAX;
    if (playerPointer->driverState.speedCur < MPH2OGU_SPEED * 20)
        playerPointer->controls.dy = CTRL_RANGE_MAX >> 1;
    else
        playerPointer->controls.dy = CTRL_RANGE_MAX >> 4;
}

/********************************************************************************
 * CAI_State_ForwardCorrect(PLAYER *pPlayer)
 *
 * Correct car when spun out etc...
 ********************************************************************************/

/********************************************************************************
 * CAI_ProcessWeapons(PLAYER *pPlayer)
 *
 * Calculate braking distance and speed
 ********************************************************************************/
void CAI_ProcessWeapons(FrPlayer* playerPointer) {
    int frontFlag, behindFlag, targetFlag;
    int playerType;

    // Exit if the car has no pickup
    if ((playerPointer->PickupType == PICKUP_TYPE_NONE) || (playerPointer->car.PowerTimer > ZERO))
        return;

    // Update pikcup duration & use if 'x' seconds have elapsed
    playerPointer->driverState.pickupDuration += TimeStep;
    //  if ((pPlayer->CarAI.pickupDuration > TO_TIME(Real(10)) &&
    //      (pPlayer->car.LastHitTimer >= TO_TIME(Real(10))))

    if (Players[0].car.LastHitTimer <= TO_TIME(Real(10)))
        playerType = PLAYER_LOCAL;
    else
        playerType = PLAYER_NONE;

    // InFront Flag
    if (playerPointer->driverState.pNearestCarInFront &&
        (playerPointer->driverState.pNearestCarInFront->type != playerType))
        frontFlag = TRUE;
    else
        frontFlag = FALSE;

    // Behind Flag
    if (playerPointer->driverState.pNearestCarBehind &&
        (playerPointer->driverState.pNearestCarBehind->type != playerType))
        behindFlag = TRUE;
    else
        behindFlag = FALSE;

    // Target Flag
    if (playerPointer->PickupTarget && (playerPointer->PickupTarget->player->type != playerType))
        targetFlag = TRUE;
    else
        targetFlag = FALSE;

    switch (playerPointer->PickupType) {
        // None
        default:
        case PICKUP_TYPE_NONE:
            break;

        // Shockwave
        case PICKUP_TYPE_SHOCKWAVE:
            if (frontFlag && (playerPointer->driverState.distNearestCarInFront < TO_LENGTH(Real(200 * 20)))) {
                playerPointer->controls.digital |= CTRL_FIRE; // Fire!
            }
            break;

        // Firework
        case PICKUP_TYPE_FIREWORK:
        case PICKUP_TYPE_FIREWORKPACK:

            if ((targetFlag) &&
                (playerPointer->driverState.distNearestCarInFront < TO_LENGTH(Real(200 * 20))) &&
                (playerPointer->driverState.distNearestCarInFront > TO_LENGTH(Real(300)))) {
                playerPointer->controls.digital |= CTRL_FIRE; // Fire!
            }

            break;

        // Putty bomb
        case PICKUP_TYPE_PUTTYBOMB:
            break;

        // Water bomb
        case PICKUP_TYPE_WATERBOMB:
            if (frontFlag && (playerPointer->driverState.distNearestCarInFront < TO_LENGTH(Real(200 * 20))) &&
                (playerPointer->driverState.distNearestCarInFront > TO_LENGTH(Real(200 * 1)))) {
                playerPointer->controls.digital |= CTRL_FIRE; // Fire!
            }
            break;

        // Electro pulse
        case PICKUP_TYPE_ELECTROPULSE:

            // Close enough for an electro pulse ?
            if (frontFlag && (playerPointer->driverState.distNearestCarInFront < TO_LENGTH(Real(500))))
                playerPointer->controls.digital |= CTRL_FIRE; // Fire!
            else if (behindFlag && (playerPointer->driverState.distNearestCarBehind < TO_LENGTH(Real(600))))
                playerPointer->controls.digital |= CTRL_FIRE; // Fire!

            break;

        // Chrome ball
        case PICKUP_TYPE_CHROMEBALL:
        // Oil slick
        case PICKUP_TYPE_OILSLICK:
        // Whirlpool
        case PICKUP_TYPE_WHIRLPOOL:
        // Pickup Clone
        case PICKUP_TYPE_CLONE:
            //          if (pPlayer->CarAI.pCurNode && (pPlayer->CarAI.pCurNode->trackWidth <=
            //          TO_LENGTH(Real(200*4))) &&
            //              (pPlayer->CarAI.racePosition > Players[0].CarAI.racePosition))
            if (playerPointer->driverState.pCurNode &&
                (playerPointer->driverState.pCurNode->trackWidth <= TO_LENGTH(Real(200 * 4))) &&
                (playerPointer->driverState.speedCur > (MPH2OGU_SPEED * 10))) {
                if (playerPointer->driverState.pCurNode->trackWidth <= TO_LENGTH(Real(200 * 2)))
                    playerPointer->controls.digital |= CTRL_FIRE; // Fire!
                else if ((playerPointer->driverState.pCurNode->link.flags &
                          (AIN_LF_WALL_LEFT | AIN_LF_WALL_RIGHT)))
                    playerPointer->controls.digital |= CTRL_FIRE; // Fire!
            } else // Let'em rip if player is right behind me !!!
                if (behindFlag &&
                    (playerPointer->driverState.distNearestCarBehind < TO_LENGTH(Real(200 * 3)))) {
                    playerPointer->controls.digital |= CTRL_FIRE; // Fire!
                }

            break;

        // Turbo
        case PICKUP_TYPE_TURBO:
            //          if ((pPlayer->CarAI.pCurNode) &&
            //              (pPlayer->CarAI.pCurNode->Priority == AIN_TYPE_TURBOLINE) &&
            if ((playerPointer->driverState.cosAngleToRacingLine >= Real(0.9)) &&
                (playerPointer->driverState.AIState == CAI_S_RACE))
                playerPointer->controls.digital |= CTRL_FIRE; // Fire!
            break;

        // Global pulse
        case PICKUP_TYPE_GLOBAL:
            playerPointer->controls.digital |= CTRL_FIRE; // Fire!
            break;
    }
}

/********************************************************************************
 * CAI_UpdateNodeData(PLAYER *pPlayer)
 *
 * Updates useful node pointers (current node, last valid node, last split node etc...)
 ********************************************************************************/
void CAI_UpdateNodeData(FrPlayer* playerPointer) {
    FrVector3 tVec;
    int i;

    // Calc. velocity
    playerPointer->driverState.speedCur = VecLen(&playerPointer->car.Body->Centre.Vel);

    // Find zone player is in
    if (playerPointer->driverState.CurZoneID >= 0) {
        playerPointer->driverState.IsInZone = TRUE;

        if (!AIZ_IsCarInZoneID(playerPointer, playerPointer->driverState.CurZoneID)) {
            if (playerPointer->driverState.CurZoneID >= AiZoneNumID - 1)
                i = 0;
            else
                i = playerPointer->driverState.CurZoneID + 1;

            if (!AIZ_IsCarInZoneID(playerPointer, i)) {
                if (playerPointer->driverState.CurZoneID <= 0)
                    i = AiZoneNumID - 1;
                else
                    i = playerPointer->driverState.CurZoneID - 1;

                if (!AIZ_IsCarInZoneID(playerPointer, i)) {
                    if (!(playerPointer->driverState.IsInZone = CAI_IsCarInZone(playerPointer)))
                        return;
                }
            }
        }
    } else {
        if (!(playerPointer->driverState.IsInZone = CAI_IsCarInZone(playerPointer)))
            return;
    }

    // Find node player is in
    if (0) //((pPlayer->type == PLAYER_LOCAL) && (!gGazzasAICar))
    {
        //      pPlayer->CarAI.pCurNode = AIN_FindNodePlayerIsIn(pPlayer);
        //      if (!pPlayer->CarAI.pCurNode)
        //          pPlayer->CarAI.pCurNode = AIN_FindZoneNodePlayerIsIn(pPlayer);

        playerPointer->driverState.pCurNode = AIN_FindZoneNodePlayerIsIn(playerPointer);
    } else {
        playerPointer->driverState.pCurNode = AIN_GetForwardNodeInRange(
            playerPointer, TO_LENGTH(Real(200 * 10)), (REAL*)&playerPointer->driverState.NodeDist);

        if (!playerPointer->driverState.pCurNode)
            playerPointer->driverState.pCurNode = AIN_FindZoneNodePlayerIsIn(playerPointer);
    }

    // Setup node pointers
    if (playerPointer->driverState.pCurNode) {
        // Set last valid node
        playerPointer->driverState.pLastValidNode = playerPointer->driverState.pCurNode;

        // Set last split node ?
        if (playerPointer->driverState.pCurNode->Next[1])
            playerPointer->driverState.pLastSplitNode = playerPointer->driverState.pCurNode;

        // Calc. distance along node
        VecMinusVec(&playerPointer->car.Body->Centre.Pos, &playerPointer->driverState.pCurNode->Centre,
                    &tVec);
        playerPointer->driverState.distAlongNode =
            VecDotVec(&playerPointer->driverState.pCurNode->link.forwardVec, &tVec);

        // Calc. whie side of the racing line the car is on
        playerPointer->driverState.raceLineSide =
            VecDotVec(&playerPointer->driverState.pCurNode->link.rightVec, &tVec);

        // Face direction to racing line
        playerPointer->driverState.raceLineFaceDir = Sign(VecDotVec(
            &playerPointer->driverState.forwardVec, &playerPointer->driverState.pCurNode->link.forwardVec));
    } else {
        playerPointer->driverState.distAlongNode = 0;
        playerPointer->driverState.raceLineSide = 0;
        playerPointer->driverState.raceLineFaceDir = 0;
    }

    // Setup track node & random choice
    if (playerPointer->driverState.pLastDestNode != playerPointer->driverState.pDestNode) {
        playerPointer->driverState.pLastDestNode = playerPointer->driverState.pDestNode;

        if (playerPointer->driverState.pLastDestNode->Next[1] && playerPointer->driverState.bRouteTaken) {
            playerPointer->driverState.bRouteTaken = FALSE;

            for (i = 0; i < MAX_AINODE_LINKS; i++)
                //              pPlayer->CarAI.routeRandom[i] = 32767;
                playerPointer->driverState.routeRandom[i] = rand() & 32767;
        }
    }
}

/********************************************************************************
 * CAI_UpdateAiParameters(PLAYER *pPlayer)
 *
 * Updates useful AI parameters
 ********************************************************************************/
int CAI_UpdateAiParameters(FrPlayer* playerPointer) {
    // Setup various data
    CAI_UpdateNodeData(playerPointer);

    // Calc. cars forward vector on XZ plane and zero Y component.
    playerPointer->driverState.forwardVec.v[X] = playerPointer->car.Body->Centre.WMatrix.m[LX];
    playerPointer->driverState.forwardVec.v[Y] = 0;
    playerPointer->driverState.forwardVec.v[Z] = playerPointer->car.Body->Centre.WMatrix.m[LZ];
    NormalizeVector(&playerPointer->driverState.forwardVec);

    // Find closest players
    CAI_FindClosestPlayer(playerPointer, &playerPointer->driverState.pNearestCarInFront,
                          &playerPointer->driverState.pNearestCarBehind,
                          &playerPointer->driverState.distNearestCarInFront,
                          &playerPointer->driverState.distNearestCarBehind);

    return TRUE;
}

/********************************************************************************
 * CAI_()
 ********************************************************************************/

/********************************************************************************
 * Render Ai Debug Info
 ********************************************************************************/
#ifdef __AI_DEBUG_INFO

#endif //__AI_DEBUG_INFO
