#include "system/fr_system_content_errors.h"
#include "system/fr_system_content.h"
#include "system/fr_system_asset_scope.h"
#include "race/fr_race_championship.h"
#include "race/fr_custom_championship.h"
#include "system/fr_system_debug_window.h"
#include "vehicle/fr_vehicle_skins.h"
#include "vehicle/fr_vehicle_catalogue.h"
#include "vehicle/fr_vehicle_options.h"
#include "race/fr_race_boat.h"
#include <fstream>
#include <vector>
#include <algorithm>
#include <filesystem>
#include <stdexcept>
#include <string>
#include "platform/fr_platform_engine_compat.h"
#include "render/fr_render_frame.h"
#include "system/fr_system_engine.h"
#include "race/fr_race_start_grid.h"
#include "system/fr_system_globals.h"
#include "ui/fr_ui_title_screen.h"
#include "ui/fr_ui_menu_text.h"
#include "ui/fr_ui_menu.h"
#include "system/fr_system_settings.h"
#include "vehicle/fr_vehicle_controls.h"
#include "system/fr_system_configuration_reader.h"
#include "vehicle/fr_vehicle_car.h"
#include "level/fr_level_catalogue.h"
#include "render/fr_render_pipeline.h"
extern bool FrReadCarInfo(FILE*, const char*, const char*);
extern void InitCarInfo(CAR_INFO*, int);
extern int* CarList;
extern int CarListSize;
extern bool g_abIsDefaultCarSelectable[CARID_NTYPES];
namespace {
std::vector<std::string> carParameters;
std::vector<unsigned char> installedCars;

std::wstring catalogueName(const char* name) {
    const int count = MultiByteToWideChar(CP_ACP, 0, name, -1, nullptr, 0);
    std::wstring result(count, L'\0');
    if (count) {
        MultiByteToWideChar(CP_ACP, 0, name, -1, result.data(), count);
        result.pop_back();
    }
    return result;
}

// Use the displayed name, ignoring case. A fixed locale keeps the catalogue
// deterministic across machines; only duplicate names use their asset paths.
bool catalogueLess(const wchar_t* a, const char* aPath, const wchar_t* b, const char* bPath) {
    const int order = CompareStringEx(LOCALE_NAME_INVARIANT, NORM_IGNORECASE, a, -1, b, -1,
                                      nullptr, nullptr, 0);
    return order == CSTR_LESS_THAN || (order == CSTR_EQUAL && strcmp(aPath, bPath) < 0);
}
}
const char* FrCarParameters(long car) {
    if (car < 0 || static_cast<size_t>(car) >= carParameters.size())
        throw std::runtime_error("Invalid car catalogue index");
    return carParameters[car].c_str();
}
long FrStockContentComplete = TRUE;
long FrCarInstalled(long car) {
    return car >= 0 && car < long(installedCars.size()) && installedCars[car];
}
long FrFirstInstalledCar() {
    for (long i=0; i<NCarTypes; ++i) if (FrCarInstalled(i)) return i;
    return -1;
}
long FrClockworkInstalled() {
    return FrCarInstalled(CARID_KEY1) && FrCarInstalled(CARID_KEY2) &&
           FrCarInstalled(CARID_KEY3) && FrCarInstalled(CARID_KEY4);
}
long FrIntroInstalled() {
    const auto base = std::filesystem::path("levels/intro/intro");
    for (const char* ext : {".inf", ".w", ".ncp"})
        if (!std::filesystem::is_regular_file(base.string()+ext)) return FALSE;
    return std::filesystem::is_regular_file("levels/intro/ufopath.pth") && FrCarInstalled(CARID_UFO) && FrCarInstalled(CARID_RC) && FrCarInstalled(CARID_FLAG);
}
long FrCupInstalled(long cup) {
    if (cup < RACE_CLASS_BRONZE || cup >= RACE_CLASS_NTYPES || !CupData[cup].NRaces) return FALSE;
    for (long r=0; r<CupData[cup].NRaces; ++r) {
        const auto& round= CupData[cup].Level[r];
        if (!DoesLevelExist(round.Num)) return FALSE;
        if (round.Rev) {
            const auto* info=GetLevelInfo(round.Num);
            const auto base=std::filesystem::path(FrPortableAssetPath(info->szDir)) / "reversed" / info->szName;
            if (!std::filesystem::is_regular_file(base.string()+".pan") ||
                !std::filesystem::is_regular_file(base.string()+".fan")) return FALSE;
        }
    }
    return TRUE;
}
long FrFirstTrackForMode(long mode) {
    if (mode==FR_MENU_MODE_BOAT) return FrFirstBoatTrack();
    for (long i=0; i<GameSettings.LevelNum; ++i) {
        if (!DoesLevelExist(i)) continue;
        const auto type=GetLevelInfo(i)->TrackType;
        if (mode==GAMETYPE_TRAINING ? type==TRACK_TYPE_TRAINING :
            mode==GAMETYPE_NETWORK_BATTLETAG ? type==TRACK_TYPE_BATTLE :
            (type==TRACK_TYPE_RACE || type==TRACK_TYPE_USER)) return i;
    }
    return -1;
}
long FrModeInstalled(long mode) {
    if (mode==GAMETYPE_CHAMPIONSHIP) {
        for (long c=RACE_CLASS_BRONZE; c<RACE_CLASS_NTYPES; ++c) if (FrCupInstalled(c)) return TRUE;
        return FrCustomAvailable();
    }
    if (mode==GAMETYPE_CLOCKWORK && !FrClockworkInstalled()) return FALSE;
    if (mode==FR_MENU_MODE_BOAT) return FrBoatModeInstalled();
    return FrFirstTrackForMode(mode)>=0;
}
void StartInitTitleScreenVars() {
    // do we need to set these vars here?  Seems like they get init'd
    // again in GetRegistrySettings, which happens later.  (Note that this
    // function is only called once, when the game boots up.)
    gTitleScreenVars.GameType = GAMETYPE_TRIAL;
    gTitleScreenVars.iLevelNum = 0;                    // Level #
    gTitleScreenVars.numberOfLaps = DEFAULT_RACE_LAPS; // Number of race laps
    gTitleScreenVars.numberOfCars = DEFAULT_RACE_CARS; // Number of cars
    gTitleScreenVars.numberOfPlayers = 1;              // Number of players
    gTitleScreenVars.bUseXOnline = false;              // Use XOnline or SysLink?

    gTitleScreenVars.numberOfPrivateSlots = 0;
    gTitleScreenVars.numberOfPublicSlots = gTitleScreenVars.numberOfCars;

    // Init data for the name wheel
    for (int i = 0; i < 4; i++) {
        gTitleScreenVars.PlayerData[i].nameSelectPos = NAMESELECT_END; // Name selection position
        gTitleScreenVars.PlayerData[i].nameEnterPos = 0;               // Name enter position
        gTitleScreenVars.PlayerData[i].nameWheelDestAngle = 0.0f;
        gTitleScreenVars.PlayerData[i].nameWheelAngle = 0;
        for (int iChar = 0; iChar < MAX_PLAYER_NAME; iChar++)
            gTitleScreenVars.PlayerData[i].nameEnter[iChar] = '\0';
        gTitleScreenVars.PlayerData[i].iCarNum = 0;
    }
    gTitleScreenVars.iCurrentPlayer = 0;
    gTitleScreenVars.pCurrentPlayer = &gTitleScreenVars.PlayerData[gTitleScreenVars.iCurrentPlayer];

    gTitleScreenVars.mirror = FALSE;
    gTitleScreenVars.reverse = FALSE;
    gTitleScreenVars.pickUps = TRUE;

    gTitleScreenVars.reflections = TRUE;
    gTitleScreenVars.shinyness = TRUE;
    gTitleScreenVars.shadows = TRUE;
    gTitleScreenVars.skidmarks = TRUE;
    gTitleScreenVars.lights = TRUE;
    gTitleScreenVars.LocalGhost = TRUE;

    gTitleScreenVars.RandomCars = FALSE;
    gTitleScreenVars.RandomTrack = FALSE;

    gTitleScreenVars.sparkLevel = 2;
    gTitleScreenVars.smoke = TRUE;

    gTitleScreenVars.bAllowDemoToRun = FALSE;

    gTitleScreenVars.rearview = FALSE;

    gTitleScreenVars.playMode = MODE_ARCADE;

    gTitleScreenVars.connectionType = 0;
    gTitleScreenVars.antialias = FALSE;
    gTitleScreenVars.textureFilter = 1;
    gTitleScreenVars.mipLevel = 2;

    gTitleScreenVars.Language = LANGUAGE_ENGLISH;
}

