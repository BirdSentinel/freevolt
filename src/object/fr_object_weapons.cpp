#include "system/fr_system_pointer_types.h"
#include "race/fr_replay_archive.h"
//-----------------------------------------------------------------------------
// File: fr_object_weapons.cpp
//
// Desc:
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#include "network/fr_network_session.h"
#include "system/fr_system_engine.h"
extern void FrSetModelDeformation(const FrVector3*, float, float, float, float);
#include "system/fr_system_globals.h"
#include "object/fr_object_weapons.h"
#include "camera/fr_camera_weapon_view.h"
#include "vehicle/fr_vehicle_car.h"
#include "vehicle/fr_vehicle_controls.h"
#include "race/fr_race_players.h"
#include "race/fr_race_split_screen.h"
#include "math/fr_math_geometry.h"
#include "physics/fr_physics_motion.h"
#include "physics/fr_physics_force_fields.h"
#include "system/fr_system_timing.h"
#include "render/fr_render_objects.h"
#include "render/fr_render_sparks.h"
#include "render/fr_render_shadows.h"
#include "object/fr_object_factory.h"
#include "render/fr_render_visibility.h"
#include "render/fr_render_mirrors.h"
#include "input/fr_input_device.h"
#include "ui/fr_ui_text.h"
#include "camera/fr_camera_camera.h"
#include "nav/fr_nav_dispatch.h"
#include "race/fr_race_replay.h"
#include "render/fr_render_lighting.h"
#include "object/fr_object_pickups.h"
#include "race/fr_race_boat.h"
#include "race/fr_race_boat_runtime.h"
#include "ui/fr_ui_title_screen.h"

#include "sound/fr_sound_effect_engine.h"

// prototypes

void FireWorkMove(OBJECT* obj);
void FireworkExplode(OBJECT* obj);
void TurboAIHandler(OBJECT* obj);
void TurboMoveHandler(OBJECT* obj);
void PuttyBombMove(OBJECT* obj);
void AttachWeaponCamera(OBJECT* obj);
void DetachWeaponCamera(OBJECT* obj);
void FireWorkMoveAndHome(OBJECT* obj);
void MoveShockwave(OBJECT* obj);

// globals

extern long OilSlickCount;
extern OILSLICK_LIST OilSlickList[OILSLICK_LIST_MAX];

static FrVector3 WaterBombVel = {0.0f, -500.0f, 4000.0f};
static FrVector3 WaterBombOff = {0.0f, -32.0f, 0.0f};
static FrVector3 WaterBombFireOff = {0.0f, -16.0f, 80.0f};
static FrVector3 BombSmokeVel = {0.0f, -80.0f, 0.0f};

//////////////////////////
// reset oil slick list //
//////////////////////////

///////////////////////////////
// create multiplayer weapon //
///////////////////////////////

/////////////////////////
// process weapon data //
/////////////////////////

////////////////////////////////
// send target status message //
////////////////////////////////

///////////////////////////////////
// process target status message //
///////////////////////////////////

/////////////////
// init weapon //
/////////////////

long InitShockwave(OBJECT* obj, FrObjectInitArg* flags) {
    SHOCKWAVE_OBJ* shockwave = (SHOCKWAVE_OBJ*)obj->Data;

    // remember owner player

    obj->player = (FrPlayer*)flags[0];

    // setup

    shockwave->Alive = TRUE;
    shockwave->Age = 0.0f;
    shockwave->TrailParticles = 0.0;
    shockwave->Reach = 1024.0f;

    RotTransVector(&obj->body.Centre.WMatrix, &obj->body.Centre.Pos, &obj->player->car.WeaponOffset,
                   &obj->body.Centre.Pos);
    VecEqScalarVec(&obj->body.Centre.Vel, SHOCKWAVE_VEL, &obj->body.Centre.WMatrix.mv[L]);

    VecPlusScalarVec(&obj->body.Centre.Pos, -SHOCKWAVE_VEL, &obj->body.Centre.Vel, &shockwave->OldPos);

    // setup handlers

    obj->aihandler = (AI_HANDLER)ShockwaveHandler;
    obj->renderhandler = (RENDER_HANDLER)RenderShockwave;
    obj->collisionHandler = (COLL_HANDLER)COL_BodyCollHandler;
    obj->movementHandler = (MOVE_HANDLER)MoveShockwave;

    // setup remote handler

    obj->remotehandler = (REMOTE_HANDLER)SendObjectData;
    InitRemoteObjectData(obj);

    // sfx

#ifdef OLD_AUDIO
    PlaySfx3D(SFX_SHOCKWAVE_FIRE, SFX_MAX_VOL, 22050, &obj->body.Centre.Pos, 2);
#else  // !OLD_AUDIO
    g_SoundEngine.Play3DSound(EFFECT_ShockFire, FALSE, obj);
#endif // !OLD_AUDIO

    // Physical properties

    obj->CollType = COLL_TYPE_BODY;

    obj->body.Centre.Mass = Real(1.0);
    obj->body.Centre.InvMass = ONE / Real(1.0);
    SetMat(&obj->body.BodyInertia, Real(100), ZERO, ZERO, ZERO, Real(100), ZERO, ZERO, ZERO, Real(100));
    SetMat(&obj->body.BodyInvInertia, ONE / Real(100), ZERO, ZERO, ZERO, ONE / Real(100), ZERO, ZERO, ZERO,
           ONE / Real(100));
    GetFrameInertia(&obj->body.BodyInvInertia, &obj->body.Centre.WMatrix, &obj->body.WorldInvInertia);

    obj->body.Centre.Hardness = Real(0.1);
    obj->body.Centre.Resistance = Real(0.0);
    obj->body.DefaultAngRes = Real(0.0);
    obj->body.AngResistance = Real(0.0);
    obj->body.AngResMod = Real(1.0);
    obj->body.Centre.Grip = Real(0.0);
    obj->body.Centre.StaticFriction = Real(0.0);
    obj->body.Centre.KineticFriction = Real(0.0);

    // Collision skin

    SetBodySphere(&obj->body);
    obj->body.CollSkin.Sphere = (SPHERE*)malloc(sizeof(SPHERE));
    SetVecZero(&obj->body.CollSkin.Sphere[0].Pos);
    obj->body.CollSkin.Sphere[0].Radius = SHOCKWAVE_RAD;
    obj->body.CollSkin.NSpheres = 1;
    CreateCopyCollSkin(&obj->body.CollSkin);
    MakeTightLocalBBox(&obj->body.CollSkin);
    InitWorldSkin(&obj->body.CollSkin, &obj->body.Centre.Pos, &obj->body.Centre.WMatrix);
    BuildWorldSkin(&obj->body.CollSkin, &obj->body.Centre.Pos, &obj->body.Centre.WMatrix);

    obj->body.CollSkin.AllowObjColls = FALSE;

    // setup light

    obj->Light = AllocLight();
    if (obj->Light) {
        obj->Light->Reach = 1024;
        obj->Light->Flag = LIGHT_FIXED | LIGHT_MOVING;
        obj->Light->Type = LIGHT_OMNI;
        obj->Light->r = 0;
        obj->Light->g = 0;
        obj->Light->b = 128;
    }

    // setup sfx
#ifdef OLD_AUDIO
    obj->Sfx3D = CreateSfx3D(SFX_SHOCKWAVE, SFX_MAX_VOL, 22050, TRUE, &obj->body.Centre.Pos, 2);
#else  // !OLD_AUDIO
    g_SoundEngine.Play3DSound(EFFECT_Shock, TRUE, obj, &obj->pSfxInstance);
#endif // !OLD_AUDIO
       // Add a force field

    /*SetBBox(&bBox, -shockwave->Reach, shockwave->Reach, -shockwave->Reach, shockwave->Reach,
    -shockwave->Reach, shockwave->Reach); SetVec(&bVec, shockwave->Reach / 2, shockwave->Reach / 2,
    shockwave->Reach / 2);
    //VecPlusScalarVec(&obj->body.Centre.Vel, -Real(12000), &UpVec, &dir);
    SetVec(&dir, obj->body.Centre.Vel.v[X], obj->body.Centre.Vel.v[Y] + Real(12000),
    obj->body.Centre.Vel.v[Z]); NormalizeVec(&dir); VecEqScalarVec(&axis, Real(50000),
    &obj->body.Centre.WMatrix.mv[R]); obj->Field = AddLinearTwistField( obj->player->ownobj->ObjID,
        FIELD_PRIORITY_MID,
        &obj->body.Centre.Pos,
        &obj->body.Centre.WMatrix,
        &bBox,
        &bVec,
        &dir,
        -Real(6000),
        &axis,
        ZERO);

    obj->FieldPriority = FIELD_PRIORITY_MAX;*/

    // return OK

    return TRUE;
}

////////////////////////////////////////////////////////////////
//
// Move Shockwave and blow away nearby cars
//
////////////////////////////////////////////////////////////////

#define SHOCKWAVE_REACH_SQ Real(1000000)

void MoveShockwave(OBJECT* obj) {
    FrPlayer* player;
    REAL dRLenSq, impUp, torque;
    FrVector3 dR;

    // Move the shockwave
    MOV_MoveBody(obj);

    // Check for nearby players
    for (player = PLR_PlayerHead; player != NULL; player = player->next) {

        if (player == obj->player)
            continue;

        // Is the car near enough?
        VecMinusVec(&player->car.Body->Centre.Pos, &obj->body.Centre.Pos, &dR);
        dR.v[Y] *= 10;
        dRLenSq = VecDotVec(&dR, &dR);
        if (dRLenSq > SHOCKWAVE_REACH_SQ) {
            continue;
        }

        // Lift Car off floor
        impUp = player->car.Body->Centre.Mass * (ONE - dRLenSq / SHOCKWAVE_REACH_SQ) * Real(4500) * TimeStep;
        player->car.Body->Centre.Impulse.v[Y] -= impUp;

        // Spin car a bit
        torque =
            player->car.Body->BodyInertia.m[XX] * (ONE - dRLenSq / SHOCKWAVE_REACH_SQ) * Real(100) * TimeStep;
        VecPlusEqScalarVec(&player->car.Body->AngImpulse, torque, &player->car.Body->Centre.WMatrix.mv[L]);

        // Make sure player reacts to it
        player->car.Body->Stacked = FALSE;
        player->car.Body->NoContactTime = ZERO;
        player->car.Body->NoMoveTime = ZERO;
    }
}

/////////////////
// init weapon //
/////////////////

long InitFirework(OBJECT* obj, FrObjectInitArg* flags) {
    REAL dRLen, speedMod;
    FrVector3 dR, dir;
    FrMatrix3* playerMat;
    FIREWORK_OBJ* firework = (FIREWORK_OBJ*)obj->Data;

    // set render flags

    obj->renderflag.envmap = FALSE;
    obj->renderflag.light = FALSE;

    // setup handlers

    obj->movementHandler = (MOVE_HANDLER)FireworkHandler;
    obj->CollType = COLL_TYPE_BODY;
    obj->collisionHandler = (COLL_HANDLER)COL_BodyCollHandler;

    // setup remote handler

    obj->remotehandler = (REMOTE_HANDLER)SendObjectData;
    InitRemoteObjectData(obj);

    // remember owner player

    obj->player = (FrPlayer*)flags[0];

    // if no player owner, just want an explosion
    if (obj->player == NULL) {
        firework->Exploded = FALSE;
        firework->Age = FIREWORK_MAX_AGE;
        firework->SmokeTime = ZERO;
        firework->SparkTime = ZERO;
        firework->Target = NULL;
        firework->Trail = NULL;
        firework->TrailTime = ZERO;
        obj->DefaultModel = -1;
        return TRUE;
    }

    // load default model

    obj->DefaultModel = LoadOneLevelModel(LEVEL_MODEL_FIREWORK, FALSE, obj->renderflag, TPAGE_FX1);
    if (obj->DefaultModel == -1)
        return FALSE;

    playerMat = &obj->player->car.Body->Centre.WMatrix;

    // misc
    firework->Exploded = FALSE;
    firework->Age = ZERO;
    firework->SmokeTime = ZERO;
    firework->SparkTime = ZERO;
    firework->Target = obj->player->PickupTarget;

    // offset pos
    RotTransVector(&obj->body.Centre.WMatrix, &obj->body.Centre.Pos, &obj->player->car.WeaponOffset,
                   &obj->body.Centre.Pos);
    obj->body.Centre.Pos.v[Y] += obj->player->car.Body->CollSkin.TightBBox.YMin;

    // Stop firework appearing halfway through walls
    VecPlusScalarVec(&obj->body.Centre.Pos, TO_LENGTH(Real(35)), &obj->player->car.Body->Centre.WMatrix.mv[L],
                     &dR);
    if (!FrReplaySimulatingEffects() && !LineOfSight(&obj->player->car.Body->Centre.Pos, &dR)) {
        // No line of sight - make firework explode
        firework->Exploded = FALSE;
        firework->Age = FIREWORK_MAX_AGE;
        firework->SmokeTime = ZERO;
        firework->SparkTime = ZERO;
        firework->Target = NULL;
        firework->Trail = NULL;
        firework->TrailTime = ZERO;
        obj->DefaultModel = -1;
        return TRUE;
    }

    // Physical properties
    obj->body.Centre.Mass = Real(0.1f);
    obj->body.Centre.InvMass = ONE / Real(0.1f);
    SetMat(&obj->body.BodyInertia, Real(100), ZERO, ZERO, ZERO, Real(100), ZERO, ZERO, ZERO, Real(100));
    SetMat(&obj->body.BodyInvInertia, ONE / Real(100), ZERO, ZERO, ZERO, ONE / Real(100), ZERO, ZERO, ZERO,
           ONE / Real(100));

    obj->body.Centre.Hardness = Real(0.7);
    obj->body.Centre.Resistance = Real(0.003);
    obj->body.DefaultAngRes = Real(0.01);
    obj->body.AngResistance = Real(0.01);
    obj->body.AngResMod = Real(1.0);
    obj->body.Centre.Grip = Real(0.015);
    obj->body.Centre.StaticFriction = Real(1.5);
    obj->body.Centre.KineticFriction = Real(1.1);

    // Collision skin
    SetBodyConvex(&obj->body);
    obj->body.CollSkin.AllowObjColls = TRUE;
    obj->body.CollSkin.NConvex = LevelModel[obj->DefaultModel].CollSkin.NConvex;
    obj->body.CollSkin.NSpheres = LevelModel[obj->DefaultModel].CollSkin.NSpheres;
    obj->body.CollSkin.Convex = LevelModel[obj->DefaultModel].CollSkin.Convex;
    obj->body.CollSkin.Sphere = LevelModel[obj->DefaultModel].CollSkin.Sphere;
    CopyBBox(&LevelModel[obj->DefaultModel].CollSkin.TightBBox, &obj->body.CollSkin.TightBBox);
    CreateCopyCollSkin(&obj->body.CollSkin);
    InitWorldSkin(&obj->body.CollSkin, &obj->body.Centre.Pos, &obj->body.Centre.WMatrix);
    BuildWorldSkin(&obj->body.CollSkin, &obj->body.Centre.Pos, &obj->body.Centre.WMatrix);

    // vel and matrix
    if (firework->Target != NULL) {
        VecMinusVec(&firework->Target->body.Centre.Pos, &obj->body.Centre.Pos, &dR);
        VecMinusVec(&obj->body.Centre.Pos, &firework->Target->body.Centre.Pos, &dir);
        dRLen = VecLen(&dR) / 2;
        speedMod = (dRLen - TARGET_RANGE_MIN) / (TARGET_RANGE_MAX - TARGET_RANGE_MIN);
        speedMod = (speedMod * speedMod * speedMod * speedMod) / 8;
    } else {
        dRLen = TARGET_RANGE_MAX / 3;
        VecEqScalarVec(&dir, dRLen / TARGET_RANGE_MAX - ONE, &playerMat->mv[L]);
        speedMod = ONE / 4;
    }
    VecPlusEqScalarVec(&dir, dRLen / TARGET_RANGE_MAX, &playerMat->mv[U]);
    NormalizeVec(&dir);
    CopyVec(&dir, &obj->body.Centre.WMatrix.mv[U]);
    BuildMatrixFromUp(&obj->body.Centre.WMatrix);
    SetBodyPos(&obj->body, &obj->body.Centre.Pos, &obj->body.Centre.WMatrix);
    VecPlusScalarVec(&obj->player->car.Body->Centre.Vel, 1500 * speedMod, &dir, &obj->body.Centre.Vel);

    // setup sfx
#ifdef OLD_AUDIO
    obj->Sfx3D = CreateSfx3D(SFX_FIREWORK, SFX_MAX_VOL, 22050, FALSE, &obj->body.Centre.Pos, 2);
#else  // !OLD_AUDIO
    g_SoundEngine.Play3DSound(EFFECT_FireworkFire, FALSE, obj, &obj->pSfxInstance);
#endif // !OLD_AUDIO
    // Set up the trail
    // Replay owns the complete trail pool. A locally allocated trail would
    // alias a recorded spark when that pool is restored after this constructor.
    firework->Trail = FrReplaySimulatingEffects() ? NULL : GetFreeTrail(TRAIL_SMOKE);
    if (firework->Trail != NULL) {
        CopyVec(&obj->body.Centre.Pos, &firework->Trail->Pos[0]);
        firework->TrailTime = ZERO;
    }

    // Add the weapon camera if it is available and wanted
    if (firework->Target != NULL && FrWeaponCameraAllowed() &&
        (obj->player == PLR_LocalPlayer || firework->Target == PLR_LocalPlayer->ownedObject)) {
        AttachWeaponCamera(obj);
    }

    // return OK
    return TRUE;
}

/////////////////
// init weapon //
/////////////////

long InitPuttyBomb(OBJECT* obj, FrObjectInitArg* flags) {
    PUTTYBOMB_OBJ* bomb;
    PUTTYBOMB_VERT* vert;
    MODEL* model;
    long i;

    // remember owner player

    obj->player = (FrPlayer*)flags[0];

    // Can't have two bombs on one player

    if (obj->player->car.IsBomb && !flags[1])
        return FALSE;

    // set render flags

    obj->renderflag.envmap = FALSE;
    obj->renderflag.light = FALSE;
    obj->renderflag.reflect = FALSE;
    obj->renderflag.meshfx = FALSE;

    // setup handlers

    obj->aihandler = (AI_HANDLER)PuttyBombHandler;
    obj->movementHandler = (MOVE_HANDLER)PuttyBombMove;
    obj->renderhandler = NULL;

    // load bang model
    obj->DefaultModel = LoadOneLevelModel(LEVEL_MODEL_BOMBBALL, FALSE, obj->renderflag, 0);
    if (obj->DefaultModel == -1)
        return FALSE;

    // No collision

    obj->CollType = COLL_TYPE_NONE;
    obj->body.CollSkin.AllowObjColls = FALSE;
    obj->body.CollSkin.AllowWorldColls = FALSE;

    // alloc + setup bomb
    obj->Data =
        malloc(sizeof(PUTTYBOMB_OBJ) + sizeof(PUTTYBOMB_VERT) * LevelModel[obj->DefaultModel].Model.VertNum);
    if (!obj->Data)
        return FALSE;
    bomb = (PUTTYBOMB_OBJ*)obj->Data;
    // A restored explosion can bypass PuttyBombHandler's detonation setup.
    // Initialize every field before either native or restored state is applied.
    memset(bomb, 0, sizeof(*bomb));

    obj->player->car.IsBomb = TRUE;
    obj->player->car.NoReturnTimer = PUTTYBOMB_NORETURN_TIME;
    bomb->OrigAerialLen = obj->player->car.Aerial.Length;

    if (!flags[1]) // puttybomb
    {
        bomb->Timer = PUTTYBOMB_COUNTDOWN;
        obj->player->car.WillDetonate = FALSE;
    } else // clone bang
    {
        bomb->Timer = 0.0f;
        obj->player->car.WillDetonate = TRUE;
    }

    // init bang model + verts
    model = &LevelModel[obj->DefaultModel].Model;

    for (i = 0; i < model->PolyNum; i++) {
        model->PolyPtr[i].Tpage = TPAGE_FX1;
        model->PolyPtr[i].Type |= POLY_DOUBLE | POLY_SEMITRANS | POLY_SEMITRANS_ONE;

        *(long*)&model->PolyRGB[i].rgb[0] = 0xffffff;
        *(long*)&model->PolyRGB[i].rgb[1] = 0xffffff;
        *(long*)&model->PolyRGB[i].rgb[2] = 0xffffff;
        *(long*)&model->PolyRGB[i].rgb[3] = 0xffffff;
    }

    vert = (PUTTYBOMB_VERT*)(bomb + 1);
    for (i = 0; i < LevelModel[obj->DefaultModel].Model.VertNum; i++) {
        vert[i].Time = frand(RAD);
        vert[i].TimeAdd = frand(5.0f) + 5.0f;
        if (rand() & 1)
            vert[i].TimeAdd = -vert[i].TimeAdd;
    }

    // init sfx

    if (!flags[1]) {
#ifdef OLD_AUDIO
        obj->Sfx3D = CreateSfx3D(SFX_FUSE, SFX_MAX_VOL, 22050, TRUE, &obj->player->car.Body->Centre.Pos, 2);
#else  // !OLD_AUDIO
        g_SoundEngine.PlaySubmixedSound(EFFECT_Fuse, TRUE, obj->player->car.pSourceMix, &obj->pSfxInstance);
#endif // !OLD_AUDIO
    }
    // return OK

    return TRUE;
}

/////////////////
// init weapon //
/////////////////

