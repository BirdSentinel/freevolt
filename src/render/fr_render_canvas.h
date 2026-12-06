#pragma once
#pragma push_macro("bool")
#undef bool
#include "render/fr_render_frame.h"
#include <cstdint>
namespace fr {
// Screen geometry is produced directly in the GPU vertex layout. No FVF,
// byte-stride decoding or graphics API translation is involved in submission.
struct ScreenPosition {
    float x, y, z, w;
};
struct ScreenVertex {
    union {
        struct {
            float sx, sy, sz, rhw;
        };
        struct {
            float x, y, z, w;
        };
        ScreenPosition p;
    };
    uint32_t color;
    float tu, tv;
    uint32_t specular;
    float tu2, tv2, padding[2];
};
static_assert(sizeof(ScreenVertex) == sizeof(VulkanVertex));
static_assert(offsetof(ScreenVertex, tu) == offsetof(VulkanVertex, u));
static_assert(offsetof(ScreenVertex, specular) == offsetof(VulkanVertex, fog));
enum class Primitive { Triangles, Fan, Strip, Quads, Points, Lines, LineLoop };
enum BlendFactor { Zero, One, SourceAlpha, InverseSourceAlpha, InverseSourceColor };
struct CanvasState {
    FrTexture* texture = nullptr;
    bool blend = false, depthTest = false, depthWrite = false, fog = false, alphaTest = true;
    bool alphaModulate = false, wrap = false;
    uint32_t alphaReference = 128, fogColor = 0;
    BlendFactor source = SourceAlpha, destination = InverseSourceAlpha;
};
static_assert(sizeof(CanvasState) == sizeof(FrTexture*) + 24, "Native render state ABI changed");
CanvasState& canvasState();
// Scoped UI geometry transform, independent of texture/material changes.
struct CanvasTransform { float scale = 1, x = 0, y = 0; bool forceAspect = false; };
CanvasTransform& canvasTransform();
void drawScreen(Primitive primitive, const ScreenVertex* vertices, unsigned count,
                const uint16_t* indices = nullptr);
} // namespace fr

#pragma pop_macro("bool")
