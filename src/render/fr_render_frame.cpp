#include "render/fr_render_frame.h"
#include "render/fr_render_distance.h"
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <cstring>
#include <cmath>
#include <string>
#include <deque>
#include <algorithm>
void (*FrCollectSceneEffect)(const fr::VulkanVertex*, const fr::VulkanBatch&) = nullptr;
namespace {
fr::VulkanRenderer* renderer = nullptr;
std::vector<fr::VulkanVertex> vertices;
std::vector<fr::VulkanBatch> batches;
std::deque<fr::VulkanCamera> frameCameras;
std::vector<std::shared_ptr<const fr::VulkanModelParams>> frameModels;
std::vector<std::shared_ptr<fr::VulkanModelParams>> modelPool;
size_t nextModel = 0;
std::vector<std::pair<std::array<float, 8>, const fr::VulkanModelParams*>> canvasMaterials;
float horizontalScale = 1;
bool uiRendering = false;
float sceneScissor[4]{};
float sceneCorner[2]{};
float sceneViewport[4]{};
bool localViewportScissor = false;
struct EnvironmentSnapshot {
    const fr::VulkanModelParams* model;
    std::array<float, 7> view;
};
std::vector<EnvironmentSnapshot> environmentSnapshots;
void appendBatch(const fr::VulkanBatch& submitted) {
    if (!submitted.count)
        return;
    static const bool checkEnvironment = std::getenv("FREEVOLT_TEST_ENV_SNAPSHOTS") != nullptr;
    if (checkEnvironment && submitted.model && submitted.model->values[27] == 4) {
        EnvironmentSnapshot snapshot{submitted.model, {}};
        std::copy_n(submitted.model->values + 20, 7, snapshot.view.begin());
        environmentSnapshots.push_back(snapshot);
    }
    fr::VulkanBatch batch = submitted;
    std::copy(sceneViewport, sceneViewport + 4, batch.viewport);
    std::copy(sceneScissor, sceneScissor + 4, batch.scissor);
    std::copy(sceneCorner, sceneCorner + 2, batch.clipCorner);
    if (!batches.empty()) {
        auto& last = batches.back();
        if (!last.packet && !batch.packet && !batch.clear && last.geometry == batch.geometry &&
            last.first + last.count == batch.first && last.texture == batch.texture &&
            last.blend == batch.blend && last.depthTest == batch.depthTest &&
            last.depthWrite == batch.depthWrite && last.alphaRef == batch.alphaRef &&
            last.alphaModulate == batch.alphaModulate && last.cull == batch.cull && last.wrap == batch.wrap &&
            last.camera == batch.camera && last.model == batch.model &&
            std::equal(last.viewport, last.viewport + 4, batch.viewport) &&
            std::equal(last.scissor, last.scissor + 4, batch.scissor) &&
            std::equal(last.clipCorner, last.clipCorner + 2, batch.clipCorner)) {
            last.count += batch.count;
            last.record = 0;
            return;
        }
    }
    batches.push_back(batch);
}
} // namespace
void FrSetLocalViewportScissor(long enabled) { localViewportScissor = enabled; }
void FrSetSceneViewport(float x, float y, float width, float height) {
    sceneViewport[0] = x; sceneViewport[1] = y;
    sceneViewport[2] = width; sceneViewport[3] = height;
}
void FrSubmitNativeTriangles(const fr::VulkanVertex* data, unsigned count, fr::VulkanBatch batch) {
    batch.first = uint32_t(vertices.size());
    batch.count = count;
    vertices.insert(vertices.end(), data, data + count);
    FrSubmitNativeBatch(batch);
}
fr::VulkanVertex* FrReserveNativeVertices(unsigned count, unsigned& first) {
    first = unsigned(vertices.size());
    vertices.resize(vertices.size() + count);
    return count ? vertices.data() + first : nullptr;
}
const fr::VulkanCamera* FrStoreCamera(const float* values) {
    for (const auto& camera : frameCameras)
        if (!memcmp(camera.values, values, sizeof(camera.values)))
            return &camera;
    frameCameras.emplace_back();
    memcpy(frameCameras.back().values, values, sizeof(frameCameras.back().values));
    return &frameCameras.back();
}
void FrKeepModelParams(std::shared_ptr<const fr::VulkanModelParams> model) {
    frameModels.push_back(std::move(model));
}
std::shared_ptr<fr::VulkanModelParams> FrAcquireModelParams() {
    // Cached geometry may retain a parameter block. Only pool-exclusive blocks
    // can be recycled; frame owners remain alive until graphics are flushed.
    while (nextModel < modelPool.size() && modelPool[nextModel].use_count() != 1)
        ++nextModel;
    if (nextModel == modelPool.size())
        modelPool.push_back(std::make_shared<fr::VulkanModelParams>());
    auto result = modelPool[nextModel++];
    *result = fr::VulkanModelParams{};
    return result;
}
void FrSubmitNativeBatch(const fr::VulkanBatch& batch) {
    if (FrCollectSceneEffect && !uiRendering && batch.blend && batch.depthTest &&
        !batch.depthWrite && !batch.geometry && batch.count && batch.count % 3 == 0) {
        FrCollectSceneEffect(vertices.data() + batch.first, batch);
        return;
    }
    appendBatch(batch);
}
void FrPrepareNativeBatch(fr::VulkanBatch& batch) {
    renderer->prepareBatch(batch);
}
bool FrSupportsShaderModelMirrors() {
    return renderer && renderer->backend() == fr::RendererBackend::Vulkan;
}
long FrUseDistantGeometry() {
    static const bool fullDetail = std::getenv("FREEVOLT_FULL_DETAIL") != nullptr;
    return !fullDetail && renderer && renderer->backend() == fr::RendererBackend::Vulkan;
}
void FrPrepareNativeBatches(std::vector<fr::VulkanBatch>& batches) {
    renderer->prepareBatches(batches);
}
unsigned FrCreateGeometry(const std::vector<fr::VulkanVertex>& data) {
    return renderer->createGeometry(data);
}
void FrUpdateGeometry(unsigned id, const std::vector<fr::VulkanVertex>& data) {
    renderer->updateGeometry(id, data);
}
void FrDestroyGeometry(unsigned id) {
    if (renderer)
        renderer->retireGeometry(id);
}
void FrSetDisplayAspect(float aspect) {
    horizontalScale = aspect > 0 ? (4.f / 3.f) / aspect : 1;
}
float FrHorizontalScale() {
    return horizontalScale;
}
float FrWideOffset() {
    return std::max(0.f, (640.f / horizontalScale - 640.f) * .5f);
}
float FrTallOffset() {
    return std::max(0.f, (480.f * horizontalScale - 480.f) * .5f);
}
void FrSetUiRendering(long enabled) {
    uiRendering = enabled != 0;
}
void FrBeginGraphics(fr::VulkanRenderer& target) {
    FrSetSceneViewport(0, 0, 0, 0);
    vertices.clear();
    environmentSnapshots.clear();
    batches.clear();
    canvasMaterials.clear();
    frameModels.clear();
    nextModel = 0;
    frameCameras.clear();
    FrClearSceneScissor();
    renderer = &target;
    renderer->releaseRetiredGeometry();
    renderer->setBackgroundColor(0);
}
void FrSetSceneScissor(float left, float top, float right, float bottom, float cornerX, float cornerY) {
    if (localViewportScissor) {
        left = sceneViewport[0] * 640 + left * sceneViewport[2];
        right = sceneViewport[0] * 640 + right * sceneViewport[2];
        top = sceneViewport[1] * 480 + top * sceneViewport[3];
        bottom = sceneViewport[1] * 480 + bottom * sceneViewport[3];
        cornerX *= sceneViewport[2]; cornerY *= sceneViewport[3];
    }
    sceneCorner[0] = cornerX;
    sceneCorner[1] = cornerY;
    sceneScissor[0] = left;
    sceneScissor[1] = top;
    sceneScissor[2] = right;
    sceneScissor[3] = bottom;
}
void FrClearSceneScissor() {
    std::fill(sceneScissor, sceneScissor + 4, 0.f);
    std::fill(sceneCorner, sceneCorner + 2, 0.f);
}
void FrClearSceneRegion(unsigned rgb, bool clearColor) {
    // One degenerate triangle carries the clear; it rasterizes no pixels.
    unsigned first = 0;
    auto* vertex = FrReserveNativeVertices(3, first);
    for (int i = 0; i < 3; ++i) {
        vertex[i] = {};
        vertex[i].rhw = 1;
    }
    fr::VulkanBatch batch{};
    batch.first = first;
    batch.count = 3;
    batch.texture = 0;
    batch.depthTest = batch.depthWrite = false;
    batch.clear = fr::VulkanClearRegion | (clearColor ? 0 : fr::VulkanClearDepthOnly) | (rgb & 0xffffff);
    appendBatch(batch);
}
void FrSetBackgroundColor(unsigned rgb) {
    if (renderer)
        renderer->setBackgroundColor(rgb);
}
FrTexture* FrCreateDynamicTexture(unsigned width, unsigned height, const unsigned char* rgba) {
    auto* t = new FrTexture;
    t->id = renderer->createTexture(width, height, rgba, true);
    t->width = width;
    t->height = height;
    t->linearCoordinates = false;
    return t;
}
void FrUpdateTexture(FrTexture* texture, const unsigned char* rgba) {
    renderer->updateTexture(texture->id, rgba);
}
void FrFlushGraphics() {
    if (!renderer)
        throw std::runtime_error("No renderer");
    if (std::getenv("FREEVOLT_PROFILE")) {
        static unsigned n = 0;
        if (!(n++ % 600))
            printf("DRAW vertices=%zu batches=%zu\n", vertices.size(), batches.size());
    }
    for (const auto& snapshot : environmentSnapshots)
        if (!std::equal(snapshot.view.begin(), snapshot.view.end(), snapshot.model->values + 20))
            throw std::runtime_error("World reflection camera changed after viewport submission");
    renderer->render(vertices, batches);
}
FrTexture* FrCreateTexture(unsigned width, unsigned height, const unsigned char* rgba, bool linearCoordinates,
                           bool smoothAlpha) {
    if (!renderer)
        throw std::runtime_error("No renderer");
    auto t = std::make_unique<FrTexture>();
    t->id = renderer->createTexture(width, height, rgba, false, smoothAlpha);
    t->width = width;
    t->height = height;
    t->linearCoordinates = linearCoordinates;
    return t.release();
}

bool FrIsUiRendering() {
    return uiRendering;
}
const fr::VulkanModelParams* FrStoreCanvasMaterial(const std::array<float, 8>& values) {
    for (const auto& entry : canvasMaterials)
        if (entry.first == values)
            return entry.second;
    auto model = FrAcquireModelParams();
    std::copy(values.begin(), values.end(), model->values);
    model->values[27] = 5;
    const auto* result = model.get();
    FrKeepModelParams(std::move(model));
    canvasMaterials.emplace_back(values, result);
    return result;
}
#include "render/fr_render_canvas.h"
unsigned FrGetFogColor() {
    return fr::canvasState().fogColor;
}
