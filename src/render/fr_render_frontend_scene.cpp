#include "object/fr_object_train_route.h"
#include "render/fr_render_canvas.h"
#include "render/fr_render_frame_worker.h"
#include "system/fr_system_asset_scope.h"
#include "render/fr_render_frontend_scene.h"
#include "race/fr_race_split_screen.h"
#include "render/fr_render_scene_visibility.h"
#include "render/fr_render_distance.h"
#include "render/fr_render_depth_sort.h"
#include <filesystem>
#include <fstream>
#include <sstream>
#include <vector>
#include <array>
#include <set>
#include <map>
#include <string>
#include <stdexcept>
#include <cmath>
#include <algorithm>
#include <numeric>
#include <ppl.h>
#include <cstdlib>
#include <chrono>
#include "platform/fr_platform_engine_compat.h"
#include "render/fr_render_frame.h"
#include "system/fr_system_engine.h"
#include "math/fr_math_geometry.h"
#include "camera/fr_camera_camera.h"
#include "camera/fr_camera_photo.h"
#include "render/fr_render_pipeline.h"
#include "system/fr_system_graphics_device.h"
#include "render/fr_render_models.h"
#include "system/fr_system_timing.h"
#include "render/fr_render_lighting.h"
#include "render/fr_render_world.h"
#include "render/fr_render_mirrors.h"
#include "render/fr_render_visibility.h"
#include "object/fr_object_factory.h"
extern long EnvPer;
REAL ModelGhostSineOffset = 0, ModelGhostSinePos = 0, ModelGhostFadeMul = 0;

static bool unmirrorModels = false;
static FrVector3 unmirrorNormal{}, unmirrorOrigin{};
FrUnmirrorModelScope::FrUnmirrorModelScope(const void* matrix, const void* position) {
    wasActive = unmirrorModels;
    for (int i = 0; i < 3; ++i) {
        previous[i] = unmirrorNormal.v[i]; previous[i + 3] = unmirrorOrigin.v[i];
    }
    unmirrorModels = GameSettings.Mirrored != 0;
    if (unmirrorModels) {
        unmirrorNormal = static_cast<const FrMatrix3*>(matrix)->mv[R];
        NormalizeVec(&unmirrorNormal);
        unmirrorOrigin = *static_cast<const FrVector3*>(position);
    }
}
FrUnmirrorModelScope::~FrUnmirrorModelScope() {
    unmirrorModels = wasActive != 0;
    for (int i = 0; i < 3; ++i) {
        unmirrorNormal.v[i] = previous[i]; unmirrorOrigin.v[i] = previous[i + 3];
    }
}
static void CounterReflect(FrVector3& vector) {
    float distance = 0;
    for (int i = 0; i < 3; ++i) distance += vector.v[i] * unmirrorNormal.v[i];
    for (int i = 0; i < 3; ++i) vector.v[i] -= 2.f * distance * unmirrorNormal.v[i];
}
static float modelDeformation[8]{};
void FrSetModelDeformation(const FrVector3* centre, float reach, float kind, float a, float b) {
    // Composed effects retain the original CPU path. Keep CPU positions for
    // exact polygon sorting/culling; the GPU consumes the undeformed mesh.

    std::copy(centre->v, centre->v + 3, modelDeformation);
    modelDeformation[3] = reach;
    modelDeformation[4] = kind;
    modelDeformation[5] = a;
    modelDeformation[6] = b;
}
void FrApplyFileLight(MODEL*, LIGHT*);

