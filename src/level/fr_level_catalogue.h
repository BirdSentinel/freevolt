#include "system/fr_system_content.h"
//-----------------------------------------------------------------------------
// File: fr_level_catalogue.h
//
// Desc:
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_LEVEL_CATALOGUE_H
#define FR_LEVEL_CATALOGUE_H

#include "system/fr_system_engine.h"
#include "race/fr_race_championship.h"

#define MAX_LEVELS 256
// #define MAX_LEVEL_DIR_NAME 16
#define MAX_LEVEL_NAME 64
#define MAX_ENV_NAME 64
#define MAX_MP3_NAME 64

#define FILENAME_MAKE_BODY 1
#define FILENAME_GAME_SETTINGS 2

////////////////////////////////////////////////////////////////
//
// Enumeration for default levels that come with the game
//
////////////////////////////////////////////////////////////////
typedef enum DefaultLevelEnum {
    LEVEL_NEIGHBOURHOOD1,
    LEVEL_SUPERMARKET2,
    LEVEL_MUSEUM2,
    LEVEL_GARDEN1,
    LEVEL_TOYWORLD1,
    LEVEL_GHOSTTOWN1,
    LEVEL_TOYWORLD2,
    LEVEL_NEIGHBOURHOOD2,
    LEVEL_CRUISE1,
    LEVEL_MUSEUM1,
    LEVEL_SUPERMARKET1,
    LEVEL_GHOSTTOWN2,
    LEVEL_CRUISE2,

    LEVEL_NCUP_LEVELS,

    LEVEL_FRONTEND = LEVEL_NCUP_LEVELS,
    LEVEL_INTRO,

    LEVEL_STUNT_ARENA,

    LEVEL_NEIGHBOURHOOD_BATTLE,
    LEVEL_GARDEN_BATTLE,
    LEVEL_MARKET_BATTLE,
    LEVEL_MUSEUM_BATTLE,

    // Append Dreamcast content to preserve all existing PC IDs and progress files.
    LEVEL_ROOFTOPS,

    LEVEL_NSHIPPED_LEVELS
} DEFAULT_LEVEL;
extern long FrDreamcastCup;
bool FrIsProgressTrack(long level);
void FrApplyDreamcastCup();
////////////////////////////////////////////////////////////////
//
// Track type - battle or race
//
////////////////////////////////////////////////////////////////

typedef enum TrackTypeEnum {
    TRACK_TYPE_NONE = -1,
    TRACK_TYPE_RACE = 0,
    TRACK_TYPE_BATTLE,
    TRACK_TYPE_TRAINING,
    TRACK_TYPE_USER,
    TRACK_TYPE_FRONTEND,
    TRACK_TYPE_BOAT, // Boat Racing track (.inf "GAMETYPE 5")

    TRACK_NTYPES
} TRACK_TYPE;

////////////////////////////////////////////////////////////////
//
// Level information (Accessibility etc) for shipped levels
// (user levels are always available)
//
////////////////////////////////////////////////////////////////

#define LEVEL_SELECTABLE 1
#define LEVEL_AVAILABLE 2
#define LEVEL_MIRROR_AVAILABLE 4
#define LEVEL_REVERSE_AVAILABLE 8
#define LEVEL_MIRROR_REVERSE_AVAILABLE 16

//$MD: added
#define LEVEL_ONLINEONLY 32

//----------------------------------
// #ifdef _N64 // N64 Macros
//----------------------------------

// #define IsLevelSelectable(_iLevel)                (GetLevelInfo((_iLevel))->ObtainFlags & LEVEL_SELECTABLE)
// #define IsLevelAvailable(_iLevel)             (GetLevelInfo((_iLevel))->ObtainFlags & LEVEL_AVAILABLE)
// #define IsLevelReverseAvailable(_iLevel)      (GetLevelInfo((_iLevel))->ObtainFlags &
// LEVEL_REVERSE_AVAILABLE) #define IsLevelMirrorAvailable(_iLevel) (GetLevelInfo((_iLevel))->ObtainFlags &
// LEVEL_MIRROR_AVAILABLE) #define IsLevelMirrorReverseAvailable(_iLevel)
// (GetLevelInfo((_iLevel))->ObtainFlags & LEVEL_MIRROR_REVERSE_AVAILABLE)

