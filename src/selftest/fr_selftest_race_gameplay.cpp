#include <stdexcept>
#include <cstring>
#include "sound/fr_sound_audio.h"
#include "system/fr_system_engine_headers.h"
#include "object/fr_object_piano.h"
#include "object/fr_object_triggers.h"
#include "render/fr_render_sparks.h"
#include "race/fr_race_ghost.h"
#include "nav/fr_nav_car_driver.h"

void FrTestTrialReposition() {
    extern GHOST_INFO* GhostInfo;
    extern GHOST_DATA* GhostData;
    extern GHOST_DATA* BestGhostData;
    auto* player = PLR_LocalPlayer;
    if (GameSettings.GameType != GAMETYPE_TRIAL || !GHO_GhostAllowed)
        throw std::runtime_error("Trial reposition test requires a loaded time trial");
    const auto savedTime = TotalRacePhysicsTime;
    const auto savedLastLap = player->car.LastLapTime;
    const auto savedLocal = GameSettings.LocalGhost;
    GameSettings.LocalGhost = TRUE;
    ClearBestGhostData();
    InitGhostData(player);
    auto record = [&](unsigned long time, float x) {
        player->driverState.PreLap = FALSE;
        TotalRacePhysicsTime = time;
        player->car.Body->Centre.Pos.v[X] = x;
        if (!StoreGhostData(&player->car))
            throw std::runtime_error("Trial regression sample was not recorded");
    };
    // Repeat the reported sequence before the first completed lap.
    for (int attempt = 0; attempt < 3; ++attempt) {
        record(0, -1000);
        record(100, -1100);
        CAI_ResetCar(player);
        if (GhostInfo->NFrames != 0 || !player->driverState.PreLap || GHO_GhostPlayer)
            throw std::runtime_error("Aborted first trial attempt survived reposition");
    }
    record(0, 1000);
    record(100, 1100);
    if (GhostInfo->NFrames != 2 || GhostData[0].Time != 0 || GhostData[1].Time != 100 ||
        GhostData[0].PosX != 1000 || GhostData[1].PosX != 1100)
        throw std::runtime_error("New trial recording contains an abandoned attempt");
    player->car.LastLapTime = 200;
    player->car.CurrentLapStartTime = TotalRaceStartTime;
    TotalRacePhysicsTime = 200;
    EndGhostData(player);
    SwitchGhostDataStores();
    InitBestGhostData();
    if (!GHO_GhostPlayer || !GHO_GhostDataExists || GHO_BestGhostInfo->NFrames != 3)
        throw std::runtime_error("Clean completed trial did not produce a best ghost");
    const auto bestInfo = *GHO_BestGhostInfo;
    GHOST_DATA best[3];
    memcpy(best, BestGhostData, sizeof(best));
    InitGhostData(player);
    record(0, -2000);
    record(100, -2100);
    CAI_ResetCar(player);
    if (GhostInfo->NFrames || !GHO_GhostPlayer ||
        memcmp(&bestInfo, GHO_BestGhostInfo, sizeof(bestInfo)) ||
        memcmp(best, BestGhostData, sizeof(best)))
        throw std::runtime_error("Reposition damaged the best ghost or retained the next failed attempt");
    ClearBestGhostData();
    CAI_ResetCar(player);
    TotalRacePhysicsTime = savedTime;
    player->car.LastLapTime = savedLastLap;
    GameSettings.LocalGhost = savedLocal;
    puts("PASS trial: aborted attempts cleared without a ghost; clean lap and existing best preserved");
}

