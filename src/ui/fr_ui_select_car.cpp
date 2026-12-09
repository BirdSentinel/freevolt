#include <exception>
#include "system/fr_system_content_errors.h"
#include "system/fr_system_content.h"
#include "race/fr_race_split_screen.h"
#include "network/fr_network_session.h"
#include "race/fr_race_boat.h"
#include "vehicle/fr_vehicle_options.h"
#include "vehicle/fr_vehicle_skins.h"
#include "ui/fr_ui_car_preview.h"
#include "race/fr_race_backdrop.h"
#include <vector>
//-----------------------------------------------------------------------------
// File: fr_ui_select_car.cpp
//
// Desc:
//
// Re-Volt (Generic) Copyright (c) Probe Entertainment 1998
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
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
#include "render/fr_render_lighting.h"
#include "object/fr_object_factory.h"
#include "race/fr_race_players.h"
#include "nav/fr_nav_dispatch.h"
#include "nav/fr_nav_player_setup.h"
#include "editor/fr_editor_object.h"
#include "render/fr_render_objects.h"
#include "physics/fr_physics_motion.h"
#include "physics/fr_physics_platform_motion.h"
#include "system/fr_system_timing.h"
#include "render/fr_render_visibility.h"
#include "render/fr_render_sparks.h"
#include "physics/fr_physics_force_fields.h"
#include "object/fr_object_weapons.h"
#include "input/fr_input_device.h"
#include "ui/fr_ui_menu_draw.h"
#include "race/fr_race_start_grid.h"
#include "object/fr_object_pickups.h"
#include "sound/fr_sound_effect_engine.h"
#include "ui/fr_ui_text.h"
#include "race/fr_race_cheats.h"
#include "system/fr_system_settings.h" // $TEMPORARY jedl - for now, force car box to be drawn using CPU

#include "ui/fr_ui_menu.h"
#include "ui/fr_ui_menu_draw.h"
#include "ui/fr_ui_menu_text.h"
#include "ui/fr_ui_title_screen.h"
#include "ui/fr_ui_state_engine.h"
#include "ui/fr_ui_enter_name.h"
#include "ui/fr_ui_select_car.h"
#include "ui/fr_ui_select_cup.h"
#include "ui/fr_ui_select_track.h"
#include "ui/fr_ui_waiting_room.h"
#include "ui/fr_ui_race_overview.h"

extern void DrawNewTitleBox(FLOAT, FLOAT, FLOAT, FLOAT, int, int);

#define MENU_CARSELECT_XPOS 48.0f
#define MENU_CARSELECT_YPOS 100.0f

///////////////////////////
// object init functions //
///////////////////////////

static long InitCarBox(OBJECT* obj, FrObjectInitArg* flags);
static void CarBoxHandler(OBJECT* obj);
extern void InitCarBoxStuff();
static void InterpCarBoxPos(FrVector3* pos, FrVector3* dest, FLOAT xScale, FLOAT yScale, FLOAT zScale);
static void InterpCarBoxQuat(QUATERNION* quat, QUATERNION* destQuat, FLOAT scale);
static void DrawCarBox(OBJECT* obj);

static BOOL HandleCarSelectMenu(FrMenuHeader* menuHeader, DWORD dwInput);
static VOID DrawCarSelectMenu(FrMenuHeader* menuHeader, MENU* pMenu);

static BOOL HandleCarSelectedMenu(FrMenuHeader* menuHeader, DWORD dwInput);
static VOID DrawCarSelectedMenu(FrMenuHeader* menuHeader, MENU* pMenu);

/*
static PLAYER*      gCarSelectPlayer = NULL;
static VEC          gCarBoxSelectPos = {0,0,0};
static VEC          gCarBoxOpenPos   = {0,0,0};
static QUATERNION   gCarBoxOpenQuat  = {0,0,0,ONE};
static MAT          gCarDropMat;

//extern CAMERA*      gCamera;

// Data
bool gCarChosen = FALSE;                    // Car has been selected (with return)
bool gCarTaken = FALSE;                     // Car has been dropped, and we are ready to move to next menu
*/

struct PERPLAYERCARSELECTINFO {
    FrPlayer* pCarSelectPlayer;
    OBJECT_CARBOX_OBJ* pCarBoxObject;
    FrVector3 vCarBoxSelectPos;
    FrVector3 vCarBoxOpenPos;
    QUATERNION qCarBoxOpenQuat;
    FrMatrix3 matCarDropMatrix;
    BOOL bCarChosen; // Whether car has been selected (with return)
    BOOL bCarTaken;  // Whether car has been dropped, and we are ready to move to next menu
};

static PERPLAYERCARSELECTINFO g_CarSelectInfo[4];

// Register the object init data
REGISTER_OBJECT(OBJECT_TYPE_CARBOX, InitCarBox, sizeof(OBJECT_CARBOX_OBJ));

extern MENU Menu_CarSelected;

extern FrMenuItem MenuItem_CarSelect;
extern FrMenuItem MenuItem_CarSelected;

////////////////////////////////////////////////////////////////
//
// Init Car Box
//
////////////////////////////////////////////////////////////////
static long InitCarBox(OBJECT* obj, FrObjectInitArg* flags) {
    MODEL* model;
    int iPoly;
    OBJECT_CARBOX_OBJ* box = (OBJECT_CARBOX_OBJ*)obj->Data;

    // set default model
    box->BoxModel = LoadOneLevelModel(LEVEL_MODEL_CARBOX, TRUE, obj->renderflag, 0);
    box->PlainBoxModel = LoadOneLevelModel(LEVEL_MODEL_PLAINBOX, TRUE, obj->renderflag, 0);
    obj->renderflag.envmap = FALSE;
    obj->renderflag.envgood = FALSE;
    obj->EnvRGB = 0xffffff;

    // find the face poly
    model = &LevelModel[box->BoxModel].Model;
    for (iPoly = 0; iPoly < model->PolyNum; iPoly++) {
        box->FacePoly = &model->PolyPtr[iPoly];
        if (box->FacePoly->Type & POLY_ENV) {
            break;
        }
    }

    // AI handler
    obj->aihandler = (AI_HANDLER)CarBoxHandler;

    // Render Handler
    obj->renderhandler = (RENDER_HANDLER)DrawCarBox;

    // Collision - does in its handler
    obj->CollType = COLL_TYPE_NONE;
    obj->body.CollSkin.AllowObjColls = FALSE;
    obj->body.CollSkin.AllowWorldColls = FALSE;

    // Init data
    box->CarType = FrResolveBoxCar(flags[0]);
    //    box->State = CARBOX_STACKED;
    //    box->Timer = ZERO;
    //    box->AtHome = TRUE;
    //    CopyVec(&obj->body.Centre.Pos, &box->HomePos);
    //    CopyQuat(&obj->body.Centre.Quat, &box->HomeQuat);

    for (int i = 0; i < 4; i++) {
        CopyVec(&obj->body.Centre.Pos, &box->HomePos[i]);
        CopyQuat(&obj->body.Centre.Quat, &box->HomeQuat[i]);

        box->State[i] = CARBOX_STACKED;
        box->Timer[i] = ZERO;
        box->AtHome[i] = TRUE;
        CopyVec(&obj->body.Centre.Pos, &box->Pos[i]);
        CopyQuat(&obj->body.Centre.Quat, &box->Quat[i]);
    }

    Assert(box->CarType < NCarTypes);

    return TRUE;
}

////////////////////////////////////////////////////////////////
//
// CarBoxHandler
//
////////////////////////////////////////////////////////////////

