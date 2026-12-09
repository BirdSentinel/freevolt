#include "race/fr_race_split_screen.h"
#include "race/fr_race_boat.h"
#include "network/fr_network_session.h"
#include "system/fr_system_engine.h"
#include "system/fr_system_globals.h"
#include "math/fr_math_geometry.h"
#include "render/fr_render_particles.h"
#include "render/fr_render_models.h"
#include "object/fr_object_antenna.h"
#include "physics/fr_physics_collision.h"
#include "physics/fr_physics_rigid_body.h"
#include "vehicle/fr_vehicle_car.h"
#include "vehicle/fr_vehicle_controls.h"
#include "object/fr_object_registry.h"
#include "object/fr_object_factory.h"
#include "input/fr_input_dispatch.h"
#include "race/fr_race_players.h"
#include "physics/fr_physics_motion.h"
#include "nav/fr_nav_dispatch.h"
#include "race/fr_race_replay.h"
#include "nav/fr_nav_car_driver.h"
#include "nav/fr_nav_player_setup.h"
#include "ui/fr_ui_title_screen.h"
#include "ui/fr_ui_menu_text.h"
#include "ui/fr_ui_menu.h"

#include "render/fr_render_hud.h"
#include "system/fr_system_profiler.h"
#include "physics/fr_physics_force_fields.h"
#include "camera/fr_camera_camera.h"
#include "system/fr_system_timing.h"
#include "object/fr_object_pickups.h"

#ifdef ENABLE_STATISTICS
// Statistics disabled for July Consumer Beta
#include "network/fr_network_statistics.h"
#endif // ENABLE_STATISTICS

//
// Static variables
//

FrPlayer* s_NextFreePlayer;

//
// Global variables
//

FrPlayer Players[MAX_NUM_PLAYERS];
FrPlayer* PLR_PlayerHead = NULL;
FrPlayer* PLR_PlayerTail = NULL;
// long  MyPlayerNum;                        // Index into Players array - "who you are" :)
FINISH_ENTRY FinishTable[MAX_NUM_PLAYERS];

FrPlayer* PLR_LocalPlayer = NULL;

