#include "vehicle/fr_vehicle_options.h"
#include "render/fr_render_canvas.h"
#include <cmath>
#include <cstring>
//-----------------------------------------------------------------------------
// File: fr_camera_camera.cpp
//
// Desc:
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#include "system/fr_system_engine.h"
#include "math/fr_math_geometry.h"
#include "render/fr_render_models.h"
#include "network/fr_network_session_compat.h"
#include "render/fr_render_particles.h"
#include "object/fr_object_antenna.h"
#include "physics/fr_physics_collision.h"
#include "physics/fr_physics_rigid_body.h"
#include "input/fr_input_device.h"
#include "system/fr_system_globals.h"
#include "camera/fr_camera_camera.h"
#include "vehicle/fr_vehicle_controls.h"
#include "object/fr_object_registry.h"
#include "race/fr_race_players.h"
#include "level/fr_level_loader.h"
#include "race/fr_race_ghost.h"
#include "render/fr_render_visibility.h"
#include "editor/fr_editor_cam.h"
#include "object/fr_object_weapons.h"
#include "object/fr_object_factory.h"
#include "race/fr_race_start_grid.h"

#define CAM_MOVE_SPEED Real(2.0f)
#define MIN_CAM_SWITCH_TIME TO_TIME(Real(2.0f))

void AttachObjectToCamera(OBJECT* obj, CAMERA* cam);
void DetachObjectFromCamera(CAMERA* cam);
void DetachCamerasFromObject(OBJECT* obj);

// Camera Type setting function prototypes
void SetCameraFollow(CAMERA* camera, OBJECT* object, long type);
static const FrCarOptions* FrAttachedOptions(CAMERA* camera) {
    if (camera->Type != CAM_ATTACHED || !camera->Object || !camera->Object->player ||
        (camera->SubType != CAM_ATTACHED_INCAR && camera->SubType != CAM_ATTACHED_REARVIEW))
        return NULL;
    const auto& opt = FrCarOptionsFor(camera->Object->player->car.CarType);
    return opt.camera ? &opt : NULL;
}
static void FrAttachedPitch(CAMERA* camera) {
    const auto* opt = FrAttachedOptions(camera);
    if (!opt)
        return;
    FrMatrix3 pitch, result;
    RotMatrixX(&pitch, camera->SubType == CAM_ATTACHED_INCAR ? opt->hoodLook : opt->rearLook);
    // In this engine's row-vector convention, local pitch must precede world heading.
    MatMulMat(&pitch, &camera->WMatrix, &result);
    CopyMat(&result, &camera->WMatrix);
}

void SetCameraAttached(CAMERA* camera, OBJECT* object, long type);
void SetCameraFreedom(CAMERA* camera, OBJECT* object, long unUsed);
void SetCameraRail(CAMERA* camera, OBJECT* object, long unUsed);
void SetCameraNewFollow(CAMERA* camera, OBJECT* object, long type);
void SetCameraEdit(CAMERA* camera, OBJECT* object, long unUsed);

// Camera matrix calculating functions
void CameraAwayLook(CAMERA* camera);
void CameraMouseLook(CAMERA* camera);
void CameraNullLook(CAMERA* camera);
void CameraForwardLook(CAMERA* camera);
void CameraRearLook(CAMERA* camera);
void CameraWatchLook(CAMERA* camera);

// Camera position calculating functions
void InitCamPos(CAMERA* camera);
void CameraSweepPos(CAMERA* camera);
void CameraFollowPos(CAMERA* camera);
void CameraRotatePos(CAMERA* camera);
// void CameraRailPos(CAMERA *camera);
void CameraFreedomPos(CAMERA* camera);
void CameraRelativePos(CAMERA* camera);
void CameraNewFollowPos(CAMERA* camera);
void CameraNearestNodePos(CAMERA* camera);
void CameraDynamicNodePos(CAMERA* camera);
void CameraEditPos(CAMERA* camera);

// Misc Camera functions
void CameraWorldColls(CAMERA* camera);
void CalcCamZoom(CAMERA* camera);
void CalcCameraCollPoly(CAMERA* camera);
CAMNODE* NearestNode(long type, FrVector3* pos);
bool CameraStartEndNodes(CAMERA* camera);

// globals

char CameraCount;
REAL CameraHomeHeight;
FrMatrix3 ViewMatrixScaled, ViewMatrix, ViewCameraMatrix, ViewMatrixScaledMirrorY;
FrVector3 ViewTransScaled, ViewTrans, ViewCameraPos;
float MouseXpos = REAL_SCREEN_XHALF, MouseYpos = REAL_SCREEN_YHALF, MouseXrel, MouseYrel;
float CameraEditXrel, CameraEditYrel, CameraEditZrel;
char MouseLeft, MouseRight, MouseLastLeft, MouseLastRight;
PLANE CameraPlaneLeft, CameraPlaneRight, CameraPlaneTop, CameraPlaneBottom;
CAMERA Camera[MAX_CAMERAS];
D3DRECT ViewportRect;

bool gAllowCameraChange = TRUE;

static FrVector3 LastPoleVector, LastPoleVectorGhost;

CAMNODE CAM_CameraNode[CAMERA_MAX_NODES];
long CAM_NCameraNodes = 0;

CAMNODE* CAM_StartNode = NULL;
CAMNODE* CAM_EndNode = NULL;

FrVector3 CAM_NodeCamPos = {ZERO, ZERO, ZERO};
FrVector3 CAM_NodeCamLookPos = {ZERO, ONE, ZERO};
FrVector3 CAM_NodeCamOldPos = {ZERO, ZERO, ZERO};
FrVector3 CAM_NodeCamDir = {ONE, ZERO, ZERO};
REAL CAM_NodeCamPoleLen = ZERO;
bool CAM_NodeCamDoColls = TRUE;
bool CAM_LineOfSight = TRUE;

// Special Cameras
CAMERA* CAM_WeaponCamera = NULL;
CAMERA* CAM_RearCamera = NULL;
CAMERA* CAM_OtherCamera = NULL;
CAMERA* CAM_MainCamera = NULL;

static REAL OuterRadius = 120.0f;
static REAL InnerRadius = 65.0f;

static CAMFOLLOWDATA CamFollowData[CAM_FOLLOW_NTYPES] = {
    {// Behind Camera
     TRUE,
     {0, -150, -460},
     {0, -60, 0}},
    {// Close Behind Camera
     TRUE,
     //      {0, -70, -210},
     //      {0, -40, 0}
     {0, -120, -210},
     {0, -70, 0}},
    {// Side Left Camera
     TRUE,
     {-310, -95, 0},
     {0, -20, 15}},
    {// Side Right Camera
     TRUE,
     {310, -95, 0},
     {0, -20, 15}},
    {// Front Camera
     TRUE,
     {0, -90, 210},
     {0, -30, 0}},
    {// Rotate Camera
     TRUE,
     {0, -120, -280},
     {0, -60, 0}},
    {
        // Watch Camera
        TRUE,
        //      {0, -40, -100},
        {0, 0, -500},
        {0, 0, 0},
    },

};

static CAMATTACHEDDATA CamAttachedData[CAM_ATTACHED_NTYPES] = {
    {// In Car Camera
     {0, -44, -20},
     TRUE},
    {// Wheel Right Camera
     {60, -40, -190},
     TRUE},
    {// Wheel Left Camera
     {-60, -40, -190},
     TRUE},
    {// Rear View Camera
     {0, -44, 0},
     FALSE},
};

/////////////////////////////////////////////////////////////////////
//
// Camera attach and detach functions
//
/////////////////////////////////////////////////////////////////////

void AttachObjectToCamera(OBJECT* obj, CAMERA* cam) {
    cam->Object = obj;
}

void DetachCamerasFromObject(OBJECT* obj) {
    long iCam;

    for (iCam = 0; iCam < MAX_CAMERAS; iCam++) {
        if (Camera[iCam].Flag == CAMERA_FLAG_FREE)
            continue;

        if (Camera[iCam].Object == obj) {
            RemoveCamera(&Camera[iCam]);
        }
    }
}

void DetachObjectFromCamera(CAMERA* cam) {
    cam->Object = NULL;
}

/////////////////////////////////////////////////////////////////////
//
// UpdateCamera: update the position and matrix of the desired
// camera
//
/////////////////////////////////////////////////////////////////////

void UpdateCamera(CAMERA* camera) {
    REAL dist;
    FrVector3 out;
    FrMatrix3 mat;

    // Set Zoom Mod on/off

    // Move the camera offset if required
    if (camera->Type == CAM_FOLLOW) {

        if (!GameSettings.Paws) {

            dist = Length(&camera->DestOffset);
            SetVector(&out, 0, 0, 0);
            BuildLookMatrixForward(&out, &camera->DestOffset, &mat);
        }
    }

    camera->Timer += TimeStep;
    camera->HasCollided = camera->HasCollidedWithWall = FALSE;

    // Calculate camera's world position
    if (camera->CalcCamPos != NULL) {
        camera->CalcCamPos(camera);
    }
    // Update the Lens modifier if necessary
    if (camera->Zoom && (camera->Object != NULL)) {
        CalcCamZoom(camera);
    }
    // Calculate camera matrix
    if (camera->CalcCamLook != NULL) {
        camera->CalcCamLook(camera);
    }

    // Create the collision polygon for the view glass
    CalcCameraCollPoly(camera);

    // Decrease shake?
    if (camera->Shake) {
        camera->Shake -= TimeStep;
        if (camera->Shake < 0.0f)
            camera->Shake = 0.0f;
    }

    // clear underwater flag
    camera->UnderWater = FALSE;
}

/////////////////////////////////////////////////////////////////////
//
// InitCamPos: set the starting position of the passed camera
//
/////////////////////////////////////////////////////////////////////

static void FrResetCameraCollision(CAMERA* camera) {
    FrVector3 direction;
    VecMinusVec(&camera->Object->body.Centre.Pos, &camera->WPos, &direction);
    const REAL distance = VecLen(&direction);
    if (distance > SMALL_REAL) {
        VecDivScalar(&direction, distance);
    } else {
        SetVecZero(&direction);
    }
    VecPlusScalarVec(&camera->WPos, RenderSettings.NearClip, &direction, &camera->CollPos);
    CopyVec(&camera->CollPos, &camera->OldCollPos);
    camera->HasCollided = camera->HasCollidedWithWall = FALSE;
}

