//-----------------------------------------------------------------------------
// File: fr_system_timing.cpp
//
// Desc:
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#include "system/fr_system_engine.h"
#include "system/fr_system_timing.h"
#include "vehicle/fr_vehicle_controls.h"
#include "object/fr_object_registry.h"
#include "race/fr_race_players.h"
#include "nav/fr_nav_zones.h"
#include "system/fr_system_settings.h"
#include "camera/fr_camera_camera.h"
#include "input/fr_input_device.h"
#include "system/fr_system_profiler.h"
#include "physics/fr_physics_collision.h"
#include "render/fr_render_particles.h"
#include "physics/fr_physics_rigid_body.h"
#include "physics/fr_physics_wheel.h"
#include "vehicle/fr_vehicle_car.h"
#include "math/fr_math_geometry.h"
#include "system/fr_system_globals.h"
#include "input/fr_input_dispatch.h"
#include "object/fr_object_triggers.h"
#include "race/fr_race_ghost.h"
#include "render/fr_render_hud.h"
#include "system/fr_system_timing.h"
#include "nav/fr_nav_progress_nodes.h"
#include "ui/fr_ui_menu.h"
#include "ui/fr_ui_menu_text.h"
#include "ui/fr_ui_title_screen.h"
#include "sound/fr_sound_effect_engine.h"

// #define GAZZA_TEACH_CAR_HANDLING

#define SFX_PRIORITY_COUNTDOWN 2

// globals

unsigned long TimerLast, RealTimerDiff, TotalRaceTime, TotalRaceStartTime, CountdownEndTime;
long RaceStartModifier = 0;
REAL TimerSlowDownPercentage = ZERO;
extern unsigned long OverlapTime;

extern unsigned long TimerCurrent;

extern long RecordLapFlag[MAX_RECORD_TIMES];
extern long RecordRaceFlag[MAX_RECORD_TIMES];

////////////////////////////////////////////////////////////////
//
// init track records array
//
////////////////////////////////////////////////////////////////

/////////////////////
// update TimeStep //
/////////////////////

/////////////////////
// update TimeStep //
/////////////////////

//////////////////////////
// return current timer //
//////////////////////////

unsigned long CurrentTimer(void) {
    return TimerCurrent;
}

////////////////////////////////////////////////////////////////
// InitCountDown:
////////////////////////////////////////////////////////////////

void InitCountDown() {
    CountdownTime = COUNTDOWN_START;
    TimerCurrent = CurrentTimer();
    CountdownEndTime = TimerCurrent + MS2TIME(COUNTDOWN_START);
    TotalRaceStartTime = TimerCurrent;
    TotalRaceTime = TotalRacePhysicsTime = OverlapTime = 0;
    TimerSlowDownPercentage = 0;
    TimeStep = Real(0);
}

// set timers with an additional time already elapsed in milliseconds
void InitCountDownDelta(unsigned long deltaTime) {
    if (deltaTime < COUNTDOWN_START) {
        CountdownTime = COUNTDOWN_START - deltaTime;
    } else {
        CountdownTime = 0;
    }
    TimerCurrent = CurrentTimer();
    CountdownEndTime = TimerCurrent + MS2TIME(CountdownTime);
    TotalRaceStartTime = TimerCurrent - MS2TIME(deltaTime);
    TotalRaceTime = TotalRacePhysicsTime = deltaTime;
    TimerSlowDownPercentage = 0;
    OverlapTime = 0;
    TimeStep = Real(0);
}

// set timers with no countdown

////////////////////////
// update race timers //
////////////////////////

