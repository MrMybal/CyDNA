// CyDNA — The whole chain on a real character. The calibration mesh has neither fingers, nor a mouth, nor
// UV seams across a face: most defects do not show on it. See docs/ArchetypePack.md for the packs.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#include "cydna/CyDNA.h"

#include "support/Check.h"
#include "support/Glb.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

using namespace cydna;
using cyskalyr::Vec3;

namespace {

constexpr int kSkipped = 77;  // SKIP_RETURN_CODE in CMakeLists.txt

float angleDegrees(const Vec3& a, const Vec3& b) {
    return std::atan2(cyskalyr::length(cyskalyr::cross(a, b)), cyskalyr::dot(a, b)) * 180.0f / kPi;
}

bool allFinite(const std::vector<Vec3>& list) {
    return std::all_of(list.begin(), list.end(), [](const Vec3& v) { return isFinite(v); });
}

struct Character {
    std::vector<float> weights;
    std::vector<Vec3> positions, normals;
    std::vector<EvaluatedEyeOrbit> orbits;
    EvaluatedRig rig;
};

Character evaluate(const ArchetypePack& pack, const DnaDocument& doc, cysokl::i32 expression = -1) {
    Character c;
    c.weights.resize(pack.morphDeltas.size());
    c.positions.resize(pack.baseMesh.vertexCount());
    c.normals.resize(pack.baseMesh.vertexCount());
    CHECK(succeeded(resolveDocumentMorphWeights(pack, doc, c.weights)));
    if (expression >= 0) c.weights[static_cast<std::size_t>(expression)] = 1.0f;
    CHECK(succeeded(evaluateMorphsCpu(pack, c.weights, c.positions)));
    CHECK(succeeded(enforceEyeClearance(pack, c.positions, c.orbits)));
    CHECK(succeeded(recomputeVertexNormals(pack.baseMesh, c.positions, c.normals)));
    CHECK(succeeded(evaluateJointRegressor(pack, c.positions, c.rig)));
    CHECK(allFinite(c.positions) && allFinite(c.normals));
    for (const cyskalyr::Transform& t : c.rig.modelBindPose) CHECK(isFinite(t.translation));
    for (const EvaluatedEyeOrbit& eye : c.rig.eyeOrbits) {
        CHECK_MSG(eye.minEyelidClearanceCm > -1.0e-3f, "a lid is %.4f cm inside the eye", -eye.minEyelidClearanceCm);
    }
    return c;
}

void checkGlb(const ArchetypePack& pack, const DnaDocument& doc, const std::filesystem::path& dir) {
    CyCharExportResult result;
    CHECK(succeeded(exportCyCharBundle(pack, doc, dir, {}, result)));
    const testsupport::Glb glb(result.glbPath);
    const std::size_t vertexCount = pack.baseMesh.vertexCount();
    CHECK(result.exportedVertexCount == vertexCount && glb.doc["skins"][0]["joints"].size() == pack.joints.size());

    const auto positions = glb.read<float>(glb.attribute("POSITION"), 3u);
    const auto normals = glb.read<float>(glb.attribute("NORMAL"), 3u);
    const auto w0 = glb.read<float>(glb.attribute("WEIGHTS_0"), 4u);
    const bool eight = glb.primitive()["attributes"].has("WEIGHTS_1");
    const auto w1 = eight ? glb.read<float>(glb.attribute("WEIGHTS_1"), 4u) : std::vector<float>(w0.size());
    const auto j0 = glb.read<cysokl::u16>(glb.attribute("JOINTS_0"), 4u);
    for (std::size_t v = 0; v < vertexCount; ++v) {
        float sum = 0.0f;
        for (std::size_t k = 0; k < 4u; ++k) {
            sum += w0[v * 4u + k] + w1[v * 4u + k];
            CHECK(j0[v * 4u + k] < pack.joints.size());
        }
        CHECK_MSG(std::abs(sum - 1.0f) < 1.0e-5f, "vertex %zu: the weights sum to %.6f", v, sum);
        const cysokl::u32 g = pack.baseMesh.seamGroups[v];
        for (std::size_t k = 0; k < 3u; ++k) {
            CHECK_MSG(normals[v * 3u + k] == normals[g * std::size_t{3} + k], "seam at vertex %zu", v);
        }
    }
    CHECK(positions.size() == vertexCount * 3u);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::printf("no real pack: set CYDNA_REFERENCE_PACK_DIR\n");
        return kSkipped;
    }
    const std::filesystem::path path(argv[1]);
    ArchetypePack pack;
    const Status loaded = loadArchetypePackFile(path, pack);
    CHECK_MSG(succeeded(loaded), "%s: %s", argv[1], toString(loaded));
    const CanonicalMesh& mesh = pack.baseMesh;

    // Written again, the file is the same, byte for byte.
    {
        std::vector<cysokl::u8> bytes;
        CHECK(succeeded(encodeArchetypePack(pack, bytes)));
        const std::string file = testsupport::readFile(path);
        CHECK(file.size() == bytes.size() && std::equal(bytes.begin(), bytes.end(), file.begin(), [](cysokl::u8 a, char b) {
                  return a == static_cast<cysokl::u8>(b);
              }));
    }