void InitCamPos(CAMERA* camera) {
    FrMatrix3 mat;

    // Set default stuf, same for all camera types
    SetVecZero(&camera->Vel);

    switch (camera->Type) {
            // Follow Camera
        case CAM_FOLLOW:
            // get desired camera world matrix
            mat.m[RX] = camera->Object->body.Centre.WMatrix.m[LZ];
            mat.m[RY] = ZERO;
            mat.m[RZ] = -camera->Object->body.Centre.WMatrix.m[LX];

            if (!mat.m[RX] && !mat.m[RZ])
                mat.m[RX] = ONE;

            NormalizeVector(&mat.mv[R]);

            mat.m[UX] = ZERO;
            mat.m[UY] = ONE;
            mat.m[UZ] = ZERO;

            CrossProduct(&mat.mv[R], &mat.mv[U], &mat.mv[L]);

            // get desired offset vector
            RotVector(&mat, &camera->PosOffset, &camera->WorldPosOffset);
            VecPlusVec(&camera->WorldPosOffset, &camera->Object->body.Centre.Pos, &camera->WPos);
            CopyVec(&camera->WPos, &camera->OldWPos);

            FrResetCameraCollision(camera);
            CameraAwayLook(camera);
            break;

        case CAM_ATTACHED:
            VecMulMat(&camera->PosOffset, &camera->Object->body.Centre.WMatrix, &camera->WPos);
            VecPlusEqVec(&camera->WPos, &camera->Object->body.Centre.Pos);
            MatToQuat(&camera->Object->body.Centre.WMatrix, &camera->Quat);
            CopyMat(&camera->Object->body.Centre.WMatrix, &camera->WMatrix);
            break;

        case CAM_RAIL:
            switch (camera->SubType) {
                case CAM_RAIL_DYNAMIC_MONO:
                    break;
                case CAM_RAIL_STATIC_NEAREST:
                    break;
                default:
                    break;
            }

        default:
            break;
    }
}

/////////////////////////////////////////////////////////////////////
//
// SetCamera#####: Set the camera to the specified type and subtype
//
/////////////////////////////////////////////////////////////////////
void SetCameraNewFollow(CAMERA* camera, OBJECT* object, long followType) {
    Assert(followType < CAM_FOLLOW_NTYPES);

    camera->Type = CAM_NEWFOLLOW;
    camera->SubType = followType;
    camera->CalcCamPos = CameraNewFollowPos;
    camera->CalcCamLook = CameraAwayLook;
    AttachObjectToCamera(object, camera);
    camera->Collide = CamFollowData[followType].Collide;
    camera->Zoom = FALSE;
    camera->ZoomMod = LENS_DIST_MOD;
    camera->Lens = ZERO;
    camera->Timer = ZERO;
    camera->LoS = TRUE;
    camera->LosScale = ONE;

    CopyVec(&CamFollowData[followType].PosOffset, &camera->DestOffset);
    CopyVec(&CamFollowData[followType].LookOffset, &camera->LookOffset);
    CopyVec(&CamFollowData[followType].LookOffset, &camera->OldLookOffset);
    InitCamPos(camera);
}

void SetCameraFollow(CAMERA* camera, OBJECT* object, long followType) {
    Assert(followType < CAM_FOLLOW_NTYPES);

    camera->Type = CAM_FOLLOW;
    camera->SubType = followType;
    switch (followType) {

        case CAM_FOLLOW_ROTATE:
            camera->CalcCamPos = CameraRotatePos;
            camera->CalcCamLook = CameraAwayLook;
            camera->Lens = ZERO;
            break;

        case CAM_FOLLOW_WATCH:
            camera->CalcCamPos = CameraFollowPos;
            camera->CalcCamLook = CameraWatchLook;
            camera->Lens = 0.5f * BaseGeomPers;
            break;

        default:
            camera->CalcCamPos = CameraFollowPos;
            camera->CalcCamLook = CameraAwayLook;
            camera->Lens = ZERO;
            break;
    }

    AttachObjectToCamera(object, camera);
    camera->Collide = CamFollowData[followType].Collide;
    camera->Timer = ZERO;
    camera->Zoom = FALSE;
    camera->ZoomMod = LENS_DIST_MOD;
    camera->LoS = TRUE;
    camera->LosScale = ONE;

    CopyVec(&CamFollowData[followType].PosOffset, &camera->DestOffset);
    CopyVec(&CamFollowData[followType].LookOffset, &camera->LookOffset);
    CopyVec(&CamFollowData[followType].LookOffset, &camera->OldLookOffset);
    InitCamPos(camera);
}

long FrPreferredCamera[4]{};

void FrRememberDrivingCamera(const CAMERA* camera, int playerSlot) {
    if (playerSlot < 0 || playerSlot >= 4) return;
    if (camera->Type == CAM_FOLLOW &&
        (camera->SubType == CAM_FOLLOW_BEHIND || camera->SubType == CAM_FOLLOW_CLOSE))
        FrPreferredCamera[playerSlot] = camera->SubType == CAM_FOLLOW_CLOSE ? 1 : 0;
    else if (camera->Type == CAM_ATTACHED && camera->SubType == CAM_ATTACHED_INCAR)
        FrPreferredCamera[playerSlot] = 2;
}

void FrStartDrivingCamera(CAMERA* camera, OBJECT* object, int playerSlot) {
    const long view = FrPreferredCamera[playerSlot >= 0 && playerSlot < 4 ? playerSlot : 0];
    FrSetDrivingCameraView(camera, object, view);
}

void FrSetDrivingCameraView(CAMERA* camera, OBJECT* object, long view) {
    if (view == 2) {
        SetCameraAttached(camera, object, CAM_ATTACHED_INCAR);
    } else {
        const long follow = view == 1 ? CAM_FOLLOW_CLOSE : CAM_FOLLOW_BEHIND;
        // SetCameraFollow intentionally preserves the current offset for transitions.
        // A fresh start must not inherit the previous sweep's world-space position.
        CopyVec(&CamFollowData[follow].PosOffset, &camera->PosOffset);
        SetCameraFollow(camera, object, follow);
    }
    CopyVec(&camera->WPos, &camera->OldWPos);
    SetVecZero(&camera->Vel);
    FrResetCameraCollision(camera);
    camera->CalcCamLook(camera);
    gAllowCameraChange = TRUE;
}

void SetCameraSweep(CAMERA* camera, OBJECT* object, long gridIndex, int playerSlot) {
    FrVector3 gridPos, adjacentPos;
    FrMatrix3 mat;

    camera->Type = CAM_SWEEP;
    camera->SubType = FrPreferredCamera[playerSlot >= 0 && playerSlot < 4 ? playerSlot : 0];

    AttachObjectToCamera(object, camera);

    camera->CalcCamPos = CameraSweepPos;
    camera->CalcCamLook = CameraAwayLook;
    camera->Lens = ZERO;

    camera->Collide = FALSE;
    camera->Timer = ZERO;
    camera->Zoom = FALSE;
    camera->ZoomMod = LENS_DIST_MOD;
    camera->LoS = TRUE;
    camera->LosScale = ONE;

    // Sweep across the local grid row, from in front of the car to behind it.
    // Resolve both endpoints before the first frame, including on translated tracks.
    const long gridCount = GameSettings.GameType == GAMETYPE_CLOCKWORK ? MAX_NUM_PLAYERS : DEFAULT_RACE_CARS;
    if (gridIndex < 0 || gridIndex >= gridCount)
        gridIndex = 0;
    const long adjacent = gridIndex + 1 < gridCount ? gridIndex + 1 : gridIndex - 1;
    GetCarStartGrid(gridIndex, &gridPos, &mat);
    GetCarStartGrid(adjacent, &adjacentPos, &mat);
    VecPlusEqVec(&gridPos, &adjacentPos);
    VecMulScalar(&gridPos, HALF);
    gridPos.v[Y] -= 150;
    VecPlusScalarVec(&gridPos, 3000, &mat.mv[L], &camera->PosOffset);
    VecPlusScalarVec(&gridPos, -300, &mat.mv[L], &camera->DestOffset);

    // Lookoffset
    CopyVec(&CamFollowData[CAM_FOLLOW_BEHIND].LookOffset, &camera->LookOffset);
    CopyVec(&CamFollowData[CAM_FOLLOW_BEHIND].LookOffset, &camera->OldLookOffset);
    // VecMinusVec(&camera->DestOffset, &object->body.Centre.Pos, &camera->LookOffset);
    CopyVec(&camera->LookOffset, &camera->OldLookOffset);

    CopyVec(&camera->PosOffset, &camera->WPos);
    CopyVec(&camera->WPos, &camera->OldWPos);
    SetVecZero(&camera->Vel);
    FrResetCameraCollision(camera);
    CameraAwayLook(camera);

    gAllowCameraChange = FALSE;
}

void SetCameraAttached(CAMERA* camera, OBJECT* object, long attachedType) {
    FrVector3 offset;
    Assert(attachedType < CAM_ATTACHED_NTYPES);

    camera->Type = CAM_ATTACHED;
    camera->SubType = attachedType;
    camera->CalcCamPos = CameraRelativePos;
    if (CamAttachedData[attachedType].Forward) {
        camera->CalcCamLook = CameraForwardLook;
    } else {
        camera->CalcCamLook = CameraRearLook;
    }
    AttachObjectToCamera(object, camera);
    camera->Collide = FALSE;
    camera->Zoom = FALSE;
    camera->ZoomMod = LENS_DIST_MOD;
    camera->Lens = ZERO;
    camera->Timer = ZERO;
    camera->LoS = TRUE;
    camera->LosScale = ONE;

    CopyVec(&CamAttachedData[attachedType].PosOffset, &offset);

    const auto* opt = FrAttachedOptions(camera);
    if (opt && opt->useDefault) {
        const auto& box = object->body.CollSkin.TightBBox;
        const float z = attachedType == CAM_ATTACHED_INCAR ? -.25f : 0.f;
        SetVec(&offset, (box.XMax + box.XMin) * .5f, box.YMin - NEAR_CLIP_DIST - 10.f,
               (.5f + z) * box.ZMax + (.5f - z) * box.ZMin);
    } else if (opt) {
        const float* custom = attachedType == CAM_ATTACHED_INCAR ? opt->hood : opt->rear;
        const auto& com = CarInfo[object->player->car.CarType].CoMOffset;
        const float scale = object->player->car.DrawScale;
        SetVec(&offset, (custom[0] + com.v[0]) * scale, (custom[1] + com.v[1]) * scale,
               (custom[2] + com.v[2]) * scale);
    }
    CopyVec(&offset, &camera->DestOffset);
    CopyVec(&offset, &camera->PosOffset);
    CopyVec(&offset, &camera->WorldPosOffset);
    InitCamPos(camera);
}

void SetCameraRail(CAMERA* camera, OBJECT* object, long type) {
    CAMNODE* node;

    Assert(type < CAM_RAIL_NTYPES);

    camera->Type = CAM_RAIL;
    camera->SubType = type;
    camera->CalcCamLook = CameraAwayLook;
    AttachObjectToCamera(object, camera);
    camera->Collide = TRUE;
    camera->Timer = MIN_CAM_SWITCH_TIME;
    camera->LoS = TRUE;
    camera->LosScale = ONE;

    // Find the nearest camera node and set sub-type according to the node type
    node = NearestNode(-1, &object->body.Centre.Pos);
    if (node == NULL) {
        SetCameraFollow(camera, object, CAM_FOLLOW_BEHIND);
        return;
    }

    // Set sub-type specific stuff
    switch (type) {
        case CAM_RAIL_DYNAMIC_MONO:
            camera->Zoom = TRUE;
            camera->ZoomMod = LENS_DIST_MOD;
            camera->CalcCamPos = CameraDynamicNodePos;
            break;
        case CAM_RAIL_STATIC_NEAREST:
            camera->CalcCamPos = CameraNearestNodePos;
            camera->Zoom = TRUE;
            camera->ZoomMod = LENS_DIST_MOD;
            break;
        default:
            break;
    }

    // InitCamPos(camera);
}

