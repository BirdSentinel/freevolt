#include "object/fr_object_train_route.h"
#include "render/fr_render_frontend_scene.h"
#include "race/fr_race_split_screen.h"
#include "render/fr_render_canvas.h"
#include "vehicle/fr_vehicle_skins.h"
#include "render/fr_render_decal_projection.h"
#include <cstdlib>
//-----------------------------------------------------------------------------
// File: fr_render_objects.cpp
//
// Desc: Header file for drawing objects like the car, wheels, and aerial.
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#include "system/fr_system_engine.h"
#include "render/fr_render_models.h"
#include "network/fr_network_session_compat.h"
#include "render/fr_render_particles.h"
#include "object/fr_object_antenna.h"
#include "physics/fr_physics_collision.h"
#include "physics/fr_physics_rigid_body.h"
#include "system/fr_system_globals.h"
#include "physics/fr_physics_wheel.h"
#include "vehicle/fr_vehicle_car.h"
#include "render/fr_render_objects.h"
#include "render/fr_render_shadows.h"
#include "render/fr_render_lighting.h"
#include "render/fr_render_pipeline.h"
#include "math/fr_math_geometry.h"
#include "camera/fr_camera_camera.h"
#include "system/fr_system_graphics_device.h"
#include "input/fr_input_device.h"
#include "vehicle/fr_vehicle_controls.h"
#include "object/fr_object_registry.h"
#include "input/fr_input_dispatch.h"
#include "race/fr_race_players.h"
#include "render/fr_render_visibility.h"
#include "system/fr_system_timing.h"
#include "system/fr_system_settings.h"
#include "render/fr_render_mirrors.h"
#include "nav/fr_nav_dispatch.h"
#include "race/fr_race_ghost.h"
#include "ui/fr_ui_text.h"
#include "render/fr_render_sparks.h"
#include "object/fr_object_factory.h"
#include "object/fr_object_weapons.h"
#include "object/fr_object_pickups.h"
#include "physics/fr_physics_force_fields.h"
#include "render/fr_render_hud.h"
#include "race/fr_race_loop.h"
#include "ui/fr_ui_title_screen.h"
#include "ui/fr_ui_menu.h"
#include "ui/fr_ui_menu_text.h"

// prototypes

void DrawTarget(FrPlayer* player);
void PulseSpeedupModelGourad(OBJECT* obj);
void RenderPickup(PICKUP* pickup);

// globals
extern bool GHO_ShowGhost;

FACING_POLY SunFacingPoly, DragonFireFacingPoly;

// car shadow tables

CAR_SHADOW_TABLE CarShadowTable[] = {
    // rc
    -37,
    37,
    77,
    -70,
    -8,
    32,
    0,
    32,
    64,
    // mite
    -37,
    37,
    81,
    -79,
    -8,
    224,
    0,
    32,
    64,
    // phat
    -52,
    52,
    121,
    -138,
    -8,
    128,
    0,
    32,
    64,
    // col
    -40,
    40,
    85,
    -90,
    -8,
    160,
    0,
    32,
    64,
    // harvester
    -44,
    44,
    94,
    -83,
    -8,
    128,
    64,
    32,
    64,
    // doc
    -39,
    39,
    89,
    -86,
    -8,
    192,
    0,
    32,
    64,
    // volken
    -44,
    44,
    84,
    -97,
    -8,
    192,
    64,
    32,
    64,
    // sprinter
    -35,
    35,
    76,
    -69,
    -8,
    32,
    192,
    32,
    64,
    // dino
    -45,
    45,
    76,
    -92,
    -8,
    96,
    0,
    32,
    64,
    // candy
    -49,
    49,
    118,
    -97,
    -8,
    160,
    64,
    32,
    64,
    // genghis
    -51,
    51,
    107,
    -100,
    -8,
    0,
    64,
    32,
    64,
    // aquasonic
    -41,
    41,
    84,
    -81,
    -8,
    160,
    128,
    32,
    64,
    // mouse
    -64,
    64,
    132,
    -119,
    -8,
    96,
    64,
    32,
    64,
    // evil weasil
    -40,
    40,
    82,
    -73,
    -8,
    64,
    0,
    32,
    64,
    // panga
    -38,
    38,
    94,
    -67,
    -8,
    32,
    128,
    32,
    64,
    // r5
    -34,
    34,
    56,
    -74,
    -8,
    0,
    0,
    32,
    64,
    // loaded chique
    -38,
    38,
    74,
    -72,
    -8,
    192,
    128,
    32,
    64,
    // sgt bertha
    -56,
    56,
    132,
    -108,
    -8,
    64,
    64,
    32,
    64,
    // pest control
    -41,
    41,
    75,
    -85,
    -8,
    96,
    128,
    32,
    64,
    // adeon
    -34,
    34,
    75,
    -59,
    -8,
    224,
    128,
    32,
    64,
    // polepot
    -55,
    55,
    115,
    -110,
    -8,
    32,
    64,
    32,
    64,
    // zipper
    -38,
    38,
    86,
    -77,
    -8,
    0,
    128,
    32,
    64,
    // special 1 - rotor
    -70,
    70,
    72,
    -66,
    -8,
    32,
    192,
    32,
    64,
    // cougar
    -43,
    43,
    92,
    -86,
    -8,
    128,
    128,
    32,
    64,
    // humma
    -37,
    37,
    82,
    -68,
    -8,
    0,
    192,
    32,
    64,
    // toyeca
    -38,
    38,
    70,
    -89,
    -8,
    224,
    64,
    32,
    64,
    // amw
    -42,
    42,
    96,
    -81,
    -8,
    64,
    128,
    32,
    64,
    // panga 2
    -74,
    74,
    85,
    -86,
    -8,
    32,
    192,
    32,
    64,
    // trolley
    -82,
    82,
    198,
    -177,
    -8,
    64,
    128,
    32,
    64,
    // key 1
    -28,
    28,
    47,
    -42,
    -8,
    32,
    192,
    32,
    64,
    // key 2
    -28,
    28,
    41,
    -44,
    -8,
    32,
    192,
    32,
    64,
    // key 3
    -28,
    28,
    44,
    -40,
    -8,
    32,
    192,
    32,
    64,
    // key 4
    -28,
    28,
    44,
    -40,
    -8,
    32,
    192,
    32,
    64,
    // ufo
    -52,
    52,
    52,
    -52,
    -8,
    66,
    194,
    61,
    61,
    // mystery
    -41,
    41,
    84,
    -81,
    -8,
    160,
    128,
    32,
    64,
    // extra
    -0,
    0,
    0,
    -0,
    -8,
    225,
    129,
    30,
    62,
};

// skybox verts

#define SKYBOX_SIZE 1000.0f

FrVector3 SkyboxVerts[] = {
    -SKYBOX_SIZE, -SKYBOX_SIZE, SKYBOX_SIZE,  SKYBOX_SIZE, -SKYBOX_SIZE, SKYBOX_SIZE,
    -SKYBOX_SIZE, SKYBOX_SIZE,  SKYBOX_SIZE,  SKYBOX_SIZE, SKYBOX_SIZE,  SKYBOX_SIZE,
    -SKYBOX_SIZE, -SKYBOX_SIZE, -SKYBOX_SIZE, SKYBOX_SIZE, -SKYBOX_SIZE, -SKYBOX_SIZE,
    -SKYBOX_SIZE, SKYBOX_SIZE,  -SKYBOX_SIZE, SKYBOX_SIZE, SKYBOX_SIZE,  -SKYBOX_SIZE,
};

long SkyboxIndex[6][4] = {
    //  4, 5, 7, 6,     // far
    //  5, 1, 3, 7,     // right
    //  1, 0, 2, 3,     // near
    //  0, 4, 6, 2,     // left
    //  0, 1, 5, 4,     // top
    //  6, 7, 3, 2,     // bottom

    1, 0, 2, 3, // near
    0, 4, 6, 2, // left
    4, 5, 7, 6, // far
    5, 1, 3, 7, // right
    5, 4, 0, 1, // top
    3, 2, 6, 7, // bottom
};

// Motion blur plygons
#define MOTION_BLUR_MAX                                                                                      \
    (AERIAL_NTOTSECTIONS *                                                                                   \
     MAX_NUM_PLAYERS) // Should this really depend on MAX_NUM_PLAYERS (b/c we changed the max players, so is
                      // this line going to be incorrectly affected?)

