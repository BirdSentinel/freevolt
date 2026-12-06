#include "system/fr_system_asset_scope.h"
#include <cmath>
#include <array>
#include <filesystem>
#include <string>
#include <stdexcept>
#include "platform/fr_platform_engine_compat.h"
#include "render/fr_render_frame.h"
#include "system/fr_system_engine_headers.h"
#undef bool

namespace {
std::array<FrTexture*, 6> skyTextures{};
FrTexture* cloudTexture = nullptr;
const char* skyDirs[] = {"ship1", "ship2", "wild_west1", "nhood1", "roof"};
const char* skyNames[] = {"sky_ft.bmp", "sky_rt.bmp", "sky_bk.bmp", "sky_lt.bmp", "sky_tp.bmp", "sky_bt.bmp"};
std::filesystem::path asset(const char* leaf, const std::filesystem::path& fallback) {
    const auto request = std::string("gfx/") + leaf;
    const auto scoped = FrResolveAsset(request.c_str());
    if (scoped != request)
        return scoped;
    const auto level = std::filesystem::path(CurrentLevelInfo.szDir);
    const auto custom = level / "custom" / leaf;
    if (std::filesystem::exists(custom))
        return custom;
    const auto local = level / leaf;
    if (std::filesystem::exists(local))
        return local;
    return fallback;
}
fr::VulkanBatch skyBatch(FrTexture* texture, const FrMatrix3& view, bool clouds) {
    fr::VulkanBatch batch{};
    batch.texture = texture->id;
    batch.depthTest = clouds;
    batch.depthWrite = false;
    batch.blend = 0;
    batch.cull = 0;
    batch.wrap = false;
    batch.alphaRef = clouds ? 248.f / 255.f : 0.f;
    batch.alphaModulate = 0;
    // Direction vectors: omit camera translation. Let Vulkan clip triangles
    // in homogeneous coordinates rather than divide behind-camera corners.
    float cameraValues[20]{};
    for (int a = 0; a < 3; ++a)
        for (int k = 0; k < 3; ++k)
            cameraValues[a * 4 + k] = view.m[k * 3 + a];
    cameraValues[12] = RenderSettings.GeomCentreX;
    cameraValues[13] = RenderSettings.GeomCentreY;
    cameraValues[14] = .99999f;
    cameraValues[15] = 0;
    cameraValues[19] = 0;
    batch.camera = FrStoreCamera(cameraValues);
    return batch;
}
void quad(const FrVector3* pos, float u, float v, float size, const fr::VulkanBatch& batch) {
    fr::VulkanVertex c[4]{};
    for (int i = 0; i < 4; ++i) {
        c[i].x = pos[i].v[X];
        c[i].y = pos[i].v[Y];
        c[i].z = pos[i].v[Z];
        c[i].rgba = 0xffffffff;
        c[i].u = u + ((i == 1 || i == 2) ? size : 0);
        c[i].v = v + (i >= 2 ? size : 0);
    }
    fr::VulkanVertex triangles[] = {c[0], c[1], c[2], c[0], c[2], c[3]};
    FrSubmitNativeTriangles(triangles, 6, batch);
}
} // namespace
void FrClearSky() {
    Skybox = FALSE;
    for (auto*& texture : skyTextures) {
        if (texture)
            texture->Release();
        texture = nullptr;
    }
    if (cloudTexture)
        cloudTexture->Release();
    cloudTexture = nullptr;
}
long FrLoadSkybox(long type) {
    for (auto*& texture : skyTextures) {
        if (texture)
            texture->Release();
        texture = nullptr;
    }
    Skybox = FALSE;
    if (type < 0 || type >= long(std::size(skyDirs)))
        return FALSE;
    // Resolve the complete set first: never retain a previous level's face.
    std::array<std::filesystem::path, 6> paths;
    for (int i = 0; i < 6; ++i) {
        paths[i] = asset(skyNames[i], std::filesystem::path("levels") / skyDirs[type] / skyNames[i]);
        if (!std::filesystem::exists(paths[i])) {
            printf("Skybox missing: %s\n", paths[i].string().c_str());
            return FALSE;
        }
    }
    try {
        for (int i = 0; i < 6; ++i)
            skyTextures[i] = FrLoadBitmapTexture(paths[i].string().c_str(), nullptr, false, false);
    } catch (...) {
        for (auto*& texture : skyTextures) {
            if (texture)
                texture->Release();
            texture = nullptr;
        }
        throw;
    }
    printf("Skybox loaded: %s (%ld)\n", paths[0].parent_path().string().c_str(), type);
    return TRUE;
}
void FrLoadClouds() {
    if (cloudTexture)
        cloudTexture->Release();
    cloudTexture = nullptr;
    // Rooftops uses the night atlas, including its larger moon. Resolve a
    // matching custom override, not the unrelated daylight atlas filename.
    const auto level = std::filesystem::path(CurrentLevelInfo.szDir).filename().string();
    const char* name = level == "roof" ? "clouds2.bmp" : "clouds.bmp";
    const auto path = asset(name, std::filesystem::path("gfx") / name);
    cloudTexture = FrLoadBitmapTexture(path.string().c_str(), nullptr, false, true);
}
void FrRenderSkybox() {
    if (!skyTextures[0])
        return;
    extern FrVector3 SkyboxVerts[];
    extern long SkyboxIndex[6][4];
    FrMatrix3 gravity{}, view;
    gravity.mv[U] = FLD_GravityVector;
    SetVector(&gravity.mv[R], gravity.m[UY], -gravity.m[UX], 0);
    NormalizeVector(&gravity.mv[R]);
    CrossProduct(&gravity.mv[R], &gravity.mv[U], &gravity.mv[L]);
    CrossProduct(&gravity.mv[U], &gravity.mv[L], &gravity.mv[R]);
    MulMatrix(&ViewMatrixScaled, &gravity, &view);
    for (int i = 0; i < 6; ++i) {
        FrVector3 corners[4];
        for (int j = 0; j < 4; ++j)
            corners[j] = SkyboxVerts[SkyboxIndex[i][j]];
        quad(corners, 0, 0, 1, skyBatch(skyTextures[i], view, false));
    }
}
void FrRenderClouds(OBJECT* object) {
    if (!cloudTexture || Camera[CameraCount].SpecialFog)
        return;
    auto* clouds = static_cast<CLOUDS_OBJ*>(object->Data);
    const auto batch = skyBatch(cloudTexture, ViewMatrixScaled, true);
    for (int i = 0; i < CLOUD_NUM; ++i) {
        const auto& cloud = clouds->Cloud[i];
        if (cloud.Radius <= 0)
            continue;
        // Keep the engine cloud positions, types and atlas coordinates. Clip the
        // actual quad on the GPU, including clouds crossing the camera plane.
        quad(cloud.Pos, float(cloud.Type & 1) * .5f + 1.f / 256.f, float(cloud.Type & 2) * .25f + 1.f / 256.f,
             126.f / 256.f, batch);
    }
}

