#pragma once
#include "render/fr_render_vulkan_renderer.h"
namespace fr {
// Compatibility backend: OpenGL 2.0 / GLSL 1.10, without mandatory extensions.
class OpenGLRenderer {
  public:
    OpenGLRenderer();
    ~OpenGLRenderer();
    void initialize(uint32_t width, uint32_t height, void* window);
    void resize(uint32_t width, uint32_t height);
    void setLogicalSize(float width, float height);
    uint32_t width() const;
    uint32_t height() const;
    void setVsync(bool enabled);
    void setTextureFiltering(bool trilinear, float anisotropy);
    float maxAnisotropy() const;
    uint32_t createTexture(uint32_t width, uint32_t height, const uint8_t* rgba, bool dynamic,
                           bool smoothAlpha);
    void updateTexture(uint32_t id, const uint8_t* rgba);
    uint32_t createGeometry(const std::vector<VulkanVertex>& vertices);
    void updateGeometry(uint32_t id, const std::vector<VulkanVertex>& vertices);
    void destroyGeometry(uint32_t id);
    void retireGeometry(uint32_t id);
    void releaseRetiredGeometry();
    void setBackgroundColor(uint32_t rgb);
    void render(const std::vector<VulkanVertex>& vertices, const std::vector<VulkanBatch>& batches);
    bool present();
    std::vector<uint8_t> readback();
    const char* deviceName() const;

  private:
    struct Impl;
    std::unique_ptr<Impl> p;
};
} // namespace fr
