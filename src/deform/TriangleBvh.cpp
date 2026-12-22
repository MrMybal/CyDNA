// CyDNA — Bounding box tree over the triangles of a mesh.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#include "TriangleBvh.h"

#include <algorithm>
#include <cmath>

namespace cydna {

namespace {

constexpr cysokl::u32 kLeafSize = 4u;
/// Building the tree costs as much as this many passes over the triangles.
constexpr std::size_t kFewQueries = 16u;

float axisOf(const cyskalyr::Vec3& v, int axis) noexcept { return axis == 0 ? v.x : axis == 1 ? v.y : v.z; }

float boxDistanceSq(const cyskalyr::Vec3& p, const cyskalyr::Vec3& min, const cyskalyr::Vec3& max) noexcept {
    const float dx = std::max(std::max(min.x - p.x, p.x - max.x), 0.0f);
    const float dy = std::max(std::max(min.y - p.y, p.y - max.y), 0.0f);
    const float dz = std::max(std::max(min.z - p.z, p.z - max.z), 0.0f);
    return dx * dx + dy * dy + dz * dz;
}

/// Keeps the closest triangle in `out`; at the same distance, the first one of the mesh.
void keepClosest(const cyskalyr::Vec3& point, const cyskalyr::Vec3& a, const cyskalyr::Vec3& b, const cyskalyr::Vec3& c,
                 cysokl::u32 index, float& bestSq, bool& found, TriangleBvh::Hit& out) noexcept {
    float w0 = 0.0f, w1 = 0.0f, w2 = 0.0f;
    const cyskalyr::Vec3 q = closestPointOnTriangle(point, a, b, c, w0, w1, w2);
    const cyskalyr::Vec3 d = point - q;
    const float distanceSq = cyskalyr::dot(d, d);
    if (distanceSq < bestSq || (found && distanceSq == bestSq && index < out.triangle)) {
        bestSq = distanceSq;
        out = TriangleBvh::Hit{index, q, {w0, w1, w2}};
        found = true;
    }
}

}  // namespace

cyskalyr::Vec3 closestPointOnTriangle(const cyskalyr::Vec3& p, const cyskalyr::Vec3& a, const cyskalyr::Vec3& b,
                                      const cyskalyr::Vec3& c, float& w0, float& w1, float& w2) noexcept {
    const cyskalyr::Vec3 ab = b - a;
    const cyskalyr::Vec3 ac = c - a;
    const cyskalyr::Vec3 ap = p - a;
    const float d1 = cyskalyr::dot(ab, ap);
    const float d2 = cyskalyr::dot(ac, ap);
    if (d1 <= 0.0f && d2 <= 0.0f) {
        w0 = 1.0f;
        w1 = 0.0f;
        w2 = 0.0f;
        return a;
    }

    const cyskalyr::Vec3 bp = p - b;
    const float d3 = cyskalyr::dot(ab, bp);
    const float d4 = cyskalyr::dot(ac, bp);
    if (d3 >= 0.0f && d4 <= d3) {
        w0 = 0.0f;
        w1 = 1.0f;
        w2 = 0.0f;
        return b;
    }

    const float vc = d1 * d4 - d3 * d2;
    if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) {
        const float v = d1 / (d1 - d3);
        w0 = 1.0f - v;
        w1 = v;
        w2 = 0.0f;
        return a + ab * v;
    }

    const cyskalyr::Vec3 cp = p - c;
    const float d5 = cyskalyr::dot(ab, cp);
    const float d6 = cyskalyr::dot(ac, cp);
    if (d6 >= 0.0f && d5 <= d6) {
        w0 = 0.0f;
        w1 = 0.0f;
        w2 = 1.0f;
        return c;
    }

    const float vb = d5 * d2 - d1 * d6;
    if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) {
        const float w = d2 / (d2 - d6);
        w0 = 1.0f - w;
        w1 = 0.0f;
        w2 = w;
        return a + ac * w;
    }

    const float va = d3 * d6 - d5 * d4;
    if (va <= 0.0f && (d4 - d3) >= 0.0f && (d5 - d6) >= 0.0f) {
        const float w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
        w0 = 0.0f;
        w1 = 1.0f - w;
        w2 = w;
        return b + (c - b) * w;
    }

    const float denom = 1.0f / (va + vb + vc);
    w1 = vb * denom;
    w2 = vc * denom;
    w0 = 1.0f - w1 - w2;
    return a + ab * w1 + ac * w2;
}

