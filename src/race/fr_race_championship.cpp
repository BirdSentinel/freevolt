#include "race/fr_custom_championship.h"
#include "vehicle/fr_vehicle_options.h"
#include <vector>
#include <stdexcept>
//-----------------------------------------------------------------------------
// File: fr_race_championship.cpp
//
// Desc:
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#include "system/fr_system_engine.h"
#include "race/fr_race_championship.h"
#include "level/fr_level_catalogue.h"
#include "math/fr_math_geometry.h"
#include "camera/fr_camera_camera.h"
#include "race/fr_race_players.h"
#include "system/fr_system_timing.h"
#include "race/fr_race_start_grid.h"
#include "nav/fr_nav_progress_nodes.h"
#include "level/fr_level_loader.h"
#include "ui/fr_ui_title_screen.h"
#include "ui/fr_ui_menu.h"
#include "ui/fr_ui_menu_text.h"
#include "ui/fr_ui_confirm.h"
#include "sound/fr_sound_music.h"
#include "sound/fr_sound_effect_engine.h"

#include "render/fr_render_hud.h"
#include "race/fr_race_progression.h"
#include "input/fr_input_gamepad.h"

// globals

CHAMPIONSHIP_END_MODE ChampionshipEndMode;
static REAL AwardPointsTimer;

extern MENU Menu_InGame;
extern WCHAR MenuBuffer[];
// cup info table

CUP_TABLE CupTable;

// tracks per cup

CUP_INFO CupData[RACE_CLASS_NTYPES + 1] = {
    {
        // DEFAULT
        0,
    },
    {
        // BRONZE CUP
        4, // Number of races

        LEVEL_NEIGHBOURHOOD1,
        3,
        FALSE,
        FALSE,
        LEVEL_SUPERMARKET2,
        4,
        FALSE,
        FALSE,
        LEVEL_MUSEUM2,
        3,
        FALSE,
        FALSE,
        LEVEL_GARDEN1,
        5,
        FALSE,
        FALSE,
    },
    {
        // SILVER CUP
        4, // Number of races
        LEVEL_TOYWORLD1,
        6,
        FALSE,
        FALSE,
        LEVEL_NEIGHBOURHOOD1,
        4,
        TRUE,
        FALSE,
        LEVEL_GHOSTTOWN1,
        4,
        FALSE,
        FALSE,
        LEVEL_TOYWORLD2,
        4,
        FALSE,
        FALSE,
    },
    {
        // GOLD CUP
        4, // Number of races
        LEVEL_NEIGHBOURHOOD2,
        5,
        FALSE,
        FALSE,
        LEVEL_TOYWORLD1,
        8,
        TRUE,
        FALSE,
        LEVEL_CRUISE1,
        5,
        FALSE,
        FALSE,
        LEVEL_MUSEUM1,
        5,
        FALSE,
        FALSE,
    },
    {
        // SPECIAL CUP
        5, // Number of races
        LEVEL_SUPERMARKET1,
        6,
        FALSE,
        FALSE,
        LEVEL_GHOSTTOWN2,
        6,
        FALSE,
        FALSE,
        LEVEL_TOYWORLD1,
        10,
        TRUE,
        TRUE,
        LEVEL_MUSEUM1,
        6,
        TRUE,
        FALSE,
        LEVEL_CRUISE2,
        6,
        FALSE,
        FALSE,
    },
};

// cup name text

// car classes allowed per cup

static long CupCarPick[RACE_CLASS_NTYPES][RACE_CLASS_NTYPES] = {
    {0, 0, 0, 0, 0}, // default
    {7, 0, 0, 0, 0}, // bronze
    {0, 4, 3, 0, 0}, // silver
    {0, 0, 4, 3, 0}, // gold
    {0, 0, 1, 3, 3}, // special
};