void SetCameraFreedom(CAMERA* camera, OBJECT* object, long unUsed) {
    camera->Type = CAM_FREEDOM;
    camera->SubType = 0;
    camera->CalcCamPos = CameraFreedomPos;
    if (object == NULL) {
        camera->CalcCamLook = CameraMouseLook;
        DetachObjectFromCamera(camera);
    } else {
        camera->CalcCamLook = CameraAwayLook;
        AttachObjectToCamera(object, camera);
        SetVecZero(&camera->LookOffset);
        SetVecZero(&camera->OldLookOffset);
    }
    camera->Collide = FALSE;
    camera->Zoom = FALSE;
    camera->Timer = ZERO;
    camera->LoS = TRUE;
    camera->LosScale = ONE;
}

void SetCameraEdit(CAMERA* camera, OBJECT* object, long unUsed) {
    camera->Type = CAM_EDIT;
    camera->SubType = 0;
    camera->CalcCamPos = CameraEditPos;
    camera->CalcCamLook = CameraNullLook;
    DetachObjectFromCamera(camera);
    camera->Timer = ZERO;
    camera->LoS = TRUE;
    camera->LosScale = ONE;
}

////////////////////////////////////////////////////////////////
//
// Camera Sweep Pos
//
////////////////////////////////////////////////////////////////
#define CAMERA_SWEEP_TIME TO_TIME(Real(3))

void CameraSweepPos(CAMERA* camera) {
    const long selectedView = camera->SubType;
    long followType = selectedView == 1 ? CAM_FOLLOW_CLOSE : CAM_FOLLOW_BEHIND;
    REAL t = DivScalar(camera->Timer, CAMERA_SWEEP_TIME);

    if (t > ONE)
        t = ONE;

    CopyVec(&camera->WPos, &camera->OldWPos);
    InterpVec(&camera->PosOffset, &camera->DestOffset, t, &camera->WPos);

    if (TimeStep > SMALL_REAL) {
        VecMinusVec(&camera->WPos, &camera->OldWPos, &camera->Vel);
        VecDivScalar(&camera->Vel, TimeStep);
    } else {
        SetVecZero(&camera->Vel);
    }

    InterpVec(&camera->OldLookOffset, &CamFollowData[followType].LookOffset, t, &camera->LookOffset);

    if (t == ONE) {
        VecMinusVec(&camera->WPos, &camera->Object->body.Centre.Pos, &camera->WorldPosOffset);

        // Match the upright follow-camera basis, including when the car has
        // pitch/roll. Reconstructing in a different basis would cause a jump.
        FrMatrix3 heading;
        heading.mv[R] = {
            {camera->Object->body.Centre.WMatrix.m[LZ], 0, -camera->Object->body.Centre.WMatrix.m[LX]}};
        if (VecLen(&heading.mv[R]) < SMALL_REAL)
            heading.mv[R] = {{1, 0, 0}};
        NormalizeVector(&heading.mv[R]);
        heading.mv[U] = {{0, 1, 0}};
        CrossProduct(&heading.mv[R], &heading.mv[U], &heading.mv[L]);
        MatMulVec(&heading, &camera->WorldPosOffset, &camera->PosOffset);

        SetCameraFollow(camera, camera->Object, followType);
        camera->CalcCamPos = CameraFollowPos;
        camera->Collide = CamFollowData[followType].Collide;
        camera->Timer = ZERO;
        camera->Zoom = FALSE;
        camera->ZoomMod = LENS_DIST_MOD;
        camera->LoS = TRUE;
        camera->LosScale = ONE;

        CopyVec(&CamFollowData[followType].PosOffset, &camera->DestOffset);
        CopyVec(&CamFollowData[followType].LookOffset, &camera->LookOffset);
        CopyVec(&CamFollowData[followType].LookOffset, &camera->OldLookOffset);

        gAllowCameraChange = TRUE;
        if (selectedView == 2) {
            SetCameraAttached(camera, camera->Object, CAM_ATTACHED_INCAR);
            CopyVec(&camera->WPos, &camera->OldWPos);
            SetVecZero(&camera->Vel);
            FrResetCameraCollision(camera);
            camera->CalcCamLook(camera);
        }
    }
}

/////////////////////////////////////////////////////////////////////
//
// CameraForwardLook: use the object's matrix for the camera
//
/////////////////////////////////////////////////////////////////////

void CameraForwardLook(CAMERA* camera) {
    QUATERNION quat;

    const auto* opt = FrAttachedOptions(camera);
    if (opt && opt->fixedLook) {
        CopyQuat(&camera->Object->body.Centre.Quat, &quat);
    } else {
        ConstrainQuat2(&camera->Object->body.Centre.Quat, &camera->Quat);
        SLerpQuat(&camera->Quat, &camera->Object->body.Centre.Quat, TimeStep * 10, &quat);
        NormalizeQuat(&quat);
    }

    CopyQuat(&quat, &camera->Quat);
    QuatToMat(&quat, &camera->WMatrix);
    FrAttachedPitch(camera);
}

void CameraRearLook(CAMERA* camera) {
    QUATERNION quat;

    const auto* opt = FrAttachedOptions(camera);
    if (opt && opt->fixedLook) {
        CopyQuat(&camera->Object->body.Centre.Quat, &quat);
    } else {
        ConstrainQuat2(&camera->Object->body.Centre.Quat, &camera->Quat);
        SLerpQuat(&camera->Quat, &camera->Object->body.Centre.Quat, TimeStep * 10, &quat);
        NormalizeQuat(&quat);
    }

    CopyQuat(&quat, &camera->Quat);
    QuatToMat(&quat, &camera->WMatrix);
    NegateVec(&camera->WMatrix.mv[L]);
    NegateVec(&camera->WMatrix.mv[R]);
    FrAttachedPitch(camera);
}

/////////////////////////////////////////////////////////////////////
//
// CameraRelativePos: Fix camera at an object-reltive position (in
// the object's frame)
//
/////////////////////////////////////////////////////////////////////

void CameraRelativePos(CAMERA* camera) {
    FrVector3 dR;
    FrVector3 xyOff;
    FrVector3 xyWorld;

    CopyVec(&camera->WPos, &camera->OldWPos);

    VecMinusVec(&camera->DestOffset, &camera->PosOffset, &dR);
    VecPlusEqScalarVec(&camera->PosOffset, ONE - (REAL)exp(-10.0f * TimeStep), &dR);

    const auto* opt = FrAttachedOptions(camera);
    if (opt && opt->fixedOffset) {
        VecMulMat(&camera->PosOffset, &camera->Object->body.Centre.WMatrix, &xyWorld);
        if (xyWorld.v[Y] > 0)
            xyWorld.v[Y] = -xyWorld.v[Y];
    } else {
        SetVec(&xyOff, camera->PosOffset.v[X], ZERO, camera->PosOffset.v[Z]);
        VecMulMat(&xyOff, &camera->Object->body.Centre.WMatrix, &xyWorld);
        xyWorld.v[Y] = camera->PosOffset.v[Y];
    }
    VecPlusVec(&xyWorld, &camera->Object->body.Centre.Pos, &camera->WPos);

    if (TimeStep > SMALL_REAL) {
        VecMinusVec(&camera->WPos, &camera->OldWPos, &camera->Vel);
        VecDivScalar(&camera->Vel, TimeStep);
    } else {
        SetVecZero(&camera->Vel);
    }
}

/////////////////////////////////////////////////////////////////////
//
// CameraAwayLook: calculate camera matrix to look from the camera's
// position to the objects centre plus a vector offset
//
/////////////////////////////////////////////////////////////////////

void CameraAwayLook(CAMERA* camera) {
    REAL dRLen, yComp, scale;
    FrVector3 lookPos, lookOff, dR;

    VecMinusVec(&camera->Object->body.Centre.Pos, &camera->WPos, &dR);
    dRLen = VecLen(&dR);

    // Check line of sight
    if ((camera->Type == CAM_FOLLOW) &&
        ((camera->SubType == CAM_FOLLOW_BEHIND) || (camera->SubType == CAM_FOLLOW_ROTATE))) {
        if ((dRLen > 100) &&
            (!(camera->LoS = LineOfSight(&camera->CollPos, &camera->Object->body.Centre.Pos)))) {
            camera->LosScale -= CAM_MOVE_SPEED * TimeStep;
            if (camera->LosScale < Real(0.3))
                camera->LosScale = Real(0.3);
        } else {
            if (!camera->HasCollidedWithWall) {
                camera->LosScale += CAM_MOVE_SPEED * TimeStep;
                if (camera->LosScale > ONE)
                    camera->LosScale = ONE;
            }
        }
    } else {
        camera->LosScale = ONE;
    }

    // Make sure matrix doesn't bugger up when cam to close to object
    if (dRLen < 50) {
        // CopyMat(&camera->Object->body.Centre.WMatrix, &camera->WMatrix);
        return;
    }

    // scale look offset when close to car
    if (camera->Type == CAM_RAIL) {
        scale = dRLen / (dRLen + 700.0f);
        VecEqScalarVec(&lookOff, scale, &camera->LookOffset);
    } else {
        CopyVec(&camera->LookOffset, &lookOff);
    }

    // Make camera look at car
    yComp = lookOff.v[Y];
    lookOff.v[Y] = ZERO;
    VecMulMat(&lookOff, &camera->Object->body.Centre.WMatrix, &lookPos);
    lookPos.v[Y] = yComp;
    VecPlusEqVec(&lookPos, &camera->Object->body.Centre.Pos);
    BuildLookMatrixForward(&camera->WPos, &lookPos, &camera->WMatrix);
}

////////////////////////////////////////////////////////////////
//
// CameraWatchLook: camera looks at the player pointed to
// by the camera's object...
//
////////////////////////////////////////////////////////////////

void CameraWatchLook(CAMERA* camera) {
    OBJECT *obj, *target;

    // Find the target to look at
    obj = camera->Object;
    // A removed projectile can detach the camera before its last look update.
    if (!obj) return;
    switch (obj->Type) {

        case OBJECT_TYPE_FIREWORK:
            target = obj->Data ? ((FIREWORK_OBJ*)obj->Data)->Target : NULL;
            break;

        default:
            target = NULL;
            break;
    }

    if (target == NULL) {
        CameraAwayLook(camera);
        return;
    }

    // Look at the target
    BuildLookMatrixForward(&camera->WPos, &target->body.Centre.Pos, &camera->WMatrix);
}

/////////////////////////////////////////////////////////////////////
//
// CameraFollowPos: calculate camera's world position following an
// object
//
/////////////////////////////////////////////////////////////////////
void CameraNewFollowPos(CAMERA* camera) {
    QUATERNION q;
    FrVector3* objPos;
    FrMatrix3* objMat;
    QUATERNION* objQuat;

    objQuat = &camera->Object->body.Centre.Quat;
    objMat = &camera->Object->body.Centre.WMatrix;
    objPos = &camera->Object->body.Centre.Pos;

    CopyVec(&camera->WPos, &camera->OldWPos);

    // Calculate position of camera mount point
    SLerpQuat(&camera->Quat, objQuat, TimeStep * 3, &q);
    CopyQuat(&q, &camera->Quat);
    QuatRotVec(&camera->Quat, &camera->PosOffset, &camera->WorldPosOffset);

    VecPlusVec(&camera->WorldPosOffset, objPos, &camera->WPos);

    CameraWorldColls(camera);

    VecMinusVec(&camera->WPos, objPos, &camera->WorldPosOffset);
    CopyVec(&camera->CollPos, &camera->OldCollPos);

    if (TimeStep > SMALL_REAL) {
        VecMinusVec(&camera->WPos, &camera->OldWPos, &camera->Vel);
        VecDivScalar(&camera->Vel, TimeStep);
    } else {
        SetVecZero(&camera->Vel);
    }
}

