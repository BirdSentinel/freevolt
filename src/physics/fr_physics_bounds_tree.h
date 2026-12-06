#pragma once
#include <array>
#include <vector>
#include <algorithm>
#include <numeric>

namespace fr {
// Conservative broad phase for immutable collision polygons. Source ordering
// is restored before the narrow phase, which can change subsequent contacts.
class BoundsTree {
  public:
    struct Box { std::array<float, 3> low, high; };
    void build(const std::vector<Box>& boxes) {
        nodes.clear();
        indices.resize(boxes.size());
        std::iota(indices.begin(), indices.end(), 0u);
        if (!boxes.empty()) buildNode(boxes, 0, unsigned(boxes.size()));
        orderedBoxes.resize(indices.size());
        for (size_t i = 0; i < indices.size(); ++i) orderedBoxes[i] = boxes[indices[i]];
    }
    void query(const Box& box, std::vector<unsigned>& result) const {
        result.clear();
        if (!nodes.empty()) visit(0, box, result);
        std::sort(result.begin(), result.end());
    }
  private:
    struct Node { Box box; unsigned first, count, left = 0, right = 0; };
    std::vector<Node> nodes;
    std::vector<unsigned> indices;
    std::vector<Box> orderedBoxes;
    static bool overlaps(const Box& a, const Box& b) {
        for (int k = 0; k < 3; ++k)
            if (a.high[k] < b.low[k] || a.low[k] > b.high[k]) return false;
        return true;
    }
    unsigned buildNode(const std::vector<Box>& boxes, unsigned first, unsigned count) {
        Node node{boxes[indices[first]], first, count};
        for (unsigned i = first + 1; i < first + count; ++i)
            for (int k = 0; k < 3; ++k) {
                node.box.low[k] = std::min(node.box.low[k], boxes[indices[i]].low[k]);
                node.box.high[k] = std::max(node.box.high[k], boxes[indices[i]].high[k]);
            }
        const unsigned index = unsigned(nodes.size());
        nodes.push_back(node);
        if (count > 8) {
            int axis = 0;
            for (int k = 1; k < 3; ++k)
                if (node.box.high[k] - node.box.low[k] > node.box.high[axis] - node.box.low[axis]) axis = k;
            const unsigned middle = first + count / 2;
            std::nth_element(indices.begin() + first, indices.begin() + middle, indices.begin() + first + count,
                [&](unsigned a, unsigned b) {
                    return boxes[a].low[axis] + boxes[a].high[axis] < boxes[b].low[axis] + boxes[b].high[axis];
                });
            const unsigned left = buildNode(boxes, first, count / 2);
            const unsigned right = buildNode(boxes, middle, count - count / 2);
            nodes[index].left = left;
            nodes[index].right = right;
        }
        return index;
    }
    void visit(unsigned index, const Box& box, std::vector<unsigned>& result) const {
        const auto& node = nodes[index];
        if (!overlaps(node.box, box)) return;
        if (node.left) {
            visit(node.left, box, result);
            visit(node.right, box, result);
        } else {
            // A leaf overlaps as a whole, but most individual polygons may
            // still be distant. Avoid sorting/dereferencing those candidates.
            for (unsigned i = node.first; i < node.first + node.count; ++i)
                if (overlaps(orderedBoxes[i], box)) result.push_back(indices[i]);
        }
    }
};
}