//  CARBOX_STACKED = 0,
//  CARBOX_SELECTED,
//  CARBOX_CHOOSABLE,
//  CARBOX_OPENING,
//  CARBOX_OPEN,

static FrVector3 previewAnchor[4];
struct PreviewRestPose {
    bool settled = false;
    REAL height = 0;
    NEWBODY* support = nullptr;
    FrVector3 localPosition{};
    FrMatrix3 localMatrix{};
    REAL suspension[CAR_NWHEELS]{};
};
static PreviewRestPose previewRest[4];
static void CreateSelectionPreview(int index, const FrVector3& position) {
    auto& selection = g_CarSelectInfo[index];
    FrVector3 pos = position;
    for(int attempt=0;attempt<NCarTypes;++attempt) {
        const long car=gTitleScreenVars.PlayerData[index].iCarNum;
        FrPlayer* next=nullptr;
        try {
            next=PLR_CreatePlayer(PLAYER_FRONTEND,CTRL_TYPE_NONE,car,&pos,&selection.matCarDropMatrix);
            if(!next) return;
            FrApplyCarSkin(next,FrSelectedCarSkin(car));
        } catch(const std::exception& error) {
            if(next) PLR_KillPlayer(next);
            FrReportContentError("Car selection",error.what());
            CarInfo[car].Selectable=FALSE;
            const long replacement=NextValidCarType(car);
            if(replacement==car) return;
            gTitleScreenVars.PlayerData[index].iCarNum=replacement;
            continue;
        }
        if(selection.pCarSelectPlayer) PLR_KillPlayer(selection.pCarSelectPlayer);
        selection.pCarSelectPlayer=next;
        break;
    }
    previewAnchor[index] = pos;
    previewRest[index] = {};
}

void CarBoxHandler(OBJECT* obj) {
    for (int i = 0; i < 4; i++) {
        FrVector3 dR;
        OBJECT_CARBOX_OBJ* box = (OBJECT_CARBOX_OBJ*)obj->Data;

        Assert(box->State[i] < CARBOX_NSTATES);
        // Only deal with these when in car select menu
        /*
        if( (g_pMenuHeader->m_pMenu != &Menu_CarSelect) && (g_pMenuHeader->m_pMenu != &Menu_CarSelected) )
        {
            if( !box->AtHome[i] )
            {
                box->State[i] = CARBOX_STACKED;
                box->Timer[i] = ZERO;
                CopyVec(&box->HomePos, &box->Pos[i]);
                CopyQuat(&box->HomeQuat, &box->Quat[i]);
                QuatToMat(&box->Quat[i], &box->WMatrix[i]);
                box->AtHome[i] = TRUE;
            }
            return;
        }
        */

        // See if box has become unselected
        if ((g_pMenuHeader->activeMenu != &Menu_CarSelect) &&
            (g_pMenuHeader->activeMenu != &Menu_CarSelected)) {
            box->State[i] = CARBOX_STACKED;
            box->Timer[i] = ZERO;
        } else if ((box->CarType == -1) && (FrUsesGenericCarBox(gTitleScreenVars.PlayerData[i].iCarNum))) {

        } else if (gTitleScreenVars.PlayerData[i].iCarNum != box->CarType) {
            box->State[i] = CARBOX_STACKED;
            box->Timer[i] = ZERO;
        }

        // Housekeeping
        box->Timer[i] += TimeStep;

        // Handle state
        switch (box->State[i]) {
            case CARBOX_STACKED:
                // Move box back to default position
                if (!box->AtHome[i]) {
                    VecMinusVec(&box->Pos[i], &box->HomePos[i], &dR);
                    if ((abs(dR.v[X]) < 1) && (abs(dR.v[Y]) < 1) && (abs(dR.v[Z]) < 1)) {
                        CopyVec(&box->HomePos[i], &box->Pos[i]);
                        CopyQuat(&box->HomeQuat[i], &box->Quat[i]);
                        box->AtHome[i] = TRUE;
                    } else if (box->Timer[i] > TO_TIME(1.5f)) {
                        CopyVec(&box->HomePos[i], &box->Pos[i]);
                        CopyQuat(&box->HomeQuat[i], &box->Quat[i]);
                        box->AtHome[i] = TRUE;
                    } else {
                        InterpCarBoxPos(&box->Pos[i], &box->HomePos[i], 0.2f, 0.3f, 0.2f);
                        InterpCarBoxQuat(&box->Quat[i], &box->HomeQuat[i], 0.85f);
                    }
                }

                // See if it has become selected
                if (!g_CarSelectInfo[i].bCarChosen &&
                    ((gTitleScreenVars.PlayerData[i].iCarNum == box->CarType) ||
                     (box->CarType == -1 && FrUsesGenericCarBox(gTitleScreenVars.PlayerData[i].iCarNum)))) {
                    if (g_pMenuHeader->activeMenu == &Menu_CarSelect) {
                        box->State[i] = CARBOX_SELECTED;
                        box->Timer[i] = ZERO;
                        box->AtHome[i] = FALSE;
#ifdef OLD_AUDIO
                        PlaySfx(SFX_BOXENTRY, SFX_MAX_VOL, SFX_CENTRE_PAN, SFX_SAMPLE_RATE, 0x7fffffff);
#else
                        g_SoundEngine.Play2DSound(EFFECT_BoxSlide, FALSE);
#endif // OLD_AUDIO
                    }
                }

                break;

            case CARBOX_SELECTED:
                // Select this box for the player
                g_CarSelectInfo[i].pCarBoxObject = box;

                // Move box in front of camera
                InterpCarBoxPos(&box->Pos[i], &g_CarSelectInfo[i].vCarBoxSelectPos, 0.2f, 0.1f, 0.2f);
                InterpCarBoxQuat(&box->Quat[i], &g_pTitleScreenCamera->m_pCamera->Quat, 0.9f);

                // Collide with other boxes
                FLOAT dRLenSq, dRLen, depth;
                OBJECT* otherBoxObj;
                OBJECT_CARBOX_OBJ* otherBox;

                for (otherBoxObj = NextObjectOfType(OBJ_ObjectHead, OBJECT_TYPE_CARBOX); otherBoxObj != NULL;
                     otherBoxObj = NextObjectOfType(otherBoxObj->next, OBJECT_TYPE_CARBOX)) {
                    if (otherBoxObj == obj)
                        continue;
                    otherBox = (OBJECT_CARBOX_OBJ*)otherBoxObj->Data;
                    if (otherBox->AtHome[i])
                        continue;

                    VecMinusVec(&box->Pos[i], &otherBox->Pos[i], &dR);
                    dRLenSq = VecDotVec(&dR, &dR);
                    if (dRLenSq < 250 * 250 && dRLenSq > SMALL_REAL) {
                        dRLen = (FLOAT)sqrt(dRLenSq);
                        depth = (250 - dRLen) / 2;
                        if (abs(otherBox->CarType - box->CarType) < 2) {
                            dR.v[Y] = ZERO;
                        } else {
                            dR.v[Y] /= 5;
                        }
                        VecPlusEqScalarVec(&otherBox->Pos[i], -depth / dRLen, &dR);
                        VecPlusEqScalarVec(&box->Pos[i], depth / dRLen, &dR);
                    }
                }

                // Has car been selected?
                if (g_CarSelectInfo[i].bCarChosen) {
                    box->State[i] = CARBOX_OPENING;
                    box->Timer[i] = ZERO;
                    ConstrainQuat2(&g_CarSelectInfo[i].qCarBoxOpenQuat, &box->Quat[i]);
                }
                break;

            case CARBOX_OPENING:
                // Move box to drop position
                InterpCarBoxPos(&box->Pos[i], &g_CarSelectInfo[i].vCarBoxOpenPos, 0.2f, 0.1f, 0.2f);
                InterpCarBoxQuat(&box->Quat[i], &g_CarSelectInfo[i].qCarBoxOpenQuat, 0.9f);
                if (g_CarSelectInfo[i].pCarSelectPlayer) {
                    g_CarSelectInfo[i].pCarSelectPlayer->car.AerialTimer -= TimeStep * 2;
                    if (g_CarSelectInfo[i].pCarSelectPlayer->car.AerialTimer < TO_TIME(0.2f))
                        g_CarSelectInfo[i].pCarSelectPlayer->car.AerialTimer = TO_TIME(0.2f);
                }
                if (box->Timer[i] > TO_TIME(1.0f)) {
                    FrVector3 carPos;
                    carPos.v[X] = box->Pos[i].v[X] + TO_LENGTH(20.0f);
                    carPos.v[Y] = box->Pos[i].v[Y] - TO_LENGTH(10.0f);
                    carPos.v[Z] = box->Pos[i].v[Z] + TO_LENGTH(0.0f);
                    CreateSelectionPreview(i, carPos);
                    box->State[i] = CARBOX_OPEN;
                    box->Timer[i] = ZERO;
                }
                break;

            case CARBOX_OPEN:
                // Move box back to default position
                if (box->Timer[i] > TO_TIME(1.3f)) {
                    // Remain on the dropped-car preview until explicit confirmation.
                    if (g_pMenuHeader->activeMenu != &Menu_CarSelected)
                        box->State[i] = CARBOX_SELECTED;
                }
                if (box->Timer[i] > TO_TIME(0.3f)) {
                    // Send back to stack
                    InterpCarBoxPos(&box->Pos[i], &box->HomePos[i], 0.1f, 0.2f, 0.1f);
                    InterpCarBoxQuat(&box->Quat[i], &box->HomeQuat[i], 0.9f);
                }
                break;
        }

        QuatToMat(&box->Quat[i], &box->WMatrix[i]);
    }
}

