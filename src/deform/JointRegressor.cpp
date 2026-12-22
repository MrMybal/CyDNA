// CyDNA — Joint Regressor and eye-orbit eyelid clearance enforcement.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#include "cydna/deform/JointRegressor.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace cydna {

namespace {

void computeEyeSphere(const CanonicalMesh& mesh, std::span<const cyskalyr::Vec3> positions, CanonicalPart eyePart,
                      cyskalyr::Vec3& outCenter, float& outRadius) noexcept {
    cyskalyr::DVec3 sum{0.0, 0.0, 0.0};
    cysokl::u32 count = 0u;
    for (cysokl::u32 v = 0; v < mesh.vertexCount(); ++v) {
        if (mesh.vertexParts[v] == eyePart) {
            sum.x += static_cast<double>(positions[v].x);
            sum.y += static_cast<double>(positions[v].y);
            sum.z += static_cast<double>(positions[v].z);
            ++count;
        }
    }
    if (count == 0u) {
        outCenter = cyskalyr::Vec3::zero();
        outRadius = 0.0f;
        return;
    }
    const double inv = 1.0 / static_cast<double>(count);
    outCenter = cyskalyr::Vec3{static_cast<float>(sum.x * inv), static_cast<float>(sum.y * inv),
                               static_cast<float>(sum.z * inv)};

    float maxR = 0.0f;
    for (cysokl::u32 v = 0; v < mesh.vertexCount(); ++v) {
        if (mesh.vertexParts[v] == eyePart) {
            const float d = cyskalyr::length(positions[v] - outCenter);
            if (d > maxR) maxR = d;
        }
    }
    outRadius = maxR;
}

float measureMinClearance(std::span<const cyskalyr::Vec3> positions, const EyeOrbitDesc& orbit,
                          const cyskalyr::Vec3& center, float radius) noexcept {
    float minClear = std::numeric_limits<float>::infinity();
    const auto checkList = [&](const std::vector<cysokl::u32>& verts) {
        for (cysokl::u32 v : verts) {
            const float c = cyskalyr::length(positions[v] - center) - radius;
            if (c < minClear) minClear = c;
        }
    };
    checkList(orbit.upperLidVertices);
    checkList(orbit.lowerLidVertices);
    return std::isfinite(minClear) ? minClear : 0.0f;
}

}  // namespace