void FrInitializeContentCatalogue() {
    const bool carsPresent = std::filesystem::is_directory("cars");
    const bool tracksPresent = std::filesystem::is_directory("levels");
    if (!carsPresent || !tracksPresent)
        throw std::runtime_error(!carsPresent && !tracksPresent
            ? "No cars or playable tracks found. Install at least one car in cars/ and one playable track in levels/."
            : !carsPresent ? "No cars found. Install at least one complete car in cars/."
                           : "No playable tracks found. Install at least one complete playable track in levels/.");
    StartInitTitleScreenVars();
    gTitleScreenVars.instances = TRUE;
    RenderSettings.Env = TRUE;
    RegistrySettings.Joystick = -1;
    CRD_SetDefaultControls();
    strcpy(RegistrySettings.PlayerName, "Player");
    strcpy(RegistrySettings.LevelDir, "D:\\levels\\NHood1");
    RegistrySettings.NLaps = DEFAULT_RACE_LAPS;
    RegistrySettings.NCars = DEFAULT_RACE_CARS;
    RegistrySettings.SfxVol = SFX_DEFAULT_VOL;
    RegistrySettings.MusicVol = MUSIC_DEFAULT_VOL;
    RegistrySettings.MusicOn = TRUE;
    gTitleScreenVars.sfxVolume = RegistrySettings.SfxVol;
    gTitleScreenVars.musicVolume = RegistrySettings.MusicVol;
    for (auto& player : gTitleScreenVars.PlayerData)
        strcpy(player.nameEnter, RegistrySettings.PlayerName);
    GameSettings.Level = LEVEL_FRONTEND;
    GameSettings.GameType = GAMETYPE_FRONTEND;
    GameSettings.LevelNum = LEVEL_NSHIPPED_LEVELS;
    // Keep shipped IDs stable: cups and saved progression depend on them.
    // Append installed PC custom tracks to the original engine level catalogue.
    static LEVELINFO customLevels[MAX_LEVELS - LEVEL_NSHIPPED_LEVELS]{};
    UserLevelInfo = customLevels;
    std::vector<std::filesystem::path> installed;
    for (const auto& entry : std::filesystem::directory_iterator("levels")) {
        if (!entry.is_directory())
            continue;
        const auto name = entry.path().filename().string();
        // Older editor versions left previews in levels; these are not user exports.
        if (name.size() == 12 && name.rfind("fv-test-", 0) == 0 &&
            name.find_first_not_of("0123456789", 8) == std::string::npos)
            continue;
        bool shipped = false;
        for (int i = 0; i < LEVEL_NSHIPPED_LEVELS; ++i)
            if (!_stricmp(name.c_str(), DefaultLevelInfo[i].szName))
                shipped = true;
        if (shipped)
            continue;
        const auto base = entry.path() / name;
        if (!std::filesystem::exists(base.string() + ".inf") ||
            !std::filesystem::exists(base.string() + ".w") ||
            !std::filesystem::exists(base.string() + ".ncp"))
            continue;
        if (name.size() >= MAX_LEVEL_INF_NAME) {
            printf("Skipping track with overlong directory name: %s\n", name.c_str());
            continue;
        }
        installed.push_back(entry.path());
    }
    std::sort(installed.begin(), installed.end());
    for (const auto& path : installed) {
        if (GameSettings.LevelNum >= MAX_LEVELS)
            break;
        auto& info = customLevels[GameSettings.LevelNum++ - LEVEL_NSHIPPED_LEVELS];
        info = {};
        const auto name = path.filename().string();
        strcpy_s(info.szName, name.c_str());
        sprintf_s(info.szDir, "D:\\levels\\%s", name.c_str());
        MultiByteToWideChar(CP_ACP, 0, name.c_str(), -1, info.strName, MAX_LEVEL_NAME);
        info.TrackType = TRACK_TYPE_USER;
        info.LevelClass = RACE_CLASS_NONE;
        info.ObtainFlags = LEVEL_SELECTABLE | LEVEL_AVAILABLE | LEVEL_MIRROR_AVAILABLE;
        if (std::filesystem::is_directory(path / "reversed"))
            info.ObtainFlags |= LEVEL_REVERSE_AVAILABLE | LEVEL_MIRROR_REVERSE_AVAILABLE;
        printf("Discovered custom track: %s (level %ld)\n", name.c_str(), GameSettings.LevelNum - 1);
    }
    for (int i = 0; i < GameSettings.LevelNum; ++i) {
        auto* info = GetLevelInfo(i);
        std::string directory = std::string(info->szDir).substr(3);
        auto base = std::filesystem::path(directory) / info->szName;
        std::ifstream inf(base.string() + ".inf");
        if (!inf) {
            SetLevelUnselectable(i);
            SetLevelUnavailable(i);
            continue;
        }
        std::string line;
        while (std::getline(inf, line)) {
            auto first = line.find_first_not_of(" \t");
            if (first == std::string::npos)
                continue;
            line.erase(0, first);
            if (line.rfind(";)", 0) == 0) {
                line.erase(0, 2);
                const auto property = line.find_first_not_of(" \t");
                if (property == std::string::npos) continue;
                line.erase(0, property);
            }
            int type = 0;
            char key[32]{};
            if (sscanf(line.c_str(), "%31s %d", key, &type) == 2 && !_stricmp(key, "GAMETYPE")) {
                if (type == 2)
                    info->TrackType = TRACK_TYPE_TRAINING;
                else if (type == 3)
                    info->TrackType = TRACK_TYPE_FRONTEND;
                else if (type == 1)
                    info->TrackType = TRACK_TYPE_BATTLE;
                else if (type == FR_INF_GAMETYPE_BOAT)
                    info->TrackType = TRACK_TYPE_BOAT;
            }
            if (_strnicmp(line.c_str(), "NAME", 4) || line.size() <= 4 ||
                !isspace(static_cast<unsigned char>(line[4])))
                continue;
            auto a = line.find_first_of("'\""),
                 b = a == std::string::npos ? std::string::npos : line.find(line[a], a + 1);
            if (a != std::string::npos && b != std::string::npos)
                MultiByteToWideChar(CP_ACP, 0, line.substr(a + 1, b - a - 1).c_str(), -1, info->strName,
                                    MAX_LEVEL_NAME);
        }
        if (info->TrackType == TRACK_TYPE_TRAINING || info->TrackType == TRACK_TYPE_FRONTEND)
            info->ObtainFlags = LEVEL_SELECTABLE | LEVEL_AVAILABLE;
        std::ifstream pan(base.string() + ".pan", std::ios::binary);
        int count = 0, start = 0;
        float length = 0;
        if (pan.read(reinterpret_cast<char*>(&count), 4) && count > 0) {
            pan.read(reinterpret_cast<char*>(&start), 4);
            pan.read(reinterpret_cast<char*>(&length), 4);
            info->Length = length / 200;
        }
    }
    // Names come from the .inf files above, not the directory enumeration.
    // Leave all shipped IDs untouched (cups/progression depend on them).
    std::sort(customLevels, customLevels + GameSettings.LevelNum - LEVEL_NSHIPPED_LEVELS,
              [](const LEVELINFO& a, const LEVELINFO& b) {
                  return catalogueLess(a.strName, a.szDir, b.strName, b.szDir);
              });
    GetLevelInfo(LEVEL_FRONTEND)->TrackType = TRACK_TYPE_FRONTEND;
    SetLevelSelectable(LEVEL_FRONTEND);
    SetLevelAvailable(LEVEL_FRONTEND);
    carParameters.clear();
    for (int i = 0; i < CARID_NTYPES; ++i)
        carParameters.push_back(std::string(CarDirs[i]) + "\\parameters.txt");
    std::vector<std::filesystem::path> extraCars;
    for (const auto& entry : std::filesystem::directory_iterator("cars")) {
        if (!entry.is_directory() || !std::filesystem::exists(entry.path() / "parameters.txt"))
            continue;
        bool stock = false;
        for (int i = 0; i < CARID_NTYPES; ++i) {
            std::string dir = CarDirs[i];
            auto name = dir.substr(dir.find_last_of("/\\") + 1);
            if (!_stricmp(name.c_str(), entry.path().filename().string().c_str()))
                stock = true;
        }
        if (!stock)
            extraCars.push_back(entry.path() / "parameters.txt");
    }
    std::sort(extraCars.begin(), extraCars.end());
    for (const auto& file : extraCars)
        carParameters.push_back(file.string());
    NCarTypes = long(carParameters.size());
    CarInfo = CreateCarInfo(NCarTypes);
    InitCarInfo(CarInfo, NCarTypes);
    installedCars.assign(NCarTypes, 0);
    bool stockVisualsComplete = true;
    // Rooftops activates the Dreamcast roster as well as its cup rules.
    // An incomplete active stock set must not leave rewards impossible to earn.
    const long stockCarCount = DoesLevelExist(LEVEL_ROOFTOPS) ? CARID_NTYPES : CARID_BIGVOLT;
    int current = 0;
    CarList = &current;
    CarListSize = 1;
    for (int i = 0; i < NCarTypes; ++i) {
        current = i;
        const auto& filename = carParameters[i];
        FILE* f = fopen(filename.c_str(), "r");
        if (!f) continue;
        try {
            if (!FrReadCarInfo(f, "D:", filename.c_str()))
                throw std::runtime_error("Invalid car parameters");
        } catch (const std::exception& error) {
            const long offset = ftell(f);
            fclose(f);
            const auto detail=filename + " (byte " + std::to_string(offset) + "): " + error.what();
            FrReportContentError("Car parameters",detail.c_str());
            CarInfo[i].Selectable=FALSE;
            continue;
        }
        fclose(f);
        installedCars[i] = 1;
        // Missing visual assets use placeholders; collision geometry still defines a usable car.
        const char* collision = CarInfo[i].CollFile;
        if (*collision && !std::filesystem::is_regular_file(FrPortableAssetPath(collision))) installedCars[i] = 0;
        if (i < stockCarCount) {
            if (*CarInfo[i].TPageFile && !std::filesystem::is_regular_file(FrResolveAsset(CarInfo[i].TPageFile)))
                stockVisualsComplete = false;
            for (const auto& file : CarInfo[i].ModelFile)
                if (*file && strcmp(file, "NONE") && !std::filesystem::is_regular_file(FrResolveAsset(file)))
                    stockVisualsComplete = false;
        }
        if (!installedCars[i]) continue;
        MoveCarCoM(&CarInfo[i], &CarInfo[i].CoMOffset);
        CarInfo[i].Rating =
            static_cast<CAR_RATING>((std::clamp)(long(CarInfo[i].Rating), 0L, long(RACE_CLASS_NTYPES - 1)));
        if (i >= CARID_NTYPES)
            CarInfo[i].ObtainMethod = CAR_OBTAIN_DEFAULT;
    }
    // Sort loaded custom cars together with their source paths BEFORE skins,
    // carboxes, saved selections or players start referring to catalogue IDs.
    struct LoadedCar {
        CAR_INFO info;
        FrCarOptions options;
        std::string path;
        std::wstring name;
        long source;
        unsigned char installed;
    };
    std::vector<LoadedCar> customCars;
    for (int i = CARID_NTYPES; i < NCarTypes; ++i)
        customCars.push_back({CarInfo[i], FrCarOptionsFor(i), carParameters[i],
                              catalogueName(CarInfo[i].Name), i, installedCars[i]});
    std::sort(customCars.begin(), customCars.end(), [](const LoadedCar& a, const LoadedCar& b) {
        return catalogueLess(a.name.c_str(), a.path.c_str(), b.name.c_str(), b.path.c_str());
    });
    std::vector<long> shadowSources;
    for (const auto& car : customCars)
        shadowSources.push_back(car.source);
    FrReorderCarShadows(CARID_NTYPES, shadowSources.data(), long(shadowSources.size()));
    for (size_t i = 0; i < customCars.size(); ++i) {
        installedCars[CARID_NTYPES + i] = customCars[i].installed;
        CarInfo[CARID_NTYPES + i] = customCars[i].info;
        FrCarOptionsFor(CARID_NTYPES + i) = customCars[i].options;
        carParameters[CARID_NTYPES + i] = std::move(customCars[i].path);
    }
    const long firstCar = FrFirstInstalledCar();
    if (firstCar < 0) throw std::runtime_error("No cars found. Install at least one complete car in cars/.");
    FrStockContentComplete = stockVisualsComplete;
    for (long i=0; i<stockCarCount; ++i) if (!FrCarInstalled(i)) FrStockContentComplete = FALSE;
    for (long i=0; i<LEVEL_ROOFTOPS; ++i) if (!DoesLevelExist(i)) FrStockContentComplete = FALSE;
    for (long i=0; i<NCarTypes; ++i) if (!FrCarInstalled(i)) {
        // Keep legacy IDs safe for internal preview references, but never list missing cars.
        CarInfo[i] = CarInfo[firstCar];
        CarInfo[i].Selectable = FALSE;
        FrCarOptionsFor(i).cpuSelectable = 0;
    }
    for (auto& player : gTitleScreenVars.PlayerData) player.iCarNum = firstCar;
    GameSettings.CarType = RegistrySettings.CarType = firstCar;
    long firstTrack=FrFirstTrackForMode(GAMETYPE_SINGLE);
    if (firstTrack < 0) firstTrack=FrFirstTrackForMode(GAMETYPE_TRAINING);
    if (firstTrack < 0) firstTrack=FrFirstTrackForMode(GAMETYPE_NETWORK_BATTLETAG);
    if (firstTrack < 0) throw std::runtime_error("No playable tracks found. Install at least one complete playable track in levels/.");
    gTitleScreenVars.iLevelNum = firstTrack;
    strcpy_s(RegistrySettings.LevelDir, GetLevelInfo(firstTrack)->szDir);
    std::vector<std::string> debugCars;
    for (const auto& file : carParameters)
        debugCars.push_back(std::filesystem::path(file).parent_path().filename().string());
    FrDebugSetCars(std::move(debugCars));
    FrDiscoverCarSkins();
    CarList = nullptr;
    CarListSize = 0;
    FrApplyDreamcastCup();
}