// Preview-only constraints; ambient frontend cars retain normal physics.
void FrConstrainCarPreviews() {
    for (int i = 0; i < 4; ++i) {
        FrPlayer* player = g_CarSelectInfo[i].pCarSelectPlayer;
        if (!player)
            continue;
        auto& car = player->car;
        auto& centre = car.Body->Centre;
        centre.Pos.v[X] = previewAnchor[i].v[X];
        centre.Pos.v[Z] = previewAnchor[i].v[Z];
        centre.Vel.v[X] = centre.Vel.v[Z] = 0;
        SetVecZero(&car.Body->AngVel);
        centre.WMatrix = g_CarSelectInfo[i].matCarDropMatrix;
        MatToQuat(&centre.WMatrix, &centre.Quat);
        // Attach on first floor contact: waiting here lets the car bounce and
        // leaves it stationary while its supporting platform is already moving.
        // Physics still runs for the ambient cars, but must not animate this display car.
        auto& rest = previewRest[i];
        bool grounded = false;
        for (int w = 0; w < CAR_NWHEELS; ++w)
            grounded = grounded || IsWheelInFloorContact(&car.Wheel[w]);
        if (!rest.settled && grounded) {
            rest.settled = true;
            rest.height = centre.Pos.v[Y];
            for (int w = 0; w < CAR_NWHEELS; ++w)
                if (IsWheelInFloorContact(&car.Wheel[w]) && FrIsMovingPlatform(car.Wheel[w].Skid.Support)) {
                    rest.support = car.Wheel[w].Skid.Support;
                    break;
                }
            if (rest.support) {
                FrVector3 offset;
                VecMinusVec(&centre.Pos, &rest.support->Centre.Pos, &offset);
                TransposeRotVector(&rest.support->Centre.WMatrix, &offset, &rest.localPosition);
                for (int axis = 0; axis < 3; ++axis)
                    TransposeRotVector(&rest.support->Centre.WMatrix, &centre.WMatrix.mv[axis],
                                       &rest.localMatrix.mv[axis]);
            }
            for (int w = 0; w < CAR_NWHEELS; ++w)
                rest.suspension[w] = car.Wheel[w].Pos;
        }
        if (rest.settled) {
            centre.Pos.v[Y] = rest.height;
            centre.Vel.v[Y] = 0;
            // A display on a turntable is fixed to its support, not to the world.
            // Rebuild from the platform's absolute pose, so the pre/post-physics
            // calls do not apply its motion twice.
            if (rest.support && FrIsMovingPlatform(rest.support)) {
                RotTransVector(&rest.support->Centre.WMatrix, &rest.support->Centre.Pos,
                               &rest.localPosition, &centre.Pos);
                for (int axis = 0; axis < 3; ++axis)
                    VecMulMat(&rest.localMatrix.mv[axis], &rest.support->Centre.WMatrix,
                              &centre.WMatrix.mv[axis]);
                MatToQuat(&centre.WMatrix, &centre.Quat);
            }
        }
        car.SteerAngle = 0;
        for (int w = 0; w < CAR_NWHEELS; ++w) {
            auto& wheel = car.Wheel[w];
            wheel.AngPos = wheel.AngVel = wheel.AngAcc = wheel.AngImpulse = 0;
            wheel.TurnAngle = 0;
            if (rest.settled) {
                wheel.Pos = rest.suspension[w];
                wheel.Vel = wheel.Acc = wheel.Impulse = 0;
            }
            // Update the cached render pose too: physics built it before these constraints.
            wheel.Axes = wheel.WMatrix = centre.WMatrix;
            FrVector3 offset = car.WheelCentre[w];
            offset.v[Y] += wheel.Pos;
            RotTransVector(&centre.WMatrix, &centre.Pos, &offset, &wheel.CentrePos);
            offset = car.WheelOffset[w];
            offset.v[Y] += wheel.Pos;
            RotTransVector(&centre.WMatrix, &centre.Pos, &offset, &wheel.WPos);
            wheel.OldCentrePos = wheel.CentrePos;
            wheel.OldWPos = wheel.WPos;
        }
        player->controls.dx = player->controls.dy = 0;
        player->controls.digital = 0;
    }
}

long FrCarPreviewIsStationary() {
    const int i = gTitleScreenVars.iCurrentPlayer;
    const auto* player = g_CarSelectInfo[i].pCarSelectPlayer;
    if (!player || !previewRest[i].settled)
        return false;
    const auto& car = player->car;
    const auto& centre = car.Body->Centre;
    FrVector3 expected = previewAnchor[i];
    expected.v[Y] = previewRest[i].height;
    auto* support = previewRest[i].support;
    if (support && FrIsMovingPlatform(support))
        RotTransVector(&support->Centre.WMatrix, &support->Centre.Pos,
                       &previewRest[i].localPosition, &expected);
    if (centre.Pos.v[X] != expected.v[X] || centre.Pos.v[Y] != expected.v[Y] ||
        centre.Pos.v[Z] != expected.v[Z])
        return false;
    for (int axis = 0; axis < 3; ++axis)
        if (centre.Vel.v[axis] != 0 || car.Body->AngVel.v[axis] != 0)
            return false;
    for (int w = 0; w < CAR_NWHEELS; ++w) {
        const auto& wheel = car.Wheel[w];
        if (wheel.AngPos != 0 || wheel.AngVel != 0 || wheel.Vel != 0 ||
            wheel.Pos != previewRest[i].suspension[w])
            return false;
        for (int axis = 0; axis < 9; ++axis)
            if (wheel.WMatrix.m[axis] != centre.WMatrix.m[axis])
                return false;
    }
    return true;
}

