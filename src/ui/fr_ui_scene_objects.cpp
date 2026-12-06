#include "render/fr_render_frontend_scene.h"
#include "ui/fr_ui_scene_objects.h"
#include "platform/fr_platform_engine_compat.h"
#include "render/fr_render_frame.h"
#include "render/fr_render_cpu_profile.h"
#include "race/fr_race_split_screen.h"
#include <stdexcept>
#include <string>
#include <cstdio>

#include "system/fr_system_engine.h"
#include "system/fr_system_globals.h"
#include "math/fr_math_geometry.h"
#include "render/fr_render_models.h"
#include "object/fr_object_factory.h"
void InitNameWheelStuff();
void InitCarBoxStuff();
#include "camera/fr_camera_camera.h"
#include "system/fr_system_settings.h"
#include "system/fr_system_engine_headers.h"
#include "render/fr_render_world.h"
#include "render/fr_render_sparks.h"
#include "object/fr_object_instances.h"
#include "render/fr_render_mirrors.h"
#include "ui/fr_ui_title_screen.h"
void DefaultPhysicsLoop();
extern char (*FrLightVisibleCube)(CUBE_HEADER*);
extern short (*FrCollectCubeLights)(CUBE_HEADER*);
extern short FrCollectCubeLightList(CUBE_HEADER*);
#undef bool
OBJECT_INIT_DATA ObjInitData[OBJECT_TYPE_MAX]{};
OBJECT* OBJ_ObjectHead = nullptr;
LEVEL_MODEL LevelModel[MAX_LEVEL_MODELS]{};
char* LevelModelList[] = {
    // - removed 'static' b/c exporting is easier if this is global
    //
    //    "models\\barrel",
    //    "models\\beachball",
    //    "models\\mercury",
    //    "models\\venus",
    //    "models\\earth",
    //    "models\\mars",
    //    "models\\jupiter",
    //    "models\\saturn",
    //    "models\\uranus",
    //    "models\\neptune",
    //    "models\\pluto",
    //    "models\\moon",
    //    "models\\rings",
    //    "models\\plane",
    //    "models\\plane2",
    //    "models\\copter",
    //    "models\\copter2",
    //    "models\\copter3",
    //    "models\\dragon1",
    //    "models\\dragon2",
    //    "models\\water",
    //    "models\\boat1",
    //    "models\\boat2",
    //    "models\\speedup",
    //    "models\\radar",
    //    "models\\balloon",
    //    "models\\horse",
    //    "models\\train",
    //    "models\\train2",
    //    "models\\train3",
    //    "models\\light1",
    //    "models\\light2",
    //    "models\\light3",
    //    "models\\football",
    //    "models\\spaceman",
    //    "models\\pickup",
    //    "models\\flap",
    //    //"models\\laser",
    //    "edit\\spot",
    //    "models\\firework",
    //    "models\\ball",
    //    "models\\wbomb",
    //    "models\\ball",
    //    "models\\cone",
    //    "models\\Probe",
    //    "models\\spbase",
    //    "models\\sphead",
    //    "models\\sphose",
    //    "models\\basketball",
    //    "levels\\frontend\\BigScreen",
    //    "levels\\frontend\\ClockBody",
    //    "levels\\frontend\\ClockHandLarge",
    //    "levels\\frontend\\ClockHandSmall",
    //    "levels\\frontend\\ClockDisc",
    //    "levels\\frontend\\CarBox",
    //    "levels\\frontend\\PlainBox",
    //    "levels\\frontend\\namestand",
    //    "levels\\frontend\\namewheel",
    //    "models\\stream",
    //    "levels\\frontend\\cup04",
    //    "levels\\frontend\\cup02",
    //    "levels\\frontend\\cup01",
    //    "levels\\frontend\\cup03",
    //    "models\\star",
    //    "models\\tumble_weed",
    //    "levels\\frontend\\smallscreen",
    //    "models\\lantern",
    //    "models\\slider",
    //    "models\\bottle",
    //    "models\\poolwater",
    //    "models\\gardenwater1",
    //    "models\\gardenwater2",
    //    "models\\gardenwater3",
    //    "models\\gardenwater4",
    //    "models\\bucket",
    //    "models\\trafficcone",
    //    "models\\n2trafficcone",
    //    "models\\lantern",//"models\\can",
    //    "models\\lantern",//"models\\lilo",
    //    "models\\shiplight",
    //    "models\\packet",
    //    "models\\packet1",
    //    "models\\abcblock",
    //    "models\\spbasegarden",
    //    "models\\spheadgarden",
    "D:\\models\\barrel", "D:\\models\\beachball", "D:\\models\\mercury", "D:\\models\\venus",
    "D:\\models\\earth", "D:\\models\\mars", "D:\\models\\jupiter", "D:\\models\\saturn",
    "D:\\models\\uranus", "D:\\models\\neptune", "D:\\models\\pluto", "D:\\models\\moon", "D:\\models\\rings",
    "D:\\models\\plane", "D:\\models\\plane2", "D:\\models\\copter", "D:\\models\\copter2",
    "D:\\models\\copter3", "D:\\models\\dragon1", "D:\\models\\dragon2", "D:\\models\\water",
    "D:\\models\\boat1", "D:\\models\\boat2", "D:\\models\\speedup", "D:\\models\\radar",
    "D:\\models\\balloon", "D:\\models\\horse", "D:\\models\\train", "D:\\models\\train2",
    "D:\\models\\train3", "D:\\models\\light1", "D:\\models\\light2", "D:\\models\\light3",
    "D:\\models\\football", "D:\\models\\spaceman", "D:\\models\\pickup", "D:\\models\\flap",
    //"D:\\models\\laser",
    "D:\\edit\\spot", "D:\\models\\firework", "D:\\models\\ball", "D:\\models\\wbomb", "D:\\models\\ball",
    "D:\\models\\cone", "D:\\models\\Probe", "D:\\models\\spbase", "D:\\models\\sphead", "D:\\models\\sphose",
    "D:\\models\\basketball", "D:\\levels\\frontend\\BigScreen", "D:\\levels\\frontend\\ClockBody",
    "D:\\levels\\frontend\\ClockHandLarge", "D:\\levels\\frontend\\ClockHandSmall",
    "D:\\levels\\frontend\\ClockDisc", "D:\\levels\\frontend\\CarBox", "D:\\levels\\frontend\\PlainBox",
    "D:\\levels\\frontend\\namestand", "D:\\levels\\frontend\\namewheel", "D:\\models\\stream",
    "D:\\levels\\frontend\\cup04", "D:\\levels\\frontend\\cup02", "D:\\levels\\frontend\\cup01",
    "D:\\levels\\frontend\\cup03", "D:\\models\\star", "D:\\models\\tumble_weed",
    "D:\\levels\\frontend\\smallscreen", "D:\\models\\lantern", "D:\\models\\slider", "D:\\models\\bottle",
    "D:\\models\\poolwater", "D:\\models\\gardenwater1", "D:\\models\\gardenwater2",
    "D:\\models\\gardenwater3", "D:\\models\\gardenwater4", "D:\\models\\bucket", "D:\\models\\trafficcone",
    "D:\\models\\n2trafficcone",
    "D:\\models\\lantern", //"D:\\models\\can",
    "D:\\models\\lantern", //"D:\\models\\lilo",
    "D:\\models\\shiplight", "D:\\models\\packet", "D:\\models\\packet1", "D:\\models\\abcblock",
    "D:\\models\\spbasegarden", "D:\\models\\spheadgarden",
    //$END_MODIFICATIONS
};
OBJECT* NextObjectOfType(OBJECT* objStart, long type) {
    OBJECT* obj;

    for (obj = objStart; obj != NULL; obj = obj->next) {

        if (obj->Type == type) {
            return obj;
        }
    }

    return NULL;
}
long LoadOneLevelModel(long id, long flag, struct renderflags renderflag, long tpage) {
    long i, rgbper;
    char buf[128];
    FILE* fp;

    // look for existing model

    for (i = 0; i < MAX_LEVEL_MODELS; i++) {
        if (LevelModel[i].ID == id) {
            LevelModel[i].RefCount++;
            return i;
        }
    }
    // find new slot

    for (i = 0; i < MAX_LEVEL_MODELS; i++) {
        if (LevelModel[i].ID == -1) {

            // load model

            sprintf(buf, "%s.m", LevelModelList[id]);

            if (flag)
                rgbper = CurrentLevelInfo.ModelRGBper;
            else
                rgbper = 100;

            if (!LoadModel(buf, &LevelModel[i].Model, (char)tpage, 1, LOADMODEL_OFFSET_TPAGE, rgbper))
                return -1;

            // load coll skin

            LevelModel[i].CollSkin.Convex = NULL;
            LevelModel[i].CollSkin.Sphere = NULL;
            LevelModel[i].CollSkin.CollPoly = NULL;
            sprintf(buf, "%s.hul", LevelModelList[id]);
            if ((fp = fopen(buf, "rb")) != NULL) {
                if ((LevelModel[i].CollSkin.Convex = LoadConvex(fp, &LevelModel[i].CollSkin.NConvex)) !=
                    NULL) {
                    if ((LevelModel[i].CollSkin.Sphere = LoadSpheres(fp, &LevelModel[i].CollSkin.NSpheres)) !=
                        NULL) {
                        LevelModel[i].CollSkin.CollType = BODY_COLL_CONVEX;
                        MakeTightLocalBBox(&LevelModel[i].CollSkin);
                    }
                }
                fclose(fp);
            } else {
                sprintf(buf, "%s.ncp", LevelModelList[id]);
                if ((fp = fopen(buf, "rb")) != NULL) {
                    LevelModel[i].CollSkin.CollPoly =
                        LoadNewCollPolys(fp, &LevelModel[i].CollSkin.NCollPolys);
                    fclose(fp);
                }
            }

            // set ID / ref count

            LevelModel[i].ID = id;
            LevelModel[i].RefCount = 1;
            return i;
        }
    }

    // slots full

    return -1;
}