void FrLoadFrontendDataTextures() {
    TexInfo[TPAGE_ENVSTILL].Texture = FrLoadBitmapTexture("gfx/envfront.bmp", nullptr, false);
    TexInfo[TPAGE_ENVROLL].Texture = FrLoadBitmapTexture("gfx/envroll.bmp", nullptr, false);
    FrLoadCarBoxes();
    TexInfo[TPAGE_FX1].Texture = FrLoadBitmapTexture("cars/misc/carbox1.bmp", nullptr, false);
    TexInfo[TPAGE_FX2].Texture = FrLoadBitmapTexture("cars/misc/carbox2.bmp", nullptr, false);
    TexInfo[TPAGE_FX3].Texture = FrLoadBitmapTexture("cars/misc/carbox3.bmp", nullptr, false);
}

void FrTestCatalogueOrder() {
    if (!catalogueLess(L"Alpha", "z-folder", L"beta", "a-folder") ||
        catalogueLess(L"Zulu", "a-folder", L"apple", "z-folder") ||
        !catalogueLess(L"Same", "a-folder", L"same", "z-folder"))
        throw std::runtime_error("Catalogue must sort display names case-insensitively before paths");
    for (int i = 0; i < CARID_NTYPES; ++i)
        if (carParameters[i] != std::string(CarDirs[i]) + "\\parameters.txt")
            throw std::runtime_error("Stock car IDs changed during catalogue sorting");
    for (int i = CARID_NTYPES + 1; i < NCarTypes; ++i)
        if (catalogueLess(catalogueName(CarInfo[i].Name).c_str(), FrCarParameters(i),
                          catalogueName(CarInfo[i - 1].Name).c_str(), FrCarParameters(i - 1)))
            throw std::runtime_error("Custom cars are not ordered by display name");
    for (int i = 0; i < LEVEL_NSHIPPED_LEVELS; ++i)
        if (GetLevelInfo(i) != &DefaultLevelInfo[i])
            throw std::runtime_error("Stock track IDs changed during catalogue sorting");
    for (int i = LEVEL_NSHIPPED_LEVELS + 1; i < GameSettings.LevelNum; ++i) {
        const auto* a = GetLevelInfo(i - 1);
        const auto* b = GetLevelInfo(i);
        if (catalogueLess(b->strName, b->szDir, a->strName, a->szDir))
            throw std::runtime_error("Custom tracks are not ordered by display name");
    }
    printf("PASS display-name order: %ld custom cars, %ld custom tracks; stock IDs preserved\n",
           NCarTypes - CARID_NTYPES, GameSettings.LevelNum - LEVEL_NSHIPPED_LEVELS);
}

