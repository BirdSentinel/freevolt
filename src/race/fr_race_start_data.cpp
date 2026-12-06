#include "race/fr_replay_archive.h"
#include "race/fr_race_benchmark.h"
#include "vehicle/fr_vehicle_catalogue.h"
#include "vehicle/fr_vehicle_options.h"
#include <vector>
#include "race/fr_race_split_screen.h"
#include "system/fr_system_engine_headers.h"
#include "race/fr_race_offline_modes.h"
#include "network/fr_network_session.h"
#include "vehicle/fr_vehicle_skins.h"
#include "ui/fr_ui_title_screen.h"
#include "render/fr_render_sparks.h"
#include "race/fr_race_clockwork_names.h"
// Shuffle a balanced field so all four installed Clockwork cars participate.
void FrRandomizeClockworkCars() {
    const long offset = rand() % 4;
    for (long i = 0; i < StartData.PlayerNum; ++i)
        StartData.PlayerData[i].CarType = CARID_KEY1 + (i + offset) % 4;
    for (long i = StartData.PlayerNum - 1; i > 0; --i) {
        const long j = rand() % (i + 1), car = StartData.PlayerData[i].CarType;
        StartData.PlayerData[i].CarType = StartData.PlayerData[j].CarType;
        StartData.PlayerData[j].CarType = car;
    }
}
void SetCupDifficulty() {
    switch (gTitleScreenVars.CupType) {
        default:
        case RACE_CLASS_BRONZE:
            CAI_InitCatchUp(DIFFICULTY_EASY);
            break;
        case RACE_CLASS_SILVER:
        case RACE_CLASS_GOLD:
            CAI_InitCatchUp(DIFFICULTY_MEDIUM);
            break;
        case RACE_CLASS_SPECIAL:
            CAI_InitCatchUp(DIFFICULTY_HARD);
            break;
    }
}

