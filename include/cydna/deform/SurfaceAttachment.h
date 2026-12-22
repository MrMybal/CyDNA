// CyDNA — Barycentric surface attachment (eyelashes, eyebrows, teeth, jewelry).
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#pragma once

#include "cydna/core/Status.h"
#include "cydna/model/ArchetypePack.h"

#include <span>

namespace cydna {

/// Computes the closest triangle & barycentric coordinates (u, v, normalOffsetCm) of `point`
/// on `mesh` to author a new BarycentricAnchor.
Status bindSurfaceAnchor(const CanonicalMesh& mesh, const cyskalyr::Vec3& point, BarycentricAnchor& outAnchor) noexcept;

/// Evaluates an anchor's exact position and tangent-space orientation on any morphed vertex array.
/// Zero allocation.
Status evaluateSurfaceAnchor(const CanonicalMesh& topology, std::span<const cyskalyr::Vec3> morphedPositions,
                             const BarycentricAnchor& anchor, cyskalyr::Transform& outTransform) noexcept;

}  // namespace cydna
