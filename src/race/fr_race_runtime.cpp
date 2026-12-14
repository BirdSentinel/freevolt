#include "vehicle/fr_vehicle_options.h"
#include "race/fr_race_benchmark.h"
#include "camera/fr_camera_photo.h"
#include "race/fr_replay_archive.h"
#include "race/fr_race_split_screen.h"
#include "nav/fr_nav_route_guide.h"
#include "camera/fr_camera_weapon_view.h"
#include "system/fr_system_race_debug.h"
#include "render/fr_render_cpu_profile.h"
#include "nav/fr_nav_battle_bots.h"
#include "system/fr_system_debug_window.h"
#include "network/fr_network_session.h"
#include "vehicle/fr_vehicle_skins.h"
#include "system/fr_system_asset_scope.h"
#include <string>
#include <filesystem>
#include <cmath>
#include <stdexcept>
#include "render/fr_render_frontend_scene.h"
#include "platform/fr_platform_engine_compat.h"
#include "render/fr_render_frame.h"
#include "ui/fr_ui_scene_objects.h"
#include "sound/fr_sound_audio.h"
#include "system/fr_system_engine_headers.h"
#include "race/fr_race_boat_runtime.h"
#include "object/fr_object_weapons.h"
#include "ui/fr_ui_text.h"
#include "render/fr_render_hud.h"
#include "race/fr_race_loop.h"
#include "object/fr_object_triggers.h"
#include "race/fr_race_replay.h"
#include "render/fr_render_world.h"
#include "object/fr_object_instances.h"
#include "render/fr_render_mirrors.h"
#include "render/fr_render_sparks.h"
#include "ui/fr_ui_title_screen.h"
#include "ui/fr_ui_state_engine.h"
#include "ui/fr_ui_in_game_menu.h"
#include "ui/fr_ui_menu_text.h"
#include "input/fr_input_gamepad.h"
#include "race/fr_race_backdrop.h"
extern decltype(&CheckModelMeshFx) FrModelMeshFx;
extern void (*FrDrawInstances)();
extern char (*FrLightVisibleCube)(CUBE_HEADER*);
extern short (*FrCollectCubeLights)(CUBE_HEADER*);
extern short FrCollectCubeLightList(CUBE_HEADER*);
void FrRegisterRaceObjects();
long LoadLevelFields();
void FrLoadRaceObjects(const char*);
void DefaultPhysicsLoop();
long AllPlayersReady = FALSE, HostQuit = FALSE;
static long testWaterView = FALSE;
static long testPiano = 0;
static long testPickupView = 0;
extern CAMERA* FrSplitCamera(int);
static bool testFixedView = false, testFixedSecondView = false;
static FrVector3 testSecondEye{}, testSecondTarget{};
static FrVector3 testViewEye{}, testViewTarget{};
void FrPianoTestFrame(long);
void FrPianoTestCamera();
void FrCheckPianoTest(const char*);
REAL AllReadyTimeout = 0;
unsigned long FrWallTimerDiff = 0;
void SendRaceFinishTime() {} // Offline: finishing is recorded by SetPlayerFinished locally.
double FrameRate_GetFPS() {
    return RealTimeStep > 0 ? 1.0 / RealTimeStep : 0;
}
void FrRandomizeClockworkCars();
void InitGameTrial();
void InitGamePractice();
void InitGameTestDrive();
void InitGameSingle();
static long raceLoaded = FALSE, keepReplay = FALSE;
static bool raceLoading = false;
static FrontendScene* raceScene = nullptr; // inset cameras draw the race world again
void FrPrepareRaceTransition(long request) {
    if (request == GAMELOOP_QUIT_RESTART) {
        if (ReplayMode) {
            StartData = StartDataStorage;
            GameSettings.GameType = StartData.GameType;
        }
        GameSettings.NumberOfLaps = StartData.Laps;
        StartData.AllowPickups = GameSettings.AllowPickups =
            (GameSettings.GameType == GAMETYPE_TRIAL || GameSettings.GameType == GAMETYPE_PRACTICE ||
             GameSettings.GameType == GAMETYPE_TRAINING)
                ? FALSE
                : gTitleScreenVars.pickUps;
        if (GameSettings.GameType == GAMETYPE_CLOCKWORK)
            FrRandomizeClockworkCars();
        else if (GameSettings.RandomCars) {
            long car = PickRandomCar();
            for (int i = 0; i < StartData.PlayerNum; ++i) {
                StartData.PlayerData[i].CarType = car;
                if (i) {
                    strncpy(StartData.PlayerData[i].Name, CarInfo[car].Name, MAX_PLAYER_NAME);
                    StartData.PlayerData[i].Name[MAX_PLAYER_NAME - 1] = 0;
                }
            }
        }
        if (GameSettings.RandomCars && GameSettings.GameType != GAMETYPE_CLOCKWORK)
            FrAssignRaceCarSkins();
        if (GameSettings.RandomTrack) {
            auto* level = GetLevelInfo(PickRandomTrack());
            strncpy(StartData.LevelDir, level->szDir, MAX_PATH);
        }
    }
    keepReplay = request == GAMELOOP_QUIT_REPLAY || request == GAMELOOP_QUIT_RESTART_REPLAY;
    if (request == GAMELOOP_QUIT_REPLAY) {
        RPL_RecordReplay = FALSE;
        RPL_TerminateReplay();
        StartDataStorage = StartData;
        GameSettings.GameType = GAMETYPE_REPLAY;
    }
}
void FrReleaseScenePhysics() {
    FrResetHudSlide();
    FrResetRaceDebug();
    FrResetRouteGuide();
    DestroyCollGrids();
    DestroyCollPolys(COL_WorldCollPoly);
    COL_WorldCollPoly = nullptr;
    COL_NWorldCollPolys = 0;
    DestroyCollPolys(COL_InstanceCollPoly);
    COL_InstanceCollPoly = nullptr;
    COL_NInstanceCollPolys = 0;
    FreeForceFields();
    FreeAiNodes();
    FreeAiZones();
    FreePosNodes();
    PosNode = nullptr;
}
void FrUnloadRace(FrontendScene& scene) {
    FrPhotoExit();
    if (!raceLoaded && !raceLoading)
        return;
    void FrSaveProgress();
    if (!raceLoading && !IsMultiPlayer() && !FrSplitInput.racing && !ReplayMode && GameSettings.GameType != GAMETYPE_TESTDRIVE)
        FrSaveProgress();
    FrReplayUnload();
    void FrLeaveStuntArena();
    FrLeaveStuntArena();
    FrResetRaceDebug(); // Reattach retired slots before FreeAllPlayers releases them.
    if (!raceLoading && GameSettings.GameType == GAMETYPE_TRIAL)
        SaveTrackTimes();
    GHO_GhostPlayer = nullptr;
    GHO_GhostDataExists = FALSE;
    GHO_GhostAllowed = FALSE;
    g_SoundEngine.StopAll();
    for (auto& listener : FrSplitAudioCameras) listener = nullptr;
    if (g_DesktopAudio)
        g_DesktopAudio->pauseEffects(false);
    testFixedView = false;
    testFixedSecondView = false;
    testPickupView = 0;
    testPiano = 0;
    testWaterView = FALSE;
    scene.bindOriginalWorld(nullptr);
    FrModelMeshFx = nullptr;
    FrDrawInstances = nullptr;
    FrLightVisibleCube = nullptr;
    FrCollectCubeLights = nullptr;
    FreeAllPickups();
    FrFreeFrontendObjects();
    FreeCountdownModels();
    FreeDrum();
    FreeTriggers();
    FrReleaseScenePhysics();
    InitVisiBoxes();
    SetPermVisiBoxes();
    SetCameraVisiMask(&ZeroVector);
    FreeWorld();
    FreeMirrorPlanes();
    MirrorPlaneNum = 0;
    MirrorPlanes = nullptr;
    FreeInstanceRGBs();
    FreeInstanceModels();
    InstanceNum = 0;
    if (!keepReplay)
        RPL_DestroyReplayBuffer();
    PLR_LocalPlayer = nullptr;
    CAM_MainCamera = nullptr;
    CAM_WeaponCamera = nullptr;
    raceScene = nullptr;
    extern void FrClearSky();
    FrClearSky();
    FrClearAssetScope();
    FrRefreshAssetTextures();
    if (g_DesktopAudio)
        g_DesktopAudio->loadLevelEffects("");
    GameSettings.Paws = FALSE;
    Skybox = FALSE;
    raceLoaded = FALSE;
    raceLoading = false;
    FrBackdropRacing = FALSE;
    if (!FrBackdropKeepMenus) {
        g_pActiveStateEngine = nullptr;
        g_pMenuHeader->ClearMenuHeader();
    }
}
void FrLoadRace(FrontendScene& scene) {
    FrUnloadRace(scene);
    raceLoading = true;
    raceScene = &scene;
    if (fr_online::active())
        srand(StartData.Seed);
    extern void FrClearSky();
    FrClearSky();
    FrResetSoundTrace();
    if (GameSettings.GameType == GAMETYPE_TRAINING && !FrSplitStuntActive()) {
        void FrEnterStuntArena(long);
        FrEnterStuntArena(GameSettings.Level);
    }
    auto* level = GetLevelInfo(GameSettings.Level);
    FrSetAssetScope(level->szDir, GameSettings.Reversed);
    FrRefreshAssetTextures();
    LoadCurrentLevelInfo(level->szName, level->szDir, GameSettings.Reversed);
    FrFreeFrontendObjects();
    g_SoundEngine.StopAll();
    if (g_DesktopAudio)
        g_DesktopAudio->loadLevelEffects(level->szName);
    ReplayMode = GameSettings.GameType == GAMETYPE_REPLAY;
    FrRegisterRaceObjects();
    FrReleaseScenePhysics();
    std::string dir = FrPortableAssetPath(level->szDir);
    std::string base = dir + "/" + level->szName;
    strncpy(CurrentLevelInfo.szDir, dir.c_str(), MAX_PATH);
    scene.load(dir.c_str(), level->szName);
    FreeMirrorPlanes();
    MirrorPlanes = nullptr;
    MirrorPlaneNum = 0;
    SetMirrorParams();
    if (!LoadWorld(GetLevelFilename("w", FILENAME_MAKE_BODY)))
        throw std::runtime_error("Cannot load original race world");
    scene.bindOriginalWorld(&World);
    FrModelMeshFx = CheckModelMeshFx;
    FrDrawInstances = DrawInstances;
    FrLightVisibleCube = CheckCubeLight;
    FrCollectCubeLights = FrCollectCubeLightList;
    InitVisiBoxes();
    LoadVisiBoxes(GetLevelFilename("vis", FILENAME_MAKE_BODY));
    SetPermVisiBoxes();
    LoadMirrorPlanes(GetLevelFilename("rim", FILENAME_MAKE_BODY));
    MirrorWorldPolys();
    SetWorldMirror();
    for (int i = 0; i < 3; ++i) {
        char path[128];
        sprintf(path, "D:\\gfx\\fxpage%d.bmp", i + 1);
        LoadTextureClever(path, TPAGE_FX1 + i, 256, 256, 0, 1, FALSE);
    }
    LoadTextureClever("gfx/fr_font.bmp", TPAGE_FONT, 256, 256, 0, 1, FALSE);
    LoadTextureClever("gfx/spru.bmp", TPAGE_SPRU, 256, 256, 0, 1, FALSE);
    LoadTextureClever("gfx/shadow.bmp", TPAGE_SHADOW, 256, 256, 0, 1, FALSE);
    LoadTextureClever(CurrentLevelInfo.EnvStill, TPAGE_ENVSTILL, 256, 256, 0, 1, FALSE);
    LoadTextureClever(CurrentLevelInfo.EnvRoll, TPAGE_ENVROLL, 256, 256, 0, 1, FALSE);
    RenderSettings.NearClip = 4;
    RenderSettings.FarClip = CurrentLevelInfo.FarClip;
    RenderSettings.ZedDrawDist = RenderSettings.FarClip - RenderSettings.NearClip;
    RenderSettings.ZedFarDivDist = RenderSettings.FarClip / RenderSettings.ZedDrawDist;
    RenderSettings.ZedFarMulNear = RenderSettings.FarClip * RenderSettings.NearClip;
    SetFogVars(CurrentLevelInfo.FogStart, CurrentLevelInfo.VertFogStart, CurrentLevelInfo.VertFogEnd);
    FOG_COLOR(CurrentLevelInfo.FogColor);
    LEV_StartPos = GameSettings.Reversed ? CurrentLevelInfo.ReverseStartPos : CurrentLevelInfo.NormalStartPos;
    LEV_StartRot = GameSettings.Reversed ? CurrentLevelInfo.ReverseStartRot : CurrentLevelInfo.NormalStartRot;
    LEV_StartGrid =
        GameSettings.Reversed ? CurrentLevelInfo.ReverseStartGrid : CurrentLevelInfo.NormalStartGrid;
    if (!FrBackdropKeepMenus)
        g_pMenuHeader->ClearMenuHeader();
    CAI_InitTimeStep();
    ClearSkids();
    FrClearBoatWakes();
    InitJumpSparkOffsets();
    InitPickupArray();
    TotalStarNum = 0;
    ReplayID = MinReplayID = 0;
    FrLoadRaceObjects(base.c_str());
    LoadLevelFields();
    if (GameSettings.GameType == GAMETYPE_PRACTICE) {
        renderflags starFlags{};
        StarModelNum = LoadOneLevelModel(LEVEL_MODEL_STAR, FALSE, starFlags, 0);
        if (StarModelNum < 0)
            throw std::runtime_error("Cannot load practice star model");
        PracticeStarFlash = 0;
    }
    for (int i = 0; i < LIGHT_MAX; ++i) {
        auto* light = &Light[i];
        if (!light->Flag || (light->Flag & LIGHT_FLICKER))
            continue;
        if (light->Flag & LIGHT_FIXED) {
            AddPermLight(light);
            light->Flag &= ~LIGHT_FIXED;
        }
        AddPermLightInstance(light);
        if (!(light->Flag & LIGHT_MOVING))
            FreeLight(light);
    }
    ProcessLights();
    LoadTriggers(GetLevelFilename("tri", FILENAME_MAKE_BODY | FILENAME_GAME_SETTINGS));
    InitCameras();
    CAM_MainCamera = AddCamera(0, 0, 0, 0, CAMERA_FLAG_PRIMARY);
    FILE* cam = fopen(GetLevelFilename("cam", FILENAME_MAKE_BODY | FILENAME_GAME_SETTINGS), "rb");
    CAM_NCameraNodes = cam ? LoadCameraNodes(cam) : 0;
    if (cam)
        fclose(cam);
    PLR_LocalPlayer = nullptr;
    for (int i = 0; i < StartData.PlayerNum; ++i) {
        auto* p = InitOneStartingPlayer(&StartData.PlayerData[i]);
        if (i == StartData.LocalPlayerNum)
            PLR_LocalPlayer = p;
    }
    if (!PLR_LocalPlayer)
        throw std::runtime_error("Race has no local player");
    // Four Clockwork models retain separate shared texture pages and individual body colours.
    // Fill every LOD so distance changes cannot restore the default green colour.
    if (GameSettings.GameType == GAMETYPE_CLOCKWORK ||
        (ReplayMode && StartDataStorage.GameType == GAMETYPE_CLOCKWORK)) {
        for (long car = CARID_KEY1; car <= CARID_KEY4; ++car)
            LoadTextureClever(CarInfo[car].TPageFile, TPAGE_CAR_START + car - CARID_KEY1, 256, 256, 0,
                              CarTextureSet, TRUE);
        for (FrPlayer* player = PLR_PlayerHead; player; player = player->next) {
            const unsigned long tint = (rand() & 255) | ((rand() & 255) << 8) | ((rand() & 255) << 16);
            for (int lod = 0; lod < MAX_CAR_LOD; ++lod) {
                MODEL& body = player->carmodels.Model[CAR_MODEL_BODY][lod];
                for (long face = 0; face < body.PolyNum; ++face)
                    for (int corner = 0; corner < 4; ++corner)
                        memcpy(&body.PolyRGB[face].rgb[corner], &tint, sizeof(tint));
            }
        }
    }

    for (int i = 0; i < MAX_NUM_PLAYERS; ++i)
        FinishTable[i].Time = 0;
    InitConsole();
    LoadCountdownModels();
    LoadDrum();
    SetCameraSweep(CAM_MainCamera, PLR_LocalPlayer->ownedObject, 0);
    SetAllPlayerHandlersToDrop();
    AllPlayersReady = TRUE;
    GHO_GhostAllowed = FALSE;
    GameSettings.Paws = FALSE;
    ReachedEndOfReplay = FALSE;
    if (ReplayMode) {
        SetCameraRail(CAM_MainCamera, PLR_LocalPlayer->ownedObject, CAM_RAIL_DYNAMIC_MONO);
        if (!FrBenchmarkReplayActive()) GameSettings.NumberOfLaps = -1;
        if (!FrReplayPlaying()) {
            FrBenchmarkReplayInstall();
            RPL_InitReplay();
        }
        if (FrBenchmarkReplayActive()) {
            SetCameraFollow(CAM_MainCamera, PLR_LocalPlayer->ownedObject, CAM_FOLLOW_BEHIND);
            PLR_LocalPlayer->driverState.PreLap = FALSE;
        }
    } else {
        if (GameSettings.GameType != GAMETYPE_TESTDRIVE)
            RPL_CreateReplayBuffer(16 * 1024 * 1024);
        if (GameSettings.GameType == GAMETYPE_TESTDRIVE)
            InitGameTestDrive();
        else if (GameSettings.GameType == GAMETYPE_TRIAL)
            InitGameTrial();
        else if (GameSettings.GameType == GAMETYPE_PRACTICE || GameSettings.GameType == GAMETYPE_TRAINING)
            InitGamePractice();
        else
            InitGameSingle();
        if (GameSettings.GameType == GAMETYPE_TRIAL) {
            LoadTrackTimes(GameSettings.Level, GameSettings.Mirrored, GameSettings.Reversed);
            GHO_GhostDataExists = LoadGhostData();
            if (!GHO_GhostDataExists)
                ClearBestGhostData();
            InitBestGhostData();
            InitGhostData(PLR_LocalPlayer);
        }
    }
    ChampionshipEndMode = CHAMPIONSHIP_END_WAITING_FOR_FINISH;
    keepReplay = FALSE;
    if (GameSettings.AllowPickups)
        InitPickups();
    InitStars();
    InitPickupRaceWeightTables();
    GameLoopQuit = GAMELOOP_QUIT_OFF;
    GLP_TriggerGapCamera = FALSE;
    GLP_GapCameraTimer = TO_TIME(Real(-100));
    raceLoaded = TRUE;
    raceLoading = false;
    SetFadeEffect(FADE_UP);
    fr_online::raceLoaded();
    if (!FrBackdropKeepMenus) FrSplitRaceLoaded();
    FrReplayRaceLoaded();
    FrPlayLevelMusic(FALSE);
}
void FrReadRaceCamera();
static void FrUpdateBackdropRace();
void FrUpdateRace() {
    if (FrPhotoActive() && FrPhotoUpdate()) return;
    if (FrReplayPlaying()) { FrReplayUpdate(); return; }
    if (FrBackdropRacing) {
        FrUpdateBackdropRace();
        return;
    }
    FrUpdateDebugMovement();
    static fr::CpuProfile<7> updateTiming("raceUpdate", {"setup", "ai", "physics", "triggers", "timers", "sparks", "scene"});
    updateTiming.begin();
    fr_online::raceFrame();
    // engine gameloop: triggers use this stamp to maintain effects once per frame.
    ++FrameCount;
    FrReadRaceCamera();
    FrSplitUpdate();
    const bool cupFinished =
        GameSettings.GameType == GAMETYPE_CHAMPIONSHIP && PLR_LocalPlayer->RaceFinishTime;
    // Results use menu controls, independently of the saved driving bindings.
    if (PLR_LocalPlayer->RaceFinishTime && !g_pActiveStateEngine &&
        g_Controllers[0].dwMenuInput == MENU_INPUT_CODE_X_BUTTON)
        g_Controllers[0].dwMenuInput = MENU_INPUT_CODE_A_BUTTON;
    const auto menuInput = g_Controllers[0].dwMenuInput;
    if (cupFinished && ChampionshipEndMode == CHAMPIONSHIP_END_WAITING_FOR_FINISH &&
        (menuInput == MENU_INPUT_CODE_A_BUTTON || menuInput == MENU_INPUT_CODE_START_BUTTON ||
         menuInput == MENU_INPUT_CODE_B_BUTTON)) {
        // Finish the AI using the original distance-based results, then let
        // this same fresh confirmation open the standings. No pause engine
        // may own input until the championship reaches its menu state.
        if (!AllPlayersFinished)
            ForceAllCarFinish();
        ChampionshipEndMode = CHAMPIONSHIP_END_FINISHED;
    }
    const long allowPause =
        GameSettings.GameType != GAMETYPE_CHAMPIONSHIP ||
        (!cupFinished && ChampionshipEndMode == CHAMPIONSHIP_END_WAITING_FOR_FINISH && !AllPlayersFinished);
    const bool finishConfirm =
        PLR_LocalPlayer->RaceFinishTime && g_Controllers[0].dwMenuInput == MENU_INPUT_CODE_A_BUTTON;
    if (!g_pActiveStateEngine && PLR_LocalPlayer->RaceFinishTime &&
        (finishConfirm || g_Controllers[0].dwMenuInput == MENU_INPUT_CODE_START_BUTTON))
        fr_online::openFinishedReplayMenu();
    if (!FrSplitInput.racing && allowPause && !g_pActiveStateEngine &&
        (finishConfirm || g_Controllers[0].dwMenuInput == MENU_INPUT_CODE_START_BUTTON ||
         g_Controllers[0].dwMenuInput == MENU_INPUT_CODE_B_BUTTON)) {
        g_InGameMenuStateEngine.MakeActive(nullptr);
        GameSettings.Paws = TRUE;
        g_Controllers[0].dwMenuInput = MENU_INPUT_CODE_NONE;
    }
    extern unsigned long RealTimerDiff;
    RealTimerDiff = TimerDiff;
    RealTimeStep = TimeStep;
    Reset3dPolyList();
    ResetSemiList();
    // The objects that register mesh effects (water boxes, shockwaves, putty
    // bombs) are not processed during an offline pause, so keep last frame's
    // list: the effects stay visible, frozen in place.
    if (!GameSettings.Paws || fr_online::active())
        ResetMeshFxList();
    if ((!GameSettings.Paws || fr_online::active()) && fr_online::simulate() && !ReachedEndOfReplay) {
        UpdateDrum();
        ResetOilSlickList();
        updateTiming.mark(0);
        AI_ProcessAllAIs();
        updateTiming.mark(1);
        if (ReplayMode)
            ReplayPhysicsLoop();
        else
            DefaultPhysicsLoop();
        updateTiming.mark(2);
        if (testPiano)
            FrPianoTestFrame(testPiano);
        else
            CheckTriggers();
    }
    updateTiming.mark(3);
    if (!GameSettings.Paws && GHO_GhostAllowed && CountdownTime <= 0 &&
        PLR_LocalPlayer->type == PLAYER_LOCAL && !PLR_LocalPlayer->driverState.PreLap)
        StoreGhostData(&PLR_LocalPlayer->car);
    if (fr_online::simulate()) {
        UpdateRaceTimers();
        if ((!GameSettings.Paws || fr_online::active()) && (!fr_online::active() || fr_online::host()))
            UpdateAllPickups();
    }
    updateTiming.mark(4);
    if (!GameSettings.Paws)
        ProcessSparks();
    updateTiming.mark(5);
    fr_online::afterRaceFrame();
    {
        // An offline pause freezes the vehicles' moving parts (spinners,
        // propellers, ghost shimmer) along with the physics.
        const auto step = TimeStep;
        if (GameSettings.Paws && !fr_online::active())
            TimeStep = 0;
        BuildAllCarWorldMatrices();
        TimeStep = step;
    }
    ProcessLights();
    if (!GameSettings.Paws)
        ProcessTextureAnimations();
    WorldCubeCount = short(World.CubeNum);
    for (int i = 0; i < WorldCubeCount; ++i) {
        World.CubeList[i] = &World.Cube[i];
        World.Cube[i].MeshFxFlag = 0;
        World.Cube[i].Lit = 0;
    }
    for (int i = 0; i < WorldMeshFxCount; ++i)
        WorldMeshFx[i].Checker(WorldMeshFx[i].Data);
    // Offline pause freezes camera smoothing, collision offsets and timers too.
    // Passing a zero timestep still runs collision/position callbacks, so leave
    // the complete camera state untouched until the race resumes.
    if (!GameSettings.Paws || fr_online::active()) {
        const auto cameraStep = TimeStep;
        if (CAM_MainCamera->Type == CAM_SWEEP && (!fr_online::simulate() || GameSettings.Paws))
            TimeStep = 0;
        UpdateCamera(CAM_MainCamera);
        TimeStep = cameraStep;
        if (!FrSplitInput.racing) FrUpdateWeaponCamera();
        FrSplitUpdateCameras();
    }
    if (testWaterView) {
        auto* object = NextObjectOfType(OBJ_ObjectHead, OBJECT_TYPE_RIPPLE);
        while (object && !((RIPPLE_OBJ*)object->Data)->Dolphin)
            object = NextObjectOfType(object->next, OBJECT_TYPE_RIPPLE);
        if (object) {
            auto* ripple = (RIPPLE_OBJ*)object->Data;
            FrVector3 target = {{(ripple->Box.XMin + ripple->Box.XMax) * .5f,
                                 (ripple->Box.YMin + ripple->Box.YMax) * .5f,
                                 (ripple->Box.ZMin + ripple->Box.ZMax) * .5f}};
            CAM_MainCamera->SpecialFog = FALSE;
            SetFogVars(CurrentLevelInfo.FogStart, CurrentLevelInfo.VertFogStart, CurrentLevelInfo.VertFogEnd);
            CAM_MainCamera->WPos = target;
            CAM_MainCamera->WPos.v[Y] -= 800;
            CAM_MainCamera->WPos.v[Z] -= 1000;
            if (testWaterView == 2)
                target.v[Y] -= 1800;
            BuildLookMatrixForward(&CAM_MainCamera->WPos, &target, &CAM_MainCamera->WMatrix);
        }
    }
    if (testPiano)
        FrPianoTestCamera();
    if (testPickupView)
        for (auto& pickup : PickupArray)
            if (pickup.Mode == PICKUP_STATE_ACTIVE) {
                CAM_MainCamera->WPos = pickup.Pos;
                CAM_MainCamera->WPos.v[Y] -= 30;
                CAM_MainCamera->WPos.v[Z] -= 280;
                BuildLookMatrixForward(&CAM_MainCamera->WPos, &pickup.Pos, &CAM_MainCamera->WMatrix);
                break;
            }
    void FrCustomAnimationTestCamera();
    FrCustomAnimationTestCamera();
    void FrParticleTestCamera();
    FrParticleTestCamera();
    if (testFixedView) {
        CAM_MainCamera->WPos = testViewEye;
        BuildLookMatrixForward(&testViewEye, &testViewTarget, &CAM_MainCamera->WMatrix);
    }
    FrApplyDebugCamera();
    FrReplayRecordFrame();
    updateTiming.mark(6);
    updateTiming.end();
    SetViewport(0, 0, 640, 480, BaseGeomPers + CAM_MainCamera->Lens);
    SetCameraVisiMask(&CAM_MainCamera->WPos);
    SetCameraView(&CAM_MainCamera->WMatrix, &CAM_MainCamera->WPos, CAM_MainCamera->Shake);
}
void FrDrawRace() {
    const auto liveTimer = TimerCurrent;
    const auto liveStep = TimeStep;
    if (FrReplayPlaying()) { TimerCurrent = FrReplayVisualTime(); TimeStep = 0; }
    if (FrPhotoActive()) TimeStep = 0;
    FrUpdateHudSlide();
    static fr::CpuProfile<7> timing("raceDraw", {"objects", "transparency", "polys", "skids", "shadows", "sparks", "hud"});
    timing.begin();
    // Ground decals must precede particles: neither writes depth, so drawing
    // shadows last would darken sparks floating above the ground.
    FrDrawFrontendObjects();
    DrawAllPickups();
    if (!FrPhotoActive()) DrawCountdown();
    void DrawTarget(FrPlayer*);
    for (auto* player = PLR_PlayerHead; player; player = player->next)
        if (!FrPhotoActive() && player->type != PLAYER_NONE && player->type != PLAYER_GHOST && player->PickupTarget)
            DrawTarget(player);
    timing.mark(0);
    // Complete reflective floors, then sort windows together with all scene effects.
    FrBeginSceneEffects();
    if (!FrPhotoActive()) FrDrawRouteGuide();
    timing.mark(1);
    Draw3dPolyList();
    timing.mark(2);
    DrawSkidMarks();
    timing.mark(3);
    DrawAllCarShadows();
    timing.mark(4);
    // Bomb fireballs live in the semi list, not the spark pool. Composite
    // them after ground decals as well, otherwise shadows darken the fire.
    static fr::CpuProfile<5> effectsTiming("raceEffects", {"semi", "sparks", "trails", "flush", "weapon"});
    effectsTiming.begin();
    DrawSemiList();
    effectsTiming.mark(0);
    DrawSparks();
    effectsTiming.mark(1);
    DrawTrails();
    DrawDrum();
    if (GameSettings.GameType == GAMETYPE_PRACTICE && !FrPhotoActive())
        DrawPracticeStars();
    effectsTiming.mark(2);
    FrFlushSceneTransparency(); FrDrawFloatingOilSlicks();
    FrDrawBoatWakes(); FrDrawWhirlpools();
    effectsTiming.mark(3);
    if (raceScene && !FrPhotoActive())
        FrDrawWeaponCamera(*raceScene);
    effectsTiming.mark(4);
    effectsTiming.end();
    timing.mark(5);
    // Pause dialogs occupy the HUD area; keep race labels out of their tables.
    FrSetUiRendering(1);
    if (FrPhotoActive()) {
        FrPhotoDraw(); timing.mark(6); timing.end(); TimerCurrent = liveTimer; TimeStep = liveStep; return;
    }
    if (FrReplayPlaying()) FrReplayDraw();
    else DrawControlPanel();
    if (GameSettings.GameType == GAMETYPE_CHAMPIONSHIP &&
             ChampionshipEndMode == CHAMPIONSHIP_END_QUALIFIED) {
        void DrawChampionshipTable();
        DrawChampionshipTable();
    }
    FrDrawBattleBotDebug();
    FrDrawRaceDebug();
    fr_online::drawBattleNotice();
    if (GlobalPickupFlash)
        RenderGlobalPickupFlash();
    if (GameSettings.GameType == GAMETYPE_CHAMPIONSHIP) {
        const auto previousEndMode = ChampionshipEndMode;
        // The legacy global means "held", so one Enter used to traverse all
        // end screens. Advance only on the controller translator's fresh edge.
        const auto anyHeld = g_bAnyButtonPressed;
        g_bAnyButtonPressed = g_Controllers[0].dwMenuInput != MENU_INPUT_CODE_NONE;
        MaintainChampionshipEndScreens();
        g_bAnyButtonPressed = anyHeld;
        if (previousEndMode != ChampionshipEndMode &&
            (ChampionshipEndMode == CHAMPIONSHIP_END_FAILED || ChampionshipEndMode == CHAMPIONSHIP_END_MENU))
            g_Controllers[0].dwMenuInput = MENU_INPUT_CODE_NONE;
        if (ChampionshipEndMode == CHAMPIONSHIP_END_MENU && !g_pActiveStateEngine)
            g_InGameMenuStateEngine.MakeActive(nullptr);
        if (!g_pActiveStateEngine && ChampionshipEndMode == CHAMPIONSHIP_END_FAILED)
            g_pMenuHeader->HandleMenus();
    }
    if (g_pActiveStateEngine)
        g_pActiveStateEngine->Process();
    else if (g_pMenuHeader->activeMenu && !g_pMenuHeader->pendingMenu && !GameSettings.Paws)
        g_pMenuHeader->HandleMenus(); // Finish the original pause-menu exit animation.
    timing.mark(6);
    timing.end();
    TimerCurrent = liveTimer; TimeStep = liveStep;
}

