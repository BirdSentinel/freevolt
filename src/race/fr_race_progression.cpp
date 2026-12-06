#include "system/fr_system_content.h"
#include "system/fr_system_engine_headers.h"
#include "race/fr_race_progression.h"
#include "race/fr_race_championship.h"
// Original PC unlock rules retained in the earlier frontend source.
void FrRefreshUnlocks() {
    SetAllCarSelect();
    InitDefaultLevels();
    if (!FrDreamcastCup) {
        SetLevelUnselectable(LEVEL_ROOFTOPS);
        SetLevelUnavailable(LEVEL_ROOFTOPS);
    }
    // Never offer tracks without the required installation data.
    for (long i = 0; i < GameSettings.LevelNum; ++i)
        if (!DoesLevelExist(i)) {
            SetLevelUnselectable(i);
            SetLevelUnavailable(i);
        }
}
void SetAllCarSelect() {
    long i;
    CAR_INFO* ci;
    bool obtain;

    // quit if no carinfo

    if ((CarInfo == NULL) || (NCarTypes < 1)) {
        return;
    }

    // allow all if 'AllCars' true
    if (AllCars || !FrStockContentComplete) {
        for (i = 0; i < NCarTypes; i++) {
            ci = &CarInfo[i];
            ci->Selectable = FrCarInstalled(i);
        }
        return;
    }

    // allow all if dev on PC
    if (Version == VERSION_DEV) {
        for (i = 0; i < NCarTypes; i++) {
            ci = &CarInfo[i];
            ci->Selectable = FrCarInstalled(i);
        }
        return;
    }

    // allow with debug on on _PSX
#if FALSE // defined(_PSX) && defined(DEBUG)
    for (i = 0; i < NCarTypes; i++) {
        ci = &CarInfo[i];
        ci->Selectable = FrCarInstalled(i);
    }
    return;
#endif

    // allow 2 cars in Console preview versions
#if !defined(FR_DESKTOP) && defined(DEMO_RELEASE)
    for (i = 0; i < NCarTypes; i++) {
        ci = &CarInfo[i];
        ci->Selectable = FALSE;
        if (!ci->Rating && (i == CARID_RC || i == CARID_SPRINTER)) {
            if (ci->ObtainMethod != CAR_OBTAIN_NEVER)
                ci->Selectable = FrCarInstalled(i);
        }
    }
    return;
#endif

    // allow cars based on secrets completed
    for (i = 0; i < NCarTypes; i++) {
        ci = &CarInfo[i];

        obtain = FALSE;

        switch (ci->ObtainMethod) {
            case CAR_OBTAIN_DEFAULT:
                obtain = TRUE;
                break;

            case CAR_OBTAIN_CHAMPIONSHIP:
                obtain = IsCupCompleted(ci->Rating);
                break;

            case CAR_OBTAIN_TIMETRIAL:
                obtain = IsCupBeatTimeTrials(ci->Rating);
                break;

            case CAR_OBTAIN_PRACTICE:
                obtain = IsCupFoundPractiseStars(ci->Rating);
                break;

            case CAR_OBTAIN_SINGLE:
                obtain = IsCupWonSingleRaces(ci->Rating);
                break;

            case CAR_OBTAIN_NEVER:
                if ((i == CARID_UFO) && AllowUFO)
                    obtain = TRUE;
                break;
        }

        ci->Selectable = obtain && FrCarInstalled(i);
    }
}
void InitDefaultLevels() {
    long i, j;

    // allow the lot if dev or 'AllTracks' true

    if (Version == VERSION_DEV || AllTracks || !FrStockContentComplete) {
        for (i = 0; i < GameSettings.LevelNum; i++) {
            SetLevelSelectable(i);
            SetLevelAvailable(i);
            SetLevelReverseAvailable(i);
            SetLevelMirrorAvailable(i);
            SetLevelMirrorReverseAvailable(i);
        }
        return;
    }

    // set all cup levels to selectable only

    for (i = 0; i < LEVEL_NSHIPPED_LEVELS; i++) {
        if (!FrIsProgressTrack(i)) continue;
        DefaultLevelInfo[i].ObtainFlags = 0;
        SetLevelSelectable(i);
    }

    // loop thru each cup

    for (i = RACE_CLASS_BRONZE; i < RACE_CLASS_NTYPES; i++) {

        // allow cup tracks?

        if (IsCupCompleted(i - 1)) {
            //          for (j = 0 ; j < CupData[i].NRaces ; j++)
            //          {
            //              SetLevelAvailable(CupData[i].Level[j].Num);
            //          }
            for (j = 0; j < LEVEL_NSHIPPED_LEVELS; j++)
                if (FrIsProgressTrack(j) && GetLevelInfo(j)->LevelClass == i) {
                    SetLevelAvailable(j);
                }
        }

        // allow reversed?

        if (IsCupBeatTimeTrials(i)) {
            //          for (j = 0 ; j < CupData[i].NRaces ; j++)
            //          {
            //              SetLevelReverseAvailable(CupData[i].Level[j].Num);
            //          }
            for (j = 0; j < LEVEL_NSHIPPED_LEVELS; j++)
                if (FrIsProgressTrack(j) && GetLevelInfo(j)->LevelClass == i) {
                    SetLevelReverseAvailable(j);
                }
        }

        // allow mirrored?

        if (IsCupBeatTimeTrialsReversed(i)) {
            //          for (j = 0 ; j < CupData[i].NRaces ; j++)
            //          {
            //              SetLevelMirrorAvailable(CupData[i].Level[j].Num);
            //          }
            for (j = 0; j < LEVEL_NSHIPPED_LEVELS; j++)
                if (FrIsProgressTrack(j) && GetLevelInfo(j)->LevelClass == i) {
                    SetLevelMirrorAvailable(j);
                }
        }

        // allow reversed mirrored?

        if (IsCupBeatTimeTrialsMirrored(i)) {
            //          for (j = 0 ; j < CupData[i].NRaces ; j++)
            //          {
            //              SetLevelMirrorReverseAvailable(CupData[i].Level[j].Num);
            //          }
            for (j = 0; j < LEVEL_NSHIPPED_LEVELS; j++)
                if (FrIsProgressTrack(j) && GetLevelInfo(j)->LevelClass == i) {
                    SetLevelMirrorReverseAvailable(j);
                }
        }
    }
}