long FrDreamcastCup = FALSE;
bool FrIsProgressTrack(long level) {
    return (level >= 0 && level < LEVEL_NCUP_LEVELS) ||
           (level == LEVEL_ROOFTOPS && FrDreamcastCup);
}
void FrApplyDreamcastCup() {
    // The installed Rooftops track selects the rules; old configuration values
    // must not override content detection.
    FrDreamcastCup = DoesLevelExist(LEVEL_ROOFTOPS);
    // Keep the active table shared by single-player and split-screen championships.
    static const CUP_INFO pcSilver = CupData[RACE_CLASS_SILVER];
    static const CUP_INFO pcGold = CupData[RACE_CLASS_GOLD];
    static const CUP_INFO pcPlatinum = CupData[RACE_CLASS_SPECIAL];
    CupData[RACE_CLASS_SILVER] = pcSilver;
    CupData[RACE_CLASS_GOLD] = pcGold;
    CupData[RACE_CLASS_SPECIAL] = pcPlatinum;
    if (FrDreamcastCup) {
        CupData[RACE_CLASS_SILVER].Level[0] = {LEVEL_ROOFTOPS, 4, FALSE, FALSE};
        CupData[RACE_CLASS_SILVER].Level[1] = {LEVEL_TOYWORLD1, 6, FALSE, FALSE};
        CupData[RACE_CLASS_GOLD].Level[1] = {LEVEL_ROOFTOPS, 5, TRUE, FALSE};
        CupData[RACE_CLASS_SPECIAL].Level[2].Laps = 8;
    }
    FrRefreshUnlocks();
}

// points awarded per position

#ifdef SHIPPING
//$WARNING: these values have not been adjusted; I just truncted the list.
// Seems okay for now (May 2002) since CupPointsAwarded[] isn't used in shipping versions, right?  But should
// later.
static long CupPointsAwarded[DEFAULT_RACE_CARS] = {10, 6, 4, 3, 2, 1};
#else
static long CupPointsAwarded[DEFAULT_RACE_CARS] = {10, 6, 4, 3, 2, 1, 0, 0};
#endif // SHIPPING

//////////////////////////////////
// init cup table with car id's //
//////////////////////////////////

static long carnum[RACE_CLASS_NTYPES];
static std::vector<std::vector<long>> classid;
static long carpicked[DEFAULT_RACE_CARS];

void InitCupTable(void) {
    long i, j, k, car, numpicked;

    // set cup info

    CupTable.CupType = gTitleScreenVars.CupType;
    CupTable.RaceNum = 0;
    CupTable.TriesLeft = CUP_NUM_TRIES;
    CupTable.CupCompleted = FALSE;

    CupTable.LocalPlayerPos = 0;
    CupTable.WinLoseCarType[0] = CARID_RC;
    CupTable.WinLoseCarType[1] = CARID_RC;
    CupTable.WinLoseCarType[2] = CARID_RC;
    CupTable.WinLoseCarType[3] = CARID_RC;

    // count car num for each class

    classid.assign(RACE_CLASS_NTYPES, std::vector<long>(NCarTypes));
    std::vector<long> eligible;
    for (i = 0; i < RACE_CLASS_NTYPES; i++)
        carnum[i] = 0;

    for (i = 0; i < NCarTypes; i++) {
        if (CupTable.CupType != CUSTOM_CUP &&
            (i >= CARID_NTYPES || (!FrDreamcastCup && i >= CARID_BIGVOLT)))
            continue;
        if (!FrCarOptionsFor(i).cpuSelectable)
            continue;
        if ((i == CARID_TROLLEY) || (i == CARID_KEY1) || (i == CARID_KEY2) || (i == CARID_KEY3) ||
            (i == CARID_KEY4) || (i == CARID_ROTOR) || (i == CARID_PANGA) || (i == CARID_UFO))
            continue;

        if (i == CARID_MYSTERY)
            continue;

        classid[CarInfo[i].Rating][carnum[CarInfo[i].Rating]++] = i;
        eligible.push_back(i);
    }

    // pick random cars for each class
    carpicked[0] = gTitleScreenVars.PlayerData[0].iCarNum;
    numpicked = 1;

    // loop thru each class

    for (i = 0; i < RACE_CLASS_NTYPES; i++) {

        // pick correct amount of cars for said class

        // The engine shipping build has six slots; the inherited PC table has eight.
        for (j = 0; j < CupCarPick[CupTable.CupType == CUSTOM_CUP ? 1 : CupTable.CupType][i] && numpicked < DEFAULT_RACE_CARS; j++) {
            if (eligible.empty())
                throw std::runtime_error("Championship requires a CPUSelectable car");
            std::vector<long> candidates;
            for (k = 0; k < carnum[i]; ++k) {
                car = classid[i][k];
                long used = 0;
                for (long slot = 0; slot < numpicked; ++slot)
                    if (carpicked[slot] == car)
                        used = 1;
                if (!used)
                    candidates.push_back(car);
            }
            // Small custom catalogues can repeat permitted cars, never spin
            // forever looking for more distinct opponents than are available.
            if (candidates.empty()) {
                for (k = 0; k < carnum[i]; ++k)
                    candidates.push_back(classid[i][k]);
                if (candidates.empty())
                    candidates = eligible;
            }
            carpicked[numpicked++] = candidates[rand() % candidates.size()];
        }
    }

    // Fill any slots not covered by the inherited class quota.
    while (numpicked < DEFAULT_RACE_CARS) {
        if (eligible.empty())
            throw std::runtime_error("Championship requires a CPUSelectable car");
        carpicked[numpicked++] = eligible[rand() % eligible.size()];
    }
    // set car ID's

    for (i = 0; i < DEFAULT_RACE_CARS; i++) {
        CupTable.Player[i].PlayerSlot = i;
        CupTable.Player[i].CarType = carpicked[i];
        CupTable.Player[i].Points = 0;
    }
}

