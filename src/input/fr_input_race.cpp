#include "race/fr_race_split_screen.h"
#include "input/fr_input_yaw_steering.h"
#include "input/fr_input_yaw_settings.h"
#include "input/fr_input_desktop.h"
#include "system/fr_system_race_debug.h"
#include <stdexcept>
#include "network/fr_network_session.h"
#include "system/fr_system_engine_headers.h"
#include "input/fr_input_gamepad.h"
#include "render/fr_render_hud.h"
#include "ui/fr_ui_state_engine.h"
void CRD_ReplayInput(FrPlayer* player);
// Feed the existing reset control so righting is recorded/replayed normally.
void FrUpdateAutoRight(FrPlayer* player) {
    auto& car = player->car;
    const auto& body = player->ownedObject->body;
    if (player->type != PLAYER_LOCAL || ReplayMode || CountdownTime || player->RaceFinishTime ||
        car.RepositionTimer || car.Righting || body.Centre.WMatrix.mv[Y].v[Y] > .3f ||
        !(car.NWheelColls > 0 || body.NBodyColls > 0 || body.NoContactTime < .1f || body.Stacked)) {
        car.AutoRightTime = 0;
        return;
    }
    if (GameSettings.Paws)
        return;
    if (TimeStep > 0)
        car.AutoRightTime += TimeStep;
    if (car.AutoRightTime >= 3.0 - 1e-6) {
        player->controls.digital |= CTRL_RESET;
        car.AutoRightTime = 0;
    }
}
// Desktop input feeds the original engine control packet and physics controller.
void FrReadRaceControl(FrPlayer* player) {
    if (FrDebugDrivingSuppressed()) {
        player->controls.dx = player->controls.dy = player->controls.digital = 0;
        return;
    }
    if (fr_online::active() && GameSettings.Paws) {
        player->controls.dx = player->controls.dy = 0;
        player->controls.digital = 0;
        return;
    }
    auto& c = g_Controllers[FrSplitPlayerIndex(player)];
    player->controls.dx = long(c.fX1 * CTRL_RANGE_MAX);
    if (c.wButtons & XINPUT_GAMEPAD_DPAD_LEFT)
        player->controls.dx = -CTRL_RANGE_MAX;
    if (c.wButtons & XINPUT_GAMEPAD_DPAD_RIGHT)
        player->controls.dx = CTRL_RANGE_MAX;
    if (GameSettings.Mirrored)
        player->controls.dx = -player->controls.dx;
    // Apply the local-input hook after mirror inversion, before the
    // steering curve, recording and transmission. Replays must not apply twice.
    if (FrYawSteeringEnabled && player->ownedObject) {
        const auto& body = player->ownedObject->body;
        player->controls.dx = FrYawFeedbackSteering(player->controls.dx, body.Centre.Vel.v[X],
                                                    body.Centre.Vel.v[Z], body.AngVel.v[Y]);
    }
    player->controls.dy = long(
        (int(c.bAnalogButtons[FV_GAMEPAD_LEFT_TRIGGER]) - int(c.bAnalogButtons[FV_GAMEPAD_RIGHT_TRIGGER])) *
        CTRL_RANGE_MAX / 255);
    if (c.wButtons & XINPUT_GAMEPAD_DPAD_UP)
        player->controls.dy = -CTRL_RANGE_MAX;
    if (c.wButtons & XINPUT_GAMEPAD_DPAD_DOWN)
        player->controls.dy = CTRL_RANGE_MAX;
    if (c.bAnalogButtons[FV_GAMEPAD_A])
        player->controls.digital |= CTRL_FIRE;
    if (c.bAnalogButtons[FV_GAMEPAD_Y])
        player->controls.digital |= CTRL_REPOSITION;
    if (c.bAnalogButtons[FV_GAMEPAD_WHITE])
        player->controls.digital |= CTRL_RESET;
    if (c.bAnalogButtons[FV_GAMEPAD_X])
        player->controls.digital |= CTRL_HONKA;
    FrUpdateAutoRight(player);
    if (fr_online::testing()) {
        player->controls.dy = -CTRL_RANGE_MAX;
        player->controls.dx = 0;
    }
}