void FrTestOptionalContent(const char* scenario) {
    long cars=0;
    for (long i=0;i<NCarTypes;++i) {
        if (FrCarInstalled(i)) ++cars;
        if (!!CarInfo[i].Selectable != !!FrCarInstalled(i)) throw std::runtime_error("Missing car offered or installed car locked");
        if (!FrCarInstalled(i) && FrCarOptionsFor(i).cpuSelectable) throw std::runtime_error("Missing CPU car offered");
    }
    if (FrStockContentComplete || cars!=2 || FrIntroInstalled() || FrClockworkInstalled())
        throw std::runtime_error("Minimal installation detection failed");
    if (!FrModeInstalled(GAMETYPE_SINGLE) || FrModeInstalled(GAMETYPE_TRAINING) || FrModeInstalled(GAMETYPE_NETWORK_BATTLETAG))
        throw std::runtime_error("Unavailable game modes were offered");
    const bool custom=!strcmp(scenario,"custom"), bronze=!strcmp(scenario,"bronze");
    if (!!FrCustomAvailable()!=custom || !!FrModeInstalled(GAMETYPE_CHAMPIONSHIP)!=(custom||bronze))
        throw std::runtime_error("Championship availability does not match installed content");
    for (long c=1;c<RACE_CLASS_NTYPES;++c)
        if (!!FrCupInstalled(c)!=(bronze && c==1)) throw std::runtime_error("Incomplete stock cup offered");
    for (long i=0;i<GameSettings.LevelNum;++i) if (DoesLevelExist(i) &&
        (!(GetLevelInfo(i)->ObtainFlags & LEVEL_SELECTABLE) || !IsLevelAvailable(i) || !IsLevelReverseAvailable(i) ||
         !IsLevelMirrorAvailable(i) || !IsLevelMirrorReverseAvailable(i)))
        throw std::runtime_error("Installed track or track variant remained locked");
    for (int i=0;i<100;++i) if (!FrCarInstalled(PickRandomCar())) throw std::runtime_error("Random car picked missing stock content");
    puts("PASS optional content: installed cars only, unlocked tracks, filtered modes and cups");
}
