#include "race/fr_race_backdrop.h"
#include "race/fr_race_boat.h"
#include "system/fr_system_content.h"
#include <algorithm>
#include <iterator>
#include <stdexcept>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>
#include "system/fr_system_engine_headers.h"
#include "level/fr_level_multiplayer_catalogue.h"
#include "race/fr_race_replay.h"
#include "race/fr_race_start_grid.h"
#include "render/fr_render_sparks.h"
#include "ui/fr_ui_state_engine.h"
#include "ui/fr_ui_title_screen.h"
#include "ui/fr_ui_select_track.h"
#include "vehicle/fr_vehicle_skins.h"
#undef bool

long FrBackdropMode = FR_BACKDROP_FRONTEND;
std::string FrBackdropTrack;
long FrBackdropMirror = FALSE, FrBackdropReverse = FALSE;
long FrSelectingBackdropTrack = FALSE;
long FrBackdropKeepMenus = FALSE;
std::string FrBackdropLoadedKey;

void SetDefaultDifficulty();
void AddPosRadToBBox(BBOX* bBox, FrVector3* pos, REAL radius);
extern float FrSoundEffectScale;
// Background race effects stay at most this loud; menu and other sounds are unaffected.
constexpr float FrBackdropEffectScale = .2f;

namespace {
GAME_SETTINGS menuSettings{}, raceSettings{};
bool raceSettingsActive = false;
float cameraTimer = 0;

bool usableRaceTrack(long level) {
    const auto* info = GetLevelInfo(level);
    // Shipped race tracks are TRACK_TYPE_RACE; installed custom race tracks are TRACK_TYPE_USER.
    if (!info || (info->TrackType != TRACK_TYPE_RACE && info->TrackType != TRACK_TYPE_USER) ||
        !DoesLevelExist(level) || !IsLevelAvailable(level))
        return false;
    // The bots need AI nodes to race.
    const std::string base = std::string(info->szDir).substr(3) + "/" + info->szName;
    if (!std::filesystem::exists(base + ".fan"))
        return false;
    // Race selectability depends on the game type; the menu may be in any mode here.
    // The background race is never a Boat Racing event.
    const long saved = GameSettings.GameType, savedBoat = FrBoatRacing;
    GameSettings.GameType = GAMETYPE_SINGLE;
    FrBoatRacing = FALSE;
    const bool selectable = IsLevelSelectable(level);
    GameSettings.GameType = saved;
    FrBoatRacing = savedBoat;
    return selectable;
}

long randomRaceTrack() {
    std::vector<long> tracks;
    for (long i = 0; i < GameSettings.LevelNum; ++i)
        if (usableRaceTrack(i))
            tracks.push_back(i);
    return tracks.empty() ? -1 : tracks[rand() % tracks.size()];
}

long chosenRaceTrack() {
    const long level = GetLevelNum(const_cast<char*>(FrBackdropTrack.c_str()));
    return level >= 0 && usableRaceTrack(level) ? level : -1;
}

std::wstring levelName(long level) {
    const auto* info = level >= 0 ? GetLevelInfo(level) : nullptr;
    return info ? info->strName : L"-";
}
} // namespace

const wchar_t* FrBackdropModeName(long mode) {
    switch (mode) {
        case FR_BACKDROP_RANDOM_FRONTEND:
            return L"Random frontend";
        case FR_BACKDROP_TRACK:
            return L"Race track";
        case FR_BACKDROP_RANDOM_TRACK:
            return L"Random race track";
        default:
            return L"Frontend";
    }
}

const wchar_t* FrBackdropTrackLabel() {
    static std::wstring label;
    long level = chosenRaceTrack();
    label = L"Track: " + levelName(level);
    if (level >= 0 && FrBackdropMirror)
        label += L" (M)";
    if (level >= 0 && FrBackdropReverse)
        label += L" (R)";
    return label.c_str();
}

const wchar_t* FrBackdropFrontendLabel() {
    static std::wstring label;
    label = L"Frontend track: " + levelName(GetLevelNum(const_cast<char*>(FrFrontendChoice.c_str())));
    return label.c_str();
}

bool FrBackdropWantsRace() {
    return FrBackdropMode == FR_BACKDROP_TRACK || FrBackdropMode == FR_BACKDROP_RANDOM_TRACK;
}

std::string FrBackdropKey() {
    switch (FrBackdropMode) {
        case FR_BACKDROP_FRONTEND:
            return "0|" + FrFrontendChoice;
        case FR_BACKDROP_TRACK:
            return "2|" + FrBackdropTrack + "|" + std::to_string(FrBackdropMirror) + std::to_string(FrBackdropReverse);
        default:
            return std::to_string(FrBackdropMode);
    }
}