long FrPianoOverlayCount();
void FrPianoTestFrame(long mode) {
    // Real loaded piano trigger and host frame stamp; only wheel contacts are fixtures.
    auto* p = PLR_LocalPlayer;
    auto savedCar = p->car;
    auto savedPos = p->car.Body->Centre.Pos;
    auto* head = PLR_PlayerHead;
    auto* next = p->next;
    PLR_PlayerHead = p;
    p->next = nullptr;
    FrVector3 key = {{PIANO_XPOS + PIANO_KEY_WIDTH * (mode == 3 ? 1.f : .75f), PIANO_YPOS,
                      PIANO_ZPOS + (mode == 3 ? 200.f : 40.f)}};
    p->car.Body->Centre.Pos = key;
    for (auto& wheel : p->car.Wheel) {
        wheel.Status = WHEEL_PRESENT | (mode == 2 ? 0 : WHEEL_CONTACT_FLOOR);
        wheel.WPos = key;
    }
    CheckTriggers();
    p->car = savedCar;
    p->car.Body->Centre.Pos = savedPos;
    p->next = next;
    PLR_PlayerHead = head;
    // Keep a real rendered tyre mark across the lit keys, so screenshots
    // exercise the ordering between surface colour and ground decals.
    WHL_NSkids = WHL_SkidHead = 1;
    auto& skid = WHL_SkidMark[0];
    skid = {};
    const float left = PIANO_XPOS + PIANO_KEY_WIDTH * .3f;
    const float right = PIANO_XPOS + PIANO_KEY_WIDTH * .65f;
    skid.Corner[0] = {{left, PIANO_YPOS - .1f, PIANO_ZPOS + 5}};
    skid.Corner[1] = {{right, PIANO_YPOS - .1f, PIANO_ZPOS + 5}};
    skid.Corner[2] = {{right, PIANO_YPOS - .1f, PIANO_ZPOS + PIANO_DEPTH - 5}};
    skid.Corner[3] = {{left, PIANO_YPOS - .1f, PIANO_ZPOS + PIANO_DEPTH - 5}};
    skid.Centre = {{(left + right) * .5f, PIANO_YPOS - .1f, PIANO_ZPOS + PIANO_DEPTH * .5f}};
    for (auto& color : skid.RGB)
        color = 0xffffff;
}
void FrPianoTestCamera() {
    FrVector3 target = {{PIANO_XPOS + PIANO_KEY_WIDTH, PIANO_YPOS, PIANO_ZPOS + 125}};
    CAM_MainCamera->WPos = target;
    CAM_MainCamera->WPos.v[Y] -= 450;
    CAM_MainCamera->WPos.v[Z] -= 100;
    BuildLookMatrixForward(&CAM_MainCamera->WPos, &target, &CAM_MainCamera->WMatrix);
}
void FrCheckPianoTest(const char* label) {
    const long released = strstr(label, "released") != nullptr;
    if ((FrPianoOverlayCount() > 0) == released)
        throw std::runtime_error("Piano key color did not activate/decay");
    if (!released) {
        const long black = strstr(label, "black") != nullptr;
        const long repeat = strstr(label, "again") != nullptr;
        FrExpectSound(g_dwLevelSoundsOffset + EFFECT_toy_piano, black ? 12800 : 12000, 127, FALSE,
                      repeat ? 2 : 1);
    }
    printf("PASS piano overlays=%ld frame=%lu\n", FrPianoOverlayCount(), FrameCount);
}

void FrTestGameplayAudio() {
    g_SoundEngine.StopAll();
    FrEnableSoundTrace();
    g_DesktopAudio->loadLevelEffects("toylite");
    FrVector3 position{};
    PlayPianoNote(&position, 0, 0);
    PlayPianoNote(&position, 4, 0);
    FrExpectSound(g_dwLevelSoundsOffset + EFFECT_toy_piano, 12000, 127, FALSE, 1);
    FrExpectSound(g_dwLevelSoundsOffset + EFFECT_toy_piano, 17600, 127, FALSE, 1);
    g_SoundEngine.StopAll();
    g_DesktopAudio->loadLevelEffects("nhood1");
    FrResetSoundTrace();
    OBJECT object{};
    SPRINKLER_OBJ sprinkler{};
    object.Data = &sprinkler;
    SetMatUnit(&object.body.Centre.WMatrix);
    auto savedStep = TimeStep;
    TimeStep = 0;
    sprinkler.Reach = .4f;
    sprinkler.NextSfx = TRUE;
    sprinkler.LastRot = 1;
    AI_SprinklerHandler(&object);
    sprinkler.Reach = 1;
    sprinkler.OnHoseTimer = 1;
    sprinkler.NextSfx = TRUE;
    sprinkler.LastRot = 1;
    AI_SprinklerHandler(&object);
    FrExpectSound(FV_SOUND_SPRINKLER, 22050, 50, FALSE, 1);
    FrExpectSound(FV_SOUND_SPRINKLER, 22050, 127, FALSE, 1);
    FrExpectSound(EFFECT_Splash, -1, -1, -1, 0);
    g_SoundEngine.StopAll();
    g_DesktopAudio->loadLevelEffects("garden1");
    FrResetSoundTrace();
    sprinkler.NextSfx = TRUE;
    sprinkler.LastRot = 1;
    AI_SprinklerHandler(&object);
    FrExpectSound(FV_SOUND_SPRINKLER, 22050, 127, FALSE, 1);
    TimeStep = savedStep;
    g_SoundEngine.StopAll();
    printf("PASS original piano and sprinkler handlers use PC sound parameters\n");
}