long InitWaterBomb(OBJECT* obj, FrObjectInitArg* flags) {
    WATERBOMB_OBJ* bomb = (WATERBOMB_OBJ*)obj->Data;
    FrVector3 vec;

    // render flags

    obj->renderflag.light = FALSE;

    // setup handlers

    obj->aihandler = (AI_HANDLER)WaterBombHandler;
    obj->collisionHandler = (COLL_HANDLER)COL_BodyCollHandler;
    obj->movementHandler = (MOVE_HANDLER)MOV_MoveBody;
    obj->renderhandler = (RENDER_HANDLER)RenderWaterBomb;

    // setup remote handler

    obj->remotehandler = (REMOTE_HANDLER)SendObjectData;
    InitRemoteObjectData(obj);

    // load default model

    obj->DefaultModel = LoadOneLevelModel(LEVEL_MODEL_WATERBOMB, FALSE, obj->renderflag, 0);
    if (obj->DefaultModel == -1)
        return FALSE;

    // remember owner player

    obj->player = (FrPlayer*)flags[0];

    // setup waterbomb

    bomb->Age = 0.0f;
    bomb->WaterTime = 0.0f;
    bomb->BangTol = frand(WATERBOMB_BANG_VAR) + WATERBOMB_BANG_MIN;
    bomb->ScalarHoriz = Real(1);
    bomb->ScalarVert = Real(1);

    // pos / vel

    //  RotTransVector(&obj->body.Centre.WMatrix, &obj->body.Centre.Pos, &obj->player->car.WeaponOffset,
    //  &obj->body.Centre.Pos);
    RotTransVector(&obj->body.Centre.WMatrix, &obj->body.Centre.Pos, &WaterBombFireOff,
                   &obj->body.Centre.Pos);
    RotVector(&obj->body.Centre.WMatrix, &WaterBombVel, &vec);
    //  AddVector(&obj->player->car.Body->Centre.Vel, &vec, &obj->body.Centre.Vel);
    SetVector(&obj->body.Centre.Vel, vec.v[X] + obj->player->car.Body->Centre.Vel.v[X], vec.v[Y],
              vec.v[Z] + obj->player->car.Body->Centre.Vel.v[Z]);

    VecEqScalarVec(&obj->body.AngVel, -15.0f, &obj->body.Centre.WMatrix.mv[R]);

    // Check for line of sight to start position
    if (!LineOfSight(&obj->player->car.Body->Centre.Pos, &obj->body.Centre.Pos)) {
        // explode waterbomb straght away
        bomb->BangTol = ZERO;
        obj->body.BangMag = ONE;
        CopyVec(&obj->player->car.Body->Centre.Pos, &obj->body.Centre.Pos);
        SetPlane(&obj->body.BangPlane, -obj->player->car.Body->Centre.WMatrix.m[LX],
                 -obj->player->car.Body->Centre.WMatrix.m[LY], -obj->player->car.Body->Centre.WMatrix.m[LZ],
                 ZERO);
    }

    // setup sfx
#ifdef OLD_AUDIO
    obj->Sfx3D = CreateSfx3D(SFX_WATERBOMB, SFX_MAX_VOL, 22050, TRUE, &obj->body.Centre.Pos, 2);
    PlaySfx3D(SFX_WATERBOMB_FIRE, SFX_MAX_VOL, 22050, &obj->body.Centre.Pos, 2);
#else  // !OLD_AUDIO
    g_SoundEngine.Play3DSound(EFFECT_WaterBomb, TRUE, obj, &obj->pSfxInstance);
    g_SoundEngine.Play3DSound(EFFECT_WaterBombFire, FALSE, obj);
#endif // !OLD_AUDIO
       // Physical properties

    obj->body.Centre.Mass = Real(0.6f);
    obj->body.Centre.InvMass = ONE / Real(0.6f);
    SetMat(&obj->body.BodyInertia, Real(100), ZERO, ZERO, ZERO, Real(100), ZERO, ZERO, ZERO, Real(100));
    SetMat(&obj->body.BodyInvInertia, ONE / Real(100), ZERO, ZERO, ZERO, ONE / Real(100), ZERO, ZERO, ZERO,
           ONE / Real(100));
    GetFrameInertia(&obj->body.BodyInvInertia, &obj->body.Centre.WMatrix, &obj->body.WorldInvInertia);

    obj->body.Centre.Hardness = Real(0.2);
    obj->body.Centre.Resistance = Real(0.001);
    obj->body.DefaultAngRes = Real(0.005);
    obj->body.AngResistance = Real(0.005);
    obj->body.AngResMod = Real(1.0);
    obj->body.Centre.Grip = Real(0.02);
    obj->body.Centre.StaticFriction = Real(2.0);
    obj->body.Centre.KineticFriction = Real(1.5);

    // Collision skin

    obj->CollType = COLL_TYPE_BODY;
    SetBodySphere(&obj->body);
    obj->body.CollSkin.Sphere = (SPHERE*)malloc(sizeof(SPHERE));
    CopyVec(&WaterBombOff, &obj->body.CollSkin.Sphere[0].Pos);
    obj->body.CollSkin.Sphere[0].Radius = WATERBOMB_RADIUS;
    obj->body.CollSkin.NSpheres = 1;
    CreateCopyCollSkin(&obj->body.CollSkin);
    MakeTightLocalBBox(&obj->body.CollSkin);
    InitWorldSkin(&obj->body.CollSkin, &obj->body.Centre.Pos, &obj->body.Centre.WMatrix);
    BuildWorldSkin(&obj->body.CollSkin, &obj->body.Centre.Pos, &obj->body.Centre.WMatrix);

    // return OK

    return TRUE;
}

/////////////////
// init weapon //
/////////////////

long InitElectroPulse(OBJECT* obj, FrObjectInitArg* flags) {
    long i, ram;
    intptr_t off;
    REAL mul;
    ELECTROPULSE_OBJ* electro;
    MODEL *smodel, *dmodel;
    ELECTROPULSE_VERT* evert;

    // set render flags

    obj->renderflag.envmap = FALSE;
    obj->renderflag.light = FALSE;
    obj->renderflag.reflect = FALSE;
    obj->renderflag.meshfx = FALSE;

    // setup handlers

    obj->aihandler = (AI_HANDLER)ElectroPulseHandler;
    obj->renderhandler = (RENDER_HANDLER)RenderElectroPulse;

    // remember owner player

    obj->player = (FrPlayer*)flags[0];

    // calc + alloc ram

    smodel = &obj->player->car.Models->Body[0];
    ram = sizeof(ELECTROPULSE_OBJ);

    ram += sizeof(MODEL_POLY) * smodel->PolyNum;
    ram += sizeof(POLY_RGB) * smodel->PolyNum;
    ram += sizeof(MODEL_VERTEX) * smodel->VertNum;
    ram += sizeof(ELECTROPULSE_VERT) * smodel->VertNum;

    obj->Data = malloc(ram);
    if (!obj->Data)
        return FALSE;

    // setup electro pulse

    electro = (ELECTROPULSE_OBJ*)obj->Data;
    electro->Age = 0.0f;
    electro->JumpFlag = 0;
#ifdef OLD_AUDIO
    electro->ZapSfx = NULL;
#else
    electro->pZapSound = NULL;
#endif

    // setup model

    dmodel = &electro->Model;
    memcpy(dmodel, smodel, sizeof(MODEL));
    dmodel->PolyPtr = (MODEL_POLY*)(electro + 1);
    dmodel->PolyRGB = (POLY_RGB*)(dmodel->PolyPtr + dmodel->PolyNum);
    dmodel->VertPtr = (MODEL_VERTEX*)(dmodel->PolyRGB + dmodel->PolyNum);

    off = (intptr_t)dmodel->VertPtr - (intptr_t)smodel->VertPtr;

    for (i = 0; i < dmodel->PolyNum; i++) {
        dmodel->PolyPtr[i] = smodel->PolyPtr[i];

        dmodel->PolyPtr[i].Type |= POLY_SEMITRANS | POLY_SEMITRANS_ONE;
        dmodel->PolyPtr[i].Tpage = TPAGE_FX1;

        dmodel->PolyPtr[i].v0 = (MODEL_VERTEX*)((intptr_t)dmodel->PolyPtr[i].v0 + off);
        dmodel->PolyPtr[i].v1 = (MODEL_VERTEX*)((intptr_t)dmodel->PolyPtr[i].v1 + off);
        dmodel->PolyPtr[i].v2 = (MODEL_VERTEX*)((intptr_t)dmodel->PolyPtr[i].v2 + off);
        dmodel->PolyPtr[i].v3 = (MODEL_VERTEX*)((intptr_t)dmodel->PolyPtr[i].v3 + off);

        *(long*)&dmodel->PolyRGB[i].rgb[0] = 0;
        *(long*)&dmodel->PolyRGB[i].rgb[1] = 0;
        *(long*)&dmodel->PolyRGB[i].rgb[2] = 0;
        *(long*)&dmodel->PolyRGB[i].rgb[3] = 0;
    }

    for (i = 0; i < dmodel->VertNum; i++) {
        dmodel->VertPtr[i] = smodel->VertPtr[i];

        mul = 2.0f / Length((FrVector3*)&dmodel->VertPtr[i].x) + 1.0f;
        dmodel->VertPtr[i].x *= mul;
        dmodel->VertPtr[i].y *= mul;
        dmodel->VertPtr[i].z *= mul;
    }

    // setup electro verts

    evert = (ELECTROPULSE_VERT*)(dmodel->VertPtr + dmodel->VertNum);
    for (i = 0; i < dmodel->VertNum; i++) {
        evert[i].Time = frand(RAD);
        evert[i].TimeAdd = frand(5.0f) + 1.0f;
        if (rand() & 1)
            evert[i].TimeAdd = -evert[i].TimeAdd;
    }

    // setup light

    obj->Light = AllocLight();
    if (obj->Light) {
        obj->Light->Reach = 768;
        obj->Light->Flag = LIGHT_FIXED | LIGHT_MOVING;
        obj->Light->Type = LIGHT_OMNI;
        obj->Light->r = 0;
        obj->Light->g = 0;
        obj->Light->b = 0;
    }

    // No collision

    obj->CollType = COLL_TYPE_NONE;
    obj->body.CollSkin.AllowObjColls = FALSE;
    obj->body.CollSkin.AllowWorldColls = FALSE;

    // setup sfx

#ifdef OLD_AUDIO
    obj->Sfx3D = CreateSfx3D(SFX_ELECTROPULSE, SFX_MAX_VOL, 22050, TRUE, &obj->body.Centre.Pos, 2);
#else  // !OLD_AUDIO
    g_SoundEngine.PlaySubmixedSound(EFFECT_Electro, TRUE, obj->player->car.pSourceMix, &obj->pSfxInstance);
#endif // !OLD_AUDIO

    // return OK

    return TRUE;
}

/////////////////
// init weapon //
/////////////////

long InitOilSlick(OBJECT* obj, FrObjectInitArg* flags) {
    OILSLICK_OBJ* oil = (OILSLICK_OBJ*)obj->Data;
    FrCar* car;
    REAL time;
    FrVector3 vec;

    // setup handlers

    obj->aihandler = (AI_HANDLER)OilSlickHandler;
    obj->renderhandler = (RENDER_HANDLER)RenderOilSlick;

    // remember owner player

    obj->player = (FrPlayer*)flags[0];

    // setup

    car = &obj->player->car;

    oil->Mode = 0;
    oil->Age = 0.0f;

    //  CopyVec(&car->Body->Centre.Pos, &obj->body.Centre.Pos);
    VecPlusScalarVec(&obj->player->car.Body->Centre.Pos, obj->player->car.Body->CollSkin.TightBBox.ZMin,
                     &obj->player->car.Body->Centre.WMatrix.mv[L], &obj->body.Centre.Pos);

    SetVector(&obj->body.Centre.Vel, 0, 128.0f, 0);

    SetVector(&vec, obj->body.Centre.Pos.v[X], obj->body.Centre.Pos.v[Y] + 1000.0f,
              obj->body.Centre.Pos.v[Z]);
    LineOfSightDist(&obj->body.Centre.Pos, &vec, &time, NULL);
    if (time > 0.0f && time < 1.0f)
        oil->LandHeight = obj->body.Centre.Pos.v[Y] + time * 1000.0f;
    else
        oil->LandHeight = vec.v[Y];

    oil->MaxSize = (REAL)flags[1];

    // Boat Racing: a slick dropped over water floats on the surface instead of
    // sinking to the bottom, and spreads wider than on tarmac.
    oil->Floating = FALSE;
    if (FrBoatRacingActive()) {
        const FrVector3& p = obj->body.Centre.Pos;
        // Overlapping waterboxes exist on some levels (boat_beach has a stray
        // deeper box loaded first), so use the highest surface (smallest Y,
        // Y is down), which is the one boats float on.
        for (OBJECT* water = NextObjectOfType(OBJ_ObjectHead, OBJECT_TYPE_WATERBOX); water;
             water = NextObjectOfType(water->next, OBJECT_TYPE_WATERBOX)) {
            auto* box = static_cast<WATERBOX_OBJ*>(water->Data);
            if (!box || !water->aihandler)
                continue;
            if (p.v[X] >= box->Box.Xmin && p.v[X] <= box->Box.Xmax && p.v[Z] >= box->Box.Zmin &&
                p.v[Z] <= box->Box.Zmax && box->Box.Ymin < oil->LandHeight) {
                // LandHeight drops to each match, so a later box only wins
                // when its surface is higher still
                oil->Floating = TRUE;
                oil->LandHeight = box->Box.Ymin;
            }
        }
        if (oil->Floating)
            oil->MaxSize *= 2.25f;
    }

    // No collision

    obj->CollType = COLL_TYPE_NONE;
    obj->body.CollSkin.AllowObjColls = FALSE;
    obj->body.CollSkin.AllowWorldColls = FALSE;

    // return OK

    return TRUE;
}

/////////////////
// init weapon //
/////////////////

long InitOilSlickDropper(OBJECT* obj, FrObjectInitArg* flags) {
    OILSLICK_DROPPER_OBJ* dropper = (OILSLICK_DROPPER_OBJ*)obj->Data;

    // setup handlers

    obj->aihandler = (AI_HANDLER)OilSlickDropperHandler;

    // remember owner player

    obj->player = (FrPlayer*)flags[0];

    // setup

    dropper->Count = 0;
    dropper->Age = 0;

    CopyVec(&obj->body.Centre.Pos, &dropper->LastPos);

    // sfx

#ifdef OLD_AUDIO
    PlaySfx3D(SFX_OILDROP, SFX_MAX_VOL, 22050, &obj->body.Centre.Pos, 2);
#else  // !OLD_AUDIO
    g_SoundEngine.Play3DSound(EFFECT_OilDrop, FALSE, obj);
#endif // !OLD_AUDIO

    // No collision

    obj->CollType = COLL_TYPE_NONE;
    obj->body.CollSkin.AllowObjColls = FALSE;
    obj->body.CollSkin.AllowWorldColls = FALSE;

    // return OK

    return TRUE;
}

/////////////////
// init weapon //
/////////////////

long InitChromeBall(OBJECT* obj, FrObjectInitArg* flags) {
    REAL time;
    PLANE* planePtr;
    CHROMEBALL_OBJ* ball = (CHROMEBALL_OBJ*)obj->Data;

    // render flags

    obj->renderflag.envmap = FALSE;

    // setup handlers

    obj->aihandler = (AI_HANDLER)ChromeBallHandler;
    obj->movementHandler = (MOVE_HANDLER)MOV_MoveBody;
    obj->collisionHandler = (COLL_HANDLER)COL_BodyCollHandler;
    obj->renderhandler = (RENDER_HANDLER)RenderChromeBall;

    // setup remote (PC) and replay handler (PC + N64)
    //-------------------------------------------------
    obj->replayhandler = (REPLAY_HANDLER)DefaultObjectReplayStoreHandler;

    obj->remotehandler = (REMOTE_HANDLER)SendObjectData;
    InitRemoteObjectData(obj);

    // load default model

    obj->DefaultModel = LoadOneLevelModel(LEVEL_MODEL_CHROMEBALL, FALSE, obj->renderflag, 0);
    if (obj->DefaultModel == -1)
        return FALSE;

    // remember owner player

    obj->player = (FrPlayer*)flags[0];

    // setup ball

    ball->Age = 0.0f;
    ball->Radius = CHROMEBALL_MIN_RAD;

    // pos / vel

    // VecPlusScalarVec(&obj->player->car.Body->Centre.Pos, obj->player->car.Body->CollSkin.TightBBox.ZMin -
    // CHROMEBALL_MAX_RAD, &obj->player->car.Body->Centre.WMatrix.mv[L], &obj->body.Centre.Pos);
    VecPlusScalarVec(&obj->player->car.Body->Centre.Pos,
                     Real(-1.5) * obj->player->car.CollRadius - CHROMEBALL_MAX_RAD,
                     &obj->player->car.Body->Centre.WMatrix.mv[L], &obj->body.Centre.Pos);
    VecPlusScalarVec(&obj->player->car.Body->Centre.Vel, Real(-512),
                     &obj->player->car.Body->Centre.WMatrix.mv[L], &obj->body.Centre.Vel);

    // Don't let ball drop through surfaces
    LineOfSightDist(&obj->player->car.Body->Centre.Pos, &obj->body.Centre.Pos, &time, &planePtr);
    if (time == ONE) {
        LineOfSightObj(&obj->player->car.Body->Centre.Pos, &obj->body.Centre.Pos, &time,
                       obj->player->ownedObject);
    }
    if (time != ONE) {
        CopyVec(&obj->player->car.Body->Centre.Pos, &obj->body.Centre.Pos);
        obj->body.Centre.Pos.v[Y] -= TO_LENGTH(Real(75));
    }

    // setup sfx
#ifdef OLD_AUDIO
    obj->Sfx3D = CreateSfx3D(SFX_CHROMEBALL, SFX_MIN_VOL, 22050, TRUE, &obj->body.Centre.Pos, 2);
    PlaySfx3D(SFX_CHROMEBALL_DROP, SFX_MAX_VOL, 22050, &obj->body.Centre.Pos, 2);
#else  // !OLD_AUDIO
    g_SoundEngine.Play3DSound(EFFECT_Ball, TRUE, obj, &obj->pSfxInstance, 22050, 0);
    g_SoundEngine.Play3DSound(EFFECT_BallDrop, FALSE, obj);
#endif // !OLD_AUDIO

    // Physical properties

    obj->body.Centre.Mass = Real(3.0f);
    obj->body.Centre.InvMass = ONE / Real(3.0f);
    SetMat(&obj->body.BodyInertia, Real(100), ZERO, ZERO, ZERO, Real(100), ZERO, ZERO, ZERO, Real(100));
    SetMat(&obj->body.BodyInvInertia, ONE / Real(100), ZERO, ZERO, ZERO, ONE / Real(100), ZERO, ZERO, ZERO,
           ONE / Real(100));
    GetFrameInertia(&obj->body.BodyInvInertia, &obj->body.Centre.WMatrix, &obj->body.WorldInvInertia);

    obj->body.Centre.Hardness = Real(0.2);
    obj->body.Centre.Resistance = Real(0.001);
    obj->body.DefaultAngRes = Real(0.005);
    obj->body.AngResistance = Real(0.005);
    obj->body.AngResMod = Real(1.0);
    obj->body.Centre.Grip = Real(0.1);
    obj->body.Centre.StaticFriction = Real(2.0);
    obj->body.Centre.KineticFriction = Real(1.0);

    // Collision skin

    obj->CollType = COLL_TYPE_BODY;
    SetBodySphere(&obj->body);
    obj->body.CollSkin.Sphere = (SPHERE*)malloc(sizeof(SPHERE));
    SetVecZero(&obj->body.CollSkin.Sphere[0].Pos);
    obj->body.CollSkin.Sphere[0].Radius = CHROMEBALL_MAX_RAD;
    obj->body.CollSkin.NSpheres = 1;
    CreateCopyCollSkin(&obj->body.CollSkin);
    MakeTightLocalBBox(&obj->body.CollSkin);
    InitWorldSkin(&obj->body.CollSkin, &obj->body.Centre.Pos, &obj->body.Centre.WMatrix);
    BuildWorldSkin(&obj->body.CollSkin, &obj->body.Centre.Pos, &obj->body.Centre.WMatrix);
    obj->body.CollSkin.Sphere[0].Radius = CHROMEBALL_MIN_RAD;
    obj->body.CollSkin.WorldSphere[0].Radius = CHROMEBALL_MIN_RAD;

    // return OK
    return TRUE;
}

/////////////////
// init weapon //
/////////////////

long InitClone(OBJECT* obj, FrObjectInitArg* flags) {
    CLONE_OBJ* clone = (CLONE_OBJ*)obj->Data;

    // No collision

    obj->CollType = COLL_TYPE_NONE;
    obj->body.CollSkin.AllowObjColls = FALSE;
    obj->body.CollSkin.AllowWorldColls = FALSE;

    // return OK

    return TRUE;
}

/////////////////
// init weapon //
/////////////////