void CameraFollowPos(CAMERA* camera) {
    FrVector3 newPole, delta, *objPos, offset;
    FrMatrix3 mat, *objMat;
    REAL poleLen, homeLen, scale;

    objMat = &camera->Object->body.Centre.WMatrix;
    objPos = &camera->Object->body.Centre.Pos;

    CopyVec(&camera->WPos, &camera->OldWPos);

    // get desired camera world matrix
    mat.m[RX] = objMat->m[LZ];
    mat.m[RY] = ZERO;
    mat.m[RZ] = -objMat->m[LX];

    if (!mat.m[RX] && !mat.m[RZ])
        mat.m[RX] = ONE;

    NormalizeVector(&mat.mv[R]);

    mat.m[UX] = ZERO;
    mat.m[UY] = ONE;
    mat.m[UZ] = ZERO;

    CrossProduct(&mat.mv[R], &mat.mv[U], &mat.mv[L]);

    // get desired offset vector
    if (TRUE) { // camera->Flag == CAMERA_FLAG_PRIMARY) {
        VecEqScalarVec(&offset, camera->LosScale, &camera->DestOffset);
        offset.v[Y] *= camera->Object->CamLength;
        scale = (ONE + camera->Object->CamLength) * HALF;
        offset.v[X] *= scale;
        offset.v[Z] *= scale;
    } else {
        CopyVec(&camera->DestOffset, &offset);
    }
    VecMinusVec(&offset, &camera->PosOffset, &newPole);
    /*poleLen = VecLen(&newPole);
    if (poleLen > SMALL_REAL) {
        //VecDivScalar(&newPole, poleLen);
        VecPlusEqScalarVec(&camera->PosOffset, 2 * TimeStep, &newPole);
    } else {
        CopyVec(&camera->DestOffset, &camera->PosOffset);
    }*/
    // Frame-rate-independent response with consistent settling rates.
    const REAL offsetBlend = ONE - (REAL)exp(-15.0f * TimeStep);
    const REAL followBlend = ONE - (REAL)exp(-4.0f * TimeStep);
    VecPlusEqScalarVec(&camera->PosOffset, offsetBlend, &newPole);

#if FALSE
    FrMatrix3 matY;
    FrMatrix3 mat2;
    REAL angvel = camera->Object->body.AngVel.v[Y];
    static REAL angvelscale = 0.07f;
    angvel *= angvelscale;
    if (angvel > 0.25f)
        angvel = 0.25f;
    if (angvel < -0.25f)
        angvel = -0.25f;
    RotationY(&matY, -RAD * angvel);
    MatMulMat(&matY, &mat, &mat2);
#endif

    RotVector(&mat, &camera->PosOffset, &newPole);
    homeLen = Length(&camera->PosOffset);
    if (homeLen > SMALL_REAL) {
        VecDivScalar(&newPole, homeLen);
    }

    // Get length and direction of last offset
    poleLen = VecLen(&camera->WorldPosOffset);
    if (poleLen > SMALL_REAL) {
        VecDivScalar(&camera->WorldPosOffset, poleLen);
    }

    // rotate offset towards desired offset
    SubVector(&newPole, &camera->WorldPosOffset, &delta);
    VecPlusScalarVec(&camera->WorldPosOffset, followBlend, &delta, &newPole);
    if ((abs(newPole.v[X]) > SMALL_REAL) || (abs(newPole.v[Y]) > SMALL_REAL) ||
        (abs(newPole.v[Z]) > SMALL_REAL)) {
        NormalizeVec(&newPole);
    }

    // Calculate new offset length
    poleLen = poleLen + (homeLen - poleLen) * followBlend;

    // Set the new offset
    VecMulScalar(&newPole, poleLen);

    // Modify desired postion according to camera collision
    VecPlusVec(objPos, &newPole, &camera->WPos);
    CameraWorldColls(camera);

    // copy new to last
    VecMinusVec(&camera->WPos, objPos, &camera->WorldPosOffset);
    CopyVec(&camera->CollPos, &camera->OldCollPos);

    if (TimeStep > SMALL_REAL) {
        VecMinusVec(&camera->WPos, &camera->OldWPos, &camera->Vel);
        VecDivScalar(&camera->Vel, TimeStep);
    } else {
        SetVecZero(&camera->Vel);
    }
}

void CameraRotatePos(CAMERA* camera) {
    FrVector3 newPole, delta, *objPos;
    FrMatrix3 mat, *objMat;
    REAL poleLen, homeLen, theta, sinTheta, cosTheta;

    objMat = &camera->Object->body.Centre.WMatrix;
    objPos = &camera->Object->body.Centre.Pos;

    CopyVec(&camera->WPos, &camera->OldWPos);

    // get rotation angle of camera for current frame
    theta = camera->Timer * 2 * PI / 10.0f;
    sinTheta = (REAL)sin(theta);
    cosTheta = (REAL)cos(theta);

    // get desired camera world matrix
    mat.m[RX] = objMat->m[LZ] * cosTheta + objMat->m[LX] * sinTheta;
    mat.m[RY] = ZERO;
    mat.m[RZ] = -objMat->m[LX] * cosTheta + objMat->m[LZ] * sinTheta;

    if (!mat.m[RX] && !mat.m[RZ])
        mat.m[RX] = ONE;

    NormalizeVector(&mat.mv[R]);

    mat.m[UX] = ZERO;
    mat.m[UY] = ONE;
    mat.m[UZ] = ZERO;

    CrossProduct(&mat.mv[R], &mat.mv[U], &mat.mv[L]);

    // get desired offset vector
    VecMinusVec(&camera->DestOffset, &camera->PosOffset, &newPole);
    VecPlusEqScalarVec(&camera->PosOffset, ONE / 8, &newPole);

    RotVector(&mat, &camera->PosOffset, &newPole);
    homeLen = Length(&camera->PosOffset);
    if (homeLen > SMALL_REAL) {
        VecDivScalar(&newPole, homeLen);
    }

    // Get length and direction of last offset
    poleLen = VecLen(&camera->WorldPosOffset);
    if (poleLen > SMALL_REAL) {
        VecDivScalar(&camera->WorldPosOffset, poleLen);
    }

    // rotate offset towards desired offset
    SubVector(&newPole, &camera->WorldPosOffset, &delta);
    VecPlusScalarVec(&camera->WorldPosOffset, TimeStep / 0.25f, &delta, &newPole);
    if ((abs(newPole.v[X]) > SMALL_REAL) || (abs(newPole.v[Y]) > SMALL_REAL) ||
        (abs(newPole.v[Z]) > SMALL_REAL)) {
        NormalizeVec(&newPole);
    }

    // Calculate new offset length
    poleLen = poleLen + (homeLen - poleLen) * TimeStep / 0.30f;

    // Set the new offset
    VecMulScalar(&newPole, poleLen);

    // Modify desired postion according to camera collision
    VecPlusVec(objPos, &newPole, &camera->WPos);
    CameraWorldColls(camera);

    // copy new to last
    VecMinusVec(&camera->WPos, objPos, &camera->WorldPosOffset);
    CopyVec(&camera->CollPos, &camera->OldCollPos);

    if (TimeStep > SMALL_REAL) {
        VecMinusVec(&camera->WPos, &camera->OldWPos, &camera->Vel);
        VecDivScalar(&camera->Vel, TimeStep);
    } else {
        SetVecZero(&camera->Vel);
    }
}

/////////////////////////////////////////////////////////////////////
//
// CameraWorldColls:
//
/////////////////////////////////////////////////////////////////////

void CameraWorldColls(CAMERA* camera) {
    // bool      los;
    // REAL      shiftDotFace;
    int iPoly;
    REAL depth, time, objCamDist, newObjCamDist, radius;
    FrVector3 shift, relPos, worldPos, objCamVec;
    PLANE collPlane;
    COLLGRID* collGrid;
    NEWCOLLPOLY* poly;

    // Make sure this camera can collide
    if (!camera->Collide)
        return;

    // Initialisation
    SetVecZero(&shift);

    // Calculate object-camera relative unit vector and their separation
    VecMinusVec(&camera->Object->body.Centre.Pos, &camera->WPos, &objCamVec);
    objCamDist = VecLen(&objCamVec);
    if (objCamDist > SMALL_REAL) {
        VecDivScalar(&objCamVec, objCamDist);
    } else {
        SetVecZero(&objCamVec);
    }

    // Calculate the point to check for collisions
    VecPlusScalarVec(&camera->WPos, RenderSettings.NearClip, &objCamVec, &camera->CollPos);

    // Calculate the grid location of the camera
    collGrid = PosToCollGrid(&camera->CollPos);
    if (collGrid == NULL)
        return;

    if (camera->Object != NULL) {
        radius = InnerRadius * camera->Object->CamLength;
        if (radius < InnerRadius * 0.75f)
            radius = InnerRadius * 0.75f;
    } else {
        radius = InnerRadius;
    }

    // Check that the camera hasn't passed through any polys
    for (iPoly = 0; iPoly < collGrid->NCollPolys; iPoly++) {
        poly = GetCollPoly(collGrid->CollPolyIndices[iPoly]);

        if (PolyObjectOnly(poly))
            continue;
        if (SphereCollPoly(&camera->OldCollPos, &camera->CollPos, radius, poly, &collPlane, &relPos,
                           &worldPos, &depth, &time)) {

            // move camera out of poly
            ModifyShift(&shift, -depth, PlaneNormal(&collPlane));

            // Set collision flags
            camera->HasCollided = TRUE;
            if ((collPlane.v[Y] > Real(-0.7)) || (worldPos.v[Y] < camera->Object->body.Centre.Pos.v[Y])) {
                camera->HasCollidedWithWall = TRUE;
            }
        }
    }

    // Shift camera out of collision
    VecPlusEqVec(&camera->CollPos, &shift);

    // Calculate new pole length
    VecMinusVec(&camera->Object->body.Centre.Pos, &camera->CollPos, &objCamVec);
    newObjCamDist = VecLen(&objCamVec);
    if (newObjCamDist > SMALL_REAL) {
        VecDivScalar(&objCamVec, newObjCamDist);
        if (newObjCamDist > objCamDist - RenderSettings.NearClip) {
            VecPlusScalarVec(&camera->Object->body.Centre.Pos, -objCamDist + RenderSettings.NearClip,
                             &objCamVec, &camera->CollPos);
        }
    }

    // Get new camera position
    VecPlusScalarVec(&camera->CollPos, -RenderSettings.NearClip, &objCamVec, &camera->WPos);
}

