#pragma once
#include "render/fr_render_canvas.h"

// Padded pickup cells in the restored 1024px atlas, shared by HUD and Instructions.
inline bool FrDrawFxPickup(FrTexture* texture, int iIndex, float centerX, float centerY,
                   float size, unsigned rgba) {
    if (!texture || texture->width != 1024 || texture->height != 1024 || iIndex < 0 || iIndex >= 12)
        return false;
    struct Bounds { float left, top, right, bottom; };
    static const Bounds bounds[12] = {
        {4, 900, 124, 1020}, {260, 900, 380, 1020},
        {388, 900, 508, 1020}, {900, 900, 1020, 1020},
        {132, 900, 252, 1020}, {772, 900, 892, 1020},
        {516, 900, 636, 1020}, {4, 772, 124, 892},
        {644, 900, 764, 1020}, {132, 772, 252, 892},
        {388, 772, 508, 892}, {520, 772, 640, 892}
    };
    const auto& b = bounds[iIndex];
    struct Point { float x, y; };
    Point points[4] = {{b.left, b.top}, {b.right, b.top},
                       {b.right, b.bottom}, {b.left, b.bottom}};
    constexpr unsigned count = 4;
    const float w = b.right - b.left, h = b.bottom - b.top;
    const float scale = size / (w > h ? w : h);
    fr::ScreenVertex vertices[4]{};
    for (unsigned i = 0; i < count; ++i) {
        auto& vertex = vertices[i];
        vertex.sx = centerX + (points[i].x - (b.left + b.right) * .5f) * scale;
        vertex.sy = centerY + (points[i].y - (b.top + b.bottom) * .5f) * scale;
        vertex.rhw = 1;
        vertex.color = rgba;
        vertex.tu = points[i].x / 1024.f;
        vertex.tv = points[i].y / 1024.f;
    }
    const auto saved = fr::canvasState();
    auto& state = fr::canvasState();
    state = {};
    state.texture = texture;
    state.blend = true;
    state.alphaModulate = true;
    state.alphaTest = false;
    fr::drawScreen(fr::Primitive::Fan, vertices, count);
    state = saved;
    return true;
}
