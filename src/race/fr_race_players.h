//-----------------------------------------------------------------------------
// File: fr_race_players.h
//
// Desc: Player handling code.
//
// Re-Volt (Generic) Copyright (c) Probe Entertainment 1998
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_RACE_PLAYERS_H
#define FR_RACE_PLAYERS_H

#include "platform/fr_platform_sdk_compat.h"
#include "platform/fr_platform_online_compat.h"
#include "nav/fr_nav_car_driver.h"
#include "object/fr_object_registry.h"
#include "vehicle/fr_vehicle_car.h"
#include "race/fr_race_replay.h"
#include "vehicle/fr_vehicle_controls.h"

//
// Defines and macros
//

typedef enum {
    PLAYER_NONE = 0,
    PLAYER_LOCAL,
    PLAYER_REMOTE,
    PLAYER_CPU,
    PLAYER_GHOST,
    PLAYER_REPLAY,
    PLAYER_FRONTEND,
    PLAYER_DISPLAY,
    PLAYER_CALCSTATS,

    PLAYER_NTYPES
} PLAYER_TYPE;

//
// #if defined(FR_DESKTOP)
// #define MAX_LOCAL_PLAYERS   1
// #elif defined(_N64)
// #define MAX_LOCAL_PLAYERS   4
// #elif defined(_PSX)
// #define MAX_LOCAL_PLAYERS   2
// #endif

//$TEMPORARY(mwetzel) - For now, I'm changing the number of local players
// from 4 to 1.  The only places that use this are currently in the UI.
#define MAX_LOCAL_PLAYERS 1 // was 4 previously

//$END_MODIFICATIONS

//
// Typedefs and structures
//

// PLAYER_XONLINE_INFO structure

#define MAX_USERNAME_ADDON_LENGTH 10 // for things like "Guest of " preceding XOnline username
struct PLAYER_XONLINE_INFO {
    enum {
        SIGNINERROR_DUPLICATE_USER = 1,
        SIGNINERROR_GUEST_HAS_NO_VALID_USER,
    };

    WCHAR wstrName[XONLINE_GAMERTAG_SIZE + MAX_USERNAME_ADDON_LENGTH]; // Displayable user name

    XONLINE_USER* pXOnlineUser;             // Ptr to online user info
    BOOL bIsGuestOfUser;                    // Actual user, or a guest?
    BYTE PassCode[XONLINE_PASSCODE_LENGTH]; // Pass code for logging on
    DWORD dwSignInError;
    BOOL bIsLoggedIn; // TRUE if actually logged in
};

// PLAYER structure

typedef struct PlayerStruct {
    long PickupType; // current pickup type;

    long Slot; // slot number
    PLAYER_TYPE type;
    struct PlayerStruct* prev;
    struct PlayerStruct* next;
    CTRL_TYPE controlType;       // If LOCAL player, selected control method
    CTRL_HANDLER controlHandler; // Function that handles hardware inputs (keyboard, joystick, etc).
    CON_HANDLER conhandler;      // Function that handles controller inputs
    CTRL controls;
    // CTRL                  oldcontrols;

    // long                  cartype;            // Car type player has selected and is using
    OBJECT* ownedObject; // Object that player controls (may not be a car!)

    FrCar car;           // car structure
    CAR_MODEL carmodels; // car models
    CAR_AI driverState;  // Car AI data

    long score;     // Bomb tag score or race position
    long lastscore; // Last frame race position
    long raceswon;  // Races/games won

    REAL PickupCycleDest;         // destination pickup type for the cycling
    REAL PickupCycleType;         // current pickup cycling type
    REAL PickupCycleSpeed;        // current pickup cycling speed
    long PickupNum;               // current pickup num;
    OBJECT* PickupTarget;         // target object for missiles etc
    REAL PickupTargetTime;        // time current target is selected
    long PickupTargetOn;          // player is targetting
    unsigned long RacePosition;   // Current race position
    unsigned long RaceFinishTime; // race finish time or 0
    unsigned long RaceFinishPos;  // race finish position
    unsigned long BombTagTimer;   // bomb tag timer

    long TrackDirType;  // last track dir icon
    REAL TrackDirCount; // track dir icon counter

    long DisplaySplitTime;  // last split time
    REAL DisplaySplitCount; // split time counter

    REAL DinkyTimer; //

    unsigned long AccelerateTimeStamp; // CountdownTimer stamp of first acc press for countdown boost

    char PlayerName[MAX_PLAYER_NAME];

    long Spectator; // player is a spectator
    long Ready;     // network game 'ready' flag
                    //
                    //    DPID            PlayerID;
    DWORD PlayerID;
    PLAYER_XONLINE_INFO XOnlineInfo;
    DWORD dwOnlineState;
    //$END_MODIFICATIONS
    //    DWORD           LastPing;
    DWORD CarPacketCount;

    long ValidRailCamNode; // Set to node number of valid rail camera or -1
    long LastValidRailCamNode;

    D3DTexture* pNameTexture; // Texture to hold the player's name

} FrPlayer;

typedef struct {
    unsigned long Time;
    FrPlayer* Player;
} FINISH_ENTRY;

//
// External global variables
//

extern FrPlayer Players[MAX_NUM_PLAYERS];
extern FrPlayer *PLR_PlayerHead, *PLR_PlayerTail;
// extern long       MyPlayerNum;
extern long NumPlayers, AllPlayersFinished;
extern FINISH_ENTRY FinishTable[];
extern FrPlayer* PLR_LocalPlayer;
//
// External function prototypes
//

extern void PLR_InitPlayers(void);
extern FrPlayer* PLR_CreatePlayer(PLAYER_TYPE Type, CTRL_TYPE CtrlType, CAR_TYPE CarType, FrVector3* Pos,
                                  FrMatrix3* Mat);
extern void PLR_KillPlayer(FrPlayer* Player);
extern void PLR_KillAllPlayers(void);
extern void PLR_SetPlayerType(FrPlayer* player, PLAYER_TYPE type);
extern FrPlayer* GetPlayerFromPlayerID(unsigned long id);
extern long PLR_CreateStartupPlayers();
extern void SetPlayerFinished(FrPlayer* player, unsigned long time);
extern void ResetAllPlayerHandlersToDefault();
extern void SetAllPlayerHandlersToDrop();

#endif // FR_RACE_PLAYERS_H
