#include <stdexcept>
#include "vehicle/fr_vehicle_options.h"
#include "race/fr_race_boat.h"
#include "vehicle/fr_vehicle_skins.h"
// should this file be named "InitGame" instead?
//-----------------------------------------------------------------------------
// File: fr_race_start_grid.cpp
//
// Desc:
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#include "system/fr_system_engine.h"
#include "race/fr_race_start_grid.h"
#include "race/fr_race_championship.h"
#include "network/fr_network_session_compat.h"
#include "system/fr_system_globals.h"
#include "level/fr_level_loader.h"
#include "ui/fr_ui_title_screen.h"
#include "ui/fr_ui_credits.h"
// $BEGIN_TEMPORARY(jedl) - set initial position and orientation to where we were last time
#include "system/fr_system_settings.h"
// $END_TEMPORARY

START_DATA MultiStartData;

////////////////////////////////////////////////////////////////
//
// Prototypes
void InitStartData();
void InitStartingPlayers();
FrPlayer* InitOneStartingPlayer(PLAYER_START_DATA* startData);
void RandomizeStartingGrid();

////////////////////////////////////////////////////////////////
//
// InitStartData:
//
////////////////////////////////////////////////////////////////

void InitStartData() {
    StartData.LevelDir[0] = '\0';
    StartData.PlayerNum = 0;
    StartData.LocalPlayerNum = 0;
    StartData.LocalNum = 0;
}

////////////////////////////////////////////////////////////////
//
// AddPlayerToStartData:
//
////////////////////////////////////////////////////////////////

extern bool AddPlayerToStartData(PLAYER_TYPE playerType, long grid, long carType, long spectator,
                                 unsigned long time, CTRL_TYPE ctrlType, DPID id, char* name) {
    // not if full
    if (StartData.PlayerNum >= (StartData.GameType == GAMETYPE_CLOCKWORK ? MAX_NUM_PLAYERS : MAX_RACE_CARS))
        return FALSE;

    // Set the data
    SetStartingPlayerData(StartData.PlayerNum, playerType, grid, carType, spectator, time, ctrlType, id,
                          name);

    // Increase player count
    StartData.PlayerNum++;
    return TRUE;
}

////////////////////////////////////////////////////////////////
//
// SetStartingPlayerData:
//
////////////////////////////////////////////////////////////////
void SetStartingPlayerData(long playerNum, PLAYER_TYPE playerType, long grid, long carType, long spectator,
                           unsigned long time, CTRL_TYPE ctrlType, DPID id, char* name) {
    StartData.PlayerData[StartData.PlayerNum].PlayerType = playerType;
    StartData.PlayerData[StartData.PlayerNum].GridNum = grid;
    StartData.PlayerData[StartData.PlayerNum].CarType = carType;
    StartData.PlayerData[StartData.PlayerNum].SkinNum =
        playerType == PLAYER_LOCAL ? FrSelectedCarSkin(carType) : 0;
    StartData.PlayerData[StartData.PlayerNum].StartTime = time;
    StartData.PlayerData[StartData.PlayerNum].CtrlType = ctrlType;
    StartData.PlayerData[StartData.PlayerNum].Spectator = spectator;
    StartData.PlayerData[StartData.PlayerNum].PlayerID = id;
    strncpy(StartData.PlayerData[StartData.PlayerNum].Name, name, MAX_PLAYER_NAME);
    StartData.PlayerData[StartData.PlayerNum].Name[MAX_PLAYER_NAME - 1] = 0;

    if (playerType == PLAYER_LOCAL) {
        StartData.LocalNum++;
    }
}

////////////////////////////////////////////////////////////////
//
// InitStartingPlayers:
//
////////////////////////////////////////////////////////////////

////////////////////////////////////////////////////////////////
//
// InitOneStartingPlayer:
//
////////////////////////////////////////////////////////////////

////////////////////////////////////////////////////////////////
//
// Randomize starting grid
//
////////////////////////////////////////////////////////////////

