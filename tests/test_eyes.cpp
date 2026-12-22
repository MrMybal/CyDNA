// CyDNA — The centre and the radius of the eyes: they turn around the middle of the globe, and the lids stay
// at the distance that the pack asks.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#include "cydna/CyDNA.h"

#include "support/Check.h"

#include <cmath>
#include <cstdio>
#include <vector>

using namespace cydna;
using cyskalyr::Vec3;

namespace {

/// Gives the eyes of the pack a cornea: the front bulges, as on a real eye.
void addCorneas(ArchetypePack& pack, const Vec3& left, const Vec3& right, float radius) {
    for (cysokl::u32 v = 0; v < pack.baseMesh.vertexCount(); ++v) {
        const CanonicalPart part = pack.baseMesh.vertexParts[v];
        if (part != CanonicalPart::EyeLeft && part != CanonicalPart::EyeRight) continue;
        const Vec3& centre = part == CanonicalPart::EyeLeft ? left : right;
        const Vec3 d = safeNormalize(pack.baseMesh.positions[v] - centre);
        const float bulge = d.x > 0.86f ? 0.06f * (d.x - 0.86f) / 0.14f : 0.0f;
        pack.baseMesh.positions[v] = centre + d * (radius + bulge);
    }
}

void checkEyes(const ArchetypePack& pack, const std::vector<Vec3>& positions, const Vec3& left, const Vec3& right,
               float radius, const char* what) {
    EvaluatedRig rig;
    CHECK(succeeded(evaluateJointRegressor(pack, positions, rig)));
    std::vector<Vec3> withLids = positions;
    std::vector<EvaluatedEyeOrbit> orbits;
    CHECK(succeeded(enforceEyeClearance(pack, withLids, orbits)));
    for (std::size_t e = 0; e < 2u; ++e) {
        const Vec3& want = e == 0u ? left : right;
        for (const EvaluatedEyeOrbit& eye : {rig.eyeOrbits[e], orbits[e]}) {
            const float off = cyskalyr::length(eye.centerCm - want);
            CHECK_MSG(off < 1.0e-3f, "%s, eye %zu: the centre is off by %.4f cm (%.3f %.3f %.3f)", what, e, off,
                      eye.centerCm.x, eye.centerCm.y, eye.centerCm.z);
            CHECK_MSG(std::abs(eye.eyeballRadiusCm - radius) < 1.0e-3f, "%s, eye %zu: radius %.4f, expected %.4f", what, e,
                      eye.eyeballRadiusCm, radius);
        }
        const std::size_t joint = pack.eyeOrbits[e].eyeJointIndex;
        CHECK(cyskalyr::length(rig.modelBindPose[joint].translation - want) < 1.0e-3f);
    }
}

}  // namespace

int main() {
    const Vec3 left{8.8f, -3.2f, 161.0f}, right{8.8f, 3.2f, 161.0f};
    const ArchetypePack round = buildCalibrationArchetypePack();
    checkEyes(round, round.baseMesh.positions, left, right, 1.2f, "round eye");

    ArchetypePack bulging = round;
    addCorneas(bulging, left, right, 1.2f);
    checkEyes(bulging, bulging.baseMesh.positions, left, right, 1.26f, "with a cornea");

    // Larger, moved, or stretched by a style: the centre follows.
    const auto deform = [&](const Vec3& scale, const Vec3& shift) {
        std::vector<Vec3> out = bulging.baseMesh.positions;
        for (std::size_t v = 0; v < out.size(); ++v) {
            const CanonicalPart part = bulging.baseMesh.vertexParts[v];
            if (part != CanonicalPart::EyeLeft && part != CanonicalPart::EyeRight) continue;
            const Vec3& centre = part == CanonicalPart::EyeLeft ? left : right;
            const Vec3 d = out[v] - centre;
            out[v] = centre + shift + Vec3{d.x * scale.x, d.y * scale.y, d.z * scale.z};
        }
        return out;
    };
    const Vec3 shift{1.8f, 0.4f, 0.5f};
    checkEyes(bulging, deform({1.65f, 1.65f, 1.65f}, shift), left + shift, right + shift, 1.26f * 1.65f, "stylized eye");
    checkEyes(bulging, deform({1.0f, 1.2f, 1.05f}, shift), left + shift, right + shift, 1.2f * 1.2f, "stretched eye");

    std::printf("cydna_test_eyes: OK\n");
    return 0;
}