void FrTestPickupDistribution() {
    long originalPlayers = StartData.PlayerNum;
    short normalized[4][PICKUP_NTYPES];
    InitPickupWeightTables();
    memcpy(normalized, PickupWeight, sizeof(normalized));
    for (long players = 1; players <= 6; ++players) {
        StartData.PlayerNum = players;
        InitPickupRaceWeightTables();
        InitPickupRaceWeightTables();
        if (memcmp(normalized, PickupWeight, sizeof(normalized)))
            throw std::runtime_error("Race restart renormalized pickup weights");
        for (long pos = 0; pos <= players; ++pos) {
            long cpu = pos == players;
            long histogram[PICKUP_NTYPES]{};
            for (long roll = 0; roll < 32768; ++roll) {
                long type = SelectPickupForRoll(pos, cpu, roll);
                if (type < 0 || type >= PICKUP_NTYPES)
                    throw std::runtime_error("Invalid pickup type");
                ++histogram[type];
            }
            long distinct = 0;
            for (long n : histogram)
                if (n > 1)
                    ++distinct;
            if (distinct < 10)
                throw std::runtime_error("Pickup distribution collapsed");
            long stars = histogram[PICKUP_NTYPES - 1];
            // Original PC 15-bit endpoint can select the final entry once in 32768.
            if ((cpu || pos == 0) && stars > 1)
                throw std::runtime_error("Leader/CPU incorrectly receives global stars");
            if (players == 6 && !cpu && pos == 5 && (stars < 1500 || stars > 1800))
                throw std::runtime_error("Last-place star probability differs from PC weights");
            if (players == 6) {
                printf("PICKUP %s %ld:", cpu ? "CPU" : "position", pos);
                for (long n : histogram)
                    printf(" %ld", n);
                printf("\n");
            }
        }
    }
    StartData.PlayerNum = originalPlayers;
    InitPickupRaceWeightTables();
    printf("PASS exhaustive 15-bit pickup selection, 1-6 players, every race position and CPU, repeated "
           "initialization\n");
}

void FrTestTrackObjectSounds() {
    FrEnableSoundTrace();
    const long types[] = {OBJECT_TYPE_BASKETBALL, OBJECT_TYPE_CONE, OBJECT_TYPE_ABC, OBJECT_TYPE_PACKET,
                          OBJECT_TYPE_TUMBLEWEED};
    const long effects[] = {EFFECT_hood_basketball, EFFECT_hood_roadcone, EFFECT_toy_toybrick,
                            EFFECT_market_carton, EFFECT_ghost_tumbweed};
    for (int i = 0; i < 5; ++i) {
        FrResetSoundTrace();
        OBJECT object{};
        object.Type = types[i];
        object.body.BangMag = TO_VEL(1000.0f);
        AI_BangNoiseHandler(&object);
        FrExpectSound(g_dwLevelSoundsOffset + effects[i], 22050, -1, FALSE, 1);
    }
    FrPlayer player{};
    OBJECT carObject{};
    player.car.Body = &carObject.body;
    player.car.ScrapeMaterial = MATERIAL_NONE;
    for (auto& wheel : player.car.Wheel)
        wheel.Status = WHEEL_PRESENT | WHEEL_CONTACT_FLOOR | WHEEL_SLIDE;
    void FrUpdateCarSoundForTest(FrPlayer*);
    for (int pass = 0; pass < 2; ++pass)
        for (int material = 0; material < MATERIAL_NTYPES; ++material) {
            carObject.body.ScrapeMaterial = material;
            for (auto& wheel : player.car.Wheel)
                wheel.SkidMaterial = material;
            FrUpdateCarSoundForTest(&player);
            const bool rough = material == 4 || material == 6 || material == 7 || material == 10 ||
                               material == 12 || material == 14 || material == 15 ||
                               (material >= 18 && material <= 22);
            const long expected = rough ? EFFECT_SkidRough : EFFECT_SkidNormal;
            if (!player.car.pScreechSound || player.car.pScreechSound->m_dwEffect != expected)
                throw std::runtime_error("Wrong tire sound for material");
            if (!player.car.pScrapeSound || player.car.pScrapeSound->m_dwEffect != EFFECT_Scrape)
                throw std::runtime_error("Wrong scrape sound for material");
        }
    g_SoundEngine.ReturnInstance(player.car.pScreechSound);
    g_SoundEngine.ReturnInstance(player.car.pScrapeSound);
    puts("PASS cross-track object impacts and all 27 surface sounds, including continuous material "
         "transitions and paving");
}

