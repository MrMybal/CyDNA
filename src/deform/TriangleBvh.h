// CyDNA — Internal search of the closest triangle of a mesh.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#pragma once

#include "cydna/core/Status.h"
#include "cydna/core/Types.h"

#include <array>
#include <span>
#include <vector>

namespace cydna {

/// Closest point on triangle (a, b, c) with barycentric weights (w0, w1, w2).
cyskalyr::Vec3 closestPointOnTriangle(const cyskalyr::Vec3& p, const cyskalyr::Vec3& a, const cyskalyr::Vec3& b,
                                      const cyskalyr::Vec3& c, float& w0, float& w1, float& w2) noexcept;

/// A tree of boxes around the triangles. It answers exactly like a loop over all the triangles in order:
/// same triangle, same bits. When several triangles are at the same distance, the first one wins.
class TriangleBvh {
public:
    struct Hit {
        cysokl::u32 triangle = 0u;
        cyskalyr::Vec3 point{};
        std::array<float, 3> weights{1.0f, 0.0f, 0.0f};
    };

    /// The mesh must outlive the tree. `expectedQueries` is a hint: for a few points, going through all the
    /// triangles costs less than building the tree. Throws std::bad_alloc.
    Status build(std::span<const cyskalyr::Vec3> positions, std::span<const cysokl::u32> indices,
                 std::size_t expectedQueries);

    /// Closest triangle at a squared distance strictly below `maxDistanceSq`; false when there is none.
    bool closest(const cyskalyr::Vec3& point, float maxDistanceSq, Hit& out) const noexcept;

private:
    struct Triangle {
        cyskalyr::Vec3 a, b, c;
        cysokl::u32 index;
    };
    struct Node {
        cyskalyr::Vec3 min, max;
        cysokl::u32 first;  // leaf: first triangle; otherwise: second child, the first one is the next node
        cysokl::u32 count;  // 0 for a node with children
    };

    void split(cysokl::u32 first, cysokl::u32 count);

    std::span<const cyskalyr::Vec3> positions_;
    std::span<const cysokl::u32> indices_;
    std::vector<Triangle> triangles_;  // sorted by leaf; empty without a tree
    std::vector<Node> nodes_;
    float padding_ = 0.0f;
};

}  // namespace cydna