void FrResolveBackdropFrontend(bool pickNewRandom) {
    if (FrBackdropMode == FR_BACKDROP_FRONTEND) {
        FrChooseFrontend(FrFrontendChoice);
    } else if (FrBackdropMode == FR_BACKDROP_RANDOM_FRONTEND && pickNewRandom) {
        std::vector<long> scenes;
        for (long i = 0; i < GameSettings.LevelNum; ++i) {
            const auto* info = GetLevelInfo(i);
            if (info && info->TrackType == TRACK_TYPE_FRONTEND && DoesLevelExist(i))
                scenes.push_back(i);
        }
        if (scenes.empty()) FrChooseFrontend(FrFrontendChoice);
        else FrFrontendName=GetLevelInfo(scenes[rand() % scenes.size()])->szName;
    }
    // A race track used in place of a missing frontend needs the race simulation,
    // not just the static menu scene. Supplemental frontend textures alone do not
    // constitute an installed frontend.
    if (!FrBackdropWantsRace()) {
        const long level = GetLevelNum(FrFrontendName.data());
        if (level >= 0 && usableRaceTrack(level)) {
            FrBackdropMode = FR_BACKDROP_TRACK;
            FrBackdropTrack = FrFrontendName;
            FrBackdropMirror = FrBackdropReverse = FALSE;
        }
    }
}

bool FrResolvePodiumFrontend() {
    std::vector<long> scenes;
    for (long i = 0; i < GameSettings.LevelNum; ++i) {
        const auto* info = GetLevelInfo(i);
        if (info && info->TrackType == TRACK_TYPE_FRONTEND && DoesLevelExist(i))
            scenes.push_back(i);
    }
    if (scenes.empty())
        return false;
    if (!FrBackdropWantsRace()) {
        const auto& chosen = FrBackdropMode == FR_BACKDROP_FRONTEND ? FrFrontendChoice : FrFrontendName;
        for (long level : scenes)
            if (!_stricmp(GetLevelInfo(level)->szName, chosen.c_str())) {
                FrFrontendName = GetLevelInfo(level)->szName;
                return true;
            }
    }
    FrFrontendName = GetLevelInfo(scenes[rand() % scenes.size()])->szName;
    return true;
}

static long savedLevel, savedTrack, savedMirror, savedReverse, savedGameType, savedRandomTrack, savedBoatRacing;
static std::string savedDirectory, savedStart;
void FrBeginBackdropTrackSelection() {
    savedLevel = gTitleScreenVars.iLevelNum;
    savedTrack = gTrackScreenLevelNum;
    savedMirror = gTitleScreenVars.mirror;
    savedReverse = gTitleScreenVars.reverse;
    savedDirectory = RegistrySettings.LevelDir;
    savedStart = StartData.LevelDir;
    savedGameType = GameSettings.GameType;
    savedRandomTrack = GameSettings.RandomTrack;
    savedBoatRacing = FrBoatRacing;
    // The selector lists race tracks for the current game type and starts at RegistrySettings.LevelDir.
    GameSettings.GameType = GAMETYPE_SINGLE;
    FrBoatRacing = FALSE;
    GameSettings.RandomTrack = FALSE;
    const long current = chosenRaceTrack();
    if (current >= 0) {
        strcpy_s(RegistrySettings.LevelDir, GetLevelInfo(current)->szDir);
        gTitleScreenVars.mirror = FrBackdropMirror;
        gTitleScreenVars.reverse = FrBackdropReverse;
    }
    FrSelectingBackdropTrack = TRUE;
    g_pActiveStateEngine->Call(&g_SelectTrackStateEngine);
}

void FrFinishBackdropTrackSelection() {
    if (g_SelectTrackStateEngine.GetStatus() == STATEENGINE_COMPLETED) {
        FrBackdropTrack = GetLevelInfo(gTitleScreenVars.iLevelNum)->szName;
        FrBackdropMirror = gTitleScreenVars.mirror;
        FrBackdropReverse = gTitleScreenVars.reverse;
        FrFrontendReload = TRUE;
    }
    g_pTitleScreenCamera->SetNewPos(TITLESCREEN_CAMPOS_OVERVIEW);
    FrSelectingBackdropTrack = FALSE;
    gTitleScreenVars.iLevelNum = savedLevel;
    gTrackScreenLevelNum = savedTrack;
    gTitleScreenVars.mirror = savedMirror;
    gTitleScreenVars.reverse = savedReverse;
    GameSettings.GameType = savedGameType;
    GameSettings.RandomTrack = savedRandomTrack;
    FrBoatRacing = savedBoatRacing;
    strcpy_s(RegistrySettings.LevelDir, savedDirectory.c_str());
    strcpy_s(StartData.LevelDir, savedStart.c_str());
}

