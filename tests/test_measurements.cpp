// CyDNA — Pinned measurements: a character of 174.5 cm is 174.5 cm tall.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#include "cydna/CyDNA.h"

#include "support/Check.h"
#include "support/Glb.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>

using namespace cydna;

namespace {

float exportedHeightCm(const std::filesystem::path& path) {
    const testsupport::Glb glb(path);
    const auto positions = glb.read<float>(glb.attribute("POSITION"), 3u);
    float low = 1.0e9f, high = -1.0e9f;
    for (std::size_t i = 1; i < positions.size(); i += 3u) {
        low = std::min(low, positions[i]);
        high = std::max(high, positions[i]);
    }
    return (high - low) * 100.0f;
}

}  // namespace

int main() {
    const ArchetypePack pack = buildCalibrationArchetypePack();
    DnaDocument doc;
    doc.archetypePackId = pack.packId;
    doc.setStyleWeight("stylized_cinema", 0.7f);
    doc.bodyIdentityPca = {0.3f, -0.2f};
    doc.setPinnedMeasurement("height_cm", 174.5f, true);

    const auto dir = std::filesystem::temp_directory_path() / "cydna_test_measurements";
    CyCharExportResult result;
    CHECK(succeeded(exportCyCharBundle(pack, doc, dir, {}, result)));
    float height = exportedHeightCm(result.glbPath);
    CHECK_MSG(std::abs(height - 174.5f) < 0.02f, "174.5 cm asked, %.2f cm exported", height);
    CHECK(result.measurements.size() == 1u && result.measurements[0].outcome == MeasurementOutcome::Reached);

    // The rest of the character is what it was: only the morph that carries the height has changed.
    EvaluatedCharacter character;
    std::vector<float> plain(pack.morphDeltas.size());
    CHECK(succeeded(evaluateCharacter(pack, doc, character)));
    CHECK(succeeded(resolveDocumentMorphWeights(pack, doc, plain)));
    const auto heightMorph = static_cast<std::size_t>(pack.findMorphByName("height_scale"));
    for (std::size_t m = 0; m < plain.size(); ++m) CHECK((character.morphWeights[m] != plain[m]) == (m == heightMorph));

    // Opened again with the slider already in place, as CyCharStudio saves it, nothing moves at all.
    DnaDocument saved = doc;
    saved.setSlider("height_scale", character.morphWeights[heightMorph]);
    EvaluatedCharacter again;
    CHECK(succeeded(evaluateCharacter(pack, saved, again)) && again.morphWeights == character.morphWeights);

    // A note that is not pinned changes nothing.
    DnaDocument note = doc;
    note.setPinnedMeasurement("height_cm", 174.5f, false);
    CHECK(succeeded(evaluateCharacter(pack, note, again)));
    CHECK(again.morphWeights == plain && again.measurements.empty());

    // Out of reach: the closest height, and the report says so.
    DnaDocument giant = doc;
    giant.setPinnedMeasurement("height_cm", 400.0f, true);
    giant.setPinnedMeasurement("wingspan_cm", 180.0f, true);
    CHECK(succeeded(evaluateCharacter(pack, giant, again)));
    CHECK(again.measurements.size() == 2u && again.morphWeights[heightMorph] == 2.5f);
    CHECK(again.measurements[0].outcome == MeasurementOutcome::NotReached);
    CHECK(again.measurements[0].achievedCm > 250.0f && again.measurements[0].achievedCm < 399.0f);
    CHECK(again.measurements[1].outcome == MeasurementOutcome::Unknown && again.measurements[1].name == "wingspan_cm");

    // Measurements of the author of the pack: the waist, and a height that the waist disturbs since its morph
    // is given a vertical part here.
    ArchetypePack tailored = pack;
    const auto breadth = static_cast<std::size_t>(tailored.findMorphByName("body_pca_1"));
    for (cyskalyr::Vec3& d : tailored.morphDeltas[breadth].positionDeltas) d.z += 0.3f * d.x;
    MeasurementDefinition waist;
    waist.name = "waist_cm";
    waist.kind = MeasurementKind::Girth;
    waist.driverMorph = "body_pca_1";
    float ringZ = -1.0f;
    for (cysokl::u32 v = 0; v < pack.baseMesh.vertexCount(); ++v) {
        const cyskalyr::Vec3& p = pack.baseMesh.positions[v];
        if (pack.baseMesh.vertexParts[v] != CanonicalPart::Body || p.z < 100.0f || std::abs(p.y) > 18.0f) continue;
        if (ringZ < 0.0f) ringZ = p.z;
        if (p.z == ringZ) waist.vertices.push_back(v);
    }
    CHECK(waist.vertices.size() > 8u);
    float waistCm = 0.0f;
    CHECK(succeeded(measureCm(waist, pack.baseMesh.positions, waistCm)) && waistCm > 40.0f && waistCm < 140.0f);
    DnaDocument both = doc;
    both.setPinnedMeasurement("waist_cm", waistCm * 1.12f, true);
    CHECK(succeeded(evaluateCharacter(tailored, both, again, std::span(&waist, 1u))));
    CHECK(again.measurements.size() == 2u);
    for (const MeasurementResult& r : again.measurements) {
        CHECK_MSG(r.outcome == MeasurementOutcome::Reached, "%s: %.3f cm asked, %.3f cm", r.name.c_str(), r.targetCm, r.achievedCm);
    }
    float checked = 0.0f;
    CHECK(succeeded(measureCm(waist, again.positions, checked)) && std::abs(checked - waistCm * 1.12f) < 0.02f);

    waist.vertices.push_back(pack.baseMesh.vertexCount());
    CHECK(evaluateCharacter(tailored, both, again, std::span(&waist, 1u)) == Status::InvalidArgument);

    std::filesystem::remove_all(dir);
    std::printf("cydna_test_measurements: OK\n");
    return 0;
}
