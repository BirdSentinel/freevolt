#include "system/fr_system_content.h"
#include "system/fr_system_asset_scope.h"
#include <algorithm>
#include <map>
#include <filesystem>
#include <string>
#include <vector>
#include <stdexcept>
#include "platform/fr_platform_engine_compat.h"
#include "render/fr_render_frame.h"
#include "vehicle/fr_vehicle_skins.h"
#include "system/fr_system_engine_headers.h"
#include "ui/fr_ui_title_screen.h"
#include "ui/fr_ui_car_preview.h"
#undef bool
namespace {
struct Skins {
    std::vector<std::string> files, names;
    int selected = 0;
};
std::vector<Skins> skins;
std::string lower(std::string s) {
    for (char& c : s)
        c = char(tolower(static_cast<unsigned char>(c)));
    return s;
}
std::filesystem::path diskPath(std::string s) {
    s = FrPortableAssetPath(s.c_str());
    return s;
}
} // namespace
void FrDiscoverCarSkins() {
    skins.clear();
    skins.resize(NCarTypes);
    for (long car = 0; car < NCarTypes; ++car) {
        if (!FrCarInstalled(car)) continue;
        auto& list = skins[car];
        list.files.push_back(CarInfo[car].TPageFile);
        list.names.push_back("Default");
        auto base = diskPath(CarInfo[car].TPageFile);
        std::error_code ec;
        if (!std::filesystem::is_directory(base.parent_path(), ec))
            continue;
        auto prefix = lower(base.stem().string()), extension = lower(base.extension().string());
        auto box = lower(diskPath(CarInfo[car].TCarBoxFile).stem().string());
        std::vector<std::filesystem::path> found;
        for (const auto& entry : std::filesystem::directory_iterator(base.parent_path())) {
            if (!entry.is_regular_file())
                continue;
            auto name = lower(entry.path().stem().string());
            if (lower(entry.path().extension().string()) != extension || name.size() <= prefix.size() ||
                name.compare(0, prefix.size(), prefix))
                continue;
            if (name.compare(0, 6, "carbox") == 0 || (!box.empty() && name.compare(0, box.size(), box) == 0))
                continue;
            found.push_back(entry.path());
        }
        std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) {
            return lower(a.filename().string()) < lower(b.filename().string());
        });
        for (const auto& file : found) {
            list.files.push_back(file.string());
            list.names.push_back(file.stem().string().substr(prefix.size()));
        }
    }
}
int FrCarSkinCount(long car) {
    return car >= 0 && car < long(skins.size()) ? int(skins[car].files.size()) : 1;
}
int FrSelectedCarSkin(long car) {
    return car >= 0 && car < long(skins.size()) ? skins[car].selected : 0;
}
const char* FrCarSkinName(long car) {
    return car >= 0 && car < long(skins.size()) && !skins[car].names.empty() ? skins[car].names[skins[car].selected].c_str() : "Default";
}
const char* FrCarSkinTexture(long car, int skin) {
    if (car < 0 || car >= NCarTypes)
        return "";
    if (car >= long(skins.size()) || skins[car].files.empty())
        return CarInfo[car].TPageFile;
    auto& list = skins[car];
    if (skin < 0 || skin >= int(list.files.size()))
        skin = 0;
    return list.files[skin].c_str();
}
void FrApplyCarSkin(PlayerStruct* player, int skin) {
    if (!player || GameSettings.GameType == GAMETYPE_CLOCKWORK ||
        (GameSettings.GameType == GAMETYPE_REPLAY && StartDataStorage.GameType == GAMETYPE_CLOCKWORK))
        return;
    auto path = FrCarSkinTexture(player->car.CarType, skin);
    if (*path)
        LoadTextureClever(const_cast<char*>(path), TPAGE_CAR_START + player->Slot, 256, 256, 0, CarTextureSet,
                          TRUE);
}
void FrCycleCarSkin(long car, int direction) {
    if (car < 0 || car >= long(skins.size()))
        return;
    auto& list = skins[car];
    const int previous = list.selected;
    list.selected = (list.selected + direction + int(list.files.size())) % int(list.files.size());
    // Reapplying reloads the texture from disk, so only do it on a real change.
    if (list.selected == previous)
        return;
    for (auto* player = PLR_PlayerHead; player; player = player->next)
        if (player->type == PLAYER_FRONTEND && player->car.CarType == car)
            FrApplyCarSkin(player, list.selected);
}