/////////////////
// init weapon //
/////////////////
long InitTurbo2(OBJECT* obj, FrObjectInitArg* flags) {
    TURBO2_OBJ* turbo;
    long i, k, ram;
    intptr_t off;
    REAL mul, minz, maxz;
    MODEL *smodel, *dmodel;
    TURBO2_VERT* tvert;

    // setup handlers

    obj->aihandler = (AI_HANDLER)Turbo2Handler;

    // Move handler does turbo's AI so that it happens before the car coll handlers - JCC
    obj->movementHandler = (COLL_HANDLER)TurboAIHandler;

    obj->renderhandler = (RENDER_HANDLER)RenderTurbo2;

    // remember owner player

    obj->player = (FrPlayer*)flags[0];

    // if being electropulsed, cancel it and the turbo

    if (obj->player->car.PowerTimer > ZERO && !FrReplaySimulatingEffects()) {
#ifdef OLD_AUDIO
        PlaySfx3D(SFX_SHOCKWAVE, SFX_MAX_VOL, SFX_SAMPLE_RATE, &obj->body.Centre.Pos, 2);
#else  // !OLD_AUDIO
        g_SoundEngine.Play3DSound(EFFECT_ShockFire, FALSE, obj);
#endif // !OLD_AUDIO
        obj->player->car.PowerTimer = ZERO;
        return FALSE;
    }

    // set render flags

    obj->renderflag.envmap = FALSE;
    obj->renderflag.light = FALSE;
    obj->renderflag.reflect = FALSE;
    obj->renderflag.meshfx = FALSE;

    // calc + alloc ram

    smodel = &obj->player->car.Models->Body[0];

    ram = sizeof(TURBO2_OBJ);

    ram += sizeof(MODEL_POLY) * smodel->PolyNum;
    ram += sizeof(POLY_RGB) * smodel->PolyNum;
    ram += sizeof(MODEL_VERTEX) * smodel->VertNum;
    ram += sizeof(TURBO2_VERT) * smodel->VertNum;

    obj->Data = malloc(ram);
    if (!obj->Data)
        return FALSE;

    // setup turbo2

    turbo = (TURBO2_OBJ*)obj->Data;
    turbo->Age = 0.0f;
    turbo->LifeTime = 10.0f;

    // setup model

    dmodel = &turbo->Model;
    memcpy(dmodel, smodel, sizeof(MODEL));
    dmodel->PolyPtr = (MODEL_POLY*)(turbo + 1);
    dmodel->PolyRGB = (POLY_RGB*)(dmodel->PolyPtr + dmodel->PolyNum);
    dmodel->VertPtr = (MODEL_VERTEX*)(dmodel->PolyRGB + dmodel->PolyNum);

    off = (intptr_t)dmodel->VertPtr - (intptr_t)smodel->VertPtr;

    for (i = 0; i < dmodel->PolyNum; i++) {
        dmodel->PolyPtr[i] = smodel->PolyPtr[i];

        dmodel->PolyPtr[i].Type |= POLY_SEMITRANS | POLY_SEMITRANS_ONE;
        dmodel->PolyPtr[i].Tpage = TPAGE_FX1;

        dmodel->PolyPtr[i].v0 = (MODEL_VERTEX*)((intptr_t)dmodel->PolyPtr[i].v0 + off);
        dmodel->PolyPtr[i].v1 = (MODEL_VERTEX*)((intptr_t)dmodel->PolyPtr[i].v1 + off);
        dmodel->PolyPtr[i].v2 = (MODEL_VERTEX*)((intptr_t)dmodel->PolyPtr[i].v2 + off);
        dmodel->PolyPtr[i].v3 = (MODEL_VERTEX*)((intptr_t)dmodel->PolyPtr[i].v3 + off);

        *(long*)&dmodel->PolyRGB[i].rgb[0] = 0;
        *(long*)&dmodel->PolyRGB[i].rgb[1] = 0;
        *(long*)&dmodel->PolyRGB[i].rgb[2] = 0;
        *(long*)&dmodel->PolyRGB[i].rgb[3] = 0;
    }

    minz = 99999.0f;
    maxz = -99999.0f;

    for (i = 0; i < dmodel->VertNum; i++) {
        dmodel->VertPtr[i] = smodel->VertPtr[i];
        if (dmodel->VertPtr[i].z < minz)
            minz = dmodel->VertPtr[i].z;
        if (dmodel->VertPtr[i].z > maxz)
            maxz = dmodel->VertPtr[i].z;

        mul = 2.0f / Length((FrVector3*)&dmodel->VertPtr[i].x) + 1.0f;
        dmodel->VertPtr[i].x *= mul;
        dmodel->VertPtr[i].y *= mul;
        dmodel->VertPtr[i].z *= mul;
    }

    // setup verts

    tvert = (TURBO2_VERT*)(dmodel->VertPtr + dmodel->VertNum);
    for (i = 0; i < dmodel->VertNum; i++) {
        tvert[i].Time = frand(RAD);
        tvert[i].TimeAdd = frand(2.0f) + 1.0f;
        if (rand() & 1)
            tvert[i].TimeAdd = -tvert[i].TimeAdd;

        //      mul = (dmodel->VertPtr[i].z - minz) / (maxz - minz);
        //      tvert[i].Size = (mul * -16.0f + 24.0f) / 256.0f;
        //      tvert[i].Offset = (mul * 56.0f + 104.0f) / 256.0f;
        tvert[i].Size = 10.0f / 256.0f;
        tvert[i].Offset = 96.0f / 256.0f;
    }

    // lower down facing polys to prevent zbuffer artifacts

    for (i = 0; i < dmodel->PolyNum; i++) {
        k = (dmodel->PolyPtr[i].Plane.v[Y] < -0.95f);

        dmodel->PolyPtr[i].v0->Clip = k;
        dmodel->PolyPtr[i].v1->Clip = k;
        dmodel->PolyPtr[i].v2->Clip = k;
        if (dmodel->PolyPtr[i].Type & POLY_QUAD)
            dmodel->PolyPtr[i].v3->Clip = k;
    }

    for (i = 0; i < dmodel->VertNum; i++) {
        if (dmodel->VertPtr[i].Clip) {
            dmodel->VertPtr[i].y += 6.0f;
        }
    }

    // setup light

    obj->Light = AllocLight();
    if (obj->Light) {
        obj->Light->Reach = 768;
        obj->Light->Flag = LIGHT_FIXED | LIGHT_MOVING;
        obj->Light->Type = LIGHT_OMNI;
        obj->Light->r = 0;
        obj->Light->g = 0;
        obj->Light->b = 0;
    }

    // No collision

    obj->CollType = COLL_TYPE_NONE;
    obj->body.CollSkin.AllowObjColls = FALSE;
    obj->body.CollSkin.AllowWorldColls = FALSE;

    // setup sfx
#ifdef OLD_AUDIO
    obj->Sfx3D = CreateSfx3D(SFX_TURBO, SFX_MAX_VOL, 22050, TRUE, &obj->body.Centre.Pos, 2);
#else  // !OLD_AUDIO
    g_SoundEngine.PlaySubmixedSound(EFFECT_Turbo, TRUE, obj->player->car.pSourceMix, &obj->pSfxInstance);
#endif // !OLD_AUDIO

    // return OK

    return TRUE;
}

/////////////////
// init weapon //
/////////////////
long InitSpring(OBJECT* obj, FrObjectInitArg* flags) {
    SPRING_OBJ* spring = (SPRING_OBJ*)obj->Data;

    // remember owner player

    obj->player = (FrPlayer*)flags[0];

    // set up handlers

    obj->aihandler = (AI_HANDLER)SpringHandler;

    // return OK

    return TRUE;
}

/////////////////
// init weapon //
/////////////////

long InitElectroZapped(OBJECT* obj, FrObjectInitArg* flags) {
    long i, ram;
    intptr_t off;
    REAL mul;
    ELECTROZAPPED_OBJ* electro;
    MODEL *smodel, *dmodel;
    ELECTROZAPPED_VERT* evert;

    // set render flags

    obj->renderflag.envmap = FALSE;
    obj->renderflag.light = FALSE;
    obj->renderflag.reflect = FALSE;
    obj->renderflag.meshfx = FALSE;

    // setup handlers

    obj->aihandler = (AI_HANDLER)ElectroZappedHandler;
    obj->renderhandler = (RENDER_HANDLER)RenderElectroZapped;

    // remember owner player

    obj->player = (FrPlayer*)flags[0];

    // calc + alloc ram

    smodel = &obj->player->car.Models->Body[0];

    ram = sizeof(ELECTROZAPPED_OBJ);
    ram += sizeof(MODEL_POLY) * smodel->PolyNum;
    ram += sizeof(POLY_RGB) * smodel->PolyNum;
    ram += sizeof(MODEL_VERTEX) * smodel->VertNum;
    ram += sizeof(ELECTROZAPPED_VERT) * smodel->VertNum;

    obj->Data = malloc(ram);
    if (!obj->Data)
        return FALSE;

    // setup electro zapped

    electro = (ELECTROZAPPED_OBJ*)obj->Data;

    // setup model

    dmodel = &electro->Model;

    memcpy(dmodel, smodel, sizeof(MODEL));
    dmodel->PolyPtr = (MODEL_POLY*)(electro + 1);
    dmodel->PolyRGB = (POLY_RGB*)(dmodel->PolyPtr + dmodel->PolyNum);
    dmodel->VertPtr = (MODEL_VERTEX*)(dmodel->PolyRGB + dmodel->PolyNum);

    off = (intptr_t)dmodel->VertPtr - (intptr_t)smodel->VertPtr;

    for (i = 0; i < dmodel->PolyNum; i++) {
        dmodel->PolyPtr[i] = smodel->PolyPtr[i];

        dmodel->PolyPtr[i].Type |= POLY_SEMITRANS | POLY_SEMITRANS_ONE;
        dmodel->PolyPtr[i].Tpage = TPAGE_FX1;

        dmodel->PolyPtr[i].v0 = (MODEL_VERTEX*)((intptr_t)dmodel->PolyPtr[i].v0 + off);
        dmodel->PolyPtr[i].v1 = (MODEL_VERTEX*)((intptr_t)dmodel->PolyPtr[i].v1 + off);
        dmodel->PolyPtr[i].v2 = (MODEL_VERTEX*)((intptr_t)dmodel->PolyPtr[i].v2 + off);
        dmodel->PolyPtr[i].v3 = (MODEL_VERTEX*)((intptr_t)dmodel->PolyPtr[i].v3 + off);

        *(long*)&dmodel->PolyRGB[i].rgb[0] = 0;
        *(long*)&dmodel->PolyRGB[i].rgb[1] = 0;
        *(long*)&dmodel->PolyRGB[i].rgb[2] = 0;
        *(long*)&dmodel->PolyRGB[i].rgb[3] = 0;
    }

    for (i = 0; i < dmodel->VertNum; i++) {
        dmodel->VertPtr[i] = smodel->VertPtr[i];

        mul = 2.0f / Length((FrVector3*)&dmodel->VertPtr[i].x) + 1.0f;
        dmodel->VertPtr[i].x *= mul;
        dmodel->VertPtr[i].y *= mul;
        dmodel->VertPtr[i].z *= mul;
    }

    // setup electro verts

    evert = (ELECTROZAPPED_VERT*)(dmodel->VertPtr + dmodel->VertNum);
    for (i = 0; i < dmodel->VertNum; i++) {
        evert[i].Time = frand(RAD);
        evert[i].TimeAdd = frand(5.0f) + 1.0f;
        if (rand() & 1)
            evert[i].TimeAdd = -evert[i].TimeAdd;
    }

    // No collision

    obj->CollType = COLL_TYPE_NONE;
    obj->body.CollSkin.AllowObjColls = FALSE;
    obj->body.CollSkin.AllowWorldColls = FALSE;

    // return OK

    return TRUE;
}

/////////////////
// init weapon //
/////////////////

long InitBombGlow(OBJECT* obj, FrObjectInitArg* flags) {
    long i, ram;
    intptr_t off;
    REAL mul;
    BOMBGLOW_OBJ* glow;
    MODEL *smodel, *dmodel;
    BOMBGLOW_VERT* gvert;

    // set render flags

    obj->renderflag.envmap = FALSE;
    obj->renderflag.light = FALSE;
    obj->renderflag.reflect = FALSE;
    obj->renderflag.meshfx = FALSE;

    // setup handlers

    obj->aihandler = (AI_HANDLER)BombGlowHandler;
    obj->renderhandler = (RENDER_HANDLER)RenderBombGlow;

    // remember owner player

    obj->player = (FrPlayer*)flags[0];

    // calc + alloc ram

    smodel = &obj->player->car.Models->Body[0];

    ram = sizeof(BOMBGLOW_OBJ);
    ram += sizeof(MODEL_POLY) * smodel->PolyNum;
    ram += sizeof(POLY_RGB) * smodel->PolyNum;
    ram += sizeof(MODEL_VERTEX) * smodel->VertNum;
    ram += sizeof(BOMBGLOW_VERT) * smodel->VertNum;

    obj->Data = malloc(ram);
    if (!obj->Data)
        return FALSE;

    // setup bomb glow

    glow = (BOMBGLOW_OBJ*)obj->Data;
    glow->Timer = 0.0f;

    // setup model

    dmodel = &glow->Model;

    memcpy(dmodel, smodel, sizeof(MODEL));
    dmodel->PolyPtr = (MODEL_POLY*)(glow + 1);
    dmodel->PolyRGB = (POLY_RGB*)(dmodel->PolyPtr + dmodel->PolyNum);
    dmodel->VertPtr = (MODEL_VERTEX*)(dmodel->PolyRGB + dmodel->PolyNum);

    off = (intptr_t)dmodel->VertPtr - (intptr_t)smodel->VertPtr;

    for (i = 0; i < dmodel->PolyNum; i++) {
        dmodel->PolyPtr[i] = smodel->PolyPtr[i];

        dmodel->PolyPtr[i].Type |= POLY_SEMITRANS | POLY_SEMITRANS_ONE;
        dmodel->PolyPtr[i].Tpage = TPAGE_FX3;

        dmodel->PolyPtr[i].v0 = (MODEL_VERTEX*)((intptr_t)dmodel->PolyPtr[i].v0 + off);
        dmodel->PolyPtr[i].v1 = (MODEL_VERTEX*)((intptr_t)dmodel->PolyPtr[i].v1 + off);
        dmodel->PolyPtr[i].v2 = (MODEL_VERTEX*)((intptr_t)dmodel->PolyPtr[i].v2 + off);
        dmodel->PolyPtr[i].v3 = (MODEL_VERTEX*)((intptr_t)dmodel->PolyPtr[i].v3 + off);

        *(long*)&dmodel->PolyRGB[i].rgb[0] = 0;
        *(long*)&dmodel->PolyRGB[i].rgb[1] = 0;
        *(long*)&dmodel->PolyRGB[i].rgb[2] = 0;
        *(long*)&dmodel->PolyRGB[i].rgb[3] = 0;
    }

    for (i = 0; i < dmodel->VertNum; i++) {
        dmodel->VertPtr[i] = smodel->VertPtr[i];

        mul = 2.0f / Length((FrVector3*)&dmodel->VertPtr[i].x) + 1.0f;
        dmodel->VertPtr[i].x *= mul;
        dmodel->VertPtr[i].y *= mul;
        dmodel->VertPtr[i].z *= mul;
    }

    // setup glow verts

    gvert = (BOMBGLOW_VERT*)(dmodel->VertPtr + dmodel->VertNum);
    for (i = 0; i < dmodel->VertNum; i++) {
        gvert[i].Time = frand(RAD);
        gvert[i].TimeAdd = frand(5.0f) + 1.0f;
        if (rand() & 1)
            gvert[i].TimeAdd = -gvert[i].TimeAdd;
    }

    // No collision

    obj->CollType = COLL_TYPE_NONE;
    obj->body.CollSkin.AllowObjColls = FALSE;
    obj->body.CollSkin.AllowWorldColls = FALSE;

    // return OK

    return TRUE;
}

////////////////////
// weapon handler //
////////////////////

void ShockwaveHandler(OBJECT* obj) {
    SHOCKWAVE_OBJ* shockwave = (SHOCKWAVE_OBJ*)obj->Data;
    FrVector3 vec, vec2, vec3, vec4;
    REAL mul;
    long i, count;

    // alive?

    if (shockwave->Alive) {

        // inc age

        shockwave->Age += TimeStep;

        // create particles
        // Integer rounding per frame drops the entire trail at high FPS.
        // Carry fractional particles and distribute emissions behind the head.
        shockwave->TrailParticles += double(TimeStep) * 200.0;
        count = long(shockwave->TrailParticles);
        shockwave->TrailParticles -= count;
        VecPlusScalarVec(&obj->body.Centre.Pos, -float(shockwave->TrailParticles + count - 1) / 200.0f,
                         &obj->body.Centre.Vel, &vec3);
        VecEqScalarVec(&vec4, 1.0f / 200.0f, &obj->body.Centre.Vel);

        for (i = 0; i < count; i++) {
            SetVector(&vec, frand(1.0f) - 0.5f, frand(1.0f) - 0.5f, 0.0f);
            const float radialLength = Length(&vec);
            if (radialLength < 0.0001f)
                SetVector(&vec, 1.0f, 0.0f, 0.0f);
            mul = 64.0f / Length(&vec);
            VecMulScalar(&vec, mul);
            RotVector(&obj->body.Centre.WMatrix, &vec, &vec2);
            VecPlusScalarVec(&vec3, 0.1f, &vec2, &vec);
            CreateSpark(SPARK_BLUE, &vec, &vec2, 0.0f, 0);

            AddVector(&vec3, &vec4, &vec3);
        }
        // maintain light

        if (obj->Light) {
            obj->Light->x = obj->body.Centre.Pos.v[X];
            obj->Light->y = obj->body.Centre.Pos.v[Y];
            obj->Light->z = obj->body.Centre.Pos.v[Z];
        }

        // maintain sfx

#ifdef OLD_AUDIO
        if (obj->Sfx3D) {
            CopyVec(&obj->body.Centre.Pos, &obj->Sfx3D->Pos);
        }
#endif // !OLD_AUDIO

        // stuck?

        if (shockwave->Age > 0.25f) {
            // Render frames can outnumber fixed physics steps. A repeated
            // position is not a collision; use physical speed.
            if (Length(&obj->body.Centre.Vel) < SHOCKWAVE_MIN_VEL)
                shockwave->Age = SHOCKWAVE_MAX_AGE;
        }

        CopyVec(&obj->body.Centre.Pos, &shockwave->OldPos);

        // kill?

        if (shockwave->Age >= SHOCKWAVE_MAX_AGE) {
            shockwave->Alive = FALSE;
#ifdef OLD_AUDIO
            if (obj->Sfx3D)
                FreeSfx3D(obj->Sfx3D);
#else  // !OLD_AUDIO
            if (obj->pSfxInstance) {
                g_SoundEngine.ReturnInstance(obj->pSfxInstance);
                obj->pSfxInstance = NULL;
            }
#endif // !OLD_AUDIO
            if (obj->Field) {
                RemoveField(obj->Field);
                obj->Field = NULL;
            }

            for (i = 0; i < 128; i++) {
                SetVector(&vec, frand(2.0f) - 1.0f, -frand(3.0f), frand(2.0f) - 1.0f);
                mul = (frand(512.0f) + 512.0f) / Length(&vec);
                VecMulScalar(&vec, mul);
                CreateSpark(SPARK_BIGBLUE, &obj->body.Centre.Pos, &vec, 0.0f, 0);
            }
        }
    }

    // dying

    else {
        shockwave->Reach -= TimeStep * 4096;
        if (shockwave->Reach < 0) {
            OBJ_FreeObject(obj);
            return;
        }

        if (obj->Light) {
            FTOL(shockwave->Reach / 8.0f, obj->Light->b);
        }
    }

    // set bounding box + add to mesh fx lists

    SetBBox(&shockwave->Box, obj->body.Centre.Pos.v[X] - shockwave->Reach,
            obj->body.Centre.Pos.v[X] + shockwave->Reach, obj->body.Centre.Pos.v[Y] - shockwave->Reach,
            obj->body.Centre.Pos.v[Y] + shockwave->Reach, obj->body.Centre.Pos.v[Z] - shockwave->Reach,
            obj->body.Centre.Pos.v[Z] + shockwave->Reach);

    AddWorldMeshFx(ShockwaveWorldMeshFxChecker, obj);
    AddModelMeshFx(ShockwaveModelMeshFxChecker, obj);
}

////////////////////
// weapon handler //
////////////////////

void FireworkHandler(OBJECT* obj) {
    REAL dRLenSq;
    FrVector3 dR;
    BBOX bBox;
    FrPlayer* player;
    FIREWORK_OBJ* firework = (FIREWORK_OBJ*)obj->Data;

    // maintain sfx
#ifdef OLD_AUDIO
    if (obj->Sfx3D) {
        CopyVec(&obj->body.Centre.Pos, &obj->Sfx3D->Pos);
    }
#endif // !OLD_AUDIO
    // check age of firework
    firework->Age += TimeStep;

    // Move or set up explosion
    if (firework->Age < FIREWORK_MAX_AGE) {
        // Move firework
        FireWorkMove(obj);

        // See if we're near any players
        SetBBox(&bBox, obj->body.Centre.Pos.v[X] - FIREWORK_RADIUS,
                obj->body.Centre.Pos.v[X] + FIREWORK_RADIUS, obj->body.Centre.Pos.v[Y] - FIREWORK_RADIUS,
                obj->body.Centre.Pos.v[Y] + FIREWORK_RADIUS, obj->body.Centre.Pos.v[Z] - FIREWORK_RADIUS,
                obj->body.Centre.Pos.v[Z] + FIREWORK_RADIUS);
        for (player = PLR_PlayerHead; player != NULL; player = player->next) {
            if (player->type == PLAYER_GHOST)
                continue;
            if (player->type == PLAYER_NONE)
                continue;
            if (player == obj->player)
                continue;

            // Quick bounding box test
            if (!BBTestXZY(&bBox, &player->car.Body->CollSkin.BBox))
                continue;

            // Sphere test
            VecMinusVec(&player->car.Body->Centre.Pos, &obj->body.Centre.Pos, &dR);
            if ((dRLenSq = VecDotVec(&dR, &dR)) < FIREWORK_RADIUS_SQ) {
                firework->Age = FIREWORK_MAX_AGE;
                break;
            }
        }

    } else {
        if (!firework->Exploded) {
            // Set up explosions
            FireworkExplode(obj);
            obj->CollType = COLL_TYPE_NONE;
            obj->body.CollSkin.AllowObjColls = FALSE;
            obj->body.CollSkin.AllowWorldColls = FALSE;
            obj->collisionHandler = NULL;
        } else {
            // update the lightsource
            if ((obj->Light != NULL) && (firework->Age < FIREWORK_MAX_AGE + 0.8)) {
                obj->Light->r =
                    128 + (long)(frand(32)) - (long)((128 * (firework->Age - FIREWORK_MAX_AGE)) / 0.8);
                obj->Light->g = 32 - (long)((32 * (firework->Age - FIREWORK_MAX_AGE)) / 0.8);
                obj->Light->b = 64 - (long)((64 * (firework->Age - FIREWORK_MAX_AGE)) / 0.8);
            } else {
                // Kill the firework
                DetachWeaponCamera(obj);
                OBJ_FreeObject(obj);
            }
        }
    }
}

void FireWorkMove(OBJECT* obj) {
    REAL dRLen, impMod;
    FrVector3 dR, imp, offset;
    // VEC angImp;
    FIREWORK_OBJ* firework = (FIREWORK_OBJ*)obj->Data;

    // Get the target relative position
    if (firework->Target != NULL) {
        FireWorkMoveAndHome(obj);
        return;
        // VecMinusVec(&firework->Target->body.Centre.Pos, &obj->body.Centre.Pos, &dR);
        // dRLen = VecLen(&dR);
        // if (dRLen > SMALL_REAL) {
        //   VecDivScalar(&dR, dRLen / 2.5f);
        // } else {
        //   firework->Age = FIREWORK_MAX_AGE;
        //   return;
        // }
    } else {
        CopyVec(&DownVec, &dR);
        dRLen = TARGET_RANGE_MAX;
    }

    // Accelerate firework towards target, or forwards if no target
    impMod = ONE; // 0.2f + dRLen / WEAPON_RANGE_MAX;
    VecEqScalarVec(&imp, -0.5f * impMod * FLD_Gravity * TimeStep, &obj->body.Centre.WMatrix.mv[U]);
    ApplyParticleImpulse(&obj->body.Centre, &imp);

    // Make firework dip downwards as it travels
    if (firework->Target == NULL) {
        VecEqScalarVec(&imp, -0.005f * FLD_Gravity * TimeStep, &dR);
    } else {
        VecEqScalarVec(&imp, -35 * TimeStep, &dR);
    }
    VecEqScalarVec(&offset, 50, &obj->body.Centre.WMatrix.mv[U]);
    ApplyBodyImpulse(&obj->body, &imp, &offset);

    // Move the particle
    UpdateBody(&obj->body, TimeStep);

    // Put it in the grid system
    UpdateObjectGrid(obj);

    // Update the trail
    if (firework->Trail != NULL) {
        firework->TrailTime += TimeStep;
        if (firework->TrailTime > firework->Trail->Data->LifeTime / firework->Trail->MaxTrails) {
            UpdateTrail(firework->Trail, &obj->body.Centre.Pos);
            firework->TrailTime = ZERO;
        } else {
            ModifyFirstTrail(firework->Trail, &obj->body.Centre.Pos);
        }
    }
}

