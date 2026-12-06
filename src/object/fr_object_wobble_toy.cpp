#include "system/fr_system_pointer_types.h"
#include "system/fr_system_engine_headers.h"
#include "race/fr_race_replay.h"
long InitWeebel(OBJECT* obj, FrObjectInitArg* flags) {

    // not if time trial
    if (GameSettings.GameType == GAMETYPE_TRIAL)
        return FALSE;

    // set default model
    obj->DefaultModel = LoadOneLevelModel(LEVEL_MODEL_WEEBEL, TRUE, obj->renderflag, 0);
    if (obj->DefaultModel == -1)
        return FALSE;

    // set collision handler and type
    obj->CollType = COLL_TYPE_BODY;
    obj->collisionHandler = (COLL_HANDLER)COL_BodyCollHandler;

    // set move handler
    // obj->movehandler = (MOVE_HANDLER)MOV_MoveBodyClever;
    obj->movementHandler = (MOVE_HANDLER)MOV_MoveBody;
    obj->replayhandler = (REPLAY_HANDLER)DefaultObjectReplayStoreHandler;

    // setup remote handler

    // Physical properties
    obj->body.Centre.Mass = Real(0.5f);
    obj->body.Centre.InvMass = ONE / Real(0.5f);
    SetMat(&obj->body.BodyInertia, Real(100), ZERO, ZERO, ZERO, Real(100), ZERO, ZERO, ZERO, Real(100));
    SetMat(&obj->body.BodyInvInertia, ONE / Real(100), ZERO, ZERO, ZERO, ONE / Real(100), ZERO, ZERO, ZERO,
           ONE / Real(100));
    GetFrameInertia(&obj->body.BodyInvInertia, &obj->body.Centre.WMatrix, &obj->body.WorldInvInertia);

    obj->body.Centre.Hardness = Real(0.6);
    obj->body.Centre.Resistance = Real(0.001);
    obj->body.DefaultAngRes = Real(0.005);
    obj->body.AngResistance = Real(0.005);
    obj->body.AngResMod = Real(1.0);
    obj->body.Centre.Grip = Real(0.005);
    obj->body.Centre.StaticFriction = Real(1.3);
    obj->body.Centre.KineticFriction = Real(0.8);

    // Collision skin
    SetBodyConvex(&obj->body);
    obj->body.CollSkin.AllowObjColls = TRUE;
    obj->body.CollSkin.NConvex = LevelModel[obj->DefaultModel].CollSkin.NConvex;
    obj->body.CollSkin.NSpheres = LevelModel[obj->DefaultModel].CollSkin.NSpheres;
    obj->body.CollSkin.Convex = LevelModel[obj->DefaultModel].CollSkin.Convex;
    obj->body.CollSkin.Sphere = LevelModel[obj->DefaultModel].CollSkin.Sphere;
    CreateCopyCollSkin(&obj->body.CollSkin);
    MakeTightLocalBBox(&obj->body.CollSkin);
    InitWorldSkin(&obj->body.CollSkin, &obj->body.Centre.Pos, &obj->body.Centre.WMatrix);
    BuildWorldSkin(&obj->body.CollSkin, &obj->body.Centre.Pos, &obj->body.Centre.WMatrix);

    return TRUE;
}

REGISTER_OBJECT(OBJECT_TYPE_WEEBEL, InitWeebel, 0);