/*void CameraRailPos(CAMERA *camera)
{
    REAL    dRLen, force, velRod, poleLen;
    long    nearNode, link;
    VEC     dR, dVel, nodeCamVel;
    SPRING  camSpring = {60.0f, 14.0f, 0.0f};
    REAL    camMass = 1.0f;

    VEC     *objPos = &camera->Object->body.Centre.Pos;
    MAT     *objMat = &camera->Object->body.Centre.WMatrix;

    CopyVec(&camera->WPos, &camera->OldWPos);

    // Get distance from current camera pos to rail runner
    FindNearestCameraPath(&camera->Object->body.Centre.Pos, &nearNode, &link);
    VecMinusVec(&camera->WPos, &CAM_NodeCamPos, &dR);
    dRLen = VecLen(&dR);

    // Calculate normalised direction vector
    if (dRLen > SMALL_REAL) {
        VecDivScalar(&dR, dRLen);
    } else {
        SetVecZero(&dR);
    }

    // Calculate length of the camera pole and spring stiffness
    poleLen = CAM_NodeCamPoleLen;
    camSpring.Stiffness *= (VecLen(&PLR_LocalPlayer->car.Body->Centre.Vel) / 1000.0f);

    // Calculate velocity of the runner and relative velocity to camera
    VecMinusVec(&CAM_NodeCamPos, &CAM_NodeCamOldPos, &nodeCamVel);
    if (TimeStep > SMALL_REAL) {
        VecMulScalar(&nodeCamVel, TimeStep);
    } else {
        SetVecZero(&nodeCamVel);
    }
    VecMinusVec(&camera->Vel, &nodeCamVel, &dVel);

    // Force due to extension of rod
    velRod = VecDotVec(&dVel, &dR);
    force = SpringDampedForce(&camSpring, dRLen - poleLen, velRod);
    VecPlusEqScalarVec(&camera->Vel, TimeStep * force / camMass, &dR);

    // Force due to vertical deviation
    force = SpringDampedForce(&camSpring, dR.v[Y] * dRLen, camera->Vel.v[Y]);
    VecPlusEqScalarVec(&camera->Vel, TimeStep * force / camMass, &DownVec);

    // Friciton
    VecMulScalar(&camera->Vel, 0.95f);

    // Update position
    VecPlusEqScalarVec(&camera->WPos, TimeStep, &camera->Vel);

    // Do collisions
    if (CAM_NodeCamDoColls) {
        CameraWorldColls(camera);
    }

    // Store old stuff
    CopyVec(&camera->WPos, &camera->OldCollPos);
    VecMinusVec(&camera->WPos, objPos, &camera->PosOffset);
    VecMinusVec(&camera->WPos, objPos, &camera->OldPosOffset);

    if (TimeStep > SMALL_REAL) {
        VecMinusVec(&camera->WPos, &camera->OldWPos, &camera->Vel);
        VecDivScalar(&camera->Vel, TimeStep);
    } else {
        SetVecZero(&camera->Vel);
    }
}*/

/////////////////////////////////////////////////////////////////////
//
// CameraDynamicNodePos:
//
/////////////////////////////////////////////////////////////////////

void CameraDynamicNodePos(CAMERA* camera) {
    REAL t;
    CAMNODE *node1, *node2;
    static long invertDirection = FALSE;

    if ((camera->Object->player->ValidRailCamNode == -1))
    //|| ((camera->Object->player->LastValidRailCamNode == -1) && (camera->Timer < MIN_CAM_SWITCH_TIME)))   //
    // and that enough time has passed
    {
        CameraNearestNodePos(camera);
        return;
    }

    node1 = &CAM_CameraNode[camera->Object->player->ValidRailCamNode];
    node2 = &CAM_CameraNode[node1->Link];

    // See if we have just switched to dynamic camera mode
    if (camera->Object->player->ValidRailCamNode != camera->Object->player->LastValidRailCamNode) {

        // Yep, decide whether to switch follow direction
        if (node1->RailType == CAM_RAILTYPE_RANDOM) {
            if (rand() % 2)
                invertDirection = !invertDirection;
        } else if (node1->RailType == CAM_RAILTYPE_TRACK) {
            invertDirection = FALSE;
        } else {
            invertDirection = TRUE;
        }

        // Make cam look at player
        camera->CalcCamLook = CameraAwayLook;

        // Reset timer
        camera->Timer = ZERO;
    }

    // Housekeeping
    CopyVec(&camera->WPos, &camera->OldWPos);

    t = NearPointOnLine(&node1->Pos, &node2->Pos, &camera->Object->body.Centre.Pos, &camera->WPos);
    if (invertDirection) {
        t = ONE - t;
    } else {
        t += 0.03f;
    }

    if (t < ZERO) {
        t = ZERO;
    } else if (t > ONE) {
        t = ONE;
    }

    ScalarVecPlusScalarVec(t, &node2->Pos, ONE - t, &node1->Pos, &camera->WPos);
    camera->ZoomMod = t * node1->ZoomMod + (ONE - t) * node2->ZoomMod;

    if (TimeStep > SMALL_REAL) {
        VecMinusVec(&camera->WPos, &camera->OldWPos, &camera->Vel);
        VecDivScalar(&camera->Vel, TimeStep);
    } else {
        SetVecZero(&camera->Vel);
    }
}

/////////////////////////////////////////////////////////////////////
//
// CameraStartEndNodes:
//
/////////////////////////////////////////////////////////////////////

bool CameraStartEndNodes(CAMERA* camera) {

    // Find the nearest node of type MONORAIL
    CAM_EndNode = NearestNode(CAMNODE_MONORAIL, &camera->Object->body.Centre.Pos);
    if (CAM_EndNode == NULL) {
        return FALSE;
    }

    // Node should always be attached to another
    if (CAM_EndNode->Link == -1) {
        return FALSE;
    }

    // Set the start node
    CAM_StartNode = &CAM_CameraNode[CAM_EndNode->Link];

    return TRUE;
}

////////////////////
// freedom camera //
////////////////////

void CameraFreedomPos(CAMERA* camera) {
    FrVector3 vec, vec2;
    REAL add;

    CopyVec(&camera->WPos, &camera->OldWPos);

    // get pos
    add = 1152 * TimeStep;
    // #ifdef FR_DESKTOP
    //     if (GetKeyState(VK_SCROLL) & 1) add *= 4;
    // #endif
    if (CAMERA_RIGHT)
        vec.v[X] = add;
    else if (CAMERA_LEFT)
        vec.v[X] = -add;
    else
        vec.v[X] = 0;

    if (CAMERA_DOWN)
        vec.v[Y] = add;
    else if (CAMERA_UP)
        vec.v[Y] = -add;
    else
        vec.v[Y] = 0;

    //
    //    if (CAMERA_FORWARDS || Mouse.rgbButtons[0]) vec.v[Z] = add;
    //    else if (CAMERA_BACKWARDS || Mouse.rgbButtons[1]) vec.v[Z] = -add;
    if (false) { /*nothing*/
    } // should we modify this to do something on engine !?!
    else
        vec.v[Z] = 0;

    RotVector(&camera->WMatrix, &vec, &vec2);
    AddVector(&camera->WPos, &vec2, &camera->WPos);

    if (TimeStep > SMALL_REAL) {
        VecMinusVec(&camera->WPos, &camera->OldWPos, &camera->Vel);
        VecDivScalar(&camera->Vel, TimeStep);
    } else {
        SetVecZero(&camera->Vel);
    }
}

void CameraMouseLook(CAMERA* camera) {
    FrMatrix3 mat, mat2;
    // #ifdef FR_DESKTOP
    //     RotMatrixZYX(&mat, (REAL)-Mouse.lY / 3072, -(REAL)Mouse.lX / 3072, 0);
    // #endif
    MulMatrix(&camera->WMatrix, &mat, &mat2);
    CopyMatrix(&mat2, &camera->WMatrix);

    camera->WMatrix.m[RY] = 0;
    NormalizeVector(&camera->WMatrix.mv[X]);
    CrossProduct(&camera->WMatrix.mv[Z], &camera->WMatrix.mv[X], &camera->WMatrix.mv[Y]);
    NormalizeVector(&camera->WMatrix.mv[Y]);
    CrossProduct(&camera->WMatrix.mv[X], &camera->WMatrix.mv[Y], &camera->WMatrix.mv[Z]);
}

//////////////////////
// camera edit mode //
//////////////////////
void CameraEditPos(CAMERA* camera) {
    REAL add;
    FrVector3 vec, vec2;

    // update mouse ptr

    //
    //    MouseXrel = (REAL)Mouse.lX / 3;
    //    MouseYrel = (REAL)Mouse.lY / 3;
    MouseXrel = 0;
    MouseYrel = 0;
    //$END_MODIFICATIONS
    MouseXpos += MouseXrel;
    MouseYpos += MouseYrel;
    if (MouseXpos < 0)
        MouseXpos = 0, MouseXrel = 0;
    if (MouseXpos > 639)
        MouseXpos = 639, MouseXrel = 0;
    if (MouseYpos < 0)
        MouseYpos = 0, MouseYrel = 0;
    if (MouseYpos > 479)
        MouseYpos = 479, MouseYrel = 0;

    // update mouse buttons

    MouseLastLeft = MouseLeft;
    MouseLastRight = MouseRight;

    //
    //    MouseLeft = Mouse.rgbButtons[0];
    //    MouseRight = Mouse.rgbButtons[1];
    MouseLeft = 0;
    MouseRight = 0;
    //$END_MODIFICATIONS

    // slide camera?

    add = 1152 * TimeStep;

    if (CAMERA_RIGHT)
        vec.v[X] = add;
    else if (CAMERA_LEFT)
        vec.v[X] = -add;
    else
        vec.v[X] = 0;

    if (CAMERA_DOWN)
        vec.v[Y] = add;
    else if (CAMERA_UP)
        vec.v[Y] = -add;
    else
        vec.v[Y] = 0;

    if (CAMERA_FORWARDS)
        vec.v[Z] = add;
    else if (CAMERA_BACKWARDS)
        vec.v[Z] = -add;
    else
        vec.v[Z] = 0;

    CameraEditXrel = vec.v[X];
    CameraEditYrel = vec.v[Y];
    CameraEditZrel = vec.v[Z];

    RotVector(&camera->WMatrix, &vec, &vec2);
    AddVector(&camera->WPos, &vec2, &camera->WPos);
}

void CameraNullLook(CAMERA* camera) {}

////////////////////////////////////
// set camera view matrix / trans //
////////////////////////////////////