void FreeOneLevelModel(long slot) {

    // skip if empty

    if (LevelModel[slot].ID == -1)
        return;

    // dec ref count

    LevelModel[slot].RefCount--;

    // free model + coll if no owners

    if (LevelModel[slot].RefCount < 1) {
        FreeModel(&LevelModel[slot].Model, 1);
        DestroyConvex(LevelModel[slot].CollSkin.Convex, LevelModel[slot].CollSkin.NConvex);
        LevelModel[slot].CollSkin.Convex = NULL;
        LevelModel[slot].CollSkin.NConvex = 0;
        DestroySpheres(LevelModel[slot].CollSkin.Sphere);
        LevelModel[slot].CollSkin.Sphere = NULL;
        LevelModel[slot].CollSkin.NSpheres = 0;
        LevelModel[slot].ID = -1;
        DestroyCollPolys(LevelModel[slot].CollSkin.CollPoly);
        LevelModel[slot].CollSkin.CollPoly = NULL;
        LevelModel[slot].CollSkin.NCollPolys = 0;
    }
}
static bool frontendWorldLoaded = false;
static FrontendScene* frontendScene = nullptr;
extern decltype(&CheckModelMeshFx) FrModelMeshFx;
extern void (*FrDrawInstances)();
void FrCreateFrontendCars();
static void loadSceneObjects(const char* base, bool race) {
    OBJ_InitObjSys();
    PLR_InitPlayers();
    SetupMassiveBody();
    InitFields();
    FLD_GravityField =
        AddLinearField(FIELD_PARENT_NONE, FIELD_PRIORITY_MAX, &ZeroVector, &Identity, &FLD_GlobalBBox,
                       &FLD_GlobalSize, &DownVec, FLD_Gravity, ZERO, FIELD_ACC);
    InitWindField();
    InitSparks();
    InitLights();
    void FrLoadParticleProperties(const char*);
    FrLoadParticleProperties(base);
    FILE* lighting = fopen((std::string(base) + ".lit").c_str(), "rb");
    // Missing optional lighting means use the baked vertex lighting.
    long lightCount = 0;
    if (lighting)
        fread(&lightCount, 4, 1, lighting);
    if (lightCount < 0 || lightCount > LIGHT_MAX)
        throw std::runtime_error("Invalid frontend lights");
    for (long i = 0; i < lightCount; ++i) {
        FILELIGHT f{};
        if (fread(&f, sizeof(f), 1, lighting) != 1)
            throw std::runtime_error("Truncated frontend lights");
        auto& l = Light[i];
        l.x = f.x;
        l.y = f.y;
        l.z = f.z;
        l.Reach = f.Reach;
        l.DirMatrix = f.DirMatrix;
        l.Cone = f.Cone;
        l.r = long(f.r);
        l.g = long(f.g);
        l.b = long(f.b);
        l.Flag = f.Flag;
        l.Type = f.Type;
        l.Speed = f.Speed;
        if (l.Type == LIGHT_SHADOW)
            l.Flag &= ~LIGHT_FLICKER;
        ProcessOneLight(&l);
    }
    if (lighting)
        fclose(lighting);
    ProcessLights();
    if (!race)
        CAI_InitCatchUp(DIFFICULTY_EASY);
    if (!race && GameSettings.GameType != GAMETYPE_INTRO)
        CurrentLevelInfo.ModelRGBper = 100;
    if (!race)
        CurrentLevelInfo.RockTimeX = CurrentLevelInfo.RockTimeZ = 1;
    {
        LoadInstanceModels();
        LoadInstances(race ? GetLevelFilename("fin", FILENAME_MAKE_BODY | FILENAME_GAME_SETTINGS)
                           : (std::string(base) + ".fin").data());
        BuildInstanceCollPolys();
    }
    FILE* coll = fopen((std::string(base) + ".ncp").c_str(), "rb");
    if (!coll)
        throw std::runtime_error("Missing frontend collision geometry");
    COL_WorldCollPoly = LoadNewCollPolys(coll, &COL_NWorldCollPolys);
    if (!COL_WorldCollPoly || !LoadGridInfo(coll))
        throw std::runtime_error("Invalid frontend collision grid");
    fclose(coll);
    ClearBBox(&OutOfBoundsBox);
    for (int i = 0; i < COL_NWorldCollPolys; ++i) {
        auto& b = COL_WorldCollPoly[i].BBox;
        FrVector3 a = {{b.XMin, b.YMin, b.ZMin}}, z = {{b.XMax, b.YMax, b.ZMax}};
        AddPosRadToBBox(&OutOfBoundsBox, &a, 20000);
        AddPosRadToBBox(&OutOfBoundsBox, &z, 20000);
    }
    LoadAiZones(race ? GetLevelFilename("taz", FILENAME_MAKE_BODY | FILENAME_GAME_SETTINGS)
                     : (std::string(base) + ".taz").data());
    LoadAiNodes(race ? GetLevelFilename("fan", FILENAME_MAKE_BODY | FILENAME_GAME_SETTINGS)
                     : (std::string(base) + ".fan").data());
    ZoneAiNodes();
    LoadPosNodes(race ? GetLevelFilename("pan", FILENAME_MAKE_BODY | FILENAME_GAME_SETTINGS)
                      : (std::string(base) + ".pan").data());
    for (auto& m : LevelModel)
        m.ID = -1;
    if (GameSettings.GameType == GAMETYPE_INTRO)
        return; // Original intro creates its cars/logo procedurally; no .fob.
    void FrLoadCustomAnimations(const char*);
    FrLoadCustomAnimations(base);
    FILE* file = fopen((std::string(base) + ".fob").c_str(), "rb");
    if (!file) {
        if (race)
            return;
        InitNameWheelStuff(); InitCarBoxStuff(); FrCreateFrontendCars();
        return;
    }
    long count = 0;
    if (fread(&count, 4, 1, file) != 1 || count < 0 || count > MAX_OBJECTS)
        throw std::runtime_error("Invalid object count");
    for (long i = 0; i < count; ++i) {
        FILE_OBJECT disk{};
        if (fread(&disk, sizeof(disk), 1, file) != 1)
            throw std::runtime_error("Truncated frontend objects");
        if (disk.ID == 76) {
            void FrCreateCustomAnimation(FILE_OBJECT*);
            FrCreateCustomAnimation(&disk);
            continue;
        }
        // Custom tracks may carry object types from newer engines; skip what this engine
        // does not know instead of refusing to load the whole track.
        if (disk.ID < 0 || disk.ID >= OBJECT_TYPE_MAX) {
            printf("Skipped unknown object type %ld\n", disk.ID);
            continue;
        }
        if (!ObjInitData[disk.ID].InitFunc) {
            printf("Object pending adapter: %ld\n", disk.ID);
            continue;
        }
        FrMatrix3 matrix;
        matrix.mv[U] = disk.Up;
        matrix.mv[L] = disk.Look;
        CrossProduct(&matrix.mv[U], &matrix.mv[L], &matrix.mv[R]);
        FrObjectInitArg flags[4] = {disk.Flag[0], disk.Flag[1], disk.Flag[2], disk.Flag[3]};
        auto* obj = CreateObject(&disk.Pos, &matrix, disk.ID, flags);
        // Original initializers intentionally omit these interactive objects in time trials.
        bool omittedTrial =
            GameSettings.GameType == GAMETYPE_TRIAL &&
            (disk.ID == OBJECT_TYPE_FOOTBALL || disk.ID == OBJECT_TYPE_BEACHBALL ||
             disk.ID == OBJECT_TYPE_TRAIN || disk.ID == OBJECT_TYPE_OBJECT_THROWER ||
             disk.ID == OBJECT_TYPE_BASKETBALL || disk.ID == OBJECT_TYPE_TUMBLEWEED ||
             disk.ID == OBJECT_TYPE_BOTTLE || disk.ID == OBJECT_TYPE_BUCKET || disk.ID == OBJECT_TYPE_CAN ||
             disk.ID == OBJECT_TYPE_PACKET || disk.ID == OBJECT_TYPE_ABC);
        bool omittedSpeedup =
            disk.ID == OBJECT_TYPE_SPEEDUP && GameSettings.Level == LEVEL_TOYWORLD1 &&
            (GameSettings.GameType == GAMETYPE_TRIAL || GameSettings.GameType == GAMETYPE_PRACTICE);
        // These initializers deliberately return FALSE in network games.
        bool omittedOnline = IsMultiPlayer() &&
            (disk.ID == OBJECT_TYPE_TROLLEY || disk.ID == OBJECT_TYPE_BOTTLE ||
             disk.ID == OBJECT_TYPE_CAN || disk.ID == OBJECT_TYPE_PACKET || disk.ID == OBJECT_TYPE_ABC);
        if (!obj && !omittedTrial && !omittedSpeedup && !omittedOnline && disk.ID != OBJECT_TYPE_PICKUP &&
            disk.ID != OBJECT_TYPE_SKYBOX && disk.ID != OBJECT_TYPE_STAR && disk.ID != OBJECT_TYPE_GARDEN_FOG)
            throw std::runtime_error("Object init failed: " + std::to_string(disk.ID));
    }
    fclose(file);
    if (!race) {
        InitNameWheelStuff();
        InitCarBoxStuff();
        FrCreateFrontendCars();
    }
}
void FrUpdateFrontendObjects() {
    if (GameSettings.Level == LEVEL_FRONTEND) {
        RenderSettings.Light = gTitleScreenVars.lights;
        RenderSettings.Mirror = gTitleScreenVars.reflections;
        RenderSettings.Shadow = gTitleScreenVars.shadows;
        RenderSettings.Env = gTitleScreenVars.shinyness;
    }
    void FrConstrainCarPreviews();
    Reset3dPolyList();
    ResetSemiList();
    ResetMeshFxList();
    AI_ProcessAllAIs();
    FrConstrainCarPreviews();
    DefaultPhysicsLoop();
    FrConstrainCarPreviews();
    BuildAllCarWorldMatrices();
    ProcessLights();
    ProcessSparks();
    if (frontendWorldLoaded) {
        ProcessTextureAnimations();
        WorldCubeCount = short(World.CubeNum);
        for (int i = 0; i < WorldCubeCount; ++i) {
            World.CubeList[i] = &World.Cube[i];
            World.Cube[i].MeshFxFlag = 0;
            World.Cube[i].Lit = 0;
        }
        for (int i = 0; i < WorldMeshFxCount; ++i)
            WorldMeshFx[i].Checker(WorldMeshFx[i].Data);
    }
}
void FrDrawFrontendObjects() {
    static fr::CpuProfile<3> timing("sceneObjects", {"cars", "handlers", "motionBlur"});
    timing.begin();
    MotionBlurInit();
    for (auto* player = PLR_PlayerHead; player; player = player->next) {
        if (player->car.RenderFlag == CAR_RENDER_GHOST ||
            (FrSplitInput.racing && !FrSplitInput.carCollisions && player != PLR_LocalPlayer))
            DrawCarGhost(player);
        else
            DrawCar(player);
    }
    timing.mark(0);
    static const bool profileHandlers = std::getenv("FREEVOLT_PROFILE_OBJECTS") != nullptr;
    static std::array<double, OBJECT_TYPE_MAX + 1> handlerMs{};
    static std::array<unsigned, OBJECT_TYPE_MAX + 1> handlerCalls{};
    static unsigned handlerFrames = 0;
    for (auto* obj = OBJ_ObjectHead; obj; obj = obj->next)
        if (obj->flag.Draw && obj->renderhandler) {
            if (!profileHandlers) {
                obj->renderhandler(obj);
            } else {
                const auto type = obj->Type >= 0 && obj->Type < OBJECT_TYPE_MAX ? obj->Type : OBJECT_TYPE_MAX;
                const auto started = std::chrono::steady_clock::now();
                obj->renderhandler(obj);
                handlerMs[type] += std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - started).count();
                ++handlerCalls[type];
            }
        }
    timing.mark(1);
    if (profileHandlers && ++handlerFrames == 600) {
        for (size_t type = 0; type < handlerMs.size(); ++type)
            if (handlerCalls[type])
                std::printf("CPU_OBJECT type=%zu render=%.4f calls=%.2f per view\n", type,
                            handlerMs[type] / handlerFrames, double(handlerCalls[type]) / handlerFrames);
        handlerMs = {}; handlerCalls = {}; handlerFrames = 0;
    }
    MotionBlurRender();
    timing.mark(2);
    timing.end();
}
void FrDrawFrontendBackdrop() {
    FrSetBackgroundColor(CurrentLevelInfo.FogColor);
    FOG_COLOR(CurrentLevelInfo.FogColor);
    if (Skybox) {
        FOG_OFF();
        BLEND_OFF();
        RenderSkybox();
    }
}
void FrFreeFrontendObjects() {
    while (PLR_PlayerHead)
        PLR_KillPlayer(PLR_PlayerHead);
    OBJ_KillObjSys();
    for (int i = 0; i < MAX_LEVEL_MODELS; ++i)
        if (LevelModel[i].ID != -1) {
            LevelModel[i].RefCount = 1;
            FreeOneLevelModel(i);
        }
    if (frontendWorldLoaded) {
        frontendScene->bindOriginalWorld(nullptr);
        FrModelMeshFx = nullptr;
        FrDrawInstances = nullptr;
        FrLightVisibleCube = nullptr;
        FrCollectCubeLights = nullptr;
        FreeWorld();
        InitVisiBoxes();
        SetPermVisiBoxes();
        SetCameraVisiMask(&ZeroVector);
        void FrClearSky();
        FrClearSky();
        frontendWorldLoaded = false;
    }
    FreeInstanceRGBs();
    FreeInstanceModels();
    InstanceNum = 0;
}
#include "level/fr_level_multiplayer_catalogue.h"
#include "sound/fr_sound_audio.h"
void FrLoadFrontendObjects() {
    FrLoadFrontendObjects(*frontendScene);
}
void FrLoadFrontendObjects(FrontendScene& scene) {
    frontendScene = &scene;
    RenderSettings.Light = gTitleScreenVars.lights;
    RenderSettings.Mirror = gTitleScreenVars.reflections;
    RenderSettings.Shadow = gTitleScreenVars.shadows;
    RenderSettings.Env = gTitleScreenVars.shinyness;
    LoadCurrentLevelInfo(FrFrontendName.data(), FrFrontendDirectory().data());
    RenderSettings.NearClip = 4;
    RenderSettings.FarClip = CurrentLevelInfo.FarClip;
    RenderSettings.ZedDrawDist = RenderSettings.FarClip - RenderSettings.NearClip;
    RenderSettings.ZedFarDivDist = RenderSettings.FarClip / RenderSettings.ZedDrawDist;
    RenderSettings.ZedFarMulNear = RenderSettings.FarClip * RenderSettings.NearClip;
    if (g_DesktopAudio)
        g_DesktopAudio->loadLevelEffects(FrFrontendName.c_str());
    FreeMirrorPlanes();
    MirrorPlanes = nullptr;
    MirrorPlaneNum = 0;
    SetMirrorParams();
    LoadMirrorPlanes((FrFrontendDirectory() + "/" + FrFrontendName + ".rim").data());
    LoadTextureClever("gfx/shadow.bmp", TPAGE_SHADOW, 256, 256, 0, 1, FALSE);
    LoadTextureClever(CurrentLevelInfo.EnvStill, TPAGE_ENVSTILL, 256, 256, 0, 1, FALSE);
    // Frontends are full tracks: keep their animation, lighting and mesh effects.
    void FrClearSky();
    FrClearSky();
    void FrRegisterRaceObjects();
    FrRegisterRaceObjects();
    const auto base = FrFrontendDirectory() + "/" + FrFrontendName;
    if (FrFrontendName == "frontend") {
        loadSceneObjects(base.c_str(), false);
        scene.bindOriginalWorld(nullptr);
        scene.applyFileLights();
        return;
    }
    if (!LoadWorld((base + ".w").data()))
        throw std::runtime_error("Cannot load frontend world");
    frontendWorldLoaded = true;
    scene.bindOriginalWorld(&World);
    FrModelMeshFx = CheckModelMeshFx;
    FrDrawInstances = DrawInstances;
    FrLightVisibleCube = CheckCubeLight;
    FrCollectCubeLights = FrCollectCubeLightList;
    InitVisiBoxes();
    LoadVisiBoxes((base + ".vis").data());
    SetPermVisiBoxes();
    SetCameraVisiMask(&ZeroVector);
    MirrorWorldPolys();
    SetWorldMirror();
    SetFogVars(CurrentLevelInfo.FogStart, CurrentLevelInfo.VertFogStart, CurrentLevelInfo.VertFogEnd);
    loadSceneObjects(base.c_str(), false);
}
void FrLoadRaceObjects(const char* base) {
    loadSceneObjects(base, true);
}
void FrLoadIntroObjects() {
    loadSceneObjects("levels/intro/intro", false);
}

// Regression check uses actual deformed world vertices, not just an enabled flag.
void FrCheckFrontendEffects(const char* label) {
    if (!frontendWorldLoaded || RenderSettings.FarClip != 70000 || !WorldMeshFxCount)
        throw std::runtime_error("Custom frontend lost its draw distance or mesh effects");
    double checksum = 0;
    long moved = 0;
    for (int i = 0; i < World.CubeNum; ++i)
        if (World.Cube[i].MeshFxFlag & MESHFX_USENEWVERTS) {
            const auto& model = World.Cube[i].Model;
            for (int v = 0; v < model.VertNum; ++v) {
                const auto& p = model.VertPtr[v];
                if (p.x != p.x2 || p.y != p.y2 || p.z != p.z2) {
                    ++moved;
                    checksum += p.x2 + 2.0 * p.y2 + 3.0 * p.z2;
                }
            }
        }
    if (!moved)
        throw std::runtime_error("Frontend foliage is static");
    static double previous = 0;
    if (!strcmp(label, "frontend-effects-motion") && checksum == previous)
        throw std::runtime_error("Frontend foliage stopped between frames");
    previous = checksum;
    printf("PASS frontend effects: far clip %.0f, animated vertices %ld\n", RenderSettings.FarClip, moved);
}
