#include "system/fr_system_asset_scope.h"
#include <filesystem>
#include <stdexcept>
#include <string>
#include "platform/fr_platform_engine_compat.h"
#include "render/fr_render_frame.h"
#include "system/fr_system_engine.h"
#include "system/fr_system_globals.h"
#include "level/fr_level_catalogue.h"
#include "math/fr_math_geometry.h"
#include "render/fr_render_pipeline.h"
#include "render/fr_render_objects.h"
#include "render/fr_render_textures.h"
#include "render/fr_render_models.h"
#include "render/fr_render_lighting.h"
#include "camera/fr_camera_camera.h"
#include "render/fr_render_mirrors.h"
#include "render/fr_render_visibility.h"
#include "object/fr_object_factory.h"
#include "ui/fr_ui_title_screen.h"
int gTrackScreenLevelNum = 0;
long gCurrentScreenTPage = TPAGE_MISC1;
long FxTextureSet = 0;
void FreeOneTexture(int page) {
    if (TexInfo[page].Texture)
        TexInfo[page].Texture->Release();
    TexInfo[page].Texture = nullptr;
}
bool LoadTextureClever(char* filename, int page, long width, long height, long stage, long set, long mip) {
    std::string path = FrPortableAssetPath(filename);
    FreeOneTexture(page);
    // The HUD atlas is often displayed far below its source resolution. Keep
    // alpha-weighted mipmaps so high-resolution glyph edges remain smooth.
    auto* texture = FrLoadBitmapTexture(path.c_str(), nullptr, false, true, page == TPAGE_FONT);
    strncpy(TexInfo[page].File, filename, MAX_TPAGE_FILENAME - 1);
    TexInfo[page].File[MAX_TPAGE_FILENAME - 1] = 0;
    TexInfo[page].Texture = texture;
    TexInfo[page].Active = TRUE;
    TexInfo[page].Width = texture->width;
    TexInfo[page].Height = texture->height;
    RenderTP = -2;
    return TRUE;
}
void FlushPolyBuckets() {
    // The Vulkan adapter copies each submitted primitive immediately into its frame batch.
    RenderTP = -2;
}
bool RenderObjectModel(FrMatrix3* mat, FrVector3* pos, MODEL* model, long rgb, REAL x, REAL y, REAL scale,
                       renderflags flags, long scaled) {
    short modelFlags = MODEL_PLAIN;
    float radius = model->Radius;
    if (scaled)
        for (int i = 0; i < 3; ++i) {
            float r = Length(&mat->mv[i]) * model->Radius;
            if (r > radius)
                radius = r;
        }
    BOUNDING_BOX box{pos->v[0] - radius, pos->v[0] + radius, pos->v[1] - radius,
                     pos->v[1] + radius, pos->v[2] - radius, pos->v[2] + radius};
    if (TestObjectVisiboxes(&box))
        return FALSE;
    float z;
    if (TestSphereToFrustum(pos, radius, &z) == SPHERE_OUT)
        return FALSE;
    if (flags.envmap) {
        SetEnvStatic(pos, mat, rgb, x, y, scale);
        modelFlags |= MODEL_ENV;
    }
    if (flags.envgood) {
        SetEnvGood(rgb, x, y, scale);
        modelFlags |= MODEL_ENVGOOD;
    }
    if (flags.light && CheckObjectLight(pos, &box, model->Radius)) {
        AddModelLight(model, pos, mat);
        modelFlags |= MODEL_LIT;
    }
    if (flags.reflect && RenderSettings.Mirror && GetMirrorPlane(pos) && ViewCameraPos.v[Y] < MirrorHeight)
        modelFlags |= MODEL_MIRROR;
    if (flags.glare)
        modelFlags |= MODEL_GLARE;
    DrawModel(model, mat, pos, modelFlags);
    return TRUE;
}
void RenderObject(OBJECT* obj) {
    if (obj->DefaultModel != -1)
        obj->renderflag.visible |= RenderObjectModel(
            &obj->body.Centre.WMatrix, &obj->body.Centre.Pos, &LevelModel[obj->DefaultModel].Model,
            obj->EnvRGB, obj->EnvOffsetX, obj->EnvOffsetY, obj->EnvScale, obj->renderflag, FALSE);
}