// extern bool IsLevelTypeAvailable(int iLevel, bool mirror, bool reverse);

// #define SetLevelAvailable(_iLevel)                (GetLevelInfo((_iLevel))->ObtainFlags |= LEVEL_AVAILABLE)
// #define SetLevelReverseAvailable(_iLevel)     (GetLevelInfo((_iLevel))->ObtainFlags |=
// LEVEL_REVERSE_AVAILABLE) #define SetLevelMirrorAvailable(_iLevel) (GetLevelInfo((_iLevel))->ObtainFlags |=
// LEVEL_MIRROR_AVAILABLE) #define SetLevelMirrorReverseAvailable(_iLevel)
// (GetLevelInfo((_iLevel))->ObtainFlags |= LEVEL_MIRROR_REVERSE_AVAILABLE) #define
// SetLevelBoltObtained(_iLevel)         (GetLevelInfo((_iLevel))->ObtainFlags |= LEVEL_BOLT_OBTAINED)

// #define SetLevelUnavailable(_iLevel)          (GetLevelInfo((_iLevel))->ObtainFlags &= ~(LEVEL_AVAILABLE |
// LEVEL_REVERSE_AVAILABLE | LEVEL_MIRROR_AVAILABLE | LEVEL_MIRROR_REVERSE_AVAILABLE))

//----------------------------------
// #else  // PC
//----------------------------------

extern bool IsLevelSelectable(int iLevel);
extern bool IsLevelAvailable(int iLevel);
extern bool IsLevelReverseAvailable(int iLevel);
extern bool IsLevelMirrorAvailable(int iLevel);
extern bool IsLevelMirrorReverseAvailable(int iLevel);

extern bool IsLevelTypeAvailable(int iLevel, bool mirror, bool reverse);

extern void SetLevelSelectable(int iLevel);
extern void SetLevelUnselectable(int iLevel);
extern void SetLevelAvailable(int iLevel);
extern void SetLevelReverseAvailable(int iLevel);
extern void SetLevelMirrorAvailable(int iLevel);
extern void SetLevelMirrorReverseAvailable(int iLevel);

extern void SetLevelUnavailable(int iLevel);

// #endif
//----------------------------------

////////////////////////
// Level secret info //
////////////////////////

typedef struct {
    unsigned long Checksum;
    long LevelFlag[LEVEL_NCUP_LEVELS];
} LEVEL_SECRETS;

#define LEVEL_SECRET_BEAT_TIMETRIAL 1
#define LEVEL_SECRET_BEAT_TIMETRIAL_REVERSE 2
#define LEVEL_SECRET_BEAT_TIMETRIAL_MIRROR 4
#define LEVEL_SECRET_FOUND_PRACTISE_STARS 8
#define LEVEL_SECRET_WON_SINGLE_RACE 16
#define LEVEL_SECRET_CUP_COMPLETED 32

extern long& FrLevelSecretFlags(long level);
#define IsSecretBeatTimeTrial(lev) (FrLevelSecretFlags(lev) & LEVEL_SECRET_BEAT_TIMETRIAL)
#define IsSecretBeatTimeTrialReverse(lev) (FrLevelSecretFlags(lev) & LEVEL_SECRET_BEAT_TIMETRIAL_REVERSE)
#define IsSecretBeatTimeTrialMirror(lev) (FrLevelSecretFlags(lev) & LEVEL_SECRET_BEAT_TIMETRIAL_MIRROR)
#define IsSecretFoundPractiseStars(lev) (FrLevelSecretFlags(lev) & LEVEL_SECRET_FOUND_PRACTISE_STARS)
#define IsSecretWonSingleRace(lev) (FrLevelSecretFlags(lev) & LEVEL_SECRET_WON_SINGLE_RACE)
#define IsSecretCupCompleted(lev) (FrLevelSecretFlags(lev) & LEVEL_SECRET_CUP_COMPLETED)

