#include "render/fr_render_canvas.h"
#include "render/fr_render_frontend_scene.h"
#include "system/fr_system_engine_headers.h"
#include "race/fr_race_boat.h"
#include "render/fr_render_mirrors.h"
#include "system/fr_system_graphics_device.h"
#include "physics/fr_physics_wheel.h"
#include <cstdlib>
REAL GhostSineCount = 0, GhostSinePos = 0, ModelVertFog = 0;
long ModelAddLit = 0;
void BuildAllCarWorldMatrices(void) {
    FrPlayer* player;

    // set GhostSines;

    GhostSineCount += TimeStep * 3.6f;
    GhostSinePos = (float)sin(GhostSineCount) * 128;

    // update world matrices

    for (player = PLR_PlayerHead; player; player = player->next) {
        BuildCarMatricesNew(&player->car);
    }
}
void BuildCarMatricesNew(FrCar* car) {
    WHEEL* wheel;
    SUSPENSION* susp;
    FrVector3 tmpVec;
    FrVector3 fixedPos;
    FrMatrix3 tmpMat, tmpMat2;
    REAL scale;
    int iWheel;

    // build body world pos

    RotTransVector(&car->Body->Centre.WMatrix, &car->Body->Centre.Pos, &car->BodyOffset, &car->BodyWorldPos);

    // loop thru possible wheels

    for (iWheel = 0; iWheel < CAR_NWHEELS; iWheel++) {
        wheel = &car->Wheel[iWheel];
        susp = &car->Sus[iWheel];

        // get axle / spring fix position for this wheel

        // VecPlusScalarVec(&car->WheelOffset[iWheel], wheel->Pos, &DownVec, &fixedPos);
        SetVec(&fixedPos, car->WheelOffset[iWheel].v[X], car->WheelOffset[iWheel].v[Y] + wheel->Pos,
               car->WheelOffset[iWheel].v[Z]);

        // set spring world matrix + pos

        if (CarHasSpring(car, iWheel)) {
            BuildLookMatrixDown(&car->SuspOffset[iWheel], &fixedPos, &tmpMat);
            SubVector(&fixedPos, &car->SuspOffset[iWheel], &tmpVec);
            scale = Length(&tmpVec) / susp->SpringLen;
            VecMulScalar(&tmpMat.mv[U], scale / car->DrawScale);

            MulMatrix(&car->Body->Centre.WMatrix, &tmpMat, &susp->SpringCarMatrix);
            RotTransVector(&car->Body->Centre.WMatrix, &car->Body->Centre.Pos, &car->SuspOffset[iWheel],
                           &susp->SpringWorldPos);
        }

        // set axle world matrix + pos

        if (CarHasAxle(car, iWheel)) {
            BuildLookMatrixForward(&car->AxleOffset[iWheel], &fixedPos, &tmpMat);
            SubVector(&fixedPos, &car->AxleOffset[iWheel], &tmpVec);
            scale = Length(&tmpVec) / susp->AxleLen;
            VecMulScalar(&tmpMat.mv[L], scale / car->DrawScale);

            MulMatrix(&car->Body->Centre.WMatrix, &tmpMat, &susp->AxleCarMatrix);
            RotTransVector(&car->Body->Centre.WMatrix, &car->Body->Centre.Pos, &car->AxleOffset[iWheel],
                           &susp->AxleWorldPos);
        }

        // set pin world matrix + pos

        if (CarHasPin(car, iWheel)) {
            BuildLookMatrixDown(&car->SuspOffset[iWheel], &fixedPos, &tmpMat);
            VecMulScalar(&tmpMat.mv[U], -susp->PinLen);

            MulMatrix(&car->Body->Centre.WMatrix, &tmpMat, &susp->PinCarMatrix);
            RotTransVector(&car->Body->Centre.WMatrix, &car->Body->Centre.Pos, &fixedPos, &susp->PinWorldPos);
        }

        // if car is glow class, create some smoke

        /*      if (car->Class == CAR_CLASS_GLOW)
                {
                    VEC wPos, pos = {0, 0, -50};
                    VecMulMat(&pos, &car->Body->Centre.WMatrix, &wPos);
                    VecPlusEqVec(&wPos, &car->Body->Centre.Pos);
                    CreateSpark(SPARK_SMOKE1, &wPos, &ZeroVector, 100, 0);
                    CreateSpark(SPARK_SMOKE1, &wPos, &ZeroVector, 100, 0);
                    CreateSpark(SPARK_SMOKE1, &wPos, &ZeroVector, 100, 0);
                }
        */
    }
    if (CarHasSpinner(car)) {
        const SPINNER_INFO& info = CarInfo[car->CarType].Spinner;
        const long type = car->CarType == CARID_PANGA ? 6 : info.Type;
        const REAL rate = car->CarType == CARID_PANGA ? 1.5f : car->Spinner.AngVel;
        if (type == 1) {
            BuildRotation3D(car->Spinner.Axis.v[X], car->Spinner.Axis.v[Y], car->Spinner.Axis.v[Z],
                            4 * TimeStep * rate, &tmpMat);
            MatMulTransMat(&tmpMat, &car->Spinner.Matrix, &tmpMat2);
            TransMat(&tmpMat2, &car->Spinner.Matrix);
        } else if (type & 2) {
            BuildRotation3D(car->Spinner.Axis.v[X], car->Spinner.Axis.v[Y], car->Spinner.Axis.v[Z],
                            car->Wheel[FL].TurnAngle * rate, &car->Spinner.Matrix);
        } else
            SetMatUnit(&car->Spinner.Matrix);
        MulMatrix(&car->Body->Centre.WMatrix, &car->Spinner.Matrix, &car->Spinner.CarMatrix);
        FrVector3 offset = car->Models->OffSpinner;
        if (type & 4) {
            REAL amount = VecDotVec(&car->Body->Centre.Vel, &car->Body->Centre.WMatrix.mv[L]) * info.TransVel;
            if (amount > 1)
                amount = 1;
            if (amount < -1)
                amount = -1;
            VecPlusEqScalarVec(&offset, amount, &info.Trans);
        }
        RotTransVector(&car->Body->Centre.WMatrix, &car->Body->Centre.Pos, &offset, &car->Spinner.WorldPos);
    }
}
void DrawCarAerial2(AERIAL* aerial, MODEL* secModel, MODEL* topModel, short flag) {
    int iSec;
    FrVector3 lastPos;
    FrMatrix3 wMatrix;
    REAL t, dT;
    FrVector3 delta[2];

    // Copy thisPos to lastPos
    if (!GameSettings.Paws) {
        for (iSec = 0; iSec < AERIAL_NTOTSECTIONS; iSec++)
            CopyVec(&aerial->thisPos[iSec], &aerial->lastPos[iSec]);
    }

    // Calculate the positions of the non-control sections by interpolating from the control sections
    CopyVec(&aerial->Section[0].Pos, &lastPos);
    CopyVec(&aerial->Section[0].Pos, &aerial->thisPos[0]);

    for (iSec = AERIAL_START; iSec < AERIAL_NTOTSECTIONS; iSec++) {

        // calculate the position of the interpolated node
        Interpolate3D(&aerial->Section[0].Pos, &aerial->Section[AERIAL_SKIP].Pos,
                      &aerial->Section[AERIAL_LASTSECTION].Pos, iSec * AERIAL_UNITLEN,
                      &aerial->thisPos[iSec]);

        // Set the up vector of the node (already scaled to give correct length)
        VecMinusVec(&aerial->thisPos[iSec], &lastPos, &wMatrix.mv[U]);

        if ((abs(wMatrix.mv[U].v[X]) < 0.1f) && (abs(wMatrix.mv[U].v[Y]) < 0.1f) &&
            (abs(wMatrix.mv[U].v[Z]) < 0.1f)) {
            continue;
        }

        // Build the world Matrix for the section
        BuildMatrixFromUp(&wMatrix);
        // Must normalise look vector when passed up vector was not normalised
        NormalizeVec(&wMatrix.mv[L]);

        // Draw the actual model
        if (iSec != AERIAL_NTOTSECTIONS - 1) {
            if (flag & MODEL_LIT) {
                AddModelLightSimple(secModel, &aerial->thisPos[iSec]);
            }
            DrawModel(secModel, &wMatrix, &aerial->thisPos[iSec], flag);
        } else {
            if (flag & MODEL_LIT) {
                AddModelLightSimple(topModel, &aerial->thisPos[iSec]);
            }
            DrawModel(topModel, &wMatrix, &aerial->thisPos[iSec], flag);
        }

        CopyVec(&aerial->thisPos[iSec], &lastPos);
    }

    // Render motion blur
    if (aerial->visibleLast == FALSE) {
        aerial->visibleLast = TRUE;
        return;
    }

    if (NPhysicsLoops != 0)
        dT = (Real(2)) / Real(NPhysicsLoops);
    else
        dT = ZERO;

    dT /= AERIAL_NTOTSECTIONS;
    t = dT * 2;

    for (iSec = 0; iSec < AERIAL_NTOTSECTIONS - 2; iSec++) {
        // stick
        VecMinusVec(&aerial->lastPos[iSec], &aerial->thisPos[iSec], &delta[0]);
        VecEqScalarVec(&delta[0], t, &delta[0]);
        VecPlusEqVec(&delta[0], &aerial->thisPos[iSec])
            VecMinusVec(&aerial->lastPos[iSec + 1], &aerial->thisPos[iSec + 1], &delta[1]);
        VecEqScalarVec(&delta[1], t + dT, &delta[1]);
        VecPlusEqVec(&delta[1], &aerial->thisPos[iSec + 1])

            MotionBlurAdd(&aerial->thisPos[iSec], &aerial->thisPos[iSec + 1], &delta[1], &delta[0], 0x000000,
                          0x000000);

        t += dT;
    }

    // Red nobble
    VecMinusVec(&aerial->lastPos[iSec], &aerial->thisPos[iSec], &delta[0]);
    VecEqScalarVec(&delta[0], t, &delta[0]);
    VecPlusEqVec(&delta[0], &aerial->thisPos[iSec])
        VecMinusVec(&aerial->lastPos[iSec + 1], &aerial->thisPos[iSec + 1], &delta[1]);
    VecEqScalarVec(&delta[1], t + dT, &delta[1]);
    VecPlusEqVec(&delta[1], &aerial->thisPos[iSec + 1])

        MotionBlurAdd(&aerial->thisPos[iSec], &aerial->thisPos[iSec + 1], &delta[1], &delta[0], 0x000000,
                      0x800000);
}
extern decltype(&CheckModelMeshFx) FrModelMeshFx;
void DrawCar(FrPlayer* player) {
    FrCar* car = &player->car;
    FrUnmirrorModelScope unmirror(&car->Body->Centre.WMatrix, &car->Body->Centre.Pos);
    // A floating boat always sits in a water box. The water ripple would mark
    // its hull as a changed mesh and stream every part from the CPU in every
    // viewport, for a wobble of about one unit below the waterline.
    struct MeshFxScope {
        decltype(&CheckModelMeshFx) saved = FrModelMeshFx;
        explicit MeshFxScope(bool skip) { if (skip) FrModelMeshFx = nullptr; }
        ~MeshFxScope() { FrModelMeshFx = saved; }
    } meshFx(FrIsBoatCar(car->CarType) != 0);

    // - short circuit all the local lighting and transform and fog tests
    //$END_ADDITION

    long ii, visflag, envrgb = car->Models->EnvRGB;
    REAL z, flod;
    BOUNDING_BOX box;
    short flag = MODEL_PLAIN;
    static const bool validateMesh = std::getenv("FREEVOLT_VALIDATE_CAR_MESH") != nullptr;
    // Ordinary car parts move through matrices; their original mesh stays
    // fixed after loading. The mystery car's cloth edits original positions.
    if (!validateMesh && car->CarType != CARID_MYSTERY)
        flag |= MODEL_IMMUTABLE_MESH;
    char lod, lod2;
    REAL rad;

    // zero car rendered flag

    car->Rendered = FALSE;

    // set rad

    rad = (player->ownedObject->Type == OBJECT_TYPE_TROLLEY ? CAR_RADIUS * 3.0f : CAR_RADIUS);

    // set whole car bounding box

    box.Xmin = car->Body->Centre.Pos.v[X] - rad;
    box.Xmax = car->Body->Centre.Pos.v[X] + rad;
    box.Ymin = car->Body->Centre.Pos.v[Y] - rad;
    box.Ymax = car->Body->Centre.Pos.v[Y] + rad;
    box.Zmin = car->Body->Centre.Pos.v[Z] - rad;
    box.Zmax = car->Body->Centre.Pos.v[Z] + rad;

    // test against visicubes

    if (TestObjectVisiboxes(&box))
        return;

    // skip if offscreen

    visflag = TestSphereToFrustum(&car->Body->Centre.Pos, rad, &z);
    if (visflag == SPHERE_OUT)
        return;
    if (visflag == SPHERE_IN)
        flag |= MODEL_DONOTCLIP;
    if (z - rad < RenderSettings.NearClip)
        flag |= MODEL_NEARCLIP;

    // set car rendered flag

    car->Rendered = TRUE;
    car->RenderedAll = TRUE;

    // calc lod

    flod = z / CAR_LOD_BIAS - 2;
    if (flod < 0)
        flod = 0;
    if (flod > MAX_CAR_LOD - 1)
        flod = MAX_CAR_LOD - 1;
    //
    //    FTOL(flod, lod);
    long lTemp;
    FTOL(flod, lTemp);
    lod = (char)lTemp;
    // this ugliness is just to avoid a compile warning (implicit long->char conversion; possible loss of
    // data)
    /// Eventually, we might want to use "#pragma warning" instead, or just get rid of FTOL macro.
    //$END_MODIFICATIONS

    // in fog?

    if (z + rad > RenderSettings.FogStart && DxState.Fog) {
        ModelVertFog = (car->Body->Centre.Pos.v[1] - RenderSettings.VertFogStart) * RenderSettings.VertFogMul;
        if (ModelVertFog < 0)
            ModelVertFog = 0;
        if (ModelVertFog > 255)
            ModelVertFog = 255;

        flag |= MODEL_FOG;
        FOG_ON();
    }

    // in light?

    if (CheckObjectLight(&car->Body->Centre.Pos, &box, rad)) {
        flag |= MODEL_LIT;
    }

    // is bomb?

    if (car->AddLit) {

        ModelAddLit = car->AddLit;
        flag |= MODEL_ADDLIT;
    }

    // scale?

    if (car->DrawScale != 1.0f) {
        ModelScale = car->DrawScale;
        flag |= MODEL_SCALE;
    }

    // reflect?

    // reflection only if not ghost, but renders as one

    // PC asset reflections use the level's actual mirror planes. The engine GPU
    // path omitted this CPU-side flag setup, so no car parts reached the mirror pass.
    if (RenderSettings.Mirror && GetMirrorPlane(&car->Body->Centre.Pos) && ViewCameraPos.v[Y] < MirrorHeight)
        flag |= MODEL_MIRROR;

    if (player->type != PLAYER_GHOST && player->car.RenderFlag == CAR_RENDER_GHOST) {
        if (!(flag & MODEL_MIRROR))
            return;

        flag |= MODEL_NODRAW;
    }

    // draw models

    if (CAM_MainCamera->Type == CAM_FOLLOW && CAM_MainCamera->SubType == CAM_FOLLOW_ROTATE) {
        SetEnvStatic(&car->Body->Centre.Pos, &car->Body->Centre.WMatrix, envrgb, 0.0f, 0.0f, 1.0f);
        EnvTpage = TPAGE_ENVROLL;
    } else {
        SetEnvActive(&car->Body->Centre.Pos, &car->Body->Centre.WMatrix, &car->EnvMatrix, envrgb, 0.0f, 0.0f,
                     1.0f);
    }

    lod2 = lod;
    while (lod2 > 0 && !car->Models->Body[lod2].PolyNum)
        lod2--;
    if ((flag & MODEL_LIT) &&
        !FrPrepareInstanceLighting(&car->BodyWorldPos, &car->Body->Centre.WMatrix, &car->BodyWorldPos, flag))
        AddModelLight(&car->Models->Body[lod2], &car->BodyWorldPos, &car->Body->Centre.WMatrix);
    DrawModel(&car->Models->Body[lod2], &car->Body->Centre.WMatrix, &car->BodyWorldPos, flag | MODEL_ENV);
    FrClearInstanceLighting();

    // loop thru possible wheels

    for (ii = 0; ii < CAR_NWHEELS; ii++) {

        // draw wheel

        if (CarHasWheel(car, ii)) {
            lod2 = lod;
            while (lod2 > 0 && !car->Models->Wheel[ii][lod2].PolyNum)
                lod2--;
            if ((flag & MODEL_LIT) &&
                !FrPrepareInstanceLighting(&car->Wheel[ii].WPos, &car->Wheel[ii].WMatrix, &car->Wheel[ii].WPos, flag))
                AddModelLight(&car->Models->Wheel[ii][lod2], &car->Wheel[ii].WPos, &car->Wheel[ii].WMatrix);
            DrawModel(&car->Models->Wheel[ii][lod2], &car->Wheel[ii].WMatrix, &car->Wheel[ii].WPos, flag);
            FrClearInstanceLighting();
        }

        // draw spring

        if (CarHasSpring(car, ii)) {
            lod2 = lod;
            while (lod2 > 0 && !car->Models->Spring[ii][lod2].PolyNum)
                lod2--;
            if (flag & MODEL_LIT)
                AddModelLightSimple(&car->Models->Spring[ii][lod2], &car->Sus[ii].SpringWorldPos);
            DrawModel(&car->Models->Spring[ii][lod2], &car->Sus[ii].SpringCarMatrix,
                      &car->Sus[ii].SpringWorldPos, flag);
        }

        // draw axle

        if (CarHasAxle(car, ii)) {
            lod2 = lod;
            while (lod2 > 0 && !car->Models->Axle[ii][lod2].PolyNum)
                lod2--;
            if (flag & MODEL_LIT)
                AddModelLightSimple(&car->Models->Axle[ii][lod2], &car->Sus[ii].AxleWorldPos);
            DrawModel(&car->Models->Axle[ii][lod2], &car->Sus[ii].AxleCarMatrix, &car->Sus[ii].AxleWorldPos,
                      flag);
        }

        // draw pin

        if (CarHasPin(car, ii)) {
            lod2 = lod;
            while (lod2 > 0 && !car->Models->Pin[ii][lod2].PolyNum)
                lod2--;
            if (flag & MODEL_LIT)
                AddModelLightSimple(&car->Models->Pin[ii][lod2], &car->Sus[ii].PinWorldPos);
            DrawModel(&car->Models->Pin[ii][lod2], &car->Sus[ii].PinCarMatrix, &car->Sus[ii].PinWorldPos,
                      flag);
        }
    }

    // draw spinner

    if (CarHasSpinner(car)) {
        lod2 = lod;
        while (lod2 > 0 && !car->Models->Spinner[lod2].PolyNum)
            lod2--;
        if (flag & MODEL_LIT)
            AddModelLight(&car->Models->Spinner[lod2], &car->Spinner.WorldPos, &car->Spinner.CarMatrix);
        DrawModel(&car->Models->Spinner[lod2], &car->Spinner.CarMatrix, &car->Spinner.WorldPos, flag);
    }

    // show physics info?

#if CHRIS_EXTRAS
    if (CAR_DrawCarAxes) {
        DrawAxis(&car->Body->Centre.WMatrix, &car->Body->Centre.Pos);
    }
    if (CAR_DrawCarBBoxes) {
        BLEND_ON();
        BLEND_SRC(fr::One);
        BLEND_DEST(fr::One);

        DrawCarBoundingBoxes(car);

        BLEND_OFF();
    }
#endif

    // draw aerial

    if (CarHasAerial(car)) {
        DrawCarAerial2(&car->Aerial, car->Models->Aerial[0], car->Models->Aerial[1], flag & ~MODEL_SCALE);
    }

    // reset render states?

    if (flag & MODEL_FOG)
        FOG_OFF();
}