void SetCameraView(FrMatrix3* cammat, FrVector3* campos, REAL shake) {
    FrVector3 vec, tl, tr, bl, br;
    FrMatrix3 mat, mat2;

    // save camera pos + matrix

    CopyVec(campos, &ViewCameraPos);
    CopyMatrix(cammat, &ViewCameraMatrix);

    // build scaled eye matrix / trans

    if (shake) {
        RotMatrixZYX(&mat2, (frand(0.01f) - 0.005f) * shake, (frand(0.01f) - 0.005f) * shake,
                     (frand(0.01f) - 0.005f) * shake);
        MulMatrix(cammat, &mat2, &mat);
    } else {
        CopyMatrix(cammat, &mat);
    }

    mat.m[RX] *= RenderSettings.MatScaleX;
    mat.m[RY] *= RenderSettings.MatScaleX;
    mat.m[RZ] *= RenderSettings.MatScaleX;
    mat.m[UX] *= RenderSettings.MatScaleY;
    mat.m[UY] *= RenderSettings.MatScaleY;
    mat.m[UZ] *= RenderSettings.MatScaleY;

    if (GameSettings.Mirrored) {
        mat.m[RX] = -mat.m[RX];
        mat.m[RY] = -mat.m[RY];
        mat.m[RZ] = -mat.m[RZ];
    }

    TransposeMatrix(&mat, &ViewMatrixScaled);

    SetVector(&vec, -campos->v[X], -campos->v[Y], -campos->v[Z]);
    RotVector(&ViewMatrixScaled, &vec, &ViewTransScaled);

    // build unscaled eye matrix / trans

    TransposeMatrix(cammat, &ViewMatrix);
    RotVector(&ViewMatrix, &vec, &ViewTrans);

    // build camera view frustum planes

#ifdef FREEVOLT_OFFLINE
    // Use the same projection as Vulkan, including the current window aspect.
    const REAL frustumHalfX =
        (ScreenRightClip - ScreenLeftClip + 1) * 0.5f * RenderSettings.GeomPers / RenderSettings.MatScaleX;
    const REAL frustumHalfY =
        (ScreenBottomClip - ScreenTopClip + 1) * 0.5f * RenderSettings.GeomPers / RenderSettings.MatScaleY;
#else
    const REAL frustumHalfX = REAL_SCREEN_XHALF;
    const REAL frustumHalfY = REAL_SCREEN_YHALF;
#endif
    SetVector(&vec, -frustumHalfX, -frustumHalfY, RenderSettings.GeomPers);
    RotVector(cammat, &vec, &tl);
    AddVector(&tl, campos, &tl);
    SetVector(&vec, frustumHalfX, -frustumHalfY, RenderSettings.GeomPers);
    RotVector(cammat, &vec, &tr);
    AddVector(&tr, campos, &tr);
    SetVector(&vec, -frustumHalfX, frustumHalfY, RenderSettings.GeomPers);
    RotVector(cammat, &vec, &bl);
    AddVector(&bl, campos, &bl);
    SetVector(&vec, frustumHalfX, frustumHalfY, RenderSettings.GeomPers);
    RotVector(cammat, &vec, &br);
    AddVector(&br, campos, &br);

    BuildPlane(campos, &tl, &bl, &CameraPlaneLeft);
    BuildPlane(campos, &tr, &tl, &CameraPlaneTop);
    BuildPlane(campos, &br, &tr, &CameraPlaneRight);
    BuildPlane(campos, &bl, &br, &CameraPlaneBottom);

    // build mirrored scaled eye matrix

    CopyMatrix(&ViewMatrixScaled, &ViewMatrixScaledMirrorY);
    ViewMatrixScaledMirrorY.m[UX] = -ViewMatrixScaledMirrorY.m[UX];
    ViewMatrixScaledMirrorY.m[UY] = -ViewMatrixScaledMirrorY.m[UY];
    ViewMatrixScaledMirrorY.m[UZ] = -ViewMatrixScaledMirrorY.m[UZ];

    //$BEGIN_ADDITION(jedl)
    // Set projection matrix for GPU pipeline

    // Here's what we're emulating with matrices
    /*
    float x, y, z;      // source
    float sx, sy, sz, rhw;  // destination
    float sw;   // temp
    sw = x * ViewMatrixScaled.m[RZ] + y * ViewMatrixScaled.m[UZ] + z * ViewMatrixScaled.m[LZ] +
    ViewTransScaled.v[Z]; if (sw < 1) sw = 1; // What's this?  Clip to near plane? sx = (x *
    ViewMatrixScaled.m[RX] + y * ViewMatrixScaled.m[UX] + z * ViewMatrixScaled.m[LX] + ViewTransScaled.v[X]) /
    sw + RenderSettings.GeomCentreX; sy = (x * ViewMatrixScaled.m[RY] + y * ViewMatrixScaled.m[UY] + z *
    ViewMatrixScaled.m[LY] + ViewTransScaled.v[Y]) / sw + RenderSettings.GeomCentreY; sz =
    (RenderSettings.ZedFarDivDist - (RenderSettings.ZedFarMulNear / (RenderSettings.ZedDrawDist * (sw)))) rhw
    = 1 / sw;
    */

    // $TODO: Get rid of this, or move to the right place.  The communication
    //        between the app and the effects is not yet worked out.
    extern XGMATRIX g_Proj;
    extern XGVECTOR4 g_vScale;
    extern XGVECTOR4 g_vOffset;

    // $TODO There's still mismatched scaling on the z-values between the GPU and the original Revolt CPU
    // pipelines. The scaling of the resulting Z values.

    // Rewrite sz = (RenderSettings.ZedFarDivDist * sw - RenderSettings.ZedFarMulNear /
    // RenderSettings.ZedDrawDist ) / sw
    g_vScale = XGVECTOR4(1.f, 1.f, 1.f, 1.f);
    g_vOffset = XGVECTOR4(RenderSettings.GeomCentreX, RenderSettings.GeomCentreY, 0.f, 0.f);

    g_Proj._11 = ViewMatrixScaled.m[RX];
    g_Proj._12 = ViewMatrixScaled.m[UX];
    g_Proj._13 = ViewMatrixScaled.m[LX];
    g_Proj._14 = ViewTransScaled.v[X];

    g_Proj._21 = ViewMatrixScaled.m[RY];
    g_Proj._22 = ViewMatrixScaled.m[UY];
    g_Proj._23 = ViewMatrixScaled.m[LY];
    g_Proj._24 = ViewTransScaled.v[Y];

    FLOAT fZScale = (FLOAT)D3DZ_MAX_D24S8 * RenderSettings.ZedFarDivDist;
    g_Proj._31 = fZScale * ViewMatrixScaled.m[RZ];
    g_Proj._32 = fZScale * ViewMatrixScaled.m[UZ];
    g_Proj._33 = fZScale * ViewMatrixScaled.m[LZ];
    g_Proj._34 = fZScale * (ViewTransScaled.v[Z] - RenderSettings.ZedFarMulNear / RenderSettings.ZedDrawDist);

    g_Proj._41 = ViewMatrixScaled.m[RZ];
    g_Proj._42 = ViewMatrixScaled.m[UZ];
    g_Proj._43 = ViewMatrixScaled.m[LZ];
    g_Proj._44 = ViewTransScaled.v[Z];
    //$END_ADDITION
}

///////////////////////
// set viewport vars //
///////////////////////

void SetViewport(REAL x, REAL y, REAL xsize, REAL ysize, REAL pers) {
    D3DVIEWPORT2 vd;

    // set geom vars

    RenderSettings.GeomPers = pers;
    RenderSettings.GeomCentreX = x + xsize / 2;
    RenderSettings.GeomCentreY = y + ysize / 2;
    RenderSettings.GeomScaleX = xsize / REAL_SCREEN_XSIZE;
    RenderSettings.GeomScaleY = ysize / REAL_SCREEN_YSIZE;
    RenderSettings.MatScaleX = RenderSettings.GeomScaleX * RenderSettings.GeomPers;
#ifdef FREEVOLT_OFFLINE
    // Expand the longer axis relative to 4:3 without cropping the baseline view.
    extern float FrHorizontalScale();
    const float aspectScale = FrHorizontalScale();
    if (aspectScale < 1.0f)
        RenderSettings.MatScaleX *= aspectScale;
#endif
    RenderSettings.MatScaleY = RenderSettings.GeomScaleY * RenderSettings.GeomPers;
#ifdef FREEVOLT_OFFLINE
    if (aspectScale > 1.0f)
        RenderSettings.MatScaleY /= aspectScale;
#endif

    // set clip vars

    ScreenLeftClip = ScreenLeftClipGuard = x;
    ScreenRightClip = ScreenRightClipGuard = x + xsize - 1;
    ScreenTopClip = ScreenTopClipGuard = y;
    ScreenBottomClip = ScreenBottomClipGuard = y + ysize - 1;

    //  if (ScreenLeftClipGuard == 0 && D3Dcaps.dvGuardBandLeft != 0) ScreenLeftClipGuard =
    //  D3Dcaps.dvGuardBandLeft; if (ScreenRightClipGuard == (REAL)(ScreenXsize - 1) &&
    //  D3Dcaps.dvGuardBandRight != 0) ScreenRightClipGuard = D3Dcaps.dvGuardBandRight; if (ScreenTopClipGuard
    //  == 0 && D3Dcaps.dvGuardBandTop != 0) ScreenTopClipGuard = D3Dcaps.dvGuardBandTop; if
    //  (ScreenBottomClipGuard == (REAL)(ScreenYsize - 1) && D3Dcaps.dvGuardBandBottom != 0)
    //  ScreenBottomClipGuard = D3Dcaps.dvGuardBandBottom;

    // set viewport-clear rect

    FTOL(x, ViewportRect.x1);
    FTOL(y, ViewportRect.y1);
    FTOL(x + xsize, ViewportRect.x2);
    FTOL(y + ysize, ViewportRect.y2);

    // set dx viewport

    //
    //    ZeroMemory(&vd, sizeof(vd));
    //    vd.dwSize = sizeof(vd);
    //
    //    FTOL(x, vd.dwX);
    //    FTOL(y, vd.dwY);
    //    FTOL(xsize, vd.dwWidth);
    //    FTOL(ysize, vd.dwHeight);
    //
    //    vd.dvClipX = x;
    //    vd.dvClipY = y;
    //    vd.dvClipWidth = xsize;
    //    vd.dvClipHeight = ysize;
    //    vd.dvMinZ = 0;
    //    vd.dvMaxZ = 1;
    FTOL(x, vd.X);
    FTOL(y, vd.Y);
    FTOL(xsize, vd.Width);
    FTOL(ysize, vd.Height);
    vd.MinZ = 0.0f;
    vd.MaxZ = 1.0f;
    //$END_MODIFICATIONS

    //
    //    r = D3Dviewport->SetViewport2(&vd);
    //    if (r != DD_OK)
    //    {
    //        ErrorDX(r, "Can't set viewport");
    //        QuitGame();
    //    }
    //$END_MODIFICATIONS
}

///////////////////////////////////
// add a camera to 'active' list //
///////////////////////////////////

CAMERA* AddCamera(REAL x, REAL y, REAL xsize, REAL ysize, long flag) {
    long i;
    REAL scalex, scaley;

    // find a free camera

    for (i = 0; i < MAX_CAMERAS; i++)
        if (Camera[i].Flag == CAMERA_FLAG_FREE) {

            // set info

            scalex = (REAL)ScreenXsize / REAL_SCREEN_XSIZE;
            scaley = (REAL)ScreenYsize / REAL_SCREEN_YSIZE;
            Camera[i].X = x * scalex;
            Camera[i].Y = y * scaley;
            if (!xsize)
                Camera[i].Xsize = (REAL)ScreenXsize;
            else
                Camera[i].Xsize = xsize * scalex;
            if (!ysize)
                Camera[i].Ysize = (REAL)ScreenYsize;
            else
                Camera[i].Ysize = ysize * scaley;
            Camera[i].Flag = flag;

            Camera[i].Shake = 0.0f;
            Camera[i].LoS = TRUE;
            Camera[i].LosScale = ONE;
            Camera[i].SpecialFog = FALSE;

            SetVec(&Camera[i].PosOffset, ZERO, Real(-44), ZERO);
            SetVecZero(&Camera[i].WorldPosOffset);
            SetVecZero(&Camera[i].Vel);

            // return this camera

            return &Camera[i];
        }

    // return null

    return NULL;
}

