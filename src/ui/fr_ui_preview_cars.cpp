#include "system/fr_system_content.h"
#include "vehicle/fr_vehicle_skins.h"
// Original engine frontend cars: ui_TitleScreen.cpp::ts_SetupCar,
// initplay.cpp::InitOneStartingPlayer and ctrlread.cpp::CRD_TitleScreenTraining.
#include <cmath>
#include <fstream>
#include <sstream>
#include <string>
#include <stdexcept>
#include "system/fr_system_engine_headers.h"
#include "ui/fr_ui_title_screen.h"
void CRD_TitleScreenTraining(FrPlayer* player) {
    if (player->car.Body->BangMag >= Real(400)) {
        //      if ((int)(TimeStep * 1000) & 1)
        // player->DINKY_DX = -player->DINKY_DX;
        // player->DINKY_DY = -player->DINKY_DY;
        player->controls.dx = -player->controls.dx;
        player->controls.dy = -player->controls.dy;

        player->DinkyTimer = Real(1 * 3);
    } else if (player->DinkyTimer <= 0) {

        if (player->controls.dx == 0) {
            if (frand(ONE) > HALF) {
                player->controls.dx = CTRL_RANGE_MAX;
            } else {
                player->controls.dx = -CTRL_RANGE_MAX;
            }
        } else {
            player->controls.dx = -player->controls.dx;
        }

        if (player->controls.dy == 0) {
            if (frand(ONE) > HALF) {
                player->controls.dy = CTRL_RANGE_MAX;
            } else {
                player->controls.dy = -CTRL_RANGE_MAX;
            }
        } else {
            player->controls.dy = -player->controls.dy;
        }

        player->DinkyTimer = Real(1 * 3);
    }

    // player->controls.dx = (signed char)player->controls.dx;
    // player->controls.dy = (signed char)player->controls.dy;
    // player->controls.digital = 0;

    player->DinkyTimer -= TimeStep;
}
FrPlayer* InitOneStartingPlayer(PLAYER_START_DATA* startData) {

    // #ifndef _PSX
    FrVector3 pos;
    FrMatrix3 mat;
    FrPlayer* player;
    // get grid pos
    GetCarStartGrid(startData->GridNum, &pos, &mat);

    // create player
    player = PLR_CreatePlayer(startData->PlayerType, startData->CtrlType, startData->CarType, &pos, &mat);

    // make sure that was okay
    if (player == NULL) {
        char buf[256];
        sprintf(buf, "Can't create player %s", startData->Name);
        DumpMessage(NULL, buf);
        QuitGame();
        return NULL;
    }

    FrApplyCarSkin(player, int(startData->SkinNum));

    // ID, spectator
    player->PlayerID = startData->PlayerID;
    if (startData->Spectator) {
        player->Spectator = TRUE;
        player->car.RenderFlag = CAR_RENDER_GHOST;
        player->ownedObject->body.CollSkin.AllowObjColls = FALSE;
    }

    // set not ready
    player->Ready = FALSE;

    // Name
    strncpy(player->PlayerName, startData->Name, MAX_PLAYER_NAME);
    player->PlayerName[MAX_PLAYER_NAME - 1] = 0;

    return player;
    // #endif
}

#include "level/fr_level_multiplayer_catalogue.h"
void FrCreateFrontendCars() {
    GameSettings.PlayMode = MODE_ARCADE; // InitTitleScreen uses arcade physics for its ambient cars.
    // Read PC level start data instead of relying on zero-initialized globals.
    LEV_StartRot = 0;
    LEV_StartGrid = 2;
    std::ifstream inf(FrFrontendDirectory() + "/" + FrFrontendName + ".inf");
    if (!inf)
        throw std::runtime_error("Missing frontend start data");
    std::string line;
    long found = 0;
    while (std::getline(inf, line)) {
        std::istringstream row(line);
        std::string key;
        row >> key;
        if (key == "STARTPOS") {
            if (!(row >> LEV_StartPos.v[X] >> LEV_StartPos.v[Y] >> LEV_StartPos.v[Z]))
                throw std::runtime_error("Invalid frontend STARTPOS");
            found |= 1;
        }
        if (key == "STARTROT") {
            if (!(row >> LEV_StartRot))
                throw std::runtime_error("Invalid frontend STARTROT");
            found |= 2;
        }
        if (key == "STARTGRID") {
            if (!(row >> LEV_StartGrid) || LEV_StartGrid < 0)
                throw std::runtime_error("Invalid frontend STARTGRID");
            found |= 4;
        }
    }

    if (!(found & 1))
        throw std::runtime_error("Incomplete frontend start data");
    // The three entries from ts_SetupCar's ordinary (non-podium) frontend branch.
    const long types[] = {CARID_KEY1, CARID_KEY2, CARID_KEY3};
    const char* names[] = {"Dinky1", "Dinky2", "Dinky3"};
    for (long i = 0; i < 3; ++i) {
        if (!FrCarInstalled(types[i])) continue;
        PLAYER_START_DATA start{};
        start.PlayerType = PLAYER_FRONTEND;
        start.GridNum = i;
        start.CarType = types[i];
        start.CtrlType = CTRL_TYPE_TS_TRAINING;
        strcpy(start.Name, names[i]);
        if (!InitOneStartingPlayer(&start))
            throw std::runtime_error("Cannot create original frontend car");
    }
}
// Integration assertion: the ambient cars must survive menu transitions and
// move physically from their start grid, not merely be drawn as static props.
void FrCheckFrontendCars() {
    unsigned found = 0;
    long grounded = 0;
    for (auto* player = PLR_PlayerHead; player; player = player->next) {
        const int index = player->car.CarType - CARID_KEY1;
        if (index < 0 || index >= 3)
            continue;
        if (found & (1u << index))
            throw std::runtime_error("Duplicate frontend Dinky car");
        found |= 1u << index;
        grounded += player->car.NWheelFloorContacts;
        if (player->controlHandler != (CTRL_HANDLER)CRD_TitleScreenTraining)
            throw std::runtime_error("Missing original Dinky controller");
        FrVector3 start;
        FrMatrix3 matrix;
        GetCarStartGrid(index, &start, &matrix);
        const auto& pos = player->car.Body->Centre.Pos;
        const float dx = pos.v[X] - start.v[X], dz = pos.v[Z] - start.v[Z];
        printf("DINKY %d: %.1f %.1f %.1f, wheel contacts %ld\n", index + 1, pos.v[X], pos.v[Y], pos.v[Z],
               player->car.NWheelFloorContacts);
        if (!std::isfinite(pos.v[X]) || !std::isfinite(pos.v[Y]) || !std::isfinite(pos.v[Z]) ||
            std::fabs(pos.v[Y]) > 500 || dx * dx + dz * dz < 1)
            throw std::runtime_error("Dinky car did not move and settle on frontend collision geometry");
    }
    if (!FLD_GravityField || !grounded)
        throw std::runtime_error("Frontend cars have no gravity or floor contact");
    if (!(found & 1))
        throw std::runtime_error("Missing one of the three original frontend cars");
}