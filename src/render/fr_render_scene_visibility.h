#pragma once
#include <array>
#include <vector>
#include <algorithm>
#include <numeric>
#include <cmath>

namespace fr {
// Built once for immutable scene bounds. Query output is restored to source
// order so equal-depth surfaces and stable transparency ties do not change.
class VisibilityTree {
  public:
    struct Sphere {
        std::array<float, 3> centre;
        float radius;
    };
    void clear() {
        nodes.clear();
        indices.clear();
    }
    void build(const std::vector<Sphere>& bounds) {
        clear();
        indices.resize(bounds.size());
        std::iota(indices.begin(), indices.end(), 0u);
        if (!bounds.empty())
            buildNode(bounds, 0, unsigned(bounds.size()));
    }
    template <class Visible> void query(Visible visible, std::vector<unsigned>& output) const {
        output.clear();
        if (!nodes.empty())
            visit(0, visible, output);
        std::sort(output.begin(), output.end());
    }

  private:
    struct Node {
        Sphere bounds;
        unsigned first, count, left = 0, right = 0;
    };
    std::vector<Node> nodes;
    std::vector<unsigned> indices;
    unsigned buildNode(const std::vector<Sphere>& bounds, unsigned first, unsigned count) {
        auto low = bounds[indices[first]].centre, high = low;
        for (unsigned i = first; i < first + count; ++i)
            for (int k = 0; k < 3; ++k) {
                const auto& b = bounds[indices[i]];
                low[k] = (std::min)(low[k], b.centre[k] - b.radius);
                high[k] = (std::max)(high[k], b.centre[k] + b.radius);
            }
        Node node{};
        node.first = first;
        node.count = count;
        float square = 0;
        int axis = 0;
        for (int k = 0; k < 3; ++k) {
            node.bounds.centre[k] = (low[k] + high[k]) * .5f;
            const float half = (high[k] - low[k]) * .5f;
            square += half * half;
            if (high[k] - low[k] > high[axis] - low[axis])
                axis = k;
        }
        node.bounds.radius = std::sqrt(square) + .01f;
        const unsigned index = unsigned(nodes.size());
        nodes.push_back(node);
        if (count > 16) {
            const unsigned middle = first + count / 2;
            std::nth_element(
                indices.begin() + first, indices.begin() + middle, indices.begin() + first + count,
                [&](unsigned a, unsigned b) { return bounds[a].centre[axis] < bounds[b].centre[axis]; });
            const unsigned left = buildNode(bounds, first, count / 2),
                           right = buildNode(bounds, middle, count - count / 2);
            nodes[index].left = left;
            nodes[index].right = right;
        }
        return index;
    }
    template <class Visible>
    void visit(unsigned index, Visible& visible, std::vector<unsigned>& output) const {
        const auto& node = nodes[index];
        if (!visible(node.bounds))
            return;
        if (node.left) {
            visit(node.left, visible, output);
            visit(node.right, visible, output);
        } else
            output.insert(output.end(), indices.begin() + node.first,
                          indices.begin() + node.first + node.count);
    }
};
} // namespace fr