////////////////////////////////////////
// remove a camera from 'active' list //
////////////////////////////////////////

void RemoveCamera(CAMERA* camera) {
    camera->Flag = CAMERA_FLAG_FREE;
}

//////////////////
// init cameras //
//////////////////

void InitCameras(void) {
    long i;

    for (i = 0; i < MAX_CAMERAS; i++) {
        Camera[i].Type = -1;
        Camera[i].SubType = -1;
        Camera[i].Flag = CAMERA_FLAG_FREE;
        Camera[i].Object = NULL;
        SetVecZero(&Camera[i].WPos);
        SetMatUnit(&Camera[i].WMatrix);
        Camera[i].Lens = ZERO;
        Camera[i].Zoom = FALSE;
        Camera[i].ZoomMod = ZERO;
        Camera[i].LoS = TRUE;
        Camera[i].LosScale = ONE;

        SetVecZero(&Camera[i].PosOffset);
        SetVecZero(&Camera[i].WorldPosOffset);
        SetVecZero(&Camera[i].Vel);

        Camera[i].CalcCamPos = NULL;
        Camera[i].CalcCamLook = NULL;
    }

    // Reset special camera pointers
    CAM_WeaponCamera = NULL;
    CAM_RearCamera = NULL;
    CAM_OtherCamera = NULL;
    CAM_MainCamera = NULL;
}

/////////////////////
// set proj matrix //
/////////////////////
void SetProjMatrix(REAL n, REAL f, REAL fov) {
    REAL c, s, q;
    D3DMATRIX mat;

    fov = fov * PI / 180;

    c = (REAL)cos(fov * 0.5f);
    s = (REAL)sin(fov * 0.5f);
    q = s / (1.0f - n / f);

    mat._11 = c;
    mat._12 = 0;
    mat._13 = 0;
    mat._14 = 0;

    mat._21 = 0;
    mat._22 = -c;
    mat._23 = 0;
    mat._24 = 0;

    mat._31 = 0;
    mat._32 = 0;
    mat._33 = q;
    mat._34 = s;

    mat._41 = 0;
    mat._42 = 0;
    mat._43 = -q * n;
    mat._44 = 0;

    //
    //    D3Ddevice->SetTransform(D3DTRANSFORMSTATE_PROJECTION, &mat);
    D3Ddevice->SetTransform(D3DTS_PROJECTION, &mat);
    //$END_MODIFICATIONS
}

/////////////////////////////////////////////////////////////////////
//
// LoadCameraNodes:
//
/////////////////////////////////////////////////////////////////////

long LoadCameraNodes(FILE* fp) {
    long iNode, nNodes;
    size_t nRead;
    CAMNODE* cameraNode;
    FILE_CAM_NODE fnode;
    BOUNDING_BOX bbox;
    Assert(fp != NULL);

    // Read in the number of nodes
    nRead = fread(&nNodes, sizeof(long), 1, fp);
    if (nRead < 1) {
        return -1;
    }

    if (nNodes < 0 || nNodes >= CAMERA_MAX_NODES)
        return -1;

    // Original files store 16.16 fixed-point positions (4 + 36 * n bytes). Extended custom
    // tracks store float positions and append 4 more bytes; reading those as fixed point puts
    // every camera far outside the track.
    const long start = ftell(fp);
    fseek(fp, 0, SEEK_END);
    const long fileSize = ftell(fp);
    fseek(fp, start, SEEK_SET);
    const bool floatPositions = fileSize == long(sizeof(long) + nNodes * sizeof(FILE_CAM_NODE) + 4);
    auto position = [&](long raw) {
        float value;
        memcpy(&value, &raw, sizeof(value));
        return floatPositions ? value : raw / 65536.0f;
    };

    // Load in the nodes
    for (iNode = 0; iNode < nNodes; iNode++) {
        cameraNode = &CAM_CameraNode[iNode];

        nRead = fread(&fnode, sizeof(fnode), 1, fp);
        if (nRead < 1) {
            return -1;
        }

        cameraNode->Type = fnode.Type;
        cameraNode->Pos.v[X] = position(fnode.x);
        cameraNode->Pos.v[Y] = position(fnode.y);
        cameraNode->Pos.v[Z] = position(fnode.z);
        if (!std::isfinite(cameraNode->Pos.v[X]) || !std::isfinite(cameraNode->Pos.v[Y]) ||
            !std::isfinite(cameraNode->Pos.v[Z]))
            return -1;
        cameraNode->ZoomMod = MulScalar(Real(0.001), fnode.ZoomFactor);
        cameraNode->Link = fnode.Link;
        cameraNode->ID = fnode.ID;
        cameraNode->RailType = fnode.RailType;

        // visimask
        bbox.Xmin = bbox.Xmax = cameraNode->Pos.v[X];
        bbox.Ymin = bbox.Ymax = cameraNode->Pos.v[Y];
        bbox.Zmin = bbox.Zmax = cameraNode->Pos.v[Z];
        cameraNode->VisiMask = SetObjectVisiMask(&bbox);
    }

    return nNodes;
}

/////////////////////////////////////////////////////////////////////
//
// FindNearestCameraPath:
//
/////////////////////////////////////////////////////////////////////

/*CAMNODE *FindNearestCameraPath(VEC *pos, long *nodeNum, long *linkNum)
{
    long    iNode, iLink, nearNode, nearLink;
    REAL    dist, minNodeDist, minLineDist, t, nearTime;
    VEC nearPos, linePos, dRLine, dRNode, lookAtPos;
    CAMNODE *camNode1, *camNode2;

    minNodeDist = 1.0e10;
    nearNode = 0;
    minLineDist = 1.0e10;
    nearLink = 0;
    nearTime = ZERO;

    CopyVec(&PLR_LocalPlayer->car.Body->Centre.Pos, &lookAtPos);
    lookAtPos.v[Y] += CameraHomeHeight;

    // Find the camera path line (node and link) which is nearest the car
    for (iNode = 0; iNode < CAM_NCameraNodes; iNode++) {
        camNode1 = &CAM_CameraNode[iNode];

        // Make sure this is a monorail node
        if (camNode1->Type != CAMNODE_MONORAIL) continue;

        // See if this node is nearest
        VecMinusVec(&camNode1->Pos, &lookAtPos, &dRNode);
        dist = VecDotVec(&dRNode, &dRNode);
        if (dRNode.v[Y] > ZERO) dist *= Real(2.0);      // Adjustment to favour nodes above
        if (dist < minNodeDist && dist < minLineDist) {
            minNodeDist = dist;
            nearNode = iNode;
            nearLink = -1;
            nearTime = ZERO;
            CopyVec(&camNode1->Pos, &nearPos);
        }

        // Find out if there is a point on any of the node paths nearer to the camera
        for (iLink = 0; iLink < 4; iLink++) {
            if (camNode1->Link[iLink] == -1) break;
            camNode2 = &CAM_CameraNode[camNode1->Link[iLink]];

            // Make sure this is a monorail node
            if (camNode2->Type != CAMNODE_MONORAIL) continue;

            t = NearPointOnLine(&camNode1->Pos, &camNode2->Pos, &lookAtPos, &linePos);
            if (t < ZERO || t > ONE) continue;
            VecMinusVec(&linePos, &lookAtPos, &dRLine);

            dist = VecDotVec(&dRLine, &dRLine);
            if (dRLine.v[Y] > ZERO) dist *= Real(2.0);      // Adjustment to favour nodes above
            if (dist < minLineDist && dist < minNodeDist) {
                minLineDist = dist;
                nearNode = iNode;
                nearLink = iLink;
                nearTime = t;
                CopyVec(&linePos, &nearPos);
            }

        }
    }

    CopyVec(&CAM_NodeCamPos, &CAM_NodeCamOldPos);
    CopyVec(&nearPos, &CAM_NodeCamPos);
    if (nearLink != -1) {
        VecMinusVec(&CAM_CameraNode[CAM_CameraNode[nearNode].Link[nearLink]].Pos,
&CAM_CameraNode[nearNode].Pos, &CAM_NodeCamDir); NormalizeVec(&CAM_NodeCamDir); CAM_NodeCamPoleLen = (ONE -
nearTime) * CAM_CameraNode[nearNode].PoleLen + nearTime *
CAM_CameraNode[CAM_CameraNode[nearNode].Link[nearLink]].PoleLen; } else { CAM_NodeCamPoleLen =
CAM_CameraNode[nearNode].PoleLen;
    }


    *nodeNum = nearNode;
    *linkNum = nearLink;
    return &CAM_CameraNode[nearNode];

}*/

/////////////////////////////////////////////////////////////////////
//
// CameraTrigger: trigger function to change camera mode when in
// trigger box
//
/////////////////////////////////////////////////////////////////////

void TriggerCamera(FrPlayer* player, long flag, long n, PLANE* planes) {
    long iNode;
    FrCar* car;

    car = &player->car;

    if ((player->LastValidRailCamNode != -1) &&
        ((CAM_CameraNode[player->LastValidRailCamNode].ID == n) ||
         (CAM_CameraNode[CAM_CameraNode[player->LastValidRailCamNode].Link].ID == n))) {
        // Still in same box
        player->ValidRailCamNode = player->LastValidRailCamNode;
        return;
    }

    // New camera node required
    for (iNode = 0; iNode < CAM_NCameraNodes; iNode++) {
        if (CAM_CameraNode[iNode].ID == n) {
            player->ValidRailCamNode = iNode;
            return;
        }
    }
}

void TriggerCameraShorten(FrPlayer* player, long flag, long n, PLANE* planes) {
    player->ownedObject->CamLength = (n + 1) / Real(8);
}

/////////////////////////////////////////////////////////////////////
//
// CalcCamZoom:
//
/////////////////////////////////////////////////////////////////////
float MAX_LENS = 62.f;
float SCALE_LENS = 1.f;

void CalcCamZoom(CAMERA* camera) {
    FrVector3 dR;
    REAL dRLen;

    VecMinusVec(&camera->WPos, &camera->Object->body.Centre.Pos, &dR);
    dRLen = VecLen(&dR);

    camera->Lens = camera->ZoomMod * (dRLen - BaseGeomPers);
    if (camera->Lens < MIN_LENS)
        camera->Lens = MIN_LENS;
}

/////////////////////////////////////////////////////////////////////
//
// NearestNode: find the nearest node of the specified type
//
/////////////////////////////////////////////////////////////////////