void FrSetSelectedCarSkin(long car, int skin) {
    if (car < 0 || car >= long(skins.size()) || skins[car].files.empty())
        return;
    const int count = int(skins[car].files.size());
    skins[car].selected = ((skin % count) + count) % count;
}

void FrSelectCarSkinPath(long car, const char* path) {
    if (car < 0 || car >= long(skins.size()))
        return;
    auto& list = skins[car];
    for (int i = 0; i < int(list.files.size()); ++i)
        if (lower(diskPath(list.files[i]).generic_string()) == lower(diskPath(path).generic_string())) {
            list.selected = i;
            return;
        }
}
static long testCar = -1;
static void testCarBoxMemory();
void FrCarAssetsTestAction(const char* action) {
    FrCarPreviewTestAction(action);
    if (!strcmp(action, "TEST_CARBOX_MEMORY")) {
        testCarBoxMemory();
        return;
    }
    if (!strcmp(action, "TEST_RACERS_16")) {
        gTitleScreenVars.numberOfCars = 16;
        return;
    }

    if (!strncmp(action, "TEST_EMPTY_PART_CAR:", 20) || !strncmp(action, "TEST_CAR:", 9)) {
        const std::string directory = action + (!strncmp(action, "TEST_CAR:", 9) ? 9 : 20);
        for (long i = 0; i < NCarTypes; ++i)
            if (lower(diskPath(CarInfo[i].ModelFile[0]).parent_path().filename().string()) ==
                lower(directory)) {
                testCar = i;
                GameSettings.CarType = gTitleScreenVars.pCurrentPlayer->iCarNum = i;
                return;
            }
        throw std::runtime_error("Missing empty-part regression car: " + directory);
    }

    if (!strcmp(action, "TEST_SINGLE_SKIN")) {
        for (long i = 0; i < NCarTypes; ++i)
            if (CarInfo[i].Selectable && FrCarSkinCount(i) == 1) {
                GameSettings.CarType = gTitleScreenVars.pCurrentPlayer->iCarNum = i;
                return;
            }
        throw std::runtime_error("No single-skin car available for preview regression");
    }
    if (strcmp(action, "TEST_CUSTOM_SKINS"))
        return;
    for (long i = CARID_NTYPES; i < NCarTypes; ++i) {
        if (!CarInfo[i].Selectable)
            throw std::runtime_error("Installed custom car is locked");
        FrVector3 pos;
        FrMatrix3 matrix;
        GetCarStartGrid(0, &pos, &matrix);
        auto* probe = PLR_CreatePlayer(PLAYER_FRONTEND, CTRL_TYPE_NONE, i, &pos, &matrix);
        if (!probe)
            throw std::runtime_error("Installed custom car cannot be instantiated");
        PLR_KillPlayer(probe);
    }
    printf("PASS instantiated all %ld installed custom cars\n", NCarTypes - CARID_NTYPES);
    for (long i = CARID_NTYPES; i < NCarTypes; ++i)
        if (CarInfo[i].Selectable && FrCarSkinCount(i) > 1) {
            testCar = i;
            GameSettings.CarType = gTitleScreenVars.pCurrentPlayer->iCarNum = i;
            skins[i].selected = 0;
            return;
        }
    throw std::runtime_error("No installed custom car with skins found for regression");
}
void FrCheckCarAssets(const char* label) {
    if (!strncmp(label, "box-", 4)) {
        const long car = GameSettings.CarType;
        MODEL_POLY face{};
        TEXINFO saved = TexInfo[TPAGE_WORLD_START + 6];
        const long loaded = FrApplyCarBoxFace(car, &face);
        TexInfo[TPAGE_WORLD_START + 6] = saved;
        if (!loaded)
            throw std::runtime_error("Expected custom/Dreamcast carbox was not loaded");
        if (!strncmp(label, "box-single-", 11)) {
            int selected = 0;
            for (auto* object = NextObjectOfType(OBJ_ObjectHead, OBJECT_TYPE_CARBOX); object;
                 object = NextObjectOfType(object->next, OBJECT_TYPE_CARBOX)) {
                const auto* box = static_cast<const OBJECT_CARBOX_OBJ*>(object->Data);
                if (box->State[0] != CARBOX_STACKED) ++selected;
            }
            if (selected != 1)
                throw std::runtime_error("Car selection must activate exactly one box");
        }
        puts("PASS custom/Dreamcast carbox loaded");
        return;
    }
    if (!strncmp(label, "preview-", 8)) {
        FrPlayer* preview = nullptr;
        for (auto* p = PLR_PlayerHead; p; p = p->next)
            if (p->car.CarType == testCar)
                preview = p;
        if (!preview || !preview->car.Rendered)
            throw std::runtime_error("Missing rendered custom preview");
        auto& car = preview->car;
        auto directory = lower(diskPath(CarInfo[car.CarType].ModelFile[0]).parent_path().filename().string());
        if (directory == "chapman" || directory == "ciagnik" || directory == "bulldog") {
            CAR_SHADOW_TABLE shadow{};
            TEXINFO saved = TexInfo[TPAGE_SHADOW];
            const long loaded = FrApplyCarShadow(car.CarType, &shadow);
            TexInfo[TPAGE_SHADOW] = saved;
            if (!loaded || shadow.twidth != 256 || shadow.theight != 256 || shadow.Left >= shadow.Right ||
                shadow.Back >= shadow.Front)
                throw std::runtime_error("Custom shadow texture or bounds missing");
            puts("PASS custom shadow uses its own image and bounds");
        }
        static FrVector3 parked{};
        static long parkedType = -1;
        if (!strncmp(label, "preview-stable-", 15)) {
            if (parkedType != car.CarType || fabs(car.Body->Centre.Pos.v[X] - parked.v[X]) > 0.01f ||
                fabs(car.Body->Centre.Pos.v[Z] - parked.v[Z]) > 0.01f)
                throw std::runtime_error("Preview rolled away during skin selection");
            puts("PASS preview remains parked during skin selection");
        } else {
            parked = car.Body->Centre.Pos;
            parkedType = car.CarType;
        }
        if (CarInfo[car.CarType].Spinner.Type == 2) {
            const REAL previous = car.Wheel[FL].TurnAngle;
            for (REAL angle : {0.f, 0.25f, -0.25f, 0.f}) {
                car.Wheel[FL].TurnAngle = angle;
                BuildCarMatricesNew(&car);
                FrMatrix3 expected;
                BuildRotation3D(car.Spinner.Axis.v[X], car.Spinner.Axis.v[Y], car.Spinner.Axis.v[Z],
                                angle * car.Spinner.AngVel, &expected);
                for (int k = 0; k < 9; ++k)
                    if (fabs(expected.m[k] - car.Spinner.Matrix.m[k]) > 0.0001f)
                        throw std::runtime_error("Spinner does not follow steering");
            }
            car.Wheel[FL].TurnAngle = previous;
            BuildCarMatricesNew(&car);
            puts("PASS spinner follows steering in both directions and stops at neutral");
        }
        return;
    }

    if (!strncmp(label, "empty-car-", 10)) {
        if (!PLR_LocalPlayer || PLR_LocalPlayer->car.CarType != testCar)
            throw std::runtime_error("Wrong empty-part regression car");
        auto& cm = PLR_LocalPlayer->carmodels;
        int emptySprings = 0;
        for (int wheel = 0; wheel < 4; ++wheel)
            if (CarHasSpring(&PLR_LocalPlayer->car, wheel)) {
                auto* model = cm.Spring[wheel];
                if (!model[0].PolyNum) {
                    ++emptySprings;
                    for (int lod = 0; lod < MAX_CAR_LOD; ++lod)
                        if (model[lod].PolyNum || model[lod].VertNum || model[lod].AllocPtr ||
                            model[lod].PolyPtr || model[lod].VertPtr)
                            throw std::runtime_error("Empty spring retains model data");
                }
            }
        if (emptySprings != 4 || !PLR_LocalPlayer->car.Rendered)
            throw std::runtime_error("Empty spring drawing regression not exercised");
        puts("PASS rendered car with four empty spring models without LOD underflow");
        return;
    }

    if (!strcmp(label, "ai-menu-default") || !strcmp(label, "ai-menu-limit")) {
        if (gTitleScreenVars.numberOfCars != (!strcmp(label, "ai-menu-default") ? 8 : 16))
            throw std::runtime_error("Race car-count menu bounds/default incorrect");
        return;
    }
    if (!strncmp(label, "ai-field-", 9)) {
        const int expected = strstr(label, "default") ? 8 : 16;
        if (StartData.PlayerNum != expected || NumPlayers != expected)
            throw std::runtime_error("Wrong AI field size");
        for (auto* player = PLR_PlayerHead; player; player = player->next) {
            auto& entry = StartData.PlayerData[player->Slot];
            if (entry.SkinNum < 0 || entry.SkinNum >= FrCarSkinCount(player->car.CarType))
                throw std::runtime_error("AI skin index belongs to a different car");
            if (lower(diskPath(TexInfo[TPAGE_CAR_START + player->Slot].File).generic_string()) !=
                lower(diskPath(FrCarSkinTexture(player->car.CarType, int(entry.SkinNum))).generic_string()))
                throw std::runtime_error("AI race texture does not match chosen skin");
        }
        puts("PASS racer count and per-car skin texture bindings");
        return;
    }
    if (strncmp(label, "car-assets-", 11))
        return;
    if (testCar < CARID_NTYPES || !CarInfo[testCar].Selectable)
        throw std::runtime_error("Custom car unavailable in menu");
    const bool base = !strcmp(label, "car-assets-default");
    if (FrSelectedCarSkin(testCar) != (base ? 0 : 1))
        throw std::runtime_error("Left/right did not select the expected car skin");
    int previousPreview = 0, currentPreview = 0;
    for (auto* player = PLR_PlayerHead; player; player = player->next) {
        if (GameSettings.Level == LEVEL_FRONTEND && CarHasAerial(&player->car)) {
            for (int part = 0; part < 2; ++part) {
                auto* model = player->carmodels.Aerial[part];
                for (long f = 0; f < model->PolyNum; ++f)
                    if (model->PolyPtr[f].Tpage != FV_FRONTEND_AERIAL_PAGE)
                        throw std::runtime_error("Menu aerial samples car-box texture page");
            }
        }
        if (player->type == PLAYER_FRONTEND &&
            player->car.CarType == gTitleScreenVars.pCurrentPlayer->iCarNum)
            ++currentPreview;
        if (player->car.CarType == testCar) {
            if (player->type == PLAYER_FRONTEND)
                ++previousPreview;
            const auto actual =
                lower(diskPath(TexInfo[TPAGE_CAR_START + player->Slot].File).generic_string());
            const auto expected =
                lower(diskPath(FrCarSkinTexture(testCar, FrSelectedCarSkin(testCar))).generic_string());
            if (actual != expected)
                throw std::runtime_error("Selected skin was lost between car preview and race");
        }
    }
    if ((!strcmp(label, "car-assets-back") || !strcmp(label, "car-assets-persist")) && previousPreview != 1)
        throw std::runtime_error("Previous preview disappeared before its replacement box arrived");
    if (!strcmp(label, "car-assets-replaced") && (previousPreview != 0 || currentPreview != 1))
        throw std::runtime_error("New box did not replace the previous preview with exactly one chosen car");
    if (strstr(label, "race") && (!PLR_LocalPlayer || PLR_LocalPlayer->car.CarType != testCar ||
                                  StartData.PlayerData[StartData.LocalPlayerNum].SkinNum != 1))
        throw std::runtime_error("Custom car/skin did not reach race start data");
    printf("PASS custom car %ld/%ld, skin %d/%d: %s\n", testCar, NCarTypes, FrSelectedCarSkin(testCar),
           FrCarSkinCount(testCar), FrCarSkinName(testCar));
}

