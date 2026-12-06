#pragma once
#pragma push_macro("bool")
#undef bool
#include <cstdint>
#include <array>
#include <memory>
#include <vector>
namespace fr {
// Positive rhw: original screen-space coordinates. Zero: world-space position.
// Negative rhw: model-local position and -(original vertex index + 1).
struct VulkanVertex {
    float x, y, z, rhw;
    uint32_t rgba;
    float u, v;
    uint32_t fog = 0;
    float atlas[4]{};
};
static_assert(sizeof(VulkanVertex) == 48);
// Only values are serialized as twelve std430 vec4s. Layout: object matrix
// [0..11], environment axes [12..19], local camera/up [20..27], environment
// colour/percent [28..31], light offset/scale/attribute offset [32..35], ghost
// [36..39], radial deformation [40..46], light count [47]. Vertex attributes
// and six-vec4 light records have separate storage.
// Deformation kind 3 uses attribute [4..6] as final world positions instead
// of CPU vertex lighting; its lighting is evaluated from the original mesh.
// Vulkan rigid mirrors reuse ghost slots [36..39]: height, fade multiplier,
// fade offset, and mode -1 (distance fog) / -2 (no distance fog). Other backends
// receive ordinary CPU-reflected geometry. Positive mode remains ghost alpha.
struct VulkanModelParams {
    float values[48]{};
    std::shared_ptr<const std::vector<std::array<float, 8>>> vertices;
    bool retainVertices = false;
    std::shared_ptr<const std::vector<std::array<float, 24>>> lights;
};
struct VulkanCamera {
    float values[20]{};
};
struct VulkanBatch {
    uint32_t first, count, texture;
    uint32_t blend = 1;
    bool depthTest = true, depthWrite = true;
    float alphaRef = -1;
    uint32_t alphaModulate = 1;
    uint32_t cull = 0;
    const VulkanCamera* camera = nullptr;
    bool wrap = false;
    uint32_t geometry = 0;
    const VulkanModelParams* model = nullptr;
    uint32_t record = 0, packet = 0;
    // Optional logical-space scissor rectangle (left, top, right, bottom); an
    // empty rectangle draws to the whole target. Used by inset camera views.
    float scissor[4]{};
    float viewport[4]{}; // Normalized target rectangle; zero size means full target.
    // Diagonal corner cuts in logical-space units; zero disables them.
    float clipCorner[2]{};
    // Bit 31 clears the scissor rectangle's colour (low 24 bits, RGB) and depth
    // before this batch is drawn. Bit 30 preserves colour and clears only depth.
    uint32_t clear = 0;
};
constexpr uint32_t VulkanClearRegion = 0x80000000u;
constexpr uint32_t VulkanClearDepthOnly = 0x40000000u;
class OpenGLRenderer;
enum class RendererBackend { Auto, Vulkan, OpenGL };
class VulkanRenderer {
  public:
    VulkanRenderer();
    ~VulkanRenderer();
    VulkanRenderer(const VulkanRenderer&) = delete;
    VulkanRenderer& operator=(const VulkanRenderer&) = delete;
    void initialize(uint32_t width, uint32_t height, void* nativeWindow = nullptr, RendererBackend backend = RendererBackend::Auto);
    void resize(uint32_t width, uint32_t height);
    void setLogicalSize(float width, float height);
    uint32_t width() const;
    uint32_t height() const;
    void setVsync(bool enabled);
    // Multisampling (2/4/8 samples) or post-process FXAA; one sample and no
    // FXAA disables anti-aliasing. Requests are clamped to device support and
    // take effect at the next render().
    void setAntialiasing(uint32_t samples, bool fxaa);
    // Trilinear blends adjacent mip levels; anisotropy above one also enables
    // anisotropic filtering, clamped to maxSamplerAnisotropy.
    void setTextureFiltering(bool trilinear, float anisotropy);
    uint32_t maxMultisampling() const; // Largest supported colour+depth sample count, at most 8.
    float maxAnisotropy() const;       // One when anisotropic filtering is unsupported.
    bool fxaaSupported() const;
    uint32_t createTexture(uint32_t width, uint32_t height, const uint8_t* rgba, bool dynamic = false,
                           bool smoothAlpha = false);
    void updateTexture(uint32_t id, const uint8_t* rgba);
    uint32_t createGeometry(const std::vector<VulkanVertex>& vertices);
    void updateGeometry(uint32_t id, const std::vector<VulkanVertex>& vertices);
    // Immutable range identity; camera/model/material remain per-instance inputs.
    void prepareBatch(VulkanBatch& batch);
    // Compact consecutive retained draws with compatible pipeline state.
    // The GPU expands immutable material/range records each frame.
    void prepareBatches(std::vector<VulkanBatch>& batches);
    void destroyGeometry(uint32_t id);
    // Scene teardown may happen while the CPU still holds this frame's draws.
    void retireGeometry(uint32_t id);
    void releaseRetiredGeometry(); // Call only after discarding the CPU draw list.
    void setBackgroundColor(uint32_t rgb);
    void render(const std::vector<VulkanVertex>& vertices, const std::vector<VulkanBatch>& batches);
    bool present(); // False while minimized; no CPU blit or alternate graphics API.
    std::vector<uint8_t> readback();
    const char* deviceName() const;
    RendererBackend backend() const;

  private:
    void initializeVulkan(uint32_t width, uint32_t height, void* nativeWindow);
    std::unique_ptr<OpenGLRenderer> gl;
    struct Impl;
    std::unique_ptr<Impl> p;
};
} // namespace fr

#pragma pop_macro("bool")
