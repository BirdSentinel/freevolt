#include "render/fr_render_canvas.h"
#include <algorithm>
#include <cstring>
#include <cmath>
#include <stdexcept>
namespace fr {
CanvasTransform& canvasTransform() {
    static CanvasTransform transform;
    return transform;
}
CanvasState& canvasState() {
    static CanvasState state;
    return state;
}
void drawScreen(Primitive primitive, const ScreenVertex* data, unsigned count, const uint16_t* indices) {
    if (!count)
        return;
    const auto& state = canvasState();
    unsigned output = 0;
    switch (primitive) {
        case Primitive::Triangles:
            if (count % 3)
                throw std::runtime_error("Incomplete triangles");
            output = count;
            break;
        case Primitive::Quads:
            if (count % 4)
                throw std::runtime_error("Incomplete quads");
            output = count / 4 * 6;
            break;
        case Primitive::Fan:
        case Primitive::Strip:
            if (count < 3)
                return;
            output = (count - 2) * 3;
            break;
        case Primitive::Points:
            output = count * 6;
            break;
        case Primitive::Lines:
            if (count % 2)
                throw std::runtime_error("Incomplete lines");
            output = count * 3;
            break;
        case Primitive::LineLoop:
            output = count * 6;
            break;
    }
    std::array<float, 8> material{};
    material[0] = state.texture && state.texture->linearCoordinates ? 1.f / state.texture->width : 1.f;
    material[1] = state.texture && state.texture->linearCoordinates ? 1.f / state.texture->height : 1.f;
    material[2] = material[3] = 1;
    // Additive halos and multiplicative shadows have zero contribution at
    // black. Fogging them towards the level colour lights up the entire quad
    // (especially lanterns in coloured fog). Ordinary alpha surfaces still
    // converge towards the level's fog colour.
    const uint32_t fogColor =
        state.blend && (state.source == One || state.source == Zero) ? 0 : state.fogColor;
    material[4] = float((fogColor >> 16) & 255) / 255.f;
    material[5] = float((fogColor >> 8) & 255) / 255.f;
    material[6] = float(fogColor & 255) / 255.f;
    // Depthless UI must not sit exactly on a clip plane (forward z=0 maps
    // to reversed z=1). Keep it inside the volume on all rasterizers.
    material[7] = float((state.fog ? 1u : 0u) | (state.depthTest ? 2u : 0u));
    if (FrIsUiRendering() && FrHorizontalScale() != 1) {
        float minX = 1e9f, minY = 1e9f, maxX = -1e9f, maxY = -1e9f;
        for (unsigned i = 0; i < count; ++i) {
            const auto& v = data[indices ? indices[i] : i];
            minX = std::min(minX, v.sx + .5f);
            maxX = std::max(maxX, v.sx + .5f);
            minY = std::min(minY, v.sy + .5f);
            maxY = std::max(maxY, v.sy + .5f);
        }
        if (canvasTransform().forceAspect || !(minX <= .5f && maxX >= 639.5f && minY <= .5f && maxY >= 479.5f)) {
            material[2] = std::min(1.f, FrHorizontalScale());
            material[3] = std::min(1.f, 1.f / FrHorizontalScale());
        }
    }
    unsigned first;
    auto* out = FrReserveNativeVertices(output, first);
    unsigned written = 0;
    const auto transform = canvasTransform();
    auto emit = [&](const ScreenVertex& v) {
        auto* target = out + written++;
        std::memcpy(target, &v, sizeof(v));
        target->x = v.sx * transform.scale + transform.x;
        target->y = v.sy * transform.scale + transform.y;
    };
    auto vertex = [&](unsigned i) -> const ScreenVertex& { return data[indices ? indices[i] : i]; };
    auto triangle = [&](unsigned a, unsigned b, unsigned c) {
        emit(vertex(a));
        emit(vertex(b));
        emit(vertex(c));
    };
    switch (primitive) {
        case Primitive::Triangles:
            for (unsigned i = 0; i < count; ++i)
                emit(vertex(i));
            break;
        case Primitive::Quads:
            for (unsigned i = 0; i < count; i += 4) {
                triangle(i, i + 1, i + 2);
                triangle(i, i + 2, i + 3);
            }
            break;
        case Primitive::Fan:
            for (unsigned i = 2; i < count; ++i)
                triangle(0, i - 1, i);
            break;
        case Primitive::Strip:
            for (unsigned i = 2; i < count; ++i)
                triangle(i - 2, i - 1, i);
            break;
        case Primitive::Points:
            for (unsigned i = 0; i < count; ++i) {
                auto a = vertex(i), b = a, c = a, d = a;
                a.sx -= .5f;
                a.sy -= .5f;
                b.sx += .5f;
                b.sy -= .5f;
                c.sx += .5f;
                c.sy += .5f;
                d.sx -= .5f;
                d.sy += .5f;
                emit(a);
                emit(b);
                emit(c);
                emit(a);
                emit(c);
                emit(d);
            }
            break;
        case Primitive::Lines:
        case Primitive::LineLoop:
            for (unsigned i = 0; i < count; i += primitive == Primitive::Lines ? 2 : 1) {
                auto a = vertex(i), b = vertex((i + 1) % count);
                float dx = b.sx - a.sx, dy = b.sy - a.sy, length = std::sqrt(dx * dx + dy * dy);
                if (length == 0)
                    continue;
                float ox = -dy * .5f / length, oy = dx * .5f / length;
                auto c = b, d = a;
                a.sx += ox;
                a.sy += oy;
                b.sx += ox;
                b.sy += oy;
                c.sx -= ox;
                c.sy -= oy;
                d.sx -= ox;
                d.sy -= oy;
                emit(a);
                emit(b);
                emit(c);
                emit(a);
                emit(c);
                emit(d);
            }
            break;
    }
    VulkanBatch batch{};
    batch.first = first;
    batch.count = written;
    batch.texture = state.texture ? state.texture->id : 0;
    batch.blend = !state.blend ? 0 : state.source == Zero ? 3 : state.source == One ? 2 : 1;
    batch.depthTest = state.depthTest;
    batch.depthWrite = state.depthWrite;
    // Additive/multiplicative blending does not use source alpha. Retain the
    // alpha test so transparent texels (which can contain white RGB) stay hidden.
    batch.alphaRef = batch.blend == 1 ? 0.f
                     : state.alphaTest ? float(state.alphaReference & 255) / 255.f : -1.f;
    batch.alphaModulate = state.alphaModulate;
    batch.wrap = state.wrap || (state.texture && state.texture->repeat);
    batch.model = FrStoreCanvasMaterial(material);
    FrSubmitNativeBatch(batch);
}
} // namespace fr