#undef bool
namespace {
// Disk layout from PC world.h, model.h and instance.h, never engine GPU caches.
struct DiskVertex {
    float x, y, z, nx, ny, nz;
};
struct DiskPoly {
    short type, page;
    unsigned short index[4];
    unsigned long color[4];
    float uv[4][2];
};
struct DiskCube {
    float bounds[10];
    short polygons, vertices;
};
struct DiskModel {
    short polygons, vertices;
};
struct DiskInstance {
    char name[9];
    unsigned char rgb[3];
    unsigned long env;
    unsigned char priority, flags, pad[2];
    float lod;
    FrVector3 position;
    FrMatrix3 matrix;
};
static_assert(sizeof(DiskPoly) == 60 && sizeof(DiskCube) == 44 && sizeof(DiskInstance) == 72);
struct Reader {
    std::ifstream file;
    std::string name;
    explicit Reader(const std::filesystem::path& p)
        : file(FrResolveAsset(p.string().c_str()), std::ios::binary), name(p.string()) {
        if (!file)
            throw std::runtime_error("Cannot open " + name);
    }
    template <class T> T get() {
        T v{};
        file.read(reinterpret_cast<char*>(&v), sizeof(v));
        if (!file)
            throw std::runtime_error("Truncated asset " + name);
        return v;
    }
};
struct Vertex {
    FrVector3 p, n;
    float u, v;
    float c[4];
    float mirrorFog = 0;
};
struct Face {
    Vertex v[4];
    int count, page;
    unsigned flags;
    bool fileLit = false, instance = false, reflection = false, wrap = false, noMirror = false,
         environment = false, envCoverage = false, unmirrored = false, worldEnvironment = false;
    float mirrorHeight = 0;
    FrTexture* texture = nullptr;
    unsigned geometry = 0, first = 0, gpu = UINT32_MAX;
    std::shared_ptr<const fr::VulkanModelParams> model;
};
struct ModelCorner {
    FrVector3 local{};
    DWORD base = 0;
    unsigned vertex = 0;
};
static std::vector<std::array<ModelCorner, 4>> modelCorners;
struct ClipVertex {
    float x, y, z, u, v, c[4];
    float vertFog = 0;
};
struct ScreenVertex {
    float x, y, z, rhw;
    DWORD color, specular;
    float u, v;
};
DWORD color(const float* c) {
    DWORD result = 0;
    for (int k = 0; k < 4; ++k)
        result |= DWORD(std::clamp(c[k], 0.f, 255.f)) << (k * 8);
    return result;
}
// Match Vulkan's winding test before expanding a triangle into the upload
// stream. Reflection reverses winding; double-sided surfaces are retained.
#pragma float_control(precise, on, push)
static __declspec(noinline) void faceNormals(const Face& face, FrVector3* normals) {
    FrVector3 a, b;
    SubVector(&face.v[1].p, &face.v[0].p, &a);
    SubVector(&face.v[2].p, &face.v[0].p, &b);
    VecCrossVec(&a, &b, &normals[0]);
    if (face.count == 4) {
        a = b;
        SubVector(&face.v[3].p, &face.v[0].p, &b);
        VecCrossVec(&a, &b, &normals[1]);
    }
}
static __declspec(noinline) bool polygonBackFacing(const FrVector3& origin, const FrVector3* normals,
                                                   bool quad, bool reversed, const FrVector3& camera) {
    float side[2]{};
    for (int n = 0; n < (quad ? 2 : 1); ++n)
        for (int k = 0; k < 3; ++k)
            side[n] += normals[n].v[k] * (camera.v[k] - origin.v[k]);
    if (!quad) side[1] = side[0];
    return reversed ? (side[0] < 0 && side[1] < 0) : (side[0] > 0 && side[1] > 0);
}
#pragma float_control(pop)
bool backFacing(const Face& face) {
    if (face.flags & POLY_DOUBLE) return false;
    FrVector3 normals[2]{};
    faceNormals(face, normals);
    const bool reversed = (face.reflection != face.unmirrored) != (GameSettings.Mirrored != 0);
    return polygonBackFacing(face.v[0].p, normals, face.count == 4, reversed, ViewCameraPos);
}
} // namespace
// Immutable draw data: no polygon traversal/material decoding on cache hits.
struct PreparedFace {
    fr::VulkanBatch batch{};
    FrVector3 centre{}, origin{}, normal[2]{};
    unsigned flags = 0;
    bool reflection = false, quad = false, underlay = false, worldEnvironment = false;
    bool backFacing(const FrVector3& cameraPosition, bool mirrored) const {
        if (flags & POLY_DOUBLE)
            return false;
        return polygonBackFacing(origin, normal, quad, reflection != mirrored, cameraPosition);
    }
};
struct RetainedCube {
    unsigned environmentGeometry = 0, environmentFaceCount = 0;
    size_t environmentLightRevision = 0;
    std::vector<fr::VulkanBatch> environmentBatches;
    std::shared_ptr<fr::VulkanModelParams> environmentModel;
    std::shared_ptr<fr::VulkanModelParams> worldModel;
    size_t worldLightRevision = 0;
    std::shared_ptr<const fr::VulkanModelParams> modelOwner;
    unsigned geometry = 0;
    std::vector<fr::VulkanBatch> opaque;
    std::vector<PreparedFace> opaqueFacing;
    std::vector<Face> transparent, environmentFaces;
    std::shared_ptr<const std::vector<PreparedFace>> transparentSnapshot;
    struct TransparentView {
        std::array<float, 7> transparentView{};
        bool transparentViewValid = false, transparentMirrored = false;
        std::vector<std::pair<uint32_t, float>> visibleTransparent;
        unsigned visibleReflections = 0, visibleSemitrans = 0;
    };
    // Instance meshes are shared, but their visibility/depth cache is per camera.
    mutable std::array<TransparentView, 4> transparentViews;
    std::vector<unsigned char> environmentKey;
    std::vector<std::array<long, 3>> lightColors;
    VISIMASK visibility{};
    long lit = 0, mirror = 0, mirrorType = 0, mirrorAlpha = 0;
    DWORD fog = 0;
    float fogStart = 0, fogMul = 0;
    bool belowMirror = false;
    size_t reflections = 0;
    bool classified = false, transparentEnvironment = false;
    unsigned transparentEnvironmentTexture = 0;
    unsigned transparentEnvironmentFaces = 0;
    bool allOpaque = true, deformationGeometry = false;
    bool unavailable = false;
    size_t lightingRevision = 0;
    size_t colorRevision = 0;
    char lightingResult = 0;
    std::vector<int> environmentPolygons;
    std::vector<size_t> order;
    void clear() {
        FrDestroyGeometry(environmentGeometry);
        environmentGeometry = 0;
        environmentBatches.clear();
        environmentModel.reset();
        environmentLightRevision = 0;
        FrDestroyGeometry(geometry);
        geometry = 0;
        opaque.clear();
        opaqueFacing.clear();
        transparent.clear();
        transparentSnapshot.reset();
        for (auto& view : transparentViews) view = {};
        modelOwner.reset();
        environmentFaces.clear();
        environmentKey.clear();
    }
};
struct RetainedModel {
    std::vector<unsigned char> key;
    std::vector<std::array<long, 3>> lighting;
    size_t lightRevision = 0;
    RetainedCube base, reflection, environment;
    bool ready = false, disabled = false;
    void clear() {
        base.clear();
        reflection.clear();
        environment.clear();
        base.order.clear();
        reflection.order.clear();
        environment.order.clear();
        ready = false;
    }
};
static std::map<std::pair<MODEL*, POLY_RGB*>, RetainedModel> retainedModels;
struct LocalModelCache {
    std::vector<unsigned char> key;
    std::vector<int> texturePages;
    const MODEL_POLY* materialPolygons = nullptr;
    size_t materialRevision = 0;
    int materialPolygonCount = 0;
    std::shared_ptr<const std::vector<std::array<float, 8>>> attributes;
    unsigned geometry = 0, environmentGeometry = 0;
    std::vector<fr::VulkanBatch> base, environment, reflection;
    bool ready = false, disabled = false;
};
static std::map<std::pair<MODEL*, POLY_RGB*>, LocalModelCache> localModels;
static unsigned modelHits = 0, modelMisses = 0, modelDisabled = 0, modelDraws = 0;
struct InstanceMeshSnapshot {
    std::vector<unsigned char> key;
    size_t frame = 0, revision = 0;
};
static std::map<MODEL*, InstanceMeshSnapshot> instanceMeshSnapshots;
static size_t instanceDrawFrame = 0;
static size_t staticInstanceRevision = 1;
static size_t fixedLightsRevision = 1;
size_t FrFixedLightsRevision() {
    return fixedLightsRevision;
}
void FrInvalidateStaticInstances() {
    ++staticInstanceRevision;
}
size_t FrStaticInstanceRevision() {
    return staticInstanceRevision;
}
// Bound first-use device allocations while moving into new parts of a track.
// Deferred entries are rendered normally and can be promoted on a later frame.
static unsigned cacheCreationsRemaining = 32;
static void clearModelGeometry() {
    for (auto& pair : retainedModels)
        pair.second.clear();
    retainedModels.clear();
    instanceMeshSnapshots.clear();
    for (auto& pair : localModels) {
        FrDestroyGeometry(pair.second.geometry);
        FrDestroyGeometry(pair.second.environmentGeometry);
    }
    localModels.clear();
}
// Long views can contain thousands of tiny static meshes. Keep their base
// colours and textures in spatial groups, with one depth key per material run.
struct DistantCell {
    std::vector<unsigned> cubes;
    VISIMASK visibility = 0, polygonMasks = 0;
    FrVector3 centre{};
    float radius = 0;
    unsigned geometry = 0;
    bool active = false, unavailable = false;
    std::vector<fr::VulkanBatch> solids, overlays;
};
struct DistantScene {
    std::vector<DistantCell> cells;
    std::vector<int> membership;
    DWORD fog = 0;
    float start = 0, scale = 0;
    void clear() {
        for (auto& cell : cells)
            if (cell.geometry) FrDestroyGeometry(cell.geometry);
        cells.clear();
        membership.clear();
    }
};
struct FrontendScene::Data {
    DistantScene distant;
    fr::VisibilityTree visibilityTree;
    std::vector<unsigned> visibleCubes;
    size_t visibilityCount = 0;
    std::array<unsigned, TPAGE_WORLD_NUM> textureIds{};
    WORLD* originalWorld = nullptr;
    std::vector<Face> faces, reflections, unlitIntroFaces;
    // Visibility and transparent ordering belong to a viewport. Alternating
    // split cameras must not evict one another's retained world geometry.
    std::array<std::vector<RetainedCube>, 4> viewCubes;
    std::vector<LIGHT> lights;
    size_t lightingRevision = 1;
    std::array<FrTexture*, TPAGE_WORLD_NUM> textures{};
    size_t instances = 0;
    void clearGeometry() {
        distant.clear();
        visibilityTree.clear();
        visibilityCount = 0;
        for (auto& cubes : viewCubes) {
            for (auto& c : cubes) c.clear();
            cubes.clear();
        }
        lights.clear();
        ++lightingRevision;
        clearModelGeometry();
    }
    ~Data() {
        clearGeometry();
        for (auto* t : textures)
            if (t)
                t->Release();
    }
};
// Animated track models share the track atlas, not the global car/UI pages.
static const std::array<FrTexture*, TPAGE_WORLD_NUM>* trackTextures = nullptr;
static std::set<MODEL*> trackModels;
void FrRegisterTrackModel(MODEL* model, bool add) {
    if (add)
        trackModels.insert(model);
    else
        trackModels.erase(model);
}
void FrCheckTrackModelTextures(MODEL* model) {
    if (!trackModels.count(model) || !trackTextures)
        throw std::runtime_error("Animated track model lost its texture domain");
    for (int i = 0; i < model->PolyNum; ++i) {
        int page = model->PolyPtr[i].Tpage;
        if (page >= 0 && page < TPAGE_WORLD_NUM && !(*trackTextures)[page])
            throw std::runtime_error("Missing animated track texture");
    }
}
FrontendScene::FrontendScene() : data(new Data) {}
FrontendScene::~FrontendScene() {
    if (trackTextures == &data->textures)
        trackTextures = nullptr;
}
void FrontendScene::clear() {
    if (trackTextures == &data->textures)
        trackTextures = nullptr;
    data = std::make_unique<Data>();
}
size_t FrontendScene::polygonCount() const {
    return data->faces.size();
}
size_t FrontendScene::instanceCount() const {
    return data->instances;
}
void FrontendScene::load(const char* directory, const char* basename) {
    auto next = std::make_unique<Data>();
    std::filesystem::path dir(directory);
    std::string stem = basename ? basename : dir.filename().string();
    auto mesh = [&](Reader& r, int np, int nv, const FrMatrix3* matrix, const FrVector3* position) {
        if (np < 0 || nv < 0)
            throw std::runtime_error("Invalid mesh counts: " + r.name);
        std::vector<DiskPoly> polys;
        std::vector<DiskVertex> verts;
        for (int i = 0; i < np; ++i)
            polys.push_back(r.get<DiskPoly>());
        for (int i = 0; i < nv; ++i)
            verts.push_back(r.get<DiskVertex>());
        for (const auto& p : polys) {
            Face f{};
            f.count = (p.type & 1) ? 4 : 3;
            f.page = p.page;
            f.flags = p.type;
            f.fileLit = true;
            f.instance = matrix != nullptr;
            for (int j = 0; j < f.count; ++j) {
                if (p.index[j] >= nv)
                    throw std::runtime_error("Invalid vertex index: " + r.name);
                auto& src = verts[p.index[j]];
                FrVector3 v = {{src.x, src.y, src.z}};
                if (!std::isfinite(src.x) || !std::isfinite(src.y) || !std::isfinite(src.z))
                    throw std::runtime_error("Invalid position: " + r.name);
                if (matrix) {
                    FrMatrix3 m = *matrix;
                    FrVector3 pos = *position;
                    RotTransVector(&m, &pos, &v, &f.v[j].p);
                } else
                    f.v[j].p = v;
                FrVector3 normal = {{src.nx, src.ny, src.nz}};
                if (matrix) {
                    FrMatrix3 m = *matrix;
                    RotVector(&m, &normal, &f.v[j].n);
                } else
                    f.v[j].n = normal;
                f.v[j].u = p.uv[j][0];
                f.v[j].v = p.uv[j][1];
                for (int k = 0; k < 4; ++k)
                    f.v[j].c[k] = float((p.color[j] >> (k * 8)) & 255);
                if (!(p.type & 4))
                    f.v[j].c[3] = 255;
            }
            next->faces.push_back(f);
        }
    };
    Reader world(dir / (stem + ".w"));
    int cubes = world.get<int>();
    if (cubes < 0 || cubes > 20000)
        throw std::runtime_error("Invalid world cube count");
    for (int i = 0; i < cubes; ++i) {
        auto h = world.get<DiskCube>();
        mesh(world, h.polygons, h.vertices, nullptr, nullptr);
    }
    if (std::filesystem::exists(dir / (stem + ".fin"))) {
        Reader instances(dir / (stem + ".fin"));
        int count = instances.get<int>();
        if (count < 0 || count > 4096)
            throw std::runtime_error("Invalid instance count");
        for (int i = 0; i < count; ++i) {
            auto inst = instances.get<DiskInstance>();
            if (inst.flags & 2)
                continue;
            std::string name(inst.name, strnlen(inst.name, 8));
            auto path = dir / (name + ".prm");
            // PC LoadInstanceModels truncates enumerated model names to eight characters.
            if (!std::filesystem::exists(path))
                for (const auto& entry : std::filesystem::directory_iterator(dir)) {
                    auto stem = entry.path().stem().string();
                    if (entry.path().extension() == ".prm" && _strnicmp(stem.c_str(), name.c_str(), 8) == 0) {
                        path = entry.path();
                        break;
                    }
                }
            // PC installations sometimes contain a zero-byte duplicate box05; its actual model is box5.
            if (_stricmp(name.c_str(), "box05") == 0 && std::filesystem::exists(path) &&
                std::filesystem::file_size(path) == 0)
                path = dir / "box5.prm";
            size_t first = next->faces.size();
            if (!std::filesystem::is_regular_file(FrResolveAsset(path.string().c_str())))
                path = "models/error.mdl";
            Reader model(path);
            auto h = model.get<DiskModel>();
            mesh(model, h.polygons, h.vertices, &inst.matrix, &inst.position);
            ++next->instances;
            for (size_t n = first; n < next->faces.size(); ++n) {
                auto& face = next->faces[n];
                face.noMirror = (inst.flags & 4) != 0;
                face.fileLit = !(inst.flags & 8);
                if (inst.flags & 16)
                    for (int j = 0; j < face.count; ++j) {
                        face.v[j].c[0] =
                            std::clamp(face.v[j].c[0] + static_cast<signed char>(inst.rgb[2]), 0.f, 255.f);
                        face.v[j].c[1] =
                            std::clamp(face.v[j].c[1] + static_cast<signed char>(inst.rgb[1]), 0.f, 255.f);
                        face.v[j].c[2] =
                            std::clamp(face.v[j].c[2] + static_cast<signed char>(inst.rgb[0]), 0.f, 255.f);
                    }
            }
        }
    }
    // Track pages can tile beyond [0, 1], including pages used by particles.
    // Keep the addressing policy on the texture so every drawing path agrees.
    std::array<bool, TPAGE_WORLD_NUM> repeat{};
    std::ifstream info(FrResolveAsset((dir / (stem + ".inf")).string().c_str()));
    std::string line;
    while (std::getline(info, line)) {
        std::istringstream row(line);
        std::string key;
        int page, mip, addressing, colorkey;
        if (row >> key && _stricmp(key.c_str(), "TEXTUREPROPS") == 0 &&
            row >> page >> mip >> addressing >> colorkey && page >= 0 && page < TPAGE_WORLD_NUM)
            repeat[page] = addressing == 1;
    }
    for (int i = 0; i < TPAGE_WORLD_NUM; ++i) {
        std::string suffix(1, char('a' + i % 26));
        if (i >= 26)
            suffix += char('a' + i / 26 - 1);
        auto path = dir / (stem + suffix + ".bmp");
        if (std::filesystem::exists(FrResolveAsset(path.string().c_str())) ||
            std::any_of(next->faces.begin(), next->faces.end(), [i](const Face& f) { return f.page == i; })) {
            next->textures[i] = FrLoadBitmapTexture(path.string().c_str(), nullptr, false, true);
            next->textures[i]->repeat = repeat[i];
        }
    }
    for (int i = 0; i < TPAGE_WORLD_NUM; ++i)
        TexInfo[i].Texture = next->textures[i];
    for (auto& f : next->faces)
        f.texture = f.page >= 0 && f.page < TPAGE_WORLD_NUM ? next->textures[f.page] : nullptr;
    data = std::move(next);
    trackTextures = &data->textures;
}
static bool sceneFog = false;
static bool frontendTransparency = false;
static size_t reflectedFaces = 0, hiddenFaces = 0, rippleUpdates = 0, transparentFaces = 0;
void FrCheckMirrors() {
    printf("Mirror planes=%ld reflected=%zu transparent=%zu\n", MirrorPlaneNum, reflectedFaces,
           transparentFaces);
    if (!MirrorPlaneNum || !reflectedFaces || !transparentFaces)
        throw std::runtime_error("Level mirror rendering missing");
}
void FrCheckSceneRendering(long water) {
    printf("SCENE reflections=%zu hidden=%zu transparency=%zu ripple-updates=%zu\n", reflectedFaces,
           hiddenFaces, transparentFaces, rippleUpdates);
    if (!reflectedFaces || !transparentFaces)
        throw std::runtime_error("Missing reflected/transparent geometry");
    if (water) {
        if (!rippleUpdates)
            throw std::runtime_error("Water simulation did not update");
    } else if (!hiddenFaces)
        throw std::runtime_error("Visibility zones did not reject geometry");
}
struct RippleTexture {
    FrTexture* texture = nullptr;
    std::vector<unsigned char> pixels;
};
static std::array<RippleTexture, 256> rippleTextures;
void FrInitRippleTexture(RIPPLE_OBJ* ripple) {
    auto& t = rippleTextures.at(ripple->Tpage);
    if (t.pixels.empty() || ripple->Master) {
        t.pixels.assign(RIPPLE_TABLE_DIM * RIPPLE_TABLE_DIM * 4, 128);
        for (size_t i = 3; i < t.pixels.size(); i += 4)
            t.pixels[i] = 255;
    }
    if (!t.texture)
        t.texture = FrCreateDynamicTexture(RIPPLE_TABLE_DIM, RIPPLE_TABLE_DIM, t.pixels.data());
    else
        FrUpdateTexture(t.texture, t.pixels.data());
    if (TexInfo[ripple->Tpage].Texture != t.texture) {
        if (TexInfo[ripple->Tpage].Texture)
            TexInfo[ripple->Tpage].Texture->Release();
        t.texture->AddRef();
        TexInfo[ripple->Tpage].Texture = t.texture;
    }
    TexInfo[ripple->Tpage].Width = TexInfo[ripple->Tpage].Height = RIPPLE_TABLE_DIM;
    TexInfo[ripple->Tpage].Active = TRUE;
}
void FrUpdateRippleTexture(RIPPLE_OBJ* ripple) {
    auto& t = rippleTextures.at(ripple->Tpage);
    if (!t.texture)
        throw std::runtime_error("Uninitialized ripple texture");
    // Original PC finite-difference ripple solver, including its damping and atlas offsets.
    for (int y = 1; y < ripple->Height - 1; ++y)
        for (int x = 1; x < ripple->Width - 1; ++x) {
            const int i = y * RIPPLE_TABLE_DIM + x;
            auto* prev = ripple->WaterTableLast;
            auto* curr = ripple->WaterTableCurrent;
            curr[i] =
                ((prev[i - 1] + prev[i + 1] + prev[i - RIPPLE_TABLE_DIM] + prev[i + RIPPLE_TABLE_DIM]) * .5f -
                 curr[i]) *
                .95f;
            const auto brightness =
                static_cast<unsigned char>(std::clamp(long(curr[i] * 128.f + 128.f), 0L, 255L));
            const int px = x + ripple->OffsetX, py = y + ripple->OffsetY;
            if (px < 0 || py < 0 || px >= RIPPLE_TABLE_DIM || py >= RIPPLE_TABLE_DIM)
                throw std::runtime_error("Ripple atlas bounds");
            auto* dst = &t.pixels[(py * RIPPLE_TABLE_DIM + px) * 4];
            dst[0] = dst[1] = dst[2] = brightness;
            dst[3] = 255;
        }
    FrUpdateTexture(t.texture, t.pixels.data());
    ++rippleUpdates;
}
unsigned FrWorldEnvironmentFaces = 0;
struct TransparentDraw {
    float depth;
    uint32_t index;
};
static std::vector<TransparentDraw> sceneTransparent;
static std::vector<fr::VulkanBatch> transparentBatches;
static std::vector<unsigned char> transparentUnderlays;
static std::vector<std::shared_ptr<const std::vector<PreparedFace>>> transparentOwners;
struct TransparentGroup {
    std::shared_ptr<const std::vector<PreparedFace>> faces;
    const fr::VulkanCamera* camera;
    const fr::VulkanModelParams* model;
    const fr::VulkanModelParams* environmentModel;
    FrVector3 position;
    float depth[4], alpha;
    bool mirrored;
    size_t first;
    unsigned reflections = 0, transparent = 0;
};
static std::vector<TransparentGroup> transparentGroups;
static bool modelOverlay = false;
static float sceneOpacity = 1.f;
static float trainFade[7]{};
static bool trainDepthOnly=false;
static std::shared_ptr<const std::vector<std::array<float, 24>>> instanceLights;
struct InstanceLightCache {
    size_t lights = 0, instances = 0;
    FrMatrix3 matrix{};
    FrVector3 position{};
    std::shared_ptr<const std::vector<std::array<float, 24>>> values;
    std::vector<LIGHT> selected;
};
static std::map<const void*, InstanceLightCache> instanceLightCache;
void FrClearInstanceLighting() {
    instanceLights.reset();
}
bool FrPrepareInstanceLighting(const void* owner, const void* objectMatrix, const void* objectPosition,
                               short flags) {
    instanceLights.reset();
    static const bool cpu = std::getenv("FREEVOLT_CPU_LIGHTS") != nullptr;
    static const bool mirrorLights = std::getenv("FREEVOLT_CPU_MIRROR_LIGHTS") == nullptr &&
                                     std::getenv("FREEVOLT_CPU_MODEL_MIRRORS") == nullptr;
    if (cpu || sceneOpacity != 1.f || modelOverlay ||
        (flags & (MODEL_GHOST | MODEL_USENEWVERTS)) ||
        ((flags & MODEL_MIRROR) && (!mirrorLights || unmirrorModels || !FrSupportsShaderModelMirrors())))
        return false;
    extern short AffectObjectLightCount;
    extern LIGHT* AffectObjectLights[LIGHT_MAX];
    extern long ShadowRgb;
    auto matrixValue = *static_cast<const FrMatrix3*>(objectMatrix);
    auto* matrix = &matrixValue;
    const auto* position = static_cast<const FrVector3*>(objectPosition);
    auto& cached = instanceLightCache[owner];
    if (cached.lights == fixedLightsRevision && cached.instances == staticInstanceRevision &&
        !memcmp(&cached.matrix, matrix, sizeof(FrMatrix3)) &&
        !memcmp(&cached.position, position, sizeof(FrVector3))) {
        instanceLights = cached.values;
        return true;
    }
    // A distant flickering light changes the global revision, but most local
    // light lists remain identical. Reuse their GPU data and allocation.
    if (cached.values && cached.selected.size() == size_t(AffectObjectLightCount) &&
        !memcmp(&cached.matrix, matrix, sizeof(FrMatrix3)) &&
        !memcmp(&cached.position, position, sizeof(FrVector3))) {
        bool same = true;
        for (int i = 0; i < AffectObjectLightCount; ++i)
            if (memcmp(&cached.selected[i], AffectObjectLights[i], sizeof(LIGHT))) {
                same = false;
                break;
            }
        if (same) {
            cached.lights = fixedLightsRevision;
            cached.instances = staticInstanceRevision;
            instanceLights = cached.values;
            return true;
        }
    }
    auto lights = std::make_shared<std::vector<std::array<float, 24>>>();
    lights->reserve(AffectObjectLightCount);
    for (int i = 0; i < AffectObjectLightCount; ++i) {
        auto light = *AffectObjectLights[i];
        if (light.Type > LIGHT_SHADOW)
            return false;
        FrVector3 delta, local, direction;
        SubVector(reinterpret_cast<const FrVector3*>(&light.x), position, &delta);
        TransposeRotVector(matrix, &delta, &local);
        TransposeRotVector(matrix, &light.DirMatrix.mv[Z], &direction);
        std::array<float, 24> data{};
        std::copy(local.v, local.v + 3, data.data());
        data[3] = float(light.Type);
        std::copy(direction.v, direction.v + 3, data.data() + 4);
        data[7] = light.ConeMul;
        data[8] = float(light.r);
        data[9] = float(light.g);
        data[10] = float(light.b);
        data[11] = light.SquareReach;
        FrMatrix3 shadow;
        MatMulTransMat(&light.DirMatrix, matrix, &shadow);
        for (int axis = 0; axis < 3; ++axis)
            for (int k = 0; k < 3; ++k)
                data[12 + axis * 4 + k] = shadow.mv[axis].v[k];
        data[15] = float(ShadowRgb);
        lights->push_back(data);
    }
    instanceLights = std::move(lights);
    cached.lights = fixedLightsRevision;
    cached.instances = staticInstanceRevision;
    cached.matrix = *matrix;
    cached.position = *position;
    cached.values = instanceLights;
    cached.selected.resize(AffectObjectLightCount);
    for (int i = 0; i < AffectObjectLightCount; ++i)
        cached.selected[i] = *AffectObjectLights[i];
    return true;
}
float FrSetSceneOpacity(float opacity) {
    const float previous = sceneOpacity;
    sceneOpacity = std::clamp(opacity, 0.f, 1.f);
    return previous;
}
FrTrainFadeScope::FrTrainFadeScope(const void* origin, const void* look, float edge) {
    std::copy_n(trainFade,7,previous); previousOpacity=sceneOpacity;
    previousDepthOnly=trainDepthOnly;
    if(edge<=0) return;
    std::copy_n(static_cast<const float*>(origin),3,trainFade);
    std::copy_n(static_cast<const float*>(look),3,trainFade+3);
    trainFade[6]=edge;
    // Use the existing CPU alpha path; bake the spatial alpha into submitted
    // vertices before this scope ends, including environment/reflection passes.
    sceneOpacity=(std::min)(sceneOpacity,.999999f);
}
FrTrainFadeScope::~FrTrainFadeScope() {
    std::copy_n(previous,7,trainFade); sceneOpacity=previousOpacity;
    trainDepthOnly=previousDepthOnly;
}
void FrTrainFadeScope::depthOnly(bool enabled) { trainDepthOnly=enabled; }
static void encodeFace(const Face& face, bool transparentPass, fr::VulkanBatch& batch,
                       fr::VulkanVertex* destination, bool additive, bool ghost,
                       const fr::VulkanCamera* camera) {
    const bool diffuseAlpha =
        ghost || (!additive && !face.environment && ((face.flags & POLY_SEMITRANS) || sceneOpacity < 1.f));
    const bool one = trainDepthOnly || additive || face.environment || (transparentPass && (face.flags & POLY_SEMITRANS_ONE));
    batch = {};
    batch.texture = face.texture ? face.texture->id : 0;
    batch.wrap = face.wrap || (face.texture && face.texture->repeat);
    batch.blend = one ? 2 : transparentPass ? 1 : 0;
    batch.depthTest = !modelOverlay;
    batch.depthWrite = transparentPass ? false : !one;
    batch.alphaRef = diffuseAlpha ? 0 : float(AlphaRef) / 255.f;
    batch.alphaModulate = diffuseAlpha ? 1 : 0;
    if(trainDepthOnly) {
        // Zero-RGB additive pass writes depth without changing scene colour.
        // Keep textured alpha testing so wheel cut-outs remain holes.
        batch.blend=2; batch.depthWrite=true; batch.alphaRef=1.f/255.f; batch.alphaModulate=1;
    }
    batch.cull = (face.flags & POLY_DOUBLE) ? 0 : (face.reflection != face.unmirrored) ? 2 : 1;
    batch.camera = camera;
    if (face.model)
        batch.model = face.model.get();
    // Additive surfaces must fade to zero contribution, not add the level's
    // fog colour. This includes the reflected fluorescent light halos.
    DWORD fogColor = one ? 0 : FrGetFogColor();
    batch.count = face.count == 4 ? 6 : 3;
    batch.geometry = face.geometry;
    batch.first = face.first;
    if (face.geometry)
        return;
    fr::VulkanVertex corners[4]{};
    for (int i = 0; i < face.count; ++i) {
        auto& src = face.v[i];
        auto& dst = corners[i];
        dst.x = src.p.v[X];
        dst.y = src.p.v[Y];
        dst.z = src.p.v[Z];
        dst.rhw = 0;
        float faded[4] = {src.c[0], src.c[1], src.c[2], src.c[3]};
        // Mirror attenuation is independent of distance fog (frontend fog is off).
        if (face.reflection && !sceneFog) {
            const float strength = 1.f - std::clamp(src.mirrorFog / 255.f, 0.f, 1.f);
            for (int k = 0; k < 3; ++k)
                faded[k] *= strength;
        }
        float opacity=sceneOpacity;
        if(trainFade[6]>0) {
            float distance=0;
            for(int axis=0;axis<3;++axis) {
                float coordinate=src.p.v[axis];
                if(face.reflection && axis==Y) coordinate=2*MirrorHeight-coordinate;
                distance-=(coordinate-trainFade[axis])*trainFade[axis+3];
            }
            opacity*=fr_train::opacity(distance,trainFade[6]);
        }
        if (one)
            for (int k = 0; k < 3; ++k)
                faded[k] *= opacity;
        else
            faded[3] *= opacity;
        if(trainDepthOnly) {
            faded[0]=faded[1]=faded[2]=0;
            faded[3]=src.c[3]*opacity;
        }
        DWORD c = color(faded);
        dst.rgba = (c & 0xff00ff00) | ((c >> 16) & 255) | ((c & 255) << 16);
        dst.u = src.u;
        dst.v = src.v;
        if (face.worldEnvironment) {
            // Kind 4 projects immutable world normals against this view's camera.
            dst.rhw = -1;
            dst.u = src.n.v[X];
            dst.v = src.n.v[Y];
            dst.atlas[0] = src.n.v[Z];
        } else if (face.model) {
            const auto& gpu = modelCorners[face.gpu][i];
            dst.x = gpu.local.v[X];
            dst.y = gpu.local.v[Y];
            dst.z = gpu.local.v[Z];
            dst.rgba = gpu.base;
            dst.rhw = -1.f - float(gpu.vertex);
            if (face.environment && !face.envCoverage) {
                dst.rgba |= 0xff000000;
                dst.atlas[3] = -1;
            }
        }
        float vertical = face.reflection
                             ? src.mirrorFog
                             : (src.p.v[Y] - RenderSettings.VertFogStart) * RenderSettings.VertFogMul;
        dst.fog = (DWORD(std::clamp(vertical, 0.f, 255.f)) << 24) | (fogColor & 0xff00) |
                  ((fogColor >> 16) & 255) | ((fogColor & 255) << 16);
    }
    if (face.texture && !batch.wrap && !additive && !face.environment) {
        float bounds[4] = {corners[0].u, corners[0].v, corners[0].u, corners[0].v};
        for (int j = 1; j < face.count; ++j) {
            bounds[0] = (std::min)(bounds[0], corners[j].u);
            bounds[1] = (std::min)(bounds[1], corners[j].v);
            bounds[2] = (std::max)(bounds[2], corners[j].u);
            bounds[3] = (std::max)(bounds[3], corners[j].v);
        }
        const float w = bounds[2] - bounds[0], h = bounds[3] - bounds[1];
        if (bounds[0] >= 0 && bounds[1] >= 0 && bounds[2] <= 1 && bounds[3] <= 1 &&
            w * face.texture->width >= 2 && h * face.texture->height >= 2 && (w < .95f || h < .95f))
            for (int j = 0; j < face.count; ++j)
                std::copy(bounds, bounds + 4, corners[j].atlas);
    }
    fr::VulkanVertex triangles[6] = {corners[0], corners[1], corners[2], corners[0], corners[2], corners[3]};
    batch.count = face.count == 4 ? 6 : 3;
    std::copy(triangles, triangles + batch.count, destination);
}
static void sceneTransform(float* worldTransform) {
    for (int axis = 0; axis < 3; ++axis) {
        for (int k = 0; k < 3; ++k)
            worldTransform[axis * 4 + k] = ViewMatrixScaled.m[k * 3 + axis];
        worldTransform[axis * 4 + 3] = ViewTransScaled.v[axis];
    }
    worldTransform[12] = RenderSettings.GeomCentreX;
    worldTransform[13] = RenderSettings.GeomCentreY;
    worldTransform[14] = RenderSettings.ZedFarDivDist;
    worldTransform[15] = RenderSettings.ZedFarMulNear / RenderSettings.ZedDrawDist;
    worldTransform[16] = RenderSettings.FogMul;
    worldTransform[17] = RenderSettings.FarClip;
    worldTransform[19] = sceneFog ? 1.f : 0.f;
}
// Encode transient faces while their model data is alive. The global stable
// sort moves only depth/index pairs, never polygons or vertex payloads.
// Reassociation changes depth ties between retained and streamed surfaces.
// Both paths must round the dot product in the same order before stable sorting.
#pragma float_control(precise, on, push)
static __declspec(noinline) FrVector3 transparentCentre(const Face& face) {
    FrVector3 centre{};
    for (int i = 0; i < face.count; ++i)
        for (int k = 0; k < 3; ++k)
            centre.v[k] += face.v[i].p.v[k] / face.count;
    return centre;
}
static __declspec(noinline) float transparentDepth(const FrVector3& centre, const float* depth) {
    // Force the same float rounding on Win32's x87 and x64's SSE paths.
    const volatile float result = centre.v[X] * depth[0] + centre.v[Y] * depth[1] +
                                  centre.v[Z] * depth[2] + depth[3];
    return result;
}
#pragma float_control(pop)
static void queueTransparent(const Face& face, bool visible = false) {
    if (!face.count || (!visible && backFacing(face)))
        return;
    float transform[20]{};
    sceneTransform(transform);
    transform[18] = face.environment ? 1.f : 0.f;
    const auto* camera = FrStoreCamera(transform);
    unsigned first = 0;
    auto* destination = face.geometry ? nullptr : FrReserveNativeVertices(face.count == 4 ? 6 : 3, first);
    fr::VulkanBatch batch{};
    encodeFace(face, true, batch, destination, false, false, camera);
    if (!face.geometry)
        batch.first = first;
    const auto centre = transparentCentre(face);
    const float depth[] = {ViewMatrix.m[RZ], ViewMatrix.m[UZ], ViewMatrix.m[LZ], ViewTrans.v[Z]};
    sceneTransparent.push_back({transparentDepth(centre, depth), uint32_t(transparentBatches.size())});
    transparentBatches.push_back(batch);
    transparentUnderlays.push_back(face.reflection || (face.flags & POLY_MIRROR));
    if (face.reflection)
        ++reflectedFaces;
    if (face.flags & POLY_SEMITRANS)
        ++transparentFaces;
}
static void drawFaces(const std::vector<Face>& faces, bool additive = false, bool ghost = false,
                      bool defer = true) {
    if (sceneOpacity <= 0.f)
        return;
    if (faces.empty()) {
        // Retained draws only need the observable final legacy state. Avoid
        // building a camera, empty sort and transient pass setup on each hit.

        (fr::canvasState().depthTest = !modelOverlay);
        RenderZbuffer = !modelOverlay;
        (fr::canvasState().source = fr::SourceAlpha);
        (fr::canvasState().destination = fr::InverseSourceAlpha);
        RenderBlendSrc = fr::SourceAlpha;
        RenderBlendDest = fr::InverseSourceAlpha;
        (fr::canvasState().blend = FALSE);
        (fr::canvasState().depthWrite = TRUE);
        (fr::canvasState().fog = FALSE);
        (fr::canvasState().alphaModulate = false);
        (fr::canvasState().alphaReference = AlphaRef);
        RenderFog = FALSE;
        RenderBlend = 0;
        RenderZwrite = TRUE;
        RenderTP = -2;
        return;
    }

    (fr::canvasState().fog = sceneFog);
    RenderFog = sceneFog;
    (fr::canvasState().depthTest = !modelOverlay);
    RenderZbuffer = !modelOverlay;
    (fr::canvasState().source = fr::SourceAlpha);
    (fr::canvasState().destination = fr::InverseSourceAlpha);
    RenderBlendSrc = fr::SourceAlpha;
    RenderBlendDest = fr::InverseSourceAlpha;
    // Transparent faces are submitted after opaque geometry, sorted back-to-front.
    static std::vector<std::pair<float, const Face*>> transparent;
    static std::vector<const Face*> ordered;
    transparent.clear();
    ordered.clear();
    ordered.reserve(faces.size());
    struct EncodedFace {
        fr::VulkanBatch batch;
        unsigned offset;
    };
    static std::vector<EncodedFace> encoded;
    float worldTransform[20]{};
    sceneTransform(worldTransform);
    worldTransform[18] = additive ? 1.f : 0.f;
    const auto* camera = FrStoreCamera(worldTransform);
    (fr::canvasState().blend = additive);
    (fr::canvasState().depthWrite = !additive);
    if (additive) {
        (fr::canvasState().source = fr::One);
        (fr::canvasState().destination = fr::One);
        RenderBlendSrc = RenderBlendDest = fr::One;
    }
    for (const auto& f : faces) {
        if (!f.count || backFacing(f))
            continue;
        if ((f.flags & 4) || sceneOpacity < 1.f) {
            if ((sceneFog || frontendTransparency) && defer && !additive && sceneOpacity == 1.f) {
                queueTransparent(f, true);
                continue;
            }
            FrVector3 centre{};
            for (int i = 0; i < f.count; ++i)
                for (int k = 0; k < 3; ++k)
                    centre.v[k] += f.v[i].p.v[k] / f.count;
            FrVector3 p;
            RotTransVector(&ViewMatrix, &ViewTrans, &centre, &p);
            transparent.emplace_back(p.v[2], &f);
        } else
            ordered.push_back(&f);
    }
    std::stable_sort(transparent.begin(), transparent.end(),
                     [](auto& a, auto& b) { return a.first > b.first; });
    (fr::canvasState().blend = TRUE);
    (fr::canvasState().depthWrite = FALSE);
    const size_t opaqueCount = ordered.size();
    for (const auto& f : transparent)
        ordered.push_back(f.second);
    encoded.resize(ordered.size());
    unsigned vertexCount = 0, firstVertex = 0;
    for (size_t i = 0; i < ordered.size(); ++i) {
        encoded[i].offset = vertexCount;
        if (!ordered[i]->geometry)
            vertexCount += ordered[i]->count == 4 ? 6 : 3;
    }
    auto* destination = FrReserveNativeVertices(vertexCount, firstVertex);
    // Workers read frozen scene state and write disjoint slots; submission and
    // counters stay on the calling thread, preserving transparent depth order.
    auto encodeRange = [&](size_t block) {
        const size_t end = (std::min)(ordered.size(), (block + 1) * 256);
        for (size_t i = block * 256; i < end; ++i)
            encodeFace(*ordered[i], i >= opaqueCount, encoded[i].batch,
                       destination ? destination + encoded[i].offset : nullptr, additive, ghost, camera);
    };
    const size_t blocks = (ordered.size() + 255) / 256;
    static const bool serial = std::getenv("FREEVOLT_SERIAL_GEOMETRY") != nullptr;
    if (ordered.size() >= 2048 && !serial)
        concurrency::parallel_for(size_t(0), blocks, encodeRange);
    else
        for (size_t block = 0; block < blocks; ++block)
            encodeRange(block);
    for (size_t i = 0; i < ordered.size(); ++i) {
        auto& out = encoded[i];
        if (!out.batch.geometry)
            out.batch.first = firstVertex + out.offset;
        FrSubmitNativeBatch(out.batch);
        if (ordered[i]->reflection)
            ++reflectedFaces;
        if (ordered[i]->flags & POLY_SEMITRANS)
            ++transparentFaces;
    }
    (fr::canvasState().source = fr::SourceAlpha);
    (fr::canvasState().destination = fr::InverseSourceAlpha);
    RenderBlendSrc = fr::SourceAlpha;
    RenderBlendDest = fr::InverseSourceAlpha;
    (fr::canvasState().blend = FALSE);
    (fr::canvasState().depthWrite = TRUE);
    // Original model/world draws leave fog disabled for shadows and screen-space effects.
    (fr::canvasState().fog = FALSE);
    RenderFog = FALSE;
    RenderBlend = 0;
    RenderZwrite = TRUE;
    RenderTP = -2; // Unknown binding; -1 means an actual unbound texture.
    (fr::canvasState().alphaModulate = false);
    (fr::canvasState().alphaReference = AlphaRef);
}
static void flushSceneTransparency(bool underlaysOnly) {
    FrCollectSceneEffect = nullptr;
    auto t = std::chrono::steady_clock::now();
    // Workers consume immutable snapshots and write disjoint, preallocated
    // ranges. Compact on the calling thread to retain exact submission order.
    auto prepare = [&](size_t g) {
        auto& group = transparentGroups[g];
        for (size_t i = 0; i < group.faces->size(); ++i) {
            const auto& face = (*group.faces)[i];
            const size_t index = group.first + i;
            auto& draw = sceneTransparent[index];
            draw.index = UINT32_MAX;
            if (face.backFacing(group.position, group.mirrored))
                continue;
            draw = {transparentDepth(face.centre, group.depth),
                    uint32_t(index)};
            auto& batch = transparentBatches[index];
            batch = face.batch;
            transparentUnderlays[index] = face.underlay;
            batch.camera = group.camera;
            if (face.worldEnvironment)
                batch.model = group.environmentModel;
            else if (group.model)
                batch.model = group.model;
            if (!batch.alphaModulate)
                batch.alphaRef = group.alpha;
            if (face.reflection)
                ++group.reflections;
            if (face.flags & POLY_SEMITRANS)
                ++group.transparent;
        }
    };
    static const bool serialPreparation = std::getenv("FREEVOLT_SERIAL_PREPARATION") != nullptr;
    const size_t blocks = transparentGroups.size();
    static std::function<void()> prepareJob;
    static fr::FrameWorker prepareWorker([] { prepareJob(); });
    if (!serialPreparation && blocks >= 4 && sceneTransparent.size() >= 2048) {
        const size_t split = blocks / 2;
        prepareJob = [&] {
            for (size_t block = 0; block < split; ++block)
                prepare(block);
        };
        prepareWorker.start();
        try {
            for (size_t block = split; block < blocks; ++block)
                prepare(block);
        } catch (...) {
            prepareWorker.finish();
            throw;
        }
        prepareWorker.finish();
        prepareJob = {};
    } else
        for (size_t block = 0; block < blocks; ++block)
            prepare(block);
    if (!transparentGroups.empty()) {
        sceneTransparent.erase(
            std::remove_if(sceneTransparent.begin(), sceneTransparent.end(),
                           [](const TransparentDraw& draw) { return draw.index == UINT32_MAX; }),
            sceneTransparent.end());
        for (const auto& group : transparentGroups) {
            reflectedFaces += group.reflections;
            transparentFaces += group.transparent;
        }
    }
    transparentGroups.clear();
    // With no reflective receivers, keep the original descriptors in place.
    // Effects join them in the final stable sort, including equal-depth ties.
    if (underlaysOnly && std::none_of(sceneTransparent.begin(), sceneTransparent.end(),
            [](const TransparentDraw& draw) { return transparentUnderlays[draw.index] != 0; }))
        return;
    // Sort only eight-byte descriptors. A stable radix order preserves depth
    // ties exactly, including -0/+0, without comparison-sort allocations.
    static std::vector<TransparentDraw> scratch;
    static std::array<fr::TemporalDepthOrder, 4> depthOrders;
    depthOrders[FrSplitInput.racing ? std::clamp(FrSplitHudPlayer, 0, 3) : 0].sort(sceneTransparent, scratch);
    for (const auto& draw : sceneTransparent)
        if (!underlaysOnly || transparentUnderlays[draw.index])
            FrSubmitNativeBatch(transparentBatches[draw.index]);
    if (underlaysOnly) {
        sceneTransparent.erase(std::remove_if(sceneTransparent.begin(), sceneTransparent.end(),
            [](const TransparentDraw& draw) { return transparentUnderlays[draw.index] != 0; }),
            sceneTransparent.end());
        std::vector<fr::VulkanBatch> remaining;
        remaining.reserve(sceneTransparent.size());
        for (auto& draw : sceneTransparent) {
            remaining.push_back(transparentBatches[draw.index]);
            draw.index = uint32_t(remaining.size() - 1);
        }
        transparentBatches.swap(remaining);
        transparentUnderlays.assign(transparentBatches.size(), false);
        return;
    }
    if (std::getenv("FREEVOLT_PROFILE")) {
        static unsigned n = 0;
        if (!(n++ % 600))
            printf("TRANSPARENT faces=%zu time=%.3f ms\n", sceneTransparent.size(),
                   std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count());
    }
    sceneTransparent.clear();
    transparentBatches.clear();
    transparentUnderlays.clear();
    transparentOwners.clear();
    frontendTransparency = false;
}

