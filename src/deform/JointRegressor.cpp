// CyDNA — Joint Regressor and eye-orbit eyelid clearance enforcement.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#include "cydna/deform/JointRegressor.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <utility>

namespace cydna {

namespace {

/// Solves the symmetric system `m * x = b` by elimination with pivoting; the solution replaces `b`.
template <std::size_t N>
bool solveSmall(std::array<std::array<double, N>, N> m, std::array<double, N>& b) noexcept {
    double scale = 0.0;
    for (std::size_t i = 0; i < N; ++i) scale = std::max(scale, std::abs(m[i][i]));
    for (std::size_t c = 0; c < N; ++c) {
        std::size_t pivot = c;
        for (std::size_t r = c + 1u; r < N; ++r) {
            if (std::abs(m[r][c]) > std::abs(m[pivot][c])) pivot = r;
        }
        if (!(std::abs(m[pivot][c]) > 1.0e-10 * scale)) return false;
        std::swap(m[c], m[pivot]);
        std::swap(b[c], b[pivot]);
        for (std::size_t r = c + 1u; r < N; ++r) {
            const double f = m[r][c] / m[c][c];
            for (std::size_t k = c; k < N; ++k) m[r][k] -= f * m[c][k];
            b[r] -= f * b[c];
        }
    }
    for (std::size_t r = N; r-- > 0u;) {
        for (std::size_t k = r + 1u; k < N; ++k) b[r] -= m[r][k] * b[k];
        b[r] /= m[r][r];
    }
    return true;
}

double lengthOf(double x, double y, double z) noexcept { return std::sqrt(x * x + y * y + z * z); }

/// The vertices of one eye.
struct EyeVertices {
    const CanonicalMesh& mesh;
    CanonicalPart part;
    cysokl::u32 first = 0u, last = 0u, count = 0u;

    EyeVertices(const CanonicalMesh& m, CanonicalPart p) noexcept : mesh(m), part(p) {
        for (cysokl::u32 v = 0; v < m.vertexCount(); ++v) {
            if (m.vertexParts[v] != p) continue;
            if (count++ == 0u) first = v;
            last = v + 1u;
        }
    }
    template <class Visit>
    void each(const Visit& visit) const {
        for (cysokl::u32 v = first; v < last; ++v) {
            if (mesh.vertexParts[v] == part) visit(v);
        }
    }
    cyskalyr::DVec3 mean(std::span<const cyskalyr::Vec3> positions) const noexcept {
        double x = 0.0, y = 0.0, z = 0.0;
        each([&](cysokl::u32 v) {
            x += static_cast<double>(positions[v].x);
            y += static_cast<double>(positions[v].y);
            z += static_cast<double>(positions[v].z);
        });
        return cyskalyr::DVec3{x / count, y / count, z / count};
    }
};

/// Centre of the globe at rest, from `mean`: the sphere closest to the vertices. The cornea stands out of it,
/// so the vertices that are away from the sphere count less and less.
std::array<double, 3> fitGlobe(const EyeVertices& eye, const cyskalyr::DVec3& mean) noexcept {
    const CanonicalMesh& mesh = eye.mesh;
    const bool hasGroups = mesh.seamGroups.size() == mesh.vertexCount();
    const auto each = [&](const auto& visit) {
        eye.each([&](cysokl::u32 v) {
            if (hasGroups && mesh.seamGroups[v] != v) return;  // a copy along the UV seam
            const cyskalyr::DVec3 p(mesh.positions[v]);
            visit(std::array<double, 3>{p.x - mean.x, p.y - mean.y, p.z - mean.z});
        });
    };

    std::array<double, 3> centre{};
    double radius = 0.0, tolerance = 0.0;
    const auto offSphere = [&](const std::array<double, 3>& p) {
        return lengthOf(p[0] - centre[0], p[1] - centre[1], p[2] - centre[2]) - radius;
    };
    for (int pass = 0; pass < 8; ++pass) {
        // |p|^2 = 2 c.p + k: linear in the centre c and in k = r^2 - |c|^2.
        std::array<std::array<double, 4>, 4> m{};
        std::array<double, 4> x{};
        each([&](const std::array<double, 3>& p) {
            const double e = pass > 0 ? offSphere(p) / tolerance : 0.0;
            const double weight = 1.0 / ((1.0 + e * e) * (1.0 + e * e));
            const double row[4] = {2.0 * p[0], 2.0 * p[1], 2.0 * p[2], 1.0};
            for (std::size_t i = 0; i < 4u; ++i) {
                for (std::size_t j = 0; j < 4u; ++j) m[i][j] += weight * row[i] * row[j];
                x[i] += weight * row[i] * (p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
            }
        });
        if (!solveSmall(m, x)) break;  // not a globe: keep the last centre, or the mean
        centre = {x[0], x[1], x[2]};
        radius = std::sqrt(std::max(0.0, x[3] + x[0] * x[0] + x[1] * x[1] + x[2] * x[2]));
        if (pass == 0) {
            double squares = 0.0;
            each([&](const std::array<double, 3>& p) { squares += offSphere(p) * offSphere(p); });
            tolerance = 1.5 * std::sqrt(squares / eye.count);
        } else {
            tolerance /= 2.5;
        }
        tolerance = std::max(tolerance, 2.0e-3 * radius);
        if (!(tolerance > 0.0)) break;
    }
    return centre;
}

/// The centre is found on the eye at rest, then carried by its vertices: it stays exact when a morph moves,
/// scales or stretches the eye. The radius is that of the farthest vertex, so that the lids clear the cornea.
void computeEyeSphere(const CanonicalMesh& mesh, std::span<const cyskalyr::Vec3> positions, CanonicalPart eyePart,
                      cyskalyr::Vec3& outCenter, float& outRadius) noexcept {
    outCenter = cyskalyr::Vec3::zero();
    outRadius = 0.0f;
    const EyeVertices eye(mesh, eyePart);
    if (eye.count == 0u) return;

    // centre = mean + sum(weight(v) * position(v)), with weights that sum to 0 and give the centre at rest.
    const cyskalyr::DVec3 restMean = eye.mean(mesh.positions);
    std::array<double, 3> slope = fitGlobe(eye, restMean);
    std::array<std::array<double, 3>, 3> spread{};
    const auto fromMean = [&](cysokl::u32 v) {
        const cyskalyr::DVec3 p(mesh.positions[v]);
        return std::array<double, 3>{p.x - restMean.x, p.y - restMean.y, p.z - restMean.z};
    };
    eye.each([&](cysokl::u32 v) {
        const std::array<double, 3> p = fromMean(v);
        for (std::size_t i = 0; i < 3u; ++i) {
            for (std::size_t j = 0; j < 3u; ++j) spread[i][j] += p[i] * p[j];
        }
    });
    if (!solveSmall(spread, slope)) slope = {};

    const cyskalyr::DVec3 mean = eye.mean(positions);
    double x = mean.x, y = mean.y, z = mean.z;
    eye.each([&](cysokl::u32 v) {
        const std::array<double, 3> p = fromMean(v);
        const double weight = p[0] * slope[0] + p[1] * slope[1] + p[2] * slope[2];
        x += weight * static_cast<double>(positions[v].x);
        y += weight * static_cast<double>(positions[v].y);
        z += weight * static_cast<double>(positions[v].z);
    });
    outCenter = cyskalyr::Vec3{static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)};
    eye.each([&](cysokl::u32 v) { outRadius = std::max(outRadius, cyskalyr::length(positions[v] - outCenter)); });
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

    // The eye joints are at the centre of the morphed eyes, whatever the regressor says.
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