    // At rest, the normals are those the pack was made with, seams included.
    const DnaDocument neutral = [&] {
        DnaDocument doc;
        doc.archetypePackId = pack.packId;
        doc.topologyVersion = mesh.topologyVersion;
        return doc;
    }();
    const Character rest = evaluate(pack, neutral);
    double sum = 0.0;
    std::size_t copies = 0u;
    for (std::size_t v = 0; v < mesh.vertexCount(); ++v) {
        sum += static_cast<double>(angleDegrees(rest.normals[v], mesh.normals[v]));
        copies += mesh.seamGroups[v] != v ? 1u : 0u;
    }
    const double normalError = sum / static_cast<double>(mesh.vertexCount());
    CHECK_MSG(normalError < 1.0, "normals are off by %.2f degrees on average", normalError);
    CHECK(copies > 0u);

    // Each eye turns around the middle of its globe: apart from the cornea, all of it is at the same distance.
    for (std::size_t e = 0; e < pack.eyeOrbits.size(); ++e) {
        std::vector<float> distances;
        for (std::size_t v = 0; v < mesh.vertexCount(); ++v) {
            if (mesh.vertexParts[v] != pack.eyeOrbits[e].eyePart) continue;
            distances.push_back(cyskalyr::length(mesh.positions[v] - rest.rig.eyeOrbits[e].centerCm));
        }
        std::sort(distances.begin(), distances.end());
        const float low = distances[distances.size() / 10u], high = distances[distances.size() * 6u / 10u];
        CHECK_MSG(high - low < 0.005f * high, "eye %zu is off centre: %.4f to %.4f cm", e, low, high);
    }

    // A stylized and strong character, then each of its expressions.
    DnaDocument hero = neutral;
    hero.characterName = "Reference";
    for (const SparseMorphDelta& m : pack.morphDeltas) {
        if (m.category == MorphCategory::Style && hero.styleWeights.empty()) hero.setStyleWeight(m.name, 0.6f);
        if (m.category == MorphCategory::BodyIdentity) hero.bodyIdentityPca.push_back(hero.bodyIdentityPca.size() % 2u ? -0.6f : 0.6f);
        if (m.category == MorphCategory::FaceIdentity) hero.faceIdentityPca.push_back(hero.faceIdentityPca.size() % 3u ? 0.5f : -0.5f);
    }
    const Character body = evaluate(pack, hero);
    std::size_t expressions = 0u;
    for (std::size_t m = 0; m < pack.morphDeltas.size(); ++m) {
        if (pack.morphDeltas[m].category != MorphCategory::FacsExpression) continue;
        // On a very detailed body, one expression in ten: the others go through the same code.
        if (mesh.vertexCount() > 50'000u && expressions++ % 10u != 0u) continue;
        (void)evaluate(pack, hero, static_cast<cysokl::i32>(m));
    }

    // The same character, 165 cm tall.
    DnaDocument measured = hero;
    measured.setPinnedMeasurement("height_cm", 165.0f, true);
    EvaluatedCharacter character;
    CHECK(succeeded(evaluateCharacter(pack, measured, character)));
    CHECK_MSG(character.measurements[0].outcome == MeasurementOutcome::Reached, "165 cm asked, %.2f cm",
              character.measurements[0].achievedCm);

    // A garment made on the body at rest follows the character, stays outside and has a skin.
    std::vector<Vec3> garment;
    const std::size_t step = std::max<std::size_t>(1u, mesh.vertexCount() / 4000u);
    for (std::size_t v = 0; v < mesh.vertexCount(); v += step) {
        if (mesh.vertexParts[v] == CanonicalPart::Body) garment.push_back(mesh.positions[v] + mesh.normals[v] * 0.5f);
    }
    RbfDeformer rbf;
    CHECK(succeeded(rbf.fitFromTopology(mesh.positions, body.positions)));
    CHECK(succeeded(rbf.deform(garment, garment)));
    CHECK(succeeded(pushOutsideSurface(mesh, body.positions, body.normals, garment)));
    std::vector<SkinInfluence8> garmentSkin;
    CHECK(succeeded(transferSkinWeightsBarycentric(mesh, body.positions, pack.skinWeights, garment, garmentSkin)));
    CHECK(allFinite(garment) && garmentSkin.size() == garment.size());

    // The dense morphs of a very detailed body make a file of several hundred MB: not at each run.
    if (mesh.vertexCount() <= 50'000u) {
        const auto dir = std::filesystem::temp_directory_path() / ("cydna_test_" + path.stem().string());
        checkGlb(pack, hero, dir);
        std::filesystem::remove_all(dir);
    }

    std::printf("cydna_test_reference_pack: OK (%s, %u vertices, %zu seam copies, %zu joints, %zu morphs, normals within %.3f degrees)\n",
                pack.packName.c_str(), mesh.vertexCount(), copies, pack.joints.size(), pack.morphDeltas.size(), normalError);
    return 0;
}