Status evaluateJointRegressor(const ArchetypePack& pack, std::span<const cyskalyr::Vec3> morphedPositions,
                              EvaluatedRig& outRig) {
    if (morphedPositions.size() != pack.baseMesh.vertexCount()) {
        return Status::InvalidArgument;
    }
    const std::size_t jCount = pack.joints.size();
    std::vector<cyskalyr::Vec3> regPos(jCount, cyskalyr::Vec3::zero());
    std::vector<cysokl::u8> hasReg(jCount, 0u);

    for (const auto& row : pack.jointRegressor) {
        if (row.jointIndex >= jCount || row.vertices.size() != row.weights.size()) {
            return Status::CorruptData;
        }
        cyskalyr::DVec3 acc{static_cast<double>(row.offset.x), static_cast<double>(row.offset.y),
                            static_cast<double>(row.offset.z)};
        for (std::size_t k = 0; k < row.vertices.size(); ++k) {
            const cysokl::u32 v = row.vertices[k];
            if (v >= morphedPositions.size()) return Status::CorruptData;
            const double w = static_cast<double>(row.weights[k]);
            acc.x += static_cast<double>(morphedPositions[v].x) * w;
            acc.y += static_cast<double>(morphedPositions[v].y) * w;
            acc.z += static_cast<double>(morphedPositions[v].z) * w;
        }
        regPos[row.jointIndex] = cyskalyr::Vec3{static_cast<float>(acc.x), static_cast<float>(acc.y),
                                                static_cast<float>(acc.z)};
        hasReg[row.jointIndex] = 1u;
    }

    // Override eye joints with exact morphed eyeball sphere centers.
    outRig.eyeOrbits.clear();
    outRig.eyeOrbits.reserve(pack.eyeOrbits.size());
    for (const auto& orbit : pack.eyeOrbits) {
        EvaluatedEyeOrbit eval{};
        eval.eyeJointIndex = orbit.eyeJointIndex;
        computeEyeSphere(pack.baseMesh, morphedPositions, orbit.eyePart, eval.centerCm, eval.eyeballRadiusCm);
        eval.minEyelidClearanceCm = measureMinClearance(morphedPositions, orbit, eval.centerCm, eval.eyeballRadiusCm);
        if (orbit.eyeJointIndex < jCount && eval.eyeballRadiusCm > 0.0f) {
            regPos[orbit.eyeJointIndex] = eval.centerCm;
            hasReg[orbit.eyeJointIndex] = 1u;
        }
        outRig.eyeOrbits.push_back(eval);
    }

    outRig.localBindPose.resize(jCount);
    outRig.modelBindPose.resize(jCount);
    outRig.inverseBindMatrices.resize(jCount);

    for (std::size_t j = 0; j < jCount; ++j) {
        const cysokl::i32 p = pack.joints[j].parent;
        const cyskalyr::Quat localRot = cyskalyr::normalize(pack.joints[j].restLocalRotation);
        if (p < 0) {
            const cyskalyr::Vec3 worldPos = hasReg[j] ? regPos[j] : cyskalyr::Vec3::zero();
            outRig.localBindPose[j] = cyskalyr::Transform{worldPos, localRot, cyskalyr::Vec3::one()};
            outRig.modelBindPose[j] = outRig.localBindPose[j];
        } else {
            const cyskalyr::Transform& parentModel = outRig.modelBindPose[static_cast<std::size_t>(p)];
            const cyskalyr::Vec3 worldPos = hasReg[j] ? regPos[j] : parentModel.translation;
            const cyskalyr::Vec3 localTrans =
                cyskalyr::inverseRotate(parentModel.rotation, worldPos - parentModel.translation);
            const cyskalyr::Quat modelRot = cyskalyr::normalize(parentModel.rotation * localRot);
            outRig.localBindPose[j] = cyskalyr::Transform{localTrans, localRot, cyskalyr::Vec3::one()};
            outRig.modelBindPose[j] = cyskalyr::Transform{worldPos, modelRot, cyskalyr::Vec3::one()};
        }
        outRig.inverseBindMatrices[j] = affineInverseOrZero(outRig.modelBindPose[j].toMat3x4());
    }

    return Status::Ok;
}

Status enforceEyeClearance(const ArchetypePack& pack, std::span<cyskalyr::Vec3> morphedPositions,
                           std::vector<EvaluatedEyeOrbit>& outOrbits) noexcept {
    if (morphedPositions.size() != pack.baseMesh.vertexCount()) {
        return Status::InvalidArgument;
    }
    outOrbits.clear();
    outOrbits.reserve(pack.eyeOrbits.size());

    for (const auto& orbit : pack.eyeOrbits) {
        EvaluatedEyeOrbit eval{};
        eval.eyeJointIndex = orbit.eyeJointIndex;
        computeEyeSphere(pack.baseMesh, morphedPositions, orbit.eyePart, eval.centerCm, eval.eyeballRadiusCm);
        if (eval.eyeballRadiusCm <= 0.0f) {
            outOrbits.push_back(eval);
            continue;
        }
        const float minRadius = eval.eyeballRadiusCm + std::max(0.0f, orbit.minClearanceCm);
        const auto enforceList = [&](const std::vector<cysokl::u32>& verts) {
            for (cysokl::u32 v : verts) {
                const cyskalyr::Vec3 offset = morphedPositions[v] - eval.centerCm;
                const float dist = cyskalyr::length(offset);
                if (dist < minRadius) {
                    const cyskalyr::Vec3 dir = safeNormalize(offset, cyskalyr::Vec3::forward());
                    morphedPositions[v] = eval.centerCm + dir * minRadius;
                }
            }
        };
        enforceList(orbit.upperLidVertices);
        enforceList(orbit.lowerLidVertices);

        eval.minEyelidClearanceCm = measureMinClearance(morphedPositions, orbit, eval.centerCm, eval.eyeballRadiusCm);
        outOrbits.push_back(eval);
    }
    return Status::Ok;
}

}  // namespace cydna