void FrTestShockwaveTiming() {
    const float savedStep = TimeStep;
    auto reset = [](OBJECT& object, SHOCKWAVE_OBJ& wave) {
        object = {};
        wave = {};
        object.Data = &wave;
        object.body.Centre.WMatrix = Identity;
        object.body.Centre.Vel.v[Z] = SHOCKWAVE_VEL;
        wave.Alive = TRUE;
        wave.Reach = 1024;
    };
    auto update = [](OBJECT& object) {
        ResetMeshFxList();
        ShockwaveHandler(&object);
        ResetMeshFxList();
    };
    for (int fps : {30, 60, 144, 600, 2000}) {
        InitSparks();
        OBJECT object{};
        SHOCKWAVE_OBJ wave{};
        reset(object, wave);
        TimeStep = 1.f / fps;
        double physicsTime = 0;
        for (int frame = 0; frame < fps * 3 / 2; ++frame) {
            // Physics advances at 100 Hz. Many rendered frames have no new
            // position, although the projectile still has full physical speed.
            physicsTime += TimeStep;
            while (physicsTime >= .01) {
                object.body.Centre.Pos.v[Z] += SHOCKWAVE_VEL * .01f;
                physicsTime -= .01;
            }
            update(object);
            if (!wave.Alive)
                throw std::runtime_error("Moving shockwave expired between physics steps");
        }
        if (NActiveSparks < 299 || NActiveSparks > 301)
            throw std::runtime_error("Shockwave trail emission depends on frame rate");
        printf("PASS shockwave alive with %d trail particles at %d FPS / 100 Hz physics\n", NActiveSparks,
               fps);
    }
    OBJECT object{};
    SHOCKWAVE_OBJ wave{};
    reset(object, wave);
    TimeStep = .001f;
    object.body.Centre.Vel = ZeroVector;
    wave.Age = .1f;
    update(object);
    if (!wave.Alive)
        throw std::runtime_error("Shockwave launch grace period lost");
    wave.Age = .3f;
    update(object);
    if (wave.Alive)
        throw std::runtime_error("Blocked shockwave did not expire");
    reset(object, wave);
    wave.Age = .3f;
    object.body.Centre.Vel.v[Z] = SHOCKWAVE_MIN_VEL;
    update(object);
    if (!wave.Alive)
        throw std::runtime_error("Shockwave speed boundary changed");
    wave.Age = SHOCKWAVE_MAX_AGE;
    update(object);
    if (wave.Alive)
        throw std::runtime_error("Shockwave maximum lifetime lost");
    TimeStep = savedStep;
    ResetMeshFxList();
    InitSparks();
    puts("PASS shockwave launch grace, stopped projectile, speed threshold and maximum lifetime");
}