void FireWorkMoveAndHome(OBJECT* obj) {
    REAL dRLen, scale;
    FrVector3 dR, axis, imp;
    FIREWORK_OBJ* firework = (FIREWORK_OBJ*)obj->Data;

    // Get the target relative position
    VecMinusVec(&firework->Target->body.Centre.Pos, &obj->body.Centre.Pos, &dR);
    dRLen = VecLen(&dR);
    if (dRLen > SMALL_REAL) {
        VecDivScalar(&dR, dRLen);
    } else {
        firework->Age = FIREWORK_MAX_AGE;
        return;
    }

    // Accelerate firework forwards
    scale = dRLen / TARGET_RANGE_MAX;
    VecEqScalarVec(&imp, -HALF * scale * FLD_Gravity * TimeStep, &obj->body.Centre.WMatrix.mv[U]);
    ApplyParticleImpulse(&obj->body.Centre, &imp);

    // Accelerate firework toward target
    VecEqScalarVec(&imp, HALF * FLD_Gravity * TimeStep, &dR);
    ApplyParticleImpulse(&obj->body.Centre, &imp);

    // Rotate firework towards target
    VecCrossVec(&dR, &obj->body.Centre.WMatrix.mv[U], &axis);
    VecMulScalar(&axis, 50);
    // axisLen = VecLen(&axis);
    ApplyBodyAngImpulse(&obj->body, &axis);

    // Move the body
    UpdateBody(&obj->body, TimeStep);

    // Update the trail
    if (firework->Trail != NULL) {
        firework->TrailTime += TimeStep;
        if (firework->TrailTime > firework->Trail->Data->LifeTime / firework->Trail->MaxTrails) {
            UpdateTrail(firework->Trail, &obj->body.Centre.Pos);
            firework->TrailTime = ZERO;
        } else {
            ModifyFirstTrail(firework->Trail, &obj->body.Centre.Pos);
        }
    }
}

void FireworkExplode(OBJECT* obj) {
    int iFlash;
    REAL dRLenSq, dRLen;
    FrVector3 vel, dR, pos;
    BBOX bBox;
    FrPlayer* player;
    FIREWORK_OBJ* firework = (FIREWORK_OBJ*)obj->Data;

    // Free up the models and sound effects
#ifdef OLD_AUDIO
    if (obj->Sfx3D) {
        FreeSfx3D(obj->Sfx3D);
    }
#else  // !OLD_AUDIO
    if (obj->pSfxInstance) {
        g_SoundEngine.ReturnInstance(obj->pSfxInstance);
        obj->pSfxInstance = NULL;
    }
#endif // !OLD_AUDIO
    obj->DefaultModel = -1;
    obj->renderhandler = NULL;

    // Get rid of the trail
    if (firework->Trail != NULL) {
        FreeTrail(firework->Trail);
    }

#ifdef OLD_AUDIO
    // Oooaaahhhhh
    PlaySfx3D(SFX_FIREWORK_BANG, SFX_MAX_VOL, 22050, &obj->body.Centre.Pos, 2);
#else  // !OLD_AUDIO
    g_SoundEngine.Play3DSound(EFFECT_FireworkBang, FALSE, obj);
#endif // !OLD_AUDIO
    // Reserve the full burst: scenery particles must not suppress a hit.
    ReserveWeaponSparks(64);
    // Create Explosion
    CreateSpark(SPARK_EXPLOSION1, &obj->body.Centre.Pos, &ZeroVector, 0, 0);

    // Create smoke
    // VecEqScalarVec(&vel, 60, &UpVec);
    SetVec(&vel, 0, -60, 0);
    for (iFlash = 0; iFlash < 3; iFlash++) {
        CreateSpark(SPARK_SMOKE2, &obj->body.Centre.Pos, &vel, 60, 0);
    }

    // Create flashy bits
    // VecPlusScalarVec(&obj->body.Centre.Vel, 300, &UpVec, &vel);
    // VecEqScalarVec(&vel, 1200, &UpVec);
    SetVec(&vel, 0, -1200, 0);
    for (iFlash = 0; iFlash < 30; iFlash++) {
        CreateSpark(SPARK_SMALLORANGE, &obj->body.Centre.Pos, &vel, 1200, 0);
        CreateSpark(SPARK_SMALLRED, &obj->body.Centre.Pos, &vel, 1400, 0);
    }

    // setup light
    obj->Light = AllocLight();
    if (obj->Light) {
        obj->Light->Reach = 1024;
        obj->Light->Flag = LIGHT_FIXED;
        obj->Light->Type = LIGHT_OMNI;
        obj->Light->r = 128;
        obj->Light->g = 32;
        obj->Light->b = 64;
        obj->Light->x = obj->body.Centre.Pos.v[X];
        obj->Light->y = obj->body.Centre.Pos.v[Y];
        obj->Light->z = obj->body.Centre.Pos.v[Z];
    }

    // blow nearby cars away
    if (GameSettings.GameType != GAMETYPE_FRONTEND) {
        SetBBox(&bBox, obj->body.Centre.Pos.v[X] - FIREWORK_EXPLODE_RADIUS,
                obj->body.Centre.Pos.v[X] + FIREWORK_EXPLODE_RADIUS,
                obj->body.Centre.Pos.v[Y] - FIREWORK_EXPLODE_RADIUS,
                obj->body.Centre.Pos.v[Y] + FIREWORK_EXPLODE_RADIUS,
                obj->body.Centre.Pos.v[Z] - FIREWORK_EXPLODE_RADIUS,
                obj->body.Centre.Pos.v[Z] + FIREWORK_EXPLODE_RADIUS);
        for (player = PLR_PlayerHead; player != NULL; player = player->next) {
            if (player->type == PLAYER_GHOST)
                continue;

            // Quick bounding box test
            if (!BBTestXZY(&bBox, &player->car.Body->CollSkin.BBox))
                continue;

            // Sphere test
            VecMinusVec(&player->car.Body->Centre.Pos, &obj->body.Centre.Pos, &dR);
            if ((dRLenSq = VecDotVec(&dR, &dR)) > FIREWORK_EXPLODE_RADIUS_SQ)
                continue;
            if (dRLenSq < FIREWORK_EXPLODE_MIN_RADIUS_SQ)
                dRLenSq = FIREWORK_EXPLODE_MIN_RADIUS_SQ;
            dRLen = (REAL)sqrt(dRLenSq);

            // Calculate the explosion impulse
            VecEqScalarVec(&vel, FIREWORK_EXPLODE_IMPULSE / dRLenSq, &dR);
            vel.v[Y] = -FIREWORK_EXPLODE_IMPULSE2 / (4 * dRLen);

            SetVec(&pos, frand(2 * FIREWORK_EXPLODE_OFFSET) - FIREWORK_EXPLODE_OFFSET,
                   frand(2 * FIREWORK_EXPLODE_OFFSET) - FIREWORK_EXPLODE_OFFSET,
                   frand(2 * FIREWORK_EXPLODE_OFFSET) - FIREWORK_EXPLODE_OFFSET);

            ApplyBodyImpulse(player->car.Body, &vel, &pos);

            // Reset last hit timer
            player->car.LastHitTimer = ZERO;

            player->car.Body->Stacked = FALSE;
            player->car.Body->NoContactTime = ZERO;
            player->car.Body->NoMoveTime = ZERO;
        }
    }

    firework->Exploded = TRUE;
}

////////////////////
// weapon handler //
////////////////////

void PuttyBombHandler(OBJECT* obj) {
    PUTTYBOMB_OBJ* bomb = (PUTTYBOMB_OBJ*)obj->Data;
    long i, j, k, vcount, per, sides;
    FrObjectInitArg flag;
    FrVector3 vec, off, imp, *pos;
    FrMatrix3 mat;
    REAL dx, dy, dz, dist, len, rot, mul, mass;
    BBOX box;
    CUBE_HEADER* cube;
    WORLD_POLY* wp;
    WORLD_VERTEX** wv;
    long* wrgb;
    MODEL_RGB* mrgb;
    NEWCOLLPOLY* p;
    COLLGRID* header;

    // maintain sfx

#ifdef OLD_AUDIO
    if (obj->Sfx3D) {
        CopyVec(&obj->player->car.Body->Centre.Pos, &obj->Sfx3D->Pos);
    }
#endif // !OLD_AUDIO

    // darken car

    obj->player->car.AddLit -= (long)(TimeStep * 4000);
    if (obj->player->car.AddLit < -1000)
        obj->player->car.AddLit = -1000;

    // dec countdown, bang?

    if (!obj->player->car.RepositionTimer) {
        bomb->Timer -= TimeStep;
    }

    // Recorded state owns the countdown/glow/explosion transitions. The car's
    // gameplay detonation flag is not a replay clock and must not trigger a
    // second explosion between recorded samples.
    if (FrReplaySimulatingEffects()) {
        if (!obj->player->car.WillDetonate)
            obj->player->car.Aerial.Length = bomb->OrigAerialLen *
                (bomb->Timer > ZERO ? bomb->Timer : ZERO) / PUTTYBOMB_COUNTDOWN;
        return;
    }

    if (obj->player->car.WillDetonate == FALSE) {

        if (bomb->Timer < ZERO) {

            // Set bomb to explode
            obj->player->car.WillDetonate = TRUE;
            bomb->Timer = PUTTYBOMB_COUNTDOWN2;
#ifdef OLD_AUDIO
            if (obj->Sfx3D) {
                FreeSfx3D(obj->Sfx3D);
                obj->Sfx3D = NULL;
            }
#else  // !OLD_AUDIO
            if (obj->pSfxInstance) {
                g_SoundEngine.ReturnInstance(obj->pSfxInstance);
                obj->pSfxInstance = NULL;
            }
#endif // !OLD_AUDIO
            flag = (FrObjectInitArg)obj->player;
            CreateObject(&obj->player->car.Body->Centre.Pos, &obj->player->car.Body->Centre.WMatrix,
                         OBJECT_TYPE_BOMBGLOW, &flag);
        } else {

            // shrink the fuse
            obj->player->car.Aerial.Length = bomb->OrigAerialLen * bomb->Timer / PUTTYBOMB_COUNTDOWN;

            // create sparks at the end of fuse
            CreateSpark(SPARK_SPARK2, &obj->player->car.Aerial.Section[AERIAL_LASTSECTION].Pos,
                        &obj->player->car.Body->Centre.Vel, 50, 0);
            CreateSpark(SPARK_SPARK2, &obj->player->car.Aerial.Section[AERIAL_LASTSECTION].Pos,
                        &obj->player->car.Body->Centre.Vel, 50, 0);
        }
    } else if (bomb->Timer <= 0.0f) {

        // yep!

        CopyVec(&obj->player->car.Body->Centre.Pos, &bomb->Pos);

        bomb->Timer = 0.0f;
        bomb->SphereRadius = 80.0f;

        extern CAMERA* FrSplitCamera(int);
        const int views = FrSplitInput.racing ? FrSplitInput.count : 1;
        for (int view = 0; view < views; ++view) {
            CAMERA* camera = FrSplitInput.racing ? FrSplitCamera(view) : CAM_MainCamera;
            SubVector(&bomb->Pos, &camera->WPos, &vec);
            camera->Shake = 1.0f - (Length(&vec) / 2048.0f);
            if (camera->Shake < 0.0f) camera->Shake = 0.0f;
        }

        obj->aihandler = (AI_HANDLER)PuttyBombBang;
        obj->renderhandler = (RENDER_HANDLER)RenderPuttyBombBang;

        // play bang sfx
#ifdef OLD_AUDIO
        PlaySfx3D(SFX_PUTTYBOMB_BANG, SFX_MAX_VOL, 22050, &bomb->Pos, 2);
#else  // !OLD_AUDIO
        g_SoundEngine.Play3DSound(EFFECT_PuttyBombBang, FALSE, bomb->Pos.v[0], bomb->Pos.v[1],
                                  bomb->Pos.v[2]);
#endif // !OLD_AUDIO
       // light

        obj->Light = AllocLight();
        if (obj->Light) {
            CopyVec(&bomb->Pos, (FrVector3*)&obj->Light->x);
            obj->Light->Reach = 1024;
            obj->Light->Flag = LIGHT_FIXED | LIGHT_MOVING;
            obj->Light->Type = LIGHT_OMNI;
            obj->Light->r = 0;
            obj->Light->g = 0;
            obj->Light->b = 0;
        }

        // setup bang pieces

        for (i = 0; i < PUTTYBOMB_BANG_NUM; i++) {
            bomb->Bang[i].Age = -frand(PUTTYBOMB_BANG_STAGGER);
            bomb->Bang[i].Size = 64.0f - bomb->Bang[i].Age * 64.0f;
            bomb->Bang[i].Life = PUTTYBOMB_ONE_BANG_TIME - PUTTYBOMB_BANG_STAGGER - bomb->Bang[i].Age;
            SetVector(&bomb->Bang[i].Vel, 0.0f, -frand(64.0f) - 64.0f, 0.0f);

            SetVector(&vec, 0, 0, PUTTYBOMB_BANG_RADIUS * (-bomb->Bang[i].Age / PUTTYBOMB_BANG_STAGGER));
            RotMatrixZYX(&mat, frand(0.25f) - 0.25f, frand(1.0f), 0.0f);
            RotTransVector(&mat, &bomb->Pos, &vec, &bomb->Bang[i].Pos);
        }

        // setup smoke verts
        bomb->SmokeTime = 0.0f;

        for (i = 0; i < PUTTYBOMB_SMOKE_NUM; i++) {
            bomb->SmokeVert[i] = rand() % obj->player->car.Models->Body->VertNum;
        }

        // scorch
        SetBBox(&box, bomb->Pos.v[X] - PUTTYBOMB_SCORCH_RADIUS, bomb->Pos.v[X] + PUTTYBOMB_SCORCH_RADIUS,
                bomb->Pos.v[Y] - PUTTYBOMB_SCORCH_RADIUS, bomb->Pos.v[Y] + PUTTYBOMB_SCORCH_RADIUS,
                bomb->Pos.v[Z] - PUTTYBOMB_SCORCH_RADIUS, bomb->Pos.v[Z] + PUTTYBOMB_SCORCH_RADIUS);

        cube = World.Cube;
        for (i = 0; i < World.CubeNum; i++, cube++) {
            if (cube->Xmin > box.XMax || cube->Xmax < box.XMin || cube->Ymin > box.YMax ||
                cube->Ymax < box.YMin || cube->Zmin > box.ZMax || cube->Zmax < box.ZMin)
                continue;

            dx = cube->CentreX - bomb->Pos.v[X];
            dy = cube->CentreY - bomb->Pos.v[Y];
            dz = cube->CentreZ - bomb->Pos.v[Z];
            if ((float)sqrt(dx * dx + dy * dy + dz * dz) > PUTTYBOMB_SCORCH_RADIUS + cube->Radius)
                continue;

            wp = cube->Model.PolyPtr;
            for (j = cube->Model.PolyNum; j; j--, wp++) {
                wv = &wp->v0;
                wrgb = &wp->rgb0;
                vcount = 3 + (wp->Type & 1);
                for (k = 0; k < vcount; k++) {
                    SubVector(&bomb->Pos, (FrVector3*)&wv[k]->x, &vec);
                    len = Length(&vec);
                    if (len < PUTTYBOMB_SCORCH_RADIUS) {
                        FTOL((1.0f - len / PUTTYBOMB_SCORCH_RADIUS) * 512.0f, per);
                        if (per > 256)
                            per = 256;

                        mrgb = (MODEL_RGB*)&wrgb[k];
                        mrgb->r += (unsigned char)(((48 - mrgb->r) * per) >> 8);
                        mrgb->g += (unsigned char)(((24 - mrgb->g) * per) >> 8);
                        mrgb->b += (unsigned char)(((0 - mrgb->b) * per) >> 8);
                        mrgb->a += (unsigned char)(((255 - mrgb->a) * per) >> 8);
                    }
                }
            }
        }

        // calc bang impulse

        SetVector(&imp, 0.0f, 0.0f, 0.0f);
        pos = &obj->player->car.Body->Centre.Pos;
        mass = obj->player->car.Body->Centre.Mass * 0.2f + 0.4f;
        flag = FALSE;

        header = PosToCollGrid(pos);
        if (header) {
            for (i = 0; i < header->NCollPolys; i++) {
                p = GetCollPoly(header->CollPolyIndices[i]);

                sides = IsPolyQuad(p) ? 4 : 3;

                for (j = 0; j < sides; j++) {
                    if (PlaneDist(&p->EdgePlane[j], pos) > 0.0f)
                        break;
                }

                if (j == sides) {
                    dist = PlaneDist(&p->Plane, pos);
                    if (dist > 0.0f && dist < PUTTYBOMB_BANG_IMPULSE_RANGE) {
                        mul = (PUTTYBOMB_BANG_IMPULSE_RANGE - dist) * 10.0f * mass;
                        VecPlusEqScalarVec(&imp, mul, (FrVector3*)&p->Plane);
                        flag = TRUE;
                    }
                }
            }
        }

        rot = frand(RAD);
        mul = frand(90.0f);
        SetVector(&off, (float)sin(rot) * mul, 0.0f, (float)cos(rot) * mul);

        if (flag) {
            ApplyBodyImpulse(obj->player->car.Body, &imp, &off);
        } else {
            SetVector(&imp, frand(100000.0f) - 50000.0f, frand(100000.0f) - 50000.0f,
                      frand(100000.0f) - 50000.0f);
            ApplyBodyAngImpulse(obj->player->car.Body, &imp);
        }

        // set player moving just in case

        obj->player->car.Body->Stacked = FALSE;
        obj->player->car.Body->NoContactTime = ZERO;
        obj->player->car.Body->NoMoveTime = ZERO;

        // give its aerial back

        obj->player->car.Aerial.Length = bomb->OrigAerialLen;
    }
}

////////////////////
// weapon handler //
////////////////////

void PuttyBombBang(OBJECT* obj) {
    PUTTYBOMB_OBJ* bomb = (PUTTYBOMB_OBJ*)obj->Data;
    PUTTYBOMB_VERT* vert;
    MODEL* model = &LevelModel[obj->DefaultModel].Model;
    FrVector3 vec;
    long i;
    MODEL_VERTEX* mv;

    // darken car

    if (bomb->Timer < PUTTYBOMB_SPHERE_TIME) {
        obj->player->car.AddLit -= (long)(TimeStep * 4000);
        if (obj->player->car.AddLit < -1000)
            obj->player->car.AddLit = -1000;
    }

    // maintain light?

    if (obj->Light) {
        FTOL((float)sin(bomb->Timer / PUTTYBOMB_BANG_TIME * (RAD / 2.0f)) * 240.0f + frand(15.0f),
             obj->Light->r);
        obj->Light->g = obj->Light->r >> 1;
    }

    // maintain pieces

    for (i = 0; i < PUTTYBOMB_BANG_NUM; i++) {
        if (bomb->Bang[i].Age < 0.0f) {
            VecPlusEqScalarVec(&bomb->Bang[i].Pos, TimeStep, &obj->player->car.Body->Centre.Vel);

            bomb->Bang[i].Vel.v[X] = obj->player->car.Body->Centre.Vel.v[X];
            bomb->Bang[i].Vel.v[Z] = obj->player->car.Body->Centre.Vel.v[Z];
        } else {
            VecPlusEqScalarVec(&bomb->Bang[i].Pos, TimeStep, &bomb->Bang[i].Vel);

            bomb->Bang[i].Vel.v[X] *= (1.0f - 1.5f * TimeStep);
            bomb->Bang[i].Vel.v[Z] *= (1.0f - 1.5f * TimeStep);
        }

        bomb->Bang[i].Age += TimeStep;
    }

    // release smoke
    if (bomb->Timer > PUTTYBOMB_SPHERE_TIME && !FrReplaySimulatingEffects()) {
        bomb->SmokeTime += TimeStep;
        if (bomb->SmokeTime >= 0.1f) {
            for (i = 0; i < PUTTYBOMB_SMOKE_NUM; i++) {
                if (bomb->SmokeVert[i] < 0 ||
                    bomb->SmokeVert[i] >= obj->player->car.Models->Body->VertNum)
                    continue;
                RotTransVector(&obj->player->car.Body->Centre.WMatrix, &obj->player->car.BodyWorldPos,
                               (FrVector3*)&obj->player->car.Models->Body->VertPtr[bomb->SmokeVert[i]].x,
                               &vec);
                CreateSpark(SPARK_SMOKE3, &vec, &BombSmokeVel, 16.0f, 0);
            }
            bomb->SmokeTime -= 0.1f;
        }
    }

    // set vert UV's
    vert = (PUTTYBOMB_VERT*)(bomb + 1);
    mv = model->VertPtr;

    for (i = model->VertNum; i; i--, mv++, vert++) {
        vert->Time += vert->TimeAdd * TimeStep;

        mv->tu = (float)sin(vert->Time) * (12.0f / 256.0f) + (36.0f / 256.0f);
        mv->tv = (float)cos(vert->Time) * (12.0f / 256.0f) + (68.0f / 256.0f);
    }

    // set sphere size

    if (bomb->SphereRadius < 512.0f)
        bomb->SphereRadius += (512.0f - bomb->SphereRadius) * Real(5.04f) * TimeStep;

    // inc timer, kill?

    bomb->Timer += TimeStep;
    if (bomb->Timer >= PUTTYBOMB_BANG_TIME) {
        obj->player->car.IsBomb = FALSE;
        OBJ_FreeObject(obj);
        return;
    }

    // set bounding box + add to mesh fx lists
    if (bomb->Timer < PUTTYBOMB_SPHERE_TIME) {
        SetBBox(&bomb->Box, bomb->Pos.v[X] - bomb->SphereRadius - PUTTYBOMB_PUSH_RANGE,
                bomb->Pos.v[X] + bomb->SphereRadius + PUTTYBOMB_PUSH_RANGE,
                bomb->Pos.v[Y] - bomb->SphereRadius - PUTTYBOMB_PUSH_RANGE,
                bomb->Pos.v[Y] + bomb->SphereRadius + PUTTYBOMB_PUSH_RANGE,
                bomb->Pos.v[Z] - bomb->SphereRadius - PUTTYBOMB_PUSH_RANGE,
                bomb->Pos.v[Z] + bomb->SphereRadius + PUTTYBOMB_PUSH_RANGE);

        AddWorldMeshFx(PuttyBombWorldMeshFxChecker, obj);
        AddModelMeshFx(PuttyBombModelMeshFxChecker, obj);
    }
}