void UpdateRaceTimers(void) {
    unsigned long time, countdown, lastcountdowntime, timedelta;
    FrCar* car;
    FrPlayer* player;
    LEVELINFO* levinfo;
    long newlap, wasprelap;
    bool unlock;

    // waiting for players?
    if (!AllPlayersReady) {
        return;
    }
    // get current timer

    time = TimerCurrent;

    // Offline split-screen Battle Tag shares the network game type, but its
    // clocks must freeze on pause. Only a live online session keeps ticking.

    // counting down?

    if (CountdownTime) {
        if (GameSettings.Paws && !fr_online::active()) {
            CountdownEndTime += RealTimerDiff;
        }

        countdown = CountdownEndTime - time;
        lastcountdowntime = CountdownTime;
        CountdownTime = TIME2MS(countdown);
        if (!CountdownTime)
            CountdownTime = 1;

        if (IsMultiPlayer() || GameSettings.GameType == GAMETYPE_TRIAL) {
            TotalRacePhysicsTime = 0;
        }

        if (CountdownTime < 3500 && (lastcountdowntime / 1000) > (CountdownTime / 1000)) {
#ifdef OLD_AUDIO
            PlaySfx(SFX_COUNTDOWN, SFX_MAX_VOL, SFX_CENTRE_PAN, 22050, SFX_PRIORITY_COUNTDOWN);
#else  // OLD_AUDIO
            g_SoundEngine.Play2DSound(EFFECT_Countdown, FALSE);
#endif // OLD_AUDIO
        }

        // countdown end?

        if (countdown & 0x80000000) {
            TotalRaceStartTime = time + countdown;
            if (IsMultiPlayer() || GameSettings.GameType == GAMETYPE_TRIAL) {
                TotalRacePhysicsTime = TIME2MS(0 - countdown);
            }
            CountdownTime = 0;

#ifdef OLD_AUDIO
            PlaySfx(SFX_COUNTDOWN, SFX_MAX_VOL, SFX_CENTRE_PAN, 31000, SFX_PRIORITY_COUNTDOWN);
            PlaySfx(SFX_COUNTDOWN, SFX_MAX_VOL, SFX_CENTRE_PAN, 37000, SFX_PRIORITY_COUNTDOWN);
#else  // OLD_AUDIO
            g_SoundEngine.Play2DSound(EFFECT_Countdown, FALSE, NULL, 31000);
            g_SoundEngine.Play2DSound(EFFECT_Countdown, FALSE, NULL, 37000);
#endif // OLD_AUDIO

            // start lap now if car started over finish line (bad mapping!)

            if (!PLR_LocalPlayer->driverState.PreLap) {
                if (Version == VERSION_DEV && GameSettings.GameType != GAMETYPE_REPLAY)
                    DumpMessage(NULL, "Car started over finish line!");

                for (player = PLR_PlayerHead; player; player = player->next) {
                    player->car.CurrentLapStartTime = TotalRaceStartTime;
                }
            }

            // reset player handlers

            ResetAllPlayerHandlersToDefault();
        }

        // update finish dists

        for (player = PLR_PlayerHead; player; player = player->next) {
            UpdateCarAiZone(player);
            UpdateCarFinishDist(player, NULL);
        }

        return;
    }

    // update race time

    if (GameSettings.Paws && !fr_online::active()) {
        TotalRaceStartTime += RealTimerDiff; // Modifier for game paused
    } else {
        TotalRaceStartTime += RaceStartModifier; // Modifier for time slow-down
    }

    TotalRaceTime = TIME2MS(time - TotalRaceStartTime);

    // loop thru cars

    for (player = PLR_PlayerHead; player; player = player->next) {
        car = &player->car;

        switch (player->type) {

                //////////////////////////////////////////////////////////////////////////////////////////////////
                // LOCAL
                //////////////////////////////////////////////////////////////////////////////////////////////////

            case PLAYER_LOCAL:

                // modify lap start time?

                if (GameSettings.Paws && !fr_online::active()) {
                    car->CurrentLapStartTime += RealTimerDiff;
                } else {
                    car->CurrentLapStartTime += RaceStartModifier; // Modify start time if time is slowed down
                }

                // zero lap + physics time if prelap

                wasprelap = FALSE;

                if (player->driverState.PreLap) {
                    wasprelap = TRUE;
                    car->CurrentLapStartTime = time;

                    if (GameSettings.GameType == GAMETYPE_TRIAL) {
                        TotalRacePhysicsTime = 0;
                    }
                }

                // update zone / lap pos

                UpdateCarAiZone(player);
                newlap = UpdateCarFinishDist(player, &timedelta);

                // adjust lap + physics start time with 'crossed line' time delta if was prelap - this happens
                // only once!

                if (wasprelap) {
                    car->CurrentLapStartTime -= MS2TIME(timedelta);
                    if (GameSettings.GameType == GAMETYPE_TRIAL) {
                        TotalRacePhysicsTime = timedelta;
                    }
                }

                // get current lap time

                car->CurrentLapTime = TIME2MS(time - car->CurrentLapStartTime);

                // new lap?

                if (newlap) {

                    // yep, deduct 'crossed line' time delta from lap + physics time

                    car->CurrentLapTime -= timedelta;
                    if (GameSettings.GameType == GAMETYPE_TRIAL) {
                        TotalRacePhysicsTime -= timedelta;
                    }

                    // trigger end split time

                    TriggerSplit(player, 0, -1, NULL); //&LookVec);

                    // update misc lap info

                    car->Laps++;
                    car->NextSplit = 0;
                    car->NextTrackDir = 0;

                    car->LastLapTime = car->CurrentLapTime;
                    car->CurrentLapTime = 0;
                    car->CurrentLapStartTime = time - MS2TIME(timedelta);

                    // Store times in ghosts data info

                    EndGhostData(&Players[0]);

                    // best lap?

                    if (car->LastLapTime < car->BestLapTime)
                        car->BestLapTime = car->LastLapTime;

                    if (car->AllowedBestTime && GameSettings.GameType == GAMETYPE_TRIAL) {
                        CheckForBestLap(car);
                    }

                    // reinitalise the ghost car
                    InitGhostData(&Players[0]);
                    InitBestGhostData();

                    // reset physics start times using 'crossed line' time delta

                    if (GameSettings.GameType == GAMETYPE_TRIAL) {
                        TotalRacePhysicsTime = timedelta;
                    }

                    // end of race?

                    if (GameSettings.GameType != GAMETYPE_TRIAL &&
                        GameSettings.GameType != GAMETYPE_TESTDRIVE && GameSettings.GameType != GAMETYPE_PRACTICE &&
                        car->Laps == GameSettings.NumberOfLaps) {
                        SetPlayerFinished(player, TotalRaceTime);
                        if (IsMultiPlayer()) {
                            SendRaceFinishTime();
                        }

                        car->LastRaceTime = TotalRaceTime;

                        if (car->LastRaceTime < car->BestRaceTime)
                            car->BestRaceTime = car->LastRaceTime;

                        if (car->AllowedBestTime && GameSettings.GameType == GAMETYPE_TRIAL) {
                            CheckForBestRace(car);
                        }

                        // Bring up end game menu
                        // g_pMenuHeader->ClearMenuHeader();
                        // g_pMenuHeader->SetNextMenu( &Menu_InGame);
                        // char buf1[32], buf2[32];
                        // sprintf(buf1, "%d%s: %s: ", i + 1, i < 3 ? PosText[i] : "th", player->PlayerName);
                        // sprintf(buf2, "%02d:%02d:%03d", MINUTES(time), SECONDS(time), THOUSANDTHS(time));

                        SetConsoleMessage(TEXT_TABLE(TEXT_PRESS_START_TO_CONTINUE), NULL, MENU_COLOR_ORANGE,
                                          MENU_COLOR_WHITE, 10, CONSOLE_MESSAGE_FOREVER);

                        // set secret flag?
                        if (player == &Players[0] && GameSettings.GameType == GAMETYPE_SINGLE &&
                            !player->RaceFinishPos && FrIsProgressTrack(GameSettings.Level)) {
                            levinfo = GetLevelInfo(GameSettings.Level);
                            unlock = IsCupWonSingleRaces(levinfo->LevelClass);

                            {
                                SetSecretWonSingleRace(GameSettings.Level);
                            }
                            if (!unlock && IsCupWonSingleRaces(levinfo->LevelClass))
                                InitialMenuMessage = MENU_MESSAGE_NEWCARS;
                        }
                    }
                }

                break;

                //////////////////////////////////////////////////////////////////////////////////////////////////
                // CPU / REMOTE
                //////////////////////////////////////////////////////////////////////////////////////////////////

            case PLAYER_REMOTE:
            case PLAYER_CPU:

                // modify lap start time?

                if (GameSettings.Paws && !fr_online::active()) {
                    car->CurrentLapStartTime += RealTimerDiff;
                } else {
                    car->CurrentLapStartTime += RaceStartModifier; // Modify start time if time is slowed down
                }

                // zero lap time if prelap

                wasprelap = FALSE;

                if (player->driverState.PreLap) {
                    wasprelap = TRUE;
                    car->CurrentLapStartTime = time;
                }

                // update zone / lap pos

                UpdateCarAiZone(player);
                newlap = UpdateCarFinishDist(player, &timedelta);

                // adjust lap start time with 'crossed line' time delta if was prelap - this happens only
                // once!

                if (wasprelap) {
                    car->CurrentLapStartTime -= MS2TIME(timedelta);
                }

                // get current lap time

                car->CurrentLapTime = TIME2MS(time - car->CurrentLapStartTime);

                // new lap?

                if (newlap) {

                    // yep, deduct 'crossed line' time delta from lap time

                    car->CurrentLapTime -= timedelta;

                    // update misc lap info

                    car->Laps++;

                    car->LastLapTime = car->CurrentLapTime;
                    car->CurrentLapTime = 0;
                    car->CurrentLapStartTime = time - MS2TIME(timedelta);

                    // best lap?

                    if (car->LastLapTime < car->BestLapTime)
                        car->BestLapTime = car->LastLapTime;

                    // end of race?

                    if (car->Laps == GameSettings.NumberOfLaps) {

                        // yep, set player finished

                        if (player->type != PLAYER_REMOTE) {
                            SetPlayerFinished(player, TotalRaceTime);
                        }
                    }
                }

                break;

                //////////////////////////////////////////////////////////////////////////////////////////////////
                // GHOST
                //////////////////////////////////////////////////////////////////////////////////////////////////

            case PLAYER_GHOST:

                // modify lap start time?

                if (GameSettings.Paws && !fr_online::active()) {
                    car->CurrentLapStartTime += RealTimerDiff;
                } else {
                    car->CurrentLapStartTime += RaceStartModifier; // Modify start time if time is slowed down
                }

                // zero lap time if prelap

                wasprelap = FALSE;

                if (player->driverState.PreLap) {
                    wasprelap = TRUE;
                    car->CurrentLapStartTime = time;
                }

                // update zone / lap pos

                UpdateCarAiZone(player);
                newlap = UpdateCarFinishDist(player, &timedelta);

                // adjust lap start time with 'crossed line' time delta if was prelap - this happens only
                // once!

                if (wasprelap) {
                    car->CurrentLapStartTime -= MS2TIME(timedelta);
                }

                // get current lap time

                car->CurrentLapTime = TIME2MS(time - car->CurrentLapStartTime);

                break;

                // REPLAY PLAYER

            case PLAYER_REPLAY:

                // update race pos

                UpdateCarAiZone(player);
                UpdateCarFinishDist(player, NULL);

                break;

                // DEFAULT PLAYER

            default:
                break;
        }
    }
}

