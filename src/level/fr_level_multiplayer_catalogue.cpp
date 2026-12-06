#include "system/fr_system_content.h"
#include <array>
#include <algorithm>
#include <filesystem>
#include "sound/fr_sound_audio.h"
#include <fstream>
#include <sstream>
#include <regex>
#include <cmath>
#include <stdexcept>
#include "system/fr_system_engine_headers.h"
#include "level/fr_level_multiplayer_catalogue.h"
#include "race/fr_race_progression.h"
#include "ui/fr_ui_menu.h"
#include "ui/fr_ui_state_engine.h"
#include "ui/fr_ui_title_screen.h"
#include "ui/fr_ui_select_track.h"
#include "ui/fr_ui_options.h"
#include "ui/fr_ui_title_screen_camera.h"
#undef bool
std::string FrFrontendName = "frontend", FrFrontendChoice = "frontend";
long FrSelectingFrontend = false, FrFrontendReload = false;
long FrFrontendUsesPanels() {
    const auto level=GetLevelNum(FrFrontendName.data());
    return level<0 || GetLevelInfo(level)->TrackType!=TRACK_TYPE_FRONTEND;
}
std::string FrFrontendDirectory() {
    return "levels/" + FrFrontendName;
}
void FrChooseFrontend(const std::string& name) {
    for (long i = 0; i < GameSettings.LevelNum; ++i) {
        auto* level = GetLevelInfo(i);
        if (!_stricmp(level->szName, name.c_str()) && level->TrackType == TRACK_TYPE_FRONTEND &&
            DoesLevelExist(i)) {
            FrFrontendChoice = FrFrontendName = level->szName;
            return;
        }
    }
    for (long i=0; i<GameSettings.LevelNum; ++i)
        if (GetLevelInfo(i)->TrackType==TRACK_TYPE_FRONTEND && DoesLevelExist(i)) {
            FrFrontendChoice=FrFrontendName=GetLevelInfo(i)->szName; return;
        }
    long fallback=FrFirstTrackForMode(GAMETYPE_SINGLE);
    if (fallback<0) for (long i=0;i<GameSettings.LevelNum;++i) if (DoesLevelExist(i)) { fallback=i; break; }
    if (fallback>=0) FrFrontendChoice=FrFrontendName=GetLevelInfo(fallback)->szName;
}
extern CAMERA_POS g_CameraPositions[NUM_TITLESCREEN_CAMERA_POSITIONS];
extern void InitTitleScreenCameraPositions();
void FrLoadFrontendCameras() {
    static const auto defaults = []() {
        std::array<CAMERA_POS, NUM_TITLESCREEN_CAMERA_POSITIONS> a;
        std::copy_n(g_CameraPositions, a.size(), a.begin());
        return a;
    }();
    std::copy(defaults.begin(), defaults.end(), g_CameraPositions);
    const long current=GetLevelNum(FrFrontendName.data());
    if (current>=0 && GetLevelInfo(current)->TrackType!=TRACK_TYPE_FRONTEND) {
        // A playable track can also provide the menu backdrop without frontend-specific assets.
        std::ifstream inf(FrFrontendDirectory()+"/"+FrFrontendName+".inf");
        std::string line;
        FrVector3 start{};
        while (std::getline(inf,line)) {
            std::istringstream row(line); std::string key; row>>key;
            if (key=="STARTPOS") row>>start.v[0]>>start.v[1]>>start.v[2];
        }
        for (auto& pos:g_CameraPositions) {
            pos.vEye={{start.v[0]+600,start.v[1]-350,start.v[2]-600}};
            pos.vFocusPt=start;
        }
    }
    std::ifstream file(FrFrontendDirectory() + "/frontend.txt");
    std::string text((std::istreambuf_iterator<char>(file)), {});
    const std::regex block("CAMPOS\\s*\\{([^}]*)\\}", std::regex::icase);
    for (auto it = std::sregex_iterator(text.begin(), text.end(), block); it != std::sregex_iterator();
         ++it) {
        std::istringstream row((*it)[1].str());
        std::string word;
        long id = -1;
        FrVector3 eye{}, focus{};
        bool hasEye = false, hasFocus = false;
        while (row >> word) {
            if (!_stricmp(word.c_str(), "ID"))
                row >> id;
            else if (!_stricmp(word.c_str(), "Eye")) {
                hasEye = bool(row >> eye.v[0] >> eye.v[1] >> eye.v[2]);
            } else if (!_stricmp(word.c_str(), "Focus")) {
                hasFocus = bool(row >> focus.v[0] >> focus.v[1] >> focus.v[2]);
            }
        }
        float length = 0;
        bool finite = true;
        for (int j = 0; j < 3; ++j) {
            finite = finite && std::isfinite(eye.v[j]) && std::isfinite(focus.v[j]);
            length += (eye.v[j] - focus.v[j]) * (eye.v[j] - focus.v[j]);
        }
        if (id >= 0 && id < NUM_TITLESCREEN_CAMERA_POSITIONS && hasEye && hasFocus && finite &&
            length > 0.001f) {
            g_CameraPositions[id].vEye = eye;
            g_CameraPositions[id].vFocusPt = focus;
        }
    }
    InitTitleScreenCameraPositions();
}
static long savedLevel, savedTrack, savedMirror, savedReverse;
static std::string savedDirectory, savedStart;
void FrBeginFrontendSelection() {
    savedLevel = gTitleScreenVars.iLevelNum;
    savedTrack = gTrackScreenLevelNum;
    savedMirror = gTitleScreenVars.mirror;
    savedReverse = gTitleScreenVars.reverse;
    savedDirectory = RegistrySettings.LevelDir;
    savedStart = StartData.LevelDir;
    FrSelectingFrontend = true;
    g_pActiveStateEngine->Call(&g_SelectTrackStateEngine);
}
void FrFinishFrontendSelection() {
    if (g_SelectTrackStateEngine.GetStatus() == STATEENGINE_COMPLETED) {
        FrChooseFrontend(GetLevelInfo(gTitleScreenVars.iLevelNum)->szName);
        FrFrontendReload = true;
    }
    g_pTitleScreenCamera->SetNewPos(TITLESCREEN_CAMPOS_OVERVIEW);
    FrSelectingFrontend = false;
    gTitleScreenVars.iLevelNum = savedLevel;
    gTrackScreenLevelNum = savedTrack;
    gTitleScreenVars.mirror = savedMirror;
    gTitleScreenVars.reverse = savedReverse;
    strcpy_s(RegistrySettings.LevelDir, savedDirectory.c_str());
    strcpy_s(StartData.LevelDir, savedStart.c_str());
}