// Menu background race: an unattended AI race with no input, HUD, pause or online traffic.
static void FrUpdateBackdropRace() {
    ++FrameCount;
    extern unsigned long RealTimerDiff;
    RealTimerDiff = TimerDiff;
    RealTimeStep = TimeStep;
    Reset3dPolyList();
    ResetSemiList();
    ResetMeshFxList();
    // A connected lobby does not own the race simulation yet. Keep its backdrop
    // alive until an actual multiplayer launch takes over the player/world data.
    const bool simulate = !fr_online::racing() && !FrSplitInput.racing;
    if (simulate) {
        UpdateDrum();
        ResetOilSlickList();
        AI_ProcessAllAIs();
        DefaultPhysicsLoop();
        CheckTriggers();
        UpdateRaceTimers();
        UpdateAllPickups();
        ProcessSparks();
    }
    BuildAllCarWorldMatrices();
    ProcessLights();
    if (simulate)
        ProcessTextureAnimations();
    WorldCubeCount = short(World.CubeNum);
    for (int i = 0; i < WorldCubeCount; ++i) {
        World.CubeList[i] = &World.Cube[i];
        World.Cube[i].MeshFxFlag = 0;
        World.Cube[i].Lit = 0;
    }
    for (int i = 0; i < WorldMeshFxCount; ++i)
        WorldMeshFx[i].Checker(WorldMeshFx[i].Data);
    const auto cameraStep = TimeStep;
    if (simulate)
        FrUpdateBackdropCamera();
    else
        TimeStep = 0;
    UpdateCamera(CAM_MainCamera);
    TimeStep = cameraStep;
    SetViewport(0, 0, 640, 480, BaseGeomPers + CAM_MainCamera->Lens);
    SetCameraVisiMask(&CAM_MainCamera->WPos);
    SetCameraView(&CAM_MainCamera->WMatrix, &CAM_MainCamera->WPos, CAM_MainCamera->Shake);
}
void FrDrawBackdropRace() {
    FrDrawFrontendObjects();
    DrawAllPickups();
    FrBeginSceneEffects();
    Draw3dPolyList();
    DrawSkidMarks();
    DrawAllCarShadows();
    DrawSemiList();
    DrawSparks();
    DrawTrails();
    DrawDrum();
    FrFlushSceneTransparency(); FrDrawFloatingOilSlicks();
    FrDrawBoatWakes(); FrDrawWhirlpools();
}