void FrAssignRaceCarSkins() {
    if (StartData.GameType == GAMETYPE_CLOCKWORK)
        return;
    for (long i = 0; i < StartData.PlayerNum; ++i) {
        auto& entry = StartData.PlayerData[i];
        entry.SkinNum = entry.PlayerType == PLAYER_CPU ? rand() % FrCarSkinCount(entry.CarType)
                                                       : FrSelectedCarSkin(entry.CarType);
    }
}

void FrTestRaceCarSkins() {
    if (DEFAULT_RACE_CARS != 8 || MAX_RACE_CARS != 16 || TPAGE_FONT < TPAGE_CAR_START + 16)
        throw std::runtime_error("Race capacity/texture layout mismatch");
    long varied = -1;
    for (long car = 0; car < NCarTypes; ++car)
        if (FrCarSkinCount(car) > 1) {
            varied = car;
            break;
        }
    if (varied < 0)
        throw std::runtime_error("No multi-skin car installed for AI regression");
    const auto saved = StartData;
    const auto gameType = GameSettings.GameType;
    const auto gridType = LEV_StartGrid;
    StartData.PlayerNum = 16;
    StartData.GameType = GAMETYPE_SINGLE;
    for (int i = 0; i < 16; ++i) {
        auto& e = StartData.PlayerData[i];
        e.PlayerType = i ? PLAYER_CPU : PLAYER_LOCAL;
        e.CarType = varied;
    }
    std::vector<int> seen(FrCarSkinCount(varied));
    for (int trial = 0; trial < 64; ++trial) {
        FrAssignRaceCarSkins();
        if (StartData.PlayerData[0].SkinNum != FrSelectedCarSkin(varied))
            throw std::runtime_error("AI randomization changed the human skin");
        for (int i = 1; i < 16; ++i) {
            long skin = StartData.PlayerData[i].SkinNum;
            if (skin < 0 || skin >= long(seen.size()))
                throw std::runtime_error("Invalid random AI skin");
            ++seen[skin];
        }
    }
    if (std::count_if(seen.begin(), seen.end(), [](int n) { return n > 0; }) < 2)
        throw std::runtime_error("AI always chooses the default skin");
    GameSettings.GameType = GAMETYPE_SINGLE;
    for (int type : {0, 1, 3, 4, 5, -1, 6, 999}) {
        LEV_StartGrid = type;
        FrVector3 positions[16];
        FrMatrix3 matrix;
        for (int i = 0; i < 16; ++i) {
            GetCarStartGrid(i, &positions[i], &matrix);
            for (int j = 0; j < i; ++j) {
                float d = 0;
                for (int axis = 0; axis < 3; ++axis) {
                    float delta = positions[i].v[axis] - positions[j].v[axis];
                    d += delta * delta;
                }
                if (d < 10000)
                    throw std::runtime_error("Extended race grid overlaps");
            }
        }
    }
    const auto origin = LEV_StartPos;
    const auto rotation = LEV_StartRot;
    SetVecZero(&LEV_StartPos);
    LEV_StartRot = 0;
    for (int type : {4, 5}) {
        LEV_StartGrid = type;
        const float expectedX[] = {0, 256, 512, 0, 256, 512, 0, 256, 512, 0, 256, 512, 0, 256, 512, 0};
        const float expectedZ[] = {0,    -40,  0,    -300, -340,  -300,  -600,  -640,
                                   -600, -900, -940, -900, -1200, -1240, -1200, -1500};
        for (int i = 0; i < 16; ++i) {
            FrVector3 pos;
            FrMatrix3 matrix;
            GetCarStartGrid(i, &pos, &matrix);
            if (pos.v[X] != expectedX[i] * (type == 4 ? 1 : -1) || pos.v[Y] != 0 || pos.v[Z] != expectedZ[i])
                throw std::runtime_error("PC three-column starting grid differs from track format");
        }
    }
    LEV_StartPos = origin;
    LEV_StartRot = rotation;
    StartData = saved;
    GameSettings.GameType = gameType;
    LEV_StartGrid = gridType;
    puts("PASS AI random skins, player skin preservation, 16 unique grid positions and isolated texture "
         "slots");
}

