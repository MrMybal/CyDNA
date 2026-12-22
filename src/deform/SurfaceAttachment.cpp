// CyDNA — Barycentric triangle binding and surface attachment evaluation.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#include "cydna/deform/SurfaceAttachment.h"

#include <cmath>
#include <limits>

namespace cydna {

namespace {

cyskalyr::Vec3 closestPointOnTri(const cyskalyr::Vec3& p, const cyskalyr::Vec3& a, const cyskalyr::Vec3& b,
                                 const cyskalyr::Vec3& c, float& outU, float& outV) noexcept {
    const cyskalyr::Vec3 ab = b - a;
    const cyskalyr::Vec3 ac = c - a;
    const cyskalyr::Vec3 ap = p - a;
    const float d1 = cyskalyr::dot(ab, ap);
    const float d2 = cyskalyr::dot(ac, ap);
    if (d1 <= 0.0f && d2 <= 0.0f) {
        outU = 0.0f;
        outV = 0.0f;
        return a;
    }
    const cyskalyr::Vec3 bp = p - b;
    const float d3 = cyskalyr::dot(ab, bp);
    const float d4 = cyskalyr::dot(ac, bp);
    if (d3 >= 0.0f && d4 <= d3) {
        outU = 1.0f;
        outV = 0.0f;
        return b;
    }
    const float vc = d1 * d4 - d3 * d2;
    if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) {
        outU = d1 / (d1 - d3);
        outV = 0.0f;
        return a + ab * outU;
    }
    const cyskalyr::Vec3 cp = p - c;
    const float d5 = cyskalyr::dot(ab, cp);
    const float d6 = cyskalyr::dot(ac, cp);
    if (d6 >= 0.0f && d5 <= d6) {
        outU = 0.0f;
        outV = 1.0f;
        return c;
    }
    const float vb = d5 * d2 - d1 * d6;
    if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) {
        outU = 0.0f;
        outV = d2 / (d2 - d6);
        return a + ac * outV;
    }
    const float va = d3 * d6 - d5 * d4;
    if (va <= 0.0f && (d4 - d3) >= 0.0f && (d5 - d6) >= 0.0f) {
        const float w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
        outU = 1.0f - w;
        outV = w;
        return b + (c - b) * w;
    }
    const float denom = 1.0f / (va + vb + vc);
    outU = vb * denom;
    outV = vc * denom;
    return a + ab * outU + ac * outV;
}

/// Converts an orthonormal basis (columns: X=tangent, Y=bitangent, Z=normal) into a unit Quat.
cyskalyr::Quat quatFromOrthonormalBasis(const cyskalyr::Vec3& xAxis, const cyskalyr::Vec3& yAxis,
                                        const cyskalyr::Vec3& zAxis) noexcept {
    // Matches cyskalyr::Mat3::fromQuat column convention.
    const float m00 = xAxis.x, m01 = yAxis.x, m02 = zAxis.x;
    const float m10 = xAxis.y, m11 = yAxis.y, m12 = zAxis.y;
    const float m20 = xAxis.z, m21 = yAxis.z, m22 = zAxis.z;
    const float trace = m00 + m11 + m22;
    cyskalyr::Quat q{};
    if (trace > 0.0f) {
        const float s = std::sqrt(trace + 1.0f) * 2.0f;
        q.w = 0.25f * s;
        q.x = (m21 - m12) / s;
        q.y = (m02 - m20) / s;
        q.z = (m10 - m01) / s;
    } else if (m00 > m11 && m00 > m22) {
        const float s = std::sqrt(1.0f + m00 - m11 - m22) * 2.0f;
        q.w = (m21 - m12) / s;
        q.x = 0.25f * s;
        q.y = (m01 + m10) / s;
        q.z = (m02 + m20) / s;
    } else if (m11 > m22) {
        const float s = std::sqrt(1.0f + m11 - m00 - m22) * 2.0f;
        q.w = (m02 - m20) / s;
        q.x = (m01 + m10) / s;
        q.y = 0.25f * s;
        q.z = (m12 + m21) / s;
    } else {
        const float s = std::sqrt(1.0f + m22 - m00 - m11) * 2.0f;
        q.w = (m10 - m01) / s;
        q.x = (m02 + m20) / s;
        q.y = (m12 + m21) / s;
        q.z = 0.25f * s;
    }
    return cyskalyr::normalize(q);
}

}  // namespace