void FrFlushSceneTransparency() { flushSceneTransparency(false); }
// While set, each collected effect batch joins the depth sort as a single
// entry at its mean depth instead of one entry per triangle.
static bool groupSceneEffects = false;
void FrSetSceneEffectGrouping(bool whole) { groupSceneEffects = whole; }
void FrBeginSceneEffects() {
    // Reflections and their receiving floor must be complete before ground decals.
    // Keep windows/ghosts deferred until particles and decals join their depth sort.
    flushSceneTransparency(true);
    static const bool splitTriangles = std::getenv("FREEVOLT_SPLIT_EFFECT_TRIANGLES") != nullptr;
    FrCollectSceneEffect = [](const fr::VulkanVertex* vertices, const fr::VulkanBatch& source) {
        // Screen-aligned billboards have a single depth. Preserve the legacy
        // three-corner arithmetic (including rounding), but queue the whole
        // quad once instead of sorting two identical keys and merging it later.
        if (groupSceneEffects) {
            // Large connected meshes such as boat wakes: thousands of single
            // triangle batches would cost far more than any sorting gain.
            float depth = 0;
            for (unsigned i = 0; i < source.count; ++i) {
                const auto& v = vertices[i];
                depth += source.camera
                    ? v.x * ViewMatrix.m[RZ] + v.y * ViewMatrix.m[UZ] + v.z * ViewMatrix.m[LZ] + ViewTrans.v[Z]
                    : (v.rhw > 0 ? 1.f / v.rhw : 0.f);
            }
            sceneTransparent.push_back({depth / float(source.count), uint32_t(transparentBatches.size())});
            transparentBatches.push_back(source);
            transparentUnderlays.push_back(false);
            return;
        }
        bool flatQuad = !splitTriangles && !source.camera && source.count == 6;
        if (flatQuad) {
            for (unsigned i = 1; i < 6; ++i)
                flatQuad = flatQuad && vertices[i].rhw == vertices[0].rhw;
        }
        float previousDepth = 0;
        for (unsigned first = 0; first < source.count; first += 3) {
            float depth = 0;
            for (unsigned corner = 0; corner < 3; ++corner) {
                const auto& v = vertices[first + corner];
                depth += source.camera
                    ? v.x * ViewMatrix.m[RZ] + v.y * ViewMatrix.m[UZ] + v.z * ViewMatrix.m[LZ] + ViewTrans.v[Z]
                    : (v.rhw > 0 ? 1.f / v.rhw : 0.f);
            }
            depth /= 3.f;
            if (flatQuad) {
                sceneTransparent.push_back({depth, uint32_t(transparentBatches.size())});
                transparentBatches.push_back(source);
                transparentUnderlays.push_back(false);
                return;
            }
            // Equal-depth neighbours stay adjacent under the stable global
            // sort. Coalesce only contiguous triangles from this same source.
            if (!splitTriangles && first && depth == previousDepth) {
                transparentBatches.back().count += 3;
                continue;
            }
            previousDepth = depth;
            auto batch = source;
            batch.first += first;
            batch.count = 3;
            sceneTransparent.push_back({depth, uint32_t(transparentBatches.size())});
            transparentBatches.push_back(batch);
            transparentUnderlays.push_back(false);
        }
    };
}