void PuttyBombMove(OBJECT* obj) {
    FrPlayer* player;
    PUTTYBOMB_OBJ* bomb = (PUTTYBOMB_OBJ*)obj->Data;

    // don't do if multiplayer and local player giving bomb
    // PC host arbitrates bomb ownership; each peer simulates its own car.
    if (fr_online::active() && !fr_online::host())
        return;

    // Make sure it isn't too late
    if (obj->player->car.WillDetonate)
        return;

    //
    //$TODO(JHarding): Confirm this is OK to do.
    // Keep the our "object" in the same position as the car
    // for sound effect purposes.
    CopyVec(&obj->player->car.Body->Centre.Pos, &obj->body.Centre.Pos);
    //$END_ADDITION

    // Loop over all other players
    for (player = PLR_PlayerHead; player != NULL; player = player->next) {
        if (player == obj->player)
            continue;

        // skip if multiplayer and not local player receiving bomb
        if (IsMultiPlayer() && !fr_online::host() && player->type != PLAYER_LOCAL)
            continue;

        // Have the players collided?
        if (!HaveCarsCollided(obj->player->ownedObject, player->ownedObject))
            continue;

        // If other player is already the bomb, no transferring
        if (player->car.IsBomb)
            continue;

        // Can the bomb be tranferred?
        if (player->car.NoReturnTimer > ZERO)
            continue;

        // send bomb transfer packet to everyone if multiplayer
        if (IsMultiPlayer()) {
            SendTransferBomb(obj->GlobalID, obj->player->PlayerID, player->PlayerID);
        }

        // transfer bomb
        TransferBomb(obj, obj->player, player);
    }
}

////////////////////////
// transfer bomb from //
////////////////////////

void TransferBomb(OBJECT* obj, FrPlayer* player1, FrPlayer* player2) {
    PUTTYBOMB_OBJ* bomb = (PUTTYBOMB_OBJ*)obj->Data;

    player1->car.IsBomb = FALSE;
    player1->car.WillDetonate = FALSE;
    player1->car.Aerial.Length = bomb->OrigAerialLen;
    player1->car.NoReturnTimer = PUTTYBOMB_NORETURN_TIME;

    player2->car.IsBomb = TRUE;
    player2->car.WillDetonate = FALSE;
    bomb->OrigAerialLen = player2->car.Aerial.Length;

    obj->player = player2;
}

////////////////////
// weapon handler //
////////////////////

void WaterBombHandler(OBJECT* obj) {
    FrObjectInitArg flag;
    WATERBOMB_OBJ* bomb = (WATERBOMB_OBJ*)obj->Data;
    FrMatrix3 mat;
    FrVector3 pos, dR, imp;
    REAL dist, dRLenSq, dRLen;
    BBOX bBox;
    FrPlayer* player;

    // inc age

    bomb->Age += TimeStep;

    // maintain sfx
#ifdef OLD_AUDIO
    if (obj->Sfx3D) {
        CopyVec(&obj->body.Centre.Pos, &obj->Sfx3D->Pos);
    }
#endif // !OLD_AUDIO
       // set wobble scalars

    bomb->ScalarHoriz = (float)sin((float)TIME2MS(TimerCurrent) / 100.0f) / 10.0f + 1.0f;
    bomb->ScalarVert = 2.0f - bomb->ScalarHoriz;

    // sub hit mag

    if (obj->body.BangMag) {
        if (obj->body.NOtherContacts > ZERO) {
            bomb->BangTol = -ONE;
        } else {
            bomb->BangTol -= obj->body.BangMag;
            if (obj->body.BangPlane.v[Y] > -0.7f && bomb->BangTol < 0.0f)
                bomb->BangTol = 0.0f;

            if (obj->body.BangMag > 100.0f) {
#ifdef OLD_AUDIO
                long vol = (long)obj->body.BangMag / 10;
                if (vol > SFX_MAX_VOL)
                    vol = SFX_MAX_VOL;
                PlaySfx3D(SFX_WATERBOMB_BOUNCE, vol, 22050, &obj->body.Centre.Pos, 2);
#else  // !OLD_AUDIO
                g_SoundEngine.Play3DSound(EFFECT_WaterBombBounce, FALSE, obj->body.Centre.Pos.v[0],
                                          obj->body.Centre.Pos.v[1], obj->body.Centre.Pos.v[2], NULL, 22050,
                                          (long)obj->body.BangMag / 10);
#endif // !OLD_AUDIO
            }
        }

        obj->body.BangMag = 0.0f;
    }

    // bang? A balloon on water drifts on for a moment, so it can still reach
    // a nearby target, then bursts instead of floating until it hits
    // something.
    bool onWater = false;
    {
        for (OBJECT* water = NextObjectOfType(OBJ_ObjectHead, OBJECT_TYPE_WATERBOX); water;
             water = NextObjectOfType(water->next, OBJECT_TYPE_WATERBOX)) {
            auto* box = static_cast<WATERBOX_OBJ*>(water->Data);
            // Count a balloon resting on the surface, not only a sunken one.
            const FrVector3& p = obj->body.Centre.Pos;
            if (box && water->aihandler && p.v[X] >= box->Box.Xmin && p.v[X] <= box->Box.Xmax &&
                p.v[Z] >= box->Box.Zmin && p.v[Z] <= box->Box.Zmax &&
                p.v[Y] >= box->Box.Ymin - WATERBOMB_RADIUS && p.v[Y] <= box->Box.Ymax) {
                onWater = true;
                break;
            }
        }
    }
    if (onWater)
        bomb->WaterTime += TimeStep;
    if (bomb->Age > WATERBOMB_MAX_AGE || bomb->WaterTime > WATERBOMB_MAX_WATER_TIME) {
        SetPlane(&obj->body.BangPlane, ZERO, -ONE, ZERO, obj->body.Centre.Pos.v[Y]);
        bomb->BangTol = -ONE;
    }

    if (bomb->BangTol < 0.0f) // || bomb->Age > WATERBOMB_MAX_AGE)
    {
#ifdef OLD_AUDIO
        PlaySfx3D(SFX_WATERBOMB_HIT, SFX_MAX_VOL, 22050, &obj->body.Centre.Pos, 2);
#else  // !OLD_AUDIO
        g_SoundEngine.Play3DSound(EFFECT_WaterBombHit, FALSE, obj->body.Centre.Pos.v[0],
                                  obj->body.Centre.Pos.v[1], obj->body.Centre.Pos.v[2]);
#endif // !OLD_AUDIO
       //      flag = (long)&LevelModel[obj->DefaultModel].Model;
       //      CreateObject(&obj->body.Centre.Pos, &obj->body.Centre.WMatrix, OBJECT_TYPE_DISSOLVEMODEL,
       //      &flag);

        dist = -PlaneDist(&obj->body.BangPlane, &obj->body.Centre.Pos);
        VecPlusScalarVec(&obj->body.Centre.Pos, dist, (FrVector3*)&obj->body.BangPlane, &pos);

        SetVec(&mat.mv[U], -obj->body.BangPlane.v[A], -obj->body.BangPlane.v[B], -obj->body.BangPlane.v[C]);
        SetVec(&mat.mv[L], mat.m[UY], mat.m[UZ], mat.m[UX]);
        CrossProduct(&mat.mv[U], &mat.mv[L], &mat.mv[R]);
        CrossProduct(&mat.mv[R], &mat.mv[U], &mat.mv[L]);

        if (!FrReplaySimulatingEffects())
            CreateObject(&pos, &mat, OBJECT_TYPE_SPLASH, &flag);

        // blow away nearby cars
        SetBBox(&bBox, obj->body.Centre.Pos.v[X] - WATERBOMB_EXPLODE_RADIUS,
                obj->body.Centre.Pos.v[X] + WATERBOMB_EXPLODE_RADIUS,
                obj->body.Centre.Pos.v[Y] - WATERBOMB_EXPLODE_RADIUS,
                obj->body.Centre.Pos.v[Y] + WATERBOMB_EXPLODE_RADIUS,
                obj->body.Centre.Pos.v[Z] - WATERBOMB_EXPLODE_RADIUS,
                obj->body.Centre.Pos.v[Z] + WATERBOMB_EXPLODE_RADIUS);
        for (player = PLR_PlayerHead; player != NULL; player = player->next) {
            if (player->type == PLAYER_GHOST || player->type == PLAYER_NONE)
                continue;

            // Quick bounding box test
            if (!BBTestXZY(&bBox, &player->car.Body->CollSkin.BBox))
                continue;

            // Sphere test
            VecMinusVec(&player->car.Body->Centre.Pos, &obj->body.Centre.Pos, &dR);
            if ((dRLenSq = VecDotVec(&dR, &dR)) > WATERBOMB_EXPLODE_RADIUS_SQ)
                continue;
            if (dRLenSq < WATERBOMB_EXPLODE_MIN_RADIUS_SQ)
                dRLenSq = WATERBOMB_EXPLODE_MIN_RADIUS_SQ;
            dRLen = (REAL)sqrt(dRLenSq);

            // Calculate the explosion impulse
            VecEqScalarVec(&imp, WATERBOMB_EXPLODE_IMPULSE / dRLenSq, &dR);
            imp.v[Y] = -WATERBOMB_EXPLODE_IMPULSE2 / dRLenSq;

            SetVec(&pos, frand(WATERBOMB_EXPLODE_OFFSET) - WATERBOMB_EXPLODE_OFFSET / 2,
                   frand(WATERBOMB_EXPLODE_OFFSET) - WATERBOMB_EXPLODE_OFFSET / 2,
                   frand(WATERBOMB_EXPLODE_OFFSET) - WATERBOMB_EXPLODE_OFFSET / 2);

            ApplyBodyImpulse(player->car.Body, &imp, &pos);

            // Reset last hit timer
            player->car.LastHitTimer = ZERO;

            player->car.Body->Stacked = FALSE;
            player->car.Body->NoContactTime = ZERO;
            player->car.Body->NoMoveTime = ZERO;
        }

        // Kill the water bomb
        OBJ_FreeObject(obj);
    }
}

////////////////////
// weapon handler //
////////////////////
void ElectroPulseHandler(OBJECT* obj) {
    long i, rgb, lmul;
    FrObjectInitArg flag;
    ELECTROPULSE_OBJ* electro = (ELECTROPULSE_OBJ*)obj->Data;
    FrPlayer* player;
    FrVector3 delta, vec, *nvec1, *nvec2, *pos, rotpos, v1, v2;
    REAL dist, ndist;

    MODEL *dmodel, *model = (MODEL*)&electro->Model;
    MODEL_POLY* mp;
    POLY_RGB* mrgb;
    MODEL_VERTEX* mv;
    ELECTROPULSE_VERT* evert;

    // set vert UV's

    mv = model->VertPtr;
    evert = (ELECTROPULSE_VERT*)(model->VertPtr + model->VertNum);

    for (i = model->VertNum; i; i--, mv++, evert++) {
        evert->Time += evert->TimeAdd * TimeStep;

        mv->tu = (float)sin(evert->Time) * (24.0f / 256.0f) + (96.0f / 256.0f);
        mv->tv = (float)cos(evert->Time) * (24.0f / 256.0f) + (96.0f / 256.0f);
    }

    // copy vert UV' to poly UV's + set rgb's

    if (electro->Age < 0.5f) {
        FTOL(electro->Age * 511.0f, lmul);
    } else if (electro->Age > 9.5f) {
        FTOL((10.0f - electro->Age) * 511.0f, lmul);
    } else {
        lmul = 255;
    }

    rgb = lmul | lmul << 8 | lmul << 16;
    mp = model->PolyPtr;
    mrgb = model->PolyRGB;

    for (i = model->PolyNum; i; i--, mp++, mrgb++) {
        mp->tu0 = mp->v0->tu;
        mp->tv0 = mp->v0->tv;

        mp->tu1 = mp->v1->tu;
        mp->tv1 = mp->v1->tv;

        mp->tu2 = mp->v2->tu;
        mp->tv2 = mp->v2->tv;

        if (mp->Type & POLY_QUAD) {
            mp->tu3 = mp->v3->tu;
            mp->tv3 = mp->v3->tv;
        }

        *(long*)&mrgb->rgb[0] = rgb;
        *(long*)&mrgb->rgb[1] = rgb;
        *(long*)&mrgb->rgb[2] = rgb;
        *(long*)&mrgb->rgb[3] = rgb;
    }

    // maintain light

    if (obj->Light) {
        CopyVec(&obj->player->car.Body->Centre.Pos, (FrVector3*)&obj->Light->x);

        obj->Light->b = lmul / 4 + (rand() & 31);
    }

    // maintain sfx

#ifdef OLD_AUDIO
    if (obj->Sfx3D) {
        CopyVec(&obj->player->car.Body->Centre.Pos, &obj->Sfx3D->Pos);

        obj->Sfx3D->Vol = SFX_MAX_VOL * lmul / 255;
    }
#else  // !OLD_AUDIO
    if (obj->pSfxInstance) {
        obj->pSfxInstance->SetVolume(DSBVOLUME_MIN + lmul * (DSBVOLUME_MAX - DSBVOLUME_MIN) / 255);
    }
#endif // !OLD_AUDIO

    // kill?

    electro->Age += TimeStep;
    if (electro->Age > 10.0f || obj->player->type == PLAYER_NONE) {

#ifdef OLD_AUDIO
        if (electro->ZapSfx)
            FreeSfx3D(electro->ZapSfx);
#else  // !OLD_AUDIO
        if (electro->pZapSound) {
            g_SoundEngine.ReturnInstance(electro->pZapSound);
            electro->pZapSound = NULL;
        }
#endif // !OLD_AUDIO

        OBJ_FreeObject(obj);
        return;
    }

    // N64 Env Map

    // check against other cars

    electro->JumpFlag = 0;

    pos = &obj->player->car.BodyWorldPos;

    for (player = PLR_PlayerHead; player; player = player->next) {

        // Don't affect self

        if (player == obj->player)
            continue;

        // Check separation

        SubVector(pos, &player->car.BodyWorldPos, &delta);
        dist = delta.v[X] * delta.v[X] + delta.v[Y] * delta.v[Y] + delta.v[Z] * delta.v[Z];
        if (dist > (ELECTRO_RANGE * ELECTRO_RANGE))
            continue;

        // line of sight

        if (!LineOfSight(&obj->player->car.Body->Centre.Pos, &player->car.Body->Centre.Pos))
            continue;

        // car in range

        if (player->car.PowerTimer == -ELECTROPULSE_NO_RETURN_TIME) {
            flag = (FrObjectInitArg)player;
            CreateObject(&player->car.Body->Centre.Pos, &player->car.Body->Centre.WMatrix,
                         OBJECT_TYPE_ELECTROZAPPED, &flag);

            // Reset last hit timer
            player->car.LastHitTimer = ZERO;
        }

        // Don't increase electropulse timer for cars already affected - horsepiss - do - cockpiss - don't; in
        // fact give a bit of time afterwards in which you can't be affected!

        if (player->car.PowerTimer == -ELECTROPULSE_NO_RETURN_TIME) {
            player->car.PowerTimer = ELECTRO_KILL_TIME;
        }

        // find his nearest vert to me

        SubVector(pos, &player->car.BodyWorldPos, &delta);
        TransposeRotVector(&player->car.Body->Centre.WMatrix, &delta, &rotpos);

        dmodel = &player->car.Models->Body[0];

        ndist = 1000000;
        mv = dmodel->VertPtr;
        for (i = dmodel->VertNum; i; i--, mv++) {
            SubVector((FrVector3*)&mv->x, &rotpos, &vec);
            dist = vec.v[X] * vec.v[X] + vec.v[Y] * vec.v[Y] + vec.v[Z] * vec.v[Z];
            if (dist < ndist) {
                ndist = dist;
                nvec1 = (FrVector3*)&mv->x;
            }
        }

        // find my nearest vert to him

        SubVector(&player->car.BodyWorldPos, pos, &delta);
        TransposeRotVector(&obj->player->car.Body->Centre.WMatrix, &delta, &rotpos);

        ndist = 1000000;

        mv = model->VertPtr;
        for (i = model->VertNum; i; i--, mv++) {
            SubVector((FrVector3*)&mv->x, &rotpos, &vec);
            dist = vec.v[X] * vec.v[X] + vec.v[Y] * vec.v[Y] + vec.v[Z] * vec.v[Z];
            if (dist < ndist) {
                ndist = dist;
                nvec2 = (FrVector3*)&mv->x;
            }
        }

        // save player + verts

        electro->Player[electro->JumpFlag] = player;

        {
            FrVector3 vEmpty;
            vEmpty.v[0] = vEmpty.v[1] = vEmpty.v[2] = 0.f;
            CopyVec(&vEmpty, &electro->JumpPos1[electro->JumpFlag]);
            CopyVec(&vEmpty, &electro->JumpPos2[electro->JumpFlag]);
        }

        // create sparks

        RotTransVector(&player->car.Body->Centre.WMatrix, &player->car.BodyWorldPos,
                       &electro->JumpPos1[electro->JumpFlag], &v1);
        RotTransVector(&obj->player->car.Body->Centre.WMatrix, &obj->player->car.BodyWorldPos,
                       &electro->JumpPos2[electro->JumpFlag], &v2);

        FTOL(TimeStep * 50.0f + 1.0f, i);
        for (; i; i--) {
            CreateSpark(SPARK_ELECTRIC, &v1, &ZeroVector, 200, 0);
            CreateSpark(SPARK_ELECTRIC, &v2, &ZeroVector, 200, 0);
        }

        // inc jump flag

        electro->JumpFlag++;
    }

    // update zap sfx
    if (electro->JumpFlag) {
#ifdef OLD_AUDIO
        if (!electro->ZapSfx)
            electro->ZapSfx =
                CreateSfx3D(SFX_ELECTROZAP, SFX_MAX_VOL, 22050, TRUE, &obj->player->car.Body->Centre.Pos, 2);
        else
            CopyVec(&obj->player->car.Body->Centre.Pos, &electro->ZapSfx->Pos);
#else  // !OLD_AUDIO
        if (!electro->pZapSound)
            g_SoundEngine.Play3DSound(EFFECT_ElectroZap, TRUE, obj, &electro->pZapSound);
#endif // !OLD_AUDIO
    } else {
#ifdef OLD_AUDIO
        if (electro->ZapSfx) {
            FreeSfx3D(electro->ZapSfx);
            electro->ZapSfx = NULL;
        }
#else  // !OLD_AUDIO
        if (electro->pZapSound) {
            g_SoundEngine.ReturnInstance(electro->pZapSound);
            electro->pZapSound = NULL;
        }
#endif // !OLD_AUDIO
    }
}

////////////////////
// weapon handler //
////////////////////

void OilSlickHandler(OBJECT* obj) {
    long i;
    OILSLICK_OBJ* oil = (OILSLICK_OBJ*)obj->Data;
    FrVector3 vec, pos, vel, v0, v1, v2, v3;
    FrMatrix3 mat;
    REAL mul, time;
    PLANE* plane;

    // falling

    if (!oil->Mode) {

        // update time

        oil->Age += TimeStep;

        // add vel

        obj->body.Centre.Vel.v[Y] += OILSLICK_GRAV * TimeStep;
        obj->body.Centre.Pos.v[Y] += obj->body.Centre.Vel.v[Y] * TimeStep;
        if (obj->body.Centre.Pos.v[Y] >= oil->LandHeight) {
            oil->Mode = 1;
            oil->Age = 0.0f;
            oil->Size = OILSLICK_MIN_SIZE;
            oil->Ymin = oil->LandHeight;
            oil->Ymax = oil->LandHeight;

            RotMatrixY(&mat, frand(1.0f));

            SetVector(&v0, -1.0f, 0, 1.0f);
            SetVector(&v1, 1.0f, 0, 1.0f);
            SetVector(&v2, 1.0f, 0, -1.0f);
            SetVector(&v3, -1.0f, 0, -1.0f);

            RotVector(&mat, &v0, &oil->Vel[0]);
            RotVector(&mat, &v1, &oil->Vel[1]);
            RotVector(&mat, &v2, &oil->Vel[2]);
            RotVector(&mat, &v3, &oil->Vel[3]);

            // Terrain slicks start high enough for the shadow projection;
            // floating slicks sit right on the water surface.
            const REAL slickY = oil->LandHeight - (oil->Floating ? 2.0f : 32.0f);
            SetVector(&pos, obj->body.Centre.Pos.v[X], slickY, obj->body.Centre.Pos.v[Z]);

            SetVector(&v0, -OILSLICK_MIN_SIZE, 0, OILSLICK_MIN_SIZE);
            SetVector(&v1, OILSLICK_MIN_SIZE, 0, OILSLICK_MIN_SIZE);
            SetVector(&v2, OILSLICK_MIN_SIZE, 0, -OILSLICK_MIN_SIZE);
            SetVector(&v3, -OILSLICK_MIN_SIZE, 0, -OILSLICK_MIN_SIZE);

            RotTransVector(&mat, &pos, &v0, &oil->Pos[0]);
            RotTransVector(&mat, &pos, &v1, &oil->Pos[1]);
            RotTransVector(&mat, &pos, &v2, &oil->Pos[2]);
            RotTransVector(&mat, &pos, &v3, &oil->Pos[3]);
        }
    }

    // on floor

    if (oil->Mode) {

        // expand

        mul = (oil->MaxSize - oil->Size) * TimeStep;
        oil->Size += mul;

        for (i = 0; i < 4; i++) {
            CopyVec(&oil->Vel[i], &vel);

            // Floating slicks spread evenly over the water; the terrain probe
            // would only deform them towards the bottom below.
            if (!oil->Floating) {
                SetVector(&vec, oil->Pos[i].v[X], oil->Pos[i].v[Y] + 1024, oil->Pos[i].v[Z]);
                LineOfSightDist(&oil->Pos[i], &vec, &time, &plane);
                if (time > 0.0f && time < 1.0f) {
                    vel.v[X] += plane->v[X] * 2.0f;
                    vel.v[Z] += plane->v[Z] * 2.0f;
                }
            }

            VecPlusEqScalarVec(&oil->Pos[i], mul, &vel);
        }

        // add to oilslick list

        if ((OilSlickCount < OILSLICK_LIST_MAX) && (oil->Age < 28.75f)) {
            OilSlickList[OilSlickCount].X = obj->body.Centre.Pos.v[X];
            OilSlickList[OilSlickCount].Z = obj->body.Centre.Pos.v[Z];
            OilSlickList[OilSlickCount].Radius = oil->Size;
            OilSlickList[OilSlickCount].SquaredRadius = oil->Size * oil->Size;

            if (oil->Floating) {
                // Boats test their hull centre, which rides above the surface.
                OilSlickList[OilSlickCount].Ymin = oil->LandHeight - 96.0f - COLL_EPSILON;
                OilSlickList[OilSlickCount].Ymax = oil->LandHeight + 64.0f + COLL_EPSILON;
            } else {
                OilSlickList[OilSlickCount].Ymin = oil->Ymin - COLL_EPSILON;
                OilSlickList[OilSlickCount].Ymax = oil->Ymax + COLL_EPSILON;
            }

            OilSlickCount++;
        }

        // kill?

        oil->Age += TimeStep;
        if (oil->Age > 30.0f) {
            OBJ_FreeObject(obj);
        }
    }
}

