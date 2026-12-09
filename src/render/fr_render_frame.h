#pragma once
void FrSetLocalViewportScissor(long enabled);
void FrSetSceneViewport(float x, float y, float width, float height);
#pragma push_macro("bool")
#undef bool
namespace fr {
struct VulkanVertex;
struct VulkanBatch;
} // namespace fr
fr::VulkanVertex* FrReserveNativeVertices(unsigned count, unsigned& first);
void FrSubmitNativeBatch(const fr::VulkanBatch& batch);
// Optional scene collector; depth-tested blended effects share the glass sort.
extern void (*FrCollectSceneEffect)(const fr::VulkanVertex*, const fr::VulkanBatch&);
void FrBeginSceneEffects();
void FrFlushSceneTransparency();
// Collect whole effect batches as single depth-sorted entries (see the scene).
void FrSetSceneEffectGrouping(bool whole);
void FrPrepareNativeBatch(fr::VulkanBatch& batch);
bool FrSupportsShaderModelMirrors();
#include <memory>
#include <vector>
#include "render/fr_render_texture.h"
#include "render/fr_render_vulkan_renderer.h"
const fr::VulkanCamera* FrStoreCamera(const float* values);
void FrPrepareNativeBatches(std::vector<fr::VulkanBatch>& batches);
void FrKeepModelParams(std::shared_ptr<const fr::VulkanModelParams> model);
std::shared_ptr<fr::VulkanModelParams> FrAcquireModelParams();
unsigned FrCreateGeometry(const std::vector<fr::VulkanVertex>& vertices);
void FrUpdateGeometry(unsigned id, const std::vector<fr::VulkanVertex>& vertices);
void FrDestroyGeometry(unsigned id);
void FrBeginGraphics(fr::VulkanRenderer& renderer);
void FrFlushGraphics();
void FrSetBackgroundColor(unsigned rgb);
// Restrict every following batch to a logical-space rectangle (inset camera views).
void FrSetSceneScissor(float left, float top, float right, float bottom, float cornerX = 0, float cornerY = 0);
void FrClearSceneScissor();
// Clear depth and optionally colour inside the current scene scissor rectangle.
void FrClearSceneRegion(unsigned rgb, bool clearColor = true);
void FrSubmitNativeTriangles(const fr::VulkanVertex* vertices, unsigned count, fr::VulkanBatch batch);
void FrSetDisplayAspect(float aspect);
float FrHorizontalScale();
float FrWideOffset();
float FrTallOffset();
void FrSetUiRendering(long enabled);
FrTexture* FrCreateTexture(unsigned width, unsigned height, const unsigned char* rgba, bool linearCoordinates,
                           bool smoothAlpha = false);
FrTexture* FrCreateDynamicTexture(unsigned width, unsigned height, const unsigned char* rgba);
void FrUpdateTexture(FrTexture* texture, const unsigned char* rgba);
FrTexture* FrLoadBitmapTexture(const char* source, const char* alphaMask, bool linearCoordinates,
                               bool blackKey = false, bool smoothAlpha = false, unsigned maxDimension = 0);

unsigned FrGetFogColor();

void FrRefreshAssetTextures();

bool FrIsUiRendering();
const fr::VulkanModelParams* FrStoreCanvasMaterial(const std::array<float, 8>& values);

#pragma pop_macro("bool")