// Retain immutable world vertices on the GPU. Lighting is compared exactly,
// rather than baked permanently, so the lighting switch and flickering lights
// still invalidate the affected cubes. Animated UVs/mesh effects use the stream.
static bool retainedMatches(RetainedCube& cache, const CUBE_HEADER& cube) {
    if (!cache.geometry || cache.visibility != CamVisiMask || cache.lit != cube.Lit ||
        cache.mirror != RenderSettings.Mirror || cache.mirrorType != MirrorType ||
        cache.mirrorAlpha != MirrorAlpha || cache.belowMirror != (ViewCameraPos.v[Y] < cube.MirrorHeight) ||
        cache.fog != FrGetFogColor() || cache.fogStart != RenderSettings.VertFogStart ||
        cache.fogMul != RenderSettings.VertFogMul)
        return false;
    if (cube.Lit && (!cache.lightingRevision || cache.colorRevision != cache.lightingRevision)) {
        if (cache.lightColors.size() != size_t(cube.Model.VertNum))
            return false;
        for (int i = 0; i < cube.Model.VertNum; ++i) {
            const auto& v = cube.Model.VertPtr[i];
            if (cache.lightColors[i] != std::array<long, 3>{v.r, v.g, v.b})
                return false;
        }
    }
    cache.colorRevision = cache.lightingRevision;
    return true;
}
static void retainCube(RetainedCube& cache, const CUBE_HEADER& cube, const std::vector<Face>& faces) {
    // Group nearby opaque materials only when moving a face past intervening
    // faces cannot change an overlap. Touching/overlapping bounds keep their
    // original order; transparency always retains its original stable order.
    const bool reorder = cache.order.size() != faces.size() || cache.visibility != CamVisiMask ||
                         cache.mirror != RenderSettings.Mirror ||
                         cache.belowMirror != (ViewCameraPos.v[Y] < cube.MirrorHeight);
    if (cache.deformationGeometry || cache.transparentEnvironment) {
        // Deformation can make previously disjoint faces overlap. Glass cubes
        // also keep source ordering and winding for coplanar overlays.
        cache.order.resize(faces.size());
        std::iota(cache.order.begin(), cache.order.end(), size_t(0));
    } else if (reorder) {
        struct Bounds {
            float low[3], high[3];
        };
        std::vector<Bounds> bounds(faces.size());
        std::vector<bool> used(faces.size(), false);
        for (size_t i = 0; i < faces.size(); ++i)
            for (int k = 0; k < 3; ++k) {
                auto& b = bounds[i];
                b.low[k] = b.high[k] = faces[i].v[0].p.v[k];
                for (int j = 1; j < faces[i].count; ++j) {
                    b.low[k] = (std::min)(b.low[k], faces[i].v[j].p.v[k]);
                    b.high[k] = (std::max)(b.high[k], faces[i].v[j].p.v[k]);
                }
            }
        auto overlaps = [&](size_t a, size_t b) {
            for (int k = 0; k < 3; ++k)
                if (bounds[a].high[k] + .01f < bounds[b].low[k] ||
                    bounds[b].high[k] + .01f < bounds[a].low[k])
                    return false;
            return true;
        };
        cache.order.clear();
        cache.order.reserve(faces.size());
        // Cache population runs on the render thread. Bound the speculative
        // material search, including overlap checks, even for very large meshes.
        // Once exhausted, the remaining faces simply keep their original order.
        size_t searchBudget = 32768;
        for (size_t i = 0; i < faces.size(); ++i) {
            if (used[i] || (faces[i].flags & POLY_SEMITRANS))
                continue;
            used[i] = true;
            cache.order.push_back(i);
            for (size_t j = i + 1; searchBudget && j < (std::min)(faces.size(), i + 1024); ++j) {
                --searchBudget;
                if (used[j] || (faces[j].flags & POLY_SEMITRANS) || faces[j].texture != faces[i].texture ||
                    (faces[j].flags & POLY_DOUBLE) != (faces[i].flags & POLY_DOUBLE) ||
                    faces[j].reflection != faces[i].reflection)
                    continue;
                bool blocked = false;
                for (size_t k = i + 1; k < j; ++k) {
                    if (!searchBudget) {
                        blocked = true;
                        break;
                    }
                    --searchBudget;
                    if (!used[k] && !(faces[k].flags & POLY_SEMITRANS) && overlaps(j, k)) {
                        blocked = true;
                        break;
                    }
                }
                if (!blocked) {
                    used[j] = true;
                    cache.order.push_back(j);
                }
            }
        }
        for (size_t i = 0; i < faces.size(); ++i)
            if (faces[i].flags & POLY_SEMITRANS)
                cache.order.push_back(i);
    }
    cache.modelOwner = faces.empty() ? nullptr : faces.front().model;
    cache.opaque.clear();
    cache.opaqueFacing.clear();
    cache.transparent.clear();
    cache.transparentEnvironmentFaces = 0;
    cache.visibility = CamVisiMask;
    cache.lit = cube.Lit;
    cache.mirror = RenderSettings.Mirror;
    cache.mirrorType = MirrorType;
    cache.mirrorAlpha = MirrorAlpha;
    cache.fog = FrGetFogColor();
    cache.fogStart = RenderSettings.VertFogStart;
    cache.fogMul = RenderSettings.VertFogMul;
    cache.belowMirror = ViewCameraPos.v[Y] < cube.MirrorHeight;
    cache.reflections = 0;
    cache.colorRevision = cache.lightingRevision;
    cache.lightColors.clear();
    if (cube.Lit)
        for (int i = 0; i < cube.Model.VertNum; ++i) {
            const auto& v = cube.Model.VertPtr[i];
            cache.lightColors.push_back({v.r, v.g, v.b});
        }
    std::vector<fr::VulkanVertex> vertices;
    vertices.reserve(faces.size() * 6);
    float transform[20]{};
    sceneTransform(transform);
    const auto* camera = FrStoreCamera(transform);
    for (size_t index : cache.order) {
        auto face = faces[index];
        cache.transparentEnvironmentFaces += face.worldEnvironment;
        if (face.reflection)
            ++cache.reflections;
        const unsigned first = unsigned(vertices.size());
        unsigned count = face.count == 4 ? 6 : 3;
        vertices.resize(first + count);
        const bool transparent = (face.flags & POLY_SEMITRANS) != 0;
        fr::VulkanBatch batch;
        encodeFace(face, transparent, batch, vertices.data() + first, false, false, camera);
        batch.first = first;
        // Two-sided triangles use paired windings with backface culling.
        // This is coverage-equivalent to no culling, but lets single/two-sided
        // polygons share one contiguous material draw (notably tree meshes).
        // Vertex deduplication keeps the second winding as extra indices only.
        if ((face.flags & POLY_DOUBLE) && !cache.transparentEnvironment) {
            vertices.resize(first + count * 2);
            for (unsigned triangle = 0; triangle < count; triangle += 3)
                for (unsigned corner = 0; corner < 3; ++corner)
                    vertices[first + count + triangle + corner] = vertices[first + triangle + 2 - corner];
            count *= 2;
            batch.count = count;
            batch.cull = face.reflection ? 2 : 1;
        }
        if (transparent) {
            face.first = first;
            cache.transparent.push_back(face);
        } else {
            // Merge only consecutive compatible polygons, preserving depth ties.
            if (!cache.transparentEnvironment && !cache.opaque.empty()) {
                auto& last = cache.opaque.back();
                if (last.first + last.count == first && last.texture == batch.texture &&
                    last.cull == batch.cull) {
                    last.count += count;
                    continue;
                }
            }
            cache.opaque.push_back(batch);
            if (cache.transparentEnvironment) {
                // These cubes previously streamed through drawFaces(), including
                // its CPU winding rejection. Hardware culling alone can retain
                // fragments at nearly edge-on surfaces that that path rejected.
                PreparedFace facing;
                facing.flags = face.flags;
                facing.reflection = face.reflection;
                facing.quad = face.count == 4;
                facing.origin = face.v[0].p;
                faceNormals(face, facing.normal);
                cache.opaqueFacing.push_back(facing);
            }
        }
    }
    if (vertices.empty()) {
        FrDestroyGeometry(cache.geometry);
        cache.geometry = 0;
    } else {
        // Another view may already have queued draws using the old layout.
        // Keep that geometry alive until the frame's draw list is discarded.
        FrDestroyGeometry(cache.geometry);
        cache.geometry = FrCreateGeometry(vertices);
    }
    if (!vertices.empty() && !cache.geometry) {
        // Allocation limits are an expected streaming fallback. Without retained
        // geometry, encodeFace would copy vertices to the null destination used
        // by prepared transparent faces. Discard the incomplete cache instead.
        cache.unavailable = true;
        cache.opaque.clear();
        cache.transparent.clear();
        cache.transparentSnapshot.reset();
        for (auto& view : cache.transparentViews) view = {};
        return;
    }
    for (auto& batch : cache.opaque) {
        batch.geometry = cache.geometry;
        FrPrepareNativeBatch(batch);
    }
    // Per-face visibility metadata must stay aligned with these draws. Packet
    // preparation merges entries and would detach them from their face normals.
    if (cache.opaqueFacing.empty()) {
        FrPrepareNativeBatches(cache.opaque);
    } else {
        // Two-sided runs are never rejected by the CPU winding check. Pack
        // them once, retaining one always-visible marker for each output packet.
        // Single-sided faces keep their individual visibility metadata.
        std::vector<fr::VulkanBatch> packed, run;
        std::vector<PreparedFace> facing;
        packed.reserve(cache.opaque.size());
        facing.reserve(cache.opaqueFacing.size());
        for (size_t first = 0; first < cache.opaque.size();) {
            if (!(cache.opaqueFacing[first].flags & POLY_DOUBLE)) {
                packed.push_back(cache.opaque[first]);
                facing.push_back(cache.opaqueFacing[first++]);
                continue;
            }
            size_t end = first + 1;
            while (end < cache.opaque.size() && (cache.opaqueFacing[end].flags & POLY_DOUBLE))
                ++end;
            run.assign(cache.opaque.begin() + first, cache.opaque.begin() + end);
            FrPrepareNativeBatches(run);
            packed.insert(packed.end(), run.begin(), run.end());
            facing.insert(facing.end(), run.size(), cache.opaqueFacing[first]);
            first = end;
        }
        cache.opaque.swap(packed);
        cache.opaqueFacing.swap(facing);
    }
    for (auto& face : cache.transparent)
        face.geometry = cache.geometry;
    auto prepared = std::make_shared<std::vector<PreparedFace>>();
    prepared->reserve(cache.transparent.size());
    for (const auto& face : cache.transparent) {
        PreparedFace draw;
        encodeFace(face, true, draw.batch, nullptr, false, false, camera);
        draw.batch.camera = nullptr;
        if ((face.flags & POLY_DOUBLE) && !cache.transparentEnvironment) {
            draw.batch.count *= 2;
            draw.batch.cull = face.reflection ? 2 : 1;
        }
        FrPrepareNativeBatch(draw.batch);
        draw.flags = face.flags;
        draw.worldEnvironment = face.worldEnvironment;
        draw.reflection = face.reflection;
        draw.underlay = face.reflection || (face.flags & POLY_MIRROR);
        draw.quad = face.count == 4;
        draw.origin = face.v[0].p;
        draw.centre = transparentCentre(face);
        faceNormals(face, draw.normal);
        prepared->push_back(draw);
    }
    cache.transparentSnapshot = std::move(prepared);
    for (auto& view : cache.transparentViews) view.transparentViewValid = false;
}
static void drawRetainedCube(const RetainedCube& cache,
                             std::shared_ptr<const fr::VulkanModelParams> model = {},
                             std::shared_ptr<const fr::VulkanModelParams> environmentModel = {}) {
    if (cache.opaque.empty() && cache.transparent.empty())
        return;
    if (cache.modelOwner)
        FrKeepModelParams(cache.modelOwner);
    FrWorldEnvironmentFaces += cache.transparentEnvironmentFaces;
    reflectedFaces += cache.reflections;
    float transform[20]{};
    sceneTransform(transform);
    const auto* camera = FrStoreCamera(transform);
    for (size_t i = 0; i < cache.opaque.size(); ++i) {
        if (!cache.opaqueFacing.empty() &&
            cache.opaqueFacing[i].backFacing(ViewCameraPos, GameSettings.Mirrored != 0))
            continue;
        auto batch = cache.opaque[i];
        batch.camera = camera;
        if (model)
            batch.model = model.get();
        batch.alphaRef = float(AlphaRef) / 255.f;
        FrSubmitNativeBatch(batch);
    }
    if (sceneFog || frontendTransparency) {
        if (cache.transparentSnapshot && !cache.transparentSnapshot->empty()) {
            static const bool forceDeferred = std::getenv("FREEVOLT_DEFER_TRANSPARENCY") != nullptr;
            if (cache.transparentSnapshot->size() < 512 && !forceDeferred) {
                auto& viewCache = cache.transparentViews[FrSplitInput.racing ? std::clamp(FrSplitHudPlayer, 0, 3) : 0];
                const std::array<float, 7> view = {ViewCameraPos.v[X], ViewCameraPos.v[Y], ViewCameraPos.v[Z],
                                                   ViewMatrix.m[RZ],   ViewMatrix.m[UZ],   ViewMatrix.m[LZ],
                                                   ViewTrans.v[Z]};
                const bool mirrored = GameSettings.Mirrored != 0;
                if (!viewCache.transparentViewValid || viewCache.transparentMirrored != mirrored ||
                    viewCache.transparentView != view) {
                    viewCache.visibleTransparent.clear();
                    viewCache.visibleReflections = viewCache.visibleSemitrans = 0;
                    for (size_t i = 0; i < cache.transparentSnapshot->size(); ++i) {
                        const auto& face = (*cache.transparentSnapshot)[i];
                        if (face.backFacing(ViewCameraPos, mirrored))
                            continue;
                        const float depth = transparentDepth(face.centre, view.data() + 3);
                        viewCache.visibleTransparent.emplace_back(uint32_t(i), depth);
                        viewCache.visibleReflections += face.reflection;
                        viewCache.visibleSemitrans += (face.flags & POLY_SEMITRANS) != 0;
                    }
                    viewCache.transparentView = view;
                    viewCache.transparentMirrored = mirrored;
                    viewCache.transparentViewValid = true;
                }
                transparentOwners.push_back(cache.transparentSnapshot);
                for (const auto& visible : viewCache.visibleTransparent) {
                    const auto& face = (*cache.transparentSnapshot)[visible.first];
                    sceneTransparent.push_back({visible.second, uint32_t(transparentBatches.size())});
                    auto batch = face.batch;
                    batch.camera = camera;
                    if (face.worldEnvironment)
                        batch.model = environmentModel.get();
                    else if (model)
                        batch.model = model.get();
                    if (!batch.alphaModulate)
                        batch.alphaRef = float(AlphaRef) / 255.f;
                    transparentBatches.push_back(batch);
                    transparentUnderlays.push_back(face.underlay);
                }
                reflectedFaces += viewCache.visibleReflections;
                transparentFaces += viewCache.visibleSemitrans;
                return;
            }
            const size_t first = transparentBatches.size(), count = cache.transparentSnapshot->size();
            transparentGroups.push_back(
                {cache.transparentSnapshot,
                 camera,
                 model.get(),
                 environmentModel.get(),
                 ViewCameraPos,
                 {ViewMatrix.m[RZ], ViewMatrix.m[UZ], ViewMatrix.m[LZ], ViewTrans.v[Z]},
                 float(AlphaRef) / 255.f,
                 GameSettings.Mirrored != 0,
                 first});
            transparentBatches.resize(first + count);
            transparentUnderlays.resize(first + count);
            sceneTransparent.resize(first + count);
        }
    } else if (!cache.transparent.empty())
        drawFaces(cache.transparent, false, false, false);
}

// Opaque world highlights retain positions/normals; the vertex shader computes
// the camera-dependent environment UVs. Transparent highlights keep their sort.
extern short (*FrCollectCubeLights)(CUBE_HEADER*);
static std::shared_ptr<fr::VulkanModelParams> unlitWorldEnvironment;
static bool queueWorldEnvironment(RetainedCube& cache, CUBE_HEADER& cube, size_t lightRevision,
                                  std::vector<fr::VulkanBatch>& output) {
    static const bool cpu = std::getenv("FREEVOLT_CPU_WORLD_ENV") != nullptr;
    if (cpu || !FrCollectCubeLights || EditMode || cache.transparentEnvironment || cube.MeshFxFlag ||
        cube.Model.AnimPolyNum || sceneOpacity != 1.f)
        return false;
    auto& model = cube.Model;
    if (!cache.environmentGeometry) {
        if (!cacheCreationsRemaining)
            return false;
        --cacheCreationsRemaining;
        auto params = std::make_shared<fr::VulkanModelParams>();
        params->values[0] = params->values[5] = params->values[10] = params->values[34] = 1;
        params->values[15] = params->values[19] = params->values[23] = .5f;
        params->values[27] = 4;
        std::vector<fr::VulkanVertex> vertices;
        modelCorners.resize(1);
        cache.environmentFaceCount = 0;
        for (auto pi : cache.environmentPolygons) {
            const auto& poly = model.PolyPtr[pi];
            if (poly.VisiMask & CamVisiMask)
                continue;
            Face face{};
            face.count = (poly.Type & POLY_QUAD) ? 4 : 3;
            face.flags = poly.Type;
            face.environment = true;
            face.texture = TexInfo[TPAGE_ENVSTILL].Texture;
            face.model = params;
            face.gpu = 0;
            WORLD_VERTEX* source[] = {poly.v0, poly.v1, poly.v2, poly.v3};
            for (int i = 0; i < face.count; ++i) {
                auto& vertex = *source[i];
                face.v[i].p = {{vertex.x, vertex.y, vertex.z}};
                face.v[i].c[3] = 255;
                const uint32_t rgb = uint32_t(vertex.EnvRGB);
                modelCorners[0][i] = {
                    face.v[i].p, 0xff000000u | (rgb & 0xff00) | ((rgb >> 16) & 255) | ((rgb & 255) << 16),
                    unsigned(source[i] - model.VertPtr)};
            }
            const size_t first = vertices.size();
            vertices.resize(first + (face.count == 4 ? 6 : 3));
            fr::VulkanBatch batch;
            encodeFace(face, false, batch, vertices.data() + first, true, false, nullptr);
            // Environment UVs are shader-generated, leaving the vertex's UV
            // and atlas fields available for immutable normals without an SSBO.
            const unsigned corners[] = {0, 1, 2, 0, 2, 3};
            for (unsigned i = 0; i < batch.count; ++i) {
                auto& vertex = vertices[first + i];
                vertex.rhw = -1;
                vertex.u = source[corners[i]]->nx;
                vertex.v = source[corners[i]]->ny;
                vertex.atlas[0] = source[corners[i]]->nz;
            }
            batch.first = unsigned(first);
            batch.model = nullptr;
            cache.environmentBatches.push_back(batch);
            ++cache.environmentFaceCount;
        }
        if (vertices.empty()) {
            cache.environmentBatches.clear();
            return false;
        }
        cache.environmentGeometry = FrCreateGeometry(vertices);
        cache.environmentModel = params;
        for (auto& batch : cache.environmentBatches) {
            batch.geometry = cache.environmentGeometry;
            FrPrepareNativeBatch(batch);
        }
        FrPrepareNativeBatches(cache.environmentBatches);
    }
    auto& params = *cache.environmentModel;
    if (cache.environmentLightRevision != lightRevision) {
        FrCollectCubeLights(&cube);
        FrMatrix3 identity;
        SetMatUnit(&identity);
        const FrVector3 origin{};
        if (!FrPrepareInstanceLighting(&cache.environmentGeometry, &identity, &origin, 0))
            return false;
        params.lights = instanceLights;
        instanceLights.reset();
        cache.environmentLightRevision = lightRevision;
    }
    auto active = cache.environmentModel;
    if (!params.lights || params.lights->empty()) {
        if (!unlitWorldEnvironment) {
            unlitWorldEnvironment = std::make_shared<fr::VulkanModelParams>(params);
            unlitWorldEnvironment->lights.reset();
        }
        active = unlitWorldEnvironment;
    }
    // Earlier viewports are submitted later, too. Never change their camera
    // through the shared cube/unlit cache when rendering the next viewport.
    auto snapshot = FrAcquireModelParams();
    *snapshot = *active;
    active = std::move(snapshot);
    std::copy(ViewCameraPos.v, ViewCameraPos.v + 3, active->values + 20);
    std::copy(ViewCameraMatrix.mv[U].v, ViewCameraMatrix.mv[U].v + 3, active->values + 24);
    float transform[20]{};
    sceneTransform(transform);
    const auto* camera = FrStoreCamera(transform);
    FrKeepModelParams(active);
    for (auto batch : cache.environmentBatches) {
        batch.camera = camera;
        batch.model = active.get();
        batch.alphaRef = float(AlphaRef) / 255.f;
        output.push_back(batch);
    }
    FrWorldEnvironmentFaces += cache.environmentFaceCount;
    return true;
}
// Frontend TV surfaces retain the engine UV animation, but are clipped in
// homogeneous coordinates like the rest of the world, never after division.
void FrDrawWorldScreen(FrVector3* positions, VERTEX_TEX1* vertices, long count, long page, long wrap) {
    if (count < 3 || count > 4)
        return;
    Face face{};
    face.count = int(count);
    face.flags = POLY_DOUBLE;
    face.wrap = wrap != 0;
    face.texture = page >= 0 && page < 256 ? TexInfo[page].Texture : nullptr;
    for (int i = 0; i < count; ++i) {
        auto& v = face.v[i];
        v.p = positions[i];
        v.u = vertices[i].tu;
        v.v = vertices[i].tv;
        for (int k = 0; k < 3; ++k)
            v.c[k] = (vertices[i].color >> (k * 8)) & 255;
        v.c[3] = 255;
    }
    const auto savedFog = sceneFog;
    sceneFog = false;
    drawFaces({face});
    sceneFog = savedFog;
}