void FrTestStartCamera() {
    void FrTestCameraSwitching();
    FrTestCameraSwitching();
    const auto oldView = FrPreferredCamera[0];
    // A race may leave world-space sweep offsets in the reused camera. No-countdown
    // starts must match a fresh camera immediately, for every remembered view.
    for (long view : {0, 1, 2}) {
        FrPreferredCamera[0] = view;
        OBJECT car{};
        SetMatUnit(&car.body.Centre.WMatrix);
        car.CamLength = 1;
        car.body.Centre.Pos = {{80100, -5800, 49700}};
        CAMERA reused{}, fresh{};
        SetCameraSweep(&reused, &car, 0);
        reused.OldCollPos = {{-90000, 80000, -70000}};
        reused.HasCollided = reused.HasCollidedWithWall = TRUE;
        FrStartDrivingCamera(&reused, &car);
        FrStartDrivingCamera(&fresh, &car);
        if ((view == 2 && (reused.Type != CAM_ATTACHED || reused.SubType != CAM_ATTACHED_INCAR)) ||
            (view != 2 && (reused.Type != CAM_FOLLOW ||
                           reused.SubType != (view == 1 ? CAM_FOLLOW_CLOSE : CAM_FOLLOW_BEHIND))))
            throw std::runtime_error("Immediate start lost the remembered camera view");
        for (int axis = 0; axis < 3; ++axis)
            if (fabs(reused.WPos.v[axis] - fresh.WPos.v[axis]) > .01f ||
                fabs(reused.OldWPos.v[axis] - reused.WPos.v[axis]) > .01f ||
                fabs(reused.OldCollPos.v[axis] - fresh.OldCollPos.v[axis]) > .01f ||
                reused.Vel.v[axis] != 0)
                throw std::runtime_error("Immediate start inherited a distant camera position or history");
        FrVector3 offset;
        VecMinusVec(&reused.WPos, &car.body.Centre.Pos, &offset);
        if (VecLen(&offset) > 1500)
            throw std::runtime_error("Immediate camera is still far from the car");
        // Countdown modes still sweep, then hand off to the remembered view.
        SetCameraSweep(&reused, &car, 0);
        if (reused.Type != CAM_SWEEP)
            throw std::runtime_error("Countdown lost the opening sweep");
        reused.Timer = 3;
        reused.CalcCamPos(&reused);
        if (reused.Type != fresh.Type || reused.SubType != fresh.SubType)
            throw std::runtime_error("Countdown handoff lost the remembered view");
    }
    FrPreferredCamera[0] = 0;
    const auto oldStep = TimeStep;
    const auto oldAllow = gAllowCameraChange;
    const auto oldPos = LEV_StartPos;
    const auto oldRot = LEV_StartRot;
    const auto oldGrid = LEV_StartGrid;
    LEV_StartGrid = 0;
    for (float heading : {0.f, 1.5f, 3.14159265f})
        for (int slot : {0, DEFAULT_RACE_CARS - 1})
            for (int fps : {30, 60, 600}) {
                OBJECT a{}, b{};
                CAMERA ca{}, cb{};
                FrMatrix3 mat;
                FrVector3 adjacent, mid;
                LEV_StartRot = heading;
                LEV_StartPos = {{100, 200, -300}};
                GetCarStartGrid(slot, &a.body.Centre.Pos, &a.body.Centre.WMatrix);
                GetCarStartGrid(slot + 1 < DEFAULT_RACE_CARS ? slot + 1 : slot - 1, &adjacent, &mat);
                VecPlusVec(&a.body.Centre.Pos, &adjacent, &mid);
                VecMulScalar(&mid, .5f);
                mid.v[Y] -= 150;
                SetCameraSweep(&ca, &a, slot);
                FrVector3 expectedStart, expectedEnd;
                VecPlusScalarVec(&mid, 3000, &mat.mv[L], &expectedStart);
                VecPlusScalarVec(&mid, -300, &mat.mv[L], &expectedEnd);
                for (int axis = 0; axis < 3; ++axis)
                    if (fabs(ca.WPos.v[axis] - expectedStart.v[axis]) > .01f ||
                        fabs(ca.OldWPos.v[axis] - expectedStart.v[axis]) > .01f ||
                        fabs(ca.DestOffset.v[axis] - expectedEnd.v[axis]) > .01f)
                        throw std::runtime_error("Countdown sweep does not cross the local grid row");
                LEV_StartPos = {{80100, -5800, 49700}};
                GetCarStartGrid(slot, &b.body.Centre.Pos, &b.body.Centre.WMatrix);
                SetCameraSweep(&cb, &b, slot);
                TimeStep = 1.f / fps;
                for (int tick = 0; tick <= 3 * fps; ++tick) {
                    if (tick) {
                        ca.Timer = cb.Timer = float(tick) / fps;
                        ca.CalcCamPos(&ca);
                        cb.CalcCamPos(&cb);
                    }
                    FrVector3 delta;
                    VecMinusVec(&cb.WPos, &b.body.Centre.Pos, &delta);
                    if (VecLen(&delta) > 3300)
                        throw std::runtime_error("Start camera travels from world origin");
                    for (int axis = 0; axis < 3; ++axis) {
                        const float da = ca.WPos.v[axis] - a.body.Centre.Pos.v[axis];
                        const float db = cb.WPos.v[axis] - b.body.Centre.Pos.v[axis];
                        if (fabs(da - db) > .04f)
                            throw std::runtime_error("Camera sweep depends on track position");
                    }
                }
                if (ca.Type != CAM_FOLLOW || cb.Type != CAM_FOLLOW)
                    throw std::runtime_error("Start camera failed to enter follow mode");
            }
    // Tilted cars must not teleport the camera at the sweep/follow handoff,
    // and collision history must never carry over from a menu or old track.
    for (float tilt : {-.4f, 0.f, .4f}) {
        OBJECT car{};
        CAMERA camera{};
        FrMatrix3 pitch, heading;
        car.body.Centre.Pos = {{-4800, 1350, 50}};
        car.CamLength = 1;
        RotMatrixX(&pitch, tilt);
        RotMatrixY(&heading, -4.712389f);
        MatMulMat(&heading, &pitch, &car.body.Centre.WMatrix);
        LEV_StartPos = car.body.Centre.Pos;
        LEV_StartRot = 4.712389f;
        camera.OldCollPos = {{90000, -90000, 90000}};
        SetCameraSweep(&camera, &car, 0);
        const FrVector3 end = camera.DestOffset;
        camera.Timer = 3;
        TimeStep = 1.f / 60;
        camera.CalcCamPos(&camera);
        for (int axis = 0; axis < 3; ++axis) {
            if (fabs(camera.WPos.v[axis] - end.v[axis]) > .02f)
                throw std::runtime_error("Tilted car caused camera handoff jump");
            if (fabs(camera.CollPos.v[axis] - camera.OldCollPos.v[axis]) > .001f)
                throw std::runtime_error("Stale camera collision history");
        }
        FrVector3 collisionDelta;
        VecMinusVec(&camera.CollPos, &camera.WPos, &collisionDelta);
        if (VecLen(&collisionDelta) > RenderSettings.NearClip + .01f)
            throw std::runtime_error("Camera collision origin is not local");
    }
    // Compare settling from the same displaced follow position after half a
    // second at common frame rates. No collision geometry is needed here.
    FrVector3 reference{};
    for (int fps : {30, 60, 144, 600}) {
        OBJECT car{};
        CAMERA camera{};
        car.CamLength = 1;
        SetMatUnit(&car.body.Centre.WMatrix);
        LEV_StartPos = {{0, 0, 0}};
        LEV_StartRot = 0;
        SetCameraSweep(&camera, &car, 0);
        camera.Timer = 3;
        TimeStep = 1.f / fps;
        camera.CalcCamPos(&camera);
        camera.Collide = FALSE;
        for (int tick = 0; tick < fps / 2; ++tick)
            camera.CalcCamPos(&camera);
        if (fps == 30)
            reference = camera.WPos;
        else {
            FrVector3 delta;
            VecMinusVec(&reference, &camera.WPos, &delta);
            if (VecLen(&delta) > 6)
                throw std::runtime_error("Follow-camera settling depends on FPS");
        }
    }
    LEV_StartPos = oldPos;
    LEV_StartRot = oldRot;
    LEV_StartGrid = oldGrid;
    TimeStep = oldStep;
    gAllowCameraChange = oldAllow;
    FrPreferredCamera[0] = oldView;
    printf("PASS front-to-back countdown sweep: translated tracks, grid slots, headings, 30/60/600 FPS\n");
}