#define MOTION_BLUR_MAX 256
int gcMotionBlur;
FrVector3 gMotionBlurCoords[MOTION_BLUR_MAX][4];
long gMotionBlurColors[MOTION_BLUR_MAX][2];
long TestSphereToFrustum(FrVector3* pos, float rad, float* z) {
    float l, r, t, b;

    // check if outside

    *z = pos->v[X] * ViewMatrix.m[RZ] + pos->v[Y] * ViewMatrix.m[UZ] + pos->v[Z] * ViewMatrix.m[LZ] +
         ViewTrans.v[Z];
    if (*z + rad < RenderSettings.NearClip || *z - rad >= RenderSettings.FarClip)
        return SPHERE_OUT;

    if ((l = PlaneDist(&CameraPlaneLeft, pos)) >= rad)
        return SPHERE_OUT;
    if ((r = PlaneDist(&CameraPlaneRight, pos)) >= rad)
        return SPHERE_OUT;
    if ((b = PlaneDist(&CameraPlaneBottom, pos)) >= rad)
        return SPHERE_OUT;
    if ((t = PlaneDist(&CameraPlaneTop, pos)) >= rad)
        return SPHERE_OUT;

    // inside, check if needs to be clipped

    if (l > -rad || r > -rad || b > -rad || t > -rad || *z - rad < RenderSettings.NearClip ||
        *z + rad >= RenderSettings.FarClip)
        return SPHERE_CLIP;
    return SPHERE_IN;
}
void MotionBlurInit(void) {
    gcMotionBlur = 0;
}
void MotionBlurAdd(FrVector3* pP0, FrVector3* pP1, FrVector3* pP2, FrVector3* pP3, long rgb1, long rgb2) {
    if (gcMotionBlur >= MOTION_BLUR_MAX)
        return;

    CopyVec(pP0, &gMotionBlurCoords[gcMotionBlur][0]);
    CopyVec(pP1, &gMotionBlurCoords[gcMotionBlur][1]);
    CopyVec(pP2, &gMotionBlurCoords[gcMotionBlur][2]);
    CopyVec(pP3, &gMotionBlurCoords[gcMotionBlur][3]);

    gMotionBlurColors[gcMotionBlur][0] = rgb1;
    gMotionBlurColors[gcMotionBlur][1] = rgb2;

    gcMotionBlur++;
}
void MotionBlurRender(void) {
    long rgb[4];
    int i;

    FOG_OFF();
    ZWRITE_OFF();
    SET_TPAGE(-1);
    BLEND_ALPHA();
    BLEND_SRC(fr::SourceAlpha);
    BLEND_DEST(fr::InverseSourceAlpha);

    for (i = 0; i < gcMotionBlur; i++) {
        rgb[0] = gMotionBlurColors[i][0] | (32 << 24);
        rgb[1] = gMotionBlurColors[i][1] | (32 << 24);
        rgb[2] = gMotionBlurColors[i][1] | (0 << 24);
        rgb[3] = gMotionBlurColors[i][0] | (0 << 24);

        DrawNearClipPolyTEX0(&gMotionBlurCoords[i][0], rgb, 4);
    }

    BLEND_OFF();
    ZWRITE_ON();
}