////////////////////////////////////////
// test a sphere against view frustum //
////////////////////////////////////////

/*long TestBBoxToFrustum(BBOX *bBox, float *z)
{
    VEC pos;
    float l, r, t, b, rad;

    pos.v[X] = HALF * (bBox->XMin + bBox->XMax);
    pos.v[Y] = HALF * (bBox->YMin + bBox->YMax);
    pos.v[Z] = HALF * (bBox->ZMin + bBox->ZMax);
    r = HALF * (bBox->XMax - bBox->XMin);
    t = HALF * (bBox->YMax - bBox->YMin);
    b = HALF * (bBox->ZMax - bBox->ZMin);
    rad = sqrt(r * r + t * t + b * b);

// check if outside

    *z = pos.v[X] * ViewMatrix.m[RZ] + pos.v[Y] * ViewMatrix.m[UZ] + pos.v[Z] * ViewMatrix.m[LZ] +
ViewTrans.v[Z]; if (*z + rad < RenderSettings.NearClip || *z - rad >= RenderSettings.FarClip) return
SPHERE_OUT;

    if ((l = PlaneDist(&CameraPlaneLeft, pos)) >= rad) return SPHERE_OUT;
    if ((r = PlaneDist(&CameraPlaneRight, pos)) >= rad) return SPHERE_OUT;
    if ((b = PlaneDist(&CameraPlaneBottom, pos)) >= rad) return SPHERE_OUT;
    if ((t = PlaneDist(&CameraPlaneTop, pos)) >= rad) return SPHERE_OUT;

// inside, check if needs to be clipped

    if (l > -rad || r > -rad || b > -rad || t > -rad || *z - rad < RenderSettings.NearClip || *z + rad >=
RenderSettings.FarClip) return SPHERE_CLIP; return SPHERE_IN;
}*/

////////////////////////////
// build all car matrices //
////////////////////////////

/////////////////////////////////////////////////////////////////////
//
// BuildCarMatricesNew: Build world matrices + positions for all
// car models
//
/////////////////////////////////////////////////////////////////////

///////////////////
// draw all cars //
///////////////////

/////////////////////////
// draw all ghost cars //
/////////////////////////

// - short circuit all the local lighting and transform and fog tests

// $TODO change rendering order and add more passes for reflections

// $TODO For efficiency, compute all the matrices, then do one big
//  draw call. Currently, the DrawModelGPU call is simply concatenating
//  the matrix and then calling the Effect.

//
// Matrix computing helper for DrawCarGPU
//

const UINT CAR_MATRIX_PALETTE_SIZE = (1 + CAR_NWHEELS * 4 + 1 + AERIAL_NTOTSECTIONS);

//$BEGIN_ADDITION(jedl)
#ifdef SHIPPING
// Shipping version does not need exporter code.
#else
//////////////////////////////////////////////////////////////////////
//
// Get pointers to pretty names for car matrix palette entries
//

#endif
// $END_ADDITION

//////////////////////////////////////////////////////////////////////
//
// Fill in array of matrices for drawing car
//

//////////////
// draw car using the GPU
//////////////

//$END_ADDITION

//////////////
// draw car //
//////////////

////////////////////
// draw ghost car //
////////////////////

/////////////////////
// draw car shadow //
/////////////////////

void DrawAllCarShadows(void) {
    FrVector3 vec, s0, s1, s2, s3;
    FrVector3 p0, p1, p2, p3;
    FrCar* car;
    FrPlayer* player;
    CAR_SHADOW_TABLE* sh;
    long rgb, a;

    // not if shadows off

    if (!RenderSettings.Shadow)
        return;

    // set render states

    if (BlendSubtract) {
        BLEND_ON();
        BLEND_SRC(fr::Zero);
        BLEND_DEST(fr::InverseSourceColor);
    } else {
        BLEND_ALPHA();
        BLEND_SRC(fr::SourceAlpha);
        BLEND_DEST(fr::InverseSourceAlpha);
    }

    ZWRITE_OFF();
    SET_TPAGE(TPAGE_SHADOW);

    // draw all visible car shadows

    for (player = PLR_PlayerHead; player; player = player->next)
        if (player->type != PLAYER_NONE) {
            if (Camera[CameraCount].Object == player->ownedObject &&
                Camera[CameraCount].Type == CAM_ATTACHED &&
                Camera[CameraCount].SubType == CAM_ATTACHED_INCAR) {
                SubVector(&Camera[CameraCount].DestOffset, &Camera[CameraCount].PosOffset, &vec);
                if (vec.v[X] < 4.0f && vec.v[Y] < 4.0f && vec.v[Z] < 4.0f)
                    continue;
            }

            if (GameSettings.Level == LEVEL_FRONTEND && player->car.CarType >= CARID_KEY1 &&
                player->car.CarType <= CARID_KEY3)
                continue;

            car = &player->car;

            if (car->CarType < CARID_BIGVOLT) {
                sh = &CarShadowTable[car->CarType];
            } else {
                sh = &CarShadowTable[CARID_BIGVOLT];
                sh->Back = car->Models->Body[0].Zmin;
                sh->Front = car->Models->Body[0].Zmax;
                sh->Left = car->Models->Body[0].Xmin;
                sh->Right = car->Models->Body[0].Xmax;
            }

            CAR_SHADOW_TABLE ownShadow = *sh;
            sh = &ownShadow;
            TEXINFO savedShadow = TexInfo[TPAGE_SHADOW];
            if (car->Rendered)
                FrApplyCarShadow(car->CarType, sh);
            RenderTP = -2;
            SET_TPAGE(TPAGE_SHADOW);
            if (car->Rendered) {
                SetVector(&s0, sh->Left, sh->Height, sh->Front);
                SetVector(&s1, sh->Right, sh->Height, sh->Front);
                SetVector(&s2, sh->Right, sh->Height, sh->Back);
                SetVector(&s3, sh->Left, sh->Height, sh->Back);

                VecMulScalar(&s0, car->DrawScale);
                VecMulScalar(&s1, car->DrawScale);
                VecMulScalar(&s2, car->DrawScale);
                VecMulScalar(&s3, car->DrawScale);

                RotTransVector(&car->Body->Centre.WMatrix, &car->Body->Centre.Pos, &s0, &p0);
                RotTransVector(&car->Body->Centre.WMatrix, &car->Body->Centre.Pos, &s1, &p1);
                RotTransVector(&car->Body->Centre.WMatrix, &car->Body->Centre.Pos, &s2, &p2);
                RotTransVector(&car->Body->Centre.WMatrix, &car->Body->Centre.Pos, &s3, &p3);

                if (car->RepositionTimer) {
                    if (!car->RepositionHalf) {
                        FTOL((car->RepositionTimer - 1.0f) * 128.0f, a);
                    } else {
                        FTOL((1.0f - car->RepositionTimer) * 128.0f, a);
                    }
                } else {
                    a = 128;
                }

                if (BlendSubtract)
                    rgb = a | a << 8 | a << 16;
                else
                    rgb = a << 24;
                ;

                DrawShadow(&p0, &p1, &p2, &p3, sh->tu / 256.0f, sh->tv / 256.0f, sh->twidth / 256.0f,
                           sh->theight / 256.0f, rgb, -2.0f, 0.0f, -1, TPAGE_SHADOW, NULL);
                TexInfo[TPAGE_SHADOW] = savedShadow;
                RenderTP = -2;

#if FALSE
                if (player == GHO_GhostPlayer)
                    continue;

                if (Keys[DIK_1])
                    sh->Left--;
                if (Keys[DIK_2])
                    sh->Left++;
                if (Keys[DIK_3])
                    sh->Right--;
                if (Keys[DIK_4])
                    sh->Right++;
                if (Keys[DIK_5])
                    sh->Front--;
                if (Keys[DIK_6])
                    sh->Front++;
                if (Keys[DIK_7])
                    sh->Back--;
                if (Keys[DIK_8])
                    sh->Back++;
                if (Keys[DIK_MINUS])
                    sh->Height--;
                if (Keys[DIK_EQUALS])
                    sh->Height++;

                BeginTextState();
                char buf[128];
                sprintf(buf, "%d %d %d %d %d", (long)sh->Left, (long)sh->Right, (long)sh->Front,
                        (long)sh->Back, (long)sh->Height);
                DumpText(128, 128, 12, 16, 0xff00ff, buf);
#endif
            }
        }
}

