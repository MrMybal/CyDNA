// CyDNA — A character is not applied to a pack it was not made for, and what a pack does not have is told.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#include "cydna/CyDNA.h"

#include "support/Check.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <vector>

using namespace cydna;

int main() {
    const ArchetypePack pack = buildCalibrationArchetypePack();
    ArchetypePack newer = pack;  // the same mesh, other morphs
    newer.packName = "cydna_calibration_pack_v2";
    newer.packId = hashName(newer.packName);
    newer.morphDeltas.erase(newer.morphDeltas.begin() + newer.findMorphByName("eye_scale"));
    std::swap(newer.morphDeltas[static_cast<std::size_t>(newer.findMorphByName("body_pca_0"))],
              newer.morphDeltas[static_cast<std::size_t>(newer.findMorphByName("body_pca_1"))]);

    DnaDocument doc;
    doc.archetypePackId = pack.packId;
    doc.bodyIdentityPca = {0.8f, -0.4f};
    std::vector<float> weights(pack.morphDeltas.size()), newerWeights(newer.morphDeltas.size());
    CHECK(succeeded(resolveDocumentMorphWeights(pack, doc, weights)));

    // An old character opened with a new pack had another body, with the status Ok.
    CHECK(resolveDocumentMorphWeights(newer, doc, newerWeights) == Status::TopologyMismatch);
    const auto dir = std::filesystem::temp_directory_path() / "cydna_test_wrong_pack";
    CyCharExportResult result;
    CHECK(exportCyCharBundle(newer, doc, dir, {}, result) == Status::TopologyMismatch);

    // A document that names no pack goes with any; to move a character on purpose, name the new one.
    doc.archetypePackId = 0u;
    CHECK(succeeded(resolveDocumentMorphWeights(newer, doc, newerWeights)));
    doc.archetypePackId = newer.packId;
    CHECK(succeeded(resolveDocumentMorphWeights(newer, doc, newerWeights)));


    // What the new pack does not have is listed, apart from what is at 0.
    doc.bodyIdentityPca = {0.8f, -0.4f, 0.0f, 0.25f};
    doc.faceIdentityPca = {0.3f};
    doc.setStyleWeight("stylized_cinema", 0.5f);
    doc.setStyleWeight("stylized_clay", 0.7f);
    doc.setSlider("eye_scale", 0.4f);
    doc.setSlider("ear_size", 0.0f);
    doc.setAsymmetry("nose_tilt", 0.08f);
    CHECK(succeeded(exportCyCharBundle(newer, doc, dir, {}, result)));
    const std::vector<IgnoredSetting>& ignored = result.ignoredSettings;
    CHECK(ignored.size() == 4u);
    CHECK(ignored[0].category == MorphCategory::Style && ignored[0].name == "stylized_clay" && ignored[0].value == 0.7f);
    CHECK(ignored[1].category == MorphCategory::BodyIdentity && ignored[1].index == 3u && ignored[1].value == 0.25f);
    CHECK(ignored[2].category == MorphCategory::AnatomicalSlider && ignored[2].id == hashName("eye_scale"));
    CHECK(ignored[3].category == MorphCategory::Asymmetry && ignored[3].name == "nose_tilt");

    std::filesystem::remove_all(dir);
    std::printf("cydna_test_wrong_pack: OK\n");
    return 0;
}