////////////////////////
// init one cup level //
////////////////////////

void InitOneCupLevel(void) {
    long i;

    // set game settings

    GameSettings.GameType = GAMETYPE_CHAMPIONSHIP;
    GameSettings.Level = CupData[CupTable.CupType].Level[CupTable.RaceNum].Num;
    GameSettings.Mirrored = CupData[CupTable.CupType].Level[CupTable.RaceNum].Mir;
    GameSettings.Reversed = CupData[CupTable.CupType].Level[CupTable.RaceNum].Rev;
    GameSettings.AllowPickups = gTitleScreenVars.pickUps;

    // setup start data

    InitStartData();
    StartData.GameType = GAMETYPE_CHAMPIONSHIP;
    StartData.Mirrored = GameSettings.Mirrored;
    StartData.Reversed = GameSettings.Reversed;
    StartData.AllowPickups = GameSettings.AllowPickups;
    StartData.Laps = GameSettings.NumberOfLaps = CupData[CupTable.CupType].Level[CupTable.RaceNum].Laps;

    LEVELINFO* li = GetLevelInfo(GameSettings.Level);
    strncpy(StartData.LevelDir, li->szDir, MAX_PATH);

    AddPlayerToStartData(PLAYER_LOCAL, 0, CupTable.Player[0].CarType, 0, 0, CTRL_TYPE_LOCAL, 0,
                         gTitleScreenVars.PlayerData[0].nameEnter);

    for (i = 1; i < DEFAULT_RACE_CARS; i++) {
        if (CupTable.CupType == CUSTOM_CUP) CupTable.Player[i].CarType = FrCustomPickBot(CupTable.RaceNum, i-1, CupTable.Player[0].CarType);
        AddPlayerToStartData(PLAYER_CPU, i, CupTable.Player[i].CarType, 0, 0, CTRL_TYPE_CPU_AI, 0,
                             CarInfo[CupTable.Player[i].CarType].Name);
    }

    // randomize start grid

    RandomizeStartingGrid();
}

////////////////////////////////////////////////////////////////
//
// have all time trial ghosts been beaten on this cup?
//
////////////////////////////////////////////////////////////////

bool IsCupBeatTimeTrials(int cup) {
    long i;

    for (i = 0; i < LEVEL_NSHIPPED_LEVELS; i++)
        if (FrIsProgressTrack(i) && GetLevelInfo(i)->LevelClass == cup) {
            if (!IsSecretBeatTimeTrial(i)) {
                return FALSE;
            }
        }

    return TRUE;
}

////////////////////////////////////////////////////////////////
//
// have all reversed time trial ghosts been beaten on this cup?
//
////////////////////////////////////////////////////////////////

bool IsCupBeatTimeTrialsReversed(int cup) {
    long i;

    for (i = 0; i < LEVEL_NSHIPPED_LEVELS; i++)
        if (FrIsProgressTrack(i) && GetLevelInfo(i)->LevelClass == cup) {
            if (!IsSecretBeatTimeTrialReverse(i)) {
                return FALSE;
            }
        }

    return TRUE;
}

////////////////////////////////////////////////////////////////
//
// have all mirrored time trial ghosts been beaten on this cup?
//
////////////////////////////////////////////////////////////////

bool IsCupBeatTimeTrialsMirrored(int cup) {
    long i;

    for (i = 0; i < LEVEL_NSHIPPED_LEVELS; i++)
        if (FrIsProgressTrack(i) && GetLevelInfo(i)->LevelClass == cup) {
            if (!IsSecretBeatTimeTrialMirror(i)) {
                return FALSE;
            }
        }

    return TRUE;
}

////////////////////////////////////////////////////////////////
//
// found cup practise stars
//
////////////////////////////////////////////////////////////////