void FrPrepareBackdropRace() {
    menuSettings = GameSettings;
    raceSettingsActive = true;
    FrSoundEffectScale = FrBackdropEffectScale;
    long level = FrBackdropMode == FR_BACKDROP_TRACK ? chosenRaceTrack() : -1;
    const bool chosen = level >= 0;
    if (!chosen)
        level = randomRaceTrack();
    if (level < 0)
        level = 0;

    RenderSettings.Env = RegistrySettings.EnvFlag = gTitleScreenVars.shinyness;
    RenderSettings.Light = RegistrySettings.LightFlag = gTitleScreenVars.lights;
    RenderSettings.Instance = RegistrySettings.InstanceFlag = gTitleScreenVars.instances;
    RenderSettings.Mirror = RegistrySettings.MirrorFlag = gTitleScreenVars.reflections;
    RenderSettings.Shadow = RegistrySettings.ShadowFlag = gTitleScreenVars.shadows;
    RenderSettings.Skid = RegistrySettings.SkidFlag = gTitleScreenVars.skidmarks;
    gSparkDensity = gTitleScreenVars.sparkLevel * HALF;

    // GAMETYPE_DEMO: an unattended race; respawns do not fade the screen under the menus.
    GameSettings.GameType = GAMETYPE_DEMO;
    GameSettings.PlayMode = gTitleScreenVars.playMode;
    GameSettings.DrawRearView = FALSE;
    GameSettings.DrawFollowView = FALSE;
    GameSettings.RandomCars = GameSettings.RandomTrack = FALSE;
    GameSettings.Paws = FALSE;
    GameSettings.Level = level;
    GameSettings.Mirrored =
        chosen && FrBackdropMirror && IsLevelTypeAvailable(level, true, FrBackdropReverse != 0);
    GameSettings.Reversed =
        chosen && FrBackdropReverse && IsLevelTypeAvailable(level, GameSettings.Mirrored != 0, true);
    GameSettings.NumberOfLaps = -1;
    GameSettings.AllowPickups = TRUE;
    SetDefaultDifficulty();

    InitStartData();
    StartData.GameType = GAMETYPE_DEMO;
    StartData.Laps = -1;
    StartData.AllowPickups = TRUE;
    // The unattended background uses installed content, independent of menu unlocks.
    // Deal each available car once, then refill the pool to fill every grid slot.
    std::vector<long> installed, remaining;
    // Boats stay out of the land race unless nothing else is installed.
    for (long car = 0; car < NCarTypes; ++car)
        if (FrCarInstalled(car) && !FrIsBoatCar(car)) installed.push_back(car);
    if (installed.empty())
        for (long car = 0; car < NCarTypes; ++car)
            if (FrCarInstalled(car)) installed.push_back(car);
    if (installed.empty()) throw std::runtime_error("No installed cars for the background race");
    for (long i = 0; i < DEFAULT_RACE_CARS; ++i) {
        if (remaining.empty()) remaining = installed;
        const size_t index = size_t(rand()) % remaining.size();
        const long car = remaining[index];
        remaining[index] = remaining.back();
        remaining.pop_back();
        AddPlayerToStartData(PLAYER_CPU, i, car, 0, 0, CTRL_TYPE_CPU_AI, 0, CarInfo[car].Name);
    }
    RandomizeStartingGrid();
    strncpy(StartData.LevelDir, GetLevelInfo(level)->szDir, MAX_PATH);
    FrAssignRaceCarSkins();
}

void FrStartBackdropRace() {
    // Start at once: no countdown, no drop phase, nothing recorded, and no lap ever finishes.
    InitCountDownDelta(COUNTDOWN_START);
    ResetAllPlayerHandlersToDefault();
    RPL_RecordReplay = FALSE;
    GameSettings.NumberOfLaps = -1;
    cameraTimer = 0;
    FrUpdateBackdropCamera();
    raceSettings = GameSettings;
    GameSettings = menuSettings;
    raceSettingsActive = false;
    FrBackdropRacing = TRUE;
    FrSoundEffectScale = 1;
}

void FrBackdropUseRaceSettings() {
    if (raceSettingsActive)
        return;
    menuSettings = GameSettings;
    GameSettings = raceSettings;
    raceSettingsActive = true;
    FrSoundEffectScale = FrBackdropEffectScale;
}

void FrBackdropUseMenuSettings() {
    if (!raceSettingsActive)
        return;
    raceSettings = GameSettings;
    GameSettings = menuSettings;
    raceSettingsActive = false;
    FrSoundEffectScale = 1;
}