extern std::string FrSaveRoot;
void FrSaveProgress();
void FrLoadProgress();
void FrSaveFrontendSettings(const char*);
void FrLoadFrontendSettings(const char*);
void FrTestMultiLevels() {
    void FrTestPaletteTransparency();
    FrTestPaletteTransparency();
    const auto oldLevelInfo = CurrentLevelInfo;
    const auto oldMode = GameSettings.GameType;
    const auto oldStars = StarList;
    const auto oldRoot = FrSaveRoot;
    const auto oldFrontend = FrFrontendName;
    FrSaveRoot = "build/multi-level-progress";
    auto require = [](bool ok, const char* message) {
        if (!ok)
            throw std::runtime_error(message);
    };
    long arena = GetLevelNum(const_cast<char*>("schoolstunt"));
    require(arena >= 0 && GetLevelInfo(arena)->TrackType == TRACK_TYPE_TRAINING, "School stunt type missing");
    require(!wcscmp(GetLevelInfo(arena)->strName, L"School's Stunts!"),
            "Quoted track name truncated at apostrophe");
    GameSettings.GameType = GAMETYPE_TRAINING;
    require(IsLevelSelectable(arena), "Stunt selector excludes custom arena");
    GameSettings.GameType = GAMETYPE_SINGLE;
    require(!IsLevelSelectable(arena), "Stunt arena leaked into race selector");
    FrLoadFrontendCameras();
    auto original = g_CameraPositions[0];
    for (const char* name : {"frontendh2", "frontendh4"}) {
        long level = GetLevelNum(const_cast<char*>(name));
        require(level >= 0 && GetLevelInfo(level)->TrackType == TRACK_TYPE_FRONTEND, "Frontend type missing");
        require(!IsLevelSelectable(level), "Frontend leaked into race selector");
        FrSelectingFrontend = true;
        require(IsLevelSelectable(level) && !IsLevelSelectable(arena), "Frontend filter incorrect");
        FrSelectingFrontend = false;
        LoadCurrentLevelInfo(const_cast<char*>(name), level >= 0 ? GetLevelInfo(level)->szDir : nullptr);
        require(CurrentLevelInfo.FarClip == 70000 && CurrentLevelInfo.FogStart == 65000,
                "Double-quoted frontend NAME swallowed draw distance/fog properties");
        require(CurrentLevelInfo.NormalStartPos.v[X] == 5500 && strstr(CurrentLevelInfo.Mp3, name),
                "Frontend start/music properties missing");
        FrChooseFrontend(name);
        FrLoadFrontendCameras();
        require(g_CameraPositions[0].vEye.v[0] > 5000, "Custom camera not loaded");
        FrSaveFrontendSettings("build/multi-frontend.cfg");
        FrChooseFrontend("frontend");
        FrLoadFrontendSettings("build/multi-frontend.cfg");
        require(FrFrontendName == name, "Frontend setting not restored");
    }
    LoadCurrentLevelInfo(GetLevelInfo(arena)->szName, GetLevelInfo(arena)->szDir);
    require(!wcscmp(CurrentLevelInfo.strName, L"School's Stunts!"), "Runtime arena name quote mismatch");
    require(CurrentLevelInfo.NormalStartPos.v[X] == 8900 && CurrentLevelInfo.NormalStartPos.v[Y] == 400 &&
                CurrentLevelInfo.NormalStartPos.v[Z] == 5550 && CurrentLevelInfo.NormalStartRot == .25f,
            "Arena start position/heading missing");
    require(!strcmp(CurrentLevelInfo.Mp3, "levels\\schoolstunt\\custom\\music\\"),
            "Arena custom music directory missing");
    FrChooseFrontend("../../invalid");
    require(FrFrontendName == "frontend", "Invalid frontend fallback failed");
    FrLoadFrontendCameras();
    require(g_CameraPositions[0].vEye.v[0] == original.vEye.v[0], "Default camera not restored");
    StarList = {};
    StarList.NumTotal = 20;
    StarList.NumFound = 1;
    StarList.ID[0] = 3;
    FrEnterStuntArena(arena);
    StarList.NumTotal = CountFileStars(arena);
    StarList.NumFound = StarList.NumTotal;
    for (int i = 0; i < StarList.NumTotal; ++i) StarList.ID[i] = char(i);
    require(!FrTrainingCompleted(), "Custom arena completion unlocked Clockwork");
    StarList.NumFound = 1;
    StarList.ID[0] = 1;
    FrSaveProgress();
    FrLeaveStuntArena();
    require(StarList.NumFound == 1 && StarList.ID[0] == 3, "Custom arena overwrote base stars");
    StarList = {};
    FrLoadProgress();
    require(StarList.NumFound == 1 && StarList.ID[0] == 3, "Base progress file contaminated");
    FrEnterStuntArena(arena);
    require(StarList.NumFound == 1 && StarList.ID[0] == 1, "Custom arena stars not restored");
    FrLeaveStuntArena();
    StarList.NumFound = StarList.NumTotal;
    for (int i = 0; i < StarList.NumTotal; ++i) StarList.ID[i] = char(i);
    FrEnterStuntArena(arena);
    require(FrTrainingCompleted(), "Entering a custom arena lost the original arena unlock");
    FrLeaveStuntArena();
    CurrentLevelInfo = oldLevelInfo;
    StarList = oldStars;
    FrSaveRoot = oldRoot;
    GameSettings.GameType = oldMode;
    FrChooseFrontend(oldFrontend);
    FrLoadFrontendCameras();
    puts("PASS arena/frontend type filters, frontend settings, camera reset and isolated stunt progress");
}

void FrPlayFrontendMusic() {
    FrPlayLevelMusic(TRUE);
}