//
//-----------------------------------------------------------------------------
// Name: FillCarAerialMatrixPalette
// Desc: Set transformations for car aerial by interpolating the
//       control points
// Returns number of matrix palette entries used.
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
// Name: DrawCarAerial2GPU
// Desc: Draws the car's aerial using the GPU.
//-----------------------------------------------------------------------------

//$END_ADDITION

/////////////////////////////////////////////////////////////////////
//
// DrawCarAerial: draw the car's aerial!
//
/////////////////////////////////////////////////////////////////////

/////////////////////////////////////////////////////////////////////
//
// DrawCarBoundingBoxes:
//
/////////////////////////////////////////////////////////////////////

/////////////////////////////////////////////////////////////////////
//
// DrawSkidMarks:
//
/////////////////////////////////////////////////////////////////////

void DrawSkidMarks() {
    int iSkid, j;
    int currentSkid;
    SKIDMARK* skid;
    REAL z;

    // quit?
    if (!WHL_NSkids || !RenderSettings.Skid)
        return;

    // render states
    BLEND_ON();
    BLEND_SRC(fr::Zero);
    BLEND_DEST(fr::InverseSourceColor);

    ZWRITE_OFF();
    SET_TPAGE(TPAGE_SHADOW);

    DrawVertsTEX1[0].tu = 224.0f / 256.0f;
    DrawVertsTEX1[0].tv = 194.0f / 256.0f;

    DrawVertsTEX1[1].tu = 256.0f / 256.0f;
    DrawVertsTEX1[1].tv = 194.0f / 256.0f;

    DrawVertsTEX1[2].tu = 256.0f / 256.0f;
    DrawVertsTEX1[2].tv = 254.0f / 256.0f;

    DrawVertsTEX1[3].tu = 224.0f / 256.0f;
    DrawVertsTEX1[3].tv = 254.0f / 256.0f;

    // draw skidmarks
    currentSkid = WHL_SkidHead;
    for (iSkid = 0; iSkid < WHL_NSkids; iSkid++) {
        // address of next skidmark to draw
        currentSkid--;
        Wrap(currentSkid, 0, SKID_MAX_SKIDS);
        skid = &WHL_SkidMark[currentSkid];

        // basic visibility test
        if (skid->VisiMask & CamVisiMask)
            continue;
        z = skid->Centre.v[X] * ViewMatrix.m[RZ] + skid->Centre.v[Y] * ViewMatrix.m[UZ] +
            skid->Centre.v[Z] * ViewMatrix.m[LZ] + ViewTrans.v[Z];
        if (z + SKID_HALF_LEN < RenderSettings.NearClip || z - SKID_HALF_LEN >= RenderSettings.FarClip)
            continue;

        // Long races retain thousands of marks. Reject quads wholly outside
        // a side plane before projection, colour work and canvas submission.
        // Test every corner, so long/curved marks crossing an edge are retained.
        auto outside = [&](PLANE* plane) {
            for (const auto& corner : skid->Corner)
                if (PlaneDist(plane, &corner) <= .01f) return false;
            return true;
        };
        if (outside(&CameraPlaneLeft) || outside(&CameraPlaneRight) ||
            outside(&CameraPlaneTop) || outside(&CameraPlaneBottom))
            continue;

        // draw skidmark
        for (j = 0; j < 4; j++) {
            RotTransPersVector(&ViewMatrixScaled, &ViewTransScaled, &skid->Corner[j],
                               (REAL*)&DrawVertsTEX1[j]);
            FrAlignDecal(DrawVertsTEX1[j]);
            const float visibility = FrDecalVisibility(1.f / DrawVertsTEX1[j].rhw, RenderSettings.FarClip);
            const unsigned c = skid->RGB[j];
            DrawVertsTEX1[j].color = 0x11000000 | (unsigned(((c >> 16) & 255) * visibility) << 16) |
                                     (unsigned(((c >> 8) & 255) * visibility) << 8) |
                                     unsigned((c & 255) * visibility);
        }
        fr::drawScreen(fr::Primitive::Fan, DrawVertsTEX1, 4);
    }
}

//////////////////////
// draw all objects //
//////////////////////

/////////////////////////////
// default object renderer //
/////////////////////////////

////////////////////////////
// render an object model //
////////////////////////////

///////////////////
// render planet //
///////////////////

