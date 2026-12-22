// CyDNA — Packs and documents with a damaged field are refused before they reach a file or the GPU.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#include "cydna/CyDNA.h"

#include "support/Check.h"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <limits>
#include <vector>

using namespace cydna;
using cyskalyr::Vec3;

namespace {

constexpr float kNan = std::numeric_limits<float>::quiet_NaN();
constexpr float kInf = std::numeric_limits<float>::infinity();

template <class T>
struct Damage {
    const char* what;
    std::function<void(T&)> apply;
};

/// Every damage must be seen by validate(), then by the writer.
template <class T, class Encode>
int countMissed(const T& good, const std::vector<Damage<T>>& damages, Encode encode) {
    CHECK(succeeded(good.validate()));
    int missed = 0;
    for (const Damage<T>& d : damages) {
        T bad = good;
        d.apply(bad);
        std::vector<cysokl::u8> bytes;
        if (bad.validate() != Status::CorruptData || encode(bad, bytes) != Status::CorruptData) {
            std::fprintf(stderr, "accepted: %s\n", d.what);
            ++missed;
        }
    }
    return missed;
}

}  // namespace

int main() {
    ArchetypePack pack = buildCalibrationArchetypePack();
    pack.morphDeltas[2].normalDeltas.assign(pack.morphDeltas[2].vertices.size(), Vec3::zero());
    CHECK(pack.facsChannelCount() >= 52u);
    CHECK(pack.facsChannelName(pack.facsChannelCount()).empty());
    CHECK(!pack.facsChannelName(pack.facsChannelCount() - 1u).empty());

    const std::vector<Damage<ArchetypePack>> packDamages = {
        {"skin joint 60000 of 15", [](ArchetypePack& p) { p.skinWeights[7].joints[0] = 60000u; }},
        {"skin joint 60000 with a weight of 0",
         [](ArchetypePack& p) { p.skinWeights[7].joints[7] = 60000u, p.skinWeights[7].weights[7] = 0.0f; }},
        {"skin joint just past the last", [](ArchetypePack& p) {
             p.skinWeights[7].joints[1] = static_cast<cysokl::u16>(p.joints.size());
         }},
        {"skin weight NaN", [](ArchetypePack& p) { p.skinWeights[7].weights[2] = kNan; }},
        {"skin weight infinite", [](ArchetypePack& p) { p.skinWeights[7].weights[2] = kInf; }},
        {"skin weight negative", [](ArchetypePack& p) { p.skinWeights[7].weights[2] = -0.1f; }},
        {"skin without a skeleton", [](ArchetypePack& p) {
             p.joints.clear(), p.jointRegressor.clear(), p.eyeOrbits.clear();
         }},
        {"morph position NaN", [](ArchetypePack& p) { p.morphDeltas[1].positionDeltas[0].y = kNan; }},
        {"morph normal infinite", [](ArchetypePack& p) { p.morphDeltas[2].normalDeltas[0].z = -kInf; }},
        {"morph category 7", [](ArchetypePack& p) { p.morphDeltas[1].category = static_cast<MorphCategory>(7); }},
        {"regressor offset NaN", [](ArchetypePack& p) { p.jointRegressor[0].offset.x = kNan; }},
        {"regressor weight NaN", [](ArchetypePack& p) {
             p.jointRegressor[0].vertices.push_back(0u), p.jointRegressor[0].weights.push_back(kNan);
         }},
        {"rest rotation NaN", [](ArchetypePack& p) { p.joints[3].restLocalRotation.w = kNan; }},
        {"rest rotation null", [](ArchetypePack& p) { p.joints[3].restLocalRotation = {0.0f, 0.0f, 0.0f, 0.0f}; }},
        {"eye clearance NaN", [](ArchetypePack& p) { p.eyeOrbits[0].minClearanceCm = kNan; }},
        {"eye made of the body", [](ArchetypePack& p) { p.eyeOrbits[0].eyePart = CanonicalPart::Body; }},
        {"anchor u NaN", [](ArchetypePack& p) { p.surfaceAnchors[0].u = kNan; }},
        {"anchor v infinite", [](ArchetypePack& p) { p.surfaceAnchors[0].v = kInf; }},
        {"anchor offset NaN", [](ArchetypePack& p) { p.surfaceAnchors[0].normalOffsetCm = kNan; }},
        {"wrinkle weight NaN", [](ArchetypePack& p) { p.wrinkleMappings[0].weight = kNan; }},
        {"wrinkle channel past the last", [](ArchetypePack& p) {
             p.wrinkleMappings[0].facsChannel = p.facsChannelCount();
         }},
        {"vertex part 7", [](ArchetypePack& p) { p.baseMesh.vertexParts[5] = static_cast<CanonicalPart>(7); }},
        {"vertex tile 4", [](ArchetypePack& p) { p.baseMesh.vertexTiles[5] = static_cast<CanonicalUvTile>(4); }},
    };
    int missed = countMissed(pack, packDamages, encodeArchetypePack);

    DnaDocument doc;
    doc.attachments.push_back(CharacterAttachment{});
    const std::vector<Damage<DnaDocument>> docDamages = {
        {"rig profile 3", [](DnaDocument& d) { d.rigProfile = static_cast<RigTargetProfile>(3); }},
        {"style mode 4", [](DnaDocument& d) { d.skin.styleMode = static_cast<RenderStyleMode>(4); }},
        {"attachment slot 9", [](DnaDocument& d) { d.attachments[0].slot = static_cast<AttachmentSlot>(9); }},
        {"attachment color NaN", [](DnaDocument& d) { d.attachments[0].primaryColor.y = kNan; }},
        {"attachment accent NaN", [](DnaDocument& d) { d.attachments[0].accentColor.z = kNan; }},
        {"stylizeBlend NaN", [](DnaDocument& d) { d.skin.stylizeBlend = kNan; }},
        {"melanin NaN", [](DnaDocument& d) { d.skin.melanin = kNan; }},
        {"hemoglobin NaN", [](DnaDocument& d) { d.skin.hemoglobin = kNan; }},
        {"age NaN", [](DnaDocument& d) { d.skin.age = kNan; }},
        {"freckles NaN", [](DnaDocument& d) { d.skin.freckles = kNan; }},
        {"poreScale infinite", [](DnaDocument& d) { d.skin.poreScale = kInf; }},
        {"poreDepth NaN", [](DnaDocument& d) { d.skin.poreDepth = kNan; }},
        {"oilinessTZone NaN", [](DnaDocument& d) { d.skin.oilinessTZone = kNan; }},
        {"subsurfaceWeight NaN", [](DnaDocument& d) { d.skin.subsurfaceWeight = kNan; }},
        {"baseTone NaN", [](DnaDocument& d) { d.skin.baseTone.x = kNan; }},
        {"warmSssTint NaN", [](DnaDocument& d) { d.skin.warmSssTint.y = kNan; }},
        {"aoTint NaN", [](DnaDocument& d) { d.skin.aoTint.z = kNan; }},
        {"brushVariation NaN", [](DnaDocument& d) { d.skin.brushVariation = kNan; }},
        {"cheekBlush NaN", [](DnaDocument& d) { d.skin.cheekBlush = kNan; }},
        {"specularSoftness NaN", [](DnaDocument& d) { d.skin.specularSoftness = kNan; }},
        {"irisPrimary NaN", [](DnaDocument& d) { d.eyes.irisPrimary.x = kNan; }},
        {"irisSecondary NaN", [](DnaDocument& d) { d.eyes.irisSecondary.x = kNan; }},
        {"limbalRing NaN", [](DnaDocument& d) { d.eyes.limbalRing = kNan; }},
        {"pupilScale NaN", [](DnaDocument& d) { d.eyes.pupilScale = kNan; }},
        {"corneaIor NaN", [](DnaDocument& d) { d.eyes.corneaIor = kNan; }},
        {"scleraVeins NaN", [](DnaDocument& d) { d.eyes.scleraVeins = kNan; }},
    };
    missed += countMissed(doc, docDamages, encodeDna);
    CHECK_MSG(missed == 0, "%d damaged fields accepted", missed);

    // The GLB writer takes a pack directly: it must not write outside its buffers either.
    ArchetypePack bad = pack;
    for (SparseMorphDelta& m : bad.morphDeltas) m.vertices[0] = 50'000'000u;
    EvaluatedRig rig;
    CHECK(succeeded(evaluateJointRegressor(pack, pack.baseMesh.positions, rig)));
    const auto path = std::filesystem::temp_directory_path() / "cydna_test_validation.glb";
    CHECK(exportCharacterGlb(bad, doc, rig, bad.baseMesh.positions, bad.baseMesh.normals, path) ==
          Status::CorruptData);

    // Characters are not made from rules that are not numbers.
    CrowdGenRules rules;
    rules.bodyPcaRange = kNan;
    std::vector<DnaDocument> crowd;
    CHECK(generateCrowdDna(pack, 2u, rules, crowd) == Status::InvalidArgument && crowd.empty());

    std::printf("cydna_test_validation: OK (%zu damages)\n", packDamages.size() + docDamages.size());
    return 0;
}