static void SetNextLocalCamera(void) {
    // Trial/practice/test drive replace the sweep directly with a follow camera,
    // so the sweep's global completion flag can remain false indefinitely.
    if (CAM_MainCamera->Type == CAM_SWEEP || PLR_LocalPlayer->RaceFinishTime)
        return;

    if (CAM_MainCamera->Type == CAM_FOLLOW) {
        CAM_MainCamera->SubType++;
        if (CAM_MainCamera->SubType <= CAM_FOLLOW_CLOSE)
            SetCameraFollow(CAM_MainCamera, PLR_LocalPlayer->ownedObject, CAM_MainCamera->SubType);
        else
            SetCameraAttached(CAM_MainCamera, PLR_LocalPlayer->ownedObject, CAM_ATTACHED_INCAR);
    } else {
        SetCameraFollow(CAM_MainCamera, PLR_LocalPlayer->ownedObject, CAM_FOLLOW_BEHIND);
    }
    FrRememberDrivingCamera(CAM_MainCamera);
}

void FrCheckYawSteering() {
    auto* player = PLR_LocalPlayer;
    const auto savedBody = player->ownedObject->body;
    const auto savedControls = player->controls;
    const auto savedPad = g_Controllers[0];
    const auto savedMirror = GameSettings.Mirrored;
    const auto savedAutoRightTime = player->car.AutoRightTime;
    const auto savedType = player->type;
    const auto savedYawSteering = FrYawSteeringEnabled;
    const auto savedRemote = player->car.RemoteData[player->car.NewDat];
    auto restore = [&] {
        player->ownedObject->body = savedBody;
        player->controls = savedControls;
        g_Controllers[0] = savedPad;
        GameSettings.Mirrored = savedMirror;
        player->car.AutoRightTime = savedAutoRightTime;
        player->type = savedType;
        FrYawSteeringEnabled = savedYawSteering;
        player->car.RemoteData[player->car.NewDat] = savedRemote;
    };
    try {
        auto& body = player->ownedObject->body;
        body.Centre.Vel = {{768, 9000, 1024}};
        body.AngVel = {{5, 1, 7}};
        g_Controllers[0] = {};
        g_Controllers[0].fX1 = .75f;
        GameSettings.Mirrored = FALSE;
        FrYawSteeringEnabled = 0;
        FrReadRaceControl(player);
        if (player->controls.dx != 95)
            throw std::runtime_error("Disabled yaw feedback changed the original steering input");
        FrYawSteeringEnabled = 1;
        FrReadRaceControl(player);
        if (player->controls.dx != 77)
            throw std::runtime_error("Yaw feedback did not use horizontal speed and world Y angular velocity");
        GameSettings.Mirrored = TRUE;
        FrReadRaceControl(player);
        if (player->controls.dx != -113)
            throw std::runtime_error("Yaw feedback must follow mirror inversion");
        GameSettings.Mirrored = FALSE;
        g_Controllers[0].fX1 = 0;
        FrReadRaceControl(player);
        if (player->controls.dx != -18)
            throw std::runtime_error("Released steering did not counteract yaw");
        auto& remote = player->car.RemoteData[player->car.NewDat];
        remote.dx = 77;
        player->type = PLAYER_REPLAY;
        CRD_ReplayInput(player);
        if (player->controls.dx != 77)
            throw std::runtime_error("Replay applied yaw feedback twice");
    } catch (...) {
        restore();
        throw;
    }
    restore();
}