#define SetSecretBeatTimeTrial(lev) (FrStockContentComplete ? (FrLevelSecretFlags(lev) |= LEVEL_SECRET_BEAT_TIMETRIAL) : 0)
#define SetSecretBeatTimeTrialReverse(lev) (FrStockContentComplete ? (FrLevelSecretFlags(lev) |= LEVEL_SECRET_BEAT_TIMETRIAL_REVERSE) : 0)
#define SetSecretBeatTimeTrialMirror(lev) (FrStockContentComplete ? (FrLevelSecretFlags(lev) |= LEVEL_SECRET_BEAT_TIMETRIAL_MIRROR) : 0)
#define SetSecretFoundPractiseStars(lev) (FrStockContentComplete ? (FrLevelSecretFlags(lev) |= LEVEL_SECRET_FOUND_PRACTISE_STARS) : 0)
#define SetSecretWonSingleRace(lev) (FrStockContentComplete ? (FrLevelSecretFlags(lev) |= LEVEL_SECRET_WON_SINGLE_RACE) : 0)
#define SetSecretCupCompleted(lev) (FrStockContentComplete ? (FrLevelSecretFlags(lev) |= LEVEL_SECRET_CUP_COMPLETED) : 0)

////////////////////////////
// star found list struct //
////////////////////////////

#define MAX_STAR_LIST 64

typedef struct {
    unsigned long Checksum;
    long NumFound, NumTotal;
    char ID[MAX_STAR_LIST];
} STAR_LIST;

////////////////////////////////////////////////////////////////
//
// Level info data structures
//
////////////////////////////////////////////////////////////////
typedef struct LevelInfoStruct {

    // $MD: Directory and name info added
    char szName[MAX_LEVEL_INF_NAME];
    char szDir[MAX_PATH];

    WCHAR strName[MAX_LEVEL_NAME];

    // Track length in metres
    REAL Length;

    // Generic level information
    long ObtainFlags;
    RACE_CLASS LevelClass;
    TRACK_TYPE TrackType;

    // challenge times
    long ChallengeTimeNormal;
    long ChallengeTimeReversed;

} LEVELINFO;

typedef struct CurrentLevelInfoStruct {

    // Names
    char szName[MAX_LEVEL_INF_NAME];
    char szDir[MAX_PATH];

    WCHAR strName[MAX_LEVEL_NAME];

    // Level starting positions and start grid type
    FrVector3 NormalStartPos, ReverseStartPos;
    float NormalStartRot, ReverseStartRot;
    long NormalStartGrid, ReverseStartGrid;

    // Render settings
    char EnvStill[MAX_ENV_NAME];
    char EnvRoll[MAX_ENV_NAME];
    char Mp3[MAX_MP3_NAME];
    float FarClip;
    float FogStart;
    long FogColor;
    float VertFogStart;
    float VertFogEnd;
    long WorldRGBper;
    long ModelRGBper;
    long InstanceRGBper;
    long MirrorType;
    REAL MirrorMix;
    REAL MirrorIntensity;
    REAL MirrorDist;
    long RedbookStartTrack;
    long RedbookEndTrack;
    REAL RockX;
    REAL RockZ;
    REAL RockTimeX;
    REAL RockTimeZ;

} CURRENT_LEVELINFO;

////////////////////////////////////////////////////////////////
//
// Global function prototypes
//

extern LEVELINFO* GetLevelInfo(int levelNum);
extern long GetLevelNum(char* dir);
// $MD: removed extern void InitDefaultLevels();

extern void FindUserLevels(void);
extern void FreeUserLevels(void);
extern char* GetLevelFilename(char* filename, long flag);
extern char* GetAnyLevelFilename(long iLevel, long reversed, char* filename, long flag);
extern char* GetGhostFilename(long level, long reversed, long mirrored, char* ext);
extern void LoadCurrentLevelInfo(char* szName, char* szDir, long reversed = 0);
extern bool DoesLevelReverseExist(long levelNum);
extern bool DoesLevelExist(long levelNum);

////////////////////////////////////////////////////////////////
//
// Global variables
//

extern LEVEL_SECRETS LevelSecrets;
extern STAR_LIST StarList;
extern CURRENT_LEVELINFO CurrentLevelInfo;
extern LEVELINFO DefaultLevelInfo[LEVEL_NSHIPPED_LEVELS];

extern LEVELINFO* UserLevelInfo;

#endif // FR_LEVEL_CATALOGUE_H