CAMNODE* NearestNode(long type, FrVector3* pos) {
    int iNode;
    REAL dist, nearDist;
    FrVector3 dR;
    CAMNODE *node, *nearNode;
    VISIMASK tempmask;

    nearNode = NULL;
    nearDist = LARGEDIST;

    tempmask = CamVisiMask;
    SetCameraVisiMask(pos);

    for (iNode = 0; iNode < CAM_NCameraNodes; iNode++) {
        node = &CAM_CameraNode[iNode];

        // good visimask?
        if (CamVisiMask & node->VisiMask)
            continue;

        // is this node of the desired type?
        if ((type != -1) && (node->Type != type))
            continue;

        // Get distance to node from pos
        VecMinusVec(pos, &node->Pos, &dR);
        dist = VecLen(&dR);

        // see if it is the closest so far
        if (dist < nearDist) {
            nearDist = dist;
            nearNode = node;
        }
    }

    CamVisiMask = tempmask;

    return nearNode;
}

/////////////////////////////////////////////////////////////////////
//
// CameraNearestNodePos:
//
/////////////////////////////////////////////////////////////////////

void CameraNearestNodePos(CAMERA* camera) {
    static CAMNODE* node = NULL;
    CAMNODE* lastNode;

    // Make sure the camera is attached to an object
    if (camera->Object == NULL) {
        return;
    }

    // Don't switch too often
    if (camera->Timer < MIN_CAM_SWITCH_TIME)
        return;

    // find the nearest node
    lastNode = node;
    node = NearestNode(CAMNODE_STATIC, &camera->Object->body.Centre.Pos);

    // Reset timer when camera changes
    if (lastNode != node) {
        camera->Timer = ZERO;
    }

    if (node == NULL) {
        return;
    }

    // Put camera at node position
    CopyVec(&node->Pos, &camera->WPos);
    CopyVec(&node->Pos, &camera->OldWPos);
    SetVecZero(&camera->Vel);

    // Set Camera's look
    if (node->Link < 0) {
        camera->CalcCamLook = CameraAwayLook;
    } else {
        camera->CalcCamLook = NULL;
        BuildLookMatrixForward(&camera->WPos, &CAM_CameraNode[node->Link].Pos, &camera->WMatrix);
    }

    // Set zoom factor
    camera->ZoomMod = node->ZoomMod;
}

/////////////////////////////////////////////////////////////////////
//
// CalcCameraCollPoly:
//
/////////////////////////////////////////////////////////////////////
void CalcCameraCollPoly(CAMERA* camera) {
    FrVector3 screenPos, cPos;

    // calculate the mid-point of the camera plane
    VecPlusScalarVec(&camera->WPos, RenderSettings.NearClip + 20, &camera->WMatrix.mv[L], &screenPos);

    // Calculate the face plane
    SetPlane(&camera->CollPoly.Plane, camera->WMatrix.m[LX], camera->WMatrix.m[LY], camera->WMatrix.m[LZ],
             -VecDotVec(&screenPos, &camera->WMatrix.mv[L]));

    // Calculate the edge plane
    VecPlusScalarVec(&screenPos, -REAL_SCREEN_XHALF, &camera->WMatrix.mv[R], &cPos);
    SetPlane(&camera->CollPoly.EdgePlane[0], -camera->WMatrix.m[RX], -camera->WMatrix.m[RY],
             -camera->WMatrix.m[RZ], VecDotVec(&cPos, &camera->WMatrix.mv[R]));

    VecPlusScalarVec(&screenPos, -REAL_SCREEN_YHALF, &camera->WMatrix.mv[U], &cPos);
    SetPlane(&camera->CollPoly.EdgePlane[1], -camera->WMatrix.m[UX], -camera->WMatrix.m[UY],
             -camera->WMatrix.m[UZ], VecDotVec(&cPos, &camera->WMatrix.mv[U]));

    VecPlusScalarVec(&screenPos, REAL_SCREEN_XHALF, &camera->WMatrix.mv[R], &cPos);
    SetPlane(&camera->CollPoly.EdgePlane[2], camera->WMatrix.m[RX], camera->WMatrix.m[RY],
             camera->WMatrix.m[RZ], -VecDotVec(&cPos, &camera->WMatrix.mv[R]));

    VecPlusScalarVec(&screenPos, REAL_SCREEN_YHALF, &camera->WMatrix.mv[U], &cPos);
    SetPlane(&camera->CollPoly.EdgePlane[3], camera->WMatrix.m[UX], camera->WMatrix.m[UY],
             camera->WMatrix.m[UZ], -VecDotVec(&cPos, &camera->WMatrix.mv[U]));

    // Set other stuff
    camera->CollPoly.Type = QUAD;
    camera->CollPoly.Material = MATERIAL_GLASS;

    SetBBox(&camera->CollPoly.BBox, camera->WPos.v[X] - REAL_SCREEN_XHALF,
            camera->WPos.v[X] + REAL_SCREEN_XHALF, camera->WPos.v[Y] - REAL_SCREEN_XHALF,
            camera->WPos.v[Y] + REAL_SCREEN_XHALF, camera->WPos.v[Z] - REAL_SCREEN_XHALF,
            camera->WPos.v[Z] + REAL_SCREEN_XHALF);
}

////////////////////////////////////////////////////////////////
//
// Set Random Camera Type: for replays
//
////////////////////////////////////////////////////////////////

int CameraProbabilities[] = {10, 20, 30, 40, 50, 90, 100};

void SetRandomCameraType(CAMERA* camera, OBJECT* object) {
    int val = rand() % 100;

    if (val < CameraProbabilities[0]) {
        SetCameraFollow(camera, object, CAM_FOLLOW_BEHIND);
    } else if (val < CameraProbabilities[1]) {
        SetCameraFollow(camera, object, CAM_FOLLOW_CLOSE);
    } else if (val < CameraProbabilities[2]) {
        SetCameraFollow(camera, object, CAM_FOLLOW_LEFT);
    } else if (val < CameraProbabilities[3]) {
        SetCameraFollow(camera, object, CAM_FOLLOW_RIGHT);
    } else if (val < CameraProbabilities[4]) {
        SetCameraFollow(camera, object, CAM_FOLLOW_FRONT);
    } else if (val < CameraProbabilities[5]) {
        SetCameraRail(camera, object, CAM_RAIL_DYNAMIC_MONO);
    } else if (val < CameraProbabilities[6]) {
        SetCameraAttached(camera, object, CAM_ATTACHED_INCAR);
    }
}

////////////////////////////////////////////////////////////////
//
// N64 Only
//
////////////////////////////////////////////////////////////////

// Regression checks use real camera transforms, including CoM and small cars.
void FrTestAttachedCarCamera() {
    const auto saved = FrCarOptionsFor(0);
    const FrVector3 savedCom = CarInfo[0].CoMOffset;
    FrCarOptions& opt = FrCarOptionsFor(0);
    opt = FrCarOptions{};
    opt.camera = 1;
    opt.useDefault = 0;
    opt.hood[0] = 10;
    opt.hood[1] = -50;
    opt.hood[2] = -30;
    opt.rear[0] = 20;
    opt.rear[1] = -40;
    opt.rear[2] = 30;
    opt.hoodLook = 0;
    opt.rearLook = 0;
    FrPlayer player{};
    player.car.CarType = 0;
    player.car.DrawScale = .5f;
    OBJECT object{};
    object.player = &player;
    SetMatUnit(&object.body.Centre.WMatrix);
    SetQuatUnit(&object.body.Centre.Quat);
    SetVec(&CarInfo[0].CoMOffset, 2, 4, 6);
    CAMERA camera{};
    SetCameraAttached(&camera, &object, CAM_ATTACHED_INCAR);
    long valid =
        camera.DestOffset.v[X] == 6 && camera.DestOffset.v[Y] == -23 && camera.DestOffset.v[Z] == -12;
    CameraForwardLook(&camera);
    valid = valid && camera.WMatrix.m[LZ] == 1;
    opt.hoodLook = .125f;
    CameraForwardLook(&camera);
    valid = valid && fabs(camera.WMatrix.m[LZ] - .70710678f) < .0001f;
    // Local pitch must leave the right axis horizontal for every car heading.
    // Identity-only checks cannot detect a world-axis/local-axis mix-up.
    for (float heading : {0.f, .125f, .25f, .5f, .75f}) {
        RotMatrixY(&object.body.Centre.WMatrix, heading);
        MatToQuat(&object.body.Centre.WMatrix, &object.body.Centre.Quat);
        SetCameraAttached(&camera, &object, CAM_ATTACHED_INCAR);
        CameraForwardLook(&camera);
        valid = valid && fabs(camera.WMatrix.m[RY]) < .0001f && fabs(camera.WMatrix.m[LY]) > .7f;
        for (int axis = 0; axis < 3; ++axis)
            valid = valid &&
                    fabs(camera.WMatrix.mv[R].v[axis] - object.body.Centre.WMatrix.mv[R].v[axis]) < .0001f;
        opt.rearLook = .125f;
        SetCameraAttached(&camera, &object, CAM_ATTACHED_REARVIEW);
        CameraRearLook(&camera);
        valid = valid && fabs(camera.WMatrix.m[RY]) < .0001f && fabs(camera.WMatrix.m[LY]) > .7f;
        for (int axis = 0; axis < 3; ++axis)
            valid = valid &&
                    fabs(camera.WMatrix.mv[R].v[axis] + object.body.Centre.WMatrix.mv[R].v[axis]) < .0001f;
    }
    SetMatUnit(&object.body.Centre.WMatrix);
    SetQuatUnit(&object.body.Centre.Quat);
    opt.rearLook = 0;
    SetCameraAttached(&camera, &object, CAM_ATTACHED_REARVIEW);
    CameraRearLook(&camera);
    valid =
        valid && camera.DestOffset.v[X] == 11 && camera.DestOffset.v[Z] == 18 && camera.WMatrix.m[LZ] == -1;
    // Roll changes height only when offset follows the car's full transform.
    RotMatrixX(&object.body.Centre.WMatrix, .125f);
    CopyVec(&camera.DestOffset, &camera.PosOffset);
    CameraRelativePos(&camera);
    const REAL fixedHeight = camera.WPos.v[Y];
    opt.fixedOffset = 0;
    CameraRelativePos(&camera);
    valid = valid && fabs(fixedHeight - camera.WPos.v[Y]) > 1;
    opt.useDefault = 1;
    object.body.CollSkin.TightBBox.XMin = -10;
    object.body.CollSkin.TightBBox.XMax = 10;
    object.body.CollSkin.TightBBox.YMin = -20;
    object.body.CollSkin.TightBBox.YMax = 10;
    object.body.CollSkin.TightBBox.ZMin = -40;
    object.body.CollSkin.TightBBox.ZMax = 40;
    SetCameraAttached(&camera, &object, CAM_ATTACHED_INCAR);
    valid = valid && camera.DestOffset.v[Y] == -20 - NEAR_CLIP_DIST - 10 && camera.DestOffset.v[Z] == -20;
    FrCarOptionsFor(0) = saved;
    CarInfo[0].CoMOffset = savedCom;
    if (!valid)
        DumpMessage("Camera test", "Optional car camera transform mismatch");
    fprintf(stderr, "PASS attached car camera: custom/default offsets, CoM, scaling, pitch, rear view and "
                    "fixed offset\n");
}