long FrFrontendPreviewMatchesSelection() {
    auto* player = g_CarSelectInfo[0].pCarSelectPlayer;
    const long car = gTitleScreenVars.PlayerData[0].iCarNum;
    return player && player->car.CarType == car;
}

long FrCarPreviewLandingIsStable() {
    const int i = gTitleScreenVars.iCurrentPlayer;
    const auto* player = g_CarSelectInfo[i].pCarSelectPlayer;
    if (!player)
        return true;
    if (previewRest[i].settled)
        return FrCarPreviewIsStationary();
    for (int w = 0; w < CAR_NWHEELS; ++w)
        if (IsWheelInFloorContact(&player->car.Wheel[w]))
            return false;
    return true;
}

long FrCarPreviewFollowsPlatform() {
    const int i = gTitleScreenVars.iCurrentPlayer;
    if (!FrCarPreviewIsStationary() || !FrIsMovingPlatform(previewRest[i].support))
        return false;
    const auto& matrix = g_CarSelectInfo[i].pCarSelectPlayer->car.Body->Centre.WMatrix;
    for (int axis = 0; axis < 9; ++axis)
        if (fabsf(matrix.m[axis] - g_CarSelectInfo[i].matCarDropMatrix.m[axis]) > 0.01f)
            return true;
    return false;
}

void InitCarBoxStuff() {
    for (DWORD i = 0; i < 4; i++) {
        PERPLAYERCARSELECTINFO* pCarSelectInfo = &g_CarSelectInfo[i];

        FrVector3 a = {0, 0, 0};
        QUATERNION q = {0, 0, 0, 1};
        pCarSelectInfo->pCarSelectPlayer = NULL;
        pCarSelectInfo->pCarBoxObject = NULL;
        pCarSelectInfo->vCarBoxSelectPos = a;
        pCarSelectInfo->vCarBoxOpenPos = a;
        pCarSelectInfo->qCarBoxOpenQuat = q;
        pCarSelectInfo->bCarChosen = FALSE;
        pCarSelectInfo->bCarTaken = FALSE;

        // No car selected
        pCarSelectInfo->pCarSelectPlayer = NULL;

        // Set the Car Box destination

        FrMatrix3 mat;

        // Car box close-to-camera (highlighted) position
        QuatToMat(&g_CameraPositions[TITLESCREEN_CAMPOS_CAR_SELECT].Quat, &mat);
        VecPlusScalarVec(&g_CameraPositions[TITLESCREEN_CAMPOS_CAR_SELECT].vEye, TO_LENGTH(600.0f),
                         &mat.mv[L], &pCarSelectInfo->vCarBoxSelectPos);
        VecPlusEqScalarVec(&pCarSelectInfo->vCarBoxSelectPos, TO_LENGTH(150.0f), &mat.mv[R]);
        VecPlusEqScalarVec(&pCarSelectInfo->vCarBoxSelectPos, -TO_LENGTH(50.0f), &mat.mv[U]);

        // Carbox opening orientation
        // SetVec(&mat.mv[U], ZERO, ZERO, ONE);
        mat.m[UX] = -mat.m[LX];
        mat.m[UY] = ZERO;
        mat.m[UZ] = -mat.m[LZ];
        NormalizeVec(&mat.mv[U]);
        VecCrossVec(&mat.mv[R], &mat.mv[U], &mat.mv[L]);
        MatToQuat(&mat, &pCarSelectInfo->qCarBoxOpenQuat);

        // Car's drop matrix
        SwapVecs(&mat.mv[U], &mat.mv[L]);
        NegateVec(&mat.mv[L]);
        SwapVecs(&mat.mv[R], &mat.mv[L]);
        NegateVec(&mat.mv[L]);
        CopyMat(&mat, &pCarSelectInfo->matCarDropMatrix);

        // Carbox opening position
        // SetVec(&gCarBoxOpenPos,
        //  pCarSelectInfo->vCarBoxSelectPos.v[X] + MulScalar(TO_LENGTH(230.0f), mat.m[LX]),
        //  0.0f,//pCarSelectInfo->vCarBoxSelectPos.v[Y],
        //  pCarSelectInfo->vCarBoxSelectPos.v[Z] + MulScalar(TO_LENGTH(230.0f), mat.m[LZ]));
        QuatToMat(&g_CameraPositions[TITLESCREEN_CAMPOS_CAR_SELECTED].Quat, &mat);
        SetVec(&pCarSelectInfo->vCarBoxOpenPos,
               g_CameraPositions[TITLESCREEN_CAMPOS_CAR_SELECTED].vEye.v[X] +
                   MulScalar(TO_LENGTH(230.0f), mat.m[LX]),
               0.0f, // pCarSelectInfo->vCarBoxSelectPos.v[Y],
               g_CameraPositions[TITLESCREEN_CAMPOS_CAR_SELECTED].vEye.v[Z] +
                   MulScalar(TO_LENGTH(230.0f), mat.m[LZ]));
    }
    // Populate the display as soon as the frontend is loaded. The remembered
    // selection and paint have already been restored before scene creation.
    FrVector3 position = g_CarSelectInfo[0].vCarBoxOpenPos;
    position.v[X] += TO_LENGTH(20.0f);
    position.v[Y] -= TO_LENGTH(10.0f);
    CreateSelectionPreview(0, position);
}

void InterpCarBoxPos(FrVector3* pos, FrVector3* dest, FLOAT xScale, FLOAT yScale, FLOAT zScale) {
    FLOAT timeScale = TimeStep * 50;

    pos->v[X] += MulScalar3(xScale, timeScale, (dest->v[X] - pos->v[X]));
    pos->v[Y] += MulScalar3(yScale, timeScale, (dest->v[Y] - pos->v[Y]));
    pos->v[Z] += MulScalar3(zScale, timeScale, (dest->v[Z] - pos->v[Z]));
}

void InterpCarBoxQuat(QUATERNION* quat, QUATERNION* destQuat, FLOAT scale) {
    scale = ONE - scale;
    scale = MulScalar3(scale, TimeStep, 30);
    if (scale > ONE)
        scale = ONE;
    ScalarQuatPlusScalarQuat(ONE - scale, quat, scale, destQuat, quat);
}

////////////////////////////////////////////////////////////////
//
// Draw Car Box
//
////////////////////////////////////////////////////////////////
FrVector3 CarBoxFaceCorner[4] = {
    {-32.7f, -48.9f, -105.5f},
    {77.3f, -48.9f, -105.5f},
    {77.3f, 61.1f, -105.5f},
    {-32.7f, 61.1f, -105.5f},
};

// $MD added so that new cars can show their carboxes
#ifndef FREEVOLT_OFFLINE
void LoadExtraCarBoxTextures() {
    for (int i = 0; i < NCarTypes; i++) {
        GraphicsResource* pRes = NULL;

        // load
        if (CarInfo[i].TCarBoxFile[0] != NULL) {
            pRes = new GraphicsResource;
            pRes->Create(CarInfo[i].TCarBoxFile, 1, NULL);
            if (!pRes) {
                DumpMessage("Warning", "could not find carbox texture");
                delete pRes;
            } else {
                CarInfo[i].m_pCarBoxXBR = pRes;
            }
        }
    }
}