void FrCheckCarRighting() {
    auto* p = PLR_LocalPlayer;
    const auto savedCar = p->car;
    const auto savedBody = p->ownedObject->body;
    const auto savedControls = p->controls;
    const auto savedPad = g_Controllers[0];
    const auto savedHandler = p->ownedObject->movementHandler;
    const auto savedStep = TimeStep;
    const auto savedPause = GameSettings.Paws;
    const auto savedCountdown = CountdownTime;
    const auto savedFinish = p->RaceFinishTime;
    CountdownTime = 0;
    p->RaceFinishTime = 0;
    GameSettings.Paws = FALSE;
    auto& car = p->car;
    auto& body = p->ownedObject->body;
    car.Righting = FALSE;
    car.RepositionTimer = 0;
    car.NWheelColls = 0;
    body.Centre.WMatrix.mv[Y].v[Y] = -1;
    body.NBodyColls = 1;
    body.Stacked = FALSE;
    body.NoContactTime = 1;
    for (int rate : {30, 60, 120}) {
        TimeStep = 1.f / rate;
        car.AutoRightTime = 0;
        p->controls.digital = 0;
        for (int i = 0; i < 3 * rate - 1; ++i)
            FrUpdateAutoRight(p);
        if (p->controls.digital & CTRL_RESET)
            throw std::runtime_error("Car auto-righted before three seconds");
        const double beforePause = car.AutoRightTime;
        GameSettings.Paws = TRUE;
        for (int i = 0; i < rate; ++i)
            FrUpdateAutoRight(p);
        if (car.AutoRightTime != beforePause)
            throw std::runtime_error("Auto-right timer advanced while paused");
        GameSettings.Paws = FALSE;
        FrUpdateAutoRight(p);
        if (!(p->controls.digital & CTRL_RESET))
            throw std::runtime_error("Car did not auto-right after three seconds");
    }
    car.AutoRightTime = 2.9;
    p->controls.digital = 0;
    body.NBodyColls = 0;
    for (int i = 0; i < 500; ++i)
        FrUpdateAutoRight(p);
    if (car.AutoRightTime || p->controls.digital)
        throw std::runtime_error("Airborne car triggered auto-right");
    body.NBodyColls = 1;
    car.AutoRightTime = 2.9;
    body.Centre.WMatrix.mv[Y].v[Y] = 1;
    FrUpdateAutoRight(p);
    if (car.AutoRightTime || p->controls.digital)
        throw std::runtime_error("Upright car retained rollover timer");
    body.Centre.WMatrix.mv[Y].v[Y] = -1;
    car.AutoRightTime = 2.9;
    car.RepositionTimer = 1;
    FrUpdateAutoRight(p);
    if (car.AutoRightTime || p->controls.digital)
        throw std::runtime_error("Repositioning car triggered auto-right");
    car.RepositionTimer = 0;
    car.AutoRightTime = 0;
    g_Controllers[0] = {};
    g_Controllers[0].bAnalogButtons[FV_GAMEPAD_WHITE] = 255;
    FrReadRaceControl(p);
    if (!(p->controls.digital & CTRL_RESET) || (p->controls.digital & CTRL_REPOSITION))
        throw std::runtime_error("Right-car button did not feed the separate reset action");
    p->controls.idigital = CTRL_RESET;
    p->conhandler(&p->controls, p->ownedObject);
    if (p->ownedObject->movementHandler != (MOVE_HANDLER)MOV_RightCar)
        throw std::runtime_error("Manual right-car action did not start the righting motion");
    p->car = savedCar;
    p->ownedObject->body = savedBody;
    p->controls = savedControls;
    g_Controllers[0] = savedPad;
    p->ownedObject->movementHandler = savedHandler;
    TimeStep = savedStep;
    GameSettings.Paws = savedPause;
    CountdownTime = savedCountdown;
    p->RaceFinishTime = savedFinish;
}
void FrReadRaceCamera() {
    if (FrSplitInput.racing) return;
    const auto& input = g_Controllers[0];
    if ((input.wButtons & XINPUT_GAMEPAD_BACK) && !(input.wLastButtons & XINPUT_GAMEPAD_BACK) &&
        !GameSettings.Paws && !g_pActiveStateEngine && !PLR_LocalPlayer->RaceFinishTime)
        FrToggleRaceStandings();
    static long wasDown = FALSE;
    long down = g_Controllers[0].bAnalogButtons[FV_GAMEPAD_BLACK] != 0;
    if (down && !wasDown && !GameSettings.Paws)
        SetNextLocalCamera();
    wasDown = down;
}