namespace {
const char* dcCars[] = {"bigvolt", "bossvolt", "jg6rc", "tc12",    "tc10",     "tc8",       "tc11",
                        "tc9",     "jg1jg7",   "tc7",   "jg3loco", "jg4snw35", "jg5purpxl", "jg2fulonx"};
std::vector<FrTexture*> carBoxes;
std::vector<bool> carBoxAttempted;
FrTexture* dcBoxes[2]{};
int dcCar(long car) {
    if (car < 0 || car >= NCarTypes)
        return -1;
    auto dir = lower(diskPath(CarInfo[car].ModelFile[0]).parent_path().filename().string());
    for (int i = 0; i < 14; ++i)
        if (dir == dcCars[i])
            return i;
    return -1;
}
} // namespace
long FrResolveBoxCar(long stock) {
    if (stock < 35 || stock > 48)
        return stock;
    for (long i = 0; i < NCarTypes; ++i)
        if (dcCar(i) == stock - 35)
            return i;
    return -2; // Missing content leaves a plain box, never a different custom car.
}
long FrUsesGenericCarBox(long car) {
    if (car <= CARID_PANGA) return FALSE;
    // Dreamcast showrooms contain dedicated boxes. Older showrooms still need
    // the generic fallback, but both must never select the same car at once.
    for (auto* object = NextObjectOfType(OBJ_ObjectHead, OBJECT_TYPE_CARBOX); object;
         object = NextObjectOfType(object->next, OBJECT_TYPE_CARBOX)) {
        const auto* box = static_cast<const OBJECT_CARBOX_OBJ*>(object->Data);
        if (box->CarType == car) return FALSE;
    }
    return TRUE;
}
void FrFreeCarBoxes() {
    for (auto* t : carBoxes)
        if (t)
            t->Release();
    carBoxes.clear();
    carBoxAttempted.clear();
    for (auto*& t : dcBoxes) {
        if (t)
            t->Release();
        t = nullptr;
    }
}
void FrLoadCarBoxes() {
    if (carBoxes.size() == size_t(NCarTypes))
        return;
    FrFreeCarBoxes();
    carBoxes.resize(NCarTypes);
    // Only the boxes actually drawn by the frontend need images. Loading every
    // installed car here exhausts a 32-bit process before the main menu opens.
    carBoxAttempted.resize(NCarTypes);
    for (int i = 0; i < 2; ++i) {
        char file[80];
        sprintf(file, "cars/misc/carbox%d.bmp", i + 4);
        try {
            dcBoxes[i] = FrLoadBitmapTexture(file, nullptr, false);
        } catch (const std::exception& e) {
            printf("Dreamcast carbox fallback: %s\n", e.what());
        }
    }
}
long FrApplyCarBoxFace(long car, void* polygon) {
    if (car < 0 || car >= NCarTypes)
        return FALSE;
    FrLoadCarBoxes();
    if (!carBoxAttempted[car]) {
        carBoxAttempted[car] = true;
        auto file = diskPath(CarInfo[car].TCarBoxFile).string();
        if (FrCarInstalled(car) && !file.empty()) {
            try {
                // These are small box faces, not full-screen car artwork.
                carBoxes[car] = FrLoadBitmapTexture(file.c_str(), nullptr, false, false, false, 128);
            } catch (const std::exception& e) {
                printf("Carbox fallback: %s: %s\n", file.c_str(), e.what());
            }
        }
    }
    auto* p = static_cast<MODEL_POLY*>(polygon);
    auto* texture = car < static_cast<long>(carBoxes.size()) ? carBoxes[car] : nullptr;
    float x = 0, y = 0, size = 1;
    int dc = dcCar(car);
    if (!texture && dc >= 0) {
        texture = dcBoxes[dc >= 2 && dc <= 10 ? 0 : 1];
        size = 84.f / 256.f;
        if (dc < 2) {
            x = (1 + 85 * dc) / 256.f;
            y = 86.f / 256.f;
        } else if (dc <= 10) {
            x = (1 + 85 * ((dc - 2) % 3)) / 256.f;
            y = (1 + 85 * ((dc - 2) / 3)) / 256.f;
        } else {
            x = (1 + 85 * (dc - 11)) / 256.f;
            y = 1.f / 256.f;
        }
    }
    if (!texture)
        return FALSE;
    const int page = TPAGE_WORLD_START + 6;
    TexInfo[page].Texture = texture;
    TexInfo[page].Active = TRUE;
    TexInfo[page].Width = texture->width;
    TexInfo[page].Height = texture->height;
    p->Tpage = page;
    p->tu0 = x + size;
    p->tv0 = y;
    p->tu1 = x + size;
    p->tv1 = y + size;
    p->tu2 = x;
    p->tv2 = y + size;
    p->tu3 = x;
    p->tv3 = y;
    return TRUE;
}

