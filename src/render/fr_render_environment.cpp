#include "system/fr_system_engine.h"
#include "system/fr_system_globals.h"
#include "math/fr_math_geometry.h"
#include "render/fr_render_models.h"
#include "render/fr_render_pipeline.h"
#include "camera/fr_camera_camera.h"
#include "vehicle/fr_vehicle_car.h"
short EnvTpage;
FrMatrix3 EnvMatrix;
MODEL_RGB EnvRgb;
float EnvXoffset, EnvYoffset, EnvScale;
void SetEnvStatic(FrVector3* pos, FrMatrix3* mat, long rgb, float xoff, float yoff, float scale) {
    FrMatrix3 m, m2;
    float mul;

    // set rgb

    *(long*)&EnvRgb = rgb;
    if (RenderSettings.Sepia) {
        Grayscale((long*)&EnvRgb);
    }

    // quit if env mapping off

    if (!RenderSettings.Env)
        return;

    // build camera to object 'look' matrix

    SubVector(pos, &ViewCameraPos, &m.mv[L]);
    NormalizeVector(&m.mv[L]);
    CrossProduct(&m.mv[L], &ViewCameraMatrix.mv[R], &m.mv[U]);
    CrossProduct(&m.mv[U], &m.mv[L], &m.mv[R]);

    // transpose for 'view' matrix

    TransposeMatrix(&m, &m2);

    // mul with obj matrix for 'env' matrix

    MulMatrix(&m2, mat, &EnvMatrix);

    // scale 'env' matrix

    mul = 0.5f * scale;
    EnvMatrix.m[RX] *= mul;
    EnvMatrix.m[UX] *= mul;
    EnvMatrix.m[LX] *= mul;
    EnvMatrix.m[RY] *= mul;
    EnvMatrix.m[UY] *= mul;
    EnvMatrix.m[LY] *= mul;

    // set tpage

    EnvTpage = TPAGE_ENVSTILL;

    // set xy offsets

    EnvXoffset = xoff + 0.5f;
    EnvYoffset = yoff + 0.5f;
}
void SetEnvGood(long rgb, float xoff, float yoff, float scale) {

    // set rgb

    *(long*)&EnvRgb = rgb;
    if (RenderSettings.Sepia) {
        Grayscale((long*)&EnvRgb);
    }

    // set scale

    EnvScale = scale * 0.5f;

    // set tpage

    EnvTpage = TPAGE_ENVSTILL;

    // set offsets

    EnvXoffset = xoff + 0.5f;
    EnvYoffset = yoff + 0.5f;
}
void SetEnvActive(FrVector3* pos, FrMatrix3* mat, FrMatrix3* envmat, long rgb, float xoff, float yoff,
                  float scale) {
    float mul;
    FrMatrix3 m1, m2;

    // set rgb

    *(long*)&EnvRgb = rgb;
    if (RenderSettings.Sepia) {
        Grayscale((long*)&EnvRgb);
    }

    // quit if env mapping off

    if (!RenderSettings.Env)
        return;

    // rotate envmat by 90 degrees on the Y (why???)

    RotMatrixY(&m1, 0.25f);
    MulMatrix(envmat, &m1, &m2);

    // mul with object matrix for 'env' matrix

    MulMatrix(&m2, mat, &EnvMatrix);

    // scale 'env' matrix

    mul = 0.5f * scale;
    EnvMatrix.m[RX] *= mul;
    EnvMatrix.m[UX] *= mul;
    EnvMatrix.m[LX] *= mul;
    EnvMatrix.m[RY] *= mul;
    EnvMatrix.m[UY] *= mul;
    EnvMatrix.m[LY] *= mul;

    // set tpage

    EnvTpage = TPAGE_ENVROLL;

    // set xy offsets

    EnvXoffset = xoff + 0.5f;
    EnvYoffset = yoff + 0.5f;
}

