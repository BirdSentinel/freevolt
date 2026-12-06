//-----------------------------------------------------------------------------
// File: fr_object_triggers.cpp
//
// Desc:
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#include "system/fr_system_engine.h"
#include "object/fr_object_triggers.h"
#include "system/fr_system_globals.h"
#include "math/fr_math_geometry.h"
#include "vehicle/fr_vehicle_car.h"
#include "vehicle/fr_vehicle_controls.h"
#include "object/fr_object_registry.h"
#include "input/fr_input_dispatch.h"
#include "race/fr_race_players.h"
#include "nav/fr_nav_dispatch.h"
#include "object/fr_object_factory.h"

#include "race/fr_race_loop.h"

#include "nav/fr_nav_car_driver.h"
#include "camera/fr_camera_camera.h"
#include "editor/fr_editor_trigger.h"
#include "object/fr_object_piano.h"
#include "render/fr_render_hud.h"

// globals

void TriggerObjectThrower(FrPlayer* player, long flag, long n, PLANE* planes);
void TriggerGapCamera(FrPlayer* player, long flag, long n, PLANE* planes);
void TriggerRepositionCar(FrPlayer* player, long flag, long n, PLANE* planes);

long TriggerNum;

TRIGGER* Triggers;

// trigger info - handler, local only

static TRIGGER_INFO TriggerInfo[] = {
    TriggerPiano,         FALSE, TriggerSplit,      TRUE,  TriggerTrackDir,      TRUE,
    TriggerCamera,        FALSE, CAI_TriggerAiHome, FALSE, TriggerCameraShorten, FALSE,
    TriggerObjectThrower, FALSE, TriggerGapCamera,  FALSE, // GAP-style time slow-down and camera rotate
    TriggerRepositionCar, FALSE,
};

///////////////////
// load triggers //
///////////////////
void LoadTriggers(char* file) {
    long i;
    REAL time;
    FILE* fp;
    FILE_TRIGGER ftri;
    FrVector3 vec;

    // zero misc

    TriggerNum = 0;
    Triggers = NULL;

    // open trigger file

    fp = fopen(file, "rb");
    if (!fp) {
        return;
    }

    // read trigger num

    fread(&TriggerNum, sizeof(TriggerNum), 1, fp);
    if (!TriggerNum) {
        fclose(fp);
        return;
    }

    // alloc ram for triggers

    Triggers = (TRIGGER*)malloc(sizeof(TRIGGER) * TriggerNum);
    if (!Triggers) {
        fclose(fp);
        DumpMessage(NULL, "Can't alloc memory for triggers!");
        QuitGame();
        return;
    }

    // load and convert each trigger

    for (i = 0; i < TriggerNum; i++) {

        // read file zone

        fread(&ftri, sizeof(ftri), 1, fp);

        // set misc

        Triggers[i].ID = ftri.ID;
        Triggers[i].Flag = ftri.Flag;
        Triggers[i].GlobalFirst = TRUE;
        Triggers[i].FrameStamp = FrameCount - 1;
        Triggers[i].Function = TriggerInfo[ftri.ID].Func;
        Triggers[i].LocalPlayerOnly = TriggerInfo[ftri.ID].LocalPlayerOnly;

        // set XYZ size

        Triggers[i].Size[0] = ftri.Size[0];
        Triggers[i].Size[1] = ftri.Size[1];
        Triggers[i].Size[2] = ftri.Size[2];

        // build 3 planes

        Triggers[i].Plane[0].v[A] = ftri.Matrix.m[RX];
        Triggers[i].Plane[0].v[B] = ftri.Matrix.m[RY];
        Triggers[i].Plane[0].v[C] = ftri.Matrix.m[RZ];
        Triggers[i].Plane[0].v[D] = -DotProduct(&ftri.Matrix.mv[R], &ftri.Pos);

        Triggers[i].Plane[1].v[A] = ftri.Matrix.m[UX];
        Triggers[i].Plane[1].v[B] = ftri.Matrix.m[UY];
        Triggers[i].Plane[1].v[C] = ftri.Matrix.m[UZ];
        Triggers[i].Plane[1].v[D] = -DotProduct(&ftri.Matrix.mv[U], &ftri.Pos);

        Triggers[i].Plane[2].v[A] = ftri.Matrix.m[LX];
        Triggers[i].Plane[2].v[B] = ftri.Matrix.m[LY];
        Triggers[i].Plane[2].v[C] = ftri.Matrix.m[LZ];
        Triggers[i].Plane[2].v[D] = -DotProduct(&ftri.Matrix.mv[L], &ftri.Pos);

        // set vec?

        vec.v[Y] = 0;

        if (Triggers[i].ID == TRIGGER_AIHOME) {
            if (Triggers[i].Flag < 8) {
                time = (float)Triggers[i].Flag / 8.0f;
                vec.v[X] = -Triggers[i].Size[X];
                vec.v[Z] = -Triggers[i].Size[Z] + Triggers[i].Size[Z] * time * 2;
            } else if (Triggers[i].Flag < 16) {
                time = (float)(Triggers[i].Flag - 8) / 8.0f;
                vec.v[X] = -Triggers[i].Size[X] + Triggers[i].Size[X] * time * 2;
                vec.v[Z] = Triggers[i].Size[Z];
            } else if (Triggers[i].Flag < 24) {
                time = (float)(Triggers[i].Flag - 16) / 8.0f;
                vec.v[X] = Triggers[i].Size[X];
                vec.v[Z] = Triggers[i].Size[Z] - Triggers[i].Size[Z] * time * 2;
            } else if (Triggers[i].Flag < 32) {
                time = (float)(Triggers[i].Flag - 24) / 8.0f;
                vec.v[X] = Triggers[i].Size[X] - Triggers[i].Size[X] * time * 2;
                vec.v[Z] = -Triggers[i].Size[Z];
            }

            RotTransVector(&ftri.Matrix, &ftri.Pos, &vec, &Triggers[i].Vector);
        }
    }

    // close file

    fclose(fp);
}