static void testCarBoxMemory() {
    const TEXINFO saved = TexInfo[TPAGE_WORLD_START + 6];
    FrFreeCarBoxes();
    FrLoadCarBoxes();
    if (std::any_of(carBoxes.begin(), carBoxes.end(), [](FrTexture* t) { return t != nullptr; }))
        throw std::runtime_error("Car boxes were eagerly loaded at startup");
    unsigned loaded = 0;
    size_t bytes = 0;
    for (long car = 0; car < NCarTypes; ++car) {
        MODEL_POLY face{};
        FrApplyCarBoxFace(car, &face);
        auto* texture = carBoxes[car];
        if (!texture) continue;
        if (texture->width > 128 || texture->height > 128)
            throw std::runtime_error("Unbounded car box thumbnail");
        FrApplyCarBoxFace(car, &face);
        if (carBoxes[car] != texture)
            throw std::runtime_error("Car box was loaded twice");
        ++loaded;
        bytes += size_t(texture->width) * texture->height * 4;
    }
    TexInfo[TPAGE_WORLD_START + 6] = saved;
    if (!loaded) throw std::runtime_error("No car box images tested");
    printf("PASS lazy car boxes: %u images, %zu bytes of base pixels, maximum 128x128\n", loaded, bytes);
}

namespace {
struct CustomShadow {
    std::string file;
    FrTexture* texture = nullptr;
    bool attempted = false, hasBounds = false;
    float bounds[5]{};
    long index = -1;
};
std::map<long, CustomShadow> customShadows;
} // namespace
void FrReorderCarShadows(long first, const long* sources, long count) {
    auto reordered = customShadows;
    for (long i = 0; i < count; ++i)
        reordered.erase(first + i);
    for (long i = 0; i < count; ++i) {
        const auto found = customShadows.find(sources[i]);
        if (found != customShadows.end())
            reordered[first + i] = found->second;
    }
    customShadows.swap(reordered);
}