long EnvPer = 100;
void SetModelVertsEnvPlain(MODEL* m) {
    short i;
    MODEL_VERTEX* mv;

    mv = m->VertPtr;

    for (i = 0; i < m->VertNum; i++, mv++) {
        mv->tu =
            (mv->nx * EnvMatrix.m[RX] + mv->ny * EnvMatrix.m[UX] + mv->nz * EnvMatrix.m[LX]) + EnvXoffset;
        mv->tv =
            (mv->nx * EnvMatrix.m[RY] + mv->ny * EnvMatrix.m[UY] + mv->nz * EnvMatrix.m[LY]) + EnvYoffset;
        mv->color = *(long*)&EnvRgb;
        ModelChangeGouraud((MODEL_RGB*)&mv->color, EnvPer);
    }
}
void SetModelVertsEnvLit(MODEL* m) {
    short i;
    MODEL_VERTEX* mv;

    mv = m->VertPtr;

    for (i = 0; i < m->VertNum; i++, mv++) {
        mv->tu =
            (mv->nx * EnvMatrix.m[RX] + mv->ny * EnvMatrix.m[UX] + mv->nz * EnvMatrix.m[LX]) + EnvXoffset;
        mv->tv =
            (mv->nx * EnvMatrix.m[RY] + mv->ny * EnvMatrix.m[UY] + mv->nz * EnvMatrix.m[LY]) + EnvYoffset;
        ModelAddGouraud(&EnvRgb, &mv->r, (MODEL_RGB*)&mv->color);
        ModelChangeGouraud((MODEL_RGB*)&mv->color, EnvPer);
    }
}
void SetModelVertsEnvGoodPlain(MODEL* m, FrVector3* campos, FrVector3* up) {
    short i;
    MODEL_VERTEX* mv;
    FrVector3 vecx, vecy, vecz;

    mv = m->VertPtr;

    for (i = 0; i < m->VertNum; i++, mv++) {
        SubVector((FrVector3*)&mv->x, campos, &vecz);
        NormalizeVector(&vecz);
        CrossProduct(up, &vecz, &vecx) CrossProduct(&vecz, &vecx, &vecy);

        mv->tu = DotProduct((FrVector3*)&mv->nx, &vecx) * EnvScale + EnvXoffset;
        mv->tv = DotProduct((FrVector3*)&mv->nx, &vecy) * EnvScale + EnvYoffset;

        mv->color = *(long*)&EnvRgb;
        ModelChangeGouraud((MODEL_RGB*)&mv->color, EnvPer);
    }
}
void SetModelVertsEnvGoodLit(MODEL* m, FrVector3* campos, FrVector3* up) {
    short i;
    MODEL_VERTEX* mv;
    FrVector3 vecx, vecy, vecz;

    mv = m->VertPtr;

    for (i = 0; i < m->VertNum; i++, mv++) {
        SubVector((FrVector3*)&mv->x, campos, &vecz);
        NormalizeVector(&vecz);
        CrossProduct(up, &vecz, &vecx) CrossProduct(&vecz, &vecx, &vecy);

        mv->tu = DotProduct((FrVector3*)&mv->nx, &vecx) * EnvScale + EnvXoffset;
        mv->tv = DotProduct((FrVector3*)&mv->nx, &vecy) * EnvScale + EnvYoffset;

        ModelAddGouraud(&EnvRgb, &mv->r, (MODEL_RGB*)&mv->color);
        ModelChangeGouraud((MODEL_RGB*)&mv->color, EnvPer);
    }
}

// Keep the original distance-driven rolling map, but integrate each movement
// exactly once, independent of the number of rendered frames between steps.
void FrUpdateCarEnvironment(FrCar* car, const FrVector3* previousPosition) {
    if (!RenderSettings.Env || car->RepositionTimer > 0)
        return;
    FrVector3 travel;
    const auto& centre = car->Body->Centre;
    // A handler may return without integrating a particle (reset end, replay
    // hold). Never consume its previous physics step a second time.
    if (centre.Pos.v[X] == previousPosition->v[X] && centre.Pos.v[Y] == previousPosition->v[Y] &&
        centre.Pos.v[Z] == previousPosition->v[Z])
        return;
    // In the particle path, OldPos is recorded AFTER depenetration.
    // The before-handler position also includes collision shifts/teleports;
    // those must not rotate the rolling reflection, even at zero velocity.
    SubVector(&car->Body->Centre.Pos, &car->Body->Centre.OldPos, &travel);
    if (travel.v[X] == 0 && travel.v[Z] == 0)
        return;
    FrMatrix3 rotation, combined;
    RotMatrixZYX(&rotation, travel.v[X] / 16384.f, 0, travel.v[Z] / 16384.f);
    MulMatrix(&car->EnvMatrix, &rotation, &combined);
    car->EnvMatrix = combined;
}
