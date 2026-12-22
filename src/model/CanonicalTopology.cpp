// CyDNA — Canonical topology validation, normal recomputation, and calibration humanoid mesh.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#include "cydna/model/CanonicalTopology.h"

#include <cmath>
#include <cstring>

namespace cydna {

namespace {

bool isFiniteVec3(const cyskalyr::Vec3& v) noexcept {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

bool isFiniteVec2(const cyskalyr::Vec2& v) noexcept {
    return std::isfinite(v.x) && std::isfinite(v.y);
}

void appendSphere(CanonicalMesh& mesh, const cyskalyr::Vec3& center, const cyskalyr::Vec3& radii,
                  cysokl::u32 stacks, cysokl::u32 slices, CanonicalPart part, CanonicalUvTile tile) {
    const cysokl::u32 baseVertex = mesh.vertexCount();
    for (cysokl::u32 i = 0; i <= stacks; ++i) {
        const float v = static_cast<float>(i) / static_cast<float>(stacks);
        const float phi = v * kPi;
        const float sinPhi = std::sin(phi);
        const float cosPhi = std::cos(phi);
        for (cysokl::u32 j = 0; j <= slices; ++j) {
            const float u = static_cast<float>(j) / static_cast<float>(slices);
            const float theta = u * 2.0f * kPi;
            const cyskalyr::Vec3 dir{sinPhi * std::cos(theta), sinPhi * std::sin(theta), cosPhi};
            const cyskalyr::Vec3 pos{center.x + dir.x * radii.x, center.y + dir.y * radii.y,
                                     center.z + dir.z * radii.z};
            mesh.positions.push_back(pos);
            mesh.normals.push_back(safeNormalize(dir));
            mesh.uvs.push_back(cyskalyr::Vec2{u, v});
            mesh.vertexParts.push_back(part);
            mesh.vertexTiles.push_back(tile);
        }
    }
    const cysokl::u32 ring = slices + 1u;
    for (cysokl::u32 i = 0; i < stacks; ++i) {
        for (cysokl::u32 j = 0; j < slices; ++j) {
            const cysokl::u32 a = baseVertex + i * ring + j;
            const cysokl::u32 b = a + ring;
            const cysokl::u32 c = b + 1u;
            const cysokl::u32 d = a + 1u;
            mesh.indices.push_back(a);
            mesh.indices.push_back(b);
            mesh.indices.push_back(d);
            mesh.indices.push_back(d);
            mesh.indices.push_back(b);
            mesh.indices.push_back(c);
        }
    }
}

void appendCylinder(CanonicalMesh& mesh, const cyskalyr::Vec3& bottomCenter, float height, float rx, float ry,
                    cysokl::u32 rings, cysokl::u32 slices, CanonicalPart part, CanonicalUvTile tile) {
    const cysokl::u32 baseVertex = mesh.vertexCount();
    for (cysokl::u32 i = 0; i <= rings; ++i) {
        const float v = static_cast<float>(i) / static_cast<float>(rings);
        const float z = bottomCenter.z + v * height;
        for (cysokl::u32 j = 0; j <= slices; ++j) {
            const float u = static_cast<float>(j) / static_cast<float>(slices);
            const float theta = u * 2.0f * kPi;
            const float cx = std::cos(theta);
            const float sy = std::sin(theta);
            mesh.positions.push_back(cyskalyr::Vec3{bottomCenter.x + cx * rx, bottomCenter.y + sy * ry, z});
            mesh.normals.push_back(safeNormalize(cyskalyr::Vec3{cx, sy, 0.0f}));
            mesh.uvs.push_back(cyskalyr::Vec2{u, v});
            mesh.vertexParts.push_back(part);
            mesh.vertexTiles.push_back(tile);
        }
    }
    const cysokl::u32 stride = slices + 1u;
    for (cysokl::u32 i = 0; i < rings; ++i) {
        for (cysokl::u32 j = 0; j < slices; ++j) {
            const cysokl::u32 a = baseVertex + i * stride + j;
            const cysokl::u32 b = a + stride;
            const cysokl::u32 c = b + 1u;
            const cysokl::u32 d = a + 1u;
            mesh.indices.push_back(a);
            mesh.indices.push_back(d);
            mesh.indices.push_back(b);
            mesh.indices.push_back(d);
            mesh.indices.push_back(c);
            mesh.indices.push_back(b);
        }
    }
}

}  // namespace

Status CanonicalMesh::validate() const noexcept {
    const std::size_t n = positions.size();
    if (n == 0u || normals.size() != n || uvs.size() != n || vertexParts.size() != n || vertexTiles.size() != n) {
        return Status::InvalidArgument;
    }
    if (indices.empty() || (indices.size() % 3u) != 0u) {
        return Status::InvalidArgument;
    }
    for (std::size_t i = 0; i < n; ++i) {
        if (!isFiniteVec3(positions[i]) || !isFiniteVec3(normals[i]) || !isFiniteVec2(uvs[i])) {
            return Status::CorruptData;
        }
    }
    for (cysokl::u32 idx : indices) {
        if (idx >= n) {
            return Status::CorruptData;
        }
    }
    return Status::Ok;
}

cysokl::u64 CanonicalMesh::topologyHash() const noexcept {
    cysokl::u64 h = kFnv1aOffset64;
    const auto mixU32 = [&](cysokl::u32 v) {
        cysokl::u8 bytes[4];
        std::memcpy(bytes, &v, 4);
        h = hashBytes64(bytes, h);
    };
    mixU32(topologyVersion);
    mixU32(vertexCount());
    mixU32(triangleCount());
    for (cysokl::u32 idx : indices) {
        mixU32(idx);
    }
    for (CanonicalPart p : vertexParts) {
        const cysokl::u8 b = static_cast<cysokl::u8>(p);
        h = hashBytes64(std::span<const cysokl::u8>(&b, 1), h);
    }
    for (CanonicalUvTile t : vertexTiles) {
        const cysokl::u8 b = static_cast<cysokl::u8>(t);
        h = hashBytes64(std::span<const cysokl::u8>(&b, 1), h);
    }
    return h;
}

Status recomputeVertexNormals(std::span<const cyskalyr::Vec3> positions, std::span<const cysokl::u32> indices,
                              std::span<cyskalyr::Vec3> outNormals) noexcept {
    if (positions.empty() || outNormals.size() != positions.size() || (indices.size() % 3u) != 0u) {
        return Status::InvalidArgument;
    }
    for (auto& n : outNormals) {
        n = cyskalyr::Vec3::zero();
    }
    for (std::size_t i = 0; i < indices.size(); i += 3u) {
        const cysokl::u32 i0 = indices[i];
        const cysokl::u32 i1 = indices[i + 1u];
        const cysokl::u32 i2 = indices[i + 2u];
        if (i0 >= positions.size() || i1 >= positions.size() || i2 >= positions.size()) {
            return Status::CorruptData;
        }
        const cyskalyr::Vec3 e1 = positions[i1] - positions[i0];
        const cyskalyr::Vec3 e2 = positions[i2] - positions[i0];
        const cyskalyr::Vec3 fn = cyskalyr::cross(e1, e2);
        outNormals[i0] += fn;
        outNormals[i1] += fn;
        outNormals[i2] += fn;
    }
    for (auto& n : outNormals) {
        n = safeNormalize(n);
    }
    return Status::Ok;
}

CanonicalMesh buildCalibrationTopology() {
    CanonicalMesh mesh;
    mesh.topologyVersion = 1u;
    mesh.topologyName = "cydna_calibration_humanoid_v1";

    // Body: torso (Z: 90..146 cm), left leg (Y = -10 cm, Z: 0..90 cm), right leg (Y = +10 cm, Z: 0..90 cm),
    // left arm (Y = -22 cm, Z: 85..140 cm), right arm (Y = +22 cm, Z: 85..140 cm).
    appendCylinder(mesh, cyskalyr::Vec3{0.0f, 0.0f, 90.0f}, 56.0f, 12.0f, 18.0f, 8u, 16u, CanonicalPart::Body,
                   CanonicalUvTile::Tile1002_Body);
    appendCylinder(mesh, cyskalyr::Vec3{0.0f, -10.0f, 0.0f}, 90.0f, 7.0f, 7.0f, 6u, 10u, CanonicalPart::Body,
                   CanonicalUvTile::Tile1002_Body);
    appendCylinder(mesh, cyskalyr::Vec3{0.0f, 10.0f, 0.0f}, 90.0f, 7.0f, 7.0f, 6u, 10u, CanonicalPart::Body,
                   CanonicalUvTile::Tile1002_Body);
    appendCylinder(mesh, cyskalyr::Vec3{0.0f, -23.0f, 82.0f}, 58.0f, 4.5f, 4.5f, 5u, 10u, CanonicalPart::Body,
                   CanonicalUvTile::Tile1002_Body);
    appendCylinder(mesh, cyskalyr::Vec3{0.0f, 23.0f, 82.0f}, 58.0f, 4.5f, 4.5f, 5u, 10u, CanonicalPart::Body,
                   CanonicalUvTile::Tile1002_Body);

    // Head: centered at (0, 0, 160 cm), radii (9.5, 8.0, 11.5 cm).
    appendSphere(mesh, cyskalyr::Vec3{0.0f, 0.0f, 160.0f}, cyskalyr::Vec3{9.5f, 8.0f, 11.5f}, 12u, 20u,
                 CanonicalPart::Head, CanonicalUvTile::Tile1001_Head);

    // Eyelid shells around left & right eyes (part of Head, positioned strictly outside eyeballs).
    // Left eye center: (8.8, -3.2, 161.0), eyeball radius 1.2 cm, eyelid dome radius 1.48 cm.
    appendSphere(mesh, cyskalyr::Vec3{8.8f, -3.2f, 161.0f}, cyskalyr::Vec3{1.48f, 1.48f, 1.48f}, 4u, 8u,
                 CanonicalPart::Head, CanonicalUvTile::Tile1001_Head);
    appendSphere(mesh, cyskalyr::Vec3{8.8f, 3.2f, 161.0f}, cyskalyr::Vec3{1.48f, 1.48f, 1.48f}, 4u, 8u,
                 CanonicalPart::Head, CanonicalUvTile::Tile1001_Head);

    // Eyeballs (EyeLeft & EyeRight)
    appendSphere(mesh, cyskalyr::Vec3{8.8f, -3.2f, 161.0f}, cyskalyr::Vec3{1.2f, 1.2f, 1.2f}, 6u, 12u,
                 CanonicalPart::EyeLeft, CanonicalUvTile::Tile1003_Eyes);
    appendSphere(mesh, cyskalyr::Vec3{8.8f, 3.2f, 161.0f}, cyskalyr::Vec3{1.2f, 1.2f, 1.2f}, 6u, 12u,
                 CanonicalPart::EyeRight, CanonicalUvTile::Tile1003_Eyes);

    // Mouth / dental arch
    appendSphere(mesh, cyskalyr::Vec3{7.2f, 0.0f, 154.0f}, cyskalyr::Vec3{2.2f, 3.2f, 1.1f}, 4u, 8u,
                 CanonicalPart::Mouth, CanonicalUvTile::Tile1004_Mouth);

    (void)recomputeVertexNormals(mesh.positions, mesh.indices, mesh.normals);
    return mesh;
}

}  // namespace cydna