void FrSetCarShadow(long car, const char* file, const float* bounds, long index) {
    auto& sh = customShadows[car];
    if (file) {
        if (sh.texture)
            sh.texture->Release();
        sh.texture = nullptr;
        sh.attempted = false;
        sh.file = diskPath(file).string();
    }
    if (bounds) {
        std::copy(bounds, bounds + 5, sh.bounds);
        sh.hasBounds = true;
    }
    if (index != -2)
        sh.index = index;
}
extern CAR_SHADOW_TABLE CarShadowTable[];
long FrApplyCarShadow(long car, void* table) {
    auto found = customShadows.find(car);
    if (found == customShadows.end())
        return FALSE;
    auto& cfg = found->second;
    auto& sh = *static_cast<CAR_SHADOW_TABLE*>(table);
    if (!cfg.attempted) {
        cfg.attempted = true;
        if (!cfg.file.empty())
            try {
                cfg.texture = FrLoadBitmapTexture(cfg.file.c_str(), nullptr, false);
            } catch (const std::exception& e) {
                printf("Car shadow fallback: %s\n", e.what());
            }
    }
    if (cfg.texture) {
        TexInfo[TPAGE_SHADOW].Texture = cfg.texture;
        TexInfo[TPAGE_SHADOW].Active = TRUE;
        TexInfo[TPAGE_SHADOW].Width = cfg.texture->width;
        TexInfo[TPAGE_SHADOW].Height = cfg.texture->height;
        sh.tu = sh.tv = 0;
        sh.twidth = sh.theight = 256;
    } else if (cfg.index >= 0 && cfg.index <= CARID_PANGA)
        sh = CarShadowTable[cfg.index];
    if (cfg.hasBounds) {
        const auto& offset = CarInfo[car].CoMOffset;
        sh.Left = cfg.bounds[0] + offset.v[X];
        sh.Right = cfg.bounds[1] + offset.v[X];
        sh.Front = cfg.bounds[2] + offset.v[Z];
        sh.Back = cfg.bounds[3] + offset.v[Z];
        sh.Height = cfg.bounds[4] + offset.v[Y];
    }
    return cfg.texture != nullptr;
}
