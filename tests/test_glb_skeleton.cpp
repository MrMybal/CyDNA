// CyDNA — The skeleton of an exported GLB: rest rotations, translations and inverse bind matrices.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#include "cydna/CyDNA.h"

#include "support/Glb.h"

#include <array>
#include <cmath>

using namespace cydna;
using cyskalyr::Quat;
using cyskalyr::Vec3;

namespace {

/// Cyngine (+X forward, +Y right, +Z up) to glTF (+Z forward, -X right, +Y up).
Vec3 axes(const Vec3& v) { return Vec3{-v.y, v.z, v.x}; }

Quat about(const Vec3& axis, float degrees) {
    const Vec3 n = safeNormalize(axis);
    const float half = degrees * kPi / 360.0f;
    return Quat{n.x * std::sin(half), n.y * std::sin(half), n.z * std::sin(half), std::cos(half)};
}

/// Column-major 4x4, as glTF stores it.
using Mat4 = std::array<double, 16>;

Mat4 multiply(const Mat4& a, const Mat4& b) {
    Mat4 out{};
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r)
            for (int k = 0; k < 4; ++k) out[c * 4 + r] += a[k * 4 + r] * b[c * 4 + k];
    return out;
}

/// Matrix of a node, from the text of the glTF specification (right-handed, Hamilton quaternion).
Mat4 nodeMatrix(const testsupport::Json& node) {
    double x = 0, y = 0, z = 0, w = 1;
    if (node.has("rotation")) {
        const auto& q = node["rotation"];
        CHECK(q.size() == 4u);
        x = q[0].number, y = q[1].number, z = q[2].number, w = q[3].number;
        CHECK_MSG(std::abs(x * x + y * y + z * z + w * w - 1.0) < 1.0e-5, "rotation is not a unit quaternion");
    }
    const auto& t = node["translation"];
    return Mat4{1 - 2 * (y * y + z * z), 2 * (x * y + z * w),     2 * (x * z - y * w),     0,
                2 * (x * y - z * w),     1 - 2 * (x * x + z * z), 2 * (y * z + x * w),     0,
                2 * (x * z + y * w),     2 * (y * z - x * w),     1 - 2 * (x * x + y * y), 0,
                t[0].number,             t[1].number,             t[2].number,             1};
}

}  // namespace

int main() {
    ArchetypePack pack = buildCalibrationArchetypePack();
    const auto turn = [&](const char* joint, const Quat& q) {
        const cysokl::i32 j = pack.findJoint(joint);
        CHECK(j >= 0);
        pack.joints[static_cast<std::size_t>(j)].restLocalRotation = q;
    };
    turn("pelvis", about({0.0f, 1.0f, 0.0f}, -20.0f));
    turn("chest", about({0.0f, 0.0f, 1.0f}, 90.0f));
    turn("neck", about({1.0f, 0.0f, 0.0f}, 35.0f));
    turn("shoulder_l", about({0.3f, -0.8f, 0.5f}, 110.0f));
    turn("foot_r", about({-1.0f, 2.0f, 0.5f}, -75.0f));

    DnaDocument doc;
    doc.archetypePackId = pack.packId;
    doc.bodyIdentityPca = {0.4f, 0.3f};
    const auto dir = std::filesystem::temp_directory_path() / "cydna_test_glb_skeleton";
    CyCharExportResult result;
    CHECK(succeeded(exportCyCharBundle(pack, doc, dir, {}, result)));
    const testsupport::Glb glb(result.glbPath);

    std::vector<float> weights(pack.morphDeltas.size());
    std::vector<Vec3> positions(pack.baseMesh.vertexCount());
    std::vector<EvaluatedEyeOrbit> orbits;
    EvaluatedRig rig;
    CHECK(succeeded(resolveDocumentMorphWeights(pack, doc, weights)));
    CHECK(succeeded(evaluateMorphsCpu(pack, weights, positions, {}, 0.0f)));
    CHECK(succeeded(enforceEyeClearance(pack, positions, orbits)));
    CHECK(succeeded(evaluateJointRegressor(pack, positions, rig)));

    const auto& skin = glb.doc["skins"][0];
    const auto& nodes = glb.doc["nodes"];
    const std::size_t jointCount = pack.joints.size();
    CHECK(skin["joints"].size() == jointCount);
    const std::vector<float> inverseBind = glb.read<float>(skin["inverseBindMatrices"].index(), 16u);
    CHECK(inverseBind.size() == jointCount * 16u);

    std::vector<Mat4> world(jointCount);
    for (std::size_t j = 0; j < jointCount; ++j) {
        const std::size_t node = skin["joints"][j].index();
        CHECK(nodes[node]["name"].string == pack.joints[j].name);
        const Mat4 local = nodeMatrix(nodes[node]);
        const cysokl::i32 parent = pack.joints[j].parent;
        world[j] = parent < 0 ? local : multiply(world[static_cast<std::size_t>(parent)], local);

        // The joint is where CyDNA puts it, in metres, and its axes are the converted axes of the pack.
        const Vec3 at = axes(rig.modelBindPose[j].translation);
        CHECK_MSG(std::abs(world[j][12] - at.x * 0.01) < 1.0e-5 && std::abs(world[j][13] - at.y * 0.01) < 1.0e-5 &&
                      std::abs(world[j][14] - at.z * 0.01) < 1.0e-5,
                  "%s is at %.4f %.4f %.4f", pack.joints[j].name.c_str(), world[j][12], world[j][13], world[j][14]);
        for (const Vec3 axis : {Vec3{1, 0, 0}, Vec3{0, 1, 0}, Vec3{0, 0, 1}}) {
            const Vec3 from = axes(axis);
            const Vec3 want = axes(cyskalyr::rotate(rig.modelBindPose[j].rotation, axis));
            const double got[3] = {world[j][0] * from.x + world[j][4] * from.y + world[j][8] * from.z,
                                   world[j][1] * from.x + world[j][5] * from.y + world[j][9] * from.z,
                                   world[j][2] * from.x + world[j][6] * from.y + world[j][10] * from.z};
            CHECK_MSG(std::abs(got[0] - want.x) < 1.0e-4 && std::abs(got[1] - want.y) < 1.0e-4 && std::abs(got[2] - want.z) < 1.0e-4,
                      "axis (%g %g %g) of %s points to (%.3f %.3f %.3f), expected (%.3f %.3f %.3f)", axis.x, axis.y, axis.z,
                      pack.joints[j].name.c_str(), got[0], got[1], got[2], want.x, want.y, want.z);
        }

        // At rest, a skinned vertex stays where it is.
        Mat4 inverse{};
        for (std::size_t k = 0; k < 16u; ++k) inverse[k] = static_cast<double>(inverseBind[j * 16u + k]);
        const Mat4 rest = multiply(world[j], inverse);
        for (std::size_t k = 0; k < 16u; ++k) {
            CHECK_MSG(std::abs(rest[k] - (k % 5u == 0u ? 1.0 : 0.0)) < 1.0e-5, "bind pose of %s", pack.joints[j].name.c_str());
        }
    }

    std::filesystem::remove_all(dir);
    std::printf("cydna_test_glb_skeleton: OK (%zu joints)\n", jointCount);
    return 0;
}