////////////////////
// weapon handler //
////////////////////

void OilSlickDropperHandler(OBJECT* obj) {
    OILSLICK_DROPPER_OBJ* dropper = (OILSLICK_DROPPER_OBJ*)obj->Data;
    FrObjectInitArg flags[2];
    REAL len, mul;
    FrVector3 delta;
    FrCar* car;

    // create new oil slick?

    car = &obj->player->car;

    if (!dropper->Count) {
        SetVector(&delta, 0.0f, 0.0f, 0.0f);
        len = DROPPER_GAP;
    } else {
        SubVector(&car->Body->Centre.Pos, &dropper->LastPos, &delta);
        len = Length(&delta);
    }

    if (len >= DROPPER_GAP) {

        // yep

        mul = DROPPER_GAP / len;
        VecPlusScalarVec(&dropper->LastPos, mul, &delta, &dropper->LastPos);

        flags[0] = (FrObjectInitArg)obj->player;
        FTOL(OILSLICK_MAX_SIZE - (float)dropper->Count * 16.0f, flags[1]);

        CreateObject(&dropper->LastPos, &car->Body->Centre.WMatrix, OBJECT_TYPE_OILSLICK, flags);

        dropper->Count++;
    }

    // kill dropper?

    dropper->Age += TimeStep;
    if (dropper->Age > 1.0f || dropper->Count >= 3) {
        OBJ_FreeObject(obj);
    }
}

/////////////////
// init weapon //
/////////////////

long InitWhirlpool(OBJECT* obj, FrObjectInitArg* flags) {
    WHIRLPOOL_OBJ* pool = (WHIRLPOOL_OBJ*)obj->Data;

    // setup handlers. The funnel itself is drawn in the wake pass by
    // FrDrawWhirlpools, so the object needs no model renderer of its own.

    obj->aihandler = (AI_HANDLER)WhirlpoolHandler;
    obj->flag.Draw = FALSE;

    // remember owner player

    obj->player = (FrPlayer*)flags[0];

    // setup

    pool->Age = 0.0f;
    pool->Strength = 0.0f;
    for (long i = 0; i < MAX_NUM_PLAYERS; i++)
        pool->TrapTime[i] = pool->SinkTime[i] = 0.0f;

    // the cyclone forms behind the boat

    VecPlusScalarVec(&obj->player->car.Body->Centre.Pos,
                     obj->player->car.Body->CollSkin.TightBBox.ZMin - 200.0f,
                     &obj->player->car.Body->Centre.WMatrix.mv[L], &obj->body.Centre.Pos);

    // it only lives on open water: find the water surface below the drop point

    const FrVector3& p = obj->body.Centre.Pos;
    pool->SurfaceY = 0.0f;
    long onWater = FALSE;
    // Overlapping waterboxes exist on some levels (boat_beach has a stray
    // deeper box loaded first), so use the highest surface (smallest Y, Y is
    // down), which is the one boats float on.
    for (OBJECT* water = NextObjectOfType(OBJ_ObjectHead, OBJECT_TYPE_WATERBOX); water;
         water = NextObjectOfType(water->next, OBJECT_TYPE_WATERBOX)) {
        auto* box = static_cast<WATERBOX_OBJ*>(water->Data);
        if (!box || !water->aihandler)
            continue;
        if (p.v[X] >= box->Box.Xmin && p.v[X] <= box->Box.Xmax && p.v[Z] >= box->Box.Zmin &&
            p.v[Z] <= box->Box.Zmax && p.v[Y] > box->Box.Ymin - 256.0f && p.v[Y] < box->Box.Ymax) {
            if (!onWater || box->Box.Ymin < pool->SurfaceY)
                pool->SurfaceY = box->Box.Ymin;
            onWater = TRUE;
        }
    }
    if (!onWater)
        return FALSE;

    obj->body.Centre.Pos.v[Y] = pool->SurfaceY;

    // sfx

#ifdef OLD_AUDIO
    PlaySfx3D(SFX_OILDROP, SFX_MAX_VOL, 22050, &obj->body.Centre.Pos, 2);
#else
    g_SoundEngine.Play3DSound(EFFECT_OilDrop, FALSE, obj);
#endif

    // No collision

    obj->CollType = COLL_TYPE_NONE;
    obj->body.CollSkin.AllowObjColls = FALSE;
    obj->body.CollSkin.AllowWorldColls = FALSE;

    return TRUE;
}

////////////////////
// weapon handler //
////////////////////

// True while the player has a battery turbo running: the turbo object lives
// exactly as long as the boost.
static long WhirlpoolTurboActive(const FrPlayer* player) {
    for (OBJECT* turbo = NextObjectOfType(OBJ_ObjectHead, OBJECT_TYPE_TURBO); turbo;
         turbo = NextObjectOfType(turbo->next, OBJECT_TYPE_TURBO)) {
        if (turbo->player == player && turbo->aihandler)
            return TRUE;
    }
    return FALSE;
}

void WhirlpoolHandler(OBJECT* obj) {
    WHIRLPOOL_OBJ* pool = (WHIRLPOOL_OBJ*)obj->Data;

    // age: grow in fast, fade out at the end of the lifetime

    pool->Age += TimeStep;
    if (pool->Age > WHIRLPOOL_LIFETIME) {
        OBJ_FreeObject(obj);
        return;
    }
    REAL grow = pool->Age / 0.8f;
    if (grow > 1)
        grow = 1;
    REAL fade = (WHIRLPOOL_LIFETIME - pool->Age) / WHIRLPOOL_COLLAPSE_TIME;
    if (fade > 1)
        fade = 1;
    pool->Strength = grow < fade ? grow : fade;
    if (pool->Strength < 0)
        pool->Strength = 0;
    const REAL strength = pool->Strength;
    if (strength < 0.3f)
        return;

    // throw every boat on the water around

    const REAL age = pool->Age;
    for (FrPlayer* player = PLR_PlayerHead; player; player = player->next) {
        if (player->type == PLAYER_NONE || player->type == PLAYER_GHOST)
            continue;
        FrCar* car = &player->car;
        if (!car->Body || !FrIsBoatCar(car->CarType))
            continue;
        const long slot = player->Slot;
        if (slot < 0 || slot >= MAX_NUM_PLAYERS)
            continue;
        FrBoatState& boatState = FrBoatStateFor(car);
        PARTICLE* centre = &car->Body->Centre;
        if (!car->InWater || !centre->InvMass) {
            // the physics only consumes the shove in the water
            boatState.whirlPushX = boatState.whirlPushZ = 0;
            continue;
        }

        const REAL dx = obj->body.Centre.Pos.v[X] - centre->Pos.v[X];
        const REAL dz = obj->body.Centre.Pos.v[Z] - centre->Pos.v[Z];
        const REAL dist = (REAL)sqrt(dx * dx + dz * dz);
        const long caught = pool->SinkTime[slot] > 0;

        // a battery turbo skims straight over the cyclone, even out of its grip
        if (car->RepositionTimer || (!caught && dist > WHIRLPOOL_PULL_RADIUS) || WhirlpoolTurboActive(player)) {
            pool->TrapTime[slot] = 0;
            pool->SinkTime[slot] = 0;
            continue;
        }

        REAL nx = 0, nz = 0;
        if (dist > 1) {
            nx = dx / dist;
            nz = dz / dist;
        }
        const REAL invMassStep = TimeStep / centre->InvMass;

        // Did the hull cross the core this frame? Swept test over the frame's
        // XZ movement, so a boat at any speed cannot skip over the centre.
        long hitCore = dist < WHIRLPOOL_CORE_RADIUS;
        if (!hitCore) {
            const REAL mx = centre->Vel.v[X] * TimeStep;
            const REAL mz = centre->Vel.v[Z] * TimeStep;
            const REAL len2 = mx * mx + mz * mz;
            if (len2 > 1) {
                // relative to the centre: last position is -(dx, dz) - m
                REAL t = (-(dx + mx) * -mx + -(dz + mz) * -mz) / len2;
                t = t < 0 ? 0 : (t > 1 ? 1 : t);
                const REAL cx = -(dx + mx) + mx * t;
                const REAL cz = -(dz + mz) + mz * t;
                hitCore = cx * cx + cz * cz < WHIRLPOOL_CORE_RADIUS * WHIRLPOOL_CORE_RADIUS;
            }
        }

        // Swallowed: crossing the core grabs the boat instantly, whatever its
        // speed. The cyclone holds it at the centre, kills its speed, spins it
        // and drags it under, then resets it.
        if (caught || hitCore) {
            pool->SinkTime[slot] += TimeStep;
            const REAL hold = Real(8);
            boatState.whirlPushX += (dx * hold - centre->Vel.v[X] * Real(6)) * invMassStep;
            boatState.whirlPushZ += (dz * hold - centre->Vel.v[Z] * Real(6)) * invMassStep;
            boatState.whirlYaw = Real(1.6);
            boatState.whirlSink = WHIRLPOOL_SINK_DEPTH;
            const REAL wobble = Real(0.5) * (REAL)sin(age * 9 + slot);
            boatState.whirlTiltX = -nx * Real(1.2) + nz * wobble;
            boatState.whirlTiltZ = -nz * Real(1.2) - nx * wobble;
            const long fullyUnder = centre->Pos.v[Y] > pool->SurfaceY + 140.0f;
            if (fullyUnder || pool->SinkTime[slot] > WHIRLPOOL_SINK_TIME) {
                pool->TrapTime[slot] = 0;
                pool->SinkTime[slot] = 0;
                StartCarReposition(player);
            }
            continue;
        }
        // Rim: the closer to the centre, the harder the boat is yanked. The
        // pow keeps it nasty even out at the edge. The swirl dominates so the
        // boat is flung round the funnel instead of straight into it, and a
        // gusting side kick makes the line unpredictable.
        const REAL closeness = (REAL)pow(1 - dist / WHIRLPOOL_PULL_RADIUS, Real(0.6)) * strength;
        const REAL gust = (REAL)sin(age * 6.3f + slot * 1.7f) * Real(0.5) + (REAL)sin(age * 2.9f + slot) * Real(0.3);
        const REAL pull = car->TopSpeed * Real(1.6) * closeness;
        const REAL swirl = car->TopSpeed * (Real(2.2) + gust) * closeness;
        boatState.whirlPushX += (nx * pull - nz * swirl) * invMassStep;
        boatState.whirlPushZ += (nz * pull + nx * swirl) * invMassStep;

        // Spin the hull with the cyclone, with gusts that jerk the bow around.
        boatState.whirlYaw = closeness * (Real(1.0) + gust);

        // Heel the hull into the funnel wall, wobbling, harder near the centre
        // and harder still when running with the rotation.
        REAL align = 0;
        const REAL speed = (REAL)sqrt(centre->Vel.v[X] * centre->Vel.v[X] + centre->Vel.v[Z] * centre->Vel.v[Z]);
        if (speed > 1) {
            // swirl direction is (-nz, nx): the tangential shove above
            align = (centre->Vel.v[X] * -nz + centre->Vel.v[Z] * nx) / speed;
            if (align < 0)
                align = 0;
        }
        const REAL tilt = closeness * (Real(1.1) + Real(0.5) * align);
        const REAL wobble = closeness * Real(0.45) * (REAL)sin(age * 7.5f + slot * 2.3f);
        boatState.whirlTiltX = -nx * tilt + nz * wobble;
        boatState.whirlTiltZ = -nz * tilt - nx * wobble;

        // the water already sucks the hull down near the core
        boatState.whirlSink = (40.0f + 80.0f * align) * closeness * closeness;
    }
}

////////////////////
// weapon handler //
////////////////////

void ChromeBallHandler(OBJECT* obj) {
    long vel;
    CHROMEBALL_OBJ* ball = (CHROMEBALL_OBJ*)obj->Data;

    // inc age

    ball->Age += TimeStep;

    // set radius

    if (ball->Age < 0.5f)
        ball->Radius = (CHROMEBALL_MAX_RAD - CHROMEBALL_MIN_RAD) * ball->Age * 2.0f + CHROMEBALL_MIN_RAD;
    else if (ball->Age > 29.0f)
        ball->Radius = (CHROMEBALL_MAX_RAD - CHROMEBALL_MIN_RAD) * (30.0f - ball->Age) + CHROMEBALL_MIN_RAD;
    else
        ball->Radius = CHROMEBALL_MAX_RAD;

    obj->body.CollSkin.Sphere[0].Radius = obj->body.CollSkin.WorldSphere[0].Radius =
        obj->body.CollSkin.OldWorldSphere[0].Radius = ball->Radius;

    // maintain sfx

#ifdef OLD_AUDIO
    if (obj->Sfx3D) {
        FTOL(Length(&obj->body.Centre.Vel), vel);

        obj->Sfx3D->Freq = 5000 + vel * 4;

        obj->Sfx3D->Vol = vel / 2;
        if (obj->Sfx3D->Vol > SFX_MAX_VOL)
            obj->Sfx3D->Vol = SFX_MAX_VOL;

        CopyVec(&obj->body.Centre.Pos, &obj->Sfx3D->Pos);
    }
#else  // !OLD_AUDIO
    if (obj->pSfxInstance) {
        FTOL(Length(&obj->body.Centre.Vel), vel);
        obj->pSfxInstance->SetSampleParameters(5000 + vel * 4, vel / 2);
    }
#endif // !OLD_AUDIO

    // Reset knocks
    if (obj->body.BangMag > TO_VEL(Real(500))) {
        long vol, freq;

        //      vol = SFX_MAX_VOL;
        vol = (long)obj->body.BangMag / 10;
        if (vol > SFX_MAX_VOL)
            vol = SFX_MAX_VOL;

        freq = 22050;

#ifdef OLD_AUDIO
        PlaySfx3D(SFX_CHROMEBALL_DROP, vol, freq, &obj->body.Centre.Pos, 2);
#else  // !OLD_AUDIO
        g_SoundEngine.Play3DSound(EFFECT_BallDrop, FALSE, obj, NULL, freq, vol);
#endif // !OLD_AUDIO
        obj->body.Banged = FALSE;
        obj->body.BangMag = ZERO;
    }

    // kill?

    if (ball->Age >= 30.0f) {
        OBJ_FreeObject(obj);
    }
}

////////////////////
// weapon handler //
////////////////////

////////////////////
// weapon handler //
////////////////////
void TurboAIHandler(OBJECT* obj) {
    TURBO2_OBJ* turbo = (TURBO2_OBJ*)obj->Data;
    int iWhl;

    turbo->Age += TimeStep;
    if (turbo->Age < turbo->LifeTime && obj->player->type != PLAYER_NONE) {
        obj->player->car.TopSpeed =
            obj->player->car.DefaultTopSpeed * (ONE + (ONE - turbo->Age / turbo->LifeTime));
        // obj->player->car.TopSpeed = TO_VEL(MPH2OGU_SPEED * 75) * (ONE + HALF * (ONE - turbo->Age /
        // turbo->LifeTime));

        for (iWhl = 0; iWhl < CAR_NWHEELS; iWhl++) {
            obj->player->car.Wheel[iWhl].StaticFriction = Real(2.0f);
            obj->player->car.Wheel[iWhl].KineticFriction = Real(2.0f);
            obj->player->car.DownForceMod = Real(4.0);
            // obj->player->car.Wheel[iWhl].Grip = TO_GRIP(Real(0.025));
        }

    } else {
        obj->player->car.TopSpeed = obj->player->car.DefaultTopSpeed;

        for (iWhl = 0; iWhl < CAR_NWHEELS; iWhl++) {
            obj->player->car.Wheel[iWhl].StaticFriction =
                CarInfo[obj->player->car.CarType].Wheel[iWhl].StaticFriction;
            obj->player->car.Wheel[iWhl].KineticFriction =
                CarInfo[obj->player->car.CarType].Wheel[iWhl].KineticFriction;
            // obj->player->car.Wheel[iWhl].Grip = CarInfo[obj->player->car.CarType].Wheel[iWhl].Grip;
            obj->player->car.DownForceMod = CarInfo[obj->player->car.CarType].DownForceMod;

            if (GameSettings.PlayMode == MODE_KIDS) {
                obj->player->car.Wheel[iWhl].StaticFriction =
                    (obj->player->car.Wheel[iWhl].StaticFriction * 5) / 4;
                obj->player->car.Wheel[iWhl].KineticFriction = obj->player->car.Wheel[iWhl].StaticFriction;
            }
        }

        OBJ_FreeObject(obj);
    }
}

////////////////////
// weapon handler //
////////////////////
void Turbo2Handler(OBJECT* obj) {
    TURBO2_OBJ* turbo = (TURBO2_OBJ*)obj->Data;

#ifdef OLD_AUDIO
    // maintain sfx
    if (obj->Sfx3D) {
        CopyVec(&obj->player->car.BodyWorldPos, &obj->Sfx3D->Pos);
    }
#endif // !OLD_AUDIO

    long i, rgb, lmul;
    MODEL* model = (MODEL*)&turbo->Model;

    POLY_RGB* mrgb;
    MODEL_VERTEX* mv;
    TURBO2_VERT* tvert;
    MODEL_POLY* mp;

    // set vert UV's

    mv = model->VertPtr;
    tvert = (TURBO2_VERT*)(model->VertPtr + model->VertNum);

    for (i = model->VertNum; i; i--, mv++, tvert++) {
        tvert->Time += tvert->TimeAdd * TimeStep;

        mv->tu = (float)sin(tvert->Time) * tvert->Size + tvert->Offset;
        mv->tv = (float)cos(tvert->Time) * tvert->Size + (160.0f / 256.0f);
    }

    // copy vert UV's to poly UV's + set rgb's

    if (turbo->Age < 0.5f) {
        FTOL(turbo->Age * 384.0f, lmul);
    } else if (turbo->Age > turbo->LifeTime - 0.5f) {
        FTOL((turbo->LifeTime - turbo->Age) * 384.0f, lmul);
    } else {
        lmul = 192;
    }

    rgb = lmul | lmul << 8 | lmul << 16;

    mp = model->PolyPtr;
    mrgb = model->PolyRGB;

    for (i = model->PolyNum; i; i--, mp++, mrgb++) {
        mp->tu0 = mp->v0->tu;
        mp->tv0 = mp->v0->tv;

        mp->tu1 = mp->v1->tu;
        mp->tv1 = mp->v1->tv;

        mp->tu2 = mp->v2->tu;
        mp->tv2 = mp->v2->tv;

        if (mp->Type & POLY_QUAD) {
            mp->tu3 = mp->v3->tu;
            mp->tv3 = mp->v3->tv;
        }

        *(long*)&mrgb->rgb[0] = rgb;
        *(long*)&mrgb->rgb[1] = rgb;
        *(long*)&mrgb->rgb[2] = rgb;
        *(long*)&mrgb->rgb[3] = rgb;
    }

    // maintain light

    if (obj->Light) {
        CopyVec(&obj->player->car.Body->Centre.Pos, (FrVector3*)&obj->Light->x);

        obj->Light->r = lmul / 4 + (rand() & 7);
        obj->Light->g = obj->Light->r / 2;
    }

    // age / kill?

    // N64 version of the effect...
    // simply swap the usual gamecar env map
    //----------------------------------------
}

////////////////////
// weapon handler //
////////////////////
void SpringHandler(OBJECT* obj) {
    FrVector3 imp;

    ScalarVecPlusScalarVec(
        -obj->player->car.Body->Centre.Mass * 1000, &obj->player->car.Body->Centre.WMatrix.mv[U],
        obj->player->car.Body->Centre.Mass * 1000, &obj->player->car.Body->Centre.WMatrix.mv[L], &imp)
        VecPlusEqVec(&obj->player->car.Body->Centre.Impulse, &imp);

    OBJ_FreeObject(obj);
}

////////////////////
// weapon handler //
////////////////////

void ElectroZappedHandler(OBJECT* obj) {
    long i, rgb, lmul;
    ELECTROZAPPED_OBJ* electro = (ELECTROZAPPED_OBJ*)obj->Data;
    MODEL* model = (MODEL*)&electro->Model;
    MODEL_POLY* mp;
    POLY_RGB* mrgb;
    MODEL_VERTEX* mv;
    ELECTROZAPPED_VERT* evert;

    // set vert UV's

    mv = model->VertPtr;
    evert = (ELECTROZAPPED_VERT*)(model->VertPtr + model->VertNum);

    for (i = model->VertNum; i; i--, mv++, evert++) {
        evert->Time += evert->TimeAdd * TimeStep;

        mv->tu = (float)sin(evert->Time) * (24.0f / 256.0f) + (96.0f / 256.0f);
        mv->tv = (float)cos(evert->Time) * (24.0f / 256.0f) + (96.0f / 256.0f);
    }

    // copy vert UV' to poly UV's + set rgb's

    if (obj->player->car.PowerTimer > ZERO) {
        FTOL(obj->player->car.PowerTimer * 80.0f, lmul);
    } else {
        lmul = 0;
    }

    rgb = lmul | lmul << 8 | lmul << 16;

    mp = model->PolyPtr;
    mrgb = model->PolyRGB;

    for (i = model->PolyNum; i; i--, mp++, mrgb++) {
        mp->tu0 = mp->v0->tu;
        mp->tv0 = mp->v0->tv;

        mp->tu1 = mp->v1->tu;
        mp->tv1 = mp->v1->tv;

        mp->tu2 = mp->v2->tu;
        mp->tv2 = mp->v2->tv;

        if (mp->Type & POLY_QUAD) {
            mp->tu3 = mp->v3->tu;
            mp->tv3 = mp->v3->tv;
        }

        *(long*)&mrgb->rgb[0] = rgb;
        *(long*)&mrgb->rgb[1] = rgb;
        *(long*)&mrgb->rgb[2] = rgb;
        *(long*)&mrgb->rgb[3] = rgb;
    }

    // kill?

    if ((obj->player->car.PowerTimer <= ZERO) || (obj->player->type == PLAYER_NONE)) {
        OBJ_FreeObject(obj);
        return;
    }
}