void RandomizeStartingGrid() {
    int iPlayer, iGrid, playerGrid;
    int* gridsLeft;
    int nGridsLeft;

    // put local player at back, init remaining positions
    for (iPlayer = 0; iPlayer < StartData.LocalNum; iPlayer++) {
        StartData.PlayerData[iPlayer].GridNum = StartData.PlayerNum - iPlayer - 1;
    }

    nGridsLeft = StartData.PlayerNum - StartData.LocalNum;

    gridsLeft = (int*)malloc(sizeof(int) * nGridsLeft);
    if (gridsLeft == NULL)
        return;

    for (iGrid = 0; iGrid < nGridsLeft; iGrid++) {
        gridsLeft[iGrid] = iGrid;
    }

    // Choose a grid location for each player
    for (iPlayer = StartData.LocalNum; iPlayer < StartData.PlayerNum; iPlayer++) {

        // Get random grid slot
        playerGrid = rand() % nGridsLeft;
        StartData.PlayerData[iPlayer].GridNum = gridsLeft[playerGrid];

        // Shift grid slot list down
        for (iGrid = playerGrid; iGrid < nGridsLeft - 1; iGrid++) {
            gridsLeft[iGrid] = gridsLeft[iGrid + 1];
        }

        // Reduce number of available grid spaces
        nGridsLeft--;
    }

    free(gridsLeft);
}

////////////////////////////////////////////////////////////////
//
// RandomizeCPUCarType: select random cars for the CPU players
// with a max CARID of topCar (calculated from class of players
// car). If there are not  enough cars of same or lower class,
// select one randomly from the higher classes
//
////////////////////////////////////////////////////////////////

////////////////////////////////////////
// randomize CPU cars for single race //
////////////////////////////////////////

void RandomizeSingleRaceCars(void) {
    long carnum[RACE_CLASS_NTYPES];
    long picktable[RACE_CLASS_NTYPES];
    std::vector<std::vector<long>> classid(RACE_CLASS_NTYPES, std::vector<long>(NCarTypes));
    long carpicked[MAX_RACE_CARS];
    long i, j, k, numpicked, car;

    // init tables

    for (i = 0; i < RACE_CLASS_NTYPES; i++) {
        carnum[i] = 0;
        picktable[i] = 0;
    }

    // count car num for each class

    for (i = 0; i < NCarTypes; i++) {
        if (!FrCarOptionsFor(i).cpuSelectable || i == gTitleScreenVars.PlayerData[0].iCarNum ||
            !FrCarMatchesRaceKind(i))
            continue;

        if ((i == CARID_TROLLEY) || (i == CARID_KEY1) || (i == CARID_KEY2) || (i == CARID_KEY3) ||
            (i == CARID_KEY4) || (i == CARID_ROTOR) || (i == CARID_PANGA) || (i == CARID_UFO))
            continue;

        if (i == CARID_MYSTERY)
            continue;

        classid[CarInfo[i].Rating][carnum[CarInfo[i].Rating]++] = i;
    }

    // setup pick table

    j = StartData.PlayerNum - 1;

    for (i = CarInfo[gTitleScreenVars.PlayerData[0].iCarNum].Rating; i > -1; i--) {
        picktable[i] = carnum[i];

        j -= carnum[i];
        if (j <= 0) {
            picktable[i] += j;
            break;
        }
    }

    // loop thru each class

    numpicked = 0;

    for (i = 0; i < RACE_CLASS_NTYPES; i++) {

        // pick correct amount of cars for said class

        for (j = 0; j < picktable[i]; j++) {
            car = classid[i][rand() % carnum[i]];

            for (k = 0; k < numpicked; k++)
                if (car == carpicked[k])
                    break;

            if (k == numpicked)
                carpicked[numpicked++] = car;
            else
                j--;
        }
    }

    // any left to do?

    if (!numpicked) {
        // Every eligible CPU car may have been disabled by its author.
        StartData.PlayerNum = 1;
        return;
    }
    const long uniqueCars = numpicked;
    while (numpicked < StartData.PlayerNum - 1) {
        carpicked[numpicked] = carpicked[numpicked % uniqueCars];
        ++numpicked;
    }

    // set car ID's
    for (i = 1; i < StartData.PlayerNum; i++) {
        StartData.PlayerData[i].CarType = carpicked[i - 1];
        strncpy(StartData.PlayerData[i].Name, CarInfo[StartData.PlayerData[i].CarType].Name, MAX_PLAYER_NAME);
        StartData.PlayerData[i].Name[MAX_PLAYER_NAME - 1] = '\0';
    }
}