// $MD added so that new cars can show their carboxes
void FreeExtraCarBoxTextures() {
    for (int i = 0; i < NCarTypes; i++) {
        delete CarInfo[i].m_pCarBoxXBR;
        CarInfo[i].m_pCarBoxXBR = NULL;
    }
}

#else
void LoadExtraCarBoxTextures() {
    FrLoadCarBoxes();
}
void FreeExtraCarBoxTextures() {} // Retain stack faces for the lifetime of the frontend.
#endif
void DrawCarBoxFace(OBJECT* obj) {
    FLOAT xOff = 0, yOff = 171.f / 256.f;
    OBJECT_CARBOX_OBJ* box = (OBJECT_CARBOX_OBJ*)obj->Data;

    if (box->CarType == -1) {
        // set new tpage here
        // tpage offsets
        xOff = 0.0f / 256.0f;
        yOff = (256.0f - 85.0f) / 256.0f;

        // TPage
        box->FacePoly->Tpage = TPAGE_WORLD_START + 6;
    } else if (box->CarType <= CARID_AMW) {
        // tpage offsets
        xOff = 1.0f / 256.0f + (box->CarType % 3) * 85.0f / 256.0f;
        yOff = 1.0f / 256.0f + ((box->CarType % 9) / 3) * 85.0f / 256.0f;

        // TPage
        box->FacePoly->Tpage = (short)(TPAGE_FX1 + (box->CarType / 9));
    } else if (box->CarType == CARID_PANGA) {
        // tpage offsets
        xOff = 171.0f / 256.0f;
        yOff = 73.0f / 256.0f;

        // TPage
        box->FacePoly->Tpage = TPAGE_WORLD_START + 4;
    }

    // UVs
    box->FacePoly->tu0 = xOff + 84.0f / 256.0f;
    box->FacePoly->tv0 = yOff + 0.0f / 256.0f;
    box->FacePoly->tu1 = xOff + 84.0f / 256.0f;
    box->FacePoly->tv1 = yOff + 84.0f / 256.0f;
    box->FacePoly->tu2 = xOff + 0.0f / 256.0f;
    box->FacePoly->tv2 = yOff + 84.0f / 256.0f;
    box->FacePoly->tu3 = xOff + 0.0f / 256.0f;
    box->FacePoly->tv3 = yOff + 0.0f / 256.0f;
}

void DrawCarBox(OBJECT* obj) {
    OBJECT_CARBOX_OBJ* box = (OBJECT_CARBOX_OBJ*)obj->Data;

    if (box->CarType == 16)
        obj->body.Centre.Pos.v[0] = 0;

    // Update the car box (which is unique) with the state for the current player
    obj->body.Centre.WMatrix = box->WMatrix[gTitleScreenVars.iCurrentPlayer];
    obj->body.Centre.Pos = box->Pos[gTitleScreenVars.iCurrentPlayer];

    // Render the car box
    if ((box->CarType == -1) ||
        (box->CarType >= 0 && box->CarType < NCarTypes && fr_online::carSelectable(box->CarType))) {
        const int page = TPAGE_WORLD_START + 6;
        TEXINFO saved = TexInfo[page];
        long car = box->CarType == -1 ? gTitleScreenVars.pCurrentPlayer->iCarNum : box->CarType;
        if (!FrApplyCarBoxFace(car, box->FacePoly))
            DrawCarBoxFace(obj);
        RenderObjectModel(&obj->body.Centre.WMatrix, &obj->body.Centre.Pos, &LevelModel[box->BoxModel].Model,
                          obj->EnvRGB, obj->EnvOffsetX, obj->EnvOffsetY, obj->EnvScale, obj->renderflag,
                          FALSE);
        TexInfo[page] = saved;
    } else {
        RenderObjectModel(&obj->body.Centre.WMatrix, &obj->body.Centre.Pos,
                          &LevelModel[box->PlainBoxModel].Model, obj->EnvRGB, obj->EnvOffsetX,
                          obj->EnvOffsetY, obj->EnvScale, obj->renderflag, FALSE);
    }
}

////////////////////////////////////////////////////////////////
//
// Select Car Menu
//
////////////////////////////////////////////////////////////////
extern MENU Menu_CarSelect = {
    TEXT_SELECTCAR,
    MENU_DEFAULT,        // Menu type
    NULL,                // Create menu function
    HandleCarSelectMenu, // Input handler function
    DrawCarSelectMenu,   // Menu draw function
    MENU_CARSELECT_XPOS, // X coord
    MENU_CARSELECT_YPOS, // Y Coord
};

extern MENU Menu_CarSelected = {
    TEXT_SELECTCAR,
    MENU_DEFAULT,          // Menu type
    NULL,                  // Create menu function
    HandleCarSelectedMenu, // Input handler function
    DrawCarSelectedMenu,   // Menu draw function
};

static int NextRoomCar(int current, int direction) {
    if (!fr_online::contentUnlocked())
        return direction > 0 ? NextValidCarType(current) : PrevValidCarType(current);
    for (int step = 1; step <= NCarTypes; ++step) {
        int car = (current + direction * step + NCarTypes) % NCarTypes;
        if (fr_online::carSelectable(car) && fr_online::carAllowed(car) && FrSplitCarAllowed(car))
            return car;
    }
    return current;
}
static bool backdropSkinMode = false;
static long localSelector = FALSE;
long FrLocalCarSelectorActive() { return localSelector; }
long FrCarSelectorSkinMode() { return (FrBackdropRacing || FrSplitInput.active || FrFrontendUsesPanels()) && backdropSkinMode; }
BOOL HandleCarSelectMenu(FrMenuHeader* menuHeader, DWORD dwInput) {
    if ((FrBackdropRacing || FrSplitInput.active || FrFrontendUsesPanels()) && backdropSkinMode) {
        if (dwInput == MENU_INPUT_BACK) {
            backdropSkinMode = false;
            return TRUE;
        }
        return HandleCarSelectedMenu(menuHeader, dwInput);
    }
    switch (dwInput) {
        case MENU_INPUT_LEFT:
            if (g_CarSelectInfo[gTitleScreenVars.iCurrentPlayer].bCarChosen)
                break;
            // Set the car number for this player
            GameSettings.CarType = gTitleScreenVars.pCurrentPlayer->iCarNum =
                NextRoomCar(gTitleScreenVars.pCurrentPlayer->iCarNum, -1);
            return TRUE;

        case MENU_INPUT_RIGHT:
            if (g_CarSelectInfo[gTitleScreenVars.iCurrentPlayer].bCarChosen)
                break;
            // Set the car number for this player
            GameSettings.CarType = gTitleScreenVars.pCurrentPlayer->iCarNum =
                NextRoomCar(gTitleScreenVars.pCurrentPlayer->iCarNum, 1);
            return TRUE;

        case MENU_INPUT_BACK:
            FreeExtraCarBoxTextures();
            g_SelectCarStateEngine.Return(STATEENGINE_TERMINATED);
            return TRUE;

        case MENU_INPUT_SELECT:
            if (!fr_online::carAllowed(gTitleScreenVars.pCurrentPlayer->iCarNum))
                return TRUE;
            if ((FrBackdropRacing || FrSplitInput.active || FrFrontendUsesPanels())) {
                backdropSkinMode = true;
                return TRUE;
            }
            g_CarSelectInfo[gTitleScreenVars.iCurrentPlayer].bCarChosen = TRUE;

            // Advance to the Car Selected menu
            FrResetCarPreview();
            menuHeader->SetNextMenu(&Menu_CarSelected);
            g_pTitleScreenCamera->SetNewPos(TITLESCREEN_CAMPOS_CAR_SELECTED);
            return TRUE;
    }

    return FALSE;
}