void FrTestSky(fr::VulkanRenderer& renderer) {
    const auto oldLevel = CurrentLevelInfo;
    const FrVector3 oldGravity = FLD_GravityVector;
    FLD_GravityVector = DownVec;
    auto render = [&](float yaw, float pitch, OBJECT* cloud) {
        FrMatrix3 camera;
        RotMatrixZYX(&camera, pitch, yaw, 0);
        SetViewport(0, 0, 640, 480, 320);
        SetCameraView(&camera, &ZeroVector, 0);
        FrBeginGraphics(renderer);
        FrSetBackgroundColor(0xff00ff);
        FrSetUiRendering(0);
        FrRenderSkybox();
        if (cloud)
            FrRenderClouds(cloud);
        FrFlushGraphics();
        return renderer.readback();
    };
    extern void FrRegisterRaceObjects();
    FrRegisterRaceObjects();
    strcpy(CurrentLevelInfo.szDir, "levels/garden1");
    for (unsigned seed = 0; seed < 128; ++seed) {
        srand(seed);
        CLOUDS_OBJ generated;
        memset(&generated, 0xcd, sizeof generated);
        OBJECT object{};
        object.Data = &generated;
        object.body.Centre.WMatrix = Identity;
        FrObjectInitArg flags[4]{};
        if (!ObjInitData[OBJECT_TYPE_CLOUDS].InitFunc(&object, flags))
            throw std::runtime_error("Cloud initialization failed");
        int count = 0;
        for (const auto& cloud : generated.Cloud) {
            if (cloud.Radius == 0) {
                CLOUD empty{};
                if (memcmp(&cloud, &empty, sizeof empty))
                    throw std::runtime_error("Unused cloud retained previous level geometry");
                continue;
            }
            if (cloud.Radius < 0 || cloud.Radius > 300 || cloud.Type < 0 || cloud.Type > 3)
                throw std::runtime_error("Uninitialized cloud rendered");
            for (const auto& corner : cloud.Pos)
                for (float value : corner.v)
                    if (!std::isfinite(value) || fabs(value) > 2000)
                        throw std::runtime_error("Exploded cloud geometry");
            ++count;
        }
        if (count < 1)
            throw std::runtime_error("No clouds generated");
    }
    std::array<std::vector<unsigned char>, 3> reference;
    const char* levels[] = {"nhood1", "roof", "pmt_cranegap"};
    const int types[] = {3, 4, 3};
    for (int pass = 0; pass < 3; ++pass)
        for (int level = 0; level < 3; ++level) {
            FrClearSky();
            sprintf(CurrentLevelInfo.szDir, "levels/%s", levels[level]);
            if (!FrLoadSkybox(types[level]))
                throw std::runtime_error("Sky test could not load all six faces");
            auto pixels = render(.08f, -.08f, nullptr);
            if (pass == 0)
                reference[level] = pixels;
            else if (pixels != reference[level])
                throw std::runtime_error("Sky changed after level transition");
            // Poison every old shared slot. The private sky must remain identical.
            std::array<FrTexture*, 8> saved{};
            const unsigned char red[] = {255, 0, 0, 255};
            auto* poison = FrCreateTexture(1, 1, red, false);
            for (int i = 0; i < 8; ++i) {
                saved[i] = TexInfo[TPAGE_MISC1 + i].Texture;
                TexInfo[TPAGE_MISC1 + i].Texture = poison;
            }
            const auto isolated = render(.08f, -.08f, nullptr);
            for (int i = 0; i < 8; ++i)
                TexInfo[TPAGE_MISC1 + i].Texture = saved[i];
            poison->Release();
            if (isolated != pixels)
                throw std::runtime_error("Shared texture slots overwrote sky");
            if (pass == 0)
                for (int y = 0; y < 16; ++y)
                    for (int p = -1; p <= 1; ++p) {
                        auto frame = render(y / 16.f, p * .23f, nullptr);
                        for (size_t i = 0; i < frame.size(); i += 4)
                            if (frame[i] == 255 && frame[i + 1] == 0 && frame[i + 2] == 255)
                                throw std::runtime_error("Sky clipping left a hole in the viewport");
                    }
        }
    if (reference[0] == reference[1])
        throw std::runtime_error("Rooftops reused daylight sky");
    // Exercise cloud alpha and shared-slot independence with a visible atlas quad.
    FrClearSky();
    strcpy(CurrentLevelInfo.szDir, "levels/garden1");
    FrLoadClouds();
    CLOUDS_OBJ data{};
    OBJECT object{};
    object.Data = &data;
    Camera[CameraCount].SpecialFog = FALSE;
    data.Cloud[0].Radius = 500;
    data.Cloud[0].Pos[0] = {{-400, -300, 500}};
    data.Cloud[0].Pos[1] = {{400, -300, 500}};
    data.Cloud[0].Pos[2] = {{400, 300, 500}};
    data.Cloud[0].Pos[3] = {{-400, 300, 500}};
    auto clouds = render(0, 0, &object);
    size_t opaque = 0, transparent = 0;
    for (size_t i = 0; i < clouds.size(); i += 4) {
        if (clouds[i] == 255 && clouds[i + 1] == 0 && clouds[i + 2] == 255)
            ++transparent;
        else
            ++opaque;
    }
    if (opaque < 1000 || transparent < 1000)
        throw std::runtime_error("Cloud cutout alpha missing");
    auto* saved = TexInfo[TPAGE_MISC1].Texture;
    TexInfo[TPAGE_MISC1].Texture = nullptr;
    auto isolated = render(0, 0, &object);
    TexInfo[TPAGE_MISC1].Texture = saved;
    if (clouds != isolated)
        throw std::runtime_error("Loading screen slot overwrote clouds");
    if (FrLoadSkybox(99))
        throw std::runtime_error("Invalid sky type accepted");
    FrClearSky();
    CurrentLevelInfo = oldLevel;
    FLD_GravityVector = oldGravity;
    puts("PASS sky: 128 poisoned-memory cloud seeds, nine reloads, day/night/custom assets, 144 camera "
         "orientations, shared-slot isolation, cloud cutouts");
}