/////////////////////////////
// check for best lap time //
/////////////////////////////
extern GHOST_INFO* GhostInfo;

void CheckForBestLap(FrCar* car) {
    bool newGhostCar, unlock;
    unsigned long i, j, start, end;
    LEVELINFO* levinfo;
    RECORD_ENTRY* trackRecords;

    trackRecords = &TrackRecords;
    start = 0;
    end = MAX_RECORD_TIMES;

    // new ghost car?

    if (car->LastLapTime < (long)GHO_BestGhostInfo->Time[GHOST_LAP_TIME]) {
        newGhostCar = TRUE;
    } else {
        newGhostCar = FALSE;
    }

    // loop thru best times

    // for (i = 0 ; i < MAX_RECORD_TIMES ; i++)
    for (i = start; i < end; i++) {

        // check against car last

        if (car->LastLapTime < trackRecords->RecordLap[i].Time) {

            // beat it, copy lower ones down one

            //          PlaySfx(SFX_RECORD, SFX_MAX_VOL, SFX_CENTRE_PAN, 22050, 2);
            // for (j = MAX_RECORD_TIMES - 1 ; j > i ; j--)
            for (j = end - 1; j > i; j--) {
                trackRecords->RecordLap[j] = trackRecords->RecordLap[j - 1];
                RecordLapFlag[j] = RecordLapFlag[j - 1];
            }

            // set new record

            trackRecords->RecordLap[i].Time = car->LastLapTime;
            memcpy(trackRecords->RecordLap[i].Car, CarInfo[car->CarType].Name, CAR_NAMELEN);
            memcpy(trackRecords->RecordLap[i].Player, Players[0].PlayerName, MAX_PLAYER_NAME);
            trackRecords->RecordLap[i].Player[MAX_PLAYER_NAME - 1] =
                '\0'; //$HEY: is this necessary?  (Not reqd if source player name is guaranteed to be ok.)
            RecordLapFlag[i] = TRUE;

            // best time?

            if (i == start) {
                for (j = 0; j < MAX_SPLIT_TIMES; j++)
                    trackRecords->SplitTime[j] = car->SplitTime[j];

                newGhostCar = TRUE;
            }

            break;
        }
    }

    // store ghost car as best ghost car

    if (newGhostCar || (GHO_GhostAllowed && !GHO_GhostDataExists)) {
        SwitchGhostDataStores();

        for (j = 0; j < MAX_SPLIT_TIMES; j++)
            GHO_BestGhostInfo->Time[j] = /*(unsigned short)*/ trackRecords->SplitTime[j];
    }

    // beaten challenge time?

    if (GameSettings.GameType == GAMETYPE_TRIAL && FrIsProgressTrack(GameSettings.Level)) {
        levinfo = GetLevelInfo(GameSettings.Level);
        if (levinfo) {
            // set cup class
            CupTable.CupType = levinfo->LevelClass;

            // normal
            if (!GameSettings.Reversed && !GameSettings.Mirrored) {
#if defined(CHEATS)
                if (1)
#else
                if (car->LastLapTime < levinfo->ChallengeTimeNormal)
#endif
                {
                    unlock = IsCupBeatTimeTrials(levinfo->LevelClass);
                    SetSecretBeatTimeTrial(GameSettings.Level);
                    if (!unlock && IsCupBeatTimeTrials(levinfo->LevelClass)) {
                        InitialMenuMessage = MENU_MESSAGE_REVERSE;
                    }
                }
            }
            // reversed
            if (GameSettings.Reversed && !GameSettings.Mirrored) {
#if defined(CHEATS)
                if (1)
#else
                if (car->LastLapTime < levinfo->ChallengeTimeReversed)
#endif
                {
                    unlock = IsCupBeatTimeTrialsReversed(levinfo->LevelClass);
                    SetSecretBeatTimeTrialReverse(GameSettings.Level);
                    if (!unlock && IsCupBeatTimeTrialsReversed(levinfo->LevelClass)) {
                        InitialMenuMessage = MENU_MESSAGE_MIRROR;
                    }
                }
            }
            // mirrored
            if (!GameSettings.Reversed && GameSettings.Mirrored) {
#if defined(CHEATS)
                if (1)
#else
                if (car->LastLapTime < levinfo->ChallengeTimeNormal)
#endif
                {
                    unlock = IsCupBeatTimeTrialsMirrored(levinfo->LevelClass);
                    SetSecretBeatTimeTrialMirror(GameSettings.Level);
                    if (!unlock && IsCupBeatTimeTrialsMirrored(levinfo->LevelClass)) {
                        InitialMenuMessage = MENU_MESSAGE_REVMIR;
                    }
                }
            }
        }
    }
}