static bool CarSkinPreviewReady() {
    const int index = gTitleScreenVars.iCurrentPlayer;
    const auto& selection = g_CarSelectInfo[index];
    // The dialog preview does not need the frontend's box-opening animation.
    if ((FrBackdropRacing || FrSplitInput.active || FrFrontendUsesPanels()))
        return true;
    return selection.pCarSelectPlayer && selection.pCarBoxObject &&
           selection.pCarBoxObject->State[index] == CARBOX_OPEN;
}

static VOID DrawCarSelectedMenu(FrMenuHeader* menuHeader, MENU*) {
    if (!CarSkinPreviewReady())
        return;
    const long car = gTitleScreenVars.pCurrentPlayer->iCarNum;
    const float slideY = (FrBackdropRacing || FrSplitInput.active || FrFrontendUsesPanels()) ? menuHeader->m_YPos - Menu_CarSelected.YPos : 0;
    if ((FrBackdropRacing || FrSplitInput.active || FrFrontendUsesPanels()))
        FrDrawCarPreview(car, slideY, menuHeader->m_State == MENU_STATE_PROCESSING);
    swprintf(MenuBuffer, L"Skin %d/%d: %S", FrSelectedCarSkin(car) + 1, FrCarSkinCount(car),
             FrCarSkinName(car));
    g_pFont->DrawText(320, 390 + slideY, MENU_COLOR_OPAQUE | MENU_COLOR_YELLOW, MenuBuffer, MENU_FONT_CENTER_X);
}

BOOL HandleCarSelectedMenu(FrMenuHeader* menuHeader, DWORD dwInput) {
    // Back also cancels the opening animation; do not wait for the preview.
    if (dwInput == MENU_INPUT_BACK) {
        const int index = gTitleScreenVars.iCurrentPlayer;
        auto& selection = g_CarSelectInfo[index];
        selection.bCarChosen = FALSE;
        // Keep the displayed car until the next box covers it and replaces it.
        if (selection.pCarBoxObject) {
            selection.pCarBoxObject->State[index] = CARBOX_SELECTED;
            selection.pCarBoxObject->Timer[index] = ZERO;
            selection.pCarBoxObject->AtHome[index] = FALSE;
        }
        menuHeader->SetNextMenu(&Menu_CarSelect);
        g_pTitleScreenCamera->SetNewPos(TITLESCREEN_CAMPOS_CAR_SELECT);
        return TRUE;
    }
    if (!CarSkinPreviewReady())
        return FALSE;
    switch (dwInput) {
        case MENU_INPUT_LEFT:
        case MENU_INPUT_RIGHT:
            FrCycleCarSkin(gTitleScreenVars.pCurrentPlayer->iCarNum, dwInput == MENU_INPUT_LEFT ? -1 : 1);
            return TRUE;

        case MENU_INPUT_SELECT:
            if (!fr_online::carAllowed(gTitleScreenVars.pCurrentPlayer->iCarNum))
                return TRUE;
            // Move the car box back to the stack
            for (DWORD i = 0; i < 4; i++) {
                if (g_CarSelectInfo[i].pCarBoxObject)
                    g_CarSelectInfo[i].pCarBoxObject->State[i] = CARBOX_STACKED;
            }

            // Return from the Car Select state engine
            FreeExtraCarBoxTextures();
            g_SelectCarStateEngine.Return(STATEENGINE_COMPLETED);

            return TRUE;
    }

    return FALSE;
}

/////////////////////////////////////////////////////////////////////
//
// Draw Car Name
//
/////////////////////////////////////////////////////////////////////
#define MIN_CAR_TOPEND MPH2OGU_SPEED * 26.0f
#define MAX_CAR_TOPEND MPH2OGU_SPEED * 42.0f
#define MIN_CAR_WEIGHT 0.6f
#define MAX_CAR_WEIGHT 3.0f
#define MIN_CAR_ACC TO_TIME(4.0f)
#define MAX_CAR_ACC TO_TIME(12.0f)
#define MIN_CAR_HANDLING 0.0f
#define MAX_CAR_HANDLING 100.0f

