#pragma once
#include "render/fr_render_vulkan_renderer.h"
#include <algorithm>
#include <limits>
#include <stdexcept>

namespace fr {
// Only adjacent draws with identical shader inputs may share one draw ID.
// In particular, bindless textures do not make different materials equivalent.
inline bool compatibleStreamDraws(const VulkanBatch& a, const VulkanBatch& b) {
    return !a.geometry && !b.geometry && !a.packet && !b.packet && !b.clear &&
           a.count && b.count && a.texture == b.texture && a.blend == b.blend &&
           a.depthTest == b.depthTest && a.depthWrite == b.depthWrite &&
           a.alphaRef == b.alphaRef && a.alphaModulate == b.alphaModulate &&
           a.cull == b.cull && a.wrap == b.wrap && a.camera == b.camera && a.model == b.model &&
           std::equal(a.viewport, a.viewport + 4, b.viewport) &&
           std::equal(a.scissor, a.scissor + 4, b.scissor) &&
           std::equal(a.clipCorner, a.clipCorner + 2, b.clipCorner);
}

// Depth sorting scatters transient ranges. Index them in submission order so
// adjacent equal-material triangles become one draw without changing painter
// order. Retained mesh ranges and model-local vertex IDs remain untouched.
// The caller validates ranges first. Scratch capacity survives across frames.
inline bool compactStreamDraws(const std::vector<VulkanBatch>& batches,
                              std::vector<uint32_t>& indices,
                              std::vector<VulkanBatch>& compacted) {
    bool useful = false;
    for (size_t i = 1; i < batches.size(); ++i)
        if (compatibleStreamDraws(batches[i - 1], batches[i])) {
            useful = true;
            break;
        }
    if (!useful)
        return false;
    size_t vertexCount = 0;
    for (const auto& batch : batches)
        if (!batch.geometry && !batch.packet) {
            if (batch.count > std::numeric_limits<uint32_t>::max() - vertexCount)
                throw std::runtime_error("Transient draw stream exceeds 32-bit vertex range");
            vertexCount += batch.count;
        }
    indices.resize(vertexCount);
    compacted.clear();
    compacted.reserve(batches.size());
    uint32_t first = 0;
    for (auto batch : batches) {
        if (!batch.geometry && !batch.packet) {
            for (uint32_t i = 0; i < batch.count; ++i)
                indices[first + i] = batch.first + i;
            batch.first = first;
            first += batch.count;
            batch.record = 0;
            if (!compacted.empty() && compatibleStreamDraws(compacted.back(), batch)) {
                compacted.back().count += batch.count;
                continue;
            }
        }
        compacted.push_back(batch);
    }
    return true;
}
} // namespace fr