void FrUpdateBackdropCamera() {
    if (!CAM_MainCamera)
        return;
    cameraTimer -= TimeStep;
    if (cameraTimer > 0)
        return;
    // Like a replay: a random car, seen from a random camera, every few seconds.
    std::vector<FrPlayer*> cars;
    for (auto* player = PLR_PlayerHead; player; player = player->next)
        if (player->type == PLAYER_CPU && player->ownedObject)
            cars.push_back(player);
    if (cars.empty())
        return;
    auto* camera = CAM_MainCamera;
    // The track's cinematic cameras (camera nodes from its .cam file) when it has them, as in a
    // replay; otherwise one of the car's outside follow cameras.
    auto* target = cars[rand() % cars.size()]->ownedObject;
    static const long follow[] = {CAM_FOLLOW_BEHIND, CAM_FOLLOW_BEHIND, CAM_FOLLOW_CLOSE, CAM_FOLLOW_LEFT,
                                  CAM_FOLLOW_RIGHT, CAM_FOLLOW_FRONT};
    if (CAM_NCameraNodes > 0)
        SetCameraRail(camera, target, CAM_RAIL_DYNAMIC_MONO); // falls back to a follow camera without nodes
    else
        SetCameraFollow(camera, target, follow[rand() % std::size(follow)]);
    // Cut, do not glide: a follow camera otherwise starts from the previous camera offset and
    // swings into place. Place it at its settled offset (as CameraFollowPos aims for).
    if (camera->Type == CAM_FOLLOW && camera->Object) {
        camera->LosScale = ONE;
        FrVector3 offset = camera->DestOffset;
        const REAL length = camera->Object->CamLength;
        offset.v[X] *= (ONE + length) * HALF;
        offset.v[Y] *= length;
        offset.v[Z] *= (ONE + length) * HALF;
        camera->PosOffset = offset;
    }
    InitCamPos(camera);
    SetVecZero(&camera->Vel);
    CopyVec(&camera->WPos, &camera->OldWPos);
    cameraTimer = 6.f + float(rand() % 5);
}

// Test helper: force camera cuts. Throws unless tracks with camera nodes use their cinematic
// (rail) cameras; returns the largest camera-to-car distance on the first frame after a cut to an
// outside follow camera (a glide in from the previous camera shows up as a large value).
float FrBackdropCameraCutGap() {
    // Cinematic camera nodes must lie in the track (a misread .cam puts them far outside it).
    if (CAM_NCameraNodes > 0) {
        BBOX world;
        ClearBBox(&world);
        for (int i = 0; i < COL_NWorldCollPolys; ++i) {
            const auto& b = COL_WorldCollPoly[i].BBox;
            FrVector3 lo{{b.XMin, b.YMin, b.ZMin}}, hi{{b.XMax, b.YMax, b.ZMax}};
            AddPosRadToBBox(&world, &lo, 2000);
            AddPosRadToBBox(&world, &hi, 2000);
        }
        long inside = 0;
        for (long i = 0; i < CAM_NCameraNodes; ++i) {
            const auto& p = CAM_CameraNode[i].Pos;
            inside += p.v[X] >= world.XMin && p.v[X] <= world.XMax && p.v[Y] >= world.YMin &&
                      p.v[Y] <= world.YMax && p.v[Z] >= world.ZMin && p.v[Z] <= world.ZMax;
        }
        printf("BACKDROP camera nodes inside track %ld/%ld\n", inside, CAM_NCameraNodes);
        if (inside * 2 < CAM_NCameraNodes) // some original nodes sit outside the geometry
            throw std::runtime_error("Cinematic camera nodes lie outside the track");
    }
    float worst = 0;
    long rail = 0;
    const auto savedStep = TimeStep;
    for (int i = 0; i < 24; ++i) {
        cameraTimer = 0;
        FrUpdateBackdropCamera();
        TimeStep = 1.f / 60;
        UpdateCamera(CAM_MainCamera);
        if (CAM_MainCamera->Type == CAM_RAIL) {
            ++rail;
            continue;
        }
        FrVector3 d;
        VecMinusVec(&CAM_MainCamera->WPos, &CAM_MainCamera->Object->body.Centre.Pos, &d);
        worst = (std::max)(worst, float(VecLen(&d)));
    }
    TimeStep = savedStep;
    printf("BACKDROP camera nodes %ld, cinematic cuts %ld/24\n", CAM_NCameraNodes, rail);
    if (CAM_NCameraNodes > 0 ? rail == 0 : rail != 0)
        throw std::runtime_error("Background race does not use the track's cinematic cameras");
    return worst;
}