bool IsCupFoundPractiseStars(int cup) {
    long i;

    for (i = 0; i < LEVEL_NSHIPPED_LEVELS; i++)
        if (FrIsProgressTrack(i) && GetLevelInfo(i)->LevelClass == cup) {
            if (!IsSecretFoundPractiseStars(i)) {
                return FALSE;
            }
        }

    return TRUE;
}

////////////////////////////////////////////////////////////////
//
// won cup single races
//
////////////////////////////////////////////////////////////////

bool IsCupWonSingleRaces(int cup) {
    long i;

    for (i = 0; i < LEVEL_NSHIPPED_LEVELS; i++)
        if (FrIsProgressTrack(i) && GetLevelInfo(i)->LevelClass == cup) {
            if (!IsSecretWonSingleRace(i)) {
                return FALSE;
            }
        }

    return TRUE;
}

////////////////////////////////////////////////////////////////
//
// is cup completed
//
////////////////////////////////////////////////////////////////

bool IsCupCompleted(int cup) {

    long i;

    for (i = 0; i < LEVEL_NSHIPPED_LEVELS; i++)
        if (FrIsProgressTrack(i) && GetLevelInfo(i)->LevelClass == cup) {
            if (!IsSecretCupCompleted(i)) {
                return FALSE;
            }
        }

    return TRUE;
}

////////////////////////////////////////////////////////////////
//
// set cup completed
//
////////////////////////////////////////////////////////////////

void SetCupCompleted(int cup) {
    long i;

    for (i = 0; i < LEVEL_NSHIPPED_LEVELS; i++)
        if ((i < LEVEL_NCUP_LEVELS || i == LEVEL_ROOFTOPS) && GetLevelInfo(i)->LevelClass == cup) {
            SetSecretCupCompleted(i);
        }
}

////////////////////////////////////////////////////////////////
//
// force all cars to finish
//
////////////////////////////////////////////////////////////////

void ForceAllCarFinish(void) {

    FrPlayer* player;
    REAL TotalRaceDist, dist, findist;

    // calc total race distance

    TotalRaceDist = PosTotalDist * GameSettings.NumberOfLaps;

    // find all unfinished players

    for (player = PLR_PlayerHead; player; player = player->next)
        if (player->type == PLAYER_CPU && !player->RaceFinishTime) {

            // calc my distance travelled

            findist = player->driverState.FinishDist;
            if (findist < 0)
                findist += PosTotalDist;
            if (findist >= PosTotalDist)
                findist = PosTotalDist;

            dist = (player->car.Laps + 1) * PosTotalDist - findist;

            // 'invent' my finish time

            SetPlayerFinished(player, (long)(TotalRaceTime / dist * TotalRaceDist));
        }
}

////////////////////////////////////////////////////////////////
//
// maintain championship end screens
//
////////////////////////////////////////////////////////////////

