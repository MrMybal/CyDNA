// CyDNA — Joint Regressor: recomputes skeleton rest poses, InverseBind matrices, and eye clearance.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#pragma once

#include "cydna/core/Status.h"
#include "cydna/model/ArchetypePack.h"

#include <span>
#include <vector>

namespace cydna {

struct EvaluatedEyeOrbit {
    cysokl::u32 eyeJointIndex = 0u;
    cyskalyr::Vec3 centerCm = cyskalyr::Vec3::zero();  // centre of the globe, without the cornea
    float eyeballRadiusCm = 1.2f;                      // to the farthest vertex: the top of the cornea
    float minEyelidClearanceCm = 0.0f;  // >= 0 means zero penetration
};

struct EvaluatedRig {
    std::vector<cyskalyr::Transform> localBindPose;
    std::vector<cyskalyr::Transform> modelBindPose;
    std::vector<cyskalyr::Mat3x4> inverseBindMatrices;
    std::vector<EvaluatedEyeOrbit> eyeOrbits;
};

/// Recomputes every joint's local bind pose, model bind pose, and inverse bind matrix
/// directly from `morphedPositions` using `pack.jointRegressor`, and checks/fits eye orbits.
Status evaluateJointRegressor(const ArchetypePack& pack, std::span<const cyskalyr::Vec3> morphedPositions,
                              EvaluatedRig& outRig);

/// Ensures eyelid vertices maintain at least `orbit.minClearanceCm` outside the morphed eye sphere
/// (prevents eyelid-eyeball penetration on extreme stylized 2x eyes or deep sockets).
Status enforceEyeClearance(const ArchetypePack& pack, std::span<cyskalyr::Vec3> morphedPositions,
                           std::vector<EvaluatedEyeOrbit>& outOrbits) noexcept;

}  // namespace cydna
