// CyDNA — RBF garment/groom transfer & barycentric 8-influence skin weight transfer.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#pragma once

#include "cydna/core/Status.h"
#include "cydna/model/ArchetypePack.h"

#include <span>
#include <vector>

namespace cydna {

struct RbfFitOptions {
    cysokl::u32 maxControlPoints = 128u;
    double regularization = 1.0e-3;  // Tikhonov stabilization for near-collinear control points
};

struct PushOutsideOptions {
    float marginCm = 0.15f;     // minimum clearance outside target body surface
    float maxSearchCm = 12.0f;  // ignore distant triangles
};

/// Thin-Plate Spline (r^3 in 3D + affine polynomial) RBF deformer mapping a neutral body
/// to a morphed body so garments, hairstyles, and accessories adapt smoothly.
class RbfDeformer {
public:
    /// Fits the RBF weights from matched source and target control points (same length >= 4).
    Status fit(std::span<const cyskalyr::Vec3> sourceControls, std::span<const cyskalyr::Vec3> targetControls,
               double regularization = 1.0e-3);

    /// Convenience helper: deterministically samples up to `options.maxControlPoints` vertices
    /// from `basePositions` and `targetPositions` (same canonical topology) and fits the RBF.
    Status fitFromTopology(std::span<const cyskalyr::Vec3> basePositions,
                           std::span<const cyskalyr::Vec3> targetPositions, const RbfFitOptions& options = {});

    /// Evaluates the smooth deformation at one point (zero allocation).
    cyskalyr::Vec3 evaluate(const cyskalyr::Vec3& point) const noexcept;

    /// Deforms an array of points in place or into `outPositions` (zero allocation).
    Status deform(std::span<const cyskalyr::Vec3> inPositions, std::span<cyskalyr::Vec3> outPositions) const noexcept;

    bool valid() const noexcept { return !centers_.empty(); }
    cysokl::u32 controlCount() const noexcept { return static_cast<cysokl::u32>(centers_.size()); }

private:
    std::vector<cyskalyr::DVec3> centers_;
    std::vector<cyskalyr::DVec3> weights_;  // size == centers_.size()
    cyskalyr::DVec3 polyC0_{};              // constant term
    cyskalyr::DVec3 polyCx_{};              // linear x
    cyskalyr::DVec3 polyCy_{};              // linear y
    cyskalyr::DVec3 polyCz_{};              // linear z
};

/// Pushes any garment vertices that penetrated inside `bodyMesh` back outside along the closest
/// surface normal plus `options.marginCm`. Give all the vertices in one call: the search structure is
/// built once per call (about 0.1 s for a body of 400 000 triangles).
Status pushOutsideSurface(const CanonicalMesh& bodyTopology, std::span<const cyskalyr::Vec3> bodyPositions,
                          std::span<const cyskalyr::Vec3> bodyNormals, std::span<cyskalyr::Vec3> assetPositions,
                          const PushOutsideOptions& options = {}) noexcept;

/// Transfers up to 8 bone influences from `bodyTopology` to `assetPositions` by closest-triangle
/// barycentric interpolation, renormalizing every vertex's weights strictly to 1.0.
Status transferSkinWeightsBarycentric(const CanonicalMesh& bodyTopology,
                                      std::span<const cyskalyr::Vec3> bodyPositions,
                                      std::span<const SkinInfluence8> bodySkin,
                                      std::span<const cyskalyr::Vec3> assetPositions,
                                      std::vector<SkinInfluence8>& outAssetSkin);

}  // namespace cydna