// Original engine software ghost/reposition path, rendered through Vulkan.
void DrawCarGhost(FrPlayer* player) {
    FrUnmirrorModelScope unmirror(&player->car.Body->Centre.WMatrix, &player->car.Body->Centre.Pos);
    FrCar* car = &player->car;

    long ii, visflag;
    REAL z, flod;
    BOUNDING_BOX box;
    short flag = MODEL_GHOST;
    char lod, lod2;
    MODEL_RGB envrgb;

    // set ghost shit

    if (!player->car.RepositionTimer) {
        ModelGhostSinePos = GhostSinePos;
        ModelGhostFadeMul = 2.0f;
    } else {
        ModelGhostSinePos = -100.0f;
        if (!player->car.RepositionHalf)
            ModelGhostFadeMul = (CAR_REPOS_TIMER - player->car.RepositionTimer) * 6.0f;
        else
            ModelGhostFadeMul = player->car.RepositionTimer * 6.0f;
    }

    // zero car rendered flag

    car->Rendered = FALSE;

    // set whole car bounding box

    box.Xmin = car->Body->Centre.Pos.v[X] - CAR_RADIUS;
    box.Xmax = car->Body->Centre.Pos.v[X] + CAR_RADIUS;
    box.Ymin = car->Body->Centre.Pos.v[Y] - CAR_RADIUS;
    box.Ymax = car->Body->Centre.Pos.v[Y] + CAR_RADIUS;
    box.Zmin = car->Body->Centre.Pos.v[Z] - CAR_RADIUS;
    box.Zmax = car->Body->Centre.Pos.v[Z] + CAR_RADIUS;

    // test against visicubes

    if (TestObjectVisiboxes(&box))
        return;

    // skip if offscreen

    visflag = TestSphereToFrustum(&car->Body->Centre.Pos, CAR_RADIUS, &z);
    if (visflag == SPHERE_OUT)
        return;
    if (visflag == SPHERE_IN)
        flag |= MODEL_DONOTCLIP;
    if (z - CAR_RADIUS < RenderSettings.NearClip)
        flag |= MODEL_NEARCLIP;

    // set car rendered flag

    car->Rendered = TRUE;
    car->RenderedAll = TRUE;

    // calc lod

    flod = z / CAR_LOD_BIAS - 2;
    if (flod < 0)
        flod = 0;
    if (flod > MAX_CAR_LOD - 1)
        flod = MAX_CAR_LOD - 1;
    //
    //    FTOL(flod, lod);
    long lTemp;
    FTOL(flod, lTemp);
    lod = (char)lTemp;
    // this ugliness is just to avoid a compile warning (implicit long->char conversion; possible loss of
    // data)
    /// Eventually, we might want to use "#pragma warning" instead, or just get rid of FTOL macro.
    //$END_MODIFICATIONS

    // in fog?

    if (z + CAR_RADIUS > RenderSettings.FogStart && DxState.Fog) {
        ModelVertFog = (car->Body->Centre.Pos.v[1] - RenderSettings.VertFogStart) * RenderSettings.VertFogMul;
        if (ModelVertFog < 0)
            ModelVertFog = 0;
        if (ModelVertFog > 255)
            ModelVertFog = 255;

        flag |= MODEL_FOG;
        FOG_ON();
    }

    // in light?

    if (car->RepositionTimer)
        if (CheckObjectLight(&car->Body->Centre.Pos, &box, CAR_RADIUS)) {
            flag |= MODEL_LIT;
        }

    // is bomb?

    if (car->AddLit) {

        ModelAddLit = car->AddLit;
        flag |= MODEL_ADDLIT;
    }

    // scale?

    if (car->DrawScale != 1.0f) {
        ModelScale = car->DrawScale;
        flag |= MODEL_SCALE;
    }

    // reflect?

    /*  if (RenderSettings.Mirror)
        {
            if (GetMirrorPlane(&car->Body->Centre.Pos))
            {
                if (ViewCameraPos.v[Y] < MirrorHeight)
                    flag |= MODEL_MIRROR;
            }
        }*/

    // draw models

    ModelGhostSineOffset = car->BodyOffset.v[Z];
    lod2 = lod;
    while (lod2 > 0 && !car->Models->Body[lod2].PolyNum)
        lod2--;

    // normal ghost

    if (!car->RepositionTimer) {
        DrawModel(&car->Models->Body[lod2], &car->Body->Centre.WMatrix, &car->BodyWorldPos, flag);
    }

    // repos car

    else {
        FTOL(abs(car->RepositionTimer - 1.0f) * 512.0f, ii);
        ii -= 256;
        if (ii < 0)
            ii = 0;

        envrgb.r = (unsigned char)(((MODEL_RGB*)&car->Models->EnvRGB)->r * ii / 256);
        envrgb.g = (unsigned char)(((MODEL_RGB*)&car->Models->EnvRGB)->g * ii / 256);
        envrgb.b = (unsigned char)(((MODEL_RGB*)&car->Models->EnvRGB)->b * ii / 256);

        SetEnvActive(&car->Body->Centre.Pos, &car->Body->Centre.WMatrix, &car->EnvMatrix, *(long*)&envrgb,
                     0.0f, 0.0f, 1.0f);
        if (flag & MODEL_LIT)
            AddModelLight(&car->Models->Body[lod2], &car->BodyWorldPos, &car->Body->Centre.WMatrix);
        DrawModel(&car->Models->Body[lod2], &car->Body->Centre.WMatrix, &car->BodyWorldPos, flag | MODEL_ENV);
    }

    // loop thru possible wheels

    for (ii = 0; ii < CAR_NWHEELS; ii++) {

        // draw wheel

        if (CarHasWheel(car, ii)) {
            ModelGhostSineOffset = car->WheelOffset[ii].v[Z];
            lod2 = lod;
            while (lod2 > 0 && !car->Models->Wheel[ii][lod2].PolyNum)
                lod2--;
            if (flag & MODEL_LIT)
                AddModelLight(&car->Models->Wheel[ii][lod2], &car->Wheel[ii].WPos, &car->Wheel[ii].WMatrix);
            DrawModel(&car->Models->Wheel[ii][lod2], &car->Wheel[ii].WMatrix, &car->Wheel[ii].WPos, flag);
        }

        // draw spring

        if (CarHasSpring(car, ii)) {
            ModelGhostSineOffset = car->SuspOffset[ii].v[Z];
            lod2 = lod;
            while (lod2 > 0 && !car->Models->Spring[ii][lod2].PolyNum)
                lod2--;
            if (flag & MODEL_LIT)
                AddModelLightSimple(&car->Models->Spring[ii][lod2], &car->Sus[ii].SpringWorldPos);
            DrawModel(&car->Models->Spring[ii][lod2], &car->Sus[ii].SpringCarMatrix,
                      &car->Sus[ii].SpringWorldPos, flag);
        }

        // draw axle

        if (CarHasAxle(car, ii)) {
            ModelGhostSineOffset = car->AxleOffset[ii].v[Z];
            lod2 = lod;
            while (lod2 > 0 && !car->Models->Axle[ii][lod2].PolyNum)
                lod2--;
            if (flag & MODEL_LIT)
                AddModelLightSimple(&car->Models->Axle[ii][lod2], &car->Sus[ii].AxleWorldPos);
            DrawModel(&car->Models->Axle[ii][lod2], &car->Sus[ii].AxleCarMatrix, &car->Sus[ii].AxleWorldPos,
                      flag);
        }

        // draw pin

        if (CarHasPin(car, ii)) {
            ModelGhostSineOffset = car->SuspOffset[ii].v[Z];
            lod2 = lod;
            while (lod2 > 0 && !car->Models->Pin[ii][lod2].PolyNum)
                lod2--;
            if (flag & MODEL_LIT)
                AddModelLightSimple(&car->Models->Pin[ii][lod2], &car->Sus[ii].PinWorldPos);
            DrawModel(&car->Models->Pin[ii][lod2], &car->Sus[ii].PinCarMatrix, &car->Sus[ii].PinWorldPos,
                      flag);
        }
    }

    // draw spinner

    if (CarHasSpinner(car)) {
        ModelGhostSineOffset = car->SpinnerOffset.v[Z];
        lod2 = lod;
        while (lod2 > 0 && !car->Models->Spinner[lod2].PolyNum)
            lod2--;
        if (flag & MODEL_LIT)
            AddModelLight(&car->Models->Spinner[lod2], &car->Spinner.WorldPos, &car->Spinner.CarMatrix);
        DrawModel(&car->Models->Spinner[lod2], &car->Spinner.CarMatrix, &car->Spinner.WorldPos, flag);
    }

    // show physics info?

#if CHRIS_EXTRAS
    if (CAR_DrawCarAxes) {
        DrawAxis(&car->Body->Centre.WMatrix, &car->Body->Centre.Pos);
    }
    if (CAR_DrawCarBBoxes) {
        BLEND_ON();
        BLEND_SRC(fr::One);
        BLEND_DEST(fr::One);
        ZWRITE_OFF();

        DrawCarBoundingBoxes(car);

        ZWRITE_ON();
        BLEND_OFF();
    }
#endif

    // draw aerial

    ModelGhostSineOffset = car->AerialOffset.v[Z];
    if (CarHasAerial(car)) {
        DrawCarAerial2(&car->Aerial, car->Models->Aerial[0], car->Models->Aerial[1], flag);
    }

    // reset render states?

    if (flag & MODEL_FOG)
        FOG_OFF();
}