Status bindSurfaceAnchor(const CanonicalMesh& mesh, const cyskalyr::Vec3& point,
                         BarycentricAnchor& outAnchor) noexcept {
    if (mesh.triangleCount() == 0u) {
        return Status::InvalidArgument;
    }
    float bestDistSq = std::numeric_limits<float>::infinity();
    cysokl::u32 bestTri = 0u;
    float bestU = 0.0f, bestV = 0.0f;
    cyskalyr::Vec3 bestClosest{};

    const std::size_t triCount = mesh.triangleCount();
    for (std::size_t t = 0; t < triCount; ++t) {
        const cysokl::u32 i0 = mesh.indices[t * 3u + 0u];
        const cysokl::u32 i1 = mesh.indices[t * 3u + 1u];
        const cysokl::u32 i2 = mesh.indices[t * 3u + 2u];
        float u = 0.0f, v = 0.0f;
        const cyskalyr::Vec3 q = closestPointOnTri(point, mesh.positions[i0], mesh.positions[i1], mesh.positions[i2], u, v);
        const cyskalyr::Vec3 d = point - q;
        const float d2 = cyskalyr::dot(d, d);
        if (d2 < bestDistSq) {
            bestDistSq = d2;
            bestTri = static_cast<cysokl::u32>(t);
            bestU = u;
            bestV = v;
            bestClosest = q;
        }
    }

    const cysokl::u32 i0 = mesh.indices[bestTri * 3u + 0u];
    const cysokl::u32 i1 = mesh.indices[bestTri * 3u + 1u];
    const cysokl::u32 i2 = mesh.indices[bestTri * 3u + 2u];
    const cyskalyr::Vec3 fn = safeNormalize(
        cyskalyr::cross(mesh.positions[i1] - mesh.positions[i0], mesh.positions[i2] - mesh.positions[i0]));

    outAnchor.triangleIndex = bestTri;
    outAnchor.u = bestU;
    outAnchor.v = bestV;
    outAnchor.normalOffsetCm = cyskalyr::dot(point - bestClosest, fn);
    return Status::Ok;
}

Status evaluateSurfaceAnchor(const CanonicalMesh& topology, std::span<const cyskalyr::Vec3> morphedPositions,
                             const BarycentricAnchor& anchor, cyskalyr::Transform& outTransform) noexcept {
    if (morphedPositions.size() != topology.vertexCount() || anchor.triangleIndex >= topology.triangleCount()) {
        return Status::InvalidArgument;
    }
    const cysokl::u32 i0 = topology.indices[anchor.triangleIndex * 3u + 0u];
    const cysokl::u32 i1 = topology.indices[anchor.triangleIndex * 3u + 1u];
    const cysokl::u32 i2 = topology.indices[anchor.triangleIndex * 3u + 2u];
    const cyskalyr::Vec3& p0 = morphedPositions[i0];
    const cyskalyr::Vec3& p1 = morphedPositions[i1];
    const cyskalyr::Vec3& p2 = morphedPositions[i2];

    const float w0 = 1.0f - anchor.u - anchor.v;
    const cyskalyr::Vec3 e1 = p1 - p0;
    const cyskalyr::Vec3 e2 = p2 - p0;
    const cyskalyr::Vec3 zAxis = safeNormalize(cyskalyr::cross(e1, e2));
    const cyskalyr::Vec3 xAxis = safeNormalize(e1 - zAxis * cyskalyr::dot(e1, zAxis), cyskalyr::Vec3::forward());
    const cyskalyr::Vec3 yAxis = safeNormalize(cyskalyr::cross(zAxis, xAxis), cyskalyr::Vec3::right());

    const cyskalyr::Vec3 surfacePoint = p0 * w0 + p1 * anchor.u + p2 * anchor.v;
    outTransform.translation = surfacePoint + zAxis * anchor.normalOffsetCm;
    outTransform.rotation = quatFromOrthonormalBasis(xAxis, yAxis, zAxis);
    outTransform.scale = cyskalyr::Vec3::one();
    return Status::Ok;
}

}  // namespace cydna