////////////////////
// weapon handler //
////////////////////

void BombGlowHandler(OBJECT* obj) {
    long i, rgb, lmul;
    BOMBGLOW_OBJ* glow = (BOMBGLOW_OBJ*)obj->Data;
    MODEL* model = (MODEL*)&glow->Model;
    MODEL_POLY* mp;
    POLY_RGB* mrgb;
    MODEL_VERTEX* mv;
    BOMBGLOW_VERT* gvert;

    // set vert UV's

    mv = model->VertPtr;
    gvert = (BOMBGLOW_VERT*)(model->VertPtr + model->VertNum);

    for (i = model->VertNum; i; i--, mv++, gvert++) {
        gvert->Time += gvert->TimeAdd * TimeStep;

        mv->tu = (float)sin(gvert->Time) * (12.0f / 256.0f) + (36.0f / 256.0f);
        mv->tv = (float)cos(gvert->Time) * (12.0f / 256.0f) + (44.0f / 256.0f);
    }

    // copy vert UV' to poly UV's + set rgb's

    FTOL(glow->Timer / PUTTYBOMB_COUNTDOWN2 * 128.0f, lmul);
    rgb = lmul | lmul << 8 | lmul << 16;

    mp = model->PolyPtr;
    mrgb = model->PolyRGB;

    for (i = model->PolyNum; i; i--, mp++, mrgb++) {
        mp->tu0 = mp->v0->tu;
        mp->tv0 = mp->v0->tv;

        mp->tu1 = mp->v1->tu;
        mp->tv1 = mp->v1->tv;

        mp->tu2 = mp->v2->tu;
        mp->tv2 = mp->v2->tv;

        if (mp->Type & POLY_QUAD) {
            mp->tu3 = mp->v3->tu;
            mp->tv3 = mp->v3->tv;
        }

        *(long*)&mrgb->rgb[0] = rgb;
        *(long*)&mrgb->rgb[1] = rgb;
        *(long*)&mrgb->rgb[2] = rgb;
        *(long*)&mrgb->rgb[3] = rgb;
    }

    // kill?

    glow->Timer += TimeStep;
    if (glow->Timer >= PUTTYBOMB_COUNTDOWN2) {
        OBJ_FreeObject(obj);
        return;
    }
}

//////////////////////
// render shockwave //
//////////////////////

void RenderShockwave(OBJECT* obj) {
    SHOCKWAVE_OBJ* shockwave = (SHOCKWAVE_OBJ*)obj->Data;
    FACING_POLY poly;
    FrMatrix3 mat;
    REAL ang;

    // render head

    if (shockwave->Alive) {
        poly.Xsize = poly.Ysize = 40.0f;
        poly.Tpage = TPAGE_FX1;
        poly.U = 0.0f / 256.0f;
        poly.V = 64.0f / 256.0f;
        poly.Usize = poly.Vsize = 64.0f / 256.0f;
        poly.RGB = 0xffffff;

        ang = (float)TIME2MS(CurrentTimer()) / 2000.0f;

        RotMatrixZ(&mat, ang);
        DrawFacingPolyRotMirror(&obj->body.Centre.Pos, &mat, &poly, 1, -128);

        RotMatrixZ(&mat, -ang);
        DrawFacingPolyRotMirror(&obj->body.Centre.Pos, &mat, &poly, 1, -128);
    }
}

///////////////////////////////
// shockwave mesh fx checker //
///////////////////////////////

void ShockwaveWorldMeshFxChecker(void* data) {
    long i, j;
    CUBE_HEADER** cubelist;
    OBJECT* obj = (OBJECT*)data;
    SHOCKWAVE_OBJ* shockwave = (SHOCKWAVE_OBJ*)obj->Data;
    FrVector3 vec, *pos = &obj->body.Centre.Pos;
    WORLD_VERTEX* wv;
    WORLD_MIRROR_VERTEX* wmv;
    REAL dist, mul, pull;

    // loop thru world cubes

    cubelist = World.CubeList;

    for (i = 0; i < WorldCubeCount; i++) {

        // check bounding box

        if (cubelist[i]->Xmin > shockwave->Box.XMax || cubelist[i]->Xmax < shockwave->Box.XMin ||
            cubelist[i]->Ymin > shockwave->Box.YMax || cubelist[i]->Ymax < shockwave->Box.YMin ||
            cubelist[i]->Zmin > shockwave->Box.ZMax || cubelist[i]->Zmax < shockwave->Box.ZMin)
            continue;

        // check spheres

        SubVector((FrVector3*)&cubelist[i]->CentreX, pos, &vec);
        if (Length(&vec) > cubelist[i]->Radius + shockwave->Reach)
            continue;

        // ok, set verts

        if (cubelist[i]->MeshFxFlag & MESHFX_USENEWVERTS) {
            wv = cubelist[i]->Model.VertPtr;
            for (j = cubelist[i]->Model.VertNum; j; j--, wv++) {
                SubVector((FrVector3*)&wv->x2, pos, &vec);
                dist = Length(&vec);
                if (dist < shockwave->Reach) {
                    pull = (shockwave->Reach - dist) * SHOCKWAVE_PULL_MAX_MUL;
                    if (pull > dist * SHOCKWAVE_PULL_MIN_MUL)
                        pull = dist * SHOCKWAVE_PULL_MIN_MUL;
                    mul = pull / dist;
                    VecMinusScalarVec((FrVector3*)&wv->x2, mul, &vec, (FrVector3*)&wv->x2);
                }
            }

            wmv = cubelist[i]->Model.MirrorVertPtr;
            for (j = cubelist[i]->Model.MirrorVertNum; j; j--, wmv++) {
                SubVector((FrVector3*)&wmv->RealVertex->x2, pos, &vec);
                dist = Length(&vec);
                if (dist < shockwave->Reach) {
                    pull = (shockwave->Reach - dist) * SHOCKWAVE_PULL_MAX_MUL;
                    if (pull > dist * SHOCKWAVE_PULL_MIN_MUL)
                        pull = dist * SHOCKWAVE_PULL_MIN_MUL;
                    mul = pull / dist;
                    VecMinusScalarVec((FrVector3*)&wmv->x2, mul, &vec, (FrVector3*)&wmv->x2);
                }
            }
        } else {
            wv = cubelist[i]->Model.VertPtr;
            for (j = cubelist[i]->Model.VertNum; j; j--, wv++) {
                SubVector((FrVector3*)&wv->x, pos, &vec);
                dist = Length(&vec);
                if (dist < shockwave->Reach) {
                    pull = (shockwave->Reach - dist) * SHOCKWAVE_PULL_MAX_MUL;
                    if (pull > dist * SHOCKWAVE_PULL_MIN_MUL)
                        pull = dist * SHOCKWAVE_PULL_MIN_MUL;
                    mul = pull / dist;
                    VecMinusScalarVec((FrVector3*)&wv->x, mul, &vec, (FrVector3*)&wv->x2);
                } else {
                    CopyVec((FrVector3*)&wv->x, (FrVector3*)&wv->x2);
                }
            }

            wmv = cubelist[i]->Model.MirrorVertPtr;
            for (j = cubelist[i]->Model.MirrorVertNum; j; j--, wmv++) {
                SubVector((FrVector3*)&wmv->RealVertex->x, pos, &vec);
                dist = Length(&vec);
                if (dist < shockwave->Reach) {
                    pull = (shockwave->Reach - dist) * SHOCKWAVE_PULL_MAX_MUL;
                    if (pull > dist * SHOCKWAVE_PULL_MIN_MUL)
                        pull = dist * SHOCKWAVE_PULL_MIN_MUL;
                    mul = pull / dist;
                    VecMinusScalarVec((FrVector3*)&wmv->x, mul, &vec, (FrVector3*)&wmv->x2);
                } else {
                    CopyVec((FrVector3*)&wmv->x, (FrVector3*)&wmv->x2);
                }
            }
        }

        // set mesh flag

        cubelist[i]->MeshFxFlag |= MESHFX_USENEWVERTS;
    }
}

///////////////////////////////
// shockwave mesh fx checker //
///////////////////////////////

void ShockwaveModelMeshFxChecker(void* data) {
    long j;
    REAL pull, dist, mul, rad = ModelMeshModel->Radius;
    OBJECT* obj = (OBJECT*)data;
    SHOCKWAVE_OBJ* shockwave = (SHOCKWAVE_OBJ*)obj->Data;
    FrVector3 delta, newdelta, vec;
    MODEL_VERTEX* mv;

    // quick radius bounding box test

    if (ModelMeshPos->v[X] + rad < shockwave->Box.XMin || ModelMeshPos->v[X] - rad > shockwave->Box.XMax ||
        ModelMeshPos->v[Y] + rad < shockwave->Box.YMin || ModelMeshPos->v[Y] - rad > shockwave->Box.YMax ||
        ModelMeshPos->v[Z] + rad < shockwave->Box.ZMin || ModelMeshPos->v[Z] - rad > shockwave->Box.ZMax)
        return;

    // get delta vector

    SubVector(&obj->body.Centre.Pos, ModelMeshPos, &delta);

    // sphere test

    dist = Length(&delta);
    if (dist > rad + shockwave->Reach)
        return;

    // put delta vector into model space

    TransposeRotVector(ModelMeshMat, &delta, &newdelta);

    // proper bounding box test

    if (ModelMeshModel->Xmax < newdelta.v[X] - shockwave->Reach ||
        ModelMeshModel->Xmin > newdelta.v[X] + shockwave->Reach ||
        ModelMeshModel->Ymax < newdelta.v[Y] - shockwave->Reach ||
        ModelMeshModel->Ymin > newdelta.v[Y] + shockwave->Reach ||
        ModelMeshModel->Zmax < newdelta.v[Z] - shockwave->Reach ||
        ModelMeshModel->Zmin > newdelta.v[Z] + shockwave->Reach)
        return;

    // ok, set verts

    if (ModelMeshFxCount == 1)
        FrSetModelDeformation(&newdelta, shockwave->Reach, 1.f, SHOCKWAVE_PULL_MAX_MUL,
                              SHOCKWAVE_PULL_MIN_MUL);
    mv = ModelMeshModel->VertPtr;

    if (*ModelMeshFlag & MODEL_USENEWVERTS) {
        for (j = ModelMeshModel->VertNum; j; j--, mv++) {
            SubVector((FrVector3*)&mv->x2, &newdelta, &vec);
            dist = Length(&vec);
            if (dist < shockwave->Reach) {
                pull = (shockwave->Reach - dist) * SHOCKWAVE_PULL_MAX_MUL;
                if (pull > dist * SHOCKWAVE_PULL_MIN_MUL)
                    pull = dist * SHOCKWAVE_PULL_MIN_MUL;
                mul = pull / dist;
                VecMinusScalarVec((FrVector3*)&mv->x2, mul, &vec, (FrVector3*)&mv->x2);
            }
        }
    } else {
        for (j = ModelMeshModel->VertNum; j; j--, mv++) {
            SubVector((FrVector3*)&mv->x, &newdelta, &vec);
            dist = Length(&vec);
            if (dist < shockwave->Reach) {
                pull = (shockwave->Reach - dist) * SHOCKWAVE_PULL_MAX_MUL;
                if (pull > dist * SHOCKWAVE_PULL_MIN_MUL)
                    pull = dist * SHOCKWAVE_PULL_MIN_MUL;
                mul = pull / dist;
                VecMinusScalarVec((FrVector3*)&mv->x, mul, &vec, (FrVector3*)&mv->x2);
            } else {
                CopyVec((FrVector3*)&mv->x, (FrVector3*)&mv->x2);
            }
        }
    }

    // set flag

    *ModelMeshFlag |= MODEL_USENEWVERTS;
}

////////////////////////////////
// putty bomb mesh fx checker //
////////////////////////////////

void PuttyBombWorldMeshFxChecker(void* data) {
    long i, j;
    CUBE_HEADER** cubelist;
    OBJECT* obj = (OBJECT*)data;
    PUTTYBOMB_OBJ* bomb = (PUTTYBOMB_OBJ*)obj->Data;
    FrVector3 vec, *pos = &bomb->Pos;
    WORLD_VERTEX* wv;
    WORLD_MIRROR_VERTEX* wmv;
    REAL dist, mul, push, scalar;

    // loop thru world cubes

    cubelist = World.CubeList;

    for (i = 0; i < WorldCubeCount; i++) {

        // check bounding box

        if (cubelist[i]->Xmin > bomb->Box.XMax || cubelist[i]->Xmax < bomb->Box.XMin ||
            cubelist[i]->Ymin > bomb->Box.YMax || cubelist[i]->Ymax < bomb->Box.YMin ||
            cubelist[i]->Zmin > bomb->Box.ZMax || cubelist[i]->Zmax < bomb->Box.ZMin)
            continue;

        // check spheres

        SubVector((FrVector3*)&cubelist[i]->CentreX, pos, &vec);
        if (Length(&vec) > cubelist[i]->Radius + bomb->SphereRadius + PUTTYBOMB_PUSH_RANGE)
            continue;

        // ok, set verts

        scalar = (PUTTYBOMB_SPHERE_TIME - bomb->Timer) / PUTTYBOMB_SPHERE_TIME;

        if (cubelist[i]->MeshFxFlag & MESHFX_USENEWVERTS) {
            wv = cubelist[i]->Model.VertPtr;
            for (j = cubelist[i]->Model.VertNum; j; j--, wv++) {
                SubVector((FrVector3*)&wv->x2, pos, &vec);
                dist = Length(&vec);

                push = (PUTTYBOMB_PUSH_RANGE - abs(bomb->SphereRadius - dist)) * scalar;
                if (push > 0.0f) {
                    mul = push / dist;
                    VecPlusScalarVec((FrVector3*)&wv->x2, mul, &vec, (FrVector3*)&wv->x2);
                }
            }

            wmv = cubelist[i]->Model.MirrorVertPtr;
            for (j = cubelist[i]->Model.MirrorVertNum; j; j--, wmv++) {
                SubVector((FrVector3*)&wmv->RealVertex->x2, pos, &vec);
                dist = Length(&vec);

                push = (PUTTYBOMB_PUSH_RANGE - abs(bomb->SphereRadius - dist)) * scalar;
                if (push > 0.0f) {
                    mul = push / dist;
                    VecPlusScalarVec((FrVector3*)&wmv->x2, mul, &vec, (FrVector3*)&wmv->x2);
                }
            }
        } else {
            wv = cubelist[i]->Model.VertPtr;
            for (j = cubelist[i]->Model.VertNum; j; j--, wv++) {
                SubVector((FrVector3*)&wv->x, pos, &vec);
                dist = Length(&vec);

                push = (PUTTYBOMB_PUSH_RANGE - abs(bomb->SphereRadius - dist)) * scalar;
                if (push > 0.0f) {
                    mul = push / dist;
                    VecPlusScalarVec((FrVector3*)&wv->x, mul, &vec, (FrVector3*)&wv->x2);
                } else {
                    CopyVec((FrVector3*)&wv->x, (FrVector3*)&wv->x2);
                }
            }

            wmv = cubelist[i]->Model.MirrorVertPtr;
            for (j = cubelist[i]->Model.MirrorVertNum; j; j--, wmv++) {
                SubVector((FrVector3*)&wmv->RealVertex->x, pos, &vec);
                dist = Length(&vec);

                push = (PUTTYBOMB_PUSH_RANGE - abs(bomb->SphereRadius - dist)) * scalar;
                if (push > 0.0f) {
                    mul = push / dist;
                    VecPlusScalarVec((FrVector3*)&wmv->x, mul, &vec, (FrVector3*)&wmv->x2);
                } else {
                    CopyVec((FrVector3*)&wmv->x, (FrVector3*)&wmv->x2);
                }
            }
        }

        // set mesh flag

        cubelist[i]->MeshFxFlag |= MESHFX_USENEWVERTS;
    }
}

////////////////////////////////
// putty bomb mesh fx checker //
////////////////////////////////

void PuttyBombModelMeshFxChecker(void* data) {
    long j;
    REAL push, dist, mul, scalar, rad = ModelMeshModel->Radius;
    OBJECT* obj = (OBJECT*)data;
    PUTTYBOMB_OBJ* bomb = (PUTTYBOMB_OBJ*)obj->Data;
    FrVector3 delta, newdelta, vec;
    MODEL_VERTEX* mv;

    // quick radius bounding box test

    if (ModelMeshPos->v[X] + rad < bomb->Box.XMin || ModelMeshPos->v[X] - rad > bomb->Box.XMax ||
        ModelMeshPos->v[Y] + rad < bomb->Box.YMin || ModelMeshPos->v[Y] - rad > bomb->Box.YMax ||
        ModelMeshPos->v[Z] + rad < bomb->Box.ZMin || ModelMeshPos->v[Z] - rad > bomb->Box.ZMax)
        return;

    // get delta vector

    SubVector(&bomb->Pos, ModelMeshPos, &delta);

    // sphere test

    dist = Length(&delta);
    if (dist > rad + bomb->SphereRadius + PUTTYBOMB_PUSH_RANGE)
        return;

    // put delta vector into model space

    TransposeRotVector(ModelMeshMat, &delta, &newdelta);

    // proper bounding box test

    if (ModelMeshModel->Xmax < newdelta.v[X] - bomb->SphereRadius ||
        ModelMeshModel->Xmin > newdelta.v[X] + bomb->SphereRadius ||
        ModelMeshModel->Ymax < newdelta.v[Y] - bomb->SphereRadius ||
        ModelMeshModel->Ymin > newdelta.v[Y] + bomb->SphereRadius ||
        ModelMeshModel->Zmax < newdelta.v[Z] - bomb->SphereRadius ||
        ModelMeshModel->Zmin > newdelta.v[Z] + bomb->SphereRadius)
        return;

    // ok, set verts

    scalar = (PUTTYBOMB_SPHERE_TIME - bomb->Timer) / PUTTYBOMB_SPHERE_TIME;

    if (ModelMeshFxCount == 1)
        FrSetModelDeformation(&newdelta, bomb->SphereRadius, 2.f, PUTTYBOMB_PUSH_RANGE, scalar);
    mv = ModelMeshModel->VertPtr;

    if (*ModelMeshFlag & MODEL_USENEWVERTS) {
        for (j = ModelMeshModel->VertNum; j; j--, mv++) {
            SubVector((FrVector3*)&mv->x2, &newdelta, &vec);
            dist = Length(&vec);

            push = (PUTTYBOMB_PUSH_RANGE - abs(bomb->SphereRadius - dist)) * scalar;
            if (push > 0.0f) {
                mul = push / dist;
                VecPlusScalarVec((FrVector3*)&mv->x2, mul, &vec, (FrVector3*)&mv->x2);
            }
        }
    } else {
        for (j = ModelMeshModel->VertNum; j; j--, mv++) {
            SubVector((FrVector3*)&mv->x, &newdelta, &vec);
            dist = Length(&vec);

            push = (PUTTYBOMB_PUSH_RANGE - abs(bomb->SphereRadius - dist)) * scalar;
            if (push > 0.0f) {
                mul = push / dist;
                VecPlusScalarVec((FrVector3*)&mv->x, mul, &vec, (FrVector3*)&mv->x2);
            } else {
                CopyVec((FrVector3*)&mv->x, (FrVector3*)&mv->x2);
            }
        }
    }

    // set flag

    *ModelMeshFlag |= MODEL_USENEWVERTS;
}

//////////////////////////
// render electro pulse //
//////////////////////////
void RenderElectroPulse(OBJECT* obj) {
    long i;
    ELECTROPULSE_OBJ* electro = (ELECTROPULSE_OBJ*)obj->Data;
    FrCar* car = &obj->player->car;
    FrVector3 v1, v2, dir1, dir2;
    FrPlayer* nplayer;

    // draw model

    obj->renderflag.visible |=
        RenderObjectModel(&car->Body->Centre.WMatrix, &car->BodyWorldPos, &electro->Model, obj->EnvRGB,
                          obj->EnvOffsetX, obj->EnvOffsetY, obj->EnvScale, obj->renderflag, FALSE);

    // draw jump spark?

    for (i = 0; i < electro->JumpFlag; i++) {
        nplayer = (FrPlayer*)electro->Player[i];

        RotTransVector(&nplayer->car.Body->Centre.WMatrix, &nplayer->car.BodyWorldPos, &electro->JumpPos1[i],
                       &v1);
        RotTransVector(&obj->player->car.Body->Centre.WMatrix, &obj->player->car.BodyWorldPos,
                       &electro->JumpPos2[i], &v2);

        VecEqScalarVec(&dir2, Real(300), &obj->player->car.Body->Centre.WMatrix.mv[L]);
        dir2.v[1] = Real(0);

        dir1.v[0] = Real(0);
        dir1.v[1] = Real(-100);
        dir1.v[2] = Real(0);

        DrawJumpSpark(&v1, &v2, &dir1, &dir2, 0);
    }
}

