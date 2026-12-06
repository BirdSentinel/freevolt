#include "system/fr_system_pointer_types.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include "system/fr_system_engine.h"
#include "system/fr_system_globals.h"
#include "math/fr_math_geometry.h"
#include "render/fr_render_models.h"
#include "object/fr_object_factory.h"
#include "render/fr_render_objects.h"
#include "render/fr_render_pipeline.h"
#include "camera/fr_camera_camera.h"
#include "render/fr_render_mirrors.h"
#include "ui/fr_ui_title_screen.h"
#include "ui/fr_ui_state_engine.h"
#include "ui/fr_ui_menu.h"
#include "ui/fr_ui_select_track.h"
#include "system/fr_system_timing.h"
#include "race/fr_race_championship.h"
extern float FrSetSceneOpacity(float);

// The original engine Mode camera crosses the hanging monitors in the PC frontend
// assets, and even ends inside one housing. Fade the complete prop before that
// crossing, rather than changing its mesh, clipping planes or the camera path.
float FrSmallScreenOpacity(MODEL* model, FrMatrix3* matrix, FrVector3* position) {
    if (!model->VertNum)
        return 1.f;
    FrVector3 delta, local;
    SubVector(&ViewCameraPos, position, &delta);
    TransposeRotVector(matrix, &delta, &local);
    float distanceSquared = 0.f;
    for (int axis = 0; axis < 3; ++axis) {
        float lo = std::numeric_limits<float>::max(), hi = -lo;
        for (int i = 0; i < model->VertNum; ++i) {
            const float value = (&model->VertPtr[i].x)[axis];
            lo = (std::min)(lo, value);
            hi = (std::max)(hi, value);
        }
        const float gap = (std::max)(0.f, (std::max)(lo - local.v[axis], local.v[axis] - hi));
        distanceSquared += gap * gap;
    }
    const float t = std::clamp((std::sqrt(distanceSquared) - 80.f) / 160.f, 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}
FrVector3 ClockHandOffset = {-1.7f, -500, 37};
FrVector3 ClockDiscOffset = {-1.7f, -500, 30};
void RenderClock(OBJECT* obj) {
    FrVector3 handPos;
    FrMatrix3 handMat, rotMat;
    OBJECT_CLOCK_OBJ* clock = (OBJECT_CLOCK_OBJ*)obj->Data;

    // Draw the clock body
    RenderObjectModel(&obj->body.Centre.WMatrix, &obj->body.Centre.Pos, &LevelModel[clock->BodyModel].Model,
                      obj->EnvRGB, obj->EnvOffsetX, obj->EnvOffsetY, obj->EnvScale, obj->renderflag, FALSE);

    // Hand Position
    VecMulMat(&ClockHandOffset, &obj->body.Centre.WMatrix, &handPos);
    VecPlusEqVec(&handPos, &obj->body.Centre.Pos);

    // Small Hand
    RotMatrixZ(&rotMat, clock->SmallHandAngle);
    MatMulMat(&rotMat, &obj->body.Centre.WMatrix, &handMat);
    RenderObjectModel(&handMat, &handPos, &LevelModel[clock->SmallHandModel].Model, obj->EnvRGB,
                      obj->EnvOffsetX, obj->EnvOffsetY, obj->EnvScale, obj->renderflag, FALSE);

    // Big Hand
    RotMatrixZ(&rotMat, clock->LargeHandAngle);
    MatMulMat(&rotMat, &obj->body.Centre.WMatrix, &handMat);
    RenderObjectModel(&handMat, &handPos, &LevelModel[clock->LargeHandModel].Model, obj->EnvRGB,
                      obj->EnvOffsetX, obj->EnvOffsetY, obj->EnvScale, obj->renderflag, FALSE);

    // Disc
    VecMulMat(&ClockDiscOffset, &obj->body.Centre.WMatrix, &handPos);
    VecPlusEqVec(&handPos, &obj->body.Centre.Pos);
    RotMatrixZ(&rotMat, clock->DiscAngle);
    MatMulMat(&rotMat, &obj->body.Centre.WMatrix, &handMat);
    RenderObjectModel(&handMat, &handPos, &LevelModel[clock->DiscModel].Model, obj->EnvRGB, obj->EnvOffsetX,
                      obj->EnvOffsetY, obj->EnvScale, obj->renderflag, FALSE);
}
void DrawCup(OBJECT* obj) {
    SetEnvGood(0xFFFFFF, 0, 0, 1);
    short flags = MODEL_ENVGOOD | MODEL_STATIC_CACHE;
    if (RenderSettings.Mirror && GetMirrorPlane(&obj->body.Centre.Pos) && ViewCameraPos.v[Y] < MirrorHeight)
        flags |= MODEL_MIRROR;
    DrawModel(&LevelModel[obj->DefaultModel].Model, &obj->body.Centre.WMatrix, &obj->body.Centre.Pos, flags);
}
void DrawSmallScreen(OBJECT* obj) {
    int j;
    SMALLSCREEN_OBJ* screen = (SMALLSCREEN_OBJ*)obj->Data;

    const float opacity = FrSmallScreenOpacity(&LevelModel[obj->DefaultModel].Model,
                                               &obj->body.Centre.WMatrix, &obj->body.Centre.Pos);
    if (opacity <= 0.f)
        return;
    struct OpacityScope {
        float saved;
        explicit OpacityScope(float value) : saved(FrSetSceneOpacity(value)) {}
        ~OpacityScope() {
            FrSetSceneOpacity(saved);
        }
    } opacityScope(opacity);

    // Draw the model
    if (!RenderObjectModel(&obj->body.Centre.WMatrix, &obj->body.Centre.Pos,
                           &LevelModel[obj->DefaultModel].Model, obj->EnvRGB, obj->EnvOffsetX,
                           obj->EnvOffsetY, obj->EnvScale, obj->renderflag, FALSE))
        return; // $MODIFICATION jedl - if RenderObjectModel returns false, the visibility tests failed, so we
                // should not draw the quad below

    // GPU near-plane clipping, matching the large track-selection screen.
    screen->Poly.Tpage = gCurrentScreenTPage;
    extern void FrDrawWorldScreen(FrVector3*, VERTEX_TEX1*, long, long, long);
    FrDrawWorldScreen(screen->Poly.Pos, screen->Poly.Verts, screen->Poly.VertNum, screen->Poly.Tpage, FALSE);
}
void ClockHandler(OBJECT* obj) {
    OBJECT_CLOCK_OBJ* clock = (OBJECT_CLOCK_OBJ*)obj->Data;

    clock->LargeHandAngle += TimeStep;
    clock->SmallHandAngle += TimeStep / 60;
    clock->DiscAngle -= TimeStep / 6;
}
static long InitClock(OBJECT* obj, FrObjectInitArg* flags) {
    OBJECT_CLOCK_OBJ* clock = (OBJECT_CLOCK_OBJ*)obj->Data;

    // set default model
    clock->BodyModel = LoadOneLevelModel(LEVEL_MODEL_CLOCKBODY, TRUE, obj->renderflag, 0);
    clock->SmallHandModel = LoadOneLevelModel(LEVEL_MODEL_CLOCKHANDSMALL, TRUE, obj->renderflag, 0);
    clock->LargeHandModel = LoadOneLevelModel(LEVEL_MODEL_CLOCKHANDLARGE, TRUE, obj->renderflag, 0);
    clock->DiscModel = LoadOneLevelModel(LEVEL_MODEL_CLOCKDISC, TRUE, obj->renderflag, 0);
    obj->renderflag.envmap = FALSE;
    obj->renderflag.envgood = TRUE;
    obj->EnvRGB = 0xA0A0A0;

    // render handler
    obj->renderhandler = (RENDER_HANDLER)RenderClock;

    // ai handler
    obj->aihandler = (AI_HANDLER)ClockHandler;

    // Init data
    clock->LargeHandAngle = ZERO;
    clock->SmallHandAngle = ZERO;
    clock->DiscAngle = ZERO;

    // No collision
    obj->CollType = COLL_TYPE_NONE;
    obj->body.CollSkin.AllowObjColls = FALSE;
    obj->body.CollSkin.AllowWorldColls = FALSE;

    return TRUE;
}
static long InitCup(OBJECT* obj, FrObjectInitArg* flags) {
    OBJECT_CUP_OBJ* cup = (OBJECT_CUP_OBJ*)obj->Data;

    // Cup type and model
    cup->Type = flags[0];
    Assert((cup->Type >= 0) && (cup->Type < 4));

    obj->DefaultModel = LoadOneLevelModel(LEVEL_MODEL_CUP1 + cup->Type, TRUE, obj->renderflag, 0);
    if (obj->DefaultModel == -1)
        return FALSE;

    // Render stuff
    obj->renderflag.envmap = FALSE;
    obj->renderflag.envgood = TRUE;
    obj->renderflag.reflect = TRUE;
    obj->EnvRGB = 0xffffff;
    obj->renderhandler = (RENDER_HANDLER)DrawCup;

    // No collision
    obj->CollType = COLL_TYPE_NONE;
    obj->body.CollSkin.AllowObjColls = FALSE;
    obj->body.CollSkin.AllowWorldColls = FALSE;

    return TRUE;
}
REGISTER_OBJECT(OBJECT_TYPE_CLOCK, InitClock, sizeof(OBJECT_CLOCK_OBJ));
REGISTER_OBJECT(OBJECT_TYPE_CUP, InitCup, sizeof(OBJECT_CUP_OBJ));