//
// N64 version
//

////////////////////////////////////////
// PSX Version of Loader, in your eye!!!
////////////////////////////////////////

///////////////////
// free triggers //
///////////////////

void FreeTriggers(void) {
    free(Triggers);
}

////////////////////
// check triggers //
////////////////////

void CheckTriggers(void) {
    long i, k, skip, flag;
    REAL dist;
    TRIGGER* trigger;
    FrCar* car;
    FrVector3* pos;
    FrPlayer* player;

    // loop thru all triggers

    trigger = Triggers;
    for (i = 0; i < TriggerNum; i++, trigger++)
        if (trigger->ID < TRIGGER_NUM) {

            // loop thru players

            for (player = PLR_PlayerHead; player != NULL; player = player->next) {
                car = &player->car;

                if (trigger->LocalPlayerOnly && player->type != PLAYER_LOCAL)
                    continue;

                // inside trigger?

                pos = &car->Body->Centre.Pos;

                skip = FALSE;
                for (k = 0; k < 3; k++) {
                    dist = PlaneDist(&trigger->Plane[k], pos);
                    if (dist < -trigger->Size[k] || dist > trigger->Size[k]) {
                        skip = TRUE;
                        break;
                    }
                }

                // yep

                if (!skip) {
                    flag = 0;
                    if (trigger->GlobalFirst)
                        flag |= TRIGGER_GLOBAL_FIRST;
                    if (trigger->FrameStamp != FrameCount)
                        flag |= TRIGGER_FRAME_FIRST;

                    if (trigger->Function)
                        trigger->Function(player, flag, trigger->Flag, trigger->Plane);

                    trigger->FrameStamp = FrameCount;
                    trigger->GlobalFirst = FALSE;
                }
            }
        }
}

/////////////////////////////////////////
// reset trigger flags of a given type //
/////////////////////////////////////////

////////////////////////////////////

///////////////////////
// trigger track dir //
///////////////////////
////////////////////////////////////

////////////////////////////////////////////////////////////////
//
// Trigger Object Thrower
//
////////////////////////////////////////////////////////////////

void TriggerObjectThrower(FrPlayer* player, long flag, long n, PLANE* planes) {
    OBJECT *obj, *newObj;
    OBJECT_THROWER_OBJ* objThrower;

    // Only happens once per level
    if (!(flag & TRIGGER_GLOBAL_FIRST))
        return;

    // Find the object associated with the trigger
    for (obj = OBJ_ObjectHead; obj != NULL; obj = obj->next) {

        // Is this an object of the right type?
        if (obj->Type != OBJECT_TYPE_OBJECT_THROWER)
            continue;

        // Is this the right object?
        objThrower = (OBJECT_THROWER_OBJ*)obj->Data;
        if (objThrower->ID != n)
            continue;

        // Chuck the object
        if (objThrower->ObjectType < OBJECT_TYPE_MAX) {
            newObj =
                CreateObject(&obj->body.Centre.Pos, &obj->body.Centre.WMatrix, objThrower->ObjectType, NULL);
        }
        if (newObj != NULL && objThrower->Speed > 0) {
            VecEqScalarVec(&newObj->body.Centre.Vel, objThrower->Speed * 50, &obj->body.Centre.WMatrix.mv[L]);
        }

        return;
    }
}

////////////////////////////////////////////////////////////////
//
// TriggerGapCamera:
//
////////////////////////////////////////////////////////////////

void TriggerGapCamera(FrPlayer* player, long flag, long n, PLANE* planes) {
    // Only for object looked at by main camera
    if (CAM_MainCamera == NULL)
        return;
    if (player->ownedObject != CAM_MainCamera->Object) {
        return;
    }

    // Only happen every 30 seconds
    if (GLP_GapCameraTimer > TO_TIME(Real(-30)))
        return;

    // Set the camera sweep variables
    GLP_TriggerGapCamera = TRUE;
    CopyVec(PlaneNormal(&planes[0]), &GLP_GapCameraMat.mv[R]);
    CopyVec(PlaneNormal(&planes[1]), &GLP_GapCameraMat.mv[U]);
    CopyVec(PlaneNormal(&planes[2]), &GLP_GapCameraMat.mv[L]);
}

////////////////////////////
// trigger reposition car //
////////////////////////////

void TriggerRepositionCar(FrPlayer* player, long flag, long n, PLANE* planes) {

    // start reposition

    player->controls.digital |= CTRL_REPOSITION;
    player->ownedObject->OutOfBounds = TRUE;
}
