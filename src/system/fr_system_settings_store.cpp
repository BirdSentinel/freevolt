#include "system/fr_system_content.h"
#include "system/fr_system_asset_scope.h"
#include "system/fr_system_startup_settings.h"
#include "nav/fr_nav_route_guide.h"
#include "input/fr_input_yaw_settings.h"
#include "render/fr_render_hud_settings.h"
#include "camera/fr_camera_weapon_view.h"
#include "vehicle/fr_vehicle_skins.h"
#include "vehicle/fr_vehicle_catalogue.h"
#include "level/fr_level_multiplayer_catalogue.h"
#include "race/fr_race_backdrop.h"
#include "race/fr_race_split_screen.h"
#include <filesystem>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <algorithm>
#include <functional>
#include "system/fr_system_engine.h"
#include "camera/fr_camera_camera.h"
#include "race/fr_race_offline_modes.h"
#include "system/fr_system_settings.h"
#include "ui/fr_ui_title_screen.h"
#include "vehicle/fr_vehicle_car.h"
#include "level/fr_level_catalogue.h"
#include "render/fr_render_hud.h"
#undef bool
extern long SpeedUnits;
namespace {
std::string savedSelection;
std::string carDirectory(long car) {
    return std::filesystem::path(FrCarParameters(car)).parent_path().filename().string();
}
std::string selectionKey() {
    const long car = gTitleScreenVars.PlayerData[0].iCarNum;
    return carDirectory(car) + "\n" + FrCarSkinTexture(car, FrSelectedCarSkin(car)) + "\n" +
           RegistrySettings.LevelDir;
}
} // namespace
struct Setting {
    const char* name;
    std::function<long()> read;
    std::function<void(long)> write;
    long lo, hi;
    template <class T>
    Setting(const char* n, T* p, long a, long b)
        : name(n), read([p] { return long(*p); }), write([p](long v) { *p = T(v); }), lo(a), hi(b) {}
};
static auto fields() {
    return std::vector<Setting>{
        {"startup_intro", &FrStartupIntro, 0, 1},
        {"cars", &gTitleScreenVars.numberOfCars, 2, MAX_RACE_CARS},
        {"laps", &gTitleScreenVars.numberOfLaps, MIN_RACE_LAPS, MAX_RACE_LAPS},
        {"single_same_car", &FrSingleSameCar, 0, 1},
        {"single_bot_rating", &FrSingleBotRating, -2, CAR_NRATINGS-1},
        {"pickups", &gTitleScreenVars.pickUps, 0, 1},
        {"music_enabled", &RegistrySettings.MusicOn, 0, 1},
        {"music_volume", &gTitleScreenVars.musicVolume, 0, 100},
        {"sfx_volume", &gTitleScreenVars.sfxVolume, 0, 100},
        {"speed_units", &SpeedUnits, 0, SPEED_NTYPES - 1},
        {"route_arrows", &FrRouteGuideEnabled, 0, 1},
        {"route_arrow_color", &FrRouteGuideColor, 0, FrRouteGuideColorCount - 1},
        {"hud_scale", &FrHudScale, 50, 150},
        {"center_hud", &FrHudCenter, 0, 100},
        {"hud_color", &FrHudColor, 0, FrHudColorCount - 1},
        {"split_screen_vertical", &FrSplitVertical, 0, 1},
        {"split_screen_hud_layout", &FrSplitHudLayout, 0, 2},
        {"rocket_camera", &FrWeaponCameraEnabled, 0, 1},
        {"camera_view", &FrPreferredCamera[0], 0, 2},
        {"camera_view_p2", &FrPreferredCamera[1], 0, 2},
        {"camera_view_p3", &FrPreferredCamera[2], 0, 2},
        {"camera_view_p4", &FrPreferredCamera[3], 0, 2},
        {"yaw_feedback_steering", &FrYawSteeringEnabled, 0, 1},
        {"mode", &gTitleScreenVars.playMode, 0, MODE_NMODES - 1},
        {"frontend_mode", &FrBackdropMode, 0, FR_BACKDROP_MODES - 1},
        {"frontend_track_mirror", &FrBackdropMirror, 0, 1},
        {"frontend_track_reverse", &FrBackdropReverse, 0, 1},
    };
}
void FrLoadFrontendSettings(const char* path = "saves/freevolt.cfg") {
    std::ifstream file(path);
    std::string line, skinPath, carAsset, carDir, selectedTrack;
    while (std::getline(file, line)) {
        std::istringstream row(line);
        std::string key;
        row >> key;
        if (key == "split_screen_hud_16_9") key = "split_screen_hud_layout";
        if (key == "frontend") {
            std::string name;
            if (row >> std::quoted(name))
                FrChooseFrontend(name);
            continue;
        }
        if (key == "frontend_track") {
            std::string name;
            if (row >> std::quoted(name))
                FrBackdropTrack = name;
            continue;
        }
        if (key == "skin") {
            row >> std::quoted(skinPath);
            continue;
        }
        if (key == "car_asset") {
            row >> std::quoted(carAsset);
            continue;
        }
        if (key == "car_dir") {
            row >> std::quoted(carDir);
            continue;
        }
        if (key == "name") {
            std::string name;
            if (row >> std::quoted(name)) {
                name.resize((std::min)(name.size(), size_t(MAX_PLAYER_NAME - 1)));
                strcpy(gTitleScreenVars.PlayerData[0].nameEnter, name.c_str());
            }
            continue;
        }
        if (key == "track") {
            row >> std::quoted(selectedTrack);
            continue;
        }
        long value;
        if (!(row >> value))
            continue;
        if (key == "car") {
            gTitleScreenVars.PlayerData[0].iCarNum = int(std::clamp(value, 0L, NCarTypes - 1));
            continue;
        }
        for (auto& setting : fields())
            if (key == setting.name)
                setting.write(std::clamp(value, setting.lo, setting.hi));
    }
    FrApplyDreamcastCup();
    if (!selectedTrack.empty()) {
        const int index = GetLevelNum(selectedTrack.data());
        const auto* level = index >= 0 ? GetLevelInfo(index) : nullptr;
        if (level && level->TrackType != TRACK_TYPE_FRONTEND &&
            (level->ObtainFlags & LEVEL_SELECTABLE) && IsLevelAvailable(index) && DoesLevelExist(index)) {
            strcpy_s(RegistrySettings.LevelDir, level->szDir);
            gTitleScreenVars.iLevelNum = index;
            gTrackScreenLevelNum = index;
        }
    }
    if (!carAsset.empty())
        for (long i = 0; i < NCarTypes; ++i)
            if (!_stricmp(FrPortableAssetPath(CarInfo[i].TPageFile).c_str(), FrPortableAssetPath(carAsset.c_str()).c_str())) {
                gTitleScreenVars.PlayerData[0].iCarNum = i;
                break;
            }
    if (!carDir.empty()) {
        gTitleScreenVars.PlayerData[0].iCarNum = FrFirstInstalledCar();
        for (long i = 0; i < NCarTypes; ++i)
            if (!_stricmp(carDirectory(i).c_str(), carDir.c_str())) {
                gTitleScreenVars.PlayerData[0].iCarNum = i;
                break;
            }
    }
    if (!CarInfo[gTitleScreenVars.PlayerData[0].iCarNum].Selectable)
        gTitleScreenVars.PlayerData[0].iCarNum = FrFirstInstalledCar();
    GameSettings.CarType = gTitleScreenVars.PlayerData[0].iCarNum;
    RegistrySettings.CarType = GameSettings.CarType;
    FrSelectCarSkinPath(GameSettings.CarType, skinPath.c_str());
    savedSelection = selectionKey();
}
void FrSaveFrontendSettings(const char* path = "saves/freevolt.cfg") {
    std::filesystem::path target(path);
    std::filesystem::create_directories(target.parent_path());
    auto temporary = target;
    temporary += ".tmp";
    std::ofstream file(temporary, std::ios::trunc);
    for (auto& setting : fields())
        file << setting.name << ' ' << setting.read() << '\n';
    file << "frontend " << std::quoted(FrFrontendChoice) << '\n';
    file << "frontend_track " << std::quoted(FrBackdropTrack) << '\n';
    file << "car " << gTitleScreenVars.PlayerData[0].iCarNum << '\n';
    const long selectedCar = gTitleScreenVars.PlayerData[0].iCarNum;
    file << "car_dir " << std::quoted(carDirectory(selectedCar)) << '\n';
    file << "car_asset " << std::quoted(FrPortableAssetPath(CarInfo[selectedCar].TPageFile)) << '\n';
    file << "skin " << std::quoted(FrPortableAssetPath(FrCarSkinTexture(selectedCar, FrSelectedCarSkin(selectedCar)))) << '\n';
    file << "name " << std::quoted(gTitleScreenVars.PlayerData[0].nameEnter) << '\n';
    file << "track " << std::quoted(FrPortableAssetPath(RegistrySettings.LevelDir)) << '\n';
    file.close();
    if (!file ||
        !MoveFileExW(temporary.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        throw std::runtime_error("Cannot save frontend settings");
    savedSelection = selectionKey();
}
void FrSaveChangedSelection(const char* path = "saves/freevolt.cfg") {
    // Frontend scene previews temporarily borrow LevelDir; they aren't race selections.
    if (FrSelectingFrontend || FrSelectingBackdropTrack || selectionKey() == savedSelection)
        return;
    FrSaveFrontendSettings(path);
    RegistrySettings.CarType = gTitleScreenVars.PlayerData[0].iCarNum;
}
const char* FrOptionsSavePath = "build/options-settings-test.cfg";
void FrSaveOptionsSettings() {
    FrSaveFrontendSettings(FrOptionsSavePath);
}
void FrTestFrontendSettings() {
    const char* path = "build/frontend-settings-test.cfg";
    auto settings = fields();
    std::vector<long> saved;
    for (auto& item : settings) {
        item.write(item.hi);
        saved.push_back(item.read());
    }
    strcpy(gTitleScreenVars.PlayerData[0].nameEnter, "Test Player");
    long skinCar = -1;
    for (long i = CARID_NTYPES; i < NCarTypes; ++i)
        if (FrCarSkinCount(i) > 1) {
            skinCar = i;
            break;
        }
    if (skinCar >= 0) {
        gTitleScreenVars.PlayerData[0].iCarNum = skinCar;
        FrSelectCarSkinPath(skinCar, FrCarSkinTexture(skinCar, 1));
    }
    FrSaveFrontendSettings(path);
    // Every menu choice must survive reloading, including both scaled units.
    const long savedSpeed = SpeedUnits;
    for (long units = 0; units < SPEED_NTYPES; ++units) {
        SpeedUnits = units;
        FrSaveFrontendSettings(path);
        SpeedUnits = -1;
        FrLoadFrontendSettings(path);
        if (SpeedUnits != units) throw std::runtime_error("Speed unit choice was not restored");
    }
    SpeedUnits = savedSpeed;
    FrSaveFrontendSettings(path);
    if (skinCar >= 0)
        FrSelectCarSkinPath(skinCar, FrCarSkinTexture(skinCar, 0));
    for (auto& item : settings)
        item.write(item.lo);
    strcpy(gTitleScreenVars.PlayerData[0].nameEnter, "Changed");
    FrLoadFrontendSettings(path);
    for (size_t i = 0; i < settings.size(); ++i)
        if (settings[i].read() != saved[i])
            throw std::runtime_error("Settings roundtrip failed");
    if (skinCar >= 0 && (GameSettings.CarType != skinCar || FrSelectedCarSkin(skinCar) != 1))
        throw std::runtime_error("Custom car skin roundtrip failed");
    if (strcmp(gTitleScreenVars.PlayerData[0].nameEnter, "Test Player"))
        throw std::runtime_error("Name roundtrip failed");
    const long chosenCar = skinCar >= 0 ? skinCar : 1;
    const int chosenTrack = GetLevelNum(const_cast<char*>("spaceship2020"));
    if (chosenTrack < 0)
        throw std::runtime_error("Selection test track missing");
    GameSettings.GameType = GAMETYPE_FRONTEND;
    gTitleScreenVars.PlayerData[0].iCarNum = chosenCar;
    strcpy_s(RegistrySettings.LevelDir, GetLevelInfo(chosenTrack)->szDir);
    FrSaveChangedSelection(path);
    // Simulate a changed catalogue index and a shared/replaced texture. Folder identity wins.
    {
        std::ofstream changed(path, std::ios::app);
        changed << "car 0\ncar_asset " << std::quoted(CarInfo[0].TPageFile) << '\n';
    }
    gTitleScreenVars.PlayerData[0].iCarNum = FrFirstInstalledCar();
    RegistrySettings.LevelDir[0] = 0;
    gTitleScreenVars.iLevelNum = 0;
    gTrackScreenLevelNum = 0;
    FrLoadFrontendSettings(path);
    if (GameSettings.CarType != chosenCar || RegistrySettings.CarType != chosenCar ||
        gTitleScreenVars.iLevelNum != chosenTrack || gTrackScreenLevelNum != chosenTrack ||
        GetLevelNum(RegistrySettings.LevelDir) != chosenTrack)
        throw std::runtime_error("Last car/track not restored while in frontend");
    // Choosing a menu background must not overwrite the remembered race track.
    FrSelectingFrontend = true;
    strcpy_s(RegistrySettings.LevelDir, "frontend");
    FrSaveChangedSelection(path);
    FrSelectingFrontend = false;
    FrLoadFrontendSettings(path);
    if (GetLevelNum(RegistrySettings.LevelDir) != chosenTrack)
        throw std::runtime_error("Frontend preview overwrote race selection");
    {
        std::ofstream missing(path, std::ios::app);
        missing << "car_dir \"__removed_car__\"\n";
    }
    FrLoadFrontendSettings(path);
    if (GameSettings.CarType != 0)
        throw std::runtime_error("Removed car did not fall back safely");
    puts("PASS immediate selection save, folder identity, frontend track restore and removed car fallback");
    {
        std::ofstream bad(path);
        bad << "cars 999999\nlaps -12\nmusic_volume garbage\nsfx_volume 9999\ncar -500\ntrack "
               "\"../../missing\"\nname \"ABCDEFGHIJKLMNOPQRSTUV\"\n";
    }
    FrLoadFrontendSettings(path);
    if (gTitleScreenVars.numberOfCars != MAX_RACE_CARS || gTitleScreenVars.numberOfLaps != MIN_RACE_LAPS ||
        gTitleScreenVars.sfxVolume != 100 || gTitleScreenVars.PlayerData[0].iCarNum != 0 ||
        strlen(gTitleScreenVars.PlayerData[0].nameEnter) > MAX_PLAYER_NAME - 1)
        throw std::runtime_error("Invalid settings validation failed");
    std::filesystem::remove(path);
    puts("PASS settings roundtrip and malformed settings validation");
}
