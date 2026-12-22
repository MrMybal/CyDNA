// CyDNA — Unified multi-part canonical topology (4 UV tiles: Head, Body, Eyes, Mouth).
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#pragma once

#include "cydna/core/Hash.h"
#include "cydna/core/Status.h"
#include "cydna/core/Types.h"

#include <span>
#include <string>
#include <vector>

namespace cydna {

enum class CanonicalPart : cysokl::u8 {
    Head = 0,
    Body = 1,
    EyeLeft = 2,
    EyeRight = 3,
    Mouth = 4,
    Eyelashes = 5,
    Eyebrows = 6,
};

enum class CanonicalUvTile : cysokl::u8 {
    Tile1001_Head = 0,
    Tile1002_Body = 1,
    Tile1003_Eyes = 2,
    Tile1004_Mouth = 3,
};

struct CanonicalMesh {
    cysokl::u32 topologyVersion = 1u;
    std::string topologyName;
    std::vector<cyskalyr::Vec3> positions;  // cm, +X forward, +Y right, +Z up
    std::vector<cyskalyr::Vec3> normals;
    std::vector<cyskalyr::Vec2> uvs;
    std::vector<cysokl::u32> indices;  // triangle list (3 * triangleCount)
    std::vector<CanonicalPart> vertexParts;
    std::vector<CanonicalUvTile> vertexTiles;
    /// For each vertex, the first vertex of the same smooth surface at the same place (itself when it is
    /// alone): the copies that a UV seam makes share one normal. Derived data, not stored in files; see
    /// buildSeamGroups().
    std::vector<cysokl::u32> seamGroups;

    cysokl::u32 vertexCount() const noexcept { return static_cast<cysokl::u32>(positions.size()); }
    cysokl::u32 triangleCount() const noexcept { return static_cast<cysokl::u32>(indices.size() / 3u); }

    /// Validates array lengths, triangle bounds, finite coordinates, parts and tiles.
    Status validate() const noexcept;
    /// Deterministic structural hash of topology (vertex count, triangle connectivity, parts, tiles).
    cysokl::u64 topologyHash() const noexcept;
};

/// Vertices closer than this are at the same place (cm).
inline constexpr float kSeamDistanceCm = 1.0e-4f;
/// Copies whose own normals differ by more than this are a hard edge or two faces of a sheet, not a seam.
inline constexpr float kSeamAngleDegrees = 30.0f;

/// Computes `mesh.seamGroups` from the positions and the normals of the mesh. Loading a pack does it; do it
/// after building or editing a mesh by hand.
Status buildSeamGroups(CanonicalMesh& mesh, float maxAngleDegrees = kSeamAngleDegrees);

/// Recomputes smooth area-weighted normals of a deformed `mesh`, continuous across its UV seams.
/// Zero allocation when `mesh.seamGroups` is filled; the groups are computed for this call otherwise.
Status recomputeVertexNormals(const CanonicalMesh& mesh, std::span<const cyskalyr::Vec3> positions,
                              std::span<cyskalyr::Vec3> outNormals);

/// Recomputes smooth area-weighted vertex normals for `positions` using `indices` alone: two vertices at the
/// same place get two normals, which shows as a line of light along a UV seam. Prefer the function above
/// for a CanonicalMesh. Zero allocation.
Status recomputeVertexNormals(std::span<const cyskalyr::Vec3> positions, std::span<const cysokl::u32> indices,
                              std::span<cyskalyr::Vec3> outNormals) noexcept;

/// Builds a deterministic, self-contained humanoid calibration topology (head, torso/limbs,
/// left/right eyes + eyelid rings, mouth) used for Milestone 1 validation and unit tests.
CanonicalMesh buildCalibrationTopology();

}  // namespace cydna