void RenderPlanet(OBJECT* obj) {
    FrClearInstanceLighting();
    static const bool cpuLighting = std::getenv("FREEVOLT_CPU_OBJECT_LIGHTS") != nullptr;
    static const bool validateMesh = std::getenv("FREEVOLT_VALIDATE_PROP_MESH") != nullptr;
    REAL z;
    BOUNDING_BOX box;
    long visflag;
    FrVector3* pos = &obj->body.Centre.Pos;
    FrMatrix3* mat = &obj->body.Centre.WMatrix;
    MODEL* model = &LevelModel[obj->DefaultModel].Model;
    PLANET_OBJ* planet = (PLANET_OBJ*)obj->Data;
    // Planet handlers rotate/translate loaded rigid meshes; they do not edit
    // their original vertex or polygon data. Deformations still use fallback.
    short flag = validateMesh ? MODEL_PLAIN : MODEL_IMMUTABLE_MESH;

    // get bounding box

    box.Xmin = pos->v[X] - model->Radius;
    box.Xmax = pos->v[X] + model->Radius;
    box.Ymin = pos->v[Y] - model->Radius;
    box.Ymax = pos->v[Y] + model->Radius;
    box.Zmin = pos->v[Z] - model->Radius;
    box.Zmax = pos->v[Z] + model->Radius;

    // test against visicubes

    if (planet->VisiMask & CamVisiMask)
        return;

    // skip if offscreen

    visflag = TestSphereToFrustum(pos, model->Radius, &z);
    if (visflag == SPHERE_OUT)
        return;
    if (visflag == SPHERE_IN)
        flag |= MODEL_DONOTCLIP;
    if (z - model->Radius < RenderSettings.NearClip)
        flag |= MODEL_NEARCLIP;

    // set visible flag

    obj->renderflag.visible = TRUE;

    // in light?

    if (CheckObjectLight(pos, &box, model->Radius)) {
        flag |= MODEL_LIT;
        if (cpuLighting || !FrPrepareInstanceLighting(obj, mat, pos, flag))
            AddModelLight(model, pos, mat);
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

    CheckModelMeshFx(model, mat, pos, &flag);

    // draw model

    DrawModel(model, mat, pos, flag);
    FrClearInstanceLighting();

    // fog off?

    if (flag & MODEL_FOG)
        FOG_OFF();
}

///////////////////////
// render museum sun //
///////////////////////

void RenderSun(OBJECT* obj) {
    long i, starnum;
    REAL z, fog, zbuf;
    FrMatrix3 mat, mat2;
    FrVector3 vec;
    SUN_OBJ* sun = (SUN_OBJ*)obj->Data;

    // test against visicubes

    if (sun->VisiMask & CamVisiMask)
        return;

    // skip if offscreen

    if (TestSphereToFrustum(&obj->body.Centre.Pos, 6144, &z) == SPHERE_OUT)
        return;

    // yep, draw

    obj->renderflag.visible = TRUE;

    // draw sun

    for (i = 0; i < SUN_OVERLAY_NUM; i++) {
        RotMatrixZ(&mat, sun->Overlay[i].Rot);
        SunFacingPoly.RGB = sun->Overlay[i].rgb;
        DrawFacingPolyRot(&obj->body.Centre.Pos, &mat, &SunFacingPoly, 1, 0);
    }

    // draw stars

    RotMatrixY(&mat2, (float)TIME2MS(CurrentTimer()) / 100000.0f);
    MulMatrix(&ViewMatrixScaled, &mat2, &mat);
    RotTransVector(&ViewMatrixScaled, &ViewTransScaled, &obj->body.Centre.Pos, &vec);

    //
    //    zres = (float)(1 << ZedBufferFormat.dwZBufferBitDepth);
    //    zbuf = (zres - 1.0f) / zres;
    zbuf = 0.99999f; //  This is ugly. Maybe we should use 1.0, and ensure ZCMP is LESSEQUAL
                     //$END_MODIFICATIONS

    starnum = 0;

    for (i = 0; i < SUN_STAR_NUM; i++) {
        z = sun->Star[i].Pos.v[X] * mat.m[RZ] + sun->Star[i].Pos.v[Y] * mat.m[UZ] +
            sun->Star[i].Pos.v[Z] * mat.m[LZ] + vec.v[Z];
        if (z < RenderSettings.NearClip || z >= RenderSettings.FarClip)
            continue;

        sun->Verts[starnum].sx = (sun->Star[i].Pos.v[X] * mat.m[RX] + sun->Star[i].Pos.v[Y] * mat.m[UX] +
                                  sun->Star[i].Pos.v[Z] * mat.m[LX] + vec.v[X]) /
                                     z +
                                 RenderSettings.GeomCentreX;
        sun->Verts[starnum].sy = (sun->Star[i].Pos.v[X] * mat.m[RY] + sun->Star[i].Pos.v[Y] * mat.m[UY] +
                                  sun->Star[i].Pos.v[Z] * mat.m[LY] + vec.v[Y]) /
                                     z +
                                 RenderSettings.GeomCentreY;

        sun->Verts[starnum].rhw = 1.0f;
        sun->Verts[starnum].sz = zbuf;

        sun->Verts[starnum].color = sun->Star[i].rgb;

        fog = (RenderSettings.FarClip - z) * RenderSettings.FogMul;
        if (fog > 255)
            fog = 255;
        else if (fog < 0)
            fog = 0;
        sun->Verts[starnum].specular = FTOL3(fog) << 24;

        starnum++;
    }

    if (starnum > 0) // - sometimes starnum can be zero, so don't call render func in that case (to avoid D3D
                     // assert, and for perf reasons)
    {
        FOG_ON();
        SET_TPAGE(-1);

        (fr::canvasState().alphaTest = FALSE);
        fr::drawScreen(fr::Primitive::Points, sun->Verts, starnum);
        (fr::canvasState().alphaTest = TRUE);

        FOG_OFF();
    }
}

//////////////////
// render plane //
//////////////////

void RenderPlane(OBJECT* obj) {
    bool vis1, vis2;
    PLANE_OBJ* plane = (PLANE_OBJ*)obj->Data;

    // render plane

    if (obj->DefaultModel != -1)
        vis1 = RenderObjectModel(&obj->body.Centre.WMatrix, &obj->body.Centre.Pos,
                                 &LevelModel[obj->DefaultModel].Model, obj->EnvRGB, obj->EnvOffsetX,
                                 obj->EnvOffsetY, obj->EnvScale, obj->renderflag, FALSE);
    else
        vis1 = FALSE;

    // render propellor

    if (plane->PropModel != -1)
        vis2 = RenderObjectModel(&plane->PropMatrix, &plane->PropPos, &LevelModel[plane->PropModel].Model,
                                 obj->EnvRGB, obj->EnvOffsetX, obj->EnvOffsetY, obj->EnvScale,
                                 obj->renderflag, FALSE);
    else
        vis2 = FALSE;

    // set visible flag

    obj->renderflag.visible |= (vis1 || vis2);
}

///////////////////
// render copter //
///////////////////

void RenderCopter(OBJECT* obj) {
    bool vis1, vis2, vis3;
    COPTER_OBJ* copter = (COPTER_OBJ*)obj->Data;

    // render copter

    if (obj->DefaultModel != -1)
        vis1 = RenderObjectModel(&obj->body.Centre.WMatrix, &obj->body.Centre.Pos,
                                 &LevelModel[obj->DefaultModel].Model, obj->EnvRGB, obj->EnvOffsetX,
                                 obj->EnvOffsetY, obj->EnvScale, obj->renderflag, FALSE);
    else
        vis1 = FALSE;

    // render blade1

    if (copter->BladeModel1 != -1)
        vis2 = RenderObjectModel(&copter->BladeMatrix1, &copter->BladePos1,
                                 &LevelModel[copter->BladeModel1].Model, obj->EnvRGB, obj->EnvOffsetX,
                                 obj->EnvOffsetY, obj->EnvScale, obj->renderflag, FALSE);
    else
        vis2 = FALSE;

    // render blade2

    if (copter->BladeModel2 != -1)
        vis3 = RenderObjectModel(&copter->BladeMatrix2, &copter->BladePos2,
                                 &LevelModel[copter->BladeModel2].Model, obj->EnvRGB, obj->EnvOffsetX,
                                 obj->EnvOffsetY, obj->EnvScale, obj->renderflag, FALSE);
    else
        vis3 = FALSE;

    // set visible flag

    obj->renderflag.visible |= (vis1 || vis2 || vis3);

    // draw bounding box

    // DrawBoundingBox(copter->FlyBox.XMin, copter->FlyBox.XMax, copter->FlyBox.YMin, copter->FlyBox.YMax,
    // copter->FlyBox.ZMin, copter->FlyBox.ZMax, 0xff0000, 0x00ff00, 0x0000ff, 0x00ffff, 0xff00ff, 0xffff00);
}

///////////////////
// render dragon //
///////////////////

void RenderDragon(OBJECT* obj) {
    bool vis1, vis2;
    long i;
    DRAGON_OBJ* dragon = (DRAGON_OBJ*)obj->Data;

    // render body

    if (dragon->BodyModel != -1)
        vis1 = RenderObjectModel(&obj->body.Centre.WMatrix, &obj->body.Centre.Pos,
                                 &LevelModel[dragon->BodyModel].Model, obj->EnvRGB, obj->EnvOffsetX,
                                 obj->EnvOffsetY, obj->EnvScale, obj->renderflag, FALSE);
    else
        vis1 = FALSE;

    // render head

    if (dragon->HeadModel != -1)
        vis2 = RenderObjectModel(&obj->body.Centre.WMatrix, &obj->body.Centre.Pos,
                                 &LevelModel[dragon->HeadModel].Model, obj->EnvRGB, obj->EnvOffsetX,
                                 obj->EnvOffsetY, obj->EnvScale, obj->renderflag, FALSE);
    else
        vis2 = FALSE;

    // set visible flag

    obj->renderflag.visible |= (vis1 || vis2);

    // draw fire

    for (i = 0; i < DRAGON_FIRE_NUM; i++)
        if (dragon->Fire[i].Time) {
            DragonFireFacingPoly.Xsize = dragon->Fire[i].Size;
            DragonFireFacingPoly.Ysize = dragon->Fire[i].Size;
            DragonFireFacingPoly.RGB = dragon->Fire[i].rgb;
            DrawFacingPolyRot(&dragon->Fire[i].Pos, &dragon->Fire[i].Matrix, &DragonFireFacingPoly, 1, 0);
        }
}

/////////////////////////////////////////////////////////////////////
//
// DrawGridCollPolys:
//
/////////////////////////////////////////////////////////////////////

/////////////////////////////////////////////////////////////////////
//
// RenderTrolley
//
/////////////////////////////////////////////////////////////////////

void RenderTrolley(OBJECT* obj) {
    BuildCarMatricesNew(&obj->player->car);
    DrawCar(obj->player);
}

//////////////////
// render train //
//////////////////

void RenderTrain(OBJECT* obj) {
    TRAIN_OBJ* train = (TRAIN_OBJ*)obj->Data;
    FrMatrix3 mat1, mat2;
    const bool fading=train->RouteLength>0 &&
        (train->RouteProgress<fr_train::runOut-fr_train::fadeStart+500.f || train->RouteProgress>train->RouteLength+fr_train::fadeStart-500.f);
    FrTrainFadeScope fade(&train->RouteStart,&obj->body.Centre.WMatrix.mv[L],fading ? train->RouteLength : 0);

    const auto savedFlags=obj->renderflag;
    auto drawTrain=[&](bool depthOnly) {
    // render train
    obj->renderflag.envmap = !depthOnly;

    if (obj->DefaultModel != -1)
        obj->renderflag.visible |= RenderObjectModel(
            &obj->body.Centre.WMatrix, &obj->body.Centre.Pos, &LevelModel[obj->DefaultModel].Model,
            obj->EnvRGB, obj->EnvOffsetX, obj->EnvOffsetY, obj->EnvScale, obj->renderflag, FALSE);

    // render wheels

    obj->renderflag.envmap = FALSE;

    if (train->FrontWheel) {
        RotMatrixX(&mat1, train->TimeFront);
        MulMatrix(&obj->body.Centre.WMatrix, &mat1, &mat2);

        RenderObjectModel(&mat2, &train->WheelPos[2], &LevelModel[train->FrontWheel].Model, obj->EnvRGB,
                          obj->EnvOffsetX, obj->EnvOffsetY, obj->EnvScale, obj->renderflag, FALSE);
        RenderObjectModel(&mat2, &train->WheelPos[3], &LevelModel[train->FrontWheel].Model, obj->EnvRGB,
                          obj->EnvOffsetX, obj->EnvOffsetY, obj->EnvScale, obj->renderflag, FALSE);
    }

    if (train->BackWheel) {
        RotMatrixX(&mat1, train->TimeBack);
        MulMatrix(&obj->body.Centre.WMatrix, &mat1, &mat2);

        RenderObjectModel(&mat2, &train->WheelPos[0], &LevelModel[train->BackWheel].Model, obj->EnvRGB,
                          obj->EnvOffsetX, obj->EnvOffsetY, obj->EnvScale, obj->renderflag, FALSE);
        RenderObjectModel(&mat2, &train->WheelPos[1], &LevelModel[train->BackWheel].Model, obj->EnvRGB,
                          obj->EnvOffsetX, obj->EnvOffsetY, obj->EnvScale, obj->renderflag, FALSE);
    }

    obj->renderflag.envmap = TRUE;
    };
    // Resolve visibility for the entire assembly before blending any part.
    // Otherwise the far-side wheels show through the fading body/near wheels.
    if(fading) {
        fade.depthOnly(true); drawTrain(true); fade.depthOnly(false);
    }
    drawTrain(false);
    obj->renderflag.envmap=savedFlags.envmap;

}

/////////////////////////
// render strobe light //
/////////////////////////

void RenderStrobe(OBJECT* obj) {
    FACING_POLY poly;
    STROBE_OBJ* strobe = (STROBE_OBJ*)obj->Data;
    FrMatrix3 mat;
    REAL ang;

    // render model

    RenderObject(obj);

    // draw glow?

    if (strobe->Glow && obj->Light && obj->renderflag.visible) {
        FOG_ON();

        poly.Xsize = poly.Ysize = strobe->Glow * 64.0f + 16.0f;
        poly.U = 128.0f / 256.0f;
        poly.V = 0.0f / 256.0f;
        poly.Usize = poly.Vsize = 64.0f / 256.0f;
        poly.Tpage = TPAGE_FX1;
        poly.RGB = obj->Light->r << 16 | obj->Light->g << 8 | obj->Light->b;

        DrawFacingPoly(&strobe->LightPos, &poly, 1, -256);

        poly.U = 192.0f / 256.0f;
        poly.V = 64.0f / 256.0f;

        //      ang = -(float)atan(ViewMatrix.m[LZ] / ViewMatrix.m[LX]) / PI;
        ang = TIME2MS(CurrentTimer()) / 5000.0f;

        RotMatrixZ(&mat, ang);
        DrawFacingPolyRot(&strobe->LightPos, &mat, &poly, 1, -256);

        RotMatrixZ(&mat, ang * 2.0f);
        DrawFacingPolyRot(&strobe->LightPos, &mat, &poly, 1, -256);

        FOG_OFF();
    }
}

///////////////////
// render pickup //
///////////////////

////////////////////////
// render star pickup //
////////////////////////

void RenderStar(OBJECT* obj) {
    FrUnmirrorModelScope unmirror(&obj->body.Centre.WMatrix, &obj->body.Centre.Pos);
    long i, alpha;
    MODEL* model = &LevelModel[obj->DefaultModel].Model;
    STAR_OBJ* star = (STAR_OBJ*)obj->Data;
    auto matrix = obj->body.Centre.WMatrix;
    auto position = obj->body.Centre.Pos;
    auto envRGB = obj->EnvRGB;
    long mode = star->Mode;
    float timer = star->Timer;
    if (FrSplitStuntActive()) {
        float velocity[3]{};
        const float age = FrSplitStuntStarAge(PLR_LocalPlayer, star->ID, velocity);
        if (age >= 1.f) return;
        if (age >= 0.f) {
            mode = 1; timer = age;
            RotMatrixY(&matrix, TIME2MS(CurrentTimer()) / -3000.0f);
            for (int axis = 0; axis < 3; ++axis) {
                VecMulScalar(&matrix.mv[axis], 1.f + age * 2.f);
                position.v[axis] += velocity[axis] * age;
            }
            const long col = long(255.f * (1.f - age));
            envRGB = col >> 1 | col << 8 | col << 16;
        }
    }

    // act on mode

    switch (mode) {

            // waiting to be picked up

        case 0:

            // draw model

            if (model->PolyPtr->Type & POLY_SEMITRANS) {
                for (i = 0; i < model->PolyNum; i++) {
                    model->PolyPtr[i].Type &= ~POLY_SEMITRANS;
                }
            }

            if (obj->DefaultModel != -1)
                obj->renderflag.visible |= RenderObjectModel(
                    &matrix, &position, &LevelModel[obj->DefaultModel].Model,
                    envRGB, obj->EnvOffsetX, obj->EnvOffsetY, obj->EnvScale, obj->renderflag, TRUE);

            break;

            // disappearing

        case 1:

            // set alpha

            FTOL(-timer * 255.0f + 255.0f, alpha);

            for (i = 0; i < model->PolyNum; i++) {
                model->PolyPtr[i].Type |= POLY_SEMITRANS;
                model->PolyRGB[i].rgb[0].a = (unsigned char)alpha;
                model->PolyRGB[i].rgb[1].a = (unsigned char)alpha;
                model->PolyRGB[i].rgb[2].a = (unsigned char)alpha;
                model->PolyRGB[i].rgb[3].a = (unsigned char)alpha;
            }

            // draw model

            if (obj->DefaultModel != -1)
                obj->renderflag.visible |= RenderObjectModel(
                    &matrix, &position, &LevelModel[obj->DefaultModel].Model,
                    envRGB, obj->EnvOffsetX, obj->EnvOffsetY, obj->EnvScale, obj->renderflag, TRUE);

            break;
    }
}

////////////////
// render fox //
////////////////

void RenderFox(OBJECT* obj) {
    FOX_OBJ* fox = (FOX_OBJ*)obj->Data;
    FrCar* car = &obj->player->car;
    FrVector3 dir1, dir2;

    // draw model

    obj->renderflag.visible |=
        RenderObjectModel(&car->Body->Centre.WMatrix, &car->BodyWorldPos, &fox->Model, obj->EnvRGB,
                          obj->EnvOffsetX, obj->EnvOffsetY, obj->EnvScale, obj->renderflag, FALSE);

    // draw jump spark?

    if (fox->JumpFlag) {
        dir2.v[0] = Real(0);
        dir2.v[1] = Real(-50);
        dir2.v[2] = Real(0);

        dir1.v[0] = Real(0);
        dir1.v[1] = Real(-50);
        dir1.v[2] = Real(0);

        DrawJumpSpark(&fox->JumpVec1, &fox->JumpVec2, &dir1, &dir2, 1);
    }
}

///////////////////////////
// render dissolve model //
///////////////////////////

void RenderDissolveModel(OBJECT* obj) {
    DISSOLVE_OBJ* dissolve = (DISSOLVE_OBJ*)obj->Data;

    // render model

    obj->renderflag.visible |= RenderObjectModel(&obj->body.Centre.WMatrix, &obj->body.Centre.Pos,
                                                 &dissolve->Model, dissolve->EnvRGB, obj->EnvOffsetX,
                                                 obj->EnvOffsetY, obj->EnvScale, obj->renderflag, FALSE);
}

/////////////////////////////////////////////////////////////////////
// RenderLaser:
/////////////////////////////////////////////////////////////////////

void RenderLaser(OBJECT* obj) {
    int ii, nBits;
    long col, size, visflag;
    REAL delta, bitLen, dRLen, ang, dx, dy, dt, dLen, widMod, z;
    FrVector3 sPos, ePos, dR;
    FrMatrix3 mat;
    FACING_POLY poly;
    VERTEX_TEX1* vert;
    LASER_OBJ* laser = (LASER_OBJ*)obj->Data;

    // Check against visi-boxes
    if (CamVisiMask & laser->VisiMask) {
        return;
    }

    // Check against view frustum
    visflag = TestSphereToFrustum(&obj->body.Centre.Pos, obj->body.CollSkin.Radius, &z);
    if (visflag == SPHERE_OUT) {
        return;
    }

    // Laser is visible
    obj->renderflag.visible = TRUE;

    // Calculate the number of sections to split the laser into
    VecEqScalarVec(&dR, laser->Dist, &laser->Delta);
    dRLen = VecLen(&dR);
    if (dRLen > SMALL_REAL) {
        VecDivScalar(&dR, dRLen);
        nBits = 1 + (int)(dRLen / 100.0f);
        bitLen = dRLen / (REAL)nBits;
    } else {
        return;
    }

    // Calculate the end shifts
    RotTransPersVector(&ViewMatrixScaled, &ViewTransScaled, &obj->body.Centre.Pos, (REAL*)&DrawVertsTEX1[0]);
    RotTransPersVector(&ViewMatrixScaled, &ViewTransScaled, &laser->Dest, (REAL*)&DrawVertsTEX1[1]);
    dx = DrawVertsTEX1[1].sx - DrawVertsTEX1[0].sx;
    dy = DrawVertsTEX1[1].sy - DrawVertsTEX1[0].sy;
    dLen = (REAL)sqrt(dx * dx + dy * dy);
    dt = dx;
    dx = dy / dLen;
    dy = -dt / dLen;

    // Draw each bit
    CopyVec(&obj->body.Centre.Pos, &sPos);
    size = ((TIME2MS(TimerCurrent) + laser->Phase) % 100l);
    widMod = (REAL)size * laser->RandWidth / 100.0f;
    for (ii = 0; ii < nBits; ii++) {

        VecPlusScalarVec(&sPos, bitLen, &dR, &ePos);

        // Generate the polys
        if (!SEMI_POLY_FREE())
            return;
        SEMI_POLY_SETUP(vert, FALSE, 4, TPAGE_FX1, TRUE, TRUE);

        vert[3].tu = 225.0f / 256.0f;
        vert[3].tv = 33.0f / 256.0f;

        vert[0].tu = 239.0f / 256.0f;
        vert[0].tv = 33.0f / 256.0f;

        vert[1].tu = 239.0f / 256.0f;
        vert[1].tv = 47.0f / 256.0f;

        vert[2].tu = 225.0f / 256.0f;
        vert[2].tv = 47.0f / 256.0f;

        // Transform src and dest into view coords
        RotTransPersVector(&ViewMatrixScaled, &ViewTransScaled, &sPos, (REAL*)&vert[0]);
        RotTransPersVector(&ViewMatrixScaled, &ViewTransScaled, &ePos, (REAL*)&vert[2]);

        delta = vert[0].rhw;
        vert[1].sx = vert[0].sx + dx * (laser->Width + widMod) * delta * RenderSettings.MatScaleX;
        vert[1].sy = vert[0].sy + dy * (laser->Width + widMod) * delta * RenderSettings.MatScaleY;
        vert[1].sz = vert[0].sz;
        vert[1].rhw = vert[0].rhw;
        vert[0].sx -= dx * (laser->Width + widMod) * delta * RenderSettings.MatScaleX;
        vert[0].sy -= dy * (laser->Width + widMod) * delta * RenderSettings.MatScaleY;

        delta = vert[2].rhw;
        vert[3].sx = vert[2].sx - dx * (laser->Width + widMod) * delta * RenderSettings.MatScaleX;
        vert[3].sy = vert[2].sy - dy * (laser->Width + widMod) * delta * RenderSettings.MatScaleY;
        vert[3].sz = vert[2].sz;
        vert[3].rhw = vert[2].rhw;
        vert[2].sx += dx * (laser->Width + widMod) * delta * RenderSettings.MatScaleX;
        vert[2].sy += dy * (laser->Width + widMod) * delta * RenderSettings.MatScaleY;

        vert[0].color = 0x888888;
        vert[1].color = 0x888888;
        vert[2].color = 0x888888;
        vert[3].color = 0x888888;

        VecPlusEqScalarVec(&sPos, bitLen, &dR);
    }

    FOG_ON();
    col = 0xff3333;
    poly.Usize = poly.Vsize = 64.0f / 256.0f;
    poly.Tpage = TPAGE_FX1;
    poly.RGB = (col >> 1) | (col << 8) | (col << 16);
    poly.U = 192.0f / 256.0f;
    poly.V = 64.0f / 256.0f;

    ang = TIME2MS(TimerCurrent) / 10000.0f;
    size = (long)((TIME2MS(TimerCurrent) % 100l) - 50l);
    poly.Xsize = poly.Ysize = (2 * laser->Width) + (size / 5);
    RotMatrixZ(&mat, ang);
    DrawFacingPolyRotMirror(&sPos, &mat, &poly, 1, -16);

    ang = TIME2MS(TimerCurrent) / 5000.0f;
    size = (long)((TIME2MS(TimerCurrent) % 200l) - 100l);
    poly.Xsize = poly.Ysize = (2 * laser->Width) + (size / 10);
    RotMatrixZ(&mat, ang);
    DrawFacingPolyRotMirror(&sPos, &mat, &poly, 1, -16);

    FOG_OFF();

    // draw the polys
    // DrawModel(&PLR_LocalPlayer->car.Models->Wheel[0][0], &Identity, &sPos, MODEL_PLAIN);
}

/////////////////////////////////////////////////////////////////////
//
// DrawTarget:
//
/////////////////////////////////////////////////////////////////////

void DrawTarget(FrPlayer* player) {
    long col;
    REAL scale;
    FrMatrix3 mat;
    FACING_POLY poly;

    FOG_ON();

    scale = player->PickupTargetTime / TARGET_ANIM_TIME;
    if (scale < ONE) {
        col = 0xff & ((long)(255.0f * scale));
    } else {
        col = 0xff;
    }

    if (player == PLR_LocalPlayer) {
        poly.RGB = col << 8;
    } else {
        poly.RGB = col << 16;
    }
    /*if (player->PickupTarget == PLR_LocalPlayer->ownobj) {
        poly.RGB = col << 16;//0xff0000;
    } else {
        poly.RGB = col << 8;//col << 16 | col << 8 | col;//0xaaffaa;
    }*/
    poly.Usize = poly.Vsize = 32.0f / 256.0f;
    poly.Tpage = TPAGE_FX1;
    poly.U = 32.0f / 256.0f;
    poly.V = 224.0f / 256.0f;

    if (player->PickupTargetTime < TARGET_ANIM_TIME) {
        if (fmod(player->PickupTargetTime * TARGET_BLINKMUL, Real(2)) < ONE) {
            poly.Xsize = poly.Ysize = TARGET_SIZE * (Real(3) - 2 * scale);
            RotMatrixZ(&mat, scale);
            DrawFacingPolyRot(&player->PickupTarget->player->car.Body->Centre.Pos, &mat, &poly, 1, -256);
        }
    } else {
        poly.Xsize = poly.Ysize = TARGET_SIZE;
        RotMatrixZ(&mat, 0.25f * scale);
        DrawFacingPolyRot(&player->PickupTarget->player->car.Body->Centre.Pos, &mat, &poly, 1, -256);
    }

    FOG_OFF();
}

///////////////////
// render splash //
///////////////////

void RenderSplash(OBJECT* obj) {
    long i, frame, rgb;
    REAL tu, tv;
    SPLASH_OBJ* splash = (SPLASH_OBJ*)obj->Data;
    SPLASH_POLY* spoly;
    VERTEX_TEX1* vert;

    // loop thru all polys

    spoly = splash->Poly;
    for (i = 0; i < SPLASH_POLY_NUM; i++, spoly++)
        if (spoly->Frame < 16.0f) {

            // setup tex + rgb

            FTOL(spoly->Frame, frame);

            tu = frame * 16.0f + 1.0f;
            tv = 1.0f;

            FTOL((16.0f - spoly->Frame) * 8.0f, rgb);
            rgb |= rgb << 8 | rgb << 16;
            FACING_POLY poly = {};
            poly.Tpage = TPAGE_FX3;
            poly.U = tu / 256;
            poly.V = tv / 256;
            poly.Usize = 14.0f / 256;
            poly.Vsize = 30.0f / 256;
            poly.RGB = rgb;
            extern void FrDrawClippedEffectQuad(const FrVector3*, FrMatrix3*, FrVector3*, FACING_POLY*, long,
                                                float, long);
            FrDrawClippedEffectQuad(spoly->Pos, &ViewMatrixScaled, &ViewTransScaled, &poly, 1, 0, FALSE);
        }
}

/////////////////////////////////////////////////////////////////////
//
// RenderSpeedup
//
/////////////////////////////////////////////////////////////////////
void RenderSpeedup(OBJECT* obj) {
    FrVector3 sPos, ePos, pPos, vel, dR;
    FrPlayer* player;
    bool playerNear = FALSE;

    SPEEDUP_OBJ* speedup = (SPEEDUP_OBJ*)obj->Data;

    PulseSpeedupModelGourad(obj);

    RenderObjectModel(&obj->body.Centre.WMatrix, &speedup->PostPos[0], &LevelModel[obj->DefaultModel].Model,
                      obj->EnvRGB, obj->EnvOffsetX, obj->EnvOffsetY, obj->EnvScale, obj->renderflag, FALSE);
    RenderObjectModel(&obj->body.Centre.WMatrix, &speedup->PostPos[1], &LevelModel[obj->DefaultModel].Model,
                      obj->EnvRGB, obj->EnvOffsetX, obj->EnvOffsetY, obj->EnvScale, obj->renderflag, FALSE);

    if ((TimerCurrent % 1000ul) < 500) {
        speedup->HeightMod[0] += TimeStep * (frand(70) + 70.0f);
        speedup->HeightMod[1] += TimeStep * (frand(70) + 70.0f);
    } else {
        speedup->HeightMod[0] -= TimeStep * (frand(70) + 70.0f);
        speedup->HeightMod[1] -= TimeStep * (frand(70) + 70.0f);
    }
    if (speedup->HeightMod[0] > SPEEDUP_GEN_HEIGHT)
        speedup->HeightMod[0] = frand(2 * SPEEDUP_GEN_HEIGHT) - SPEEDUP_GEN_HEIGHT;
    if (speedup->HeightMod[0] < -SPEEDUP_GEN_HEIGHT)
        speedup->HeightMod[0] = frand(2 * SPEEDUP_GEN_HEIGHT) - SPEEDUP_GEN_HEIGHT;
    if (speedup->HeightMod[1] > SPEEDUP_GEN_HEIGHT)
        speedup->HeightMod[1] = frand(2 * SPEEDUP_GEN_HEIGHT) - SPEEDUP_GEN_HEIGHT;
    if (speedup->HeightMod[1] < -SPEEDUP_GEN_HEIGHT)
        speedup->HeightMod[1] = frand(2 * SPEEDUP_GEN_HEIGHT) - SPEEDUP_GEN_HEIGHT;

    ScalarVecPlusScalarVec(SPEEDUP_GEN_WIDTH, &obj->body.Centre.WMatrix.mv[R],
                           -speedup->Height + speedup->HeightMod[0], &obj->body.Centre.WMatrix.mv[U], &sPos);
    VecPlusEqVec(&sPos, &speedup->PostPos[0]);
    ScalarVecPlusScalarVec(-SPEEDUP_GEN_WIDTH, &obj->body.Centre.WMatrix.mv[R],
                           -speedup->Height + speedup->HeightMod[1], &obj->body.Centre.WMatrix.mv[U], &ePos);
    VecPlusEqVec(&ePos, &speedup->PostPos[1]);

    // Find the players near to the speedup and electrocute them
    for (player = PLR_PlayerHead; player != NULL; player = player->next) {

        CopyVec(&player->car.Aerial.Section[AERIAL_LASTSECTION].Pos, &pPos);
        VecMinusVec(&sPos, &pPos, &dR);
        if (VecDotVec(&dR, &dR) > 4 * speedup->Width * speedup->Width)
            continue;
        VecMinusVec(&ePos, &pPos, &dR);
        if (VecDotVec(&dR, &dR) > 4 * speedup->Width * speedup->Width)
            continue;

        playerNear = TRUE;
        DrawJumpSpark2(&sPos, &pPos);
        DrawJumpSpark2(&ePos, &pPos);
        DrawJumpSpark2(&player->car.Aerial.Section[2].Pos, &player->car.Aerial.Section[1].Pos);
        DrawJumpSpark2(&player->car.Aerial.Section[1].Pos, &player->car.Aerial.Section[0].Pos);
    }

    if (!playerNear) {
        DrawJumpSpark2(&sPos, &ePos);
    }

    if (TimeStep > 0) {
        VecEqScalarVec(&vel, 300, &obj->body.Centre.WMatrix.mv[R]);
        CreateSpark(SPARK_ELECTRIC, &sPos, &vel, 200, 0);
        NegateVec(&vel);
        CreateSpark(SPARK_ELECTRIC, &ePos, &vel, 200, 0);
    }
}

void PulseSpeedupModelGourad(OBJECT* obj) {
    long iPoly;
    unsigned long baseRGB, col;
    SPEEDUP_OBJ* speedup = (SPEEDUP_OBJ*)obj->Data;
    MODEL* model;
    long nPolys;

    if (obj->DefaultModel == -1)
        return;
    model = &LevelModel[obj->DefaultModel].Model;
    nPolys = model->PolyNum;

    /*if (speedup->Speed == speedup->HiSpeed) {
        baseRGB = 0x003300;
    } else {
        baseRGB = 0x330000;
    }*/
    col = (long)(125.0f * (speedup->Speed - speedup->LoSpeed) / (speedup->HiSpeed - speedup->LoSpeed));
    col &= 0xff;
    baseRGB = (196 - col) << 16 | (64 + col) << 8;

    // Modify model gourad according to y height and timer
    for (iPoly = 0; iPoly < nPolys; iPoly++) {
        *(long*)&model->PolyRGB[iPoly].rgb[0] = baseRGB;
        *(long*)&model->PolyRGB[iPoly].rgb[1] = baseRGB;
        *(long*)&model->PolyRGB[iPoly].rgb[2] = baseRGB;
        *(long*)&model->PolyRGB[iPoly].rgb[3] = baseRGB;
    }
}

///////////////////
// render clouds //
///////////////////

void RenderClouds(OBJECT* obj) {
    extern void FrRenderClouds(OBJECT*);
    FrRenderClouds(obj);
}

//////////////////////
// render sprinkler //
//////////////////////

void RenderSprinkler(OBJECT* obj) {
    bool vis1, vis2;
    SPRINKLER_OBJ* sprinkler = (SPRINKLER_OBJ*)obj->Data;

    // render base

    if (sprinkler->BaseModel != -1)
        vis1 = RenderObjectModel(&obj->body.Centre.WMatrix, &obj->body.Centre.Pos,
                                 &LevelModel[sprinkler->BaseModel].Model, obj->EnvRGB, obj->EnvOffsetX,
                                 obj->EnvOffsetY, obj->EnvScale, obj->renderflag, FALSE);
    else
        vis1 = FALSE;

    // render head

    if (sprinkler->HeadModel != -1)
        vis2 = RenderObjectModel(&sprinkler->HeadMat, &sprinkler->HeadPos,
                                 &LevelModel[sprinkler->HeadModel].Model, obj->EnvRGB, obj->EnvOffsetX,
                                 obj->EnvOffsetY, obj->EnvScale, obj->renderflag, FALSE);
    else
        vis2 = FALSE;

    // set visible flag

    obj->renderflag.visible |= (vis1 || vis2);
}

////////////////////////////////////////////////////////////////
//
// Render Clock
//
////////////////////////////////////////////////////////////////

////////////////////////////////////////////////////////////////
//
// Draw Small Screen
//
////////////////////////////////////////////////////////////////

////////////////////////////////////////////////////////////////
//
// Draw Cup
//
////////////////////////////////////////////////////////////////

////////////////////////////////////////////////////////////////
//
// Draw Demo message
//
////////////////////////////////////////////////////////////////

////////////////////////////////////////////////////////////////
//
// Draw Replay message
//
////////////////////////////////////////////////////////////////

////////////////////
// render lantern //
////////////////////

void RenderLantern(OBJECT* obj) {
    long b;
    FACING_POLY poly;
    FrVector3 pos;
    MODEL_RGB* mrgb = (MODEL_RGB*)&poly.RGB;
    LANTERN_OBJ* lantern = (LANTERN_OBJ*)obj->Data;

    // render lantern

    RenderObject(obj);

    // render glow

    poly.Tpage = TPAGE_FX1;
    poly.U = 129.0f / 256.0f;
    poly.V = 1.0f / 256.0f;
    poly.Usize = 62.0f / 256.0f;
    poly.Vsize = 62.0f / 256.0f;
    poly.Xsize = poly.Ysize = 64.0f;

    FTOL(lantern->Brightness * 255.0f, b);
    mrgb->r = (unsigned char)b;
    mrgb->g = (unsigned char)(b * 82 / 100);
    mrgb->b = (unsigned char)(b * 48 / 100);

    pos = obj->body.Centre.Pos;
    pos.v[Y] -= 40.0f;

    DrawFacingPoly(&pos, &poly, 1, -64.0f);
    DrawFacingPoly(&pos, &poly, 1, -64.0f);
}

///////////////////
// render skybox //
///////////////////

void RenderSkybox(void) {
    extern void FrRenderSkybox();
    FrRenderSkybox();
}

///////////////////
// render slider //
///////////////////

void RenderSlider(OBJECT* obj) {
    FrVector3 vec;
    REAL dist;

    // save pos

    CopyVec(&obj->body.Centre.Pos, &vec);

    // offset

    dist = Camera[CameraCount].WPos.v[X] - obj->body.Centre.Pos.v[X];
    obj->body.Centre.Pos.v[X] -= dist * 0.004f;

    // render

    RenderObject(obj);

    // restore pos

    CopyVec(&vec, &obj->body.Centre.Pos);
}

/////////////////
// render rain //
/////////////////

void RenderRain(OBJECT* obj) {
    long i, j;
    RAIN_OBJ* rain = (RAIN_OBJ*)obj->Data;
    RAINDROP* raindrop = rain->Drop;
    VERTEX_TEX0* vert;
    FrVector3 pos;
    REAL scrmin, scrmax, z;
    FACING_POLY fp;

    // only on main cam

    if (&Camera[CameraCount] != CAM_MainCamera)
        return;

    // get lens + scr max

    scrmin = -RAIN_YTOL;
    scrmax = (REAL)ScreenYsize + RAIN_YTOL;

    // setup facing poly for splash

    fp.Tpage = TPAGE_FX1;
    fp.Xsize = 8.0f;
    fp.Ysize = 8.0f;
    fp.Usize = 16.0f / 256.0f;
    fp.Vsize = 16.0f / 256.0f;
    fp.RGB = 0x808080;

    // render each drop

    raindrop = rain->Drop + (FrSplitInput.racing ? FrSplitPlayerIndex(PLR_LocalPlayer) * RAINDROP_NUM : 0);
    vert = rain->Vert;

    for (i = 0; i < RAINDROP_NUM; i++, raindrop++) {
        if (raindrop->Mode == RAINDROP_FALL) {
            VecPlusScalarVec(&raindrop->Pos, -0.05f, &raindrop->Velocity, &pos);

            RotTransPersVectorZleave(&ViewMatrixScaled, &ViewTransScaled, &pos, &vert[0].sx);
            RotTransPersVectorZleave(&ViewMatrixScaled, &ViewTransScaled, &raindrop->Pos, &vert[1].sx);

            z = 1.0f / vert[1].rhw;
            if ((z < RAIN_ZMIN || z > RAIN_ZMAX) ||
                (z > 0.0f && (vert[1].sy < scrmin || vert[1].sy > scrmax))) {
                raindrop->Mode = RAINDROP_SLEEP;
                raindrop->Timer = 0.0f;
            }

            vert += 2;
        }

        else if (raindrop->Mode == RAINDROP_SPLASH) {
            j = (long)((0.25f - raindrop->Timer) * 16.0f);
            fp.U = (144.0f + (float)(j * 16)) / 256.0f;
            fp.V = 240.0f / 256.0f;
            DrawFacingPoly(&raindrop->Pos, &fp, 1, -16.0f);
        }
    }

    // draw

    FlushPolyBuckets();

    SET_TPAGE(-1);

    BLEND_ALPHA();
    BLEND_SRC(fr::SourceAlpha);
    BLEND_DEST(fr::InverseSourceAlpha);

    (fr::canvasState().alphaTest = FALSE);

    if ((long)(vert - rain->Vert) > 0)
        fr::drawScreen(fr::Primitive::Lines, rain->Vert, (long)(vert - rain->Vert));

    (fr::canvasState().alphaTest = TRUE);

    BLEND_OFF();
}

//////////////////////
// render lightning //
//////////////////////

void RenderLightning(OBJECT* obj) {}

///////////////////////
// render ship light //
///////////////////////

void RenderShipLight(OBJECT* obj) {
    FrVector3 pos;
    FACING_POLY poly;

    // render light

    RenderObject(obj);

    // render glow

    poly.Tpage = TPAGE_FX1;
    poly.U = 129.0f / 256.0f;
    poly.V = 1.0f / 256.0f;
    poly.Usize = 62.0f / 256.0f;
    poly.Vsize = 62.0f / 256.0f;
    poly.Xsize = poly.Ysize = 64.0f;
    poly.RGB = 0xffd17a;

    VecPlusScalarVec(&obj->body.Centre.Pos, 80.0f, &FLD_GravityVector, &pos);

    DrawFacingPoly(&pos, &poly, 1, -64.0f);
}

/////////////////////
// render waterbox //
/////////////////////

void RenderWaterBox(OBJECT* obj) {
    WATERBOX_OBJ* wb = (WATERBOX_OBJ*)obj->Data;
    CAMERA* cam = &Camera[CameraCount];

    // is current camera inside box?

    if (cam->WPos.v[X] < wb->Box.Xmin || cam->WPos.v[X] > wb->Box.Xmax || cam->WPos.v[Y] < wb->Box.Ymin ||
        cam->WPos.v[Y] > wb->Box.Ymax || cam->WPos.v[Z] < wb->Box.Zmin || cam->WPos.v[Z] > wb->Box.Zmax)
        return;

    // yep, set underwater flag

    cam->UnderWater = TRUE;
}

////////////////////////////////////
// render under water camera poly //
////////////////////////////////////

/////////////////////////
// render ripple model //
/////////////////////////

void RenderRipple(OBJECT* obj) {
    RIPPLE_OBJ* ripple = (RIPPLE_OBJ*)obj->Data;

    // visicok test

    if (ripple->VisiMask & CamVisiMask)
        return;

    // render ripple model

    RenderObject(obj);
}

/////////////////////////
// render stream model //
/////////////////////////

void RenderStream(OBJECT* obj) {
    STREAM_OBJ* stream = (STREAM_OBJ*)obj->Data;

    // visicok test

    if (stream->VisiMask & CamVisiMask)
        return;

    // render ripple model

    RenderObject(obj);
}

/////////////////////////////////////////////////////////////////////
// AerialMotionBlur()
//
// pP0      Most opaque point #1
// pP1      Most opaque point #2
// pP2      Least opaque point #1
// pP3      Least opaque point #2
/////////////////////////////////////////////////////////////////////

// Add blur segment

// Render blur segments

////////////////////////////
// dolphin render handler //
////////////////////////////

void RenderDolphin(OBJECT* obj) {
    DOLPHIN_OBJ* dolphin = (DOLPHIN_OBJ*)obj->Data;
    REAL z;

    // set visibility

    if (dolphin->VisiMask & CamVisiMask)
        return;

    if (TestSphereToFrustum(&obj->body.Centre.Pos, 768.0f, &z) == SPHERE_OUT)
        return;

    obj->renderflag.visible = TRUE;
}

/////////////////////////////////////////////////
// render stream model
/////////////////////////////////////////////////
void RenderFlag(OBJECT* obj) {
    FLAG_DATA_OBJ* pFlag = (FLAG_DATA_OBJ*)obj->Data;
    FLAG_PARTICLE* pP;
    VERTEX_TEX1* pVert;
    int i;
    long visflag;
    REAL z;

    // Make sure flag is visible
    if (pFlag->VisiMask & CamVisiMask)
        return;

    visflag = TestSphereToFrustum(&obj->body.Centre.Pos, TO_LENGTH(500), &z);
    if (visflag == SPHERE_OUT)
        return;

    obj->renderflag.visible = TRUE;

    // Transform
    pP = pFlag->pParticle;
    pVert = pFlag->pVert;
    for (i = 0; i < pFlag->cVert; i++) {
        RotTransPersVectorZleave(&ViewMatrixScaled, &ViewTransScaled, &pP->pos, &pVert->sx);
        pP++;
        pVert++;
    }

    // Draw
    FlushPolyBuckets();

    SET_TPAGE(pFlag->tpage);
    fr::drawScreen(fr::Primitive::Triangles, pFlag->pVert, pFlag->cTris, pFlag->pIndex);
}