decltype(&CheckModelMeshFx) FrModelMeshFx = nullptr;
void (*FrDrawInstances)() = nullptr;
char (*FrLightVisibleCube)(CUBE_HEADER*) = nullptr;
short (*FrCollectCubeLights)(CUBE_HEADER*) = nullptr;
extern short AffectFixedLightCount;
extern LIGHT* AffectFixedLights[];
// Track instances use all 26 track pages, independently of car/UI texture slots.
static const std::array<FrTexture*, TPAGE_WORLD_NUM>* instanceTextures = nullptr;
static bool distantDetails = false;
long FrDistantDetailsActive() { return distantDetails; }
void FrontendScene::bindOriginalWorld(void* world) {
    distantDetails = false;
    FrCollectSceneEffect = nullptr;
    FrInvalidateStaticInstances();
    ++fixedLightsRevision;
    instanceLightCache.clear();
    instanceLights.reset();
    transparentGroups.clear();
    sceneTransparent.clear();
    transparentBatches.clear();
    transparentUnderlays.clear();
    transparentOwners.clear();
    data->clearGeometry();
    reflectedFaces = hiddenFaces = rippleUpdates = transparentFaces = 0;
    data->originalWorld = static_cast<WORLD*>(world);
    sceneFog = world != nullptr;
}
// Static detail is grouped only beyond the near edge of a cell. Any mask
// that needs per-face resolution falls back to the original cube path.
static void buildDistantGrid(DistantScene& scene, const WORLD& world) {
    scene.clear();
    scene.fog = FrGetFogColor();
    scene.start = RenderSettings.VertFogStart;
    scene.scale = RenderSettings.VertFogMul;
    scene.membership.assign(world.CubeNum, -1);
    std::map<std::pair<std::array<float, 3>, VISIMASK>, int> grid;
    for (int i = 0; i < world.CubeNum; ++i) {
        const auto& c = world.Cube[i];
        const auto& m = c.Model;
        if (c.MeshFxFlag || m.AnimPolyNum || m.MirrorPolyNum || !m.PolyNum || c.Radius > 1800)
            continue;
        VISIMASK polygonMasks = 0;
        bool mirror = false;
        for (int p = 0; p < m.PolyNum; ++p) {
            if (m.PolyPtr[p].Type & POLY_MIRROR)
                mirror = true;
            polygonMasks |= m.PolyPtr[p].VisiMask;
        }
        if (mirror)
            continue;
        constexpr float size = 2400.f;
        const std::array<float, 3> key{std::floor(c.CentreX / size), std::floor(c.CentreY / size),
                                       std::floor(c.CentreZ / size)};
        auto [it, added] = grid.emplace(std::make_pair(key, c.VisiMask), int(scene.cells.size()));
        if (added) {
            auto& cell = scene.cells.emplace_back();
            for (int k = 0; k < 3; ++k)
                cell.centre.v[k] = (key[k] + .5f) * size;
        }
        auto& cell = scene.cells[it->second];
        cell.visibility = c.VisiMask;
        cell.polygonMasks |= polygonMasks;
        const float dx = c.CentreX - cell.centre.v[X], dy = c.CentreY - cell.centre.v[Y],
                    dz = c.CentreZ - cell.centre.v[Z];
        cell.radius = (std::max)(cell.radius, std::sqrt(dx * dx + dy * dy + dz * dz) + c.Radius);
        cell.cubes.push_back(i);
        scene.membership[i] = it->second;
    }
}

// Bake the original vertex colours once. Nearby geometry keeps per-frame
// lights, environment highlights and the full per-face transparency order.
static bool prepareDistantCell(DistantCell& cell, const WORLD& world,
                               const std::array<FrTexture*, TPAGE_WORLD_NUM>& textures) {
    std::vector<fr::VulkanVertex> vertices;
    size_t polygons = 0;
    for (auto ci : cell.cubes)
        polygons += world.Cube[ci].Model.PolyNum;
    vertices.reserve(polygons * 6);
    for (auto ci : cell.cubes) {
        auto& m = world.Cube[ci].Model;
        for (int i = 0; i < m.PolyNum; ++i) {
            const auto& p = m.PolyPtr[i];
            Face face{};
            face.flags = p.Type;
            face.count = (p.Type & POLY_QUAD) ? 4 : 3;
            face.texture = p.Tpage >= 0 && p.Tpage < TPAGE_WORLD_NUM ? textures[p.Tpage] : nullptr;
            const WORLD_VERTEX* points[] = {p.v0, p.v1, p.v2, p.v3};
            const long colors[] = {p.rgb0, p.rgb1, p.rgb2, p.rgb3};
            const bool blend = (p.Type & POLY_SEMITRANS) != 0;
            for (int j = 0; j < face.count; ++j) {
                auto& v = face.v[j];
                v.p = {{points[j]->x, points[j]->y, points[j]->z}};
                v.u = (&p.tu0)[2 * j];
                v.v = (&p.tu0)[2 * j + 1];
                for (int k = 0; k < 4; ++k)
                    v.c[k] = float((colors[j] >> (8 * k)) & 255);
                if (!blend) v.c[3] = 255;
            }
            face.first = unsigned(vertices.size());
            vertices.resize(face.first + (face.count == 4 ? 6 : 3));
            auto& list = blend ? cell.overlays : cell.solids;
            fr::VulkanBatch batch{};
            encodeFace(face, blend, batch, vertices.data() + face.first, false, false, nullptr);
            if (!list.empty()) {
                auto& last = list.back();
                if (last.first + last.count == batch.first && last.texture == batch.texture &&
                    last.blend == batch.blend && last.cull == batch.cull && last.wrap == batch.wrap) {
                    last.count += batch.count;
                    continue;
                }
            }
            list.push_back(batch);
        }
    }
    cell.geometry = FrCreateGeometry(vertices);
    if (!cell.geometry) {
        cell.unavailable = true;
        cell.solids.clear();
        cell.overlays.clear();
        return false;
    }
    for (auto* list : {&cell.solids, &cell.overlays}) {
        for (auto& batch : *list) {
            batch.geometry = cell.geometry;
            FrPrepareNativeBatch(batch);
        }
        FrPrepareNativeBatches(*list);
    }
    return true;
}