void SetDefaultDifficulty() {
    CAI_InitCatchUp(DIFFICULTY_VERY_EASY);
}
void FrApplyRaceRenderSettings() {
    RenderSettings.Env = RegistrySettings.EnvFlag = gTitleScreenVars.shinyness;
    RenderSettings.Light = RegistrySettings.LightFlag = gTitleScreenVars.lights;
    RenderSettings.Instance = RegistrySettings.InstanceFlag = gTitleScreenVars.instances;
    RenderSettings.Mirror = RegistrySettings.MirrorFlag = gTitleScreenVars.reflections;
    RenderSettings.Shadow = RegistrySettings.ShadowFlag = gTitleScreenVars.shadows;
    RenderSettings.Skid = RegistrySettings.SkidFlag = gTitleScreenVars.skidmarks;
    gSparkDensity = gTitleScreenVars.sparkLevel * HALF;
}
void SetRaceData() {
    int iPlayer;
    long i, j, k, car, gridused[MAX_RACE_CARS];
    LEVELINFO* levelInfo = GetLevelInfo(gTitleScreenVars.iLevelNum);
    FrApplyRaceRenderSettings();
    if (FrBenchmarkReplayPrepare()) return;
    if (FrReplayPrepareLaunch()) return;

    // Settings for all race modes
    GameSettings.PlayMode = gTitleScreenVars.playMode;
    GameSettings.DrawRearView = gTitleScreenVars.rearview;
    GameSettings.DrawFollowView = FALSE;
    SetDefaultDifficulty();
    if (fr_online::active()) {
        fr_online::prepareRace();
        return;
    }

    if (FrSplitInput.racing) { FrSplitPrepareRace(); return; }
    if (GameSettings.GameType != GAMETYPE_CLOCKWORK)
        gTitleScreenVars.numberOfCars = Min(gTitleScreenVars.numberOfCars, long(MAX_RACE_CARS));
    switch (GameSettings.GameType) {
        case GAMETYPE_SINGLE:

            // Init starting data
            InitStartData();
            StartData.GameType = GameSettings.GameType;
            StartData.Laps = GameSettings.NumberOfLaps;

            GameSettings.RandomCars = FALSE;
            car = gTitleScreenVars.PlayerData[0].iCarNum;
            AddPlayerToStartData(PLAYER_LOCAL,0,car,0,0,CTRL_TYPE_LOCAL,0,gTitleScreenVars.PlayerData[0].nameEnter);
            {
                std::vector<long> used{car};
                for(iPlayer=1;iPlayer<gTitleScreenVars.numberOfCars;++iPlayer) {
                    const long bot=FrSingleSameCar ? car : FrPickRaceBot(FrSingleBotRating,car,used.data(),long(used.size()));
                    used.push_back(bot);
                    AddPlayerToStartData(PLAYER_CPU,iPlayer,bot,0,0,CTRL_TYPE_CPU_AI,0,CarInfo[bot].Name);
                }
            }
            RandomizeStartingGrid();


            // Set the level settings
            if (GameSettings.RandomTrack)
                GameSettings.Level = PickRandomTrack();
            else
                GameSettings.Level = gTitleScreenVars.iLevelNum;

            GameSettings.Mirrored = gTitleScreenVars.mirror;
            GameSettings.Reversed = gTitleScreenVars.reverse;
            StartData.Laps = GameSettings.NumberOfLaps = gTitleScreenVars.numberOfLaps;
            StartData.AllowPickups = GameSettings.AllowPickups = gTitleScreenVars.pickUps;

            // Set the level
            levelInfo = GetLevelInfo(GameSettings.Level);
            strncpy(StartData.LevelDir, levelInfo->szDir, MAX_PATH);
            break;

        case GAMETYPE_TRIAL:

            // Init starting data
            InitStartData();
            StartData.GameType = GameSettings.GameType;
            GameSettings.NumberOfLaps = 0;

            // Setup the player
            AddPlayerToStartData(PLAYER_LOCAL, 5 /* original time-trial start slot */,
                                 gTitleScreenVars.PlayerData[0].iCarNum, 0, 0, CTRL_TYPE_LOCAL, 0,
                                 gTitleScreenVars.PlayerData[0].nameEnter);

            // Set the level
            levelInfo = GetLevelInfo(gTitleScreenVars.iLevelNum);
            strncpy(StartData.LevelDir, levelInfo->szDir, MAX_PATH);

            // Set the level settings
            GameSettings.Level = gTitleScreenVars.iLevelNum;
            GameSettings.Mirrored = gTitleScreenVars.mirror;
            GameSettings.Reversed = gTitleScreenVars.reverse;
            StartData.Laps = GameSettings.NumberOfLaps = gTitleScreenVars.numberOfLaps;
            StartData.AllowPickups = GameSettings.AllowPickups = gTitleScreenVars.pickUps;
            GameSettings.LocalGhost = gTitleScreenVars.LocalGhost;
            StartData.AllowPickups = GameSettings.AllowPickups = FALSE;
            break;
        case GAMETYPE_CLOCKWORK:
            // Init starting data
            InitStartData();
            StartData.GameType = GameSettings.GameType;
            StartData.Laps = GameSettings.NumberOfLaps;

            AddPlayerToStartData(PLAYER_LOCAL, 0, CARID_KEY4, 0, 0, CTRL_TYPE_LOCAL, 0,
                                 gTitleScreenVars.PlayerData[0].nameEnter);

            for (iPlayer = 1; iPlayer < MAX_NUM_PLAYERS; iPlayer++) {
                AddPlayerToStartData(PLAYER_CPU, iPlayer, CARID_KEY4, 0, 0, CTRL_TYPE_CPU_AI, 0,
                                     (char*)ClockworkNames[(iPlayer - 1) % 30]);
            }

            FrRandomizeClockworkCars();
            RandomizeStartingGrid();

            // Set the level settings
            if (GameSettings.RandomTrack)
                GameSettings.Level = PickRandomTrack();
            else
                GameSettings.Level = gTitleScreenVars.iLevelNum;

            GameSettings.Mirrored = gTitleScreenVars.mirror;
            GameSettings.Reversed = gTitleScreenVars.reverse;
            StartData.Laps = GameSettings.NumberOfLaps = gTitleScreenVars.numberOfLaps;
            StartData.AllowPickups = GameSettings.AllowPickups = gTitleScreenVars.pickUps;

            // Set the level
            levelInfo = GetLevelInfo(GameSettings.Level);
            strncpy(StartData.LevelDir, levelInfo->szDir, MAX_PATH);
            break;
        case GAMETYPE_CHAMPIONSHIP:

            // Set difficulty
            SetCupDifficulty();

            // setup cup table
            InitCupTable();

            // init 1st level
            InitOneCupLevel();
            break;
        case GAMETYPE_TESTDRIVE:
            InitStartData();
            StartData.GameType = GameSettings.GameType;

            AddPlayerToStartData(PLAYER_LOCAL, 0, gTitleScreenVars.PlayerData[0].iCarNum, 0, 0,
                                 CTRL_TYPE_LOCAL, 0, gTitleScreenVars.PlayerData[0].nameEnter);

            // Set the level settings
            GameSettings.Level = gTitleScreenVars.iLevelNum;
            GameSettings.Mirrored = gTitleScreenVars.mirror;
            GameSettings.Reversed = gTitleScreenVars.reverse;
            StartData.Laps = GameSettings.NumberOfLaps = -1;
            StartData.AllowPickups = GameSettings.AllowPickups = TRUE;
            // Set the level
            levelInfo = GetLevelInfo(gTitleScreenVars.iLevelNum);
            strncpy(StartData.LevelDir, levelInfo->szDir, MAX_PATH);
            break;
        case GAMETYPE_PRACTICE:
            InitStartData();
            StartData.GameType = GameSettings.GameType;

            AddPlayerToStartData(PLAYER_LOCAL, 0, gTitleScreenVars.PlayerData[0].iCarNum, 0, 0,
                                 CTRL_TYPE_LOCAL, 0, gTitleScreenVars.PlayerData[0].nameEnter);

            // Set the level settings
            GameSettings.Level = gTitleScreenVars.iLevelNum;
            GameSettings.Mirrored = gTitleScreenVars.mirror;
            GameSettings.Reversed = gTitleScreenVars.reverse;
            StartData.Laps = GameSettings.NumberOfLaps = gTitleScreenVars.numberOfLaps;
            StartData.AllowPickups = GameSettings.AllowPickups = FALSE;
            // Set the level
            levelInfo = GetLevelInfo(gTitleScreenVars.iLevelNum);
            strncpy(StartData.LevelDir, levelInfo->szDir, MAX_PATH);
            break;
        case GAMETYPE_TRAINING:

            InitStartData();
            StartData.GameType = GameSettings.GameType;

            AddPlayerToStartData(PLAYER_LOCAL, 0, gTitleScreenVars.PlayerData[0].iCarNum, 0, 0,
                                 CTRL_TYPE_LOCAL, 0, gTitleScreenVars.PlayerData[0].nameEnter);

            // Set the level settings
            GameSettings.Level = gTitleScreenVars.iLevelNum;
            GameSettings.Mirrored = FALSE;
            GameSettings.Reversed = FALSE;
            StartData.Laps = GameSettings.NumberOfLaps = gTitleScreenVars.numberOfLaps;
            StartData.AllowPickups = GameSettings.AllowPickups = FALSE;
            GameSettings.PlayMode = MODE_ARCADE;

            // Set the level
            levelInfo = GetLevelInfo(gTitleScreenVars.iLevelNum);
            strncpy(StartData.LevelDir, levelInfo->szDir, MAX_PATH);
            break;

        default:
            assert(false);
            break;
    }
    FrAssignRaceCarSkins();
}
