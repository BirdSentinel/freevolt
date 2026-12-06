// should this file be named "InitGame" instead?
//-----------------------------------------------------------------------------
// File: fr_race_start_grid.h
//
// Desc:
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_RACE_START_GRID_H
#define FR_RACE_START_GRID_H

#include "system/fr_system_engine.h"
#include "vehicle/fr_vehicle_controls.h"
#include "race/fr_race_players.h"

////////////////////////////////////////////////////////////////
//
// Player initialisation structure
//
typedef struct {
    PLAYER_TYPE PlayerType; // Type of player (PLAYER_LOCAL etc...)
    long GridNum;           // Grid location  //$TODO(cprince): should we rename this to RaceStartIndex again?
    long SkinNum;           // Selected desktop car skin
    long CarType;           // Car choice
    long Spectator;         // Is spectator?
    unsigned long StartTime; // Time introduced to game
    CTRL_TYPE CtrlType;      // Control type
    DPID PlayerID;           // Direct play ID
    long Cheating;           // cheating in multiplayer
                             //    char            CarName[CAR_NAMELEN];       // car name for multiplayer
    //$BUG: we need to change all the code to use CarType instead of CarName eventually...
    //$END_REMOVAL
    char Name[MAX_PLAYER_NAME]; // Players name
} PLAYER_START_DATA;

typedef struct {
    long LocalPlayerNum;                           // The number of the local player in the start data
    long PlayerNum;                                // Number of players in game
                                                   //$TODO: should rename this to NumPlayers
    long LocalNum;                                 // !MT! Number of human players in game
    long GameType;                                 // Game type (for PC multiplayer)
    long Laps;                                     // Number of laps (for PC multiplayer)
    unsigned long Mirrored;                        // Mirrored track (for PC multiplayer)
    unsigned long Reversed;                        // Reversed track (for PC multiplayer)
    unsigned long Seed;                            // rand seed (for PC multiplayer)
    unsigned long AllowPickups;                    // pickups allowed (for PC multiplayer)
    char LevelDir[MAX_PATH];                       // Level directory name
    PLAYER_START_DATA PlayerData[MAX_NUM_PLAYERS]; // Starting players info
} START_DATA;

////////////////////////////////////////////////////////////////
//
// Externed function declarations
//
////////////////////////////////////////////////////////////////
extern bool AddPlayerToStartData(PLAYER_TYPE playerType, long grid, long carType, long spectator,
                                 unsigned long time, CTRL_TYPE ctrlType, DPID id, char* name);
extern void SetStartingPlayerData(long playerNum, PLAYER_TYPE playerType, long grid, long carType,
                                  long spectator, unsigned long time, CTRL_TYPE ctrlType, DPID id,
                                  char* name);

extern void InitStartData();
extern void InitStartingPlayers();
extern FrPlayer* InitOneStartingPlayer(PLAYER_START_DATA* startData);

extern void RandomizeStartingGrid();
extern void RandomizeCPUCarType();
extern void RandomizeSingleRaceCars(void);
extern long PickRandomCar(void);
extern long PickRandomTrack(void);

////////////////////////////////////////////////////////////////
//
// Global Variables
//
////////////////////////////////////////////////////////////////

extern START_DATA StartData, StartDataStorage, MultiStartData;

#endif // FR_RACE_START_GRID_H
