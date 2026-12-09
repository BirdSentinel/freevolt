#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>
#include <stdexcept>
#include <vector>
#include "system/fr_system_race_debug.h"
#include "network/fr_network_session.h"
#include "render/fr_render_canvas.h"
#include "nav/fr_nav_battle_bots.h"
#include "system/fr_system_engine_headers.h"
#include "render/fr_render_hud.h"
#include "ui/fr_ui_menu_draw.h"
#include "ui/fr_ui_menu_text.h"
#include "ui/fr_ui_text.h"
#undef bool
namespace {
bool noclip = false, freecam = false, paths = false, pickupIcons = false;
bool removed[MAX_NUM_PLAYERS]{};
std::vector<FrVector3> routes[MAX_NUM_PLAYERS], trails[MAX_NUM_PLAYERS];
FrVector3 cameraPos{};
float yaw = 0, pitch = 0;
MOVE_HANDLER savedMovementHandler = nullptr;
long savedCollisionType = 0;
COLL_HANDLER savedCollisionHandler = nullptr;
long savedWorldCollisionEnabled = 0, savedObjectCollisionEnabled = 0;
void attach(FrPlayer* player) {
    player->prev = PLR_PlayerTail;
    player->next = nullptr;
    if (PLR_PlayerTail)
        PLR_PlayerTail->next = player;
    else
        PLR_PlayerHead = player;
    PLR_PlayerTail = player;
    ++NumPlayers;
}
void disableNoclip() {
    // Restore the exact handlers and collision flags captured on entry so debug
    // movement cannot leave the vehicle detached from the normal simulation.
    if (noclip && PLR_LocalPlayer && PLR_LocalPlayer->ownedObject) {
        auto* vehicleObject = PLR_LocalPlayer->ownedObject;
        vehicleObject->movementHandler = savedMovementHandler;
        vehicleObject->CollType = savedCollisionType;
        vehicleObject->collisionHandler = savedCollisionHandler;
        vehicleObject->body.CollSkin.AllowWorldColls = savedWorldCollisionEnabled;
        vehicleObject->body.CollSkin.AllowObjColls = savedObjectCollisionEnabled;
        SetVecZero(&vehicleObject->body.Centre.Vel);
        SetVecZero(&vehicleObject->body.AngVel);
    }
    noclip = false;
}
bool project(FrVector3 point, fr::ScreenVertex& v) {
    FrVector3 eye;
    RotTransVector(&ViewMatrixScaled, &ViewTransScaled, &point, &eye);
    if (eye.v[Z] < RenderSettings.NearClip)
        return false;
    RotTransPersVector(&ViewMatrixScaled, &ViewTransScaled, &point, &v.sx);
    v.rhw = 1;
    v.sz = .5f;
    return std::isfinite(v.sx) && std::isfinite(v.sy);
}
} // namespace
long FrDebugBotRemoved(int slot) {
    return slot >= 0 && slot < MAX_NUM_PLAYERS && removed[slot];
}
long FrDebugIsBot(int slot) {
    if (slot < 0 || slot >= MAX_NUM_PLAYERS || removed[slot] || !Players[slot].ownedObject)
        return 0;
    if (fr_online::racing()) {
        const auto& list = fr_online::members();
        return size_t(slot) < list.size() && list[slot].bot;
    }
    return Players[slot].type == PLAYER_CPU;
}
FrPlayer* FrDebugAddBot(int car, int slot) {
    if (car < 0 || car >= NCarTypes || NumPlayers >= MAX_NUM_PLAYERS || !PLR_LocalPlayer ||
        slot >= MAX_NUM_PLAYERS)
        return nullptr;
    RPL_RecordReplay = FALSE;
    FrPlayer* player = nullptr;
    if (slot < 0)
        for (int i = 0; i < MAX_NUM_PLAYERS; ++i)
            if (removed[i]) {
                slot = i;
                break;
            }
    FrVector3 pos = PLR_LocalPlayer->car.Body->Centre.Pos;
    FrMatrix3 mat = PLR_LocalPlayer->car.Body->Centre.WMatrix;
    const int spawn = slot >= 0 ? slot : int(NumPlayers);
    const float side = (spawn % 2 ? 100.f : -100.f), ahead = 160.f * (1 + (spawn / 2) % 4);
    pos.v[Y] -= 60;
    pos.v[X] += mat.m[RX] * side + mat.m[LX] * ahead;
    pos.v[Z] += mat.m[RZ] * side + mat.m[LZ] * ahead;
    if (slot >= 0 && removed[slot]) {
        player = &Players[slot];
        removed[slot] = false;
        attach(player);
        PLR_SetPlayerType(player, PLAYER_CPU);
        SetupCar(player, car);
        SetCarPos(&player->car, &pos, &mat);
        CAI_InitCarAI(player, car);
    } else {
        player = PLR_CreatePlayer(PLAYER_CPU, CTRL_TYPE_CPU_AI, CAR_TYPE(car), &pos, &mat);
        if (!player)
            return nullptr;
        if (slot >= 0 && player->Slot != slot)
            throw std::runtime_error("Debug bot slot mismatch");
    }
    player->controlHandler = (CTRL_HANDLER)CAI_Process;
    player->controls = {};
    player->RaceFinishTime = 0;
    player->PickupType = PICKUP_TYPE_NONE;
    player->PickupNum = 0;
    player->PickupCycleSpeed = 0;
    player->ownedObject->flag.Draw = TRUE;
    player->ownedObject->flag.Move = TRUE;
    player->ownedObject->body.CollSkin.AllowWorldColls = TRUE;
    player->ownedObject->body.CollSkin.AllowObjColls = TRUE;
    snprintf(player->PlayerName, MAX_PLAYER_NAME, "[BOT] Debug %ld", player->Slot);
    player->car.CurrentLapTime = 0;
    player->car.LastLapTime = 0;
    player->car.BestLapTime = 0;
    player->car.Laps = 0;
    player->car.IsFox = FALSE;
    player->car.IsBomb = FALSE;
    AllPlayersFinished = FALSE;
    player->BombTagTimer = fr_online::racing() ? fr_online::roomBattleSeconds() * 1000 : BOMBTAG_MAX_TIME;
    player->ValidRailCamNode = player->LastValidRailCamNode = -1;
    player->DisplaySplitCount = player->TrackDirCount = 0;
    player->driverState.ZoneID = 0;
    player->driverState.LastValidZone = 0;
    CAI_IsCarInZone(player);
    player->driverState.FinishDistNode = PosStartNode;
    player->driverState.PreLap = TRUE;
    UpdateCarAiZone(player);
    UpdateCarFinishDist(player, nullptr);
    trails[player->Slot].clear();
    routes[player->Slot].clear();
    PLR_PlayerHead->driverState.racePosition = -1;
    BuildCarMatricesNew(&player->car);
    return player;
}
void FrDebugRemoveBot(int slot) {
    if (!FrDebugIsBot(slot))
        return;
    RPL_RecordReplay = FALSE;
    trails[slot].clear();
    routes[slot].clear();
    auto* player = &Players[slot];
    auto* car = player->ownedObject;
    if (FoxObj && FoxObj->player == player)
        TransferFox(FoxObj, player, PLR_LocalPlayer);
    for (auto* q = PLR_PlayerHead; q; q = q->next)
        if (q->PickupTarget == car) {
            q->PickupTarget = nullptr;
            q->PickupTargetTime = 0;
        }
    for (auto* vehicleObject = OBJ_ObjectHead; vehicleObject;) {
        auto* next = vehicleObject->next;
        if (vehicleObject != car && vehicleObject->player == player)
            OBJ_FreeObject(vehicleObject);
        vehicleObject = next;
    }
    PlayerTargetOff(player);
    player->PickupNum = 0;
    player->PickupType = PICKUP_TYPE_NONE;
    player->controls = {};
    player->controlHandler = nullptr;
    player->conhandler = nullptr;
    car->aihandler = nullptr;
    car->movementHandler = nullptr;
    car->collisionHandler = nullptr;
    car->body.NBodyColls = 0;
    car->flag.Draw = FALSE;
    car->flag.Move = FALSE;
    car->CollType = COLL_TYPE_NONE;
    car->body.CollSkin.AllowWorldColls = FALSE;
    car->body.CollSkin.AllowObjColls = FALSE;
    SetVecZero(&car->body.Centre.Vel);
    SetVecZero(&car->body.AngVel);
    if (player->car.pEngineSound)
        player->car.pEngineSound->SetVolume(DSBVOLUME_MIN);
    if (player->prev)
        player->prev->next = player->next;
    else
        PLR_PlayerHead = player->next;
    if (player->next)
        player->next->prev = player->prev;
    else
        PLR_PlayerTail = player->prev;
    player->prev = player->next = nullptr;
    removed[slot] = true;
    --NumPlayers;
    if (PLR_PlayerHead)
        PLR_PlayerHead->driverState.racePosition = -1;
    int out = 0;
    for (int i = 0; i < MAX_NUM_PLAYERS; ++i)
        if (FinishTable[i].Time && FinishTable[i].Player != player)
            FinishTable[out++] = FinishTable[i];
    for (int i = 0; i < out; ++i)
        FinishTable[i].Player->RaceFinishPos = i;
    while (out < MAX_NUM_PLAYERS)
        FinishTable[out++] = {};
    // Retain only the allocated slot until unload: network snapshots and old
    // effect references stay valid, while the bot leaves every race/AI list.
}
long FrDebugDrivingSuppressed() {
    return noclip || freecam;
}
void FrResetRaceDebug() {
    disableNoclip();
    freecam = paths = pickupIcons = false;
    for (int i = 0; i < MAX_NUM_PLAYERS; ++i) {
        trails[i].clear();
        routes[i].clear();
    }
    for (int i = 0; i < MAX_NUM_PLAYERS; ++i)
        if (removed[i]) {
            attach(&Players[i]);
            removed[i] = false;
        }
}
void FrUpdateDebugMovement() {
    if (noclip && PLR_LocalPlayer) {
        auto* vehicleObject = PLR_LocalPlayer->ownedObject;
        vehicleObject->movementHandler = nullptr;
        vehicleObject->collisionHandler = nullptr;
        vehicleObject->body.NBodyColls = 0;
        vehicleObject->CollType = COLL_TYPE_NONE;
        vehicleObject->body.CollSkin.AllowWorldColls = FALSE;
        vehicleObject->body.CollSkin.AllowObjColls = FALSE;
        SetVecZero(&vehicleObject->body.Centre.Vel);
        SetVecZero(&vehicleObject->body.AngVel);
    }
    if ((!freecam && !noclip) || GameSettings.Paws || !SDL_GetKeyboardFocus())
        return;
    const auto* keyboardState = SDL_GetKeyboardState(nullptr);
    float deltaSeconds = (std::min)(TimeStep, .05f);
    yaw += (int(keyboardState[SDL_SCANCODE_RIGHT]) - int(keyboardState[SDL_SCANCODE_LEFT])) * deltaSeconds *
           1.8f;
    if (freecam)
        pitch =
            std::clamp(pitch + (int(keyboardState[SDL_SCANCODE_DOWN]) - int(keyboardState[SDL_SCANCODE_UP])) *
                                   deltaSeconds * 1.8f,
                       -1.5f, 1.5f);
    FrVector3 forward = {{std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch)}};
    const float speed =
        (keyboardState[SDL_SCANCODE_LSHIFT] || keyboardState[SDL_SCANCODE_RSHIFT] ? 2400.f : 600.f) *
        deltaSeconds;
    const float forwardInput = float(int(keyboardState[SDL_SCANCODE_W]) - int(keyboardState[SDL_SCANCODE_S]));
    const float rightInput = float(int(keyboardState[SDL_SCANCODE_D]) - int(keyboardState[SDL_SCANCODE_A]));
    FrVector3 delta = {{speed * (forward.v[X] * forwardInput + std::cos(yaw) * rightInput),
                        speed * (forward.v[Y] * forwardInput + int(keyboardState[SDL_SCANCODE_Q]) -
                                 int(keyboardState[SDL_SCANCODE_E])),
                        speed * (forward.v[Z] * forwardInput - std::sin(yaw) * rightInput)}};
    if (freecam) {
        VecPlusEqVec(&cameraPos, &delta);
    } else if (noclip) {
        auto* player = PLR_LocalPlayer;
        FrVector3 pos = player->car.Body->Centre.Pos;
        VecPlusEqVec(&pos, &delta);
        FrVector3 target = pos;
        target.v[X] += std::sin(yaw);
        target.v[Z] += std::cos(yaw);
        FrMatrix3 mat;
        BuildLookMatrixForward(&pos, &target, &mat);
        SetCarPos(&player->car, &pos, &mat);
        player->ownedObject->movementHandler = nullptr;
    }
}
void FrApplyDebugCamera() {
    if (!freecam || !CAM_MainCamera)
        return;
    FrVector3 target = cameraPos;
    target.v[X] += std::sin(yaw) * std::cos(pitch);
    target.v[Y] += std::sin(pitch);
    target.v[Z] += std::cos(yaw) * std::cos(pitch);
    CAM_MainCamera->WPos = cameraPos;
    BuildLookMatrixForward(&cameraPos, &target, &CAM_MainCamera->WMatrix);
}
long FrRaceDebugCommand(const std::string& command, long racing) {
    std::istringstream in(command);
    std::string verb, arg, extra;
    in >> verb >> arg;
    if (verb != "/noclip" && verb != "/freecam" && verb != "/botpaths" && verb != "/botpickups" &&
        verb != "/bots" && verb != "/addbot" && verb != "/removebot")
        return 0;
    if (!racing || !PLR_LocalPlayer || ReplayMode) {
        puts("[WARNING] This command requires a live race.");
        return 1;
    }
    if (verb == "/bots") {
        for (int i = 0; i < MAX_NUM_PLAYERS; ++i)
            if (FrDebugIsBot(i))
                printf("Bot %d: %s, pickup %ld x %ld\n", i, Players[i].PlayerName, Players[i].PickupType,
                       Players[i].PickupNum);
        return 1;
    }
    if (verb == "/addbot" || verb == "/removebot") {
        if (fr_online::active() && !fr_online::host()) {
            puts("[WARNING] Only the host can add/remove bots.");
            return 1;
        }
        int n = verb == "/addbot" ? 1 : -1;
        try {
            if (!arg.empty() && arg != "all") {
                size_t used;
                n = std::stoi(arg, &used);
                if (used != arg.size())
                    throw 0;
            }
            if ((in >> extra) || (verb == "/addbot" && (arg == "all" || n < 1 || n > 16)) ||
                (verb == "/removebot" && (arg.empty() || (arg != "all" && n < 0) || n >= MAX_NUM_PLAYERS)))
                throw 0;
        } catch (...) {
            puts("Usage: /addbot [1..16] | /removebot <slot|all>");
            return 1;
        }
        if (fr_online::active()) {
            fr_online::debugBots(verb == "/addbot", n);
            return 1;
        }
        if (verb == "/addbot") {
            for (int i = 0; i < n; ++i) {
                auto* player = FrDebugAddBot(PLR_LocalPlayer->car.CarType);
                if (!player) {
                    puts("No free vehicle slots.");
                    break;
                }
                printf("Added bot %ld\n", player->Slot);
            }
        } else
            for (int i = 0; i < MAX_NUM_PLAYERS; ++i)
                if (n < 0 || n == i)
                    FrDebugRemoveBot(i);
        return 1;
    }
    if (!arg.empty() && arg != "on" && arg != "off") {
        puts("Usage: on|off (omit to toggle)");
        return 1;
    }
    bool* setting = verb == "/noclip"     ? &noclip
                    : verb == "/freecam"  ? &freecam
                    : verb == "/botpaths" ? &paths
                                          : &pickupIcons;
    const bool enabled = arg.empty() ? !*setting : arg == "on";
    if (in >> extra) {
        puts("Unexpected argument; use on|off.");
        return 1;
    }
    if (verb == "/noclip") {
        if (enabled && !noclip) {
            auto* vehicleObject = PLR_LocalPlayer->ownedObject;
            savedMovementHandler = vehicleObject->movementHandler;
            savedCollisionType = vehicleObject->CollType;
            savedWorldCollisionEnabled = vehicleObject->body.CollSkin.AllowWorldColls;
            savedObjectCollisionEnabled = vehicleObject->body.CollSkin.AllowObjColls;
            savedCollisionHandler = vehicleObject->collisionHandler;
            vehicleObject->collisionHandler = nullptr;
            vehicleObject->body.NBodyColls = 0;
            vehicleObject->CollType = COLL_TYPE_NONE;
            vehicleObject->body.CollSkin.AllowWorldColls = FALSE;
            vehicleObject->body.CollSkin.AllowObjColls = FALSE;
            vehicleObject->movementHandler = nullptr;
            yaw = std::atan2(vehicleObject->body.Centre.WMatrix.m[LX],
                             vehicleObject->body.Centre.WMatrix.m[LZ]);
            pitch = 0;
        } else if (!enabled)
            disableNoclip();
    }
    if (verb == "/freecam") {
        if (enabled && !freecam) {
            cameraPos = CAM_MainCamera->WPos;
            yaw = std::atan2(CAM_MainCamera->WMatrix.m[LX], CAM_MainCamera->WMatrix.m[LZ]);
            pitch = std::asin(std::clamp(CAM_MainCamera->WMatrix.m[LY], -1.f, 1.f));
        }
        if (!enabled)
            SetCameraFollow(CAM_MainCamera, PLR_LocalPlayer->ownedObject, CAM_FOLLOW_BEHIND);
    }
    *setting = enabled;
    printf("%s %s\n", verb.c_str(), enabled ? "ON" : "OFF");
    if (enabled && (noclip || freecam))
        puts("WASD move, E up, Q down, arrows turn/look, Shift faster. Freecam takes priority when both are "
             "on.");
    return 1;
}
int FrDebugBotRoute(int slot, float* points) {
    if (!FrDebugIsBot(slot))
        return 0;
    if (!fr_online::racing() || fr_online::host()) {
        auto& route = routes[slot];
        route.clear();
        if (GameSettings.GameType == GAMETYPE_NETWORK_BATTLETAG) {
            return FrGetBattleBotRoute(slot, points, 32);
        }
        auto& ai = Players[slot].driverState;
        if (ai.pDestNode)
            route.push_back(ai.pDestNode->Centre);
        if (ai.pFutureNode && ai.pFutureNode != ai.pDestNode)
            route.push_back(ai.pFutureNode->Centre);
    }
    int n = 0;
    for (const auto& point : routes[slot])
        for (float x : point.v)
            points[n++] = x;
    return int(routes[slot].size());
}
void FrDebugSetBotRoute(int slot, int count, const float* points) {
    if (slot < 0 || slot >= MAX_NUM_PLAYERS || count < 0 || count > 32)
        return;
    routes[slot].resize(count);
    for (int i = 0; i < count; ++i)
        for (int j = 0; j < 3; ++j)
            routes[slot][i].v[j] = points[i * 3 + j];
}
void FrDrawRaceDebug() {
    if ((!paths && !pickupIcons) || !CAM_MainCamera)
        return;
    const auto saved = fr::canvasState();
    const auto ui = FrIsUiRendering();
    FrSetUiRendering(0);
    auto& state = fr::canvasState();
    state.texture = nullptr;
    state.blend = true;
    state.depthTest = false;
    state.depthWrite = false;
    state.fog = false;
    state.alphaTest = false;
    state.source = fr::SourceAlpha;
    state.destination = fr::InverseSourceAlpha;
    std::vector<fr::ScreenVertex> lines;
    for (auto* player = PLR_PlayerHead; player; player = player->next)
        if (FrDebugIsBot(player->Slot)) {
            if (paths) {
                auto line = [&](FrVector3 a, FrVector3 b, unsigned color) {
                    a.v[Y] -= 12;
                    b.v[Y] -= 12;
                    fr::ScreenVertex va{}, vb{};
                    if (project(a, va) && project(b, vb)) {
                        va.color = vb.color = color;
                        lines.push_back(va);
                        lines.push_back(vb);
                    }
                };
                auto& trail = trails[player->Slot];
                auto pos = player->car.Body->Centre.Pos;
                FrVector3 delta{};
                if (!trail.empty()) {
                    VecMinusVec(&pos, &trail.back(), &delta);
                    if (VecLen(&delta) > 2000)
                        trail.clear();
                }
                if (trail.empty() || VecLen(&delta) > 40) {
                    trail.push_back(pos);
                    if (trail.size() > 128)
                        trail.erase(trail.begin());
                }
                for (size_t i = 1; i < trail.size(); ++i)
                    line(trail[i - 1], trail[i], 0xff40c0ff);
                float points[96];
                int n = FrDebugBotRoute(player->Slot, points);
                for (int i = 0; i < n; ++i) {
                    FrVector3 end = {{points[i * 3], points[i * 3 + 1], points[i * 3 + 2]}};
                    line(pos, end, 0xff40ff60);
                    pos = end;
                }
            }
        }
    if (!lines.empty())
        fr::drawScreen(fr::Primitive::Lines, lines.data(), unsigned(lines.size()));
    if (pickupIcons) {
        static const int uv[][2] = {{0, 224},   {64, 225}, {96, 224}, {32, 224},  {128, 224}, {224, 224},
                                    {192, 224}, {0, 192},  {32, 192}, {160, 224}, {96, 192}};
        const float sx = g_pFont->m_fXScaleFactor, sy = g_pFont->m_fYScaleFactor;
        for (auto* player = PLR_PlayerHead; player; player = player->next)
            if (FrDebugIsBot(player->Slot)) {
                auto point = player->car.Body->Centre.Pos;
                point.v[Y] -= 110;
                fr::ScreenVertex v{};
                if (!project(point, v) || v.sx < 0 || v.sx > 640 || v.sy < 0 || v.sy > 480)
                    continue;
                if (player->PickupNum > 0 && player->PickupType >= 0 && player->PickupType < PICKUP_NTYPES) {
                    SET_TPAGE(TPAGE_FX2);
                    state.blend = true;
                    state.source = fr::One;
                    state.destination = fr::One;
                    state.alphaModulate = false;
                    DrawPanelSprite(v.sx - 16, v.sy - 32, 32, 32, uv[player->PickupType][0] / 256.f,
                                    uv[player->PickupType][1] / 256.f, 32 / 256.f, 32 / 256.f, 0xffffffff);
                }
                BeginTextState();
                g_pFont->SetScaleFactors(.65f, .65f);
                wchar_t label[64];
                swprintf(label, L"[%ld] x%ld", player->Slot, player->PickupNum);
                g_pFont->DrawText(v.sx, v.sy, 0xffffff40, label, MENU_FONT_CENTER_X);
            }
        g_pFont->SetScaleFactors(sx, sy);
    }
    fr::canvasState() = saved;
    FrSetUiRendering(ui);
}