void FrTestCameraSwitching() {
    const auto savedCamera = CAM_MainCamera;
    const auto savedPlayer = PLR_LocalPlayer;
    const auto savedPad = g_Controllers[0];
    const auto savedMode = GameSettings.GameType;
    const auto savedPause = GameSettings.Paws;
    const auto savedAllow = gAllowCameraChange;
    const auto savedView = FrPreferredCamera[0];
    OBJECT object{};
    CAMERA camera{};
    FrPlayer player{};
    SetMatUnit(&object.body.Centre.WMatrix);
    object.CamLength = 1;
    player.ownedObject = &object;
    CAM_MainCamera = &camera;
    PLR_LocalPlayer = &player;
    GameSettings.Paws = FALSE;
    g_Controllers[0] = {};
    auto press = [&] {
        g_Controllers[0].bAnalogButtons[FV_GAMEPAD_BLACK] = 0;
        FrReadRaceCamera();
        g_Controllers[0].bAnalogButtons[FV_GAMEPAD_BLACK] = 255;
        FrReadRaceCamera();
    };
    auto restore = [&] {
        g_Controllers[0].bAnalogButtons[FV_GAMEPAD_BLACK] = 0;
        FrReadRaceCamera();
        CAM_MainCamera = savedCamera;
        PLR_LocalPlayer = savedPlayer;
        g_Controllers[0] = savedPad;
        GameSettings.GameType = savedMode;
        GameSettings.Paws = savedPause;
        gAllowCameraChange = savedAllow;
        FrPreferredCamera[0] = savedView;
    };
    try {
        for (long mode : {GAMETYPE_SINGLE, GAMETYPE_CHAMPIONSHIP, GAMETYPE_TRIAL,
                          GAMETYPE_PRACTICE, GAMETYPE_TRAINING, GAMETYPE_TESTDRIVE,
                          GAMETYPE_CLOCKWORK, GAMETYPE_NETWORK_BATTLETAG}) {
            GameSettings.GameType = mode;
            SetCameraSweep(&camera, &object, 0);
            press();
            if (camera.Type != CAM_SWEEP)
                throw std::runtime_error("Camera input interrupted the countdown sweep");
            // Same direct handoff used by modes without a countdown sweep.
            SetCameraFollow(&camera, &object, CAM_FOLLOW_BEHIND);
            press();
            if (camera.Type != CAM_FOLLOW || camera.SubType != CAM_FOLLOW_CLOSE)
                throw std::runtime_error("Camera switching remained locked after a direct follow handoff");
            FrReadRaceCamera();
            if (camera.Type != CAM_FOLLOW || camera.SubType != CAM_FOLLOW_CLOSE)
                throw std::runtime_error("Held camera key cycled repeatedly");
            press();
            if (camera.Type != CAM_ATTACHED || camera.SubType != CAM_ATTACHED_INCAR)
                throw std::runtime_error("Camera did not enter the incar view");
            press();
            if (camera.Type != CAM_FOLLOW || camera.SubType != CAM_FOLLOW_BEHIND)
                throw std::runtime_error("Camera cycle did not return to the follow view");
            GameSettings.Paws = TRUE;
            press();
            GameSettings.Paws = FALSE;
            player.RaceFinishTime = 1;
            press();
            player.RaceFinishTime = 0;
            if (camera.Type != CAM_FOLLOW || camera.SubType != CAM_FOLLOW_BEHIND)
                throw std::runtime_error("Camera switched while paused or after finishing");
        }
    } catch (...) {
        restore();
        throw;
    }
    restore();
    puts("PASS camera cycle across race modes, sweep lock, held key, pause and finish");
}

void CRD_ReplayInput(FrPlayer* player) {
    CAR_REMOTE_DATA* rem;

    Assert(player->type == PLAYER_REPLAY);

    rem = &player->car.RemoteData[player->car.NewDat];

    player->controls.dx = rem->dx;
    player->controls.dy = rem->dy;
    player->controls.digital = rem->digital;
}