void DrawCarSelectMenu(FrMenuHeader* menuHeader, MENU* menu) {
    FLOAT xPos1, xPos2, yPos;
    FLOAT fTextWidth;

    long carID = gTitleScreenVars.pCurrentPlayer->iCarNum;
    static FLOAT speed[4] = {MIN_CAR_TOPEND, MIN_CAR_TOPEND, MIN_CAR_TOPEND, MIN_CAR_TOPEND};
    static FLOAT acc[4] = {MAX_CAR_ACC, MAX_CAR_ACC, MAX_CAR_ACC, MAX_CAR_ACC};
    static FLOAT weight[4] = {MIN_CAR_WEIGHT, MIN_CAR_WEIGHT, MIN_CAR_WEIGHT, MIN_CAR_WEIGHT};
    static FLOAT handling[4] = {ZERO, ZERO, ZERO, ZERO};

    FLOAT fMaxItemWidth = CalcMaxStringWidth(6, &gTitleScreen_Text[TEXT_CAR_CLASS]);

    FLOAT fMaxDataWidth = 100.0f;
    FLOAT fMaxDataWidth1 = CalcMaxStringWidth(3, &gTitleScreen_Text[TEXT_CAR_CLASS_ELECTRIC]);
    FLOAT fMaxDataWidth2 = CalcMaxStringWidth(5, &gTitleScreen_Text[TEXT_CAR_RATING_ROOKIE]);
    FLOAT fMaxDataWidth3 = CalcMaxStringWidth(3, &gTitleScreen_Text[TEXT_CAR_TRANS_4WD]);
    if (fMaxDataWidth1 > fMaxDataWidth)
        fMaxDataWidth = fMaxDataWidth1;
    if (fMaxDataWidth2 > fMaxDataWidth)
        fMaxDataWidth = fMaxDataWidth2;
    if (fMaxDataWidth3 > fMaxDataWidth)
        fMaxDataWidth = fMaxDataWidth3;

    FLOAT fMaxWidth = fMaxItemWidth + 20 + fMaxDataWidth;
    for (int i = 0; !(FrBackdropRacing || FrSplitInput.active || FrFrontendUsesPanels()) && i < NCarTypes; i++) {
        swprintf(MenuBuffer, L"%S %s", CarInfo[i].Name, TEXT_TABLE(TEXT_CHEAT_SUFFIX));
        fMaxWidth = Max(fMaxWidth, g_pFont->GetTextWidth(MenuBuffer));
    }

    xPos1 = menuHeader->m_XPos;
    yPos = menuHeader->m_YPos;
    const FLOAT panelHeight = MENU_TEXT_HEIGHT * 8 + MENU_TEXT_VSKIP * 7 + MENU_TOP_PAD + MENU_BOTTOM_PAD;
    const FLOAT slideX = (FrBackdropRacing || FrSplitInput.active || FrFrontendUsesPanels()) ? menuHeader->m_XPos - Menu_CarSelect.XPos : 0;
    if ((FrBackdropRacing || FrSplitInput.active || FrFrontendUsesPanels())) {
        fMaxWidth = 236;
        xPos1 = 24 + MENU_LEFT_PAD + slideX;
        yPos = 90 + (210 - panelHeight) * .5f + MENU_TOP_PAD;
    }

    if (!localSelector) DrawNewSpruBox(gMenuWidthScale * (xPos1 - MENU_LEFT_PAD),
                   gMenuHeightScale * ((FrBackdropRacing || FrSplitInput.active || FrFrontendUsesPanels()) ? 90 : yPos - MENU_TOP_PAD),
                   gMenuWidthScale * (fMaxWidth + MENU_LEFT_PAD + MENU_RIGHT_PAD),
                   gMenuHeightScale * ((FrBackdropRacing || FrSplitInput.active || FrFrontendUsesPanels()) ? 210 : panelHeight));

    if ((FrBackdropRacing || FrSplitInput.active || FrFrontendUsesPanels())) {
        const bool interactive = menuHeader->m_State == MENU_STATE_PROCESSING;
        if (localSelector)
            FrDrawCarPreviewPanel(carID, 301 - slideX, 55, 330, 280, interactive);
        else
            FrDrawCarPreviewPanel(carID, 316 - slideX, 90, 300, 210, interactive);
        std::vector<long> cars;
        long next = carID;
        do {
            cars.push_back(next);
            next = NextRoomCar(next, 1);
        } while (next != carID && cars.size() < size_t(NCarTypes));
        long confirmed = FALSE;
        const long clicked = FrDrawCarCarousel(cars.data(), int(cars.size()), carID,
                                               325 - slideX, interactive, backdropSkinMode, confirmed);
        if (clicked == -2 || clicked == -3)
            FrCycleCarSkin(carID, clicked == -2 ? 1 : -1);
        if (clicked >= 0) {
            backdropSkinMode = confirmed;
            GameSettings.CarType = gTitleScreenVars.pCurrentPlayer->iCarNum = clicked;
        }
        BeginTextState();
        const FLOAT skinTextY = (300.f + 325.f) * .5f - slideX;
        const DWORD skinTextAlignment = MENU_FONT_CENTER_X | MENU_FONT_CENTER_Y;
        if (backdropSkinMode) {
            swprintf(MenuBuffer, L"Skin %d/%d: %S", FrSelectedCarSkin(carID) + 1,
                     FrCarSkinCount(carID), FrCarSkinName(carID));
            g_pFont->DrawText(320, skinTextY, MENU_COLOR_OPAQUE | MENU_COLOR_YELLOW, MenuBuffer, skinTextAlignment, 230);
            g_pFont->DrawText(188, skinTextY, MENU_COLOR_OPAQUE | MENU_COLOR_YELLOW, L"<", skinTextAlignment);
            g_pFont->DrawText(452, skinTextY, MENU_COLOR_OPAQUE | MENU_COLOR_YELLOW, L">", skinTextAlignment);
        } else if (!localSelector) {
            g_pFont->DrawText(320, skinTextY, MENU_COLOR_OPAQUE | MENU_COLOR_WHITE,
                             L"Select vehicle to choose skin", skinTextAlignment);
        }
    }

    xPos2 = xPos1 + 20 + fMaxItemWidth;

    BeginTextState();

    // Local panels keep the car name prominent above the model and statistics.
    const float nameScaleX = g_pFont->m_fXScaleFactor, nameScaleY = g_pFont->m_fYScaleFactor;
    if (localSelector) g_pFont->SetScaleFactors(nameScaleX * 1.4f, nameScaleY * 1.4f);
    // Car Name
    swprintf(MenuBuffer, L"%S", CarInfo[carID].Name, 200);
    if (localSelector) DrawMenuText(xPos1, yPos, MENU_TEXT_RGB_CHOICE, MenuBuffer, 540);
    else DrawMenuText(xPos1, yPos, MENU_TEXT_RGB_CHOICE, MenuBuffer);

    if (CarInfo[carID].Modified || CarInfo[carID].Moved || ModifiedCarInfo) {
        fTextWidth = g_pFont->GetTextWidth(MenuBuffer);
        DrawMenuText(xPos1 + 20 + fTextWidth, yPos, MENU_TEXT_RGB_LOLITE, TEXT_TABLE(TEXT_CHEAT_SUFFIX), 200);
    }
    g_pFont->SetScaleFactors(nameScaleX, nameScaleY);
    yPos += MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP;

    // Car Class
    yPos += MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP;
    DrawMenuText(xPos1, yPos, MENU_TEXT_RGB_NORMAL, TEXT_TABLE(TEXT_CAR_CLASS));
    DrawMenuText(xPos2, yPos, MENU_TEXT_RGB_NORMAL,
                 TEXT_TABLE(TEXT_CAR_CLASS_ELECTRIC + CarInfo[carID].Class));

    // Transmission
    yPos += MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP;
    DrawMenuText(xPos1, yPos, MENU_TEXT_RGB_NORMAL, TEXT_TABLE(TEXT_CAR_TRANS));
    DrawMenuText(xPos2, yPos, MENU_TEXT_RGB_NORMAL, TEXT_TABLE(TEXT_CAR_TRANS_4WD + CarInfo[carID].Trans));

    // Car Rating
    yPos += MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP;
    DrawMenuText(xPos1, yPos, MENU_TEXT_RGB_NORMAL, TEXT_TABLE(TEXT_CAR_RATING));
    DrawMenuText(xPos2, yPos, MENU_TEXT_RGB_NORMAL,
                 TEXT_TABLE(TEXT_CAR_RATING_ROOKIE + CarInfo[carID].Rating));

    // TopSpeed
    yPos += MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP;
    DrawMenuText(xPos1, yPos, MENU_TEXT_RGB_NORMAL, TEXT_TABLE(TEXT_CAR_SPEED), 200);

    // $MD: these checks prevent new cars from showing acc, weight, and top speed bars
    // $MD: removed the carID checks and fixed some paramters.txt files so that
    //      all cars can show car paramters
    if (FrCarOptionsFor(carID).statistics) {
        speed[gTitleScreenVars.iCurrentPlayer] +=
            (CarInfo[carID].TopEnd - speed[gTitleScreenVars.iCurrentPlayer]) / 10;
        DrawScale(100 * (speed[gTitleScreenVars.iCurrentPlayer] - MIN_CAR_TOPEND) /
                      (MAX_CAR_TOPEND - MIN_CAR_TOPEND),
                  xPos2, yPos + 3, 100, MENU_TEXT_HEIGHT);
        BeginTextState();
    } else {
        DrawMenuText(xPos2, yPos, MENU_TEXT_RGB_NORMAL, TEXT_TABLE(TEXT_CAR_QUESTIONMARKS), 200);
    }

    // Acc
    yPos += MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP;
    DrawMenuText(xPos1, yPos, MENU_TEXT_RGB_NORMAL, TEXT_TABLE(TEXT_CAR_ACCEL), 200);
    if (FrCarOptionsFor(carID).statistics) {
        acc[gTitleScreenVars.iCurrentPlayer] +=
            (CarInfo[carID].Acc - acc[gTitleScreenVars.iCurrentPlayer]) / 10;
        DrawScale(100 * (MAX_CAR_ACC - acc[gTitleScreenVars.iCurrentPlayer]) / (MAX_CAR_ACC - MIN_CAR_ACC),
                  xPos2, yPos + 3, 100, MENU_TEXT_HEIGHT);
        BeginTextState();
    } else {
        DrawMenuText(xPos2, yPos, MENU_TEXT_RGB_NORMAL, TEXT_TABLE(TEXT_CAR_QUESTIONMARKS), 200);
    }

    // Weight
    yPos += MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP;
    DrawMenuText(xPos1, yPos, MENU_TEXT_RGB_NORMAL, TEXT_TABLE(TEXT_CAR_WEIGHT), 200);
    if (FrCarOptionsFor(carID).statistics) {
        weight[gTitleScreenVars.iCurrentPlayer] +=
            (CarInfo[carID].Weight - weight[gTitleScreenVars.iCurrentPlayer]) / 10;
        DrawScale(100 * (weight[gTitleScreenVars.iCurrentPlayer] - MIN_CAR_WEIGHT) /
                      (MAX_CAR_WEIGHT - MIN_CAR_WEIGHT),
                  xPos2, yPos + 3, 100, MENU_TEXT_HEIGHT);
        BeginTextState();
    } else {
        DrawMenuText(xPos2, yPos, MENU_TEXT_RGB_NORMAL, TEXT_TABLE(TEXT_CAR_QUESTIONMARKS), 200);
    }

    // Handling
    //  yPos += MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP;
    //  DrawMenuText( xPos1, yPos, MENU_TEXT_RGB_NORMAL, L"Handling ", 200 );
    /*
    if( carID <= CARID_AMW )
    {
        handling += (CarInfo[carID].Handling - handling)/10;
        DrawScale(handling, xPos + 8 * MENU_TEXT_WIDTH, yPos, 100, MENU_TEXT_HEIGHT);
        BeginTextState();
    }
    else
    {
        DrawMenuText( xPos2, yPos, MENU_TEXT_RGB_NORMAL, TEXT_TABLE(TEXT_CAR_QUESTIONMARKS), 200 );
    }
    */
    //  DrawMenuText( xPos2, yPos, MENU_TEXT_RGB_NORMAL, L"Guess!!", 200 );

    // host started?
    //$WARNING: this code assumes 'bGameStarted' has already been cleared (b/c
    /// assumes this UI screen will only be called *after* client has joined
    /// session, and 'bGameStarted' gets cleared by the UI code when you start
    /// to join a session.  Ugly, ugly...)
#ifndef FREEVOLT_OFFLINE
    if (IsMultiPlayer()) {
        GetRemoteMessages();
        if (bGameStarted) {
            // SetRaceData(menuHeader, menu, menuItem);
            g_bTitleScreenRunGame = TRUE;
        }
    }
#endif
}