//////////////////////
// render oil slick //
/////////////////////
void RenderOilSlick(OBJECT* obj) {
    OILSLICK_OBJ* oil = (OILSLICK_OBJ*)obj->Data;
    FACING_POLY poly;
    long rgb;
    BOUNDING_BOX box;

    // falling?

    if (!oil->Mode) {
        if (oil->Age < 0.5f)
            poly.Xsize = poly.Ysize = oil->Age * 48.0f + 8.0f;
        else
            poly.Xsize = poly.Ysize = 32.0f;

        poly.U = 130.0f / 256.0f;
        poly.V = 66.0f / 256.0f;
        poly.Usize = poly.Vsize = 60.0f / 256.0f;
        poly.Tpage = TPAGE_FX1;
        poly.RGB = 0xffffff;

        DrawFacingPoly(&obj->body.Centre.Pos, &poly, 2, 0);
    }

    // on floor

    else {
        long semi;
        if (BlendSubtract) {
            if (oil->Age < 28.0f) {
                rgb = 0xffffff;
            } else {
                FTOL((30.0f - oil->Age) * 127, rgb);
                rgb |= (rgb << 8) | (rgb << 16);
            }
            semi = 2;
        } else {
            if (oil->Age < 28.0f) {
                rgb = 0xf0000000;
            } else {
                FTOL((30.0f - oil->Age) * 120, rgb);
                rgb <<= 24;
            }
            semi = 0;
        }

        if (oil->Floating) {
            // Boat Racing: drawn after the scene transparency instead, by
            // FrDrawFloatingOilSlicks, so the water can never cover it.
        } else {
            DrawShadow(&oil->Pos[0], &oil->Pos[1], &oil->Pos[2], &oil->Pos[3], 130.0f / 256.0f,
                       66.0f / 256.0f, 60.0f / 256.0f, 60.0f / 256.0f, rgb, -2.0f, 256.0f, semi,
                       TPAGE_FX1, &box);

            oil->Ymin = box.Ymin - 1.0f;
            oil->Ymax = box.Ymax + 1.0f;
        }
    }
}

////////////////////////////////
// render floating oil slicks //
////////////////////////////////

// Floating (boat race) oil slicks are drawn once the scene transparency has
// been flushed. Queued as semi-transparent polygons they were depth sorted
// per triangle together with the water, and every water triangle sorted in
// front of them was blended over the film, cutting jagged wedges out of it.
// The water does not write depth, so drawn here the film always lies on top
// of it, while the depth test still hides it behind boats and the shore.
// Each slick is a small grid heaving gently with the water, drawn in two
// batched draws: the film, then an additive rainbow sheen.
void FrDrawFloatingOilSlicks() {
    constexpr int kCells = 6;
    constexpr int kSide = kCells + 1;
    static VERTEX_TEX1 verts[kSide * kSide];
    static unsigned char clipped[kSide * kSide];
    static uint16_t indices[kCells * kCells * 6];

    const auto saved = fr::canvasState();
    long drawn = FALSE;

    for (OBJECT* obj = NextObjectOfType(OBJ_ObjectHead, OBJECT_TYPE_OILSLICK); obj;
         obj = NextObjectOfType(obj->next, OBJECT_TYPE_OILSLICK)) {
        OILSLICK_OBJ* oil = (OILSLICK_OBJ*)obj->Data;
        if (!oil || !oil->Mode || !oil->Floating)
            continue;

        // film colour, as the original slick: darkening (subtractive) or alpha
        const long subtract = BlendSubtract;
        unsigned film;
        if (subtract) {
            long level = 255;
            if (oil->Age >= 28.0f)
                FTOL((30.0f - oil->Age) * 127, level);
            film = unsigned(level) * 0x010101u;
        } else {
            long alpha = 0xf0;
            if (oil->Age >= 28.0f)
                FTOL((30.0f - oil->Age) * 120, alpha);
            film = unsigned(alpha) << 24;
        }

        // sheen strength: grows in as the slick spreads, fades with it
        REAL sheen = oil->MaxSize > 0 ? oil->Size / oil->MaxSize : 1.0f;
        if (oil->Age > 28.0f)
            sheen *= (30.0f - oil->Age) * 0.5f;
        if (sheen < 0)
            sheen = 0;

        // Grid over the four corners, heaving with a gentle swell. The water
        // writes no depth, so the exact height only matters for perspective.
        int anyVisible = 0;
        for (int gz = 0; gz < kSide; ++gz) {
            for (int gx = 0; gx < kSide; ++gx) {
                // bilinear over the corners: u runs 0->1 (and 3->2), v runs 0->3
                const REAL u = REAL(gx) / kCells, v = REAL(gz) / kCells;
                FrVector3 p;
                for (int axis = X; axis <= Z; axis += Z - X) {
                    const REAL top = oil->Pos[0].v[axis] + (oil->Pos[1].v[axis] - oil->Pos[0].v[axis]) * u;
                    const REAL bottom = oil->Pos[3].v[axis] + (oil->Pos[2].v[axis] - oil->Pos[3].v[axis]) * u;
                    p.v[axis] = top + (bottom - top) * v;
                }
                const REAL swell = (REAL)sin(oil->Age * 3.1f + p.v[X] * 0.02f + p.v[Z] * 0.015f);
                p.v[Y] = oil->LandHeight + 3.0f + 3.0f * swell; // on the rippled water, Y is down

                const int k = gz * kSide + gx;
                const REAL viewZ = p.v[X] * ViewMatrix.m[RZ] + p.v[Y] * ViewMatrix.m[UZ] +
                                   p.v[Z] * ViewMatrix.m[LZ] + ViewTrans.v[Z];
                clipped[k] = viewZ < RenderSettings.NearClip || viewZ >= RenderSettings.FarClip;
                anyVisible |= !clipped[k];
                VERTEX_TEX1& out = verts[k];
                RotTransPersVector(&ViewMatrixScaled, &ViewTransScaled, &p, (REAL*)&out);
                out.tu = (130.0f + 60.0f * u) / 256.0f;
                out.tv = (66.0f + 60.0f * v) / 256.0f;
                out.specular = 0xff000000;
            }
        }
        if (!anyVisible)
            continue;

        // triangles with a vertex outside the near/far planes are dropped
        unsigned count = 0;
        for (int gz = 0; gz < kCells; ++gz) {
            for (int gx = 0; gx < kCells; ++gx) {
                const uint16_t a = uint16_t(gz * kSide + gx), b = uint16_t(a + 1);
                const uint16_t d = uint16_t(a + kSide), c = uint16_t(d + 1);
                if (!clipped[a] && !clipped[b] && !clipped[c]) {
                    indices[count++] = a;
                    indices[count++] = b;
                    indices[count++] = c;
                }
                if (!clipped[a] && !clipped[c] && !clipped[d]) {
                    indices[count++] = a;
                    indices[count++] = c;
                    indices[count++] = d;
                }
            }
        }
        if (!count)
            continue;

        // Explicit render state, restored afterwards: no alpha test (the
        // slick texture has no meaningful alpha in subtractive mode), depth
        // test on, depth write off.
        auto& state = fr::canvasState();
        state.texture = TexInfo[TPAGE_FX1].Texture;
        state.blend = true;
        state.depthTest = true;
        state.depthWrite = false;
        state.fog = false;
        state.alphaTest = false;
        state.wrap = false;

        // film
        for (int k = 0; k < kSide * kSide; ++k)
            verts[k].color = film;
        if (subtract) {
            state.source = fr::Zero;
            state.destination = fr::InverseSourceColor;
            state.alphaModulate = false;
        } else {
            state.source = fr::SourceAlpha;
            state.destination = fr::InverseSourceAlpha;
            state.alphaModulate = true;
        }
        fr::drawScreen(fr::Primitive::Triangles, verts, count, indices);

        // iridescent sheen: hue bands drifting across the film, weaker at the edge
        if (sheen > 0.02f) {
            for (int gz = 0; gz < kSide; ++gz) {
                for (int gx = 0; gx < kSide; ++gx) {
                    const int k = gz * kSide + gx;
                    const REAL cu = REAL(gx) / kCells - 0.5f, cv = REAL(gz) / kCells - 0.5f;
                    const REAL edge = 1.0f - 2.4f * (cu * cu + cv * cv);
                    const REAL phase = (REAL)gx * 0.55f + (REAL)gz * 0.4f + oil->Age * 0.7f;
                    const REAL level = 46.0f * sheen * (edge > 0 ? edge : 0);
                    const unsigned r = unsigned(level * (0.5f + 0.5f * (REAL)sin(phase)));
                    const unsigned g = unsigned(level * (0.5f + 0.5f * (REAL)sin(phase + 2.094f)));
                    const unsigned b = unsigned(level * (0.5f + 0.5f * (REAL)sin(phase + 4.189f)));
                    verts[k].color = 0xff000000u | (r << 16) | (g << 8) | b;
                }
            }
            state.source = fr::One;
            state.destination = fr::One;
            state.alphaModulate = false;
            fr::drawScreen(fr::Primitive::Triangles, verts, count, indices);
        }
        drawn = TRUE;
    }

    if (drawn)
        fr::canvasState() = saved;
}

/////////////////////////
// render turbo2 model //
/////////////////////////

void RenderTurbo2(OBJECT* obj) {
    TURBO2_OBJ* turbo = (TURBO2_OBJ*)obj->Data;
    FrCar* car = &obj->player->car;

    // draw model

    obj->renderflag.visible |=
        RenderObjectModel(&car->Body->Centre.WMatrix, &car->BodyWorldPos, &turbo->Model, obj->EnvRGB,
                          obj->EnvOffsetX, obj->EnvOffsetY, obj->EnvScale, obj->renderflag, FALSE);
}

////////////////////////
// render chrome ball //
////////////////////////

void RenderChromeBall(OBJECT* obj) {
    CHROMEBALL_OBJ* ball = (CHROMEBALL_OBJ*)obj->Data;
    FrCar* car = &obj->player->car;
    FrMatrix3 mat;
    REAL mul;
    REAL z;
    BOUNDING_BOX box;
    MODEL* model = &LevelModel[obj->DefaultModel].Model;
    FrVector3 v0, v1, v2, v3, *pos = &obj->body.Centre.Pos;
    MODEL_VERTEX* mv;
    MODEL_POLY* mp;
    long visflag;
    short flag = 0;
    long i;

    // set rad matrix

    CopyMat(&obj->body.Centre.WMatrix, &mat);
    mul = ball->Radius / LevelModel[obj->DefaultModel].Model.Radius;
    mat.m[XX] *= mul;
    mat.m[XY] *= mul;
    mat.m[XZ] *= mul;
    mat.m[YX] *= mul;
    mat.m[YY] *= mul;
    mat.m[YZ] *= mul;
    mat.m[ZX] *= mul;
    mat.m[ZY] *= mul;
    mat.m[ZZ] *= mul;

    // get bounding box

    box.Xmin = pos->v[X] - model->Radius;
    box.Xmax = pos->v[X] + model->Radius;
    box.Ymin = pos->v[Y] - model->Radius;
    box.Ymax = pos->v[Y] + model->Radius;
    box.Zmin = pos->v[Z] - model->Radius;
    box.Zmax = pos->v[Z] + model->Radius;

    // test against visicubes

    if (TestObjectVisiboxes(&box))
        return;

    // skip if offscreen

    visflag = TestSphereToFrustum(pos, ball->Radius, &z);
    if (visflag == SPHERE_OUT)
        return;
    if (visflag == SPHERE_IN)
        flag |= MODEL_DONOTCLIP;
    if (z - ball->Radius < RenderSettings.NearClip)
        flag |= MODEL_NEARCLIP;

    // set visible flag

    obj->renderflag.visible = TRUE;

    // force env textures

    SetEnvStatic(pos, &obj->body.Centre.WMatrix, 0x808080, 0.0f, 0.1f, 0.5f);

    mv = model->VertPtr;

    for (i = 0; i < model->VertNum; i++, mv++) {
        mv->tu = (mv->nx * EnvMatrix.m[RX] + mv->ny * EnvMatrix.m[UX] + mv->nz * EnvMatrix.m[LX]) + 0.5f;
        mv->tv = (mv->nx * EnvMatrix.m[RY] + mv->ny * EnvMatrix.m[UY] + mv->nz * EnvMatrix.m[LY]) + 0.6f;
        mv->color = *(long*)&EnvRgb;
    }

    mp = model->PolyPtr;

    for (i = 0; i < model->PolyNum; i++, mp++) {
        mp->Tpage = TPAGE_ENVSTILL;
        mp->tu0 = mp->v0->tu;
        mp->tv0 = mp->v0->tv;
        mp->tu1 = mp->v1->tu;
        mp->tv1 = mp->v1->tv;
        mp->tu2 = mp->v2->tu;
        mp->tv2 = mp->v2->tv;

        if (mp->Type & POLY_QUAD) {
            mp->tu3 = mp->v3->tu;
            mp->tv3 = mp->v3->tv;
        }

        *(long*)&model->PolyRGB[i].rgb[0] = 0xc0c0c0;
        *(long*)&model->PolyRGB[i].rgb[1] = 0xc0c0c0;
        *(long*)&model->PolyRGB[i].rgb[2] = 0xc0c0c0;
        *(long*)&model->PolyRGB[i].rgb[3] = 0xc0c0c0;
    }

    // in light?

    if (CheckObjectLight(pos, &box, model->Radius)) {
        flag |= MODEL_LIT;
        AddModelLight(model, pos, &obj->body.Centre.WMatrix);
    }

    // reflect?

    if (RenderSettings.Mirror) {
        if (GetMirrorPlane(pos)) {
            if (ViewCameraPos.v[Y] < MirrorHeight)
                flag |= MODEL_MIRROR;
        }
    }

    // in fog?

    if (z + model->Radius > RenderSettings.FogStart && DxState.Fog) {
        ModelVertFog = (pos->v[Y] - RenderSettings.VertFogStart) * RenderSettings.VertFogMul;
        if (ModelVertFog < 0)
            ModelVertFog = 0;
        if (ModelVertFog > 255)
            ModelVertFog = 255;

        flag |= MODEL_FOG;
        FOG_ON();
    }

    // mesh fx?

    CheckModelMeshFx(model, &obj->body.Centre.WMatrix, pos, &flag);

    // draw model

    DrawModel(model, &mat, pos, flag);

    // fog off?

    if (flag & MODEL_FOG)
        FOG_OFF();

    // draw shadow

    SetVector(&v0, pos->v[X] - ball->Radius, pos->v[Y], pos->v[Z] - ball->Radius);
    SetVector(&v1, pos->v[X] + ball->Radius, pos->v[Y], pos->v[Z] - ball->Radius);
    SetVector(&v2, pos->v[X] + ball->Radius, pos->v[Y], pos->v[Z] + ball->Radius);
    SetVector(&v3, pos->v[X] - ball->Radius, pos->v[Y], pos->v[Z] + ball->Radius);

    DrawShadow(&v0, &v1, &v2, &v3, 193.0f / 256.0f, 129.0f / 256.0f, 62.0f / 256.0f, 62.0f / 256.0f,
               BlendSubtract ? 0x808080 : 0x80000000, -2.0f, 0.0f, BlendSubtract ? 2 : 0, TPAGE_FX1, NULL);
}

///////////////////////////
// render electro zapped //
///////////////////////////

void RenderElectroZapped(OBJECT* obj) {
    ELECTROZAPPED_OBJ* electro = (ELECTROZAPPED_OBJ*)obj->Data;
    FrCar* car = &obj->player->car;

    // draw model

    obj->renderflag.visible |=
        RenderObjectModel(&car->Body->Centre.WMatrix, &car->BodyWorldPos, &electro->Model, obj->EnvRGB,
                          obj->EnvOffsetX, obj->EnvOffsetY, obj->EnvScale, obj->renderflag, FALSE);
}

//////////////////////
// render bomb glow //
//////////////////////

void RenderBombGlow(OBJECT* obj) {
    BOMBGLOW_OBJ* glow = (BOMBGLOW_OBJ*)obj->Data;
    FrCar* car = &obj->player->car;

    // draw model

    obj->renderflag.visible |=
        RenderObjectModel(&car->Body->Centre.WMatrix, &car->BodyWorldPos, &glow->Model, obj->EnvRGB,
                          obj->EnvOffsetX, obj->EnvOffsetY, obj->EnvScale, obj->renderflag, FALSE);
}

//////////////////////
// render waterbomb //
//////////////////////

void RenderWaterBomb(OBJECT* obj) {
    WATERBOMB_OBJ* bomb = (WATERBOMB_OBJ*)obj->Data;
    FrVector3 vec, vec2;
    FrMatrix3 mat;

    // get world pos / mat

    SetVector(&vec2, WaterBombOff.v[X],
              WaterBombOff.v[Y] + (WATERBOMB_RADIUS * bomb->ScalarHoriz) - WATERBOMB_RADIUS,
              WaterBombOff.v[Z]);
    RotTransVector(&obj->body.Centre.WMatrix, &obj->body.Centre.Pos, &vec2, &vec);
    CopyMatrix(&obj->body.Centre.WMatrix, &mat);

    mat.m[RX] *= bomb->ScalarHoriz;
    mat.m[RY] *= bomb->ScalarHoriz;
    mat.m[RZ] *= bomb->ScalarHoriz;
    mat.m[LX] *= bomb->ScalarHoriz;
    mat.m[LY] *= bomb->ScalarHoriz;
    mat.m[LZ] *= bomb->ScalarHoriz;

    mat.m[YX] *= bomb->ScalarVert;
    mat.m[YY] *= bomb->ScalarVert;
    mat.m[YZ] *= bomb->ScalarVert;

    // draw

    obj->renderflag.visible |=
        RenderObjectModel(&mat, &vec, &LevelModel[obj->DefaultModel].Model, obj->EnvRGB, obj->EnvOffsetX,
                          obj->EnvOffsetY, obj->EnvScale, obj->renderflag, TRUE);
}

///////////////////////////
// render puttybomb bang //
///////////////////////////

void RenderPuttyBombBang(OBJECT* obj) {
    PUTTYBOMB_OBJ* bomb = (PUTTYBOMB_OBJ*)obj->Data;
    long i, frame, rgb;
    REAL mul, x, z, tu, tv, size;
    FACING_POLY poly;
    FrMatrix3 mat;
    MODEL* model = &LevelModel[obj->DefaultModel].Model;
    MODEL_POLY* mp;
    POLY_RGB* mrgb;
    FrVector3 v0, v1, v2, v3;

    // draw bang pieces

    poly.Usize = poly.Vsize = 30.0f / 256.0f;
    poly.Tpage = TPAGE_FX3;
    poly.RGB = 0xffffff;

    for (i = 0; i < PUTTYBOMB_BANG_NUM; i++)
        if (bomb->Bang[i].Age >= 0.0f && bomb->Bang[i].Age < bomb->Bang[i].Life) {
            FTOL(bomb->Bang[i].Age / bomb->Bang[i].Life * 16.0f, frame);
            poly.U = ((float)(frame & 7) * 32.0f + 1.0f) / 256.0f;
            poly.V = ((float)(frame / 8) * 32.0f + 33.0f) / 256.0f;

            poly.Xsize = poly.Ysize = bomb->Bang[i].Size;

            DrawFacingPoly(&bomb->Bang[i].Pos, &poly, 1, 0.0f);
        }

    // draw sphere / shockwave

    if (bomb->Timer < PUTTYBOMB_SPHERE_TIME) {

        // copy vert info to poly's

        FTOL((PUTTYBOMB_SPHERE_TIME - bomb->Timer) / PUTTYBOMB_SPHERE_TIME * 255.0f, rgb);
        rgb |= rgb << 8 | rgb << 16;

        mp = model->PolyPtr;
        mrgb = model->PolyRGB;

        for (i = model->PolyNum; i; i--, mp++, mrgb++) {
            mp->tu0 = mp->v0->tu;
            mp->tv0 = mp->v0->tv;

            mp->tu1 = mp->v1->tu;
            mp->tv1 = mp->v1->tv;

            mp->tu2 = mp->v2->tu;
            mp->tv2 = mp->v2->tv;

            if (mp->Type & POLY_QUAD) {
                mp->tu3 = mp->v3->tu;
                mp->tv3 = mp->v3->tv;
            }

            *(long*)&mrgb->rgb[0] = rgb;
            *(long*)&mrgb->rgb[1] = rgb;
            *(long*)&mrgb->rgb[2] = rgb;
            *(long*)&mrgb->rgb[3] = rgb;
        }

        // set mat, draw

        CopyMatrix(&Identity, &mat);

        mul = bomb->SphereRadius / model->Radius;

        VecMulScalar(&mat.mv[R], mul);
        VecMulScalar(&mat.mv[U], mul);
        VecMulScalar(&mat.mv[L], mul);

        if (obj->DefaultModel != -1)
            obj->renderflag.visible |=
                RenderObjectModel(&mat, &bomb->Pos, &LevelModel[obj->DefaultModel].Model, 0, obj->EnvOffsetX,
                                  obj->EnvOffsetY, obj->EnvScale, obj->renderflag, TRUE);

        // draw shockwave

        size = bomb->SphereRadius * 0.5f;

        for (x = -2.0f; x < 2.0f; x++)
            for (z = -2.0f; z < 2.0f; z++) {
                SetVector(&v0, x * size + bomb->Pos.v[X], bomb->Pos.v[Y] - 256.0f, z * size + bomb->Pos.v[Z]);
                SetVector(&v1, v0.v[X] + size, bomb->Pos.v[Y] - 256.0f, v0.v[Z]);
                SetVector(&v2, v0.v[X] + size, bomb->Pos.v[Y] - 256.0f, v0.v[Z] + size);
                SetVector(&v3, v0.v[X], bomb->Pos.v[Y] - 256.0f, v0.v[Z] + size);

                tu = (64.0f + x * 31.0f) / 256.0f;
                tv = (192.0f + z * 31.0f) / 256.0f;

                DrawShadow(&v0, &v1, &v2, &v3, tu, tv, 31.0f / 256.0f, 31.0f / 256.0f, rgb, -2.0f, 512.0f, 1,
                           TPAGE_FX3, NULL);
            }
    }
}

/////////////////////////////////////////////////////////////////////
//
// WeaponTarget: choose a target object for the given players weapon
//
/////////////////////////////////////////////////////////////////////

////////////////////////////////////////////////////////////////
//
// AttachWeaponCamera:
//
////////////////////////////////////////////////////////////////

void AttachWeaponCamera(OBJECT* obj) {
    // Make sure camera is free
    if (CAM_WeaponCamera != NULL)
        return;

    // Create the camera
    CAM_WeaponCamera = AddCamera(504, 192, 120, 90, CAMERA_FLAG_SECONDARY);
    if (CAM_WeaponCamera == NULL)
        return;

    // Set the camera type
    SetCameraFollow(CAM_WeaponCamera, obj, CAM_FOLLOW_WATCH);
}

////////////////////////////////////////////////////////////////
//
// DetachWeaponCamera:
//
////////////////////////////////////////////////////////////////

void DetachWeaponCamera(OBJECT* obj) {
    // Make sure camera exists
    if (CAM_WeaponCamera == NULL)
        return;

    // Make sure camera is attached to this object
    if (CAM_WeaponCamera->Object != obj)
        return;

    // Free camera
    RemoveCamera(CAM_WeaponCamera);
    CAM_WeaponCamera = NULL;
}