/////////////////////////
// return a random car //
/////////////////////////

long PickRandomCar(void) {
    std::vector<long> cars;
    for (long i=0; i<NCarTypes; ++i) if (CarInfo[i].Selectable && FrCarMatchesRaceKind(i)) cars.push_back(i);
    if (cars.empty()) throw std::runtime_error("No selectable cars installed");
    return cars[rand() % cars.size()];
}
///////////////////////////
// return a random track //
///////////////////////////

long PickRandomTrack(void) {
    long i, count;

    // count available tracks

    count = 0;

    for (i = 0; i < LEVEL_NSHIPPED_LEVELS; i++) {
        if (IsLevelSelectable(i) && IsLevelAvailable(i)) {
            count++;
        }
    }

    // pick random track

    count = (rand() % count) + 1;
    i = -1;

    while (count) {
        i++;

        if (IsLevelSelectable(i) && IsLevelAvailable(i)) {
            count--;
        }
    }

    // return track

    return i;
}

void FrTestCPUCarSelection() {
    const START_DATA savedStart = StartData;
    const long savedCar = gTitleScreenVars.PlayerData[0].iCarNum;
    const auto savedCup = CupTable;
    std::vector<long> flags;
    for (long i = 0; i < NCarTypes; ++i) {
        flags.push_back(FrCarOptionsFor(i).cpuSelectable);
        FrCarOptionsFor(i).cpuSelectable = 0;
    }
    gTitleScreenVars.PlayerData[0].iCarNum = CARID_AMW;
    FrCarOptionsFor(CARID_RC).cpuSelectable = 1;
    StartData.PlayerNum = DEFAULT_RACE_CARS;
    RandomizeSingleRaceCars();
    long valid = StartData.PlayerNum == DEFAULT_RACE_CARS;
    for (long i = 1; i < StartData.PlayerNum; ++i)
        valid = valid && StartData.PlayerData[i].CarType == CARID_RC;
    InitCupTable();
    for (long i = 1; i < DEFAULT_RACE_CARS; ++i)
        valid = valid && CupTable.Player[i].CarType == CARID_RC;
    FrCarOptionsFor(CARID_RC).cpuSelectable = 0;
    StartData.PlayerNum = DEFAULT_RACE_CARS;
    RandomizeSingleRaceCars();
    valid = valid && StartData.PlayerNum == 1;
    for (long i = 0; i < NCarTypes; ++i)
        FrCarOptionsFor(i).cpuSelectable = flags[i];
    // Every rating: exhaust distinct eligible types before repeating, including
    // the human's choice; special stock vehicles must never enter this pool.
    for (long playerCar = 0; playerCar < NCarTypes; ++playerCar) {
        if (!FrRaceBotEligible(playerCar)) continue;
        std::vector<long> used{playerCar};
        for (long slot = 1; slot < MAX_RACE_CARS; ++slot) {
            long bot = FrPickRaceBot(FR_BOT_RATING_PLAYER, playerCar, used.data(),long(used.size()));
            valid = valid && FrRaceBotEligible(bot) && CarInfo[bot].Rating == CarInfo[playerCar].Rating;
            long selectedCount = 0;
            for (long old : used) selectedCount += old == bot;
            for (long candidate = 0; candidate < NCarTypes; ++candidate) {
                if (!FrRaceBotEligible(candidate) || CarInfo[candidate].Rating != CarInfo[playerCar].Rating) continue;
                long count = 0;
                for (long old : used) count += old == candidate;
                valid = valid && selectedCount <= count;
            }
            used.push_back(bot);
        }
    }
    valid = valid && !FrRaceBotEligible(CARID_KEY1) && !FrRaceBotEligible(CARID_TROLLEY);
    StartData = savedStart;
    CupTable = savedCup;
    gTitleScreenVars.PlayerData[0].iCarNum = savedCar;
    if (!valid)
        DumpMessage("CPU car test", "CPU eligibility, rating or unique-first selection failed");
    fprintf(stderr, "PASS CPUSelectable: single race, championship, scarce and empty opponent pool\n");
}