// Reuse the complete racing-backdrop selector inside a local player's viewport.
void FrDrawLocalCarSelector(FrMenuHeader* header, int player, int skin, long skinMode) {
    const auto oldX = header->m_XPos, oldY = header->m_YPos;
    const auto oldState = header->m_State;
    const auto oldSkinMode = backdropSkinMode;
    const long car = gTitleScreenVars.PlayerData[player].iCarNum;
    // Each split screen player shows their own skin. Swap the selection quietly:
    // reapplying it to the frontend cars reloads their texture from disk on
    // every frame, which tanks the frame rate.
    const int oldSkin = FrSelectedCarSkin(car);
    FrSetSelectedCarSkin(car, skin);
    header->m_XPos = Menu_CarSelect.XPos; header->m_YPos = Menu_CarSelect.YPos;
    header->m_State = static_cast<MENU_STATE>(-1);
    backdropSkinMode = skinMode;
    FrSwapLocalCarPreview(player);
    FrRotateLocalCarPreview(player);
    localSelector = TRUE;
    DrawCarSelectMenu(header, &Menu_CarSelect);
    localSelector = FALSE;
    FrSwapLocalCarPreview(player);
    FrSetSelectedCarSkin(car, oldSkin);
    backdropSkinMode = oldSkinMode;
    header->m_XPos = oldX; header->m_YPos = oldY; header->m_State = oldState;
}

CSelectCarStateEngine g_SelectCarStateEngine;

//-----------------------------------------------------------------------------
// Name: Process()
// Desc: Main control function for the state engine
//-----------------------------------------------------------------------------
HRESULT CSelectCarStateEngine::Process() {
    enum {
        SELECTCAR_STATE_BEGIN = STATEENGINE_STATE_BEGIN,
        SELECTCAR_STATE_MAINLOOP,
    };

    switch (m_State) {
        case SELECTCAR_STATE_BEGIN:
            FrResetCarPreview();
            backdropSkinMode = false;
            Menu_CarSelect.dwFlags = (FrBackdropRacing || FrSplitInput.active || FrFrontendUsesPanels()) ? MENU_ENTER_LEFT | MENU_EXIT_LEFT | MENU_NOBOX : MENU_DEFAULT;
            // Give the menu mover enough travel to take both custom panels offscreen.
            Menu_CarSelect.fWidth = (FrBackdropRacing || FrSplitInput.active || FrFrontendUsesPanels()) ? 640.f : 0.f;
            Menu_CarSelect.fHeight = (FrBackdropRacing || FrSplitInput.active || FrFrontendUsesPanels()) ? 1.f : 0.f;
            Menu_CarSelected.dwFlags = (FrBackdropRacing || FrSplitInput.active || FrFrontendUsesPanels()) ? MENU_ENTER_BOTTOM | MENU_EXIT_BOTTOM : MENU_DEFAULT;

            // $MD: added
            LoadExtraCarBoxTextures();

            // The preview belongs to the frontend scene, not this menu visit.
            // CARBOX_OPENING replaces it only when the new box has arrived.

            if (GameSettings.RandomCars) {
                // User can't pick cars. Skip ahead.
                Return(STATEENGINE_COMPLETED);
                break;
            }

            g_CarSelectInfo[gTitleScreenVars.iCurrentPlayer].bCarChosen = FALSE;

            // re-call car select func if 'AllCars' true
            // if( AllCars || AllowUFO )
            //    SetAllCarSelect();

            GameSettings.CarType = gTitleScreenVars.pCurrentPlayer->iCarNum;
            if (!fr_online::carSelectable(GameSettings.CarType))
                GameSettings.CarType = gTitleScreenVars.pCurrentPlayer->iCarNum = 0;

            if (!fr_online::carAllowed(GameSettings.CarType) || !FrCarMatchesRaceKind(GameSettings.CarType))
                GameSettings.CarType = gTitleScreenVars.pCurrentPlayer->iCarNum =
                    NextRoomCar(GameSettings.CarType, 1);
            // Set the car select menu and camera position
            g_pMenuHeader->SetNextMenu(&Menu_CarSelect);
            g_pTitleScreenCamera->SetNewPos(TITLESCREEN_CAMPOS_CAR_SELECT);

            m_State = SELECTCAR_STATE_MAINLOOP;
            break;

        case SELECTCAR_STATE_MAINLOOP:
            if (fr_online::active() && !fr_online::carAllowed(gTitleScreenVars.pCurrentPlayer->iCarNum)) {
                const int car = NextRoomCar(gTitleScreenVars.pCurrentPlayer->iCarNum, 1);
                if (fr_online::carAllowed(car)) {
                    GameSettings.CarType = gTitleScreenVars.pCurrentPlayer->iCarNum = car;
                    g_CarSelectInfo[gTitleScreenVars.iCurrentPlayer].bCarChosen = FALSE;
                    g_pMenuHeader->SetNextMenu(&Menu_CarSelect);
                    g_pTitleScreenCamera->SetNewPos(TITLESCREEN_CAMPOS_CAR_SELECT);
                }
            }
            break;
    }

    // Handle the menus
    g_pMenuHeader->HandleMenus();

    return S_FALSE;
}