static void drawDistantScene(DistantScene& scene, WORLD& world,
                             const std::array<FrTexture*, TPAGE_WORLD_NUM>& textures) {
    if (scene.fog != FrGetFogColor() || scene.start != RenderSettings.VertFogStart ||
        scene.scale != RenderSettings.VertFogMul || scene.membership.size() != size_t(world.CubeNum)) {
        buildDistantGrid(scene, world);
    }
    float transform[20]{};
    sceneTransform(transform);
    const auto* camera = FrStoreCamera(transform);
    const float depth[] = {ViewMatrix.m[RZ], ViewMatrix.m[UZ], ViewMatrix.m[LZ], ViewTrans.v[Z]};
    int budget = 8;
    for (auto& cell : scene.cells) {
        cell.active = false;
        const float z = transparentDepth(cell.centre, depth);
        if (((cell.visibility | cell.polygonMasks) & CamVisiMask) ||
            z - cell.radius < 10500 || z - cell.radius >= RenderSettings.FarClip ||
            PlaneDist(&CameraPlaneLeft, &cell.centre) >= cell.radius ||
            PlaneDist(&CameraPlaneRight, &cell.centre) >= cell.radius ||
            PlaneDist(&CameraPlaneTop, &cell.centre) >= cell.radius ||
            PlaneDist(&CameraPlaneBottom, &cell.centre) >= cell.radius)
            continue;
        if (std::any_of(cell.cubes.begin(), cell.cubes.end(),
                        [&](unsigned ci) { return world.Cube[ci].MeshFxFlag != 0; }))
            continue;
        if (!cell.geometry) {
            if (!budget || cell.unavailable)
                continue;
            --budget;
            if (!prepareDistantCell(cell, world, textures))
                continue;
        }
        cell.active = true;
        for (auto batch : cell.solids) {
            batch.camera = camera;
            batch.alphaRef = float(AlphaRef) / 255.f;
            FrSubmitNativeBatch(batch);
        }
        for (auto batch : cell.overlays) {
            batch.camera = camera;
            sceneTransparent.push_back({z, uint32_t(transparentBatches.size())});
            transparentBatches.push_back(batch);
            transparentUnderlays.push_back(false);
        }
    }
}
void FrontendScene::draw() {
    distantDetails = false;
    if (!data->originalWorld) {
        if (GameSettings.GameType == GAMETYPE_INTRO)
            applyFileLights();
        frontendTransparency = true;
        auto faces = data->faces;
        for (auto& face : faces)
            if (face.flags & POLY_MIRROR) {
                face.flags &= ~(POLY_SEMITRANS | POLY_SEMITRANS_ONE);
                if (RenderSettings.Mirror) {
                    face.flags |= POLY_SEMITRANS;
                    if (MirrorType)
                        face.flags |= POLY_SEMITRANS_ONE;
                    for (int i = 0; i < face.count; ++i)
                        face.v[i].c[3] = float((unsigned long(MirrorAlpha) >> 24) & 255);
                }
            }
        if (RenderSettings.Mirror)
            for (const auto& face : data->reflections)
                if (ViewCameraPos.v[Y] < face.mirrorHeight)
                    faces.push_back(face);
        drawFaces(faces);
        return;
    }
    static std::vector<Face> faces, environment;
    static std::vector<fr::VulkanBatch> gpuEnvironment;
    std::shared_ptr<fr::VulkanModelParams> transparentEnvironmentModel;
    static const bool cpuWorldEnvironment = std::getenv("FREEVOLT_CPU_WORLD_ENV") != nullptr;
    static const bool cpuWorldGlass = std::getenv("FREEVOLT_CPU_WORLD_GLASS") != nullptr;
    faces.clear();
    environment.clear();
    gpuEnvironment.clear();
    FrWorldEnvironmentFaces = 0;
    auto& world = *data->originalWorld;
    cacheCreationsRemaining = 32;
    if (EditMode)
        FrInvalidateStaticInstances();
    bool texturesChanged = false;
    for (size_t i = 0; i < data->textures.size(); ++i) {
        const unsigned id = data->textures[i] ? data->textures[i]->id : 0;
        if (data->textureIds[i] != id) {
            data->textureIds[i] = id;
            texturesChanged = true;
        }
    }
    if (texturesChanged || EditMode)
        data->distant.clear();
    if (texturesChanged) {
        FrInvalidateStaticInstances();
        for (auto& cubes : data->viewCubes)
            for (auto& cube : cubes) cube.clear();
    }
    const int view = FrSplitInput.racing ? std::clamp(FrSplitHudPlayer, 0, 3) : 0;
    auto& viewCubes = data->viewCubes[view];
    viewCubes.resize(world.CubeNum);
    // Only light changes require recomputing world vertex lighting. ProcessLights
    // has already removed disabled/flickering lights from this ordered list.
    const size_t lightCount = RenderSettings.Light ? size_t(AffectFixedLightCount) : 0;
    bool lightsChanged = data->lights.size() != lightCount;
    if (!lightsChanged)
        for (size_t i = 0; i < lightCount; ++i)
            if (memcmp(&data->lights[i], AffectFixedLights[i], sizeof(LIGHT))) {
                lightsChanged = true;
                break;
            }
    if (lightsChanged) {
        data->lights.resize(lightCount);
        for (size_t i = 0; i < lightCount; ++i)
            data->lights[i] = *AffectFixedLights[i];
        ++data->lightingRevision;
        ++fixedLightsRevision;
    }
    auto cacheStart = std::chrono::steady_clock::now();
    unsigned hits = 0, misses = 0, streamed = 0, deformedVertices = 0;
    unsigned streamedMesh = 0, streamedAnimation = 0, streamedEnvironment = 0, streamedOther = 0;
    static const bool streamGeometry = std::getenv("FREEVOLT_STREAM_GEOMETRY") != nullptr;
    if (data->visibilityCount != size_t(world.CubeNum)) {
        std::vector<fr::VisibilityTree::Sphere> bounds;
        bounds.reserve(world.CubeNum);
        for (int ci = 0; ci < world.CubeNum; ++ci) {
            const auto& cube = world.Cube[ci];
            fr::VisibilityTree::Sphere b{{cube.CentreX, cube.CentreY, cube.CentreZ}, cube.Radius};
            // Include the possible reflected sphere even when mirrors are currently off.
            if (cube.Model.MirrorPolyNum) {
                b.radius += (std::abs)(cube.MirrorHeight - cube.CentreY);
                b.centre[1] = cube.MirrorHeight;
            }
            bounds.push_back(b);
        }
        data->visibilityTree.build(bounds);
        data->visibilityCount = world.CubeNum;
    }
    static const bool flatVisibility = std::getenv("FREEVOLT_FLAT_VISIBILITY") != nullptr;
    if (EditMode || flatVisibility) {
        data->visibleCubes.resize(world.CubeNum);
        std::iota(data->visibleCubes.begin(), data->visibleCubes.end(), 0u);
        if (EditMode)
            data->visibilityCount = 0;
    } else
        data->visibilityTree.query(
            [](const fr::VisibilityTree::Sphere& b) {
                FrVector3 centre{{b.centre[0], b.centre[1], b.centre[2]}};
                const float z = centre.v[X] * ViewMatrix.m[RZ] + centre.v[Y] * ViewMatrix.m[UZ] +
                                centre.v[Z] * ViewMatrix.m[LZ] + ViewTrans.v[Z];
                return z + b.radius >= RenderSettings.NearClip && z - b.radius < RenderSettings.FarClip &&
                       PlaneDist(&CameraPlaneLeft, &centre) < b.radius &&
                       PlaneDist(&CameraPlaneRight, &centre) < b.radius &&
                       PlaneDist(&CameraPlaneTop, &centre) < b.radius &&
                       PlaneDist(&CameraPlaneBottom, &centre) < b.radius;
            },
            data->visibleCubes);
    // Building an additional spatial cache only pays off for large, long-range views.
    distantDetails = world.CubeNum >= 2048 && RenderSettings.FarClip > 24000 && FrUseDistantGeometry() &&
                     !EditMode && !FrPhotoActive() && !streamGeometry && sceneOpacity == 1.f;
    if (distantDetails)
        drawDistantScene(data->distant, world, data->textures);
    for (unsigned ci : data->visibleCubes) {
        if (distantDetails) {
            const int cell = data->distant.membership[ci];
            if (cell >= 0 && data->distant.cells[cell].active) continue;
        }
        auto& cube = world.Cube[ci];
        auto& m = cube.Model;
        if (cube.VisiMask & CamVisiMask) {
            hiddenFaces += m.PolyNum;
            continue;
        }
        FrVector3 centre = {{cube.CentreX, cube.CentreY, cube.CentreZ}};
        float radius = cube.Radius;
        // A real cube can be outside the frustum while its floor reflection is visible.
        if (RenderSettings.Mirror && m.MirrorPolyNum && ViewCameraPos.v[Y] < cube.MirrorHeight) {
            radius += (std::abs)(cube.MirrorHeight - centre.v[Y]);
            centre.v[Y] = cube.MirrorHeight;
        }
        float z = centre.v[X] * ViewMatrix.m[RZ] + centre.v[Y] * ViewMatrix.m[UZ] +
                  centre.v[Z] * ViewMatrix.m[LZ] + ViewTrans.v[Z];
        if (z + radius < RenderSettings.NearClip || z - radius >= RenderSettings.FarClip ||
            PlaneDist(&CameraPlaneLeft, &centre) >= radius ||
            PlaneDist(&CameraPlaneRight, &centre) >= radius ||
            PlaneDist(&CameraPlaneTop, &centre) >= radius || PlaneDist(&CameraPlaneBottom, &centre) >= radius)
            continue;
        auto& cache = viewCubes[ci];
        if (!cache.classified) {
            for (int i = 0; i < m.PolyNum; ++i) {
                if (m.PolyPtr[i].Type & POLY_SEMITRANS)
                    cache.allOpaque = false;
                if (m.PolyPtr[i].Type & POLY_ENV) {
                    cache.environmentPolygons.push_back(i);
                    if (m.PolyPtr[i].Type & POLY_SEMITRANS)
                        cache.transparentEnvironment = true;
                }
            }
            cache.classified = true;
        }
        static const bool cpuWorldLights = std::getenv("FREEVOLT_CPU_LIGHTS") != nullptr;
        static const bool streamDeformation = std::getenv("FREEVOLT_STREAM_DEFORMATION") != nullptr;
        // Water boxes ripple every cube they overlap, often a whole terrain or
        // water mesh. Deform those on the GPU instead of streaming every face
        // from the CPU in each viewport. Vertical fog stays baked from the rest
        // position (the ripple moves vertices by a few units only), and
        // transparent faces carry the same deformed model unless they use the
        // world environment map, which has its own model.
        const bool deformableWorld = !streamDeformation && !cpuWorldLights &&
                                     (cache.allOpaque || !cache.transparentEnvironment) &&
                                     cube.MeshFxFlag == MESHFX_USENEWVERTS &&
                                     !m.EnvVertNum && !m.MirrorPolyNum && !m.AnimPolyNum;
        if (deformableWorld && !cache.deformationGeometry) {
            cache.clear();
            cache.order.clear();
            cache.worldLightRevision = 0;
            cache.deformationGeometry = true;
        }
        const bool gpuWorldEligible = !streamGeometry && !cache.unavailable &&
                                      (cache.geometry || cacheCreationsRemaining) && FrCollectCubeLights &&
                                      !cpuWorldLights && !EditMode && !m.EnvVertNum && !m.MirrorPolyNum &&
                                      (!cube.MeshFxFlag || deformableWorld) && !m.AnimPolyNum && sceneOpacity == 1.f;
        if (gpuWorldEligible) {
            if (cache.worldLightRevision != data->lightingRevision) {
                const auto count = FrCollectCubeLights(&cube);
                if (count || cache.worldModel || deformableWorld) {
                    if (!cache.worldModel) {
                        cache.clear();
                        cache.worldModel = std::make_shared<fr::VulkanModelParams>();
                        auto& params = *cache.worldModel;
                        params.values[0] = params.values[5] = params.values[10] = params.values[34] = 1;
                        auto attributes = std::make_shared<std::vector<std::array<float, 8>>>(m.VertNum);
                        for (int i = 0; i < m.VertNum; ++i) {
                            const auto& vertex = m.VertPtr[i];
                            (*attributes)[i] = {vertex.nx, vertex.ny, vertex.nz, vertex.z, 0, 0, 0, 0};
                        }
                        params.vertices = attributes;
                        params.retainVertices = true;
                    }
                    FrMatrix3 identity;
                    SetMatUnit(&identity);
                    const FrVector3 origin{};
                    FrPrepareInstanceLighting(&cube, &identity, &origin, 0);
                    cache.worldModel->lights = instanceLights;
                    instanceLights.reset();
                }
                cache.worldLightRevision = data->lightingRevision;
            }
            if (cache.worldModel)
                FrKeepModelParams(cache.worldModel);
            cube.Lit = 0;
            cache.lightingRevision = data->lightingRevision;
            cache.lightingResult = 0;
        } else {
            if (cache.worldModel) {
                cache.clear();
                cache.worldModel.reset();
                cache.lightingRevision = 0;
            }
            cache.worldLightRevision = 0;
            if (FrLightVisibleCube) {
                if (cache.lightingRevision != data->lightingRevision) {
                    cache.lightingResult = FrLightVisibleCube(&cube);
                    cache.lightingRevision = data->lightingRevision;
                }
                cube.Lit = cache.lightingResult;
            }
        }
        const bool gpuWorld = gpuWorldEligible && bool(cache.worldModel);
        auto worldModel = cache.worldModel;
        if (gpuWorld && deformableWorld) {
            deformedVertices += m.VertNum;
            worldModel = FrAcquireModelParams();
            *worldModel = *cache.worldModel;
            worldModel->values[44] = 3;
            auto attributes = std::make_shared<std::vector<std::array<float, 8>>>(m.VertNum);
            for (int i = 0; i < m.VertNum; ++i) {
                const auto& vertex = m.VertPtr[i];
                (*attributes)[i] = {vertex.nx, vertex.ny, vertex.nz, vertex.z,
                                    vertex.x2, vertex.y2, vertex.z2, 0};
            }
            worldModel->vertices = attributes;
            worldModel->retainVertices = false;
            FrKeepModelParams(worldModel);
        }
        const bool retainEnvironment = cache.transparentEnvironment && !cpuWorldEnvironment && !cpuWorldGlass &&
                                       !cube.MeshFxFlag && !m.AnimPolyNum && sceneFog && !EditMode;
        const unsigned environmentTexture = retainEnvironment && RenderSettings.Env &&
            TexInfo[TPAGE_ENVSTILL].Texture ? TexInfo[TPAGE_ENVSTILL].Texture->id : 0;
        if (cache.transparentEnvironmentTexture != environmentTexture) {
            cache.clear();
            cache.transparentEnvironmentTexture = environmentTexture;
        }
        if (environmentTexture && !transparentEnvironmentModel) {
            transparentEnvironmentModel = FrAcquireModelParams();
            auto& params = *transparentEnvironmentModel;
            params = {};
            params.values[0] = params.values[5] = params.values[10] = params.values[34] = 1;
            params.values[15] = params.values[19] = params.values[23] = .5f;
            params.values[27] = 4;
            std::copy(ViewCameraPos.v, ViewCameraPos.v + 3, params.values + 20);
            std::copy(ViewCameraMatrix.mv[U].v, ViewCameraMatrix.mv[U].v + 3, params.values + 24);
            FrKeepModelParams(transparentEnvironmentModel);
        }
        const bool retain = !streamGeometry && !cache.unavailable && (!cube.MeshFxFlag || (deformableWorld && gpuWorld)) && !m.AnimPolyNum &&
                            (!cache.transparentEnvironment || retainEnvironment) && sceneOpacity == 1.f &&
                            (cache.geometry || cacheCreationsRemaining);
        bool cached = false;
        if (retain) {
            if (!faces.empty()) {
                drawFaces(faces);
                faces.clear();
            }
            if (retainedMatches(cache, cube)) {
                hits += m.PolyNum;
                drawRetainedCube(cache, worldModel, transparentEnvironmentModel);
                cached = true;
                if (!m.EnvVertNum || !RenderSettings.Env)
                    continue;
            } else
                misses += m.PolyNum;
        } else {
            streamed += m.PolyNum;
            // Mutually exclusive first rejection reason, in retention-test order.
            if (cube.MeshFxFlag && !(deformableWorld && gpuWorld)) streamedMesh += m.PolyNum;
            else if (m.AnimPolyNum) streamedAnimation += m.PolyNum;
            else if (cache.transparentEnvironment) streamedEnvironment += m.PolyNum;
            else streamedOther += m.PolyNum;
        }
        if (cached && RenderSettings.Env && TexInfo[TPAGE_ENVSTILL].Texture &&
            queueWorldEnvironment(cache, cube, data->lightingRevision, gpuEnvironment))
            continue;
        const size_t environmentStart = environment.size();
        static std::vector<unsigned char> environmentKey;
        environmentKey.clear();
        const bool cacheEnvironment = cached && RenderSettings.Env && TexInfo[TPAGE_ENVSTILL].Texture;
        if (cacheEnvironment) {
            auto append = [&](const void* pointer, size_t bytes) {
                const auto* p = static_cast<const unsigned char*>(pointer);
                environmentKey.insert(environmentKey.end(), p, p + bytes);
            };
            append(&ViewCameraPos, sizeof(ViewCameraPos));
            append(&ViewCameraMatrix, sizeof(ViewCameraMatrix));
            append(&CamVisiMask, sizeof(CamVisiMask));
            append(&data->lightingRevision, sizeof(data->lightingRevision));
            append(&TexInfo[TPAGE_ENVSTILL].Texture, sizeof(TexInfo[TPAGE_ENVSTILL].Texture));
            if (cache.environmentKey == environmentKey) {
                environment.insert(environment.end(), cache.environmentFaces.begin(),
                                   cache.environmentFaces.end());
                FrWorldEnvironmentFaces += unsigned(cache.environmentFaces.size());
                continue;
            }
        }
        for (int a = 0; a < m.AnimPolyNum; ++a) {
            auto& anim = m.AnimPolyPtr[a];
            auto& frame = *anim.Anim->CurrentFrame;
            anim.Poly->Tpage = short(frame.Tpage);
            memcpy(&anim.Poly->tu0, &frame.u0, 8 * sizeof(float));
        }
        const int polygonCount = cached ? int(cache.environmentPolygons.size()) : m.PolyNum;
        // Environment projection depends on the shared world vertex and camera,
        // not on the incident polygon. Compute it once per vertex per cube.
        struct WorldEnvironmentVertex { float u, v; long rgb; bool ready = false; };
        static std::vector<WorldEnvironmentVertex> environmentVertices;
        environmentVertices.clear();
        if (RenderSettings.Env && m.EnvVertNum)
            environmentVertices.resize(m.VertNum);
        if (gpuWorld)
            modelCorners.resize(m.PolyNum);
        for (int pindex = 0; pindex < polygonCount; ++pindex) {
            const int pi = cached ? cache.environmentPolygons[pindex] : pindex;
            auto& poly = m.PolyPtr[pi];
            // These highlights are already queued beside their retained bases.
            if (cached && retainEnvironment && (poly.Type & POLY_SEMITRANS)) {
                continue;
            }
            if (poly.VisiMask & CamVisiMask) {
                ++hiddenFaces;
                continue;
            }
            Face face{};
            face.flags = poly.Type;
            face.count = (poly.Type & POLY_QUAD) ? 4 : 3;
            face.page = poly.Tpage;
            face.texture =
                face.page >= 0 && face.page < TPAGE_WORLD_NUM ? data->textures[face.page] : nullptr;
            WORLD_VERTEX* verts[] = {poly.v0, poly.v1, poly.v2, poly.v3};
            long colors[] = {poly.rgb0, poly.rgb1, poly.rgb2, poly.rgb3};
            if (cube.Lit)
                for (int k = 0; k < face.count; ++k)
                    ModelAddGouraudAlpha(reinterpret_cast<MODEL_RGB*>(&colors[k]), &verts[k]->r,
                                         reinterpret_cast<MODEL_RGB*>(&colors[k]));
            const float* uv = &poly.tu0;
            for (int v = 0; v < face.count; ++v) {
                auto* p = verts[v];
                face.v[v].p =
                    *reinterpret_cast<FrVector3*>((cube.MeshFxFlag & MESHFX_USENEWVERTS) && !(deformableWorld && gpuWorld) ? &p->x2 : &p->x);
                face.v[v].u = uv[v * 2];
                face.v[v].v = uv[v * 2 + 1];
                for (int k = 0; k < 4; ++k)
                    face.v[v].c[k] = (colors[v] >> (8 * k)) & 255;
                if (!(poly.Type & POLY_SEMITRANS))
                    face.v[v].c[3] = 255;
            }
            if (gpuWorld) {
                face.model = worldModel;
                face.gpu = pi;
                for (int j = 0; j < face.count; ++j) {
                    auto& corner = modelCorners[pi][j];
                    corner.local = face.v[j].p;
                    corner.vertex = unsigned(verts[j] - m.VertPtr);
                    const uint32_t rgb = uint32_t(colors[j]);
                    corner.base = (rgb & 0xff00ff00) | ((rgb >> 16) & 255) | ((rgb & 255) << 16);
                    if (!(poly.Type & POLY_SEMITRANS))
                        corner.base |= 0xff000000;
                }
            }
            if (!cached)
                faces.push_back(face);
            if (RenderSettings.Env && (poly.Type & POLY_ENV) && TexInfo[TPAGE_ENVSTILL].Texture) {
                // The base pass performs the same winding rejection. Avoid
                // projecting highlights that cannot contribute any fragments.
                const bool retainHighlight = retain && retainEnvironment && (poly.Type & POLY_SEMITRANS);
                if (!retainHighlight && backFacing(face))
                    continue;
                Face shine = face;
                shine.environment = true;
                shine.texture = TexInfo[TPAGE_ENVSTILL].Texture;
                if (retainHighlight) {
                    shine.worldEnvironment = true;
                    shine.model = transparentEnvironmentModel;
                }
                for (int v = 0; v < face.count; ++v) {
                    auto* p = verts[v];
                    if (retainHighlight) {
                        shine.v[v].n = {{p->nx, p->ny, p->nz}};
                        long rgb = p->EnvRGB;
                        if (cube.Lit)
                            ModelAddGouraud(reinterpret_cast<MODEL_RGB*>(&p->EnvRGB), &p->r,
                                            reinterpret_cast<MODEL_RGB*>(&rgb));
                        for (int k = 0; k < 3; ++k) shine.v[v].c[k] = (rgb >> (k * 8)) & 255;
                        shine.v[v].c[3] = 255;
                        continue;
                    }
                    if (environmentVertices.empty()) environmentVertices.resize(m.VertNum);
                    auto& projected = environmentVertices[size_t(p - m.VertPtr)];
                    if (!projected.ready) {
                        FrVector3 sight, right, up;
                        SubVector(&face.v[v].p, &ViewCameraPos, &sight);
                        NormalizeVec(&sight);
                        VecCrossVec(&ViewCameraMatrix.mv[U], &sight, &right);
                        VecCrossVec(&sight, &right, &up);
                        FrVector3 normal = {{p->nx, p->ny, p->nz}};
                        projected.u = VecDotVec(&normal, &right) * .5f + .5f;
                        projected.v = VecDotVec(&normal, &up) * .5f + .5f;
                        projected.rgb = p->EnvRGB;
                        if (cube.Lit)
                            ModelAddGouraud(reinterpret_cast<MODEL_RGB*>(&p->EnvRGB), &p->r,
                                            reinterpret_cast<MODEL_RGB*>(&projected.rgb));
                        projected.ready = true;
                    }
                    shine.v[v].u = projected.u;
                    shine.v[v].v = projected.v;
                    long rgb = projected.rgb;
                    for (int k = 0; k < 3; ++k)
                        shine.v[v].c[k] = (rgb >> (k * 8)) & 255;
                    shine.v[v].c[3] = 255;
                }
                if (!retainHighlight) ++FrWorldEnvironmentFaces;
                // Keep glass and its highlight adjacent in the transparent depth sort.
                if (poly.Type & POLY_SEMITRANS) {
                    shine.flags |= POLY_SEMITRANS_ONE;
                    faces.push_back(shine);
                } else
                    environment.push_back(shine);
            }
        }
        if (cacheEnvironment) {
            cache.environmentKey = environmentKey;
            cache.environmentFaces.assign(environment.begin() + environmentStart, environment.end());
        }
        if (!cached && RenderSettings.Mirror && ViewCameraPos.v[Y] < cube.MirrorHeight)
            for (int pi = 0; pi < m.MirrorPolyNum; ++pi) {
                auto& poly = m.MirrorPolyPtr[pi];
                if (poly.VisiMask & CamVisiMask)
                    continue;
                Face f{};
                f.reflection = true;
                f.flags = poly.Type;
                f.count = (poly.Type & POLY_QUAD) ? 4 : 3;
                f.texture =
                    poly.Tpage >= 0 && poly.Tpage < TPAGE_WORLD_NUM ? data->textures[poly.Tpage] : nullptr;
                WORLD_MIRROR_VERTEX* verts[] = {poly.v0, poly.v1, poly.v2, poly.v3};
                long colors[] = {poly.rgb0, poly.rgb1, poly.rgb2, poly.rgb3};
                const float* uv = &poly.tu0;
                for (int j = 0; j < f.count; ++j) {
                    auto* v = verts[j];
                    f.v[j].p = {{v->x, v->y, v->z}};
                    if (cube.MeshFxFlag & MESHFX_USENEWVERTS) {
                        auto* real = v->RealVertex;
                        f.v[j].p = {{real->x2, v->y + real->y - real->y2, real->z2}};
                    }
                    f.v[j].mirrorFog = v->VertFog;
                    f.v[j].u = uv[j * 2];
                    f.v[j].v = uv[j * 2 + 1];
                    for (int k = 0; k < 4; ++k)
                        f.v[j].c[k] = (colors[j] >> (k * 8)) & 255;
                    if (!(f.flags & POLY_SEMITRANS))
                        f.v[j].c[3] = 255;
                }
                faces.push_back(f);
            }
        if (retain && !cached) {
            if (!cache.geometry)
                --cacheCreationsRemaining;
            retainCube(cache, cube, faces);
            if (cache.geometry)
                drawRetainedCube(cache, worldModel, transparentEnvironmentModel);
            else
                drawFaces(faces);
            faces.clear();
        }
        // A newly lit cube can invalidate its old geometry after the frame's
        // cache budget is exhausted. Its GPU corner indices still belong to
        // this cube: encode them before the next cube overwrites modelCorners.
        if (gpuWorld && !faces.empty()) {
            drawFaces(faces);
            faces.clear();
        }
    }
    if (!FrDrawInstances)
        for (const auto& f : data->faces)
            if (f.instance)
                faces.push_back(f);
    drawFaces(faces);
    drawFaces(environment, true);
    for (const auto& batch : gpuEnvironment)
        FrSubmitNativeBatch(batch);
    auto instanceStart = std::chrono::steady_clock::now();
    modelHits = modelMisses = modelDisabled = modelDraws = 0;
    ++instanceDrawFrame;
    if (FrDrawInstances) {
        instanceTextures = &data->textures;
        FrDrawInstances();
        instanceTextures = nullptr;
    }
    if (std::getenv("FREEVOLT_PROFILE")) {
        static unsigned n = 0;
        if (!(n++ % 600))
            printf("MODELS draws=%u hits=%u misses=%u disabled=%u\n", modelDraws, modelHits, modelMisses,
                   modelDisabled);
    }
    if (std::getenv("FREEVOLT_PROFILE")) {
        static unsigned n = 0;
        if (!(n++ % 600))
            printf("CACHE hit=%u miss=%u streamed=%u world=%.3f instances=%.3f ms deformedVertices=%u "
                   "streamMesh=%u streamAnimation=%u streamEnvironment=%u streamOther=%u\n", hits, misses, streamed,
                   std::chrono::duration<double, std::milli>(instanceStart - cacheStart).count(),
                   std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - instanceStart)
                       .count(), deformedVertices, streamedMesh, streamedAnimation, streamedEnvironment, streamedOther);
    }
}
// Edge glints follow the view-facing normals of reflective model polygons.
// Keep their geometry local to this draw; shared models must not retain highlights.
static void drawModelGlints(MODEL* model, FrMatrix3* matrix, FrVector3* position, short flags) {
    FrVector3 look;
    TransposeRotVector(matrix, &ViewCameraMatrix.mv[L], &look);
    if (Length(&look) < .00001f)
        return;
    NormalizeVector(&look);
    std::vector<Face> glints;
    const float seconds = float(TIME2MS(TimerCurrent)) * .001f;
    for (int i = 0; i < model->PolyNum; ++i) {
        const auto& poly = model->PolyPtr[i];
        if (!(poly.Type & POLY_ENV))
            continue;
        MODEL_VERTEX* vertices[] = {poly.v0, poly.v1, poly.v2, poly.v3};
        const int count = (poly.Type & POLY_QUAD) ? 4 : 3;
        for (int edge = 0; edge < count; ++edge) {
            auto* a = vertices[edge];
            auto* b = vertices[(edge + 1) % count];
            FrVector3 tangent = {{b->x - a->x, b->y - a->y, b->z - a->z}};
            if (Length(&tangent) < .00001f)
                continue;
            NormalizeVector(&tangent);
            const float t = DotProduct(&look, &tangent) * .75f + .5f;
            if (t < 0 || t > 1)
                continue;
            FrVector3 normal = {
                {a->nx + (b->nx - a->nx) * t, a->ny + (b->ny - a->ny) * t, a->nz + (b->nz - a->nz) * t}};
            if (Length(&normal) < .00001f)
                continue;
            NormalizeVector(&normal);
            const float strength = std::clamp((-DotProduct(&look, &normal) - .8f) * 5.f, 0.f, 1.f);
            if (strength <= 0)
                continue;
            const float* va = (flags & MODEL_USENEWVERTS) ? &a->x2 : &a->x;
            const float* vb = (flags & MODEL_USENEWVERTS) ? &b->x2 : &b->x;
            FrVector3 local, centre;
            for (int k = 0; k < 3; ++k)
                local.v[k] = va[k] + (vb[k] - va[k]) * t;
            if (flags & MODEL_SCALE)
                VecMulScalar(&local, ModelScale);
            RotTransVector(matrix, position, &local, &centre);
            FrMatrix3 facing;
            BuildLookMatrixForward(&centre, &ViewCameraPos, &facing);
            // Small view-depth bias keeps the flare above its own surface.
            for (int k = 0; k < 3; ++k)
                centre.v[k] -= ViewCameraMatrix.mv[L].v[k] * 24.f;
            for (int layer = 0; layer < 2; ++layer) {
                const float angle = seconds * (layer ? .4f : .2f) * RAD, c = cosf(angle), sn = sinf(angle),
                            size = strength * 9.6f;
                Face f{};
                f.count = 4;
                f.flags = POLY_DOUBLE | POLY_SEMITRANS | POLY_SEMITRANS_ONE;
                f.page = TPAGE_FX1;
                f.texture = TexInfo[TPAGE_FX1].Texture;
                for (int j = 0; j < 4; ++j) {
                    const float x = (j == 0 || j == 3) ? -size : size, y = j < 2 ? -size : size;
                    for (int k = 0; k < 3; ++k)
                        f.v[j].p.v[k] = centre.v[k] + facing.mv[R].v[k] * (x * c - y * sn) +
                                        facing.mv[U].v[k] * (x * sn + y * c);
                    f.v[j].u = .75f + ((j == 0 || j == 3) ? 0 : .25f);
                    f.v[j].v = .25f + (j < 2 ? 0 : .25f);
                    f.v[j].c[0] = EnvRgb.b * strength;
                    f.v[j].c[1] = EnvRgb.g * strength;
                    f.v[j].c[2] = EnvRgb.r * strength;
                    f.v[j].c[3] = 255;
                }
                glints.push_back(f);
            }
        }
    }
    drawFaces(glints);
}
// Feed the original object handlers' mutable model/UV data into Vulkan.
extern float EnvXoffset, EnvYoffset, EnvScale;
void DrawModel(MODEL* model, FrMatrix3* matrix, FrVector3* position, short flags) {
    std::fill(modelDeformation, modelDeformation + 8, 0.f);
    const bool staticHint = !unmirrorModels && ((flags & MODEL_STATIC_CACHE) != 0 || instanceTextures != nullptr);
    const bool immutableMesh = (flags & MODEL_IMMUTABLE_MESH) && !EditMode;
    flags &= ~(MODEL_STATIC_CACHE | MODEL_IMMUTABLE_MESH);
    if (FrModelMeshFx)
        FrModelMeshFx(model, matrix, position, &flags);
    FrMatrix3 counterMatrix;
    FrVector3 counterPosition;
    if (unmirrorModels) {
        counterMatrix = *matrix;
        for (int axis = 0; axis < 3; ++axis) CounterReflect(counterMatrix.mv[axis]);
        for (int axis = 0; axis < 3; ++axis)
            counterPosition.v[axis] = position->v[axis] - unmirrorOrigin.v[axis];
        CounterReflect(counterPosition);
        for (int axis = 0; axis < 3; ++axis) counterPosition.v[axis] += unmirrorOrigin.v[axis];
        matrix = &counterMatrix;
        position = &counterPosition;
    }
    // Composed/water effects supply already-deformed positions. Legacy lights
    // use the original positions, so retain that CPU path for these draws.
    if (instanceLights && (flags & MODEL_USENEWVERTS) && !modelDeformation[4]) {
        AddModelLight(model, position, matrix);
        instanceLights.reset();
    }
    const auto* modelTextures =
        instanceTextures ? instanceTextures : (trackModels.count(model) ? trackTextures : nullptr);
    auto makeModelParams = [&]() {
        auto modelParams = FrAcquireModelParams();
        auto* mp = modelParams->values;
        for (int axis = 0; axis < 3; ++axis) {
            for (int k = 0; k < 3; ++k)
                mp[axis * 4 + k] = matrix->m[k * 3 + axis];
            mp[axis * 4 + 3] = position->v[axis];
        }
        mp[32] = 1;
        mp[33] = (flags & MODEL_ADDLIT) ? float(ModelAddLit) : 0;
        mp[34] = (flags & MODEL_SCALE) ? ModelScale : 1;
        modelParams->lights = instanceLights;
        mp[36] = ModelGhostSineOffset;
        mp[37] = ModelGhostSinePos;
        mp[38] = ModelGhostFadeMul;
        mp[39] = (flags & MODEL_GHOST) ? 1.f : 0.f;
        std::copy(modelDeformation, modelDeformation + 8, mp + 40);
        FrKeepModelParams(modelParams);
        return modelParams;
    };
    auto fillAttributes = [&](const std::shared_ptr<fr::VulkanModelParams>& params) {
        auto attributes = std::make_shared<std::vector<std::array<float, 8>>>(
            (instanceLights || !staticHint || (flags & (MODEL_ENV | MODEL_ENVGOOD)) || modelDeformation[4])
                ? model->VertNum
                : 0);
        for (size_t i = 0; i < attributes->size(); ++i) {
            const auto& vertex = model->VertPtr[i];
            auto& a = (*attributes)[i];
            a[0] = vertex.nx;
            a[1] = vertex.ny;
            a[2] = vertex.nz;
            a[3] = vertex.z;
            if ((flags & MODEL_LIT) && !instanceLights) {
                a[4] = float(vertex.r);
                a[5] = float(vertex.g);
                a[6] = float(vertex.b);
            }
        }
        params->vertices = attributes;
        params->retainVertices = staticHint && !(flags & MODEL_USENEWVERTS);
    };
    std::shared_ptr<fr::VulkanModelParams> modelParams, environmentParams;
    FrVector3 delta, localCamera{}, localUp{};
    if (RenderSettings.Env && (flags & (MODEL_ENV | MODEL_ENVGOOD))) {
        modelParams = makeModelParams();
        environmentParams = FrAcquireModelParams();
        *environmentParams = *modelParams;
        FrKeepModelParams(environmentParams);
        auto* ep = environmentParams->values;
        for (int k = 0; k < 3; ++k) {
            ep[12 + k] = EnvMatrix.m[k * 3 + X];
            ep[16 + k] = EnvMatrix.m[k * 3 + Y];
        }
        ep[15] = EnvXoffset;
        ep[19] = EnvYoffset;
        SubVector(&ViewCameraPos, position, &delta);
        TransposeRotVector(matrix, &delta, &localCamera);
        TransposeRotVector(matrix, &ViewCameraMatrix.mv[U], &localUp);
        std::copy(localCamera.v, localCamera.v + 3, ep + 20);
        ep[23] = EnvScale;
        std::copy(localUp.v, localUp.v + 3, ep + 24);
        ep[27] = (flags & MODEL_ENVGOOD) ? 2.f : 1.f;
        ep[28] = EnvRgb.r;
        ep[29] = EnvRgb.g;
        ep[30] = EnvRgb.b;
        // Reflections follow the model's normal fog and far clipping, just
        // like ground effects; no separate 2000-3000-unit fade/cutoff.
        ep[31] = 100.f;
    }
    RetainedModel* capture = nullptr;
    static const bool streamModels = std::getenv("FREEVOLT_STREAM_GEOMETRY") != nullptr ||
                                     std::getenv("FREEVOLT_STREAM_MODELS") != nullptr;
    // Rigid opaque models can retain local geometry even while rotating or
    // moving. Their matrix, signed lighting and environment inputs are already
    // shader parameters. Keep the existing path for transparency, reflections,
    // deformations and position-dependent vertical fog.
    const bool reflectedModel = (flags & MODEL_MIRROR) && RenderSettings.Mirror &&
                                MirrorHeight - position->v[Y] > -MIRROR_OVERLAP_TOL;
    static const bool shaderMirrors = std::getenv("FREEVOLT_CPU_MODEL_MIRRORS") == nullptr;
    const bool retainReflection = shaderMirrors && FrSupportsShaderModelMirrors() &&
                                  trainFade[6] <= 0 && !trainDepthOnly;
    if (!staticHint && !streamModels && !modelOverlay && sceneOpacity == 1.f && !RenderSettings.VertFogMul &&
        (!reflectedModel || retainReflection) && !(flags & (MODEL_USENEWVERTS | MODEL_GHOST | MODEL_NODRAW))) {
        static const bool rescanMaterials = std::getenv("FREEVOLT_RESCAN_MODEL_MATERIALS") != nullptr;
        const auto found = localModels.find({model, model->PolyRGB});
        const bool retainMaterials = immutableMesh && !rescanMaterials;
        const bool reuseMaterials = retainMaterials && found != localModels.end() &&
            found->second.materialRevision == staticInstanceRevision &&
            found->second.materialPolygons == model->PolyPtr &&
            found->second.materialPolygonCount == model->PolyNum;
        // A mutable/editor draw may change material assignments without bumping
        // the immutable-mesh revision. Do not reuse its old classification later.
        if (!retainMaterials && found != localModels.end()) found->second.materialRevision = 0;
        bool opaque = true;
        for (int i = 0; !reuseMaterials && i < model->PolyNum; ++i)
            if (model->PolyPtr[i].Type & POLY_SEMITRANS) {
                opaque = false;
                break;
            }
        if (opaque && model->PolyNum &&
            (localModels.size() < 512 || found != localModels.end())) {
            auto& cached = found != localModels.end() ? found->second : localModels[{model, model->PolyRGB}];
            if (retainMaterials && !reuseMaterials) {
                cached.texturePages.clear();
                for (int i = 0; i < model->PolyNum; ++i)
                    cached.texturePages.push_back(model->PolyPtr[i].Tpage);
                std::sort(cached.texturePages.begin(), cached.texturePages.end());
                cached.texturePages.erase(std::unique(cached.texturePages.begin(), cached.texturePages.end()),
                                          cached.texturePages.end());
                cached.materialRevision = staticInstanceRevision;
                cached.materialPolygons = model->PolyPtr;
                cached.materialPolygonCount = model->PolyNum;
            }
            static std::vector<unsigned char> key;
            key.clear();
            auto append = [&](const void* source, size_t bytes) {
                const auto* p = static_cast<const unsigned char*>(source);
                key.insert(key.end(), p, p + bytes);
            };
            append(&unmirrorModels, sizeof(unmirrorModels));
            append(&immutableMesh, sizeof(immutableMesh));
            if (immutableMesh) {
                // Rigid track props change their transforms, not their source
                // mesh. Texture bindings and per-draw parameters remain live.
                append(&staticInstanceRevision, sizeof(staticInstanceRevision));
                append(&model->PolyPtr, sizeof(model->PolyPtr));
                append(&model->VertPtr, sizeof(model->VertPtr));
                append(&model->PolyNum, sizeof(model->PolyNum));
                append(&model->VertNum, sizeof(model->VertNum));
            } else {
                append(model->PolyPtr, size_t(model->PolyNum) * sizeof(MODEL_POLY));
                append(model->PolyRGB, size_t(model->PolyNum) * sizeof(POLY_RGB));
                const size_t start = key.size();
                key.resize(start + size_t(model->VertNum) * 3 * sizeof(float));
                for (int i = 0; i < model->VertNum; ++i)
                    memcpy(key.data() + start + size_t(i) * 3 * sizeof(float), &model->VertPtr[i].x,
                           3 * sizeof(float));
                // Reserve the strided normal payload once. Per-vertex insert()
                // repeats vector growth/bounds bookkeeping for every car part.
                const size_t normalStart = key.size();
                key.resize(normalStart + size_t(model->VertNum) * 3 * sizeof(float));
                for (int i = 0; i < model->VertNum; ++i)
                    memcpy(key.data() + normalStart + size_t(i) * 3 * sizeof(float),
                           &model->VertPtr[i].nx, 3 * sizeof(float));
            }
            const auto fog = FrGetFogColor();
            append(&fog, sizeof(fog));
            const size_t textureStart = key.size();
            // Geometry revisions cover material assignments, but texture slots
            // remain live. Resolve each distinct referenced slot on every draw.
            const size_t textureCount = retainMaterials ? cached.texturePages.size() : size_t(model->PolyNum);
            key.resize(textureStart + textureCount * sizeof(unsigned));
            for (size_t i = 0; i < textureCount; ++i) {
                const int page = retainMaterials ? cached.texturePages[i] : model->PolyPtr[i].Tpage;
                auto* texture = modelTextures && page >= 0 && page < TPAGE_WORLD_NUM
                                    ? (*modelTextures)[page]
                                    : (page >= 0 && page < 256 ? TexInfo[page].Texture : nullptr);
                const unsigned id = texture ? texture->id : 0;
                memcpy(key.data() + textureStart + size_t(i) * sizeof(id), &id, sizeof(id));
            }
            if (cached.key != key) {
                cached.key = key;
                cached.ready = false;
                cached.attributes.reset();
            } else if (!cached.ready && !cached.disabled &&
                       (cached.geometry || cacheCreationsRemaining >= 2)) {
                if (!cached.geometry)
                    cacheCreationsRemaining -= 2;
                if (!modelParams)
                    modelParams = makeModelParams();
                static std::vector<fr::VulkanVertex> baseVertices, envVertices;
                baseVertices.clear();
                envVertices.clear();
                cached.base.clear();
                cached.environment.clear();
                modelCorners.resize(model->PolyNum);
                auto emit = [&](Face& face, std::vector<fr::VulkanVertex>& vertices,
                                std::vector<fr::VulkanBatch>& draws) {
                    const unsigned first = unsigned(vertices.size());
                    unsigned count = face.count == 4 ? 6 : 3;
                    vertices.resize(first + count);
                    fr::VulkanBatch batch;
                    encodeFace(face, false, batch, vertices.data() + first, false, false, nullptr);
                    batch.first = first;
                    batch.model = nullptr;
                    if (face.flags & POLY_DOUBLE) {
                        vertices.resize(first + count * 2);
                        for (unsigned t = 0; t < count; t += 3)
                            for (unsigned c = 0; c < 3; ++c)
                                vertices[first + count + t + c] = vertices[first + t + 2 - c];
                        count *= 2;
                        batch.count = count;
                        batch.cull = 1;
                    }
                    if (!draws.empty() && draws.back().texture == batch.texture &&
                        draws.back().cull == batch.cull) {
                        draws.back().count += count;
                        return;
                    }
                    draws.push_back(batch);
                };
                for (int i = 0; i < model->PolyNum; ++i) {
                    const auto& poly = model->PolyPtr[i];
                    Face face{};
                    face.unmirrored = unmirrorModels;
                    face.flags = poly.Type;
                    face.count = (poly.Type & POLY_QUAD) ? 4 : 3;
                    face.gpu = i;
                    face.model = modelParams;
                    face.page = poly.Tpage;
                    face.texture =
                        modelTextures && poly.Tpage >= 0 && poly.Tpage < TPAGE_WORLD_NUM
                            ? (*modelTextures)[poly.Tpage]
                            : (poly.Tpage >= 0 && poly.Tpage < 256 ? TexInfo[poly.Tpage].Texture : nullptr);
                    MODEL_VERTEX* vertices[] = {poly.v0, poly.v1, poly.v2, poly.v3};
                    const float* uv = &poly.tu0;
                    for (int j = 0; j < face.count; ++j) {
                        const auto& rgb = model->PolyRGB[i].rgb[j];
                        auto& corner = modelCorners[i][j];
                        corner.local = {{vertices[j]->x, vertices[j]->y, vertices[j]->z}};
                        corner.vertex = unsigned(vertices[j] - model->VertPtr);
                        corner.base =
                            uint32_t(rgb.r) | (uint32_t(rgb.g) << 8) | (uint32_t(rgb.b) << 16) | 0xff000000;
                        face.v[j].p = corner.local;
                        face.v[j].u = uv[j * 2];
                        face.v[j].v = uv[j * 2 + 1];
                        face.v[j].c[3] = 255;
                    }
                    emit(face, baseVertices, cached.base);
                    if (!(poly.Type & POLY_NOENV)) {
                        face.environment = true;
                        face.texture = TexInfo[EnvTpage].Texture;
                        emit(face, envVertices, cached.environment);
                    }
                }
                // Models can be drawn with different layouts in the main and
                // rocket views. Never overwrite geometry queued by either view.
                FrDestroyGeometry(cached.geometry);
                cached.geometry = FrCreateGeometry(baseVertices);
                if (!envVertices.empty()) {
                    FrDestroyGeometry(cached.environmentGeometry);
                    cached.environmentGeometry = FrCreateGeometry(envVertices);
                }
                cached.ready = cached.geometry && (envVertices.empty() || cached.environmentGeometry);
                cached.disabled = !cached.ready;
                if (cached.disabled) {
                    FrDestroyGeometry(cached.geometry);
                    FrDestroyGeometry(cached.environmentGeometry);
                    cached.geometry = cached.environmentGeometry = 0;
                }
                for (auto& batch : cached.base) {
                    batch.geometry = cached.geometry;
                    FrPrepareNativeBatch(batch);
                }
                for (auto& batch : cached.environment) {
                    batch.geometry = cached.environmentGeometry;
                    FrPrepareNativeBatch(batch);
                }
                // These lists are immutable and keep their polygon order. Pack
                // compatible ranges once, rather than dispatching each material
                // fragment again for every instance and split-screen viewport.
                cached.reflection.clear();
                if (shaderMirrors && FrSupportsShaderModelMirrors()) {
                    cached.reflection = cached.base;
                    for (auto& batch : cached.reflection) {
                        batch.cull = batch.cull == 1 ? 2 : batch.cull == 2 ? 1 : 0;
                        FrPrepareNativeBatch(batch);
                    }
                    FrPrepareNativeBatches(cached.reflection);
                }
                FrPrepareNativeBatches(cached.base);
                FrPrepareNativeBatches(cached.environment);
            }
            if (cached.ready) {
                if (!modelParams)
                    modelParams = makeModelParams();
                const bool immutableAttributes = !(flags & MODEL_LIT) || bool(instanceLights);
                if (immutableAttributes && cached.attributes)
                    modelParams->vertices = cached.attributes;
                else {
                    fillAttributes(modelParams);
                    if (immutableAttributes)
                        cached.attributes = modelParams->vertices;
                }
                modelParams->retainVertices = immutableAttributes;
                if (environmentParams) {
                    environmentParams->vertices = modelParams->vertices;
                    environmentParams->retainVertices = modelParams->retainVertices;
                }
                static const std::vector<Face> empty;
                drawFaces(empty);
                float values[20]{};
                sceneTransform(values);
                const auto* camera = FrStoreCamera(values);
                for (auto batch : cached.base) {
                    batch.camera = camera;
                    batch.model = modelParams.get();
                    batch.alphaRef = float(AlphaRef) / 255.f;
                    FrSubmitNativeBatch(batch);
                }
                if (reflectedModel) {
                    static const bool profileMirrors = std::getenv("FREEVOLT_PROFILE_DETAIL") != nullptr;
                    static bool reportedMirrorPath = false;
                    if (profileMirrors && !reportedMirrorPath) {
                        printf("MODEL_MIRRORS retained shader path active\n");
                        reportedMirrorPath = true;
                    }
                    auto reflected = FrAcquireModelParams();
                    *reflected = *modelParams;
                    // Negative ghost mode denotes a rigid reflection; these
                    // models cannot use ghost deformation at the same time.
                    reflected->values[36] = MirrorHeight;
                    reflected->values[37] = MirrorMul;
                    reflected->values[38] = MirrorAdd;
                    reflected->values[39] = sceneFog ? -1.f : -2.f;
                    FrKeepModelParams(reflected);
                    for (auto batch : cached.reflection) {
                        batch.camera = camera;
                        batch.model = reflected.get();
                        batch.alphaRef = float(AlphaRef) / 255.f;
                        FrSubmitNativeBatch(batch);
                    }
                    reflectedFaces += model->PolyNum;
                }
                if (flags & MODEL_GLARE)
                    drawModelGlints(model, matrix, position, flags);
                if (environmentParams) {
                    EnvPer = 100L;
                    for (auto batch : cached.environment) {
                        batch.camera = camera;
                        batch.model = environmentParams.get();
                        batch.texture = TexInfo[EnvTpage].Texture ? TexInfo[EnvTpage].Texture->id : 0;
                        batch.alphaRef = float(AlphaRef) / 255.f;
                        FrSubmitNativeBatch(batch);
                    }
                }
                return;
            }
        }
    }
    // A cold/unsupported retained mesh still reflects CPU-coloured vertices.
    // Restore legacy lighting before either static capture or streamed faces;
    // the GPU light list alone does not populate MODEL_VERTEX::r/g/b.
    if (reflectedModel && instanceLights) {
        AddModelLight(model, position, matrix);
        instanceLights.reset();
        if (modelParams) modelParams->lights.reset();
        if (environmentParams) environmentParams->lights.reset();
    }
    if (staticHint && !streamModels && !modelOverlay && sceneOpacity == 1.f &&
        !(flags & (MODEL_USENEWVERTS | MODEL_GHOST | MODEL_GLARE | MODEL_NODRAW))) {
        ++modelDraws;
        // Retained translucent base and environment faces still enter the
        // global stable depth sort in their original pass order.
        {
            auto& cached = retainedModels[{model, model->PolyRGB}];
            if (cached.disabled)
                ++modelDisabled;
            if (!cached.disabled) {
                // Compare exact inputs. A moving camera/prop uses the stream;
                // only two consecutive identical draws populate the cache.
                static std::vector<unsigned char> key;
                key.clear();
                auto append = [&](const void* src, size_t bytes) {
                    const auto* p = static_cast<const unsigned char*>(src);
                    key.insert(key.end(), p, p + bytes);
                };
                const short renderFlags = flags & ~(MODEL_DONOTCLIP | MODEL_NEARCLIP | MODEL_FOG);
                append(matrix, sizeof(*matrix));
                append(position, sizeof(*position));
                append(&renderFlags, sizeof(renderFlags));
                const bool environment =
                    RenderSettings.Env && (flags & (MODEL_ENV | MODEL_ENVGOOD));
                append(&environment, sizeof(environment));
                const bool reflected = (flags & MODEL_MIRROR) && RenderSettings.Mirror;
                const float parameters[] = {float(RenderSettings.Env),
                                            float(RenderSettings.Mirror),
                                            float(sceneFog),
                                            RenderSettings.VertFogStart,
                                            RenderSettings.VertFogMul,
                                            reflected ? MirrorHeight : 0.f,
                                            reflected ? MirrorMul : 0.f,
                                            reflected ? MirrorAdd : 0.f,
                                            (flags & MODEL_SCALE) ? ModelScale : 1.f,
                                            (flags & MODEL_ADDLIT) ? float(ModelAddLit) : 0.f};
                append(parameters, sizeof(parameters));
                const auto fog = FrGetFogColor();
                append(&fog, sizeof(fog));
                // Instances share mesh topology, positions, normals and pages.
                // Validate immutable mesh data only when its revision changes.
                // Runtime lighting/transform inputs still use exact comparisons.
                auto appendMesh = [&]() {
                    append(model->PolyPtr, size_t(model->PolyNum) * sizeof(MODEL_POLY));
                    const size_t start = key.size();
                    key.resize(start + size_t(model->VertNum) * 6 * sizeof(float));
                    for (int i = 0; i < model->VertNum; ++i) {
                        auto* output = key.data() + start + size_t(i) * 6 * sizeof(float);
                        memcpy(output, &model->VertPtr[i].x, 3 * sizeof(float));
                        memcpy(output + 3 * sizeof(float), &model->VertPtr[i].nx, 3 * sizeof(float));
                    }
                    const size_t textureStart = key.size();
                    key.resize(textureStart + size_t(model->PolyNum) * sizeof(unsigned));
                    for (int i = 0; i < model->PolyNum; ++i) {
                        const int page = model->PolyPtr[i].Tpage;
                        auto* tex = modelTextures && page >= 0 && page < TPAGE_WORLD_NUM
                                        ? (*modelTextures)[page]
                                        : (page >= 0 && page < 256 ? TexInfo[page].Texture : nullptr);
                        const unsigned id = tex ? tex->id : 0;
                        memcpy(key.data() + textureStart + size_t(i) * sizeof(id), &id, sizeof(id));
                    }
                };
                if (instanceTextures) {
                    auto& snapshot = instanceMeshSnapshots[model];
                    if (snapshot.frame != staticInstanceRevision || EditMode) {
                        const size_t start = key.size();
                        appendMesh();
                        if (snapshot.key.size() != key.size() - start ||
                            memcmp(snapshot.key.data(), key.data() + start, snapshot.key.size())) {
                            snapshot.key.assign(key.begin() + start, key.end());
                            ++snapshot.revision;
                        }
                        key.resize(start);
                        snapshot.frame = staticInstanceRevision;
                    }
                    append(&snapshot.revision, sizeof(snapshot.revision));
                } else
                    appendMesh();
                if (instanceTextures && !EditMode)
                    append(&staticInstanceRevision, sizeof(staticInstanceRevision));
                else
                    append(model->PolyRGB, size_t(model->PolyNum) * sizeof(POLY_RGB));
                // Lighting is mutable even for stationary instances. Include
                // its exact signed RGB inputs so flicker and moving lights
                // invalidate retained colours without forcing all lit models
                // to transform and expand their polygons every frame.
                const bool gpuLighting = bool(instanceLights);
                append(&gpuLighting, sizeof(gpuLighting));
                if ((flags & MODEL_LIT) && !gpuLighting) {
                    bool same = cached.lighting.size() == size_t(model->VertNum);
                    if (same)
                        for (int i = 0; i < model->VertNum; ++i) {
                            const auto& vertex = model->VertPtr[i];
                            const auto& previous = cached.lighting[i];
                            if (previous[0] != vertex.r || previous[1] != vertex.g ||
                                previous[2] != vertex.b) {
                                same = false;
                                break;
                            }
                        }
                    if (!same) {
                        cached.lighting.resize(model->VertNum);
                        for (int i = 0; i < model->VertNum; ++i) {
                            const auto& vertex = model->VertPtr[i];
                            cached.lighting[i] = {vertex.r, vertex.g, vertex.b};
                        }
                        ++cached.lightRevision;
                    }
                    append(&cached.lightRevision, sizeof(cached.lightRevision));
                }
                if (environment) {
                    const unsigned envTexture = TexInfo[EnvTpage].Texture ? TexInfo[EnvTpage].Texture->id : 0;
                    append(&envTexture, sizeof(envTexture));
                }
                if (cached.key == key) {
                    if (cached.ready) {
                        ++modelHits;
                        if (environmentParams && cached.environment.modelOwner) {
                            environmentParams->vertices = cached.environment.modelOwner->vertices;
                            environmentParams->retainVertices = true;
                        }
                        static const std::vector<Face> empty;
                        drawFaces(empty);
                        if (instanceLights) {
                            if (!modelParams)
                                modelParams = makeModelParams();
                            if (cached.base.modelOwner) {
                                modelParams->vertices = cached.base.modelOwner->vertices;
                                modelParams->retainVertices = true;
                            }
                            if (environmentParams) {
                                environmentParams->vertices = modelParams->vertices;
                                environmentParams->retainVertices = true;
                            }
                        }
                        drawRetainedCube(cached.base, instanceLights ? modelParams : nullptr);
                        drawRetainedCube(cached.reflection);
                        drawRetainedCube(cached.environment, environmentParams);
                        if (RenderSettings.Env && (flags & (MODEL_ENV | MODEL_ENVGOOD))) {
                            EnvPer = 100L;
                        }
                        return;
                    }
                    if (!instanceTextures || cached.base.geometry || cacheCreationsRemaining >= 3) {
                        if (instanceTextures && !cached.base.geometry)
                            cacheCreationsRemaining -= 3;
                        // Rebuild geometry when lighting/visibility changes.
                        // Empty all pass draw lists first: optional reflection and
                        // environment passes may no longer be visited this time.
                        for (auto* pass : {&cached.base, &cached.reflection, &cached.environment}) {
                            pass->opaque.clear();
                            pass->transparent.clear();
                            pass->transparentSnapshot.reset();
                            pass->modelOwner.reset();
                            pass->order.clear();
                            pass->reflections = 0;
                        }
                        capture = &cached;
                    }
                } else {
                    ++modelMisses;
                    cached.key = key;
                    cached.ready = false;
                }
            }
        }
    }
    struct CaptureEnd {
        RetainedModel* cache;
        ~CaptureEnd() {
            if (cache)
                cache->ready = !cache->disabled;
        }
    } captureEnd{capture};

    auto capturePass = [&](RetainedCube& cache, const std::vector<Face>& pass) {
        CUBE_HEADER dummy{};
        dummy.MirrorHeight = MirrorHeight;
        retainCube(cache, dummy, pass);
        if (cache.unavailable)
            capture->disabled = true;
    };
    if (!modelParams)
        modelParams = makeModelParams();
    fillAttributes(modelParams);
    if (environmentParams) {
        environmentParams->vertices = modelParams->vertices;
        environmentParams->retainVertices = modelParams->retainVertices;
    }
    static std::vector<Face> faces;
    faces.clear();
    faces.reserve(model->PolyNum);
    modelCorners.clear();
    modelCorners.resize(model->PolyNum);
    // Shared mesh vertices were previously transformed once for every incident
    // polygon. Transform each vertex once, without touching the shared model.
    static std::vector<FrVector3> transformed;
    transformed.resize(model->VertNum);
    for (int i = 0; i < model->VertNum; ++i) {
        auto& vertex = model->VertPtr[i];
        FrVector3 local = *reinterpret_cast<FrVector3*>((flags & MODEL_USENEWVERTS) ? &vertex.x2 : &vertex.x);
        if (flags & MODEL_SCALE)
            VecMulScalar(&local, ModelScale);
        RotTransVector(matrix, position, &local, &transformed[i]);
    }
    for (int i = 0; i < model->PolyNum; ++i) {
        auto& poly = model->PolyPtr[i];
        Face face{};
        face.unmirrored = unmirrorModels;
        face.flags = poly.Type;
        face.count = (poly.Type & POLY_QUAD) ? 4 : 3;
        face.gpu = unsigned(i);
        if (sceneOpacity == 1.f && (instanceLights || !staticHint || modelDeformation[4]))
            face.model = modelParams;
        face.page = poly.Tpage;
        face.texture = modelTextures && poly.Tpage >= 0 && poly.Tpage < TPAGE_WORLD_NUM
                           ? (*modelTextures)[poly.Tpage]
                           : (poly.Tpage >= 0 && poly.Tpage < 256 ? TexInfo[poly.Tpage].Texture : nullptr);
        MODEL_VERTEX* vertices[] = {poly.v0, poly.v1, poly.v2, poly.v3};
        const float* uv = &poly.tu0;
        for (int j = 0; j < face.count; ++j) {
            face.v[j].p = transformed[vertices[j] - model->VertPtr];
            face.v[j].u = uv[j * 2];
            face.v[j].v = uv[j * 2 + 1];
            MODEL_RGB rgb = model->PolyRGB[i].rgb[j];
            auto& gpu = modelCorners[i][j];
            gpu.local = *reinterpret_cast<FrVector3*>((flags & MODEL_USENEWVERTS) ? &vertices[j]->x2
                                                                                  : &vertices[j]->x);
            gpu.vertex = unsigned(vertices[j] - model->VertPtr);
            if (modelDeformation[4])
                gpu.local = *reinterpret_cast<FrVector3*>(&vertices[j]->x);
            gpu.base = uint32_t(rgb.r) | (uint32_t(rgb.g) << 8) | (uint32_t(rgb.b) << 16) |
                       (uint32_t((poly.Type & POLY_SEMITRANS) ? rgb.a : 255) << 24);

            if ((flags & (MODEL_LIT | MODEL_ADDLIT)) &&
                (!face.model || ((flags & MODEL_MIRROR) && RenderSettings.Mirror &&
                                 MirrorHeight - position->v[Y] > -MIRROR_OVERLAP_TOL))) {
                // engine DrawModel adds ModelAddLit to the signed vertex lighting
                // before the original saturating RGB addition. Keep this local:
                // shared models and the earlier environment pass must not inherit it.
                long light[3] = {0, 0, 0};
                if (flags & MODEL_LIT) {
                    light[0] = vertices[j]->r;
                    light[1] = vertices[j]->g;
                    light[2] = vertices[j]->b;
                }
                if (flags & MODEL_ADDLIT)
                    for (auto& channel : light)
                        channel += ModelAddLit;
                ModelAddGouraud(&model->PolyRGB[i].rgb[j], light, &rgb);
            }
            face.v[j].c[0] = rgb.b;
            face.v[j].c[1] = rgb.g;
            face.v[j].c[2] = rgb.r;
            face.v[j].c[3] = (poly.Type & POLY_SEMITRANS) ? rgb.a : 255;
            if (flags & MODEL_GHOST) {
                // Original SetModelVertsGhost: sweep alpha along model-local Z.
                // Evaluate per draw, leaving shared model colours untouched.
                float fade = (std::abs)((vertices[j]->z + ModelGhostSineOffset - ModelGhostSinePos) *
                                        ModelGhostFadeMul);
                face.v[j].c[3] *= float((std::max)(0L, 255 - FTOL2(fade))) / 255.f;
                face.flags = (face.flags | POLY_SEMITRANS) & ~POLY_SEMITRANS_ONE;
            }
        }
        faces.push_back(face);
    }
    if (!(flags & MODEL_NODRAW)) {
        drawFaces(faces, false, (flags & MODEL_GHOST) != 0);
        if (capture)
            capturePass(capture->base, faces);
    }
    if ((flags & MODEL_MIRROR) && RenderSettings.Mirror &&
        MirrorHeight - position->v[Y] > -MIRROR_OVERLAP_TOL) {
        static std::vector<Face> reflections;
        reflections = faces;
        for (auto& f : reflections) {
            f.model.reset();
            f.reflection = true;
            for (int j = 0; j < f.count; ++j) {
                auto& v = f.v[j];
                v.mirrorFog = (MirrorHeight - v.p.v[Y]) * MirrorMul + MirrorAdd;
                v.p.v[Y] = 2 * MirrorHeight - v.p.v[Y];
            }
        }
        drawFaces(reflections, false, (flags & MODEL_GHOST) != 0);
        if (capture)
            capturePass(capture->reflection, reflections);
    }
    if ((flags & MODEL_GLARE) && !(flags & MODEL_NODRAW))
        drawModelGlints(model, matrix, position, flags);
    if (!RenderSettings.Env || !(flags & (MODEL_ENV | MODEL_ENVGOOD)))
        return;
    EnvPer = 100L;
    // Faded overlays and composed CPU mesh effects retain their original UV path.
    const bool shaderEnvironment =
        sceneOpacity == 1.f && (!(flags & MODEL_USENEWVERTS) || modelDeformation[4] != 0.f);
    if (!shaderEnvironment) {
        if (flags & MODEL_ENVGOOD) {
            if (flags & MODEL_LIT)
                SetModelVertsEnvGoodLit(model, &localCamera, &localUp);
            else
                SetModelVertsEnvGoodPlain(model, &localCamera, &localUp);
        } else if (flags & MODEL_LIT)
            SetModelVertsEnvLit(model);
        else
            SetModelVertsEnvPlain(model);
    }
    static std::vector<Face> env, environmentCapture;
    env.clear();
    environmentCapture.clear();
    env.reserve(model->PolyNum);
    for (int i = 0; i < model->PolyNum; ++i) {
        auto& poly = model->PolyPtr[i];
        if (!faces[i].count || (poly.Type & POLY_NOENV))
            continue;
        Face f = faces[i];
        f.environment = true;
        f.flags &= ~POLY_SEMITRANS;
        f.texture = TexInfo[EnvTpage].Texture;
        MODEL_VERTEX* vertices[] = {poly.v0, poly.v1, poly.v2, poly.v3};
        for (int j = 0; j < f.count; ++j) {
            f.v[j].u = vertices[j]->tu;
            f.v[j].v = vertices[j]->tv;
            for (int k = 0; k < 4; ++k)
                f.v[j].c[k] = (vertices[j]->color >> (8 * k)) & 255;
        } // The environment contribution belongs to the same translucent material.
        // Separate additive submission must retain its coverage, as a combined
        // diffuse/environment shader followed by source-alpha blending does.
        f.model = shaderEnvironment ? environmentParams : nullptr;
        if ((poly.Type & (POLY_SEMITRANS | POLY_SEMITRANS_ONE)) == POLY_SEMITRANS)
            for (int j = 0; j < f.count; ++j)
                for (int k = 0; k < 3; ++k)
                    f.v[j].c[k] *= faces[i].v[j].c[3] / 255.f;
        f.envCoverage = (poly.Type & (POLY_SEMITRANS | POLY_SEMITRANS_ONE)) == POLY_SEMITRANS;
        // Keep the highlight after its translucent diffuse face in the same
        // back-to-front queue. Stable sorting preserves the order at equal depth.
        if ((poly.Type & POLY_SEMITRANS) && (sceneFog || frontendTransparency) && sceneOpacity == 1.f) {
            f.flags |= POLY_SEMITRANS | POLY_SEMITRANS_ONE;
            queueTransparent(f);
        } else
            env.push_back(f);
        if (capture)
            environmentCapture.push_back(f);
    }
    drawFaces(env, true);
    if (capture)
        capturePass(capture->environment, environmentCapture);
}
void FrDrawOverlayModel(MODEL* model, FrMatrix3* matrix, FrVector3* position, short flags) {
    const auto oldFog = sceneFog;
    sceneFog = false;
    modelOverlay = true;
    DrawModel(model, matrix, position, flags);
    modelOverlay = false;
    sceneFog = oldFog;
    (fr::canvasState().depthTest = TRUE);
    RenderZbuffer = TRUE;
}
void DrawNearClipPolyTEX0(FrVector3* positions, long* colors, long count) {
    if (count < 3 || count > 4)
        return;
    Face face{};
    face.count = count;
    face.flags = POLY_DOUBLE | POLY_SEMITRANS;
    for (int i = 0; i < count; ++i) {
        face.v[i].p = positions[i];
        for (int k = 0; k < 4; ++k)
            face.v[i].c[k] = (colors[i] >> (8 * k)) & 255;
    }
    drawFaces({face});
}
void FrontendScene::applyFileLights() {
    // The intro has zero baked ambient colour and relies on lights created after
    // loading the world. Rebuild from immutable colours, never from last frame.
    if (GameSettings.GameType == GAMETYPE_INTRO) {
        if (data->unlitIntroFaces.empty())
            data->unlitIntroFaces = data->faces;
        else
            data->faces = data->unlitIntroFaces;
    }
    FrMatrix3 identity;
    SetMatUnit(&identity);
    FrVector3 origin{};
    if (GameSettings.GameType == GAMETYPE_INTRO)
        for (auto& face : data->faces)
            for (int j = 0; j < face.count; ++j)
                for (int k = 0; k < 3; ++k)
                    face.v[j].c[k] *=
                        (face.instance ? CurrentLevelInfo.InstanceRGBper : CurrentLevelInfo.WorldRGBper) /
                        100.f;
    for (auto& face : data->faces) {
        if (!face.fileLit)
            continue;
        MODEL model{};
        MODEL_VERTEX vertices[4]{};
        model.VertNum = short(face.count);
        model.VertPtr = vertices;
        for (int j = 0; j < face.count; ++j) {
            vertices[j].x = face.v[j].p.v[0];
            vertices[j].y = face.v[j].p.v[1];
            vertices[j].z = face.v[j].p.v[2];
            vertices[j].nx = face.v[j].n.v[0];
            vertices[j].ny = face.v[j].n.v[1];
            vertices[j].nz = face.v[j].n.v[2];
        }
        for (int lightIndex = 0; lightIndex < LIGHT_MAX; ++lightIndex) {
            auto& light = Light[lightIndex];
            if (!light.Flag ||
                (light.Flag &
                 (GameSettings.GameType == GAMETYPE_INTRO ? LIGHT_OFF : (LIGHT_OFF | LIGHT_FLICKER))) ||
                (!face.instance && !(light.Flag & LIGHT_FIXED)))
                continue;
            FrApplyFileLight(&model, &light);
            for (int j = 0; j < face.count; ++j) {
                MODEL_RGB input{}, result{};
                input.b = (unsigned char)face.v[j].c[0];
                input.g = (unsigned char)face.v[j].c[1];
                input.r = (unsigned char)face.v[j].c[2];
                ModelAddGouraud(&input, &vertices[j].r, &result);
                face.v[j].c[0] = result.b;
                face.v[j].c[1] = result.g;
                face.v[j].c[2] = result.r;
            }
        }
    }
    // Match MirrorWorldPolys plane selection and overlap rules for the frontend's
    // PC-format static meshes. Movable props/cars use DrawModel's original flags.
    data->reflections.clear();
    for (const auto& face : data->faces) {
        if ((face.flags & POLY_MIRROR) || face.noMirror)
            continue;
        for (int p = 0; p < MirrorPlaneNum; ++p) {
            const auto& plane = MirrorPlanes[p];
            bool touches = false, below = false;
            for (int i = 0; i < face.count; ++i) {
                const auto& v = face.v[i].p;
                below |= v.v[Y] >= plane.Height + MIRROR_OVERLAP_TOL;
                touches |= v.v[Y] < plane.Height + MIRROR_OVERLAP_TOL && v.v[Y] > plane.Height - MirrorDist &&
                           v.v[X] >= plane.Xmin && v.v[X] <= plane.Xmax && v.v[Z] >= plane.Zmin &&
                           v.v[Z] <= plane.Zmax;
            }
            if (!touches || below)
                continue;
            Face reflected = face;
            reflected.reflection = true;
            reflected.mirrorHeight = plane.Height;
            for (int i = 0; i < face.count; ++i) {
                auto& v = reflected.v[i];
                v.mirrorFog = (plane.Height - v.p.v[Y]) * MirrorMul + MirrorAdd;
                v.p.v[Y] = 2 * plane.Height - v.p.v[Y];
            }
            data->reflections.push_back(reflected);
            break;
        }
    }
    if (GameSettings.GameType != GAMETYPE_INTRO)
        printf("Frontend mirror planes=%ld reflected faces=%zu\n", MirrorPlaneNum, data->reflections.size());
}