void MaintainChampionshipEndScreens(void) {
    long i, j, flag;
    CUP_TABLE_PLAYER swap;

    // what to do?

    switch (ChampionshipEndMode) {

            // have we finished?

        case CHAMPIONSHIP_END_WAITING_FOR_FINISH:

            if (AllPlayersFinished) {
                SetConsoleMessage(TEXT_TABLE(TEXT_PRESS_ANY_BUTTON), NULL, MENU_COLOR_GREEN, MENU_COLOR_WHITE,
                                  0x7ffffffe, CONSOLE_MESSAGE_FOREVER);

                ChampionshipEndMode = CHAMPIONSHIP_END_FINISHED;
            }
            break;

            // finished, wait for any key

        case CHAMPIONSHIP_END_FINISHED:
        case CHAMPIONSHIP_END_GAVEUP:

            if (g_bAnyButtonPressed || (ChampionshipEndMode == CHAMPIONSHIP_END_GAVEUP &&
                                        g_pMenuHeader->m_State == MENU_STATE_OFFSCREEN)) {
                GameSettings.Paws = TRUE;

                AwardPointsTimer = TO_TIME(Real(2));
                UpdateChampionshipData();

#ifdef OLD_AUDIO
                PauseAllSfx();
                PlaySfx(SFX_MENU_FORWARD, SFX_MAX_VOL, SFX_CENTRE_PAN, 44100, 0x7fffffff);
#else
                g_SoundEngine.PauseAll();
                g_MusicManager.Pause();
                g_SoundEngine.Play2DSound(EFFECT_MenuNext, FALSE, NULL, 44100);
#endif // OLD_AUDIO

                // - might actually to keep this, depending on how we implement vibration
                // qualified
                if (CupTable.CupType == CUSTOM_CUP || Players[0].RaceFinishPos < CUP_QUALIFY_POS) {
                    CupTable.QualifyFlag = CUP_QUALIFY_YES;
                    ChampionshipEndMode = CHAMPIONSHIP_END_QUALIFIED;
                }
                // failed to qualify
                else {
                    // no tries, game over
                    if (!CupTable.TriesLeft) {
                        SetConfirmMenuStrings(TEXT_TABLE(TEXT_COMPETE_GAMEOVER), L"", L"", CONFIRM_YES);
                        CupTable.QualifyFlag = CUP_QUALIFY_GAMEOVER;

                        if (ChampionshipEndMode == CHAMPIONSHIP_END_GAVEUP) {
                            for (i = 0; i < 3; i++) {
                                CupTable.WinLoseCarType[i] = CupTable.Player[i + 1].CarType;
                            }
                            CupTable.LocalPlayerPos = DEFAULT_RACE_CARS;

                        } else {
                            for (i = 0; i < DEFAULT_RACE_CARS; i++)
                                if (CupTable.Player[i].FinishPos[CupTable.RaceNum] < 3) {
                                    CupTable.WinLoseCarType[CupTable.Player[i].FinishPos[CupTable.RaceNum]] =
                                        CupTable.Player[i].CarType;
                                }
                            CupTable.LocalPlayerPos = CupTable.Player[0].FinishPos[CupTable.RaceNum] + 1;
                        }

                        CupTable.WinLoseCarType[3] = CupTable.Player[0].CarType;

                        g_bShowWinLoseSequence = TRUE;

                        g_pMenuHeader->ClearMenuHeader();
                        Menu_ConfirmYesNo.ParentMenu = NULL;
                        g_pMenuHeader->SetNextMenu(&Menu_ConfirmYesNo);
                    }
                    // use another try
                    else {
                        if (ChampionshipEndMode != CHAMPIONSHIP_END_GAVEUP) {
                            if (CupTable.TriesLeft == 1)
                                swprintf(MenuBuffer, TEXT_TABLE(TEXT_CONFIRM_GIVEUP_YOUHAVE_1_TRYLEFT));
                            else
                                swprintf(MenuBuffer, TEXT_TABLE(TEXT_CONFIRM_GIVEUP_YOUHAVE_N_TRIESLEFT),
                                         CupTable.TriesLeft);
                            wcscat(MenuBuffer, L" ");
                            wcscat(MenuBuffer, TEXT_TABLE(TEXT_TRYAGAIN));

                            SetConfirmMenuStrings(MenuBuffer, TEXT_TABLE(TEXT_YES), TEXT_TABLE(TEXT_NO),
                                                  CONFIRM_YES);

                            g_pMenuHeader->ClearMenuHeader();
                            Menu_ConfirmYesNo.ParentMenu = NULL;
                            g_pMenuHeader->SetNextMenu(&Menu_ConfirmYesNo);
                        } else {
                            // Give Up already confirmed spending this try.
                            gConfirmMenuReturnVal = CONFIRM_YES;
                        }
                        SetConsoleMessage(NULL, NULL, 0x00000000, 0x00000000, 0x7fffffff,
                                          CONSOLE_MESSAGE_FOREVER);
                        CupTable.QualifyFlag = CUP_QUALIFY_TRIESLEFT;
                    }

                    ChampionshipEndMode = CHAMPIONSHIP_END_FAILED;
                }
            }
            break;

            // failed to qualify

        case CHAMPIONSHIP_END_FAILED:

            // progress?
            if (!CupTable.TriesLeft && g_bAnyButtonPressed)
                MenuGoBack(g_pMenuHeader, g_pMenuHeader->activeMenu, NULL);

            if ((g_pMenuHeader->m_State == MENU_STATE_OFFSCREEN) ||
                (CupTable.QualifyFlag == CUP_QUALIFY_TRIESLEFT &&
                 ChampionshipEndMode == CHAMPIONSHIP_END_GAVEUP)) {
                if (gConfirmMenuReturnVal == CONFIRM_NO)
                    CupTable.QualifyFlag = CUP_QUALIFY_GAMEOVER;

                g_pMenuHeader->ClearMenuHeader();
                g_pMenuHeader->SetNextMenu(&Menu_InGame);
                SetConsoleMessage(NULL, NULL, 0, 0, 0x7fffffff, CONSOLE_MESSAGE_FOREVER);
                ChampionshipEndMode = CHAMPIONSHIP_END_MENU;
            }

            break;

            // showing league table, give points + wait for any key

        case CHAMPIONSHIP_END_QUALIFIED:

            // award points
            AwardPointsTimer -= TimeStep;
            if (AwardPointsTimer < Real(0)) {
                AwardPointsTimer = TO_TIME(Real(0.2));

                flag = FALSE;
                for (i = 0; i < StartData.PlayerNum; i++)
                    if (CupTable.Player[i].NewPoints) {
                        CupTable.Player[i].Points++;
                        CupTable.Player[i].NewPoints--;
                        flag = TRUE;
                    }

                if (flag)
#ifdef OLD_AUDIO
                    PlaySfx(SFX_MENU_LEFTRIGHT, SFX_MAX_VOL, SFX_CENTRE_PAN, SFX_SAMPLE_RATE, 0x7fffffff);
#else
                    g_SoundEngine.Play2DSound(EFFECT_MenuLeftRight, FALSE);
#endif // OLD_AUDIO
            }

            // finish awarding or go to menu

            if (g_bAnyButtonPressed && !FrChampionshipTableLeaving())

            {
                flag = FALSE;
                for (i = 0; i < StartData.PlayerNum; i++)
                    if (CupTable.Player[i].NewPoints) {
                        CupTable.Player[i].Points += CupTable.Player[i].NewPoints;
                        CupTable.Player[i].NewPoints = 0;
                        flag = TRUE;
                    }

                if (!flag)
                    FrLeaveChampionshipTable();
            }

            // Open the menu only after the standings have left the screen.
            if (FrChampionshipTableOffscreen()) {
                g_pMenuHeader->ClearMenuHeader();
                g_pMenuHeader->SetNextMenu(&Menu_InGame);
                SetConsoleMessage(NULL, NULL, 0, 0, 0x7fffffff, CONSOLE_MESSAGE_FOREVER);
#ifdef OLD_AUDIO
                PlaySfx(SFX_MENU_BACK, SFX_MAX_VOL, SFX_CENTRE_PAN, 44100, 0x7fffffff);
#else
                g_SoundEngine.Play2DSound(EFFECT_MenuPrev, FALSE, NULL, 44100);
#endif // OLD_AUDIO
                ChampionshipEndMode = CHAMPIONSHIP_END_MENU;
            }

            // sort player order
            for (i = 0; i < StartData.PlayerNum; i++) {
                CupTable.PlayerOrder[i] = CupTable.Player[i];
            }

            for (i = StartData.PlayerNum - 1; i; i--)
                for (j = 0; j < i; j++) {
                    if (CupTable.PlayerOrder[j].Points < CupTable.PlayerOrder[j + 1].Points ||
                        //                  (CupTable.PlayerOrder[j].Points == CupTable.PlayerOrder[j +
                        //                  1].Points && CupTable.PlayerOrder[j].FinishPos[CupTable.RaceNum] <
                        //                  CupTable.PlayerOrder[j + 1].FinishPos[CupTable.RaceNum]))
                        (CupTable.PlayerOrder[j].Points == CupTable.PlayerOrder[j + 1].Points &&
                         Players[CupTable.PlayerOrder[j].PlayerSlot].RaceFinishPos <
                             Players[CupTable.PlayerOrder[j + 1].PlayerSlot].RaceFinishPos)) {
                        swap = CupTable.PlayerOrder[j];
                        CupTable.PlayerOrder[j] = CupTable.PlayerOrder[j + 1];
                        CupTable.PlayerOrder[j + 1] = swap;
                    }
                }

            for (i = 0; i < StartData.PlayerNum; i++)
                if (!CupTable.PlayerOrder[i].PlayerSlot) {
                    CupTable.LocalPlayerPos = i + 1;
                    break;
                }

            break;
    }
}

////////////////////////////////////////////////////////////////
//
// award championship points etc
//
////////////////////////////////////////////////////////////////

void UpdateChampionshipData(void) {
    long i;

    // save pos + times, add points

    for (i = 0; i < DEFAULT_RACE_CARS; i++) {
        CupTable.Player[i].FinishPos[CupTable.RaceNum] = Players[i].RaceFinishPos;
        CupTable.Player[i].FinishTime[CupTable.RaceNum] = Players[i].RaceFinishTime;
        CupTable.Player[i].NewPoints =
            Players[i].RaceFinishPos < DEFAULT_RACE_CARS ? CupPointsAwarded[Players[i].RaceFinishPos] : 0;
    }
}

//////////////////////////////////
// go to next championship race //
//////////////////////////////////
