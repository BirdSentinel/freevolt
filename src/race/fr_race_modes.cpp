
#include "system/fr_system_engine_headers.h"
#include "ui/fr_ui_title_screen.h"
#include "race/fr_race_replay.h"
#include "race/fr_race_loop.h"
#include "race/fr_race_split_screen.h"
void InitGameSingle(void);
void InitGameTrial(void) {

    // Set camera to follow local player's car
    FrStartDrivingCamera(CAM_MainCamera, PLR_LocalPlayer->ownedObject);

    // Run the game loop for a while to put the cars on the floor
    SetAllPlayerHandlersToDrop();

    GameSettings.AllowPickups = FALSE;
    AllPlayersReady = TRUE;
    GHO_GhostAllowed = TRUE;
    ReplayMode = FALSE;
    ReachedEndOfReplay = FALSE;
    RPL_RecordReplay = FALSE;
    // RPL_InitReplayBuffer();
    // InitCountDown();
    // InitCountDownNone();
    InitCountDownDelta(COUNTDOWN_START - 1);
    ResetAllPlayerHandlersToDefault();
}

void InitGamePractice(void) {
    if (GameSettings.GameType == GAMETYPE_TRAINING && FrSplitStuntActive()) {
        // Multiplayer arenas use the same start sequence as a race.
        GameSettings.PlayMode = MODE_ARCADE;
        GameSettings.AllowPickups = FALSE;
        InitGameSingle();
        return;
    }
    // Set camera to follow local player's car
    FrStartDrivingCamera(CAM_MainCamera, PLR_LocalPlayer->ownedObject);

    // Run the game loop for a while to put the cars on the floor
    SetAllPlayerHandlersToDrop();

    // Force Arcade mode in practise (for Stunt Arena so the loop and halp pipe work)
    GameSettings.PlayMode = MODE_ARCADE;

    GameSettings.AllowPickups = FALSE;
    AllPlayersReady = TRUE;
    GHO_GhostAllowed = FALSE;
    ReplayMode = FALSE;
    ReachedEndOfReplay = FALSE;
    RPL_RecordReplay = FALSE;
    // RPL_InitReplayBuffer();
    // InitCountDown();
    // InitCountDownNone();
    InitCountDownDelta(COUNTDOWN_START - 1);
    ResetAllPlayerHandlersToDefault();
}

void InitGameTestDrive(void) {
    // Set camera to follow local player's car
    FrStartDrivingCamera(CAM_MainCamera, PLR_LocalPlayer->ownedObject);

    // Run the game loop for a while to put the cars on the floor
    SetAllPlayerHandlersToDrop();

    GameSettings.AllowPickups = TRUE;
    AllPlayersReady = TRUE;
    GHO_GhostAllowed = FALSE;
    ReplayMode = FALSE;
    ReachedEndOfReplay = FALSE;
    RPL_RecordReplay = FALSE;
    InitCountDownDelta(COUNTDOWN_START - 1);
    ResetAllPlayerHandlersToDefault();
}

void InitGameSingle(void) {

    // Set camera to follow local player's car
    SetCameraSweep(CAM_MainCamera, PLR_LocalPlayer->ownedObject, 0);

    // Run the game loop for a while to put the cars on the floor
    SetAllPlayerHandlersToDrop();

    AllPlayersReady = TRUE;
    GHO_GhostAllowed = FALSE;
    ReachedEndOfReplay = FALSE;
    RPL_InitReplayBuffer();
    ReplayMode = FALSE;
    InitCountDown();
}

unsigned long GAME_GAUGE = 0;
unsigned long GetMemChecksum(long* mem, long bytes) {
    long crc, bits, i, flag;
    long* pos;

    // calc crc

    bytes >>= 2;

    crc = 0xffffffff;
    pos = mem;
    for (; bytes; bytes--, pos++) {
        bits = *pos;
        for (i = 32; i; i--) {
            flag = crc & 0x80000000;
            crc = (crc << 1) | (bits & 1);
            bits >>= 1;

            if (flag) {
                crc ^= 0x04c11db7; // polynomial
            }
        }
    }

    crc ^= 0xffffffff;

    // return crc

    return crc;
}

unsigned long GetStreamChecksum(FILE* fp, bool appendedChecksum, bool binaryMode) {
    long crc, filesize;
    long* data;
    fpos_t fPos;

    // start from beginning of file (and remember position to reset at end)

    fgetpos(fp, &fPos);
    rewind(fp);

    // read data

    fseek(fp, 0, SEEK_END);
    filesize = ftell(fp);
    fseek(fp, 0, SEEK_SET);

    // if the file has a checksum appended, don't include it in the calculation

    if (appendedChecksum) {
        if (binaryMode) {
            filesize -= sizeof(unsigned long);
        } else {
            filesize -= 8;
        }
    }

    data = (long*)malloc(filesize);
    if (!data) {
        return 0;
    }

    fread(data, filesize, 1, fp);

    // calc crc

    crc = GetMemChecksum(data, filesize);

    // free mem

    free(data);

    fsetpos(fp, &fPos);

    // return checksum

    return crc;
}

// The platform-owned unload/load boundary from GoToNextChampionshipRace.
// Cup rules and data remain those of the original competition.cpp.
long FrAdvanceCup() {
    if (CupTable.QualifyFlag == CUP_QUALIFY_YES)
        ++CupTable.RaceNum;
    else if (CupTable.QualifyFlag == CUP_QUALIFY_TRIESLEFT && CupTable.TriesLeft > 0)
        --CupTable.TriesLeft;
    else
        return FALSE;
    if (CupTable.RaceNum == CupData[CupTable.CupType].NRaces) {
        CupTable.CupCompleted = TRUE;
        g_bShowWinLoseSequence = TRUE;
        for (int i = 0; i < 3; ++i)
            CupTable.WinLoseCarType[i] = CupTable.PlayerOrder[i].CarType;
        CupTable.WinLoseCarType[3] = CupTable.Player[0].CarType;
        if (CupTable.LocalPlayerPos == 1)
            SetCupCompleted(CupTable.CupType);
        void FrSaveProgress();
        FrSaveProgress();
        return FALSE;
    }
    InitOneCupLevel();
    return TRUE;
}