long NumPlayers, AllPlayersFinished;
//
void PLR_InitPlayers(void) {
    long ii;

    for (ii = 0; ii < MAX_NUM_PLAYERS; ii++) {
        Players[ii].type = PLAYER_NONE;
        Players[ii].score = 0;
        Players[ii].lastscore = 0;
        Players[ii].raceswon = 0;
        Players[ii].controlHandler = NULL;
        Players[ii].conhandler = NULL;
        Players[ii].Slot = ii;
    }

    NumPlayers = 0;
    s_NextFreePlayer = Players;

    Players[0].prev = NULL;
    Players[0].next = &(Players[1]);

    for (ii = 1; ii < (MAX_NUM_PLAYERS - 1); ii++) {
        Players[ii].prev = &(Players[ii - 1]);
        Players[ii].next = &(Players[ii + 1]);
    }

    Players[MAX_NUM_PLAYERS - 1].prev = &(Players[MAX_NUM_PLAYERS - 2]);
    Players[MAX_NUM_PLAYERS - 1].next = NULL;

    PLR_PlayerHead = NULL;
    PLR_PlayerTail = NULL;
}
FrPlayer* PLR_CreatePlayer(PLAYER_TYPE Type, CTRL_TYPE CtrlType, CAR_TYPE CarType, FrVector3* Pos,
                           FrMatrix3* Mat) {
    FrPlayer* newplayer;
    OBJECT* newobj;

    // Make sure there are some spare player slots (huh huh....I think I'm gay...!)
    if (s_NextFreePlayer == NULL) {
        return NULL;
    }
    Assert(NumPlayers <= MAX_NUM_PLAYERS);

    // Allocate the object space
    newobj = OBJ_AllocObject();
    if (newobj == NULL) {
        return (NULL); // Could not allocate object for player
    }

    // Make object top of list (because it allows body-to-body collisions
    MoveObjectToHead(newobj);

    // Get next empty player
    newplayer = s_NextFreePlayer;

    s_NextFreePlayer = s_NextFreePlayer->next;
    if (s_NextFreePlayer != NULL) {
        s_NextFreePlayer->prev = NULL;
    }

    newplayer->prev = PLR_PlayerTail;

    if (PLR_PlayerHead == NULL) {
        PLR_PlayerHead = newplayer;
    } else {
        PLR_PlayerTail->next = newplayer;
    }
    PLR_PlayerTail = newplayer;

    // Initialise data
    newplayer->next = NULL;

    newplayer->ownedObject = newobj;
    newplayer->ownedObject->player = newplayer;
    newplayer->car.Body = &newplayer->ownedObject->body;
    newplayer->type = Type;
    newplayer->driverState.WrongWay = FALSE;

    newplayer->controlType = CtrlType; // Set up controller used by player
    newplayer->controlHandler = NULL;
    newplayer->conhandler = NULL;
    newplayer->Spectator = FALSE;
    newplayer->car.RenderFlag = CAR_RENDER_NORMAL;

    newplayer->ownedObject->flag.Draw = FALSE;
    newplayer->ownedObject->flag.Move = TRUE;
    newplayer->ownedObject->renderhandler = NULL;
    newplayer->ownedObject->freehandler = NULL;
    newplayer->ownedObject->Type = OBJECT_TYPE_CAR;
    newplayer->ownedObject->Field = NULL;
    newplayer->ownedObject->replayhandler = NULL;

    newplayer->ownedObject->FieldPriority = FIELD_PRIORITY_MID;

    newplayer->ownedObject->remotehandler = NULL;

    CRD_InitPlayerControl(newplayer, CtrlType);

    PlayerTargetOff(newplayer);
    newplayer->PickupCycleSpeed = 0;
    newplayer->PickupNum = 0;
    newplayer->PickupType = PICKUP_TYPE_NONE;
    newplayer->PickupCycleType = 0;

    newplayer->ValidRailCamNode = -1;
    newplayer->LastValidRailCamNode = -1;
    newplayer->RaceFinishTime = 0;
    newplayer->DisplaySplitCount = 0;
    newplayer->TrackDirCount = 0;
    newplayer->BombTagTimer = BOMBTAG_MAX_TIME;
    //    newplayer->LastPing = 0;
    newplayer->CarPacketCount = 0;

    newplayer->pNameTexture = NULL;

    InitCar(&newplayer->car);
    // The player is already linked: roll back a failed car load immediately.
    ++NumPlayers;
    try { SetupCar(newplayer, CarType); }
    catch(...) { PLR_KillPlayer(newplayer); throw; }
    SetCarPos(&newplayer->car, Pos, Mat);

    PLR_SetPlayerType(newplayer, Type);

    AI_InitPlayerAI(newplayer);
    //  CAI_InitCarAI(newplayer, CAI_SK_RACER);
    //  CAI_InitCarAI(newplayer, CarType);
    CAI_InitCarAI(newplayer, newplayer->car.CarType);

    //$SINGLEPLAYER - assuming single local player at Players[0]
    newplayer->dwOnlineState = Players[0].dwOnlineState;

    return (newplayer); // Success
}
void PLR_KillPlayer(FrPlayer* Player) {
    // Make sure there are no camera associated with this object
    DetachCamerasFromObject(Player->ownedObject);

    // Release the texture for the player's name
    if (Player->pNameTexture)
        Player->pNameTexture->Release();

    // Free the car's RAM
    FreeCar(Player);

    // And the object
    OBJ_FreeObject(Player->ownedObject);

    // Remove from active player list
    if (Player->prev != NULL) {
        (Player->prev)->next = Player->next;
    } else {
        PLR_PlayerHead = Player->next;
    }

    if (Player->next != NULL) {
        (Player->next)->prev = Player->prev;
    } else {
        PLR_PlayerTail = Player->prev;
    }

    if (s_NextFreePlayer != NULL) {
        s_NextFreePlayer->prev = Player;
    }

    Player->next = s_NextFreePlayer;
    Player->prev = NULL;
    s_NextFreePlayer = Player;

    // Reinitialise
    Player->type = PLAYER_NONE;
    Player->ownedObject = NULL;

    // Keep count
    NumPlayers--;
}
void PLR_SetPlayerType(FrPlayer* newplayer, PLAYER_TYPE type) {
    newplayer->type = type;
    newplayer->car.RenderFlag = CAR_RENDER_NORMAL;
    switch (type) {
        case PLAYER_GHOST:
            newplayer->car.RenderFlag = CAR_RENDER_GHOST;
            newplayer->ownedObject->CollType = COLL_TYPE_NONE;
            newplayer->ownedObject->movementHandler = (MOVE_HANDLER)MOV_MoveGhost;
            newplayer->ownedObject->collisionHandler = NULL;
            newplayer->ownedObject->aihandler = (AI_HANDLER)AI_GhostCarAiHandler;
            break;
        case PLAYER_DISPLAY:
            // Original engine podium cars use ordinary collision/physics without AI.
            newplayer->conhandler = (CON_HANDLER)CON_LocalCarControl;
            newplayer->ownedObject->aihandler = NULL;
            newplayer->ownedObject->CollType = COLL_TYPE_CAR;
            newplayer->ownedObject->movementHandler = (MOVE_HANDLER)MOV_DropCar;
            newplayer->ownedObject->collisionHandler = (COLL_HANDLER)COL_CarCollHandler;
            newplayer->DinkyTimer = Real(0);
            break;
        case PLAYER_LOCAL:
            newplayer->conhandler = (CON_HANDLER)CON_LocalCarControl;
            newplayer->ownedObject->aihandler = (AI_HANDLER)AI_LocalAiHandler;
            newplayer->ownedObject->CollType = COLL_TYPE_CAR;
            newplayer->ownedObject->movementHandler = (MOVE_HANDLER)MOV_MoveCarNew;
            newplayer->ownedObject->collisionHandler = (COLL_HANDLER)COL_CarCollHandler;
            newplayer->ownedObject->replayhandler = (REPLAY_HANDLER)PlayerReplayStoreHandler;
            newplayer->ownedObject->remotehandler = NULL;
            break;

        case PLAYER_CPU:
            newplayer->conhandler = (CON_HANDLER)CON_LocalCarControl;
            newplayer->ownedObject->aihandler = (AI_HANDLER)AI_CarAiHandler; // AI_LocalAiHandler;
            newplayer->ownedObject->CollType = COLL_TYPE_CAR;
            newplayer->ownedObject->movementHandler = (MOVE_HANDLER)MOV_MoveCarNew;
            newplayer->ownedObject->collisionHandler = (COLL_HANDLER)COL_CarCollHandler;
            newplayer->ownedObject->replayhandler = (REPLAY_HANDLER)PlayerReplayStoreHandler;
            newplayer->ownedObject->remotehandler = NULL;
            break;

        case PLAYER_REPLAY:
            CRD_InitPlayerControl(newplayer, CTRL_TYPE_REPLAY);
            newplayer->conhandler = (CON_HANDLER)CON_LocalCarControl;
            newplayer->ownedObject->aihandler = (AI_HANDLER)AI_ReplayAiHandler;
            newplayer->ownedObject->CollType = COLL_TYPE_CAR;
            newplayer->ownedObject->movementHandler = (MOVE_HANDLER)MOV_MoveCarNew;
            newplayer->ownedObject->collisionHandler = (COLL_HANDLER)COL_CarCollHandler;
            newplayer->ownedObject->replayhandler = NULL;
            break;

        case PLAYER_FRONTEND:
            newplayer->conhandler = (CON_HANDLER)CON_LocalCarControl;
            newplayer->ownedObject->aihandler = (AI_HANDLER)AI_LocalAiHandler; //(AI_HANDLER)AI_CarAiHandler;
            newplayer->ownedObject->CollType = COLL_TYPE_CAR;
            newplayer->ownedObject->movementHandler = (MOVE_HANDLER)MOV_MoveCarNew;
            newplayer->ownedObject->collisionHandler = (COLL_HANDLER)COL_CarCollHandler;
            newplayer->DinkyTimer = Real(0);
            break;

        default:
            assert(false);
            break;
    }
    newplayer->ownedObject->defaultmovehandler = newplayer->ownedObject->movementHandler;
    newplayer->ownedObject->defaultcollhandler = newplayer->ownedObject->collisionHandler;
    FrApplyBoatMoveHandler(newplayer);
}
void SetAllPlayerHandlersToDrop() {
    FrPlayer* player;

    for (player = PLR_PlayerHead; player != NULL; player = player->next) {

        if (player->type == PLAYER_GHOST)
            continue;

        player->ownedObject->movementHandler = (MOVE_HANDLER)MOV_DropCar;
    }
}
void ResetAllPlayerHandlersToDefault() {
    FrPlayer* player;

    for (player = PLR_PlayerHead; player != NULL; player = player->next) {

        player->ownedObject->movementHandler = (MOVE_HANDLER)player->ownedObject->defaultmovehandler;
        player->ownedObject->collisionHandler = (COLL_HANDLER)player->ownedObject->defaultcollhandler;
    }
}
void SetPlayerFinished(FrPlayer* player, unsigned long time) {
    long i, j, k;

    // set players finish time

    player->RaceFinishTime = time;
    FrSplitGhostFinished(player);

    // add to finish table

    for (i = 0; i < MAX_NUM_PLAYERS; i++) {
        if (!FinishTable[i].Time || time < FinishTable[i].Time) {
            for (j = MAX_NUM_PLAYERS - 1; j > i; j--) {
                FinishTable[j] = FinishTable[j - 1];
                if (FinishTable[j].Time)
                    FinishTable[j].Player->RaceFinishPos = j;
            }

            FinishTable[i].Player = player;
            FinishTable[i].Time = time;
            player->RaceFinishPos = i;

            break;
        }
    }

    // $STATISTICS: no stats for single player online game
    // $MD: duh!  please don't mess with I if it is being used below.
    if (NumPlayers > 1) {
        // How many players have finished?
        long lNumFinished = 0;
        for (k = 0; k < MAX_NUM_PLAYERS; k++) {
            if (FinishTable[k].Time)
                lNumFinished++;
        }

#ifdef ENABLE_STATISTICS
        // Statistics disabled for July Consumer Beta
        // $STATISTICS: When all players have finished, update stats
        if (lNumFinished == NumPlayers && gTitleScreenVars.bUseXOnline) {
            StatUpdateEndgamePlayerStats();
        }
#endif // ENABLE_STATISTICS
    }

    // Finish the remaining field only when nobody can compete with the last
    // participant, or all humans are done. One human with bots keeps playing.
    static bool completingBattle = false;
    if (!completingBattle && GameSettings.GameType == GAMETYPE_NETWORK_BATTLETAG &&
        (fr_online::active() ? fr_online::host() : FrSplitInput.racing)) {
        FrPlayer* pending[MAX_NUM_PLAYERS]{};
        int remaining = 0, humans = 0;
        for (auto* participant = PLR_PlayerHead; participant; participant = participant->next) {
            if ((participant->type == PLAYER_LOCAL || participant->type == PLAYER_REMOTE ||
                 participant->type == PLAYER_CPU) && !participant->RaceFinishTime) {
                pending[remaining++] = participant;
                if (participant->type != PLAYER_CPU) ++humans;
            }
        }
        if (remaining == 1 || (remaining && !humans)) {
            for (int a = 1; a < remaining; ++a) {
                auto* next = pending[a];
                int b = a;
                while (b && (pending[b - 1]->BombTagTimer > next->BombTagTimer ||
                    (pending[b - 1]->BombTagTimer == next->BombTagTimer && pending[b - 1]->Slot > next->Slot))) {
                    pending[b] = pending[b - 1];
                    --b;
                }
                pending[b] = next;
            }
            completingBattle = true;
            const auto finishTime = TotalRaceTime > time ? TotalRaceTime : time;
            for (int n = 0; n < remaining; ++n) SetPlayerFinished(pending[n], finishTime);
            completingBattle = false;
        }
    }

    // set console message
    WCHAR buf1[32], buf2[32], numericPlace[16];
    // The original language table has only sixteen position labels. Clockwork
    // races have thirty drivers: later indices belong to unrelated long text.
    _snwprintf_s(numericPlace, _countof(numericPlace), _TRUNCATE, L"%ld.", i + 1);
    const WCHAR* place = i <= TEXT_16TH - TEXT_1ST ? TEXT_TABLE(TEXT_1ST + i) : numericPlace;
    _snwprintf_s(buf1, _countof(buf1), _TRUNCATE, TEXT_TABLE(TEXT_PLAYER_CAME_IN_NTH_PLACE), place,
                 player->PlayerName);
    _snwprintf_s(buf2, _countof(buf2), _TRUNCATE, TEXT_TABLE(TEXT_PLAYERS_FINISH_TIME), MINUTES(time),
                 SECONDS(time), THOUSANDTHS(time));
    if (!FrSplitStuntActive())
        SetConsoleMessage(buf1, buf2, MultiPlayerColours[player->Slot % MAX_RACE_CARS], MENU_COLOR_WHITE, 1,
                      CONSOLE_MESSAGE_DEFAULT_TIME);

    // set camera to rotate mode

    if (player == PLR_LocalPlayer) {
        SetCameraFollow(CAM_MainCamera, player->ownedObject, CAM_FOLLOW_ROTATE);

        if (gTitleScreenVars.bUseXOnline) {
            // $SINGLEPLAYER : for multiplplayer, need to detect when all local players
            // $SINGLEPLAYER : are done to update all local stats at once
            // $STATISTICS: rating system needs position info on all players in race, must wait until others
            // are done.
            // StatUpdateEndgamePlayerStats();
        }
    }
}