Status TriangleBvh::build(std::span<const cyskalyr::Vec3> positions, std::span<const cysokl::u32> indices,
                          std::size_t expectedQueries) {
    triangles_.clear();
    nodes_.clear();
    positions_ = positions;
    indices_ = indices.first(indices.size() - indices.size() % 3u);
    for (cysokl::u32 v : indices_) {
        if (v >= positions.size()) return Status::CorruptData;
    }
    if (expectedQueries < kFewQueries) return Status::Ok;

    triangles_.reserve(indices_.size() / 3u);
    float largest = 0.0f;
    for (std::size_t i = 0; i < indices_.size(); i += 3u) {
        const Triangle t{positions[indices_[i]], positions[indices_[i + 1u]], positions[indices_[i + 2u]],
                         static_cast<cysokl::u32>(i / 3u)};
        if (!isFinite(t.a) || !isFinite(t.b) || !isFinite(t.c)) continue;  // never the closest one
        for (const cyskalyr::Vec3* p : {&t.a, &t.b, &t.c}) {
            largest = std::max({largest, std::abs(p->x), std::abs(p->y), std::abs(p->z)});
        }
        triangles_.push_back(t);
    }
    if (triangles_.empty()) return Status::Ok;

    // The boxes are a little larger than the triangles: rounding must never hide the closest one.
    padding_ = largest * 4.0e-6f;
    const cysokl::u32 count = static_cast<cysokl::u32>(triangles_.size());
    nodes_.reserve(count);  // enough: a leaf has 2 triangles or more
    split(0u, count);
    return Status::Ok;
}

void TriangleBvh::split(cysokl::u32 first, cysokl::u32 count) {
    const auto begin = triangles_.begin() + static_cast<std::ptrdiff_t>(first);
    const auto end = begin + static_cast<std::ptrdiff_t>(count);
    const auto centre = [](const Triangle& t) { return t.a + t.b + t.c; };

    Node node{begin->a, begin->a, first, count};
    cyskalyr::Vec3 low = centre(*begin), high = low;
    const auto grow = [](cyskalyr::Vec3& min, cyskalyr::Vec3& max, const cyskalyr::Vec3& p) {
        min = {std::min(min.x, p.x), std::min(min.y, p.y), std::min(min.z, p.z)};
        max = {std::max(max.x, p.x), std::max(max.y, p.y), std::max(max.z, p.z)};
    };
    for (auto t = begin; t != end; ++t) {
        for (const cyskalyr::Vec3* p : {&t->a, &t->b, &t->c}) grow(node.min, node.max, *p);
        grow(low, high, centre(*t));
    }
    const cyskalyr::Vec3 pad{padding_, padding_, padding_};
    node.min = node.min - pad;
    node.max = node.max + pad;
    const std::size_t at = nodes_.size();
    nodes_.push_back(node);
    if (count <= kLeafSize) return;

    // Two halves along the widest axis: the depth stays under 32 whatever the mesh.
    const cyskalyr::Vec3 size = high - low;
    const int axis = size.x >= size.y && size.x >= size.z ? 0 : size.y >= size.z ? 1 : 2;
    const cysokl::u32 half = count / 2u;
    std::nth_element(begin, begin + static_cast<std::ptrdiff_t>(half), end, [&](const Triangle& l, const Triangle& r) {
        const float cl = axisOf(centre(l), axis), cr = axisOf(centre(r), axis);
        return cl != cr ? cl < cr : l.index < r.index;
    });
    split(first, half);
    nodes_[at].first = static_cast<cysokl::u32>(nodes_.size());
    nodes_[at].count = 0u;
    split(first + half, count - half);
}

bool TriangleBvh::closest(const cyskalyr::Vec3& point, float maxDistanceSq, Hit& out) const noexcept {
    if (!isFinite(point)) return false;
    float best = maxDistanceSq;
    bool found = false;
    if (nodes_.empty()) {
        for (std::size_t i = 0; i < indices_.size(); i += 3u) {
            keepClosest(point, positions_[indices_[i]], positions_[indices_[i + 1u]], positions_[indices_[i + 2u]],
                        static_cast<cysokl::u32>(i / 3u), best, found, out);
        }
        return found;
    }

    // A box is left out only when it is clearly farther than the best triangle so far.
    const auto isFarther = [](float boxSq, float bestSq) { return boxSq * 0.9999f > bestSq; };
    struct Pending {
        cysokl::u32 node;
        float distanceSq;
    };
    std::array<Pending, 64> stack;
    std::size_t depth = 0u;
    stack[depth++] = {0u, boxDistanceSq(point, nodes_[0].min, nodes_[0].max)};

    while (depth > 0u) {
        const Pending next = stack[--depth];
        if (isFarther(next.distanceSq, best)) continue;
        const Node& node = nodes_[next.node];
        if (node.count == 0u) {
            const Pending near{next.node + 1u, boxDistanceSq(point, nodes_[next.node + 1u].min, nodes_[next.node + 1u].max)};
            const Pending far{node.first, boxDistanceSq(point, nodes_[node.first].min, nodes_[node.first].max)};
            const bool inOrder = near.distanceSq <= far.distanceSq;
            stack[depth++] = inOrder ? far : near;
            stack[depth++] = inOrder ? near : far;
            continue;
        }
        for (cysokl::u32 i = node.first; i < node.first + node.count; ++i) {
            const Triangle& t = triangles_[i];
            keepClosest(point, t.a, t.b, t.c, t.index, best, found, out);
        }
    }
    return found;
}

}  // namespace cydna