//////////////////////////////
// check for best race time //
//////////////////////////////

void CheckForBestRace(FrCar* car) {}

//////////////////////
// load track times //
//////////////////////

//////////////////////
// save track times //
//////////////////////
void SaveTrackTimes() {
    long j, k, l, update, updateGhost;
    FILE* fp;
    RECORD_ENTRY record;

    // open records file

    //  if (GameSettings.Mirrored)
    //      fp = fopen(GetLevelFilename(RECORDS_FILENAME_MIRRORED, FILENAME_GAME_SETTINGS), "rb+");
    //  else
    //      fp = fopen(GetLevelFilename(RECORDS_FILENAME, FILENAME_GAME_SETTINGS), "rb+");
    fp = fopen(
        GetGhostFilename(GameSettings.Level, GameSettings.Reversed, GameSettings.Mirrored, BEST_TIMES_EXT),
        "rb+");

    // if none, create new

    if (!fp) {
        //      if (GameSettings.Mirrored)
        //          fp = fopen(GetLevelFilename(RECORDS_FILENAME_MIRRORED, FILENAME_GAME_SETTINGS), "wb");
        //      else
        //          fp = fopen(GetLevelFilename(RECORDS_FILENAME, FILENAME_GAME_SETTINGS), "wb");
        fp = fopen(GetGhostFilename(GameSettings.Level, GameSettings.Reversed, GameSettings.Mirrored,
                                    BEST_TIMES_EXT),
                   "wb");

        if (!fp) {
            DumpMessage(NULL, "Failed to create record file");
            return;
        }

        fwrite(&TrackRecords, sizeof(TrackRecords), 1, fp);
        fclose(fp);
        SaveGhostData();
        return;
    }

    // else munge times with file

    updateGhost = FALSE;
    update = FALSE;
    fread(&record, sizeof(record), 1, fp);

    // check lap times

    for (j = 0; j < MAX_RECORD_TIMES; j++) {
        if (RecordLapFlag[j]) {
            RecordLapFlag[j] = FALSE;

            for (k = 0; k < MAX_RECORD_TIMES; k++) {
                if (TrackRecords.RecordLap[j].Time < record.RecordLap[k].Time) {
                    for (l = MAX_RECORD_TIMES - 1; l > k; l--)
                        record.RecordLap[l] = record.RecordLap[l - 1];
                    record.RecordLap[k] = TrackRecords.RecordLap[j];
                    update = TRUE;

                    // best time?

                    if (k == 0) {
                        for (l = 0; l < MAX_SPLIT_TIMES; l++)
                            record.SplitTime[l] = TrackRecords.SplitTime[l];

                        updateGhost = TRUE;
                    }
                    break;
                }
            }
        }
    }

    // check race times

    /*  for (j = 0 ; j < MAX_RECORD_TIMES ; j++)
        {
            if (RecordRaceFlag[j])
            {
                RecordRaceFlag[j] = FALSE;

                for (k = 0 ; k < MAX_RECORD_TIMES ; k++)
                {
                    if (TrackRecords.RecordRace[j].Time < record.RecordRace[k].Time)
                    {
                        for (l = MAX_RECORD_TIMES - 1 ; l > k ; l--) record.RecordRace[l] =
       record.RecordRace[l - 1]; record.RecordRace[k] = TrackRecords.RecordRace[j]; update = TRUE; break;
                    }
                }
            }
        }
    */

    // update record?

    if (update) {
        fseek(fp, 0, SEEK_SET);
        fwrite(&record, sizeof(record), 1, fp);
    }

    // close file

    fclose(fp);

    // update the ghost if required

    if (updateGhost) {
        SaveGhostData();
    } else {
        LoadGhostData();
    }
}
