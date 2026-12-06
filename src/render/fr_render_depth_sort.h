#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace fr {
// Stable far-to-near order for descriptors with a float depth member.
// Scratch capacity persists between frames; ties retain submission order.
template <class Draw> void sortDepth(std::vector<Draw>& draws, std::vector<Draw>& scratch) {
    bool finite = true;
    for (const auto& draw : draws)
        finite &= std::isfinite(draw.depth);
    if (draws.size() < 256 || !finite) {
        std::stable_sort(draws.begin(), draws.end(),
                         [](const auto& a, const auto& b) { return a.depth > b.depth; });
        return;
    }
    scratch.resize(draws.size());
    auto key = [](float depth) {
        uint32_t bits = 0;
        if (depth != 0)
            std::memcpy(&bits, &depth, 4);
        return ~(bits & 0x80000000u ? ~bits : bits ^ 0x80000000u);
    };
    for (unsigned shift = 0; shift < 32; shift += 8) {
        size_t counts[256]{};
        for (const auto& draw : draws)
            ++counts[(key(draw.depth) >> shift) & 255];
        size_t offset = 0;
        for (auto& count : counts) {
            const size_t n = count;
            count = offset;
            offset += n;
        }
        for (const auto& draw : draws)
            scratch[counts[(key(draw.depth) >> shift) & 255]++] = draw;
        draws.swap(scratch);
    }
}
// Reuse a permutation only after proving it still gives a stable ordering of
// current input. Descriptors must have unique, reasonably dense index values.
class TemporalDepthOrder {
    std::vector<uint32_t> order, positions;

  public:
    template <class Draw> void sort(std::vector<Draw>& draws, std::vector<Draw>& scratch) {
        bool valid = order.size() == draws.size() && !order.empty();
        if (valid)
            for (size_t i = 0; i < order.size(); ++i) {
                const float depth = draws[order[i]].depth;
                if (!std::isfinite(depth) ||
                    (i && (draws[order[i - 1]].depth < depth ||
                           (draws[order[i - 1]].depth == depth && order[i - 1] > order[i])))) {
                    valid = false;
                    break;
                }
            }
        if (valid) {
            scratch.resize(draws.size());
            for (size_t i = 0; i < order.size(); ++i)
                scratch[i] = draws[order[i]];
            draws.swap(scratch);
            return;
        }
        uint32_t maximum = 0;
        bool finite = true;
        for (const auto& draw : draws) {
            maximum = std::max(maximum, uint32_t(draw.index));
            finite &= std::isfinite(draw.depth);
        }
        if (!finite || draws.size() < 256 || maximum > draws.size() * 4) {
            order.clear();
            sortDepth(draws, scratch);
            return;
        }
        positions.resize(size_t(maximum) + 1);
        for (size_t i = 0; i < draws.size(); ++i)
            positions[draws[i].index] = uint32_t(i);
        sortDepth(draws, scratch);
        order.resize(draws.size());
        for (size_t i = 0; i < draws.size(); ++i)
            order[i] = positions[draws[i].index];
    }
};
} // namespace fr