long GLP_TriggerGapCamera = FALSE;
REAL GLP_GapCameraTimer = 0;
FrMatrix3 GLP_GapCameraMat{};
DWORD g_dwLevelSoundsOffset = 42;

GAMELOOP_QUIT GameLoopQuit = GAMELOOP_QUIT_OFF;
BOOL g_bShowWinLoseSequence = FALSE;
long Skybox = FALSE, BlendSubtract = TRUE;
DWORD ServerID = 0;
void SendObjectData(OBJECT*) {}
void SendElectroPulseTheWorld(long) {}
void SendGotGlobal() {}
void SendTransferBomb(unsigned short, unsigned long, unsigned long) {}
void SendTransferFox(unsigned long, unsigned long) {}
void InitRemoteObjectData(OBJECT* pObj) {
    long i;

    pObj->OldDat = 0;
    pObj->Dat = 1;
    pObj->NewDat = 2;
    pObj->RemoteNStored = 0;

    for (i = 0; i < 3; i++) {
        pObj->RemoteData[i].NewData = FALSE;
        CopyVec(&pObj->body.Centre.Pos, &pObj->RemoteData[i].Pos);
        CopyVec(&pObj->body.Centre.Vel, &pObj->RemoteData[i].Vel);
        CopyVec(&pObj->body.AngVel, &pObj->RemoteData[i].AngVel);
        CopyQuat(&pObj->body.Centre.Quat, &pObj->RemoteData[i].Quat);
        pObj->RemoteData[i].Time = 0;
    }
}
extern WCHAR InitialMenuMessageString[256];
WCHAR InitialMenuMessageString[256];
void SetMenuMessage(WCHAR* message) {
    wcsncpy(InitialMenuMessageString, message, 256);
}

