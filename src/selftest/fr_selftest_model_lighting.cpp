#include "render/fr_render_canvas.h"
#include "platform/fr_platform_engine_compat.h"
#include "render/fr_render_frame.h"
#include "render/fr_render_frontend_scene.h"
#include <stdexcept>
#include "system/fr_system_engine_headers.h"
#include "ui/fr_ui_title_screen_camera.h"
#include "render/fr_render_mirrors.h"
extern CAMERA_POS g_CameraPositions[];
extern short AffectMovingLightCount;
extern void WaterBoxWorldMeshFxChecker(void*);
extern void WaterBoxModelMeshFxChecker(void*);
static void checkLightFlickerTiming() {
    std::vector<LIGHT> saved(Light, Light + LIGHT_MAX);
    const auto savedStep = TimeStep;
    const auto savedEnabled = RenderSettings.Light;
    RenderSettings.Light = TRUE;
    // Verify the actual light processor consumes about 60 random trials per second,
    // including above 1000 FPS where the old integer-millisecond code stopped flickering.
    srand(1234);
    for (int i = 0; i < 59; ++i) rand();
    const int after59 = rand(), after60 = rand();
    for (int fps : {30, 60, 90, 144, 240, 706, 1000, 2000}) {
        InitLights();
        Light[0] = {};
        Light[0].Flag = LIGHT_FIXED | LIGHT_FLICKER;
        Light[0].Speed = 255;
        Light[0].Cone = 180;
        TimeStep = 1.f / fps;
        srand(1234);
        for (int frame = 0; frame < fps; ++frame) ProcessLights();
        const int next = rand();
        if (next != after59 && next != after60)
            throw std::runtime_error("Light flicker cadence depends on render FPS");
        TimeStep = 0;
        const auto flag = Light[0].Flag;
        srand(1234);
        const int first = rand();
        srand(1234);
        for (int frame = 0; frame < 100; ++frame) ProcessLights();
        if (Light[0].Flag != flag || rand() != first)
            throw std::runtime_error("Paused light flicker advanced");
    }
    InitLights();
    Light[0].Flag = LIGHT_FLICKER;
    Light[0].Speed = 0;
    TimeStep = 1.f / 60;
    ProcessLights();
    if (!(Light[0].Flag & LIGHT_OFF))
        throw std::runtime_error("Zero-speed flicker did not safely toggle");
    InitLights();
    std::copy(saved.begin(), saved.end(), Light);
    TimeStep = 0;
    ProcessLights();
    TimeStep = savedStep;
    RenderSettings.Light = savedEnabled;
    puts("PASS flicker: fixed cadence at 30-2000 FPS, pause and zero speed");
}
static void checkWaterMeshRetention() {
    const auto oldCount = WorldCubeCount;
    auto** oldList = World.CubeList;
    auto* oldModel = ModelMeshModel;
    auto* oldPosition = ModelMeshPos;
    auto* oldFlag = ModelMeshFlag;
    struct Restore {
        short count;
        CUBE_HEADER** list;
        MODEL* model;
        FrVector3* position;
        short* flag;
        ~Restore() {
            WorldCubeCount = count;
            World.CubeList = list;
            ModelMeshModel = model;
            ModelMeshPos = position;
            ModelMeshFlag = flag;
        }
    } restore{oldCount, oldList, oldModel, oldPosition, oldFlag};
    WATERBOX_OBJ water{};
    water.Box.Xmin = water.Box.Ymin = water.Box.Zmin = 10;
    water.Box.Xmax = water.Box.Ymax = water.Box.Zmax = 20;
    OBJECT object{};
    object.Data = &water;
    WORLD_VERTEX worldVertices[3]{};
    CUBE_HEADER cube{};
    cube.Xmax = cube.Ymax = cube.Zmax = 30;
    cube.Model.VertNum = 3;
    cube.Model.VertPtr = worldVertices;
    CUBE_HEADER* cubes[] = {&cube};
    World.CubeList = cubes;
    WorldCubeCount = 1;
    WaterBoxWorldMeshFxChecker(&object);
    if (cube.MeshFxFlag)
        throw std::runtime_error("Water broad phase made an unaffected world mesh dynamic");
    worldVertices[0].x = worldVertices[0].y = worldVertices[0].z = 15;
    WaterBoxWorldMeshFxChecker(&object);
    if (!(cube.MeshFxFlag & MESHFX_USENEWVERTS))
        throw std::runtime_error("Water stopped deforming affected world vertices");
    MODEL_VERTEX vertices[3]{};
    MODEL model{};
    model.Radius = 100;
    model.VertNum = 3;
    model.VertPtr = vertices;
    FrVector3 position{};
    short flags = MODEL_LIT;
    ModelMeshModel = &model;
    ModelMeshPos = &position;
    ModelMeshFlag = &flags;
    WaterBoxModelMeshFxChecker(&object);
    if (flags != MODEL_LIT)
        throw std::runtime_error("Water broad phase bypassed the static instance cache");
    vertices[0].x = vertices[0].y = vertices[0].z = 15;
    WaterBoxModelMeshFxChecker(&object);
    if (!(flags & MODEL_USENEWVERTS))
        throw std::runtime_error("Water stopped deforming affected instances");
    const float dx = vertices[0].x2 - 15, dy = vertices[0].y2 - 15, dz = vertices[0].z2 - 15;
    vertices[0].x2 = 30;
    vertices[0].y2 = 40;
    vertices[0].z2 = 50;
    vertices[1].x2 = 70;
    WaterBoxModelMeshFxChecker(&object);
    if ((std::abs)(vertices[0].x2 - (30 + dx)) > .0001f || (std::abs)(vertices[0].y2 - (40 + dy)) > .0001f ||
        (std::abs)(vertices[0].z2 - (50 + dz)) > .0001f || vertices[1].x2 != 70)
        throw std::runtime_error("Water changed composed deformation or untouched vertices");
    puts("PASS water rendering: broad-phase overlap, affected vertices and composed effects");
}
void FrTestFrontendRendering(fr::VulkanRenderer& renderer, FrontendScene& scene, long shadow) {
    extern void FrDrawFrontendObjects();
    extern void FrFlushSceneTransparency();
    extern void DrawAllCarShadows();
    const auto light = RenderSettings.Light, mirror = RenderSettings.Mirror, shadows = RenderSettings.Shadow;
    auto render = [&]() {
        FrBeginGraphics(renderer);
        FrSetUiRendering(0);
        scene.draw();
        FrDrawFrontendObjects();
        FrFlushSceneTransparency();
        DrawAllCarShadows();
        FrFlushGraphics();
        return renderer.readback();
    };
    RenderSettings.Light = TRUE;
    RenderSettings.Mirror = TRUE;
    RenderSettings.Shadow = TRUE;
    auto complete = render();
    if (shadow)
        RenderSettings.Shadow = FALSE;
    else
        RenderSettings.Light = FALSE;
    auto disabled = render();
    size_t changed = 0, darkened = 0;
    for (size_t i = 0; i < complete.size(); i += 4) {
        if (complete[i] != disabled[i] || complete[i + 1] != disabled[i + 1] ||
            complete[i + 2] != disabled[i + 2])
            ++changed;
        if (int(complete[i]) + complete[i + 1] + complete[i + 2] + 3 <
            int(disabled[i]) + disabled[i + 1] + disabled[i + 2])
            ++darkened;
    }
    printf("Frontend %s: changed=%zu darkened=%zu\n", shadow ? "shadows" : "lighting", changed, darkened);
    if (changed < 100 || (shadow && darkened < 100))
        throw std::runtime_error("Frontend lighting/shadow pass had no visible effect");
    RenderSettings.Light = TRUE;
    RenderSettings.Shadow = TRUE;
    RenderSettings.Mirror = FALSE;
    disabled = render();
    changed = 0;
    for (size_t i = 0; i < complete.size(); i += 4)
        if (complete[i] != disabled[i] || complete[i + 1] != disabled[i + 1] ||
            complete[i + 2] != disabled[i + 2])
            ++changed;
    if (changed < 1000)
        throw std::runtime_error("Frontend mirror pass had no visible effect");
    printf("PASS frontend GPU reflections: %zu changed pixels\n", changed);
    RenderSettings.Light = light;
    RenderSettings.Mirror = mirror;
    RenderSettings.Shadow = shadows;
    render();
}
namespace {
float environmentTestStep = 0;
void moveEnvironmentTestCar(void* pointer) {
    auto& centre = static_cast<OBJECT*>(pointer)->body.Centre;
    centre.OldPos = centre.Pos;
    centre.Pos.v[X] += environmentTestStep;
}
void shiftEnvironmentTestCar(void* pointer) {
    auto& centre = static_cast<OBJECT*>(pointer)->body.Centre;
    centre.Shift.v[X] = 137;
    centre.Shift.v[Z] = -91;
    UpdateParticle(&centre, 1.f / 120.f);
}
void teleportEnvironmentTestCar(void* pointer) {
    auto& body = static_cast<OBJECT*>(pointer)->body;
    FrVector3 destination = body.Centre.Pos;
    destination.v[X] += 50000;
    body.Centre.Pos = body.Centre.OldPos = destination;
}
void idleEnvironmentTestCar(void*) {}
void checkEnvironmentMotion() {
    struct Restore {
        OBJECT* head = OBJ_ObjectHead;
        long env = RenderSettings.Env;
        ~Restore() {
            OBJ_ObjectHead = head;
            RenderSettings.Env = env;
        }
    } restore;
    OBJECT object{};
    FrPlayer player{};
    object.player = &player;
    object.flag.Move = TRUE;
    object.movementHandler = moveEnvironmentTestCar;
    player.car.Body = &object.body;
    player.car.EnvMatrix = IdentityMatrix;
    OBJ_ObjectHead = &object;
    RenderSettings.Env = TRUE;
    environmentTestStep = 16;
    for (int step = 0; step < 64; ++step)
        MOV_MoveObjects();
    FrMatrix3 expected;
    RotMatrixZYX(&expected, 1024.f / 16384.f, 0, 0);
    for (int i = 0; i < 9; ++i)
        if (fabs(player.car.EnvMatrix.m[i] - expected.m[i]) > .00001f)
            throw std::runtime_error("Environment map did not track physical travel");
    const FrMatrix3 travelled = player.car.EnvMatrix;
    environmentTestStep = 0;
    for (int idle = 0; idle < 600; ++idle)
        MOV_MoveObjects();
    for (int i = 0; i < 9; ++i)
        if (player.car.EnvMatrix.m[i] != travelled.m[i])
            throw std::runtime_error("Environment map rolled without movement");
    environmentTestStep = 10000;
    player.car.RepositionTimer = 1;
    MOV_MoveObjects();
    for (int i = 0; i < 9; ++i)
        if (player.car.EnvMatrix.m[i] != travelled.m[i])
            throw std::runtime_error("Reposition teleport rolled the environment map");
    player.car.RepositionTimer = 0;
    RenderSettings.Env = FALSE;
    MOV_MoveObjects();
    RenderSettings.Env = TRUE;
    environmentTestStep = 0;
    MOV_MoveObjects();
    for (int i = 0; i < 9; ++i)
        if (player.car.EnvMatrix.m[i] != travelled.m[i])
            throw std::runtime_error("Enabling reflections replayed old movement");
    object.movementHandler = shiftEnvironmentTestCar;
    for (int step = 0; step < 120; ++step)
        MOV_MoveObjects();
    for (int i = 0; i < 9; ++i)
        if (player.car.EnvMatrix.m[i] != travelled.m[i])
            throw std::runtime_error("Contact correction spun the environment map");
    object.movementHandler = teleportEnvironmentTestCar;
    MOV_MoveObjects();
    for (int i = 0; i < 9; ++i)
        if (player.car.EnvMatrix.m[i] != travelled.m[i])
            throw std::runtime_error("Non-physical relocation spun the environment map");
    object.movementHandler = idleEnvironmentTestCar;
    object.body.Centre.OldPos.v[X] -= 10000;
    for (int step = 0; step < 600; ++step)
        MOV_MoveObjects();
    for (int i = 0; i < 9; ++i)
        if (player.car.EnvMatrix.m[i] != travelled.m[i])
            throw std::runtime_error("Idle move handler repeated stale reflection motion");
    puts("PASS environment rolling: physical travel, contact correction, teleport, idle, reset and option "
         "toggle");
}
} // namespace
static void checkMirroredModels(fr::VulkanRenderer& renderer) {
    const long savedMirror = GameSettings.Mirrored;
    const auto savedEnv = RenderSettings.Env;
    RenderSettings.Env = FALSE;
    MODEL models[2]{};
    for (int mirrored = 0; mirrored < 2; ++mirrored) {
        GameSettings.Mirrored = mirrored;
        if (!LoadModel("models/go3.m", &models[mirrored], -1, 1, LOADMODEL_FORCE_TPAGE, 100))
            throw std::runtime_error("Missing countdown test model");
    }
    FrMatrix3 identity = IdentityMatrix, rotated;
    RotMatrixY(&rotated, .35f);
    FrVector3 eye = {{0, 0, 0}}, assembly = {{0, 0, 256}}, part = {{20, -10, 256}};
    auto render = [&](int mirrored, bool protect) {
        GameSettings.Mirrored = mirrored;
        SetViewport(0, 0, 640, 480, 320);
        SetCameraView(&identity, &eye, 0);
        FrBeginGraphics(renderer);
        FrSetBackgroundColor(0xffffff);
        if (protect) {
            FrUnmirrorModelScope scope(&identity, &assembly);
            DrawModel(&models[mirrored], &rotated, &part, MODEL_PLAIN);
        } else DrawModel(&models[mirrored], &rotated, &part, MODEL_PLAIN);
        extern void FrFlushSceneTransparency();
        FrFlushSceneTransparency();
        FrFlushGraphics();
        return renderer.readback();
    };
    for (int transparent = 0; transparent < 2; ++transparent) {
        if (transparent) for (auto& model : models) for (int p = 0; p < model.PolyNum; ++p) {
            model.PolyPtr[p].Type |= POLY_SEMITRANS;
            for (auto& rgb : model.PolyRGB[p].rgb) rgb.a = 128;
        }
        const auto reference = render(0, false);
        size_t visible = 0;
        for (size_t p = 0; p < reference.size(); p += 4)
            if (reference[p] != 255 || reference[p+1] != 255 || reference[p+2] != 255) ++visible;
        if (visible < 100) throw std::runtime_error("Mirroring regression fixture is blank");
        // Cold and retained geometry, then the transparent pickup/ghost path.
        for (int frame = 0; frame < 4; ++frame)
            if (render(1, true) != reference)
                throw std::runtime_error("Mirrored dynamic assembly changed its appearance or part offsets");
        if (render(1, false) == reference)
            throw std::runtime_error("Mirroring scope leaked into track rendering");
    }
    for (auto& model : models) FreeModel(&model, 1);
    GameSettings.Mirrored = savedMirror;
    RenderSettings.Env = savedEnv;
    SetCameraView(&identity, &eye, 0);
    puts("PASS mirrored dynamic models: normal appearance, assembly offsets, cached and transparent draws");
}
void FrTestModelLighting(fr::VulkanRenderer& renderer) {
    checkLightFlickerTiming();
    checkMirroredModels(renderer);
    checkWaterMeshRetention();
    checkEnvironmentMotion();
    FrMatrix3 matrix = IdentityMatrix;
    FrVector3 origin = {{0, 0, 0}}, position = {{0, 0, 100}};
    SetViewport(0, 0, 640, 480, 320);
    SetCameraView(&matrix, &origin, 0);
    MODEL_VERTEX vertices[3]{};
    vertices[0].x = -50;
    vertices[0].y = -50;
    vertices[1].x = 50;
    vertices[1].y = -50;
    vertices[2].y = 50;
    for (auto& v : vertices) {
        v.r = 20;
        v.g = 30;
        v.b = 40;
    }
    MODEL_POLY poly{};
    poly.Type = POLY_DOUBLE;
    poly.Tpage = -1;
    poly.v0 = &vertices[0];
    poly.v1 = &vertices[1];
    poly.v2 = &vertices[2];
    POLY_RGB colors{};
    for (auto& c : colors.rgb) {
        c.r = 120;
        c.g = 100;
        c.b = 80;
        c.a = 173;
    }
    MODEL model{};
    model.PolyNum = 1;
    model.VertNum = 3;
    model.PolyPtr = &poly;
    model.PolyRGB = &colors;
    model.VertPtr = vertices;
    auto check = [&](short flags, long offset, int r, int g, int b) {
        ModelAddLit = offset;
        FrBeginGraphics(renderer);
        FrSetBackgroundColor(0xffffff);
        DrawModel(&model, &matrix, &position, flags);
        FrFlushGraphics();
        auto pixels = renderer.readback();
        size_t center = (240 * 640 + 320) * 4;
        if (pixels[center] != r || pixels[center + 1] != g || pixels[center + 2] != b)
            throw std::runtime_error("Model signed additive lighting GPU mismatch");
        for (auto& v : vertices)
            if (v.r != 20 || v.g != 30 || v.b != 40)
                throw std::runtime_error("Shared vertex lighting was changed");
    };
    check(0, 0, 120, 100, 80);
    check(MODEL_ADDLIT, -60, 60, 40, 20);
    check(MODEL_ADDLIT, -1000, 0, 0, 0);
    check(MODEL_LIT | MODEL_ADDLIT, -60, 80, 70, 60);
    check(MODEL_LIT | MODEL_ADDLIT, -1000, 0, 0, 0);
    check(MODEL_LIT | MODEL_ADDLIT, 1000, 255, 255, 255);
    check(MODEL_LIT, -1000, 140, 130, 120);
    check(0, 0, 120, 100, 80);
    ModelAddLit = 0;
    // Warm the static-prop cache, then change material, transform and camera.
    // Every cached frame must match the uncached renderer across the full image.
    const auto savedCacheEnv = RenderSettings.Env;
    RenderSettings.Env = TRUE;
    auto renderCachedTest = [&](short flags) {
        FrBeginGraphics(renderer);
        FrSetBackgroundColor(0xffffff);
        SetEnvGood(0x808080, 0, 0, 1);
        DrawModel(&model, &matrix, &position, flags);
        FrFlushGraphics();
        return renderer.readback();
    };
    for (int variant = 0; variant < 3; ++variant) {
        position.v[X] = variant == 1 ? 30.f : 0.f;
        origin.v[X] = variant == 2 ? 15.f : 0.f;
        SetCameraView(&matrix, &origin, 0);
        for (auto& c : colors.rgb)
            c.r = variant == 2 ? 180 : 120;
        for (auto& v : vertices) {
            v.r = 20 + variant * 13;
            v.g = 30 - variant * 21;
            v.b = 40 + variant * 7;
        }
        for (short flags :
             {short(0), short(MODEL_ENVGOOD), short(MODEL_LIT), short(MODEL_LIT | MODEL_ENVGOOD)}) {
            const auto expected = renderCachedTest(flags);
            for (int frame = 0; frame < 4; ++frame)
                if (renderCachedTest(flags | MODEL_STATIC_CACHE) != expected)
                    throw std::runtime_error("Static model cache invalidation/image mismatch");
        }
        poly.Type |= POLY_SEMITRANS;
        for (short flags : {short(MODEL_LIT), short(MODEL_LIT | MODEL_ENVGOOD)}) {
            const auto transparent = renderCachedTest(flags);
            for (int frame = 0; frame < 4; ++frame)
                if (renderCachedTest(flags | MODEL_STATIC_CACHE) != transparent)
                    throw std::runtime_error("Lit translucent model cache mismatch");
        }
        poly.Type &= ~POLY_SEMITRANS;
    }
    for (auto& v : vertices) {
        v.r = 20;
        v.g = 30;
        v.b = 40;
    }
    position.v[X] = origin.v[X] = 0;
    SetCameraView(&matrix, &origin, 0);
    for (auto& c : colors.rgb)
        c.r = 120;
    RenderSettings.Env = savedCacheEnv;
    puts("PASS static model cache: warm reuse, material, transform, camera and environment changes");
    // Rigid local geometry must follow current transforms/lighting and must
    // invalidate when mesh positions, UVs, material colours or sidedness change.
    {
        const auto savedPoly = poly;
        const float savedX = vertices[0].x, savedScale = ModelScale;
        const auto savedEnv = RenderSettings.Env;
        auto* previousTexture = TexInfo[255].Texture;
        const unsigned char texels[] = {255, 255, 255, 255, 255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255};
        auto* texture = FrCreateTexture(2, 2, texels, false);
        TexInfo[255].Texture = texture;
        poly.Tpage = 255;
        RenderSettings.Env = TRUE;
        poly.tu0 = 0;
        poly.tv0 = 0;
        poly.tu1 = 1;
        poly.tv1 = 0;
        poly.tu2 = .5f;
        poly.tv2 = 1;
        for (int variant = 0; variant < 4; ++variant) {
            vertices[0].x = -50 + variant * 4;
            position.v[X] = variant * 5.f;
            ModelScale = variant & 1 ? .75f : 1.f;
            poly.Type = variant & 1 ? POLY_DOUBLE : 0;
            poly.tu0 = variant * .1f;
            for (auto& c : colors.rgb)
                c.r = 120 + variant * 10;
            const short flags = MODEL_LIT | MODEL_ENVGOOD | MODEL_SCALE;
            const auto expected = renderCachedTest(flags | MODEL_STATIC_CACHE);
            for (int frame = 0; frame < 4; ++frame)
                if (renderCachedTest(flags) != expected)
                    throw std::runtime_error("Rigid local model cache mutation/transform mismatch");
            FrInvalidateStaticInstances();
            for (int frame = 0; frame < 4; ++frame)
                if (renderCachedTest(flags | MODEL_IMMUTABLE_MESH) != expected)
                    throw std::runtime_error("Immutable prop mesh differs from full validation");
            // Moving a rigid prop must reuse its mesh while using this draw's
            // transform. A source edit must invalidate even an already warm cache.
            position.v[X] += 3.f;
            const auto moved = renderCachedTest(flags | MODEL_STATIC_CACHE);
            if (renderCachedTest(flags | MODEL_IMMUTABLE_MESH) != moved)
                throw std::runtime_error("Immutable prop transform became stale");
            vertices[0].x += 2.f;
            for (auto& c : colors.rgb) c.r += 5;
            FrInvalidateStaticInstances();
            const auto edited = renderCachedTest(flags | MODEL_STATIC_CACHE);
            for (int frame = 0; frame < 4; ++frame)
                if (renderCachedTest(flags | MODEL_IMMUTABLE_MESH) != edited)
                    throw std::runtime_error("Immutable prop revision did not invalidate mesh");
            if (variant == 0) {
                const auto savedEditMode = EditMode;
                EditMode = TRUE;
                // Editors do not need to obey the immutable caller contract.
                // Deliberately omit the revision notification for this edit.
                vertices[0].x += 7.f;
                colors.rgb[0].r += 10;
                const auto editor = renderCachedTest(flags | MODEL_STATIC_CACHE);
                for (int frame = 0; frame < 4; ++frame)
                    if (renderCachedTest(flags | MODEL_IMMUTABLE_MESH) != editor)
                        throw std::runtime_error("Editor bypassed full mesh validation");
                EditMode = savedEditMode;
                for (int frame = 0; frame < 4; ++frame)
                    if (renderCachedTest(flags | MODEL_IMMUTABLE_MESH) != editor)
                        throw std::runtime_error("Leaving editor reused stale prop mesh");
            }
        }
        // Immutable geometry does not freeze texture slots. Rebinding a page
        // without a mesh revision must invalidate the retained material data.
        const short materialFlags = MODEL_LIT | MODEL_ENVGOOD | MODEL_SCALE;
        const auto beforeRebind = renderCachedTest(materialFlags | MODEL_STATIC_CACHE);
        const unsigned char replacementPixel[] = {30, 240, 70, 255};
        auto* replacementTexture = FrCreateTexture(1, 1, replacementPixel, false);
        TexInfo[255].Texture = replacementTexture;
        const auto rebound = renderCachedTest(materialFlags | MODEL_STATIC_CACHE);
        if (rebound == beforeRebind)
            throw std::runtime_error("Texture replacement fixture did not change visible pixels");
        for (int frame = 0; frame < 4; ++frame)
            if (renderCachedTest(materialFlags | MODEL_IMMUTABLE_MESH) != rebound)
                throw std::runtime_error("Immutable model ignored a live texture-slot replacement");
        TexInfo[255].Texture = texture;
        replacementTexture->Release();
        // A notified material assignment or opacity edit must rebuild the page
        // dependency list/classification, including leaving the retained path.
        poly.Tpage = -1;
        FrInvalidateStaticInstances();
        const auto reassigned = renderCachedTest(materialFlags | MODEL_STATIC_CACHE);
        for (int frame = 0; frame < 4; ++frame)
            if (renderCachedTest(materialFlags | MODEL_IMMUTABLE_MESH) != reassigned)
                throw std::runtime_error("Immutable model retained a stale material page");
        poly.Type |= POLY_SEMITRANS;
        FrInvalidateStaticInstances();
        const auto translucent = renderCachedTest(materialFlags | MODEL_STATIC_CACHE);
        if (translucent == reassigned)
            throw std::runtime_error("Opacity classification fixture did not change visible pixels");
        for (int frame = 0; frame < 4; ++frame)
            if (renderCachedTest(materialFlags | MODEL_IMMUTABLE_MESH) != translucent)
                throw std::runtime_error("Immutable model retained stale opacity classification");
        poly = savedPoly;
        vertices[0].x = savedX;
        ModelScale = savedScale;
        position.v[X] = 0;
        for (auto& c : colors.rgb)
            c.r = 120;
        RenderSettings.Env = savedEnv;
        TexInfo[255].Texture = previousTexture;
        texture->Release();
    }
    puts("PASS rigid local geometry: moving/scaled transforms, mutable vertices, UVs, colours and culling");
    // Prop opacity affects GPU colour/blending, without leaking to later models.
    extern float FrSetSceneOpacity(float);
    FrSetSceneOpacity(0.f);
    check(0, 0, 255, 255, 255);
    FrSetSceneOpacity(.5f);
    check(0, 0, 188, 178, 168);
    FrSetSceneOpacity(1.f);
    check(0, 0, 120, 100, 80);
    puts("PASS prop opacity GPU: hidden, blended, restored");
    // A fading assembly must hide its far-side geometry, independently of draw order.
    {
        const auto oldPosition=position;
        FrVector3 spawn={{0,0,1200}}, look={{0,0,1}};
        const unsigned char transparentPixel[]={255,255,255,0};
        auto* cutoutTexture=FrCreateTexture(1,1,transparentPixel,false);
        auto* oldTexture=TexInfo[255].Texture;
        const auto oldPage=poly.Tpage;
        TexInfo[255].Texture=cutoutTexture;
        auto image=[&](bool farSide, bool farFirst, bool cutout=false) {
            FrBeginGraphics(renderer); FrSetBackgroundColor(0xffffff);
            {
                FrTrainFadeScope fade(&spawn,&look,4000);
                auto part=[&](bool distant) {
                    position.v[Z]=distant ? 110.f : 100.f;
                    poly.Tpage=cutout && !distant ? 255 : -1;
                    for(auto& c:colors.rgb) { c.r=distant ? 250 : 120; c.g=distant ? 10 : 100; c.b=distant ? 10 : 80; }
                    DrawModel(&model,&matrix,&position,0);
                };
                fade.depthOnly(true); part(false); if(farSide) part(true);
                fade.depthOnly(false);
                if(farSide && farFirst) part(true);
                part(false);
                if(farSide && !farFirst) part(true);
            }
            FrFlushGraphics(); return renderer.readback();
        };
        const auto reference=image(false,false);
        if(image(true,false)!=reference || image(true,true)!=reference)
            throw std::runtime_error("Fading train reveals far-side geometry");
        const size_t center=(240*640+320)*4;
        if(reference[center]<=120 || reference[center]>=255)
            throw std::runtime_error("Train depth pass lost the smooth fade");
        const auto throughCutout=image(true,false,true);
        if(throughCutout[center]<=reference[center])
            throw std::runtime_error("Train depth pass filled a transparent wheel cut-out");
        poly.Tpage=oldPage; TexInfo[255].Texture=oldTexture; cutoutTexture->Release();
        position=oldPosition;
        for(auto& c:colors.rgb) { c.r=120; c.g=100; c.b=80; }
        check(0,0,120,100,80);
        puts("PASS train fade GPU: hidden far side, both draw orders, smooth alpha, restored state");
    }

    // Reflected rigid geometry must preserve CPU mirror attenuation and use
    // current lighting/transform inputs after the local mesh has warmed.
    {
        const auto savedMirror = RenderSettings.Mirror;
        const auto savedVertical = RenderSettings.VertFogMul;
        const auto savedPosition = position;
        const auto savedHeight = MirrorHeight, savedMul = MirrorMul, savedAdd = MirrorAdd;
        const auto savedType = poly.Type;
        RenderSettings.Mirror = TRUE;
        RenderSettings.VertFogMul = 0;
        position.v[Z] = 220;
        for (int variant = 0; variant < 3; ++variant) {
            position.v[Y] = -45.f + variant * 7;
            MirrorHeight = 5.f + variant * 3;
            MirrorMul = .71f;
            MirrorAdd = 17.f;
            ModelAddLit = variant * 20 - 15;
            poly.Type = variant == 2 ? 0 : POLY_DOUBLE;
            const short flags = MODEL_MIRROR | MODEL_LIT | MODEL_ADDLIT;
            const auto reference = renderCachedTest(flags | MODEL_STATIC_CACHE);
            if (variant == 0 && reference == renderCachedTest(MODEL_LIT | MODEL_ADDLIT | MODEL_STATIC_CACHE))
                throw std::runtime_error("Rigid mirror fixture has no visible reflection");
            for (int frame = 0; frame < 4; ++frame)
                if (renderCachedTest(flags) != reference)
                    throw std::runtime_error("Rigid shader mirror differs from CPU reflection");
        }
        // Exercise real light-list preparation, including cold-cache and
        // translucent fallback. Poison CPU colours to catch skipped relighting.
        extern short AffectObjectLightCount;
        extern LIGHT* AffectObjectLights[LIGHT_MAX];
        const auto savedCount = AffectObjectLightCount;
        auto* savedLight = AffectObjectLights[0];
        LIGHT fixture{};
        fixture.Type = LIGHT_OMNI;
        fixture.y = -100; fixture.z = 220;
        fixture.Reach = 1000; fixture.SquareReach = 1000000;
        fixture.r = 60; fixture.g = -25; fixture.b = 15;
        fixture.DirMatrix = IdentityMatrix;
        AffectObjectLightCount = 1; AffectObjectLights[0] = &fixture;
        auto illuminate = [&](bool gpu, short flags) {
            FrBeginGraphics(renderer); FrSetBackgroundColor(0xffffff);
            FrClearInstanceLighting();
            for (auto& vertex : vertices) vertex.r = vertex.g = vertex.b = -999;
            if (!gpu || !FrPrepareInstanceLighting(&model, &matrix, &position, flags))
                AddModelLight(&model, &position, &matrix);
            DrawModel(&model, &matrix, &position, flags);
            FrClearInstanceLighting(); FrFlushGraphics();
            return renderer.readback();
        };
        for (int transparent = 0; transparent < 2; ++transparent) {
            poly.Type = POLY_DOUBLE | (transparent ? POLY_SEMITRANS : 0);
            const short flags = MODEL_MIRROR | MODEL_LIT;
            const auto reference = illuminate(false, flags | MODEL_STATIC_CACHE);
            FrInvalidateStaticInstances();
            for (int frame = 0; frame < 4; ++frame)
                if (illuminate(true, flags) != reference)
                    throw std::runtime_error("Mirror light list cold/warm/translucent fallback mismatch");
        }
        AffectObjectLightCount = savedCount; AffectObjectLights[0] = savedLight;
        FrClearInstanceLighting(); FrInvalidateStaticInstances();
        for (auto& vertex : vertices) { vertex.r = 20; vertex.g = 30; vertex.b = 40; }
        RenderSettings.Mirror = savedMirror;
        RenderSettings.VertFogMul = savedVertical;
        position = savedPosition;
        MirrorHeight = savedHeight; MirrorMul = savedMul; MirrorAdd = savedAdd;
        poly.Type = savedType;
        ModelAddLit = 0;
        puts("PASS rigid model mirrors: attenuation, moving plane/model, lighting, double and single sided");
    }
    ModelGhostSineOffset = 0;
    ModelGhostSinePos = -100;
    ModelGhostFadeMul = 0;
    check(MODEL_GHOST, 0, 120, 100, 80);
    ModelGhostFadeMul = 1;
    check(MODEL_GHOST, 0, 173, 161, 149);
    ModelGhostFadeMul = 3;
    check(MODEL_GHOST, 0, 255, 255, 255);
    ModelGhostFadeMul = 1;
    check(MODEL_GHOST, 0, 173, 161, 149);
    ModelGhostFadeMul = 0;
    check(MODEL_GHOST, 0, 120, 100, 80);
    check(0, 0, 120, 100, 80);
    for (auto& c : colors.rgb)
        if (c.a != 173)
            throw std::runtime_error("Ghost fade altered shared model alpha");
    puts("PASS original ghost alpha: visible, partial, invisible, reappearance, shared alpha isolation");
    // Reset opacity multiplies the material's own alpha, including invisible
    // model faces. It must not turn windows/cutout geometry into solid sheets.
    poly.Type = POLY_DOUBLE | POLY_SEMITRANS;
    ModelGhostFadeMul = 0;
    check(MODEL_GHOST, 0, 163, 150, 136);
    ModelGhostFadeMul = 1;
    check(MODEL_GHOST, 0, 199, 191, 183);
    for (auto& c : colors.rgb)
        c.a = 0;
    check(MODEL_GHOST, 0, 255, 255, 255);
    for (auto& c : colors.rgb)
        c.a = 173;
    poly.Type = POLY_DOUBLE;
    puts("PASS ghost preserves transparent material alpha");
    // A transparent RGB light shaft must attenuate its environment layer too.
    // Use a white environment map so zero/low coverage cannot hide the bug.
    const auto savedEnv = RenderSettings.Env;
    RenderSettings.Env = TRUE;
    SetEnvGood(0x808080, 0, 0, 1);
    auto* savedEnvTexture = TexInfo[EnvTpage].Texture;
    TexInfo[EnvTpage].Texture = nullptr;
    for (int alpha : {0, 4, 255}) {
        poly.Type = POLY_DOUBLE | POLY_SEMITRANS;
        for (auto& c : colors.rgb) {
            c.r = c.g = c.b = 255;
            c.a = (unsigned char)alpha;
        }
        FrBeginGraphics(renderer);
        FrSetBackgroundColor(0);
        DrawModel(&model, &matrix, &position, MODEL_ENVGOOD);
        FrFlushGraphics();
        auto image = renderer.readback();
        const size_t pixel = (240 * 640 + 320) * 4;
        for (int channel = 0; channel < 3; ++channel)
            if ((alpha == 0 && image[pixel + channel] != 0) || (alpha == 4 && image[pixel + channel] > 8) ||
                (alpha == 255 && image[pixel + channel] < 250))
                throw std::runtime_error("Translucent model environment ignored material coverage");
    }
    TexInfo[EnvTpage].Texture = savedEnvTexture;
    RenderSettings.Env = savedEnv;
    poly.Type = POLY_DOUBLE;
    for (auto& c : colors.rgb) {
        c.r = 120;
        c.g = 100;
        c.b = 80;
        c.a = 173;
    }
    puts("PASS transparent RGB model environment: zero, light-shaft and opaque coverage");

    puts(
        "PASS model lighting GPU: signed darkening, lit/unlit, saturation, recovery, shared model isolation");
    // World glass is submitted before objects, but must blend after opaque models.
    WORLD world{};
    FrontendScene scene;
    scene.bindOriginalWorld(&world);
    RenderSettings.FogMul = 1;
    RenderSettings.VertFogMul = 0;
    FrBeginGraphics(renderer);
    poly.Type = POLY_DOUBLE | POLY_SEMITRANS;
    for (auto& c : colors.rgb) {
        c.r = 255;
        c.g = c.b = 0;
        c.a = 128;
    }
    DrawModel(&model, &matrix, &position, MODEL_PLAIN);
    poly.Type = POLY_DOUBLE;
    position.v[Z] = 200;
    for (auto& c : colors.rgb) {
        c.r = c.g = 0;
        c.b = 255;
        c.a = 255;
    }
    DrawModel(&model, &matrix, &position, MODEL_PLAIN);
    void FrFlushSceneTransparency();
    FrFlushSceneTransparency();
    FrFlushGraphics();
    auto pixels = renderer.readback();
    size_t center = (240 * 640 + 320) * 4;
    if (pixels[center] != 128 || pixels[center + 1] != 0 || pixels[center + 2] != 127)
        throw std::runtime_error("Glass was overwritten by a later opaque object");
    // A faded car in front of glass must blend over it, not block the glass
    // through a depth write or get overwritten because it skipped the queue.
    auto ghostGlass = [&](long ghostFirst) {
        FrBeginGraphics(renderer);
        FrSetBackgroundColor(0xffffff);
        auto glass = [&]() {
            position.v[Z] = 200;
            poly.Type = POLY_DOUBLE | POLY_SEMITRANS;
            for (auto& c : colors.rgb) {
                c.r = 255;
                c.g = c.b = 0;
                c.a = 128;
            }
            DrawModel(&model, &matrix, &position, MODEL_PLAIN);
        };
        auto ghost = [&]() {
            position.v[Z] = 100;
            poly.Type = POLY_DOUBLE;
            for (auto& c : colors.rgb) {
                c.r = c.g = 0;
                c.b = 255;
                c.a = 255;
            }
            ModelGhostFadeMul = 1;
            DrawModel(&model, &matrix, &position, MODEL_GHOST);
        };
        if (ghostFirst) {
            ghost();
            glass();
        } else {
            glass();
            ghost();
        }
        FrFlushSceneTransparency();
        FrFlushGraphics();
        return renderer.readback();
    };
    auto first = ghostGlass(TRUE), second = ghostGlass(FALSE);
    if (first != second || first[center] < 99 || first[center] > 101 || first[center + 1] < 49 ||
        first[center + 1] > 51 || first[center + 2] < 204 || first[center + 2] > 206)
        throw std::runtime_error("Ghost/glass transparency depends on object submission order");
    // The effect collector must match explicit physical ordering for alpha,
    // additive sparks and multiplicative skid/shadow blends, on either side of glass.
    const auto savedCanvas = fr::canvasState();
    auto glassEffect = [&](int blend, float effectDepth, bool collect, bool native, bool floor) {
        FrBeginGraphics(renderer);
        FrSetUiRendering(0);
        FrSetBackgroundColor(0x202020);
        auto glass = [&]() {
            position.v[Z] = 200;
            poly.Type = POLY_DOUBLE | POLY_SEMITRANS | (floor ? POLY_MIRROR : 0);
            for (auto& c : colors.rgb) { c.r = 255; c.g = c.b = 0; c.a = 128; }
            DrawModel(&model, &matrix, &position, MODEL_PLAIN);
        };
        auto effect = [&]() {
            if (native) {
                float transform[20]{};
                for (int axis = 0; axis < 3; ++axis) {
                    for (int k = 0; k < 3; ++k)
                        transform[axis * 4 + k] = ViewMatrixScaled.m[k * 3 + axis];
                    transform[axis * 4 + 3] = ViewTransScaled.v[axis];
                }
                transform[12] = RenderSettings.GeomCentreX;
                transform[13] = RenderSettings.GeomCentreY;
                transform[14] = RenderSettings.ZedFarDivDist;
                transform[15] = RenderSettings.ZedFarMulNear / RenderSettings.ZedDrawDist;
                transform[17] = RenderSettings.FarClip;
                fr::VulkanVertex triangle[6]{};
                triangle[0].x = -50; triangle[0].y = -50;
                triangle[1].x = 50; triangle[1].y = -50;
                triangle[2].x = 50; triangle[2].y = 50;
                triangle[3] = triangle[0]; triangle[4] = triangle[2];
                triangle[5].x = -50; triangle[5].y = 50;
                for (auto& v : triangle) { v.z = effectDepth; v.rgba = 0x80808080; }
                fr::VulkanBatch batch{};
                batch.blend = blend; batch.depthTest = true; batch.depthWrite = false;
                batch.alphaModulate = true; batch.alphaRef = 0;
                batch.camera = FrStoreCamera(transform);
                FrSubmitNativeTriangles(triangle, 6, batch);
            } else {
                auto& state = fr::canvasState();
                state.texture = nullptr; state.blend = true; state.depthTest = true;
                state.depthWrite = false; state.fog = false; state.alphaTest = false;
                state.alphaModulate = true;
                state.source = blend == 3 ? fr::Zero : blend == 2 ? fr::One : fr::SourceAlpha;
                state.destination = blend == 3 ? fr::InverseSourceColor : blend == 2 ? fr::One : fr::InverseSourceAlpha;
                fr::ScreenVertex quad[4]{};
                for (int i = 0; i < 4; ++i) {
                    quad[i].sx = i == 0 || i == 3 ? 250.f : 390.f;
                    quad[i].sy = i < 2 ? 170.f : 310.f;
                    quad[i].sz = GET_ZBUFFER(effectDepth);
                    quad[i].rhw = 1.f / effectDepth;
                    quad[i].color = 0x80808080;
                }
                fr::drawScreen(fr::Primitive::Fan, quad, 4);
            }
        };
        if (collect) {
            glass(); FrBeginSceneEffects(); effect(); FrFlushSceneTransparency();
        } else if (floor || effectDepth <= 200) {
            glass(); FrFlushSceneTransparency(); effect();
        } else {
            effect(); glass(); FrFlushSceneTransparency();
        }
        FrFlushGraphics();
        const auto image = renderer.readback();
        return image;
    };
    for (int blend : {1, 2, 3}) for (bool native : {false, true})
        for (bool floor : {false, true}) for (float depth : {100.f, 200.f, 300.f}) {
            const auto expected = glassEffect(blend, depth, false, native, floor);
            if (glassEffect(blend, depth, true, native, floor) != expected)
                throw std::runtime_error("Glass/effect or reflective-floor/decal composition order mismatch");
        }
    fr::canvasState() = savedCanvas;
    puts("PASS effects/glass: alpha, additive, skid/shadow, native arrows, foreground/background and reflective floors");
    scene.bindOriginalWorld(nullptr);
    puts("PASS global glass/object and ghost/glass transparency ordering GPU pixels");
    // A fully faded additive reflection must not paint the level fog colour
    // over the floor (the Supermarket fluorescent halos used to do this).
    const auto savedMirror = RenderSettings.Mirror;
    const float savedHeight = MirrorHeight, savedAdd = MirrorAdd, savedMul = MirrorMul;
    RenderSettings.Mirror = TRUE;
    MirrorHeight = 0;
    MirrorAdd = 255;
    MirrorMul = 0;
    scene.bindOriginalWorld(&world);
    FOG_COLOR(0x483e32);
    poly.Type = POLY_DOUBLE | POLY_SEMITRANS | POLY_SEMITRANS_ONE;
    FrBeginGraphics(renderer);
    FrSetBackgroundColor(0x203040);
    DrawModel(&model, &matrix, &position, MODEL_NODRAW | MODEL_MIRROR);
    FrFlushSceneTransparency();
    FrFlushGraphics();
    pixels = renderer.readback();
    if (pixels[center] != 32 || pixels[center + 1] != 48 || pixels[center + 2] != 64)
        throw std::runtime_error("Faded additive reflection left a coloured polygon");
    RenderSettings.Mirror = savedMirror;
    MirrorHeight = savedHeight;
    MirrorAdd = savedAdd;
    MirrorMul = savedMul;
    scene.bindOriginalWorld(nullptr);
    poly.Type = POLY_DOUBLE;
    puts("PASS additive reflection fades to zero contribution with coloured level fog");
    // A direct model pass must not leave its texture on legacy colour/effect draws.
    const unsigned char skyBlue[] = {80, 144, 192, 255};
    FrBeginGraphics(renderer);
    auto* texture = FrCreateTexture(1, 1, skyBlue, false);
    auto* savedTexture = TexInfo[TPAGE_MISC1].Texture;
    TexInfo[TPAGE_MISC1].Texture = texture;
    poly.Tpage = TPAGE_MISC1;
    DrawModel(&model, &matrix, &position, MODEL_PLAIN);
    SET_TPAGE(-1);
    ZBUFFER_OFF();
    BLEND_OFF();
    VERTEX_TEX1 quad[4]{};
    for (int i = 0; i < 4; ++i) {
        quad[i].sx = (i == 0 || i == 3) ? 100 : 540;
        quad[i].sy = i < 2 ? 100 : 380;
        quad[i].sz = .5f;
        quad[i].rhw = 1;
        quad[i].color = 0xffffffff;
    }
    fr::drawScreen(fr::Primitive::Fan, quad, 4);
    FrFlushGraphics();
    pixels = renderer.readback();
    if (pixels[center] != 255 || pixels[center + 1] != 255 || pixels[center + 2] != 255)
        throw std::runtime_error("World/model texture leaked onto an untextured effect");
    (fr::canvasState().texture = nullptr);
    TexInfo[TPAGE_MISC1].Texture = savedTexture;
    texture->Release();
    puts("PASS direct-model to legacy untextured effect texture isolation");
    // A TV quad crossing the eye/near plane must match an explicitly clipped
    // reference. The old z=max(z,1) CPU projection changes this polygon.
    extern void FrDrawWorldScreen(FrVector3*, VERTEX_TEX1*, long, long, long);
    FrVector3 crossing[4] = {{{-10, -10, -10}}, {{10, -10, -10}}, {{10, 10, 20}}, {{-10, 10, 20}}};
    FrVector3 clipped[4] = {{{-10, -2.f / 3, 4}}, {{10, -2.f / 3, 4}}, {{10, 10, 20}}, {{-10, 10, 20}}};
    VERTEX_TEX1 tv[4]{};
    for (auto& v : tv)
        v.color = 0xffffffff;
    SetViewport(0, 0, 640, 480, 320);
    SetCameraView(&IdentityMatrix, &origin, 0);
    auto screenPixels = [&](FrVector3* p) {
        FrBeginGraphics(renderer);
        FrSetUiRendering(0);
        FrDrawWorldScreen(p, tv, 4, -1, FALSE);
        FrFlushGraphics();
        return renderer.readback();
    };
    auto crossingPixels = screenPixels(crossing), referencePixels = screenPixels(clipped);
    size_t differences = 0, covered = 0;
    for (size_t i = 0; i < crossingPixels.size(); i += 4) {
        if (crossingPixels[i] != referencePixels[i])
            ++differences;
        if (crossingPixels[i])
            ++covered;
    }
    if (differences > 640 || covered < 10000)
        throw std::runtime_error("World TV near-plane clipping differs from clipped reference");
    for (auto& p : crossing)
        p.v[Z] -= 40;
    auto behindPixels = screenPixels(crossing);
    for (size_t i = 0; i < behindPixels.size(); i += 4)
        if (behindPixels[i])
            throw std::runtime_error("Behind-camera TV drew over the world");
    printf("PASS world TV GPU clipping: %zu covered pixels, %zu edge differences, behind-camera rejected\n",
           covered, differences);
    // The real name-wheel handler must ignore stale vertex lights when no light
    // affects it (including the user disabling dynamic lighting).
    OBJECT* wheel = OBJ_ObjectHead;
    while (wheel && wheel->Type != OBJECT_TYPE_NAMEWHEEL)
        wheel = wheel->next;
    if (!wheel)
        throw std::runtime_error("Missing frontend name wheel fixture");
    auto* wheelData = static_cast<NAMEWHEEL_OBJ*>(wheel->Data);
    auto& wheelModel = LevelModel[wheelData->WheelModel].Model;
    auto& view = g_CameraPositions[TITLESCREEN_CAMPOS_NAME_SELECT];
    BuildLookMatrixForward(&view.vEye, &view.vFocusPt, &matrix);
    SetViewport(0, 0, 640, 480, 320);
    SetCameraView(&matrix, &view.vEye, 0);
    RenderSettings.Light = FALSE;
    RenderSettings.Env = FALSE;
    auto wheelPixels = [&](long r, long g, long b) {
        for (int i = 0; i < wheelModel.VertNum; ++i) {
            wheelModel.VertPtr[i].r = r;
            wheelModel.VertPtr[i].g = g;
            wheelModel.VertPtr[i].b = b;
        }
        FrBeginGraphics(renderer);
        FrSetUiRendering(0);
        wheel->renderhandler(wheel);
        FrFlushGraphics();
        return renderer.readback();
    };
    auto neutral = wheelPixels(0, 0, 0), poisoned = wheelPixels(500, -500, 100);
    if (neutral != poisoned)
        throw std::runtime_error("Unlit name wheel consumed stale vertex lighting");
    RenderSettings.Light = TRUE;
    AffectMovingLightCount = 0;
    if (neutral != wheelPixels(-100, 500, -300))
        throw std::runtime_error("Unaffected name wheel consumed stale vertex lighting");
    puts("PASS real name wheel: unlit output independent of poisoned vertex colours");
    const auto wheelMirror = RenderSettings.Mirror;
    RenderSettings.Mirror = FALSE;
    auto unreflected = wheelPixels(0, 0, 0);
    RenderSettings.Mirror = TRUE;
    auto reflected = wheelPixels(0, 0, 0);
    size_t reflectedPixels = 0;
    for (size_t i = 0; i < reflected.size(); i += 4)
        if (reflected[i] != unreflected[i] || reflected[i + 1] != unreflected[i + 1] ||
            reflected[i + 2] != unreflected[i + 2])
            ++reflectedPixels;
    RenderSettings.Mirror = wheelMirror;
    if (reflectedPixels < 100)
        throw std::runtime_error("Name wheel/stand reflection is missing");
    printf("PASS actual name wheel/stand reflection: %zu pixels\n", reflectedPixels);
    // Reproduction from the user's Mode return video: the engine camera endpoint
    // lies inside a hanging monitor from the PC frontend asset set.
    extern float FrSmallScreenOpacity(MODEL*, FrMatrix3*, FrVector3*);
    const auto& modeView = g_CameraPositions[TITLESCREEN_CAMPOS_RACE];
    BuildLookMatrixForward(const_cast<FrVector3*>(&modeView.vEye), const_cast<FrVector3*>(&modeView.vFocusPt),
                           &matrix);
    SetCameraView(&matrix, const_cast<FrVector3*>(&modeView.vEye), 0);
    int hiddenMonitors = 0, distantMonitors = 0;
    for (auto* obj = OBJ_ObjectHead; obj; obj = obj->next)
        if (obj->Type == OBJECT_TYPE_SMALLSCREEN) {
            const float opacity = FrSmallScreenOpacity(&LevelModel[obj->DefaultModel].Model,
                                                       &obj->body.Centre.WMatrix, &obj->body.Centre.Pos);
            if (opacity == 0.f)
                ++hiddenMonitors;
            if (opacity == 1.f)
                ++distantMonitors;
        }
    if (hiddenMonitors != 2 || distantMonitors != 2)
        throw std::runtime_error("Mode camera monitor obstruction regression");
    puts("PASS actual Mode camera: intersecting monitors hidden, distant monitors preserved");
}