void FrDrawRaceBackdrop() {
    const long color =
        CAM_MainCamera->SpecialFog ? CAM_MainCamera->SpecialFogColor : CurrentLevelInfo.FogColor;
    FrSetBackgroundColor(color);
    FOG_COLOR(color);
    if (Skybox && !CAM_MainCamera->SpecialFog) {
        FOG_OFF();
        BLEND_OFF();
        RenderSkybox();
    }
}
void FrSplitDrawViews() {
    static fr::CpuProfile<6> timing("splitView", {"setup", "world", "objects", "transparent", "effects", "hud"});
    extern CAMERA* FrSplitCamera(int);
    extern FrPlayer* FrSplitPlayer(int);
    const float aspect = (4.f / 3.f) / FrHorizontalScale();
    const auto savedStep = TimeStep;
    const auto savedCameraCount = CameraCount;
    auto* main = CAM_MainCamera;
    auto* local = PLR_LocalPlayer;
    FrUpdateHudSlide();
    const bool vertical = FrSplitInput.count == 2 && FrSplitVertical;
    for (int i = 0; i < FrSplitInput.count; ++i) {
        timing.begin();
        const float width = FrSplitInput.count == 2 && !vertical ? 1.f : .5f;
        const float height = vertical ? 1.f : .5f;
        const float left = FrSplitInput.count == 2 && !vertical ? 0.f : (i % 2) * .5f;
        const float top = vertical ? 0.f : FrSplitInput.count == 2 ? i * .5f : (i / 2) * .5f;
        FrSetSceneViewport(left, top, width, height);
        FrSetSceneScissor(left * 640, top * 480, (left + width) * 640, (top + height) * 480);
        FrSetDisplayAspect(aspect * width / height);
        PLR_LocalPlayer = FrSplitPlayer(i);
        CAM_MainCamera = FrSplitCamera(i);
        if (i == 1 && testFixedSecondView) {
            CAM_MainCamera->WPos = testSecondEye;
            BuildLookMatrixForward(&testSecondEye, &testSecondTarget, &CAM_MainCamera->WMatrix);
        }
        CameraCount = char(CAM_MainCamera - Camera);
        FrSplitHudPlayer = i;
        TimeStep = i == 0 && !GameSettings.Paws ? savedStep : 0;
        Reset3dPolyList(); ResetSemiList();
        // Effects are registered once by simulation; evaluate their geometry for
        // each camera without discarding shockwaves, explosions or water effects.
        for (int cube = 0; cube < World.CubeNum; ++cube) {
            World.Cube[cube].MeshFxFlag = 0;
            World.Cube[cube].Lit = 0;
        }
        for (int effect = 0; effect < WorldMeshFxCount; ++effect)
            WorldMeshFx[effect].Checker(WorldMeshFx[effect].Data);
        SetViewport(0, 0, 640, 480, BaseGeomPers + CAM_MainCamera->Lens);
        SetCameraVisiMask(&CAM_MainCamera->WPos);
        SetCameraView(&CAM_MainCamera->WMatrix, &CAM_MainCamera->WPos, CAM_MainCamera->Shake);
        FrSetUiRendering(0);
        FrClearSceneRegion(unsigned(CurrentLevelInfo.FogColor));
        FrDrawRaceBackdrop();
        timing.mark(0);
        raceScene->draw();
        timing.mark(1);
        FrDrawFrontendObjects(); DrawAllPickups(); DrawCountdown();
        void DrawTarget(FrPlayer*);
        for (auto* player = PLR_PlayerHead; player; player = player->next)
            if (player->type != PLAYER_NONE && player->type != PLAYER_GHOST && player->PickupTarget)
                DrawTarget(player);
        timing.mark(2);
        FrBeginSceneEffects();
        timing.mark(3);
        FrDrawRouteGuide();
        Draw3dPolyList(); DrawSkidMarks(); DrawAllCarShadows(); DrawSemiList();
        DrawSparks(); DrawTrails(); DrawDrum();
        FrFlushSceneTransparency(); FrDrawFloatingOilSlicks();
        FrDrawBoatWakes(); FrDrawWhirlpools();
        timing.mark(4);
        FrSetUiRendering(1);
        TimeStep = GameSettings.Paws ? 0 : savedStep;
        DrawControlPanel();
        timing.mark(5);
        timing.end();
        WCHAR name[128]; swprintf(name, L"%S", PLR_LocalPlayer->PlayerName);
        g_pFont->DrawText(320, 8, 0xff000000 | FrHudRgb(), name, MENU_FONT_CENTER_X);
        if (GlobalPickupFlash) RenderGlobalPickupFlash();
        FrDrawResetFade(FROM_TIME(PLR_LocalPlayer->car.RepositionTimer));
    }
    TimeStep = savedStep; CameraCount = savedCameraCount;
    CAM_MainCamera = main; PLR_LocalPlayer = local; FrSplitHudPlayer = -1;
    FrSetSceneViewport(0, 0, 0, 0); FrClearSceneScissor(); FrSetDisplayAspect(aspect);
    if (FrSplitInput.count == 3) {
        FrSetSceneScissor(320, 240, 640, 480); FrClearSceneRegion(0x101018);
    }
    if (!vertical) {
        FrSetSceneScissor(0, 239, 640, 241); FrClearSceneRegion(0x101018);
    }
    if (FrSplitInput.count > 2 || vertical) {
        FrSetSceneScissor(319, 0, 321, 480); FrClearSceneRegion(0x101018);
    }
    FrClearSceneScissor();
    SetViewport(0, 0, 640, 480, BaseGeomPers + CAM_MainCamera->Lens);
    SetCameraView(&CAM_MainCamera->WMatrix, &CAM_MainCamera->WPos, 0);
    FrSetUiRendering(1);
    if (FrSplitChampionshipTableVisible()) {
        void DrawChampionshipTable(); DrawChampionshipTable();
        if (FrSplitResultsCanContinue())
            g_pFont->DrawText(320, 440, MENU_TEXT_RGB_NORMAL, L"Press Start to continue", MENU_FONT_CENTER_X);
    }
    if (FrSplitRaceResultsVisible()) {
        const float tableHeight = NumPlayers > 12 ? 45.f + 15.f * ((NumPlayers + 1) / 2)
                                                : 48.f + 20.f * StartData.PlayerNum;
        const float tableTop = (480.f - tableHeight) * .5f;
        FrDrawRaceResultsTable(tableTop - (NumPlayers > 12 ? 116.f : 150.f) + FrReplayResultsOffset());
        if (FrSplitResultsCanContinue() && !FrReplayResultsOpen())
            g_pFont->DrawText(320, tableTop + tableHeight + 16.f, MENU_TEXT_RGB_NORMAL,
                L"Press Start to continue", MENU_FONT_CENTER_X);
    }
    if (g_pActiveStateEngine) g_pActiveStateEngine->Process();
    else if (g_pMenuHeader->activeMenu) g_pMenuHeader->HandleMenus();
}
static void FrTestAiHandler(OBJECT* object) {
    const auto type = object->player->type;
    object->player->type = PLAYER_CPU;
    AI_CarAiHandler(object);
    object->player->type = type;
}
// Scripted integration driving uses the original CPU driver on the local car.
// It is only enabled by --test-menu and never by the interactive input path.
static long testWeapon = -1, testAmmo = 0;
void FrReadRaceControl(FrPlayer*);
void FrRaceTestAction(const char* action) {
    if (!strcmp(action, "TEST_UNLOCK_TRACK_VARIANTS")) {
        SetLevelMirrorAvailable(GameSettings.Level);
        SetLevelReverseAvailable(GameSettings.Level);
        SetLevelMirrorReverseAvailable(GameSettings.Level);
    }
    if (!strcmp(action, "TEST_SPLIT_BACKDROP_BOMB")) {
        OBJECT* bombObject = nullptr;
        for (auto* obj = OBJ_ObjectHead; obj; obj = obj->next)
            if (obj->Type == OBJECT_TYPE_PUTTYBOMB) { bombObject = obj; break; }
        if (!bombObject) throw std::runtime_error("Transition regression needs an armed bomb");
        const auto savedSplit = FrSplitInput;
        const auto savedBackdrop = FrBackdropRacing;
        // Reproduce the launch fade: split requested, but its cameras have not
        // been allocated and the outgoing world still owns the camera.
        FrSplitInput.active = FrSplitInput.racing = true;
        FrSplitInput.count = 4;
        FrBackdropRacing = TRUE;
        extern CAMERA* FrSplitCamera(int);
        for (int i = 0; i < 4; ++i)
            if (FrSplitCamera(i) != CAM_MainCamera)
                throw std::runtime_error("Backdrop effect accessed a future split camera");
        ((PUTTYBOMB_OBJ*)bombObject->Data)->Timer = 0;
        bombObject->player->car.WillDetonate = TRUE;
        PuttyBombHandler(bombObject);
        FrBackdropRacing = savedBackdrop;
        FrSplitInput = savedSplit;
        if (bombObject->aihandler == (AI_HANDLER)PuttyBombHandler)
            throw std::runtime_error("Transition bomb did not detonate");
        puts("PASS split launch: backdrop bomb detonated without accessing split cameras");
    }
    if (!strcmp(action, "NO_FRONTENDS")) {
        // Test the no-installed-frontend path without touching game files.
        for (long i = 0; i < GameSettings.LevelNum; ++i)
            if (GetLevelInfo(i)->TrackType == TRACK_TYPE_FRONTEND)
                GetLevelInfo(i)->TrackType = TRACK_TYPE_USER;
    }
    if (!strncmp(action, "TEST_SECOND_VIEW:", 17)) {
        if (sscanf(action + 17, "%f,%f,%f,%f,%f,%f", &testSecondEye.v[0], &testSecondEye.v[1], &testSecondEye.v[2],
                   &testSecondTarget.v[0], &testSecondTarget.v[1], &testSecondTarget.v[2]) != 6)
            throw std::runtime_error("Invalid second benchmark camera");
        testFixedSecondView = true;
    }
    if (!strncmp(action, "TEST_VIEW:", 10)) {
        if (sscanf(action + 10, "%f,%f,%f,%f,%f,%f", &testViewEye.v[0], &testViewEye.v[1], &testViewEye.v[2],
                   &testViewTarget.v[0], &testViewTarget.v[1], &testViewTarget.v[2]) != 6)
            throw std::runtime_error("Invalid benchmark camera");
        testFixedView = true;
    }
    if (!strcmp(action, "TEST_VIEW_OFF"))
        testFixedView = false;
    if (!strncmp(action, "TEST_WORLD_ENV:", 15))
        RenderSettings.Env = atoi(action + 15) != 0;
    if (!strcmp(action, "TEST_TRIAL_REPOSITION")) {
        void FrTestTrialReposition();
        FrTestTrialReposition();
    }
    if (!strcmp(action, "TEST_ROOF_DROP")) {
        auto& car = PLR_LocalPlayer->car;
        FrVector3 pos = car.Body->Centre.Pos;
        pos.v[Y] -= 200;
        FrMatrix3 mat;
        RotMatrixZ(&mat, .5f);
        SetCarPos(&car, &pos, &mat);
        SetVecZero(&car.Body->Centre.Vel);
        SetVecZero(&car.Body->AngVel);
        printf("ROOF initial y=%f hulls=%d spheres=%d file=%s\n", pos.v[Y], car.Body->CollSkin.NConvex,
               car.Body->CollSkin.NSpheres, CarInfo[car.CarType].CollFile);
    }

    if (!strcmp(action, "CHECK_FRUSTUM")) {
        const float scaleX = RenderSettings.MatScaleX / (RenderSettings.GeomScaleX * RenderSettings.GeomPers);
        const float scaleY = RenderSettings.MatScaleY / (RenderSettings.GeomScaleY * RenderSettings.GeomPers);
        if (fabs(scaleX / scaleY - FrHorizontalScale()) > 0.0001f || scaleX > 1.0001f || scaleY > 1.0001f ||
            fabs((scaleX > scaleY ? scaleX : scaleY) - 1.0f) > 0.0001f)
            throw std::runtime_error("Aspect correction cropped or stretched the baseline camera view");
        // Project points just inside and outside every screen edge back into the world.
        const float points[][2] = {{2, 240},   {638, 240}, {320, 2},   {320, 478},
                                   {-20, 240}, {660, 240}, {320, -20}, {320, 500}};
        for (int i = 0; i < 8; ++i) {
            FrVector3 eye, world;
            SetVector(&eye, (points[i][0] - RenderSettings.GeomCentreX) * 1000 / RenderSettings.MatScaleX,
                      (points[i][1] - RenderSettings.GeomCentreY) * 1000 / RenderSettings.MatScaleY, 1000);
            RotVector(&ViewCameraMatrix, &eye, &world);
            AddVector(&world, &ViewCameraPos, &world);
            const long outside =
                PlaneDist(&CameraPlaneLeft, &world) > 0 || PlaneDist(&CameraPlaneRight, &world) > 0 ||
                PlaneDist(&CameraPlaneTop, &world) > 0 || PlaneDist(&CameraPlaneBottom, &world) > 0;
            if (outside != (i >= 4))
                throw std::runtime_error("Camera culling does not match the rendered viewport");
        }
        printf("PASS viewport frustum edges\n");
    }
    if (!strcmp(action, "CHECK_ARROW_TIMING")) {
        const auto savedStep = TimeStep;
        const auto savedCount = PLR_LocalPlayer->TrackDirCount;
        const auto savedType = PLR_LocalPlayer->TrackDirType;
        const int rates[] = {30, 60, 144, 500, 1000, 2000};
        for (int rate : rates) {
            TimeStep = 1.0f / rate;
            PLR_LocalPlayer->TrackDirType = 0;
            PLR_LocalPlayer->TrackDirCount = TRACK_DIR_COUNT;
            for (int i = 0; i < rate / 2; ++i)
                DrawControlPanel();
            if (fabs(PLR_LocalPlayer->TrackDirCount - 280.0f) > 0.1f)
                throw std::runtime_error("Direction arrow timing depends on FPS");
            for (int i = 0; i < rate / 2; ++i)
                DrawControlPanel();
            if (PLR_LocalPlayer->TrackDirCount != 0)
                throw std::runtime_error("Direction arrow did not expire");
        }
        TimeStep = savedStep;
        PLR_LocalPlayer->TrackDirCount = savedCount;
        PLR_LocalPlayer->TrackDirType = savedType;
        printf("PASS direction arrow timing at 30 to 2000 FPS\n");
    }
    if (!strcmp(action, "CHECK_BATTLE_TIMING")) {
        if (fr_online::active() || FoxObj)
            throw std::runtime_error("Battle timing fixture requires an offline race without a fox");
        const auto savedStep = TimeStep;
        const auto savedDelta = FrWallTimerDiff;
        const auto savedTimer = PLR_LocalPlayer->BombTagTimer;
        const auto savedPause = GameSettings.Paws;
        TransferFox(nullptr, nullptr, PLR_LocalPlayer);
        for (int rate : {30, 60, 144, 500, 1000, 2000}) {
            PLR_LocalPlayer->BombTagTimer = BOMBTAG_MAX_TIME;
            TimeStep = 1.f / rate;
            unsigned long previous = 0;
            for (int frame = 1; frame <= rate * 2; ++frame) {
                const unsigned long elapsed = static_cast<unsigned long>(double(frame) * 1000 / rate);
                FrWallTimerDiff = elapsed - previous;
                previous = elapsed;
                AI_FoxHandler(FoxObj);
            }
            if (PLR_LocalPlayer->BombTagTimer != BOMBTAG_MAX_TIME - 2000)
                throw std::runtime_error("Battle countdown depends on FPS");
        }
        FrWallTimerDiff = 250;
        TimeStep = .05f;
        AI_FoxHandler(FoxObj);
        if (PLR_LocalPlayer->BombTagTimer != BOMBTAG_MAX_TIME - 2250)
            throw std::runtime_error("Battle countdown loses time during a slow frame");
        GameSettings.Paws = TRUE;
        AI_FoxHandler(FoxObj);
        if (PLR_LocalPlayer->BombTagTimer != BOMBTAG_MAX_TIME - 2250)
            throw std::runtime_error("Offline pause advances battle countdown");
        OBJ_FreeObject(FoxObj);
        FoxObj = nullptr;
        PLR_LocalPlayer->car.IsFox = FALSE;
        PLR_LocalPlayer->BombTagTimer = savedTimer;
        GameSettings.Paws = savedPause;
        TimeStep = savedStep;
        FrWallTimerDiff = savedDelta;
        printf("PASS Battle countdown at 30 to 2000 FPS, slow frames and pause\n");
    }
    if (!strcmp(action, "VIEW_BATTLE_ARROW")) {
        auto* target = PLR_PlayerHead == PLR_LocalPlayer ? PLR_PlayerHead->next : PLR_PlayerHead;
        if (!target)
            throw std::runtime_error("Battle arrow fixture needs another player");
        GameSettings.GameType = GAMETYPE_NETWORK_BATTLETAG;
        TransferFox(nullptr, nullptr, target);
    }
    if (!strcmp(action, "CHECK_DEBUG_SWITCH")) {
        auto pos = PLR_LocalPlayer->car.Body->Centre.Pos;
        FrDebugCommand("/switchcar volken", true);
        if (gTitleScreenVars.PlayerData[0].iCarNum != PLR_LocalPlayer->car.CarType)
            throw std::runtime_error("Debug car selection did not match the live car");
        extern const char* FrCarParameters(long);
        if (std::filesystem::path(FrCarParameters(PLR_LocalPlayer->car.CarType)).parent_path().filename() !=
            "volken")
            throw std::runtime_error("Debug switch did not load the requested car");
        for (int axis = 0; axis < 3; ++axis)
            if (pos.v[axis] != PLR_LocalPlayer->car.Body->Centre.Pos.v[axis])
                throw std::runtime_error("Debug switch moved the car");
        FrDebugCommand("/switchcar ../missing", true);
        if (std::filesystem::path(FrCarParameters(PLR_LocalPlayer->car.CarType)).parent_path().filename() !=
            "volken")
            throw std::runtime_error("Invalid debug command changed car");
        puts("PASS debug live car swap and invalid folder handling");
    }
    if (!strcmp(action, "FINISH_LOCAL_CUP")) {
        if (GameSettings.GameType != GAMETYPE_CHAMPIONSHIP)
            throw std::runtime_error("Cup fixture outside championship");
        PLR_LocalPlayer->car.Laps = StartData.Laps;
        SetPlayerFinished(PLR_LocalPlayer, 60000);
    }
    if (!strcmp(action, "PIANO_WHITE")) {
        testPiano = 1;
        FrPianoTestCamera();
        FrResetSoundTrace();
    }
    if (!strcmp(action, "PIANO_RELEASE"))
        testPiano = 2;
    if (!strcmp(action, "PIANO_WHITE_AGAIN"))
        testPiano = 1;
    if (!strcmp(action, "PIANO_BLACK")) {
        testPiano = 3;
        FrPianoTestCamera();
        FrResetSoundTrace();
    }
    if (!strcmp(action, "PIANO_BLACK_AGAIN"))
        testPiano = 3;
    if (!strncmp(action, "VIEW_PARTICLE:", 14)) {
        void FrParticleTestView(int);
        FrParticleTestView(atoi(action + 14));
    }
    if (!strcmp(action, "VIEW_BUBBLES")) {
        void FrParticleTestView(int);
        FrParticleTestView(2);
    }
    if (!strcmp(action, "WET_SURFACE")) {
        void FrParticleTestView(int);
        FrParticleTestView(-2);
        NEWCOLLPOLY* wet = nullptr;
        float area = 0;
        for (int i = 0; i < COL_NWorldCollPolys; ++i) {
            auto& p = COL_WorldCollPoly[i];
            auto& b = p.BBox;
            float a = (b.XMax - b.XMin) * (b.ZMax - b.ZMin);
            if (p.Material == 21 && p.Plane.v[Y] < -.99f && a > area) {
                wet = &p;
                area = a;
            }
        }
        if (!wet)
            throw std::runtime_error("No test puddle surface");
        auto& b = wet->BBox;
        FrVector3 pos = {{(b.XMin + b.XMax) * .5f, b.YMin - 50, (b.ZMin + b.ZMax) * .5f}};
        SetCarPos(&PLR_LocalPlayer->car, &pos, &Identity);
        PLR_LocalPlayer->controlHandler = (CTRL_HANDLER)FrReadRaceControl;
        PLR_LocalPlayer->ownedObject->aihandler = (AI_HANDLER)AI_LocalAiHandler;
    }
    if (!strcmp(action, "VIEW_WINDOW")) {
        void FrParticleTestView(int);
        FrParticleTestView(-3);
    }
    if (!strcmp(action, "VIEW_STEAM")) {
        void FrParticleTestView(int);
        FrParticleTestView(4);
    }
    if (!strcmp(action, "VIEW_POPCORN")) {
        void FrParticleTestView(int);
        FrParticleTestView(3);
    }
    if (!strcmp(action, "VIEW_PICKUP"))
        testPickupView = 1;
    if (!strcmp(action, "VIEW_WATER"))
        testWaterView = TRUE;
    if (!strcmp(action, "VIEW_SKY"))
        testWaterView = 2;
    if (!strcmp(action, "FINISH_REVERSE"))
        for (int i = 0; i < StartData.PlayerNum; ++i) {
            Players[i].car.Laps = StartData.Laps;
            SetPlayerFinished(&Players[i], 60000 + (StartData.PlayerNum - i) * 1000);
        }
    if (!strcmp(action, "FINISH_LONG_NAMES")) {
        strcpy(Players[0].PlayerName, "WWWWWWWWWWWWWWWW");
        strcpy(Players[1].PlayerName, "SixteenCharacter");
        for (int i = 0; i < StartData.PlayerNum; ++i) {
            Players[i].car.Laps = StartData.Laps;
            SetPlayerFinished(&Players[i], 60000 + i * 1000);
        }
    }
    if (!strcmp(action, "FINISH_RACE")) {
        for (int i = 0; i < StartData.PlayerNum; ++i) {
            Players[i].car.Laps = StartData.Laps;
            SetPlayerFinished(&Players[i], 60000 + i * 1000);
        }
        SetConsoleMessage(TEXT_TABLE(TEXT_PRESS_START_TO_CONTINUE), NULL, MENU_COLOR_ORANGE,
                          MENU_COLOR_WHITE, 10, CONSOLE_MESSAGE_FOREVER);
    }
    if (!strncmp(action, "FINISH_POSITION_", 16)) {
        const int position = atoi(action + 16);
        if (position < 1 || position > 16 || !PLR_LocalPlayer->RaceFinishTime)
            throw std::runtime_error("Invalid finish-position screenshot fixture");
        PLR_LocalPlayer->RaceFinishPos = position - 1;
    }
    if (!strcmp(action, "DEBUG_FINISH_RACE")) {
        PLR_LocalPlayer->RacePosition = 0;
        for (int i = 1; i < StartData.PlayerNum; ++i)
            Players[i].RacePosition = StartData.PlayerNum - i;
        FrDebugCommand("/finishrace invalid", true);
        FrDebugCommand("/finishrace", false);
        if (PLR_LocalPlayer->RaceFinishTime)
            throw std::runtime_error("Invalid finish command changed race results");
        FrDebugCommand("/finishrace", true);
        for (int i = 0; i < StartData.PlayerNum; ++i)
            if (!Players[i].RaceFinishTime || Players[i].RaceFinishPos != Players[i].RacePosition)
                throw std::runtime_error("Debug finish did not preserve race standings");
        const auto time = PLR_LocalPlayer->RaceFinishTime;
        FrDebugCommand("/finishrace", true);
        if (PLR_LocalPlayer->RaceFinishTime != time)
            throw std::runtime_error("Repeated finish command changed results");
    }
    if (!strcmp(action, "FINISH_CUP")) {
        if (GameSettings.GameType != GAMETYPE_CHAMPIONSHIP)
            throw std::runtime_error("Cup fixture outside championship");
        for (int i = 0; i < StartData.PlayerNum; ++i) {
            Players[i].car.Laps = StartData.Laps;
            SetPlayerFinished(&Players[i], 60000 + i * 1000);
        }
    }
    if (!strcmp(action, "LOSE_CUP") || !strcmp(action, "LOSE_CUP_LAST")) {
        if (!strcmp(action, "LOSE_CUP_LAST"))
            CupTable.TriesLeft = 0;
        for (int i = 1; i < StartData.PlayerNum; ++i) {
            Players[i].car.Laps = StartData.Laps;
            SetPlayerFinished(&Players[i], 60000 + i * 1000);
        }
        Players[0].car.Laps = StartData.Laps;
        SetPlayerFinished(&Players[0], 90000);
    }
    if (!strcmp(action, "COLLECT_STAR")) {
        auto* star = NextObjectOfType(OBJ_ObjectHead, OBJECT_TYPE_STAR);
        if (!star)
            throw std::runtime_error("No collectible star on level");
        auto box = PLR_LocalPlayer->car.BBox;
        PLR_LocalPlayer->car.BBox = star->body.CollSkin.BBox;
        AI_StarHandler(star);
        PLR_LocalPlayer->car.BBox = box;
    }
    if (!strcmp(action, "HOLD_ROCKET"))
        GivePickupToPlayer(PLR_LocalPlayer, PICKUP_TYPE_FIREWORK);
    if (!strcmp(action, "FIRE"))
        PLR_LocalPlayer->controls.digital |= CTRL_FIRE;
    if (!strcmp(action, "ZAP"))
        ElectroPulseTheWorld(-1);
    if (!strcmp(action, "DRIVE")) {
        PLR_LocalPlayer->controlHandler = (CTRL_HANDLER)FrReadRaceControl;
        PLR_LocalPlayer->ownedObject->aihandler = (AI_HANDLER)AI_LocalAiHandler;
    }
    if (!strncmp(action, "TEST_LEVEL:", 11)) {
        long level = GetLevelNum(const_cast<char*>(action + 11));
        if (level < 0)
            throw std::runtime_error("Unknown transition test track");
        strcpy(StartData.LevelDir, GetLevelInfo(level)->szDir);
        GameSettings.RandomTrack = FALSE;
        GameLoopQuit = GAMELOOP_QUIT_RESTART;
    }
    if (!strcmp(action, "RETURN_FRONTEND"))
        GameLoopQuit = GAMELOOP_QUIT_FRONTEND;
    if (!strcmp(action, "REPLAY"))
        GameLoopQuit = GAMELOOP_QUIT_REPLAY;
    if (!strncmp(action, "WEAPON:", 7)) {
        long type = atoi(action + 7);
        if (type < 0 || type >= PICKUP_NTYPES)
            throw std::runtime_error("Invalid test weapon");
        GivePickupToPlayer(PLR_LocalPlayer, type);
        testWeapon = type;
        testAmmo = PLR_LocalPlayer->PickupNum;
        if (PLR_LocalPlayer->PickupNum)
            PLR_LocalPlayer->controls.digital |= CTRL_FIRE;
        printf("WEAPON fire %ld\n", type);
    }
    if (!strcmp(action, "TRIAL_HUD") || !strcmp(action, "TRIAL_HUD_NEGATIVE")) {
        SetSecretBeatTimeTrial(GameSettings.Level);
        extern long ChallengeFlash;
        ChallengeFlash = 192;
        PLR_LocalPlayer->DisplaySplitCount = 4;
        PLR_LocalPlayer->DisplaySplitTime = !strcmp(action, "TRIAL_HUD_NEGATIVE") ? -1234 : 1234;
    }
    if (!strcmp(action, "PLATFORM_RIDE") || !strcmp(action, "PLATFORM_DROP") ||
        !strcmp(action, "PLATFORM_NEXT")) {
        void FrStartPlatformRideTest(long);
        FrStartPlatformRideTest(!strcmp(action, "PLATFORM_NEXT") ? 2 : !strcmp(action, "PLATFORM_DROP"));
    }
    if (!strcmp(action, "CUSTOM_VIEW")) {
        void FrCustomAnimationTestView();
        FrCustomAnimationTestView();
    }
    if (!strcmp(action, "AUTODRIVE")) {
        PLR_LocalPlayer->controlHandler = (CTRL_HANDLER)CAI_Process;
        PLR_LocalPlayer->ownedObject->aihandler = (AI_HANDLER)FrTestAiHandler;
    }
}
void FrRaceCheck(const char* label) {
    if (!strcmp(label, "race-variants-normal") || !strcmp(label, "race-variants-both")) {
        const bool enabled = !strcmp(label, "race-variants-both");
        if ((GameSettings.Mirrored != FALSE) != enabled || (GameSettings.Reversed != FALSE) != enabled)
            throw std::runtime_error("Next race track variants were not applied or cancelled correctly");
        printf("PASS next race variants: mirror=%ld reverse=%ld\n", GameSettings.Mirrored, GameSettings.Reversed);
    }
    if (!strncmp(label, "aspenside-", 10)) {
        const bool repeat = strcmp(label, "aspenside-other-track") != 0;
        for (int page : {6, 8})
            if (!TexInfo[page].Texture || TexInfo[page].Texture->repeat != (repeat != 0))
                throw std::runtime_error("Track texture addressing missing or leaked across tracks");
    }
    static long newRaceOriginalCar = -1, newRaceExpectedCar = -1;
    if (!strcmp(label, "race-new-original")) {
        newRaceOriginalCar = StartData.PlayerData[StartData.LocalPlayerNum].CarType;
        newRaceExpectedCar = NextValidCarType(newRaceOriginalCar);
    }
    if (!strcmp(label, "race-new-cancelled") &&
        (GameSettings.Paws || StartData.PlayerNum != 8 || StartData.Laps != 3 ||
         PLR_LocalPlayer->car.CarType != newRaceOriginalCar ||
         StartData.PlayerData[StartData.LocalPlayerNum].CarType != newRaceOriginalCar ||
         GetLevelNum(StartData.LevelDir) != LEVEL_NEIGHBOURHOOD1))
        throw std::runtime_error("Cancelling New Race changed the current race");
    if (!strcmp(label, "race-new-configured") &&
        (StartData.PlayerNum != 9 || StartData.Laps != 4 || GameSettings.AllowPickups ||
         PLR_LocalPlayer->car.CarType != newRaceExpectedCar ||
         StartData.PlayerData[StartData.LocalPlayerNum].CarType != newRaceExpectedCar ||
         GameSettings.Paws || GetLevelNum(StartData.LevelDir) == LEVEL_NEIGHBOURHOOD1))
        throw std::runtime_error("New Race did not apply the selected track and race settings");
    if (!strcmp(label, "race-new-configured")) {
        extern long FrSingleSameCar, FrSingleBotRating;
        for(int i=0;i<StartData.PlayerNum;++i) {
            const auto& bot=StartData.PlayerData[i];
            if(bot.PlayerType!=PLAYER_CPU) continue;
            if(FrSingleSameCar ? bot.CarType!=PLR_LocalPlayer->car.CarType :
               FrResolveBotRating(FrSingleBotRating,PLR_LocalPlayer->car.CarType)>=0 && CarInfo[bot.CarType].Rating!=FrResolveBotRating(FrSingleBotRating,PLR_LocalPlayer->car.CarType))
                throw std::runtime_error("Next Race bot car rules were not applied");
        }
        puts("PASS Next Race bot car rules");
    }
    static CAMERA pausedCamera;
    if (!strcmp(label, "race-pause-camera-begin")) {
        if (!GameSettings.Paws)
            throw std::runtime_error("Camera regression requires a paused race");
        pausedCamera = *CAM_MainCamera;
        FrDebugCommand("/pickup firework 99", true);
    }
    if (!strcmp(label, "race-pause-camera-end")) {
        printf("Pause camera: paused=%ld ammo=%ld timer=%f/%f position=%f,%f,%f / %f,%f,%f matrix=%d\n",
               GameSettings.Paws, long(PLR_LocalPlayer->PickupNum), pausedCamera.Timer, CAM_MainCamera->Timer,
               pausedCamera.WPos.v[0], pausedCamera.WPos.v[1], pausedCamera.WPos.v[2],
               CAM_MainCamera->WPos.v[0], CAM_MainCamera->WPos.v[1], CAM_MainCamera->WPos.v[2],
               memcmp(&pausedCamera.WMatrix, &CAM_MainCamera->WMatrix, sizeof(FrMatrix3)));
        if (!GameSettings.Paws || PLR_LocalPlayer->PickupNum != 99 ||
            memcmp(&pausedCamera.WPos, &CAM_MainCamera->WPos, sizeof(FrVector3)) ||
            memcmp(&pausedCamera.WMatrix, &CAM_MainCamera->WMatrix, sizeof(FrMatrix3)) ||
            pausedCamera.Timer != CAM_MainCamera->Timer)
            throw std::runtime_error("Paused camera moved while granting debug rockets");
    }
    if (!strcmp(label, "race-debug-noclip-hold"))
        FrDebugCommand("/noclip on", true);
    if (!strcmp(label, "race-debug-noclip-end")) {
        auto* o = PLR_LocalPlayer->ownedObject;
        if (o->movementHandler || o->collisionHandler || o->body.CollSkin.AllowWorldColls ||
            o->body.CollSkin.AllowObjColls)
            throw std::runtime_error("Noclip physics reactivated");
        FrDebugCommand("/noclip off", true);
    }
    if (!strcmp(label, "race-debug-reset")) {
        if (FrDebugDrivingSuppressed())
            throw std::runtime_error("Debug movement survived race reload");
        for (int i = 0; i < MAX_NUM_PLAYERS; ++i)
            if (FrDebugBotRemoved(i))
                throw std::runtime_error("Retired bot slot survived race reload");
    }
    if (!strcmp(label, "race-debug-tools")) {
        auto* o = PLR_LocalPlayer->ownedObject;
        auto move = o->movementHandler;
        auto coll = o->CollType;
        FrDebugCommand("/noclip on", true);
        FrUpdateDebugMovement();
        if (!FrDebugDrivingSuppressed() || o->movementHandler || o->body.CollSkin.AllowWorldColls ||
            o->body.CollSkin.AllowObjColls)
            throw std::runtime_error("Noclip left physics enabled");
        FrDebugCommand("/noclip off", true);
        if (FrDebugDrivingSuppressed() || o->movementHandler != move || o->CollType != coll)
            throw std::runtime_error("Noclip did not restore physics");
        FrDebugCommand("/freecam on", true);
        FrApplyDebugCamera();
        if (!FrDebugDrivingSuppressed())
            throw std::runtime_error("Freecam did not suppress car input");
        FrDebugCommand("/freecam off", true);
        FrDebugCommand("/removebot all", true);
        if (NumPlayers != 1 || PLR_PlayerHead != PLR_LocalPlayer || PLR_PlayerTail != PLR_LocalPlayer)
            throw std::runtime_error("Removed bots remain in the race");
        FrDebugCommand("/addbot 2", true);
        if (NumPlayers != 3)
            throw std::runtime_error("Bots were not added");
        int bot = -1;
        for (int i = 0; i < MAX_NUM_PLAYERS; ++i)
            if (FrDebugIsBot(i)) {
                bot = i;
                break;
            }
        FrDebugCommand("/botpickup " + std::to_string(bot) + " fireworks 99", true);
        if (Players[bot].PickupNum != 99 || Players[bot].PickupType != PICKUP_TYPE_FIREWORKPACK)
            throw std::runtime_error("Bot pickup grant failed");
        FrDebugCommand("/removebot " + std::to_string(bot), true);
        if (!FrDebugBotRemoved(bot) || NumPlayers != 2 || Players[bot].ownedObject->flag.Draw ||
            Players[bot].ownedObject->movementHandler)
            throw std::runtime_error("Bot removal failed");
        FrDebugCommand("/addbot 1", true);
        if (!FrDebugIsBot(bot) || NumPlayers != 3 || !Players[bot].ownedObject->flag.Draw)
            throw std::runtime_error("Bot slot reuse failed");
        FrDebugCommand("/botpickup " + std::to_string(bot) + " fireworks 99", true);
        FrDebugCommand("/botpaths on", true);
        FrDebugCommand("/botpickups on", true);
    }
    if (!strcmp(label, "race-console-pickup")) {
        const char* names[] = {"shockwave", "firework", "fireworks", "bomb",  "waterbomb", "electropulse",
                               "oil",       "ball",     "turbo",     "clone", "global"};
        for (int i = 0; i < PICKUP_NTYPES; ++i) {
            FrDebugCommand(std::string("/pickup ") + names[i] + " 99", true);
            if (PLR_LocalPlayer->PickupType != i || PLR_LocalPlayer->PickupNum != 99 ||
                PLR_LocalPlayer->PickupCycleSpeed)
                throw std::runtime_error("Console pickup type/count did not apply");
        }
        FrDebugCommand("/pickup FiReWoRkPaCk 1", true);
        for (const char* invalid : {"/pickup oil 100", "/pickup oil 0", "/pickup oil -1", "/pickup oil 2x",
                                    "/pickup oil 99999999999999999999", "/pickup missing 5", "/pickup oil",
                                    "/pickup oil 4 extra"}) {
            FrDebugCommand(invalid, true);
            if (PLR_LocalPlayer->PickupType != PICKUP_TYPE_FIREWORKPACK || PLR_LocalPlayer->PickupNum != 1)
                throw std::runtime_error("Invalid console pickup changed inventory");
        }
        FrDebugCommand("/pickup oil 99", false);
        if (PLR_LocalPlayer->PickupNum != 1)
            throw std::runtime_error("Pickup grant allowed outside race");
        FrDebugCommand("/pickup oil 99", true);
        FirePlayerWeapon(PLR_LocalPlayer->ownedObject);
        if (PLR_LocalPlayer->PickupNum != 98)
            throw std::runtime_error("Granted pickup did not consume one charge");
    }
    if (!strcmp(label, "race-right-car")) {
        void FrCheckCarRighting();
        FrCheckCarRighting();
    }
    if (!strcmp(label, "race-yaw-steering")) {
        void FrCheckYawSteering();
        FrCheckYawSteering();
    }
    if (!strcmp(label, "race-options-complete")) {
        const long expected[] = {TEXT_GAMESETTINGS, TEXT_AUDIOSETTINGS, TEXT_VIDEOSETTINGS,
                                 TEXT_CONTROLLERSETTINGS};
        if (g_pMenuHeader->menuItemCount != 4)
            throw std::runtime_error("Race Options must expose exactly four settings pages");
        for (int i = 0; i < 4; ++i) {
            const auto* item = g_pMenuHeader->menuItems[i];
            if (item->TextIndex != expected[i] || !(item->ActiveFlags & MENU_ITEM_SELECTABLE))
                throw std::runtime_error("Race Options entry missing or disabled");
        }
    }
    if (!strcmp(label, "race-options-controls") || !strcmp(label, "race-options-video")) {
        extern MENU FrControlsMenu, FrVideoMenu;
        if (g_pMenuHeader->activeMenu !=
            (!strcmp(label, "race-options-controls") ? &FrControlsMenu : &FrVideoMenu))
            throw std::runtime_error("Race Options opened a legacy settings page");
    }
    if (!strcmp(label, "race-options-resumed") && (GameSettings.Paws || g_pActiveStateEngine))
        throw std::runtime_error("Options did not return to the running race");
    if (!strncmp(label, "race-route-", 11)) {
        FrCheckRouteGuideStability();
        extern unsigned FrRouteGuideDrawnArrows;
        const bool off = !strcmp(label, "race-route-off");
        if ((off && (FrRouteGuideEnabled || FrRouteGuideDrawnArrows)) ||
            (!off && (!FrRouteGuideEnabled || !FrRouteGuideDrawnArrows)))
            throw std::runtime_error("Route arrow visibility mismatch");
        if (!strcmp(label, "race-route-cyan") && FrRouteGuideColor != 1)
            throw std::runtime_error("Route arrow color menu did not update");
        printf("PASS route guide: enabled=%ld color=%ld arrows=%u\n", FrRouteGuideEnabled, FrRouteGuideColor,
               FrRouteGuideDrawnArrows);
    }
    if (!strcmp(label, "race-wet-spray")) {
        void FrCheckWetParticles();
        FrCheckWetParticles();
    }
    if (!strncmp(label, "race-world-env", 14)) {
        extern unsigned FrWorldEnvironmentFaces;
        if (!FrWorldEnvironmentFaces)
            throw std::runtime_error("Reflective world surfaces have no environment pass");
        printf("PASS world environment: %u visible polygons\n", FrWorldEnvironmentFaces);
    }

    if (!strncmp(label, "race-roof-", 10)) {
        auto& car = PLR_LocalPlayer->car;
        auto& b = *car.Body;
        if (!CarInfo[car.CarType].CollFile[0] || b.CollSkin.NConvex < 1 || b.CollSkin.NSpheres < 1 ||
            !b.CollSkin.WorldSphere || !b.CollSkin.WorldConvex)
            throw std::runtime_error("Car body collision file was lost or not loaded");
        if (strstr(CarInfo[car.CarType].CollFile, "badbis") &&
            (b.CollSkin.NConvex != 1 || b.CollSkin.Convex[0].NFaces != 48 || b.CollSkin.NSpheres != 19))
            throw std::runtime_error("Bad Bison collision geometry is incomplete");
        if (!strcmp(label, "race-roof-drop")) {
            float bottom = -100000;
            for (int i = 0; i < b.CollSkin.NSpheres; ++i) {
                auto& sphere = b.CollSkin.WorldSphere[i];
                bottom = (std::max)(bottom, sphere.Pos.v[Y] + sphere.Radius);
            }
            // nhood1's starting straight has a horizontal floor at Y=100.
            if (bottom < 98 || bottom > 102 || b.Centre.WMatrix.mv[U].v[Y] > -.8f ||
                fabsf(b.Centre.Vel.v[Y]) > 20)
                throw std::runtime_error("Inverted car did not settle on its roof collision spheres");
        }
        printf("PASS roof collision: %d hulls, %d spheres, height %.3f\n", b.CollSkin.NConvex,
               b.CollSkin.NSpheres, b.Centre.Pos.v[Y]);
    }

    if (!strncmp(label, "race-spa-grid", 13)) {
        int count = 0;
        for (auto* racer = PLR_PlayerHead; racer; racer = racer->next) {
            FrVector3 expected;
            FrMatrix3 matrix;
            GetCarStartGrid(StartData.PlayerData[racer->Slot].GridNum, &expected, &matrix);
            auto& actual = racer->car.Body->Centre.Pos;
            float dx = actual.v[X] - expected.v[X], dz = actual.v[Z] - expected.v[Z];
            if (dx * dx + dz * dz > 2500)
                throw std::runtime_error("Spa car moved away from its starting slot before countdown");
            for (auto* other = racer->next; other; other = other->next) {
                FrVector3 delta;
                VecMinusVec(&actual, &other->car.Body->Centre.Pos, &delta);
                if (DotProduct(&delta, &delta) < 10000)
                    throw std::runtime_error("Spa starting cars overlap");
            }
            ++count;
        }
        if (count != StartData.PlayerNum)
            throw std::runtime_error("Spa starting field incomplete");
        printf("PASS Spa grid %ld: %d separate cars at their assigned starting slots\n", LEV_StartGrid,
               count);
    }

    if (!strncmp(label, "race-tail-", 10)) {
        void FrCheckAnimatedTrackTextures();
        FrCheckAnimatedTrackTextures();
    }
    if (!strncmp(label, "race-fairground", 15)) {
        void FrTestTrackObjectSounds();
        FrTestTrackObjectSounds();
    }

    if (!strncmp(label, "race-fairground", 15)) {
        void FrCheckFairground();
        FrCheckFairground();
    }
    if (!strcmp(label, "race-platform-driven")) {
        void FrCheckPlatformRide(long);
        FrCheckPlatformRide(2);
    }
    if (!strcmp(label, "race-platform-baseline") || !strcmp(label, "race-platform-cycle")) {
        void FrCheckPlatformRide(long);
        FrCheckPlatformRide(!strcmp(label, "race-platform-baseline"));
    }
    if (!strcmp(label, "race-custom-animation")) {
        void FrCheckCustomAnimations();
        FrCheckCustomAnimations();
    }
    if (!strncmp(label, "race-spring-petals", 18)) {
        void FrCheckSpringPetals();
        FrCheckSpringPetals();
    }
    if (!strcmp(label, "race-cup-local-finish") && (!PLR_LocalPlayer->RaceFinishTime || AllPlayersFinished))
        throw std::runtime_error("Fixture must finish only the local driver");

    if (!strncmp(label, "race-piano-", 11))
        FrCheckPianoTest(label);
    if (!strcmp(label, "race-star-flash") && GlobalPickupFlash <= 0)
        throw std::runtime_error("Global pickup flash did not activate through weapon control");
    if (!strcmp(label, "race-star-recovered") && GlobalPickupFlash != 0)
        throw std::runtime_error("Global pickup flash did not finish");
    if (!strcmp(label, "race-garden-render") || !strcmp(label, "race-museum-render")) {
        void FrCheckSceneRendering(bool);
        FrCheckSceneRendering(!strcmp(label, "race-garden-render"));
    }
    if (!strcmp(label, "race-results-visible")) {
        if (!PLR_LocalPlayer->RaceFinishTime || !FinishTable[0].Time || g_pMenuHeader->activeMenu ||
            g_pActiveStateEngine || GameSettings.Paws)
            throw std::runtime_error("Race results hidden after pause/resume");
    }
    if (!strcmp(label, "race-started")) {
        FrExpectSound(EFFECT_Countdown, 22050, 127, FALSE, 3);
        FrExpectSound(EFFECT_Countdown, 31000, 127, FALSE, 1);
        FrExpectSound(EFFECT_Countdown, 37000, 127, FALSE, 1);
    }
    auto* p = PLR_LocalPlayer;
    auto& pos = p->car.Body->Centre.Pos;
    if (!strcmp(label, "race-school-start")) {
        const auto& p = PLR_LocalPlayer->car.Body->Centre.Pos;
        if (strcmp(CurrentLevelInfo.szName, "schoolstunt") || LEV_StartPos.v[X] != 8900 ||
            LEV_StartPos.v[Y] != 400 || LEV_StartPos.v[Z] != 5550 || LEV_StartRot != .25f ||
            (std::abs)(p.v[X] - 8900) > 200 || (std::abs)(p.v[Z] - 5550) > 200 ||
            strcmp(CurrentLevelInfo.Mp3, "levels\\schoolstunt\\custom\\music\\"))
            throw std::runtime_error("School stunt arena spawn or music differs from its INF");
        if (!g_DesktopAudio || !strstr(g_DesktopAudio->musicSource(), "Liveset.ogg"))
            throw std::runtime_error("School arena fell back instead of playing its own music");
        printf("PASS School stunt spawn: %.1f %.1f %.1f, music %s\n", p.v[X], p.v[Y], p.v[Z],
               CurrentLevelInfo.Mp3);
    }
    if (!strcmp(label, "race-star-collected") &&
        ((GameSettings.GameType == GAMETYPE_PRACTICE && !IsSecretFoundPractiseStars(GameSettings.Level)) ||
         (GameSettings.GameType == GAMETYPE_TRAINING && StarList.NumFound < 1)))
        throw std::runtime_error("Original star handler did not award progress");
    if (!strncmp(label, "race-cup-round-", 15) && CupTable.RaceNum != atoi(label + 15))
        throw std::runtime_error("Championship did not advance");
    if (!strcmp(label, "race-cup-points") &&
        (CupTable.Player[0].Points <= 0 || CupTable.LocalPlayerPos != 1 ||
         CupTable.QualifyFlag != CUP_QUALIFY_YES || ChampionshipEndMode != CHAMPIONSHIP_END_QUALIFIED ||
         g_pActiveStateEngine))
        throw std::runtime_error("Original cup points/standings screen failed");
    if (!strcmp(label, "race-cup-sliding-out") &&
        (ChampionshipEndMode != CHAMPIONSHIP_END_QUALIFIED || !FrChampionshipTableLeaving() ||
         FrChampionshipTableOffscreen() || g_pActiveStateEngine))
        throw std::runtime_error("Standings disappeared before their exit animation completed");
    if (!strcmp(label, "race-cup-menu") &&
        (ChampionshipEndMode != CHAMPIONSHIP_END_MENU || !g_pActiveStateEngine))
        throw std::runtime_error("Standings did not advance to the race menu");
    if (!strcmp(label, "race-cup-retry") &&
        (CupTable.RaceNum != 0 || CupTable.TriesLeft != CUP_NUM_TRIES - 1 || p->RaceFinishTime))
        throw std::runtime_error("Cup retry did not consume a life and restart the same race");
    if (!strcmp(label, "race-trial-loaded") &&
        (!GHO_GhostDataExists || !GHO_GhostPlayer || GHO_BestGhostInfo->NFrames < 100))
        throw std::runtime_error("Saved PC ghost was not loaded");
    if (!strncmp(label, "race-mode-", 10) && label[10] >= '0' && label[10] <= '9') {
        long expected = atoi(label + 10);
        if (GameSettings.GameType != expected || StartData.GameType != expected)
            throw std::runtime_error("Wrong offline game mode");
        if (expected == GAMETYPE_TRIAL || expected == GAMETYPE_PRACTICE || expected == GAMETYPE_TRAINING) {
            if (StartData.PlayerNum != 1 || GameSettings.AllowPickups || RPL_RecordReplay)
                throw std::runtime_error("Solo mode rules missing");
            if (expected == GAMETYPE_TRIAL && !GHO_GhostAllowed)
                throw std::runtime_error("Time trial ghost recording disabled");
            if (expected == GAMETYPE_TRAINING &&
                (GetLevelInfo(GameSettings.Level)->TrackType != TRACK_TYPE_TRAINING ||
                 StarList.NumTotal == 0))
                throw std::runtime_error("Stunt Arena stars missing");
        }
        if (expected == GAMETYPE_CLOCKWORK) {
            for (auto* r = PLR_PlayerHead; r; r = r->next)
                if (r->car.CarType < CARID_KEY1 || r->car.CarType > CARID_KEY4)
                    throw std::runtime_error("Clockwork race used a regular car");
            if (StartData.PlayerNum != MAX_NUM_PLAYERS)
                throw std::runtime_error("Clockwork grid incomplete");
            unsigned long firstTint = 0;
            long different = 0;
            unsigned variants = 0;
            for (auto* racer = PLR_PlayerHead; racer; racer = racer->next) {
                variants |= 1u << (racer->car.CarType - CARID_KEY1);
                auto& model = racer->carmodels.Model[CAR_MODEL_BODY][0];
                if (!model.PolyNum)
                    throw std::runtime_error("Clockwork body missing");
                for (long f = 0; f < model.PolyNum; ++f)
                    if (model.PolyPtr[f].Tpage != TPAGE_CAR_START + racer->car.CarType - CARID_KEY1)
                        throw std::runtime_error("Clockwork variant texture page mismatch");
                unsigned long tint = 0;
                memcpy(&tint, &model.PolyRGB[0].rgb[0], sizeof(tint));
                if (racer == PLR_PlayerHead)
                    firstTint = tint;
                else if (tint != firstTint)
                    ++different;
                for (auto* other = racer->next; other; other = other->next)
                    if (other->Slot == racer->Slot)
                        throw std::runtime_error("Duplicate Clockwork player slot");
            }
            if (variants != 15)
                throw std::runtime_error("Not all four Clockwork variants spawned");
            if (different < MAX_NUM_PLAYERS / 2)
                throw std::runtime_error("Clockwork body colours were not randomized independently");
        }
        if (expected == GAMETYPE_CHAMPIONSHIP &&
            (CupTable.CupType != gTitleScreenVars.CupType ||
             GameSettings.Level != CupData[CupTable.CupType].Level[CupTable.RaceNum].Num))
            throw std::runtime_error("Cup race setup incorrect");
        printf("PASS mode %ld: racers=%ld stars=%ld ghost=%ld\n", expected, StartData.PlayerNum,
               StarList.NumTotal, GHO_GhostAllowed);
    }
    if (!strcmp(label, "clockwork-results")) {
        if (StartData.PlayerNum != 30 || p->RaceFinishPos != 29)
            throw std::runtime_error("Clockwork thirty-place result ordering failed");
        for (int i = 0; i < 30; ++i)
            if (!FinishTable[i].Time || !FinishTable[i].Player)
                throw std::runtime_error("Clockwork result row missing");
    }
    if (!strcmp(label, "race-trial-lap") && (p->car.Laps < 1 || !GHO_GhostDataExists || !GHO_GhostPlayer ||
                                             p->RaceFinishTime || GHO_BestGhostInfo->NFrames < 100))
        throw std::runtime_error("Time trial did not record/replay a lap ghost");
    if (!strcmp(label, "race-trial-lap") &&
        (GHO_BestFrame <= 0 || GHO_GhostPlayer->ownedObject->CollType != COLL_TYPE_NONE))
        throw std::runtime_error("Ghost interpolation/collision rules missing");
    if (!strcmp(label, "race-bomb-active") && (!p->car.IsBomb || p->car.AddLit != -1000))
        throw std::runtime_error("Original bomb darkening did not activate");
    if (!strcmp(label, "race-bomb-recovered") && (p->car.IsBomb || p->car.AddLit != 0))
        throw std::runtime_error("Original bomb darkening did not recover");
    if (!strcmp(label, "race-reset-ghost") &&
        (p->car.RenderFlag != CAR_RENDER_GHOST || !p->car.Rendered || p->car.RepositionTimer <= 1))
        throw std::runtime_error("Reposition ghost car was not drawn");
    if (!strcmp(label, "race-target") && (!p->PickupTarget || p->PickupTargetTime <= 0))
        throw std::runtime_error("Rocket did not acquire a target");
    if (!strcmp(label, "race-rocket-camera")) {
        if (!CAM_WeaponCamera || CAM_WeaponCamera->Flag == CAMERA_FLAG_FREE || !CAM_WeaponCamera->Object ||
            CAM_WeaponCamera->Object->Type != OBJECT_TYPE_FIREWORK)
            throw std::runtime_error("Homing rocket did not open the rocket camera");
        printf("PASS rocket camera follows the homing firework\n");
    }
    if (!strcmp(label, "race-rocket-camera-done")) {
        if (CAM_WeaponCamera)
            throw std::runtime_error("Rocket camera outlived its firework");
        printf("PASS rocket camera closed with its firework\n");
    }
    if (!strcmp(label, "race-reset-done") && (p->car.RepositionTimer != 0 || GetFadeEffect() != FADE_UP_DONE))
        throw std::runtime_error("Reposition/fade did not finish");
    if (!strcmp(label, "race-zapped")) {
        auto* effect = NextObjectOfType(OBJ_ObjectHead, OBJECT_TYPE_ELECTROZAPPED);
        if (!effect || p->car.PowerTimer <= 0)
            throw std::runtime_error("Original electro-zap effect missing");
        printf("PASS original electro-zap objects active, timer %.3f\n", p->car.PowerTimer);
    }
    if (testWeapon >= 0) {
        if (testAmmo && p->PickupNum >= testAmmo && p->PickupType == testWeapon)
            throw std::runtime_error("Original weapon control did not consume ammunition");
        printf("PASS weapon %ld consumed via original controls\n", testWeapon);
        testWeapon = -1;
    }
    for (auto* racer = PLR_PlayerHead; racer; racer = racer->next)
        for (int i = 0; i < 3; ++i)
            if (!std::isfinite(racer->car.Body->Centre.Pos.v[i]))
                throw std::runtime_error("Non-finite race physics");
    static unsigned long pausedTime = 0;
    static FrVector3 pausedPos{};
    static long wasPaused = FALSE;
    if (!fr_online::active() && GameSettings.Paws && wasPaused &&
        (pausedTime != TotalRaceTime || memcmp(&pausedPos, &pos, sizeof(FrVector3)) != 0))
        throw std::runtime_error("Race advanced while paused");
    wasPaused = GameSettings.Paws;
    pausedTime = TotalRaceTime;
    pausedPos = pos;
    if (!strcmp(label, "race-replay-ended") && (!ReplayMode || !ReachedEndOfReplay || !g_pActiveStateEngine))
        throw std::runtime_error("Replay did not finish in the original menu");
    printf("RACE %s: players=%ld time=%lu countdown=%lu paused=%ld lap=%ld finish=%lu pos=%.1f %.1f %.1f "
           "contacts=%ld pickups=%ld\n",
           label, NumPlayers, TotalRaceTime, CountdownTime, GameSettings.Paws, p->car.Laps, p->RaceFinishTime,
           pos.v[0], pos.v[1], pos.v[2], p->car.NWheelFloorContacts, NPickups);
    for (auto* racer = PLR_PlayerHead; racer; racer = racer->next)
        printf("  car %ld lap %ld finish %lu node %ld\n", racer->Slot, racer->car.Laps, racer->RaceFinishTime,
               racer->driverState.FinishDistNode);
    if (!strcmp(label, "race-finished") && (!p->RaceFinishTime || p->car.Laps < StartData.Laps))
        throw std::runtime_error("Race did not finish");
    if (!strncmp(label, "race-winterwest-", 16)) {
        if (COL_NWorldCollPolys != 32893 || COL_NInstanceCollPolys <= 0)
            throw std::runtime_error("Large track collision counts were truncated");
        unsigned highest = 0;
        bool worldHigh = false, instanceHigh = false;
        for (int g = 0; g < COL_NCollGrids; ++g)
            for (int n = 0; n < COL_CollGrid[g].NCollPolys; ++n) {
                unsigned index = COL_CollGrid[g].CollPolyIndices[n] & GRIDINDEX_MASK;
                if (index >= unsigned(COL_NWorldCollPolys + COL_NInstanceCollPolys))
                    throw std::runtime_error("Large track grid index out of range");
                highest = (std::max)(highest, index);
                if (index >= 32768 && index < unsigned(COL_NWorldCollPolys))
                    worldHigh = true;
                if (index >= unsigned(COL_NWorldCollPolys))
                    instanceHigh = true;
            }
        // Start/reload captures must be grounded. During driving a car may jump
        // or roll against scenery; zero wheel contacts at that instant is valid.
        const bool requireGround = strcmp(label, "race-winterwest-driving") != 0;
        if (!worldHigh || !instanceHigh || (requireGround && !p->car.NWheelFloorContacts))
            throw std::runtime_error("Large track collision coverage/contact missing");
        printf("PASS large track collision grid: world=%d instances=%d maximum index=%u\n",
               COL_NWorldCollPolys, COL_NInstanceCollPolys, highest);
    }
    if ((strncmp(label, "race-debug-tools", 16) &&
         NumPlayers != StartData.PlayerNum + (GHO_GhostPlayer ? 1 : 0)) ||
        !COL_NWorldCollPolys)
        throw std::runtime_error("Incomplete race simulation");
}
